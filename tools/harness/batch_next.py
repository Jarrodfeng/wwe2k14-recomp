#!/usr/bin/env python3
r"""S111 PIPELINE (Jarrod, 2026-11-29: "Tool vs turns ... smaller batches is faster"): the mechanical part of mapping a page to 100 % read + roles is ONE call.

  py -I tools\harness\batch_next.py PAGE_PREFIX --dir OUT_ROOT [--per-reader 2] [--dry] [--no-agent] [--page FILE]        (also: batch_tool.py next ...)
  py -I tools\harness\batch_next.py --selftest

OUT_ROOT holds one numbered folder per pick: cfNN (code-first sheets, read by the `code-reader` agent type, answers stored with --deep) and rlNN (role sheets, `code-reader`,
answers stored with --role); the batches of a folder are named cfNN_01, ... (batch_tool.plan). One call does, in order:
  a  measures every batch whose answers are stored (unit_read.batch, or role_NAME) and whose verdict is missing (batch_tool.measure, the rule as today);
  b  recounts the page (`q read tool-read PREFIX --dry`: the note / deep / tool / func / unread counts, nothing stored);
  c  when units need a sheet and NO code-first batch is still unstored, picks them (`q read pick --unread PREFIX --decomp 3 --code-first --body 80`) into the next folder
     (a pick records its sheets as issued, so it never runs over sheets whose answers are still out);
  d  picks role sheets for big units whose code is read now (`q read pick --roles PREFIX --min-funcs 10 --min-reads 1 --ready`, --skip-units: units already on an
     unstored role sheet) into the next folder;
  d2 picks a top-up folder tuNN for the units of stored batches whose reading says `listing needed: yes` (tools\harness\batch_topup.py, tools\q\qreadtopup.py: the full
     decomp of what was asked; stored with --deep; never held by a pilot), and holds a pilot's blind audit prompt while a pilot unit waits for its top-up;
  e  plans every new folder (batch_tool.plan: the lists are checked);
  e2 S115 TRIAGEGATE: with --page FILE (the system page the pass serves) triages each gathered folder by tool (tools\harness\triage_gate.py prepare: run from
     the page's cited functions, heads, import of the labeller's answers, apply, store); the hand-off in f (pilot_gate.pilot_step) hands no batch of an
     untriaged gather (a code-first folder with batch.txt and more than one batch);
  f  prints, for every batch not yet assigned and not stored, the reader prompt lines grouped --per-reader (default 2) batches to a reader, with the agent type, and the
     store command of each (--deep / --role). A folder of several batches shows only its first until `measure` printed GO for it AND the blind audit of its pilot passed
     (tools\harness\pilot_gate.py: S112 PILOTGATE; the audit prompt and the blind / label files are written here; a folder kind that passed under the same sheet-tool stamp is not gated);
  g  prints the effectiveness line of the page: units read, units skipped as unchanged (`--changed`: the role pick re-picks only the sheets whose facts changed), pilot verdicts, tokens avoided.
The state file OUT_ROOT\next_state.json records which batches were printed as assigned: a second call prints them no more and lists the assigned ones still unstored.
It never launches an agent (it cannot): it prints. Every q run goes through tools\harness\capped.py (sys.executable itself, not the py launcher). --dry stores no state.
Exit 0; 2 when a q run failed or a folder is refused."""
import json
import os
import re
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import batch_tool  # noqa: E402
import batch_topup  # noqa: E402
import pilot_gate  # noqa: E402
import triage_gate  # noqa: E402

CAPPED = os.path.join(HERE, 'capped.py')
Q = os.path.join(ROOT, 'tools', 'q', 'q.py')
CAP_GB, TIMEOUT_S = 6, 1500
FOLDER = re.compile(r'^(cf|rl|tu)(\d+)$')         # tu: a top-up folder (S112 LISTINGTOPUP, tools\harness\batch_topup.py)
RE_CAPPED = re.compile(r'^capped: (exited|KILLED over memory cap|KILLED over time cap) rc=(-?\d+|None) after (\d+) s.*$', re.M)
STATE = 'next_state.json'
AGENT = 'code-reader'
STORE = {'cf': '--deep', 'rl': '--role', 'tu': '--deep'}


def q_env():
    """the environment of every q run: q.py's own 120 s timeout (WWE_Q_TIMEOUT) killed a 141 s role pick, so it is set just under capped.py's cap TIMEOUT_S"""
    return dict(os.environ, WWE_Q_TIMEOUT=str(TIMEOUT_S - 60))


def run_q(args):
    """-> (rc, text): one `q.py ARGS` inside tools\\harness\\capped.py (job-object memory cap on the whole tree); capped's own line is cut from the text"""
    cmd = [sys.executable, '-I', CAPPED, str(CAP_GB), str(TIMEOUT_S), ROOT, '--', sys.executable, '-I', Q] + list(args)
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', cwd=ROOT, env=q_env())
    m = RE_CAPPED.search(p.stdout or '')
    text = RE_CAPPED.sub('', p.stdout or '').strip()
    if not m:
        return 1, text
    return (0 if m.group(1) == 'exited' and m.group(2) == '0' else 1), text


# ------------------------------------------------------------------------------------------------------------------ folders and state
def scan(out_root):
    """-> [dict(name, path, kind 'cf'|'rl', batches [(batch name, list file name, sheets)], units {unit})] of the numbered folders, by number"""
    res = []
    if not os.path.isdir(out_root):
        return res
    for n in sorted(os.listdir(out_root), key=lambda s: (int(FOLDER.match(s).group(2)), s) if FOLDER.match(s) else (0, s)):
        m = FOLDER.match(n)
        path = os.path.join(out_root, n)
        if not m or not os.path.isdir(path):
            continue
        batches, problems = batch_tool.check_lists(path)
        if not batches:
            continue
        units = set()
        for _nn, _p, sheets in batches:
            for s in sheets:
                u = re.match(r'(\d+)', s)
                if u:
                    units.add(int(u.group(1)))
        res.append({'name': n, 'path': path, 'kind': m.group(1), 'problems': problems,
                    'batches': [('%s_%s' % (n, nn), os.path.basename(p), sheets) for nn, p, sheets in batches], 'units': units})
    return res


def next_number(out_root):
    nums = [int(FOLDER.match(n).group(2)) for n in (os.listdir(out_root) if os.path.isdir(out_root) else []) if FOLDER.match(n)]
    return max(nums, default=0) + 1


def stored_set(db):
    """{batch name} with at least one stored reading; role answers are stored as role_NAME (stripped here)"""
    if not db or not os.path.exists(db):
        return set()
    c = sqlite3.connect('file:%s?mode=ro' % db.replace('\\', '/'), uri=True)
    try:
        return {b[5:] if b.startswith('role_') else b for (b,) in c.execute('select distinct batch from unit_read where batch is not null')} \
            | {b for (b,) in c.execute('select distinct batch from unit_read where batch is not null')}
    finally:
        c.close()


def load_state(out_root):
    try:
        with open(os.path.join(out_root, STATE), encoding='utf-8') as f:
            return json.load(f)
    except (OSError, ValueError):
        return {'assigned': {}}


def save_state(out_root, st):
    os.makedirs(out_root, exist_ok=True)
    with open(os.path.join(out_root, STATE), 'w', encoding='utf-8', newline='\n') as f:
        json.dump(st, f, indent=1, sort_keys=True)


def has_verdict(name, gate_dir):
    return os.path.exists(batch_tool.verdict_path(name, gate_dir))


def verdict_go(name, gate_dir):
    try:
        with open(batch_tool.verdict_path(name, gate_dir), encoding='utf-8') as f:
            return f.readline().strip() == 'GO'
    except OSError:
        return False


# ------------------------------------------------------------------------------------------------------------------ the call
def counts_line(text):
    return [ln for ln in text.splitlines() if re.search(r'member units: note-read|^unread \d+:', ln)]


RE_UNCHANGED = re.compile(r'role unchanged: (\d+) of (\d+) units .*mean sheet (\d+) B, ~(\d+) tokens avoided')


def pick_folder(out_root, kind, args, out, run, what, stats=None):
    """runs one pick into the next numbered folder; -> (folder name or None, ok). A pick that wrote no sheet leaves no folder. stats: a list that gets the pick's text"""
    name = '%s%02d' % (kind, next_number(out_root))
    path = os.path.join(out_root, name)
    rc, text = run(list(args) + ['--out', path])
    if stats is not None:
        stats.append(text)
    out('batch_next: %s pick -> %s (rc %d)' % (what, name, rc))
    for ln in text.splitlines():
        if re.match(r'^(sheets|role sheets|batches|--ready|unread \d+|\d+ units cannot|.*member units|role unchanged|full redo)', ln.strip()):
            out('  ' + ln.strip())
    if rc != 0:
        out('batch_next: PROBLEM: the %s pick failed; its output ends: %s' % (what, ' | '.join(text.splitlines()[-3:])))
        shutil.rmtree(path, ignore_errors=True)
        return None, False
    got = scan(out_root)
    if not any(f['name'] == name for f in got):
        shutil.rmtree(path, ignore_errors=True)
        return None, True
    return name, True


def next_run(prefix, out_root, per_reader=2, db=None, gate_dir=None, run=run_q, dry=False, with_agent=True, out=print, changed=False, pilot_dir=None, stp=None, page=None):
    db = db or batch_tool.READ_DB
    gate = gate_dir or batch_tool.GATE_DIR
    stp = stp or pilot_gate.stamp()
    role_texts = []
    ok = True
    out_root = os.path.normpath(out_root)
    st = load_state(out_root)
    folders = scan(out_root)
    for f in folders:
        for p in f['problems']:
            out('batch_next: PROBLEM: %s: %s' % (f['name'], p))
            ok = False
    # a: measure the stored batches that have no verdict
    stored = stored_set(db)
    for f in folders:
        for b, _lst, _sh in f['batches']:
            if b in stored and not has_verdict(b, gate):
                batch_tool.measure(b, db=db, gate_dir=gate, with_agent=with_agent, out=out)
    # b: the recount (nothing stored: --dry)
    rc, text = run(['read', 'tool-read', prefix, '--dry'])
    for ln in counts_line(text):
        out('batch_next: ' + ln)
    unread_sheets = 0
    m = re.search(r'(\d+) need a sheet', text)
    if rc != 0 or not m:
        out('batch_next: PROBLEM: the recount failed: %s' % ' | '.join(text.splitlines()[-3:]))
        ok = False
    else:
        unread_sheets = int(m.group(1))
    tr = re.search(r'(\d+) all-trivial', text)
    if tr and int(tr.group(1)):
        out('batch_next: %s unread units are all-trivial or accessor: `py tools\\q\\q.py read tool-read %s` stores their tool readings' % (tr.group(1), prefix))
    # c: code-first sheets for the unread units, only when no code-first batch is still out
    folders = scan(out_root)
    pending_cf = [b for f in folders if f['kind'] == 'cf' for b, _l, _s in f['batches'] if b not in stored_set(db)]
    new = []
    if unread_sheets and pending_cf:
        out('batch_next: %d units need a sheet; %d code-first batches are still unstored (%s): no new code-first pick until their answers are stored' % (unread_sheets, len(pending_cf), ', '.join(pending_cf[:6]) + (' ..' if len(pending_cf) > 6 else '')))
    elif unread_sheets and dry:        # S111: a pick records its sheets as issued in the read store, so a dry run does not pick; it says what it would
        out('batch_next: --dry: would pick %d units for code-first sheets (nothing picked, nothing recorded)' % unread_sheets)
    elif unread_sheets:
        held = sorted(batch_topup.waiting(folders, stored_set(db), db))      # S112 LISTINGTOPUP: a unit waiting for its full listing is not re-picked at the cut depth
        name, good = pick_folder(out_root, 'cf', ['read', 'pick', '--unread', prefix, '--decomp', '3', '--code-first', '--body', '80']
                                 + (['--skip-units', ','.join(map(str, held))] if held else []), out, run, 'code-first')
        ok = ok and good
        if name:
            new.append(name)
    # d: role sheets for the big units read now (units on an unstored role sheet are left out)
    folders = scan(out_root)
    st_now = stored_set(db)
    skip = sorted({u for f in folders if f['kind'] == 'rl' for b, _l, sh in f['batches'] if b not in st_now for s in sh for u in [int(re.match(r'\d+', s).group(0))] if re.match(r'\d+', s)})
    rargs = ['read', 'pick', '--roles', prefix, '--min-funcs', '10', '--min-reads', '1', '--ready'] + (['--changed'] if changed else []) + (['--skip-units', ','.join(str(u) for u in skip)] if skip else [])
    if dry:                            # the role pick records role_issued rows: a dry run only counts
        rc2, t2 = run(rargs + ['--count'])
        out('batch_next: --dry: role pick would give: %s' % ' | '.join(ln for ln in t2.splitlines() if ln.startswith(('role sheets', 'role unchanged'))))
    else:
        name, good = pick_folder(out_root, 'rl', rargs, out, run, 'role', role_texts)
        ok = ok and good
        if name:
            new.append(name)
    # d2 (S112 LISTINGTOPUP): a stored reading that says `listing needed: yes` gets its top-up (the full listing) in a tuNN folder
    tnew, good = batch_topup.step(out_root, db, scan(out_root), stored_set(db), out, run, pick_folder, dry)
    ok = ok and good
    new += tnew
    # e: plan the new folders (the lists are checked; the prompt lines come from f below)
    for n in new:
        buf = []
        code = batch_tool.plan(n, os.path.join(out_root, n), out=buf.append, pilot=False)      # the pilot step runs per folder in f below
        out('batch_next: planned %s: %s' % (n, '; '.join(x.replace('batch_tool: ', '') for x in buf if 'batch_list_' in x and 'sheets' in x) or 'refused'))
        if code:
            ok = False
            for x in buf:
                out(x)
    # e2 (S115 TRIAGEGATE): --page: the tool steps of each gathered folder's triage (tools\harness\triage_gate.py prepare); the hand-off in f refuses an untriaged one
    for f in scan(out_root):
        triage_gate.prepare(f, page, db, out, dry)
    # f: what to hand to readers
    folders = scan(out_root)
    stored = stored_set(db)
    assigned = st.setdefault('assigned', {})
    todo, withheld = [], []
    pilots = {'pass': 0, 'stop': 0, 'none': 0}
    for f in folders:
        printable = f['batches']
        first = f['batches'][0][0]
        # S111: the pilot is the leading batches holding SAMPLE units; S115 PILOTPLAN: its files, STOP line and audit prompt are pilot_gate.pilot_step (shared with batch_tool.plan)
        gs, npil = pilot_gate.pilot_step(f, stored, verdict_go(first, gate), db, pilot_dir, stp, out)
        if gs == 'triage':                 # S115 TRIAGEGATE: an untriaged gather: no batch of it goes to a reader
            ok = False
            continue
        if gs != 'open':
            pilots[gs] += 1
        if f['kind'] != batch_topup.KIND and len(f['batches']) > 1 and not (verdict_go(first, gate) and gs in ('open', 'pass')):
            printable, withheld = f['batches'][:npil], withheld + [b for b, _l, _s in f['batches'][npil:]]
        todo += [(f, b, lst, len(sh)) for b, lst, sh in printable if b not in stored and b not in assigned]
    readers = []
    for f in folders:
        mine = [t for t in todo if t[0] is f]
        for i in range(0, len(mine), max(1, per_reader)):
            readers.append(mine[i:i + max(1, per_reader)])
    for k, grp in enumerate(readers, 1):
        f = grp[0][0]
        out('reader %d: agent type %s (%s, %d batches)' % (k, AGENT, f['name'], len(grp)))
        for _f, b, lst, n in grp:
            out('  label %s in %s as batch %s   (%d units)' % (lst, f['path'], b, n))
        out('  store each: py tools\\q\\q.py read store ANSWER --batch BATCH --model M %s    (BATCH = %s)' % (STORE[f['kind']], ', '.join(t[1] for t in grp)))
        for _f, b, _l, _n in grp:
            assigned[b] = time.strftime('%Y-%m-%d %H:%M')
    if not readers:
        out('batch_next: no new batch to hand to a reader')
    if withheld:
        out('batch_next: %d batches withheld until measure prints GO for the first batch of their folder AND its blind pilot audit passed (pilot-verdict): %s' % (len(withheld), ', '.join(withheld[:8]) + (' ..' if len(withheld) > 8 else '')))
    waiting = sorted(b for b in assigned if b not in stored)
    if waiting:
        out('batch_next: assigned, not stored yet (%d): %s' % (len(waiting), ', '.join('%s (%s)' % (b, assigned[b]) for b in waiting)))
    # g: the effectiveness line (S112 PILOTGATE)
    eff = st.setdefault('effect', {'skipped': 0, 'tokens': 0})
    for t in role_texts:          # S111: the LATEST pick's count (every run's pick skips the same unchanged units again: a running sum counted them once per run)
        for m in RE_UNCHANGED.finditer(t):
            eff['skipped'] = int(m.group(1))
            eff['tokens'] = pilot_tokens(int(m.group(1)), int(m.group(3)))
    read_now = sum(len(f['units']) for f in folders if any(b in stored for b, _l, _s in f['batches']))
    out('batch_next: effectiveness %s: %d units read in this pass (folders with stored batches), %d units skipped as unchanged (--changed), pilot verdicts: %d passed, %d stopped, %d waiting; ~%d tokens avoided (unchanged units x mean sheet bytes / 3.6)'
        % (prefix, read_now, eff['skipped'], pilots['pass'], pilots['stop'], pilots['none'], eff['tokens']))
    if not dry:
        save_state(out_root, st)
    return 0 if ok else 2


def pilot_tokens(n, mean_bytes):
    return int(n * mean_bytes / 3.6)


# ---------------------------------------------------------------------------------------------------------------------------------- selftest
def selftest():
    ok = True

    def expect(name, cond, detail=''):
        nonlocal ok
        print('%s  %s%s' % ('ok  ' if cond else 'FAIL', name, '' if cond else '   <- ' + str(detail)))
        ok = ok and bool(cond)

    def call(rt=None, pdir=None, **kw):
        buf = []
        code = next_run('pg', rt or root, db=db, gate_dir=gate, run=fake, with_agent=False, out=buf.append, pilot_dir=pdir or pil, stp='T1', **kw)
        return code, '\n'.join(buf)

    calls = []

    def fake(args):
        calls.append(list(args))
        if args[:2] == ['read', 'tool-read']:
            return 0, 'pg*: 5 member units: note-read 1, deep-read 1, tool-read 0, func-read 1, unread 2\nunread 0: 0 all-trivial or accessor (tool reading, no sheet), 0 need a sheet'
        if '--changed' in args:
            return 0, 'role unchanged: 7 of 9 units with a role reading skipped (facts hash as when their role sheet was issued), mean sheet 3600 B, ~7000 tokens avoided\nrole sheets: 0, 0 batches'
        return 0, 'role sheets: 0, 0 batches'

    with tempfile.TemporaryDirectory() as d:
        root, gate, db = os.path.join(d, 'root'), os.path.join(d, 'gate'), os.path.join(d, 'read.db')
        pil = os.path.join(d, 'pil')
        for name, head, nbat in (('cf01', 'code-first sheet (unit 1): q', 4), ('rl02', 'ROLE sheet (unit 9): What IS', 1)):
            os.makedirs(os.path.join(root, name))
            u = 1 if name == 'cf01' else 90
            for nn in range(1, nbat + 1):
                sheet = '%d.txt' % u
                with open(os.path.join(root, name, sheet), 'w') as f:
                    f.write(head + '\n')
                with open(os.path.join(root, name, 'batch_list_%02d' % nn), 'w') as f:
                    f.write('%s\tunit %d\t10 B\tx\n' % (sheet, u))
                u += 1
        c = sqlite3.connect(db)
        c.execute('create table unit_read(id integer primary key, unit_id, purpose, confidence, because, missing, listing_needed, batch, model, when_, system, fun, verdict, v_note, v_source, v_when)')
        for u in (1, 2, 3):
            c.execute("insert into unit_read(unit_id,purpose,confidence,batch,model,when_,system) values (?,?,?,?,?,?,?)", (u, 'unknown', 'low', 'old', 's', '2026-01-01', ''))
        c.execute("insert into unit_read(unit_id,purpose,confidence,batch,model,when_,system) values (1,'does a thing','medium','cf01_01','s','2026-01-02','menus')")
        c.commit()
        c.close()
        code, textd = call(dry=True)
        expect('next: the stored cf01_01 is measured (GO, verdict written) and the recount ran', code == 0 and 'measure cf01_01' in textd and has_verdict('cf01_01', gate) and verdict_go('cf01_01', gate)
               and any(a[:2] == ['read', 'tool-read'] for a in calls), textd)
        expect('pilot gate: the pilot is cf01_01..02 (half of 4 one-unit batches): cf01_02 is handed out as a pilot batch, cf01_03+ stay withheld, no audit prompt / labels '
               'until the whole pilot is stored, the blind file is written', 'as batch cf01_02' in textd and 'as batch cf01_03' not in textd and 'withheld' in textd
               and 'pilot-verdict cf01' not in textd and os.path.exists(os.path.join(pil, 'cf01.pilot_blind.json'))
               and not os.path.exists(os.path.join(pil, 'cf01.pilot_labels.json')) and '0 passed, 0 stopped, 1 waiting' in textd, textd)
        pilot_gate.write_verdict(os.path.join(root, 'cf01'), 4, 3, 0, stp='T1', pilot_dir=pil, out=lambda s: None)
        code, texts = call(dry=True)
        expect('pilot gate: a STOP verdict (4 of 7 right) keeps them withheld and says what to do', 'as batch cf01_03' not in texts and 'fix the sheet tool, then re-pick the pilot with --changed' in texts, texts)
        pilot_gate.write_verdict(os.path.join(root, 'cf01'), 6, 1, 0, stp='T1', pilot_dir=pil, out=lambda s: None)
        code, text = call()
        expect('next: prints only the unassigned, unstored batches, 2 to a reader, --deep for code-first', 'reader 1:' in text and 'as batch cf01_02' in text and 'as batch cf01_03' in text
               and text.index('cf01_03') < text.index('reader 2:') and 'as batch cf01_04' in text and 'as batch cf01_01' not in text and '--deep' in text, text)
        expect('next: the role folder is its own reader with --role', 'as batch rl02_01' in text and '--role' in text and sum(1 for ln in text.splitlines() if ln.startswith('reader ')) == 3, text)
        expect('next: the role pick asks --ready --min-funcs 10 --min-reads 1 (and skips the unit already on the unstored sheet rl02_01)', any(a[:3] == ['read', 'pick', '--roles'] and '--ready' in a
               and a[a.index('--min-funcs') + 1] == '10' and a[a.index('--min-reads') + 1] == '1' and a[a.index('--skip-units') + 1] == '90' for a in calls), calls)
        code, text2 = call()
        expect('next: a second call prints no reader and lists the assigned, unstored batches', code == 0 and not any(ln.startswith('reader ') for ln in text2.splitlines()) and 'no new batch' in text2 and 'assigned, not stored yet (4)' in text2, text2)
        c = sqlite3.connect(db)
        c.execute("insert into unit_read(unit_id,purpose,confidence,batch,model,when_,system) values (2,'does a thing','medium','cf01_02','s','2026-01-03','menus')")
        c.commit()
        c.close()
        code, text3 = call()
        expect('next: a batch stored since is measured and leaves the assigned list', 'measure cf01_02' in text3 and 'assigned, not stored yet (3)' in text3 and not any(ln.startswith('reader ') for ln in text3.splitlines()), text3)
        code, text4 = call(dry=True, per_reader=1)
        expect('next --dry: stores nothing new', code == 0 and not any(ln.startswith('reader ') for ln in text4.splitlines()), text4)
        # S112 PILOTGATE: a passing verdict releases the rest; the same folder kind under the same stamp is not gated again; another stamp gates again; the effectiveness line counts the skipped
        expect('pilot gate: a PASS (6 of 7 right, 0 wrong) released batches 02+ (first call above printed them)', 'as batch cf01_02' in text and 'as batch cf01_04' in text, text)
        os.makedirs(os.path.join(root, 'cf07'))
        for nn in (1, 2):
            with open(os.path.join(root, 'cf07', '7%d.txt' % nn), 'w') as f:
                f.write('code-first sheet (unit 7): q\n')
            with open(os.path.join(root, 'cf07', 'batch_list_%02d' % nn), 'w') as f:
                f.write('7%d.txt\tunit 7%d\t10 B\tx\n' % (nn, nn))
        with open(batch_tool.verdict_path('cf07_01', gate), 'w') as f:
            f.write('GO\n')
        c = sqlite3.connect(db)
        c.execute("insert into unit_read(unit_id,purpose,confidence,batch,model,when_,system) values (71,'a thing','medium','cf07_01','s','2026-01-04','menus')")
        c.commit()
        c.close()
        c07 = [f for f in scan(root) if f['name'] == 'cf07'][0]
        code, text5 = call(changed=True)
        expect('pilot gate: another folder of the same kind passed under the same stamp is not gated again (cf07_02 printed without a verdict file of its own)', 'as batch cf07_02' in text5, text5)
        expect('effectiveness: the line counts the units skipped as unchanged and the tokens avoided (7 x 3600 B / 3.6 = 7000)', 'effectiveness pg: ' in text5 and '7 units skipped as unchanged' in text5 and '~7000 tokens avoided' in text5, text5)
        expect('pilot gate: another sheet-tool stamp is a new pilot (state none)', pilot_gate.state(c07, pil, 'T2') == 'none' and pilot_gate.state(c07, pil, 'T1') == 'open' and pilot_gate.state(scan(root)[0], pil, 'T2') == 'pass', pilot_gate.state(c07, pil, 'T2'))
        big = {'name': 'cf09', 'kind': 'cf', 'path': '', 'batches': [('cf09_01', 'l', ['%d.txt' % u for u in range(100, 115)])]}
        small = dict(big, name='cf10', batches=[('cf10_01', 'l', ['%d.txt' % u for u in range(200, 208)])])
        s1, s2 = pilot_gate.pilot_units(big), pilot_gate.pilot_units(big)
        expect('pilot sample: a 15-unit pilot samples 10 of its units, the same 10 on a re-run; an 8-unit pilot samples all 8',
               len(s1) == 10 and s1 == s2 and set(s1) <= set(range(100, 115)) and pilot_gate.pilot_units(small) == list(range(200, 208)), (s1, pilot_gate.pilot_units(small)))
        expect('pilot sample: the audit prompt says the real count', ' 10 units' in '\n'.join(pilot_gate.audit_prompt(big, pil)) and ' 8 units' in '\n'.join(pilot_gate.audit_prompt(small, pil)), pilot_gate.audit_prompt(big, pil))
        fin = pilot_gate.pick_final(list(range(1, 101)), set(range(1, 31)), 20, 'menus')
        expect('final audit: 20 units of the roled ones, none from an earlier sample, the same on a re-run', len(fin) == 20 and not set(fin) & set(range(1, 31))
               and fin == pilot_gate.pick_final(list(range(1, 101)), set(range(1, 31)), 20, 'menus'), fin)
        # the STORE gate and the verdict from the grader's own file
        g5 = {'name': 'cf05', 'kind': 'cf', 'path': os.path.join(d, 'cf05'), 'batches': [('cf05_01', 'l', ['%d.txt' % u for u in range(300, 312)]), ('cf05_02', 'l', ['400.txt']), ('cf05_03', 'l', ['401.txt'])]}
        os.makedirs(g5['path'])
        pilot_gate.write_gate(g5, pil)
        pilot_gate.write_blind(g5, pil)
        sample5 = pilot_gate.pilot_units(g5)
        rf = lambda b: pilot_gate.store_refusal(b, pil, 'T9')       # a stamp no earlier pass (cf01, T1) was made under
        expect('store gate: batch 02 of a gated folder is refused before a verdict, naming the verdict it needs; batch 01, an unknown folder and a name that is no batch always store',
               rf('cf05_02') and 'pilot-verdict cf05 --grades' in rf('cf05_02') and rf('role_cf05_03') and rf('cf05_01') is None and rf('cf99_02') is None and rf('rl88_01') is None and rf('b1') is None and rf('') is None, rf('cf05_02'))

        def grades(units, kinds, name):
            p = os.path.join(d, name)
            with open(p, 'w') as fh:
                json.dump([{'id': i, 'unit': u, 'grade': k} for i, (u, k) in enumerate(zip(units, kinds))], fh)
            return p
        msgs = []
        code = pilot_gate.verdict_from_grades('cf05', grades(sample5[:-1] + [999], ['RIGHT'] * 10, 'g_other.json'), pil, out=msgs.append, audit_db=db)
        expect('pilot-verdict: a grades file for another unit set is refused and records nothing', code == 2 and 'REFUSED' in msgs[-1] and rf('cf05_02'), msgs)
        code = pilot_gate.verdict_from_grades('cf05', grades(sample5, ['RIGHT'] * 7 + ['PARTLY'] * 2 + ['WRONG'] * 1, 'g_stop.json'), pil, out=msgs.append, audit_db=db)
        expect('pilot-verdict: the tool counts the grades itself (7 right of 10 = STOP) and the store keeps refusing', code == 1 and 'RIGHT 7, PARTLY 2, WRONG 1 of 10' in '\n'.join(msgs) and rf('cf05_02'), msgs)
        code = pilot_gate.verdict_from_grades('cf05', grades(sample5, ['RIGHT'] * 9 + ['PARTLY'], 'g_pass.json'), pil, out=msgs.append, audit_db=db)
        expect('pilot-verdict: 9 right, 1 partly passes: batch 02 and 03 now store, the verdict keeps the grades file hash', code == 0 and rf('cf05_02') is None and rf('cf05_03') is None
               and pilot_gate._load(pilot_gate.fname('cf05', 'pilot', pil)).get('grades_sha'), msgs)
        expect('pilot-verdict: a grade that is not RIGHT / PARTLY / WRONG is refused', pilot_gate.verdict_from_grades('cf05', grades(sample5, ['GOOD'] * 10, 'g_bad.json'), pil, out=msgs.append, audit_db=db) == 2, msgs)
        # through the real `q read store` (the hook in qread.main): batch 02 refused, batch 01 stored
        pil2 = os.path.join(d, 'pil2')
        pilot_gate.write_gate(dict(g5, name='cf08', path=os.path.join(d, 'cf08')), pil2)
        ans = os.path.join(d, 'a.txt')
        with open(ans, 'w') as fh:
            fh.write('## 2.txt\nunit: 2\npurpose: x | confidence: medium | because: b\nsystem: audio\nmissing: m\nlisting needed: no\n')
        res = {}
        for b in ('cf08_02', 'cf08_01'):
            res[b] = subprocess.run([sys.executable, '-I', Q, 'read', 'store', ans, '--batch', b, '--model', 'm', '--deep', '--db', os.path.join(d, 'e2e.db')],
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=dict(os.environ, WWE_PILOT_DIR=pil2))
        expect('q read store (real CLI): batch cf08_02 of a gated folder is refused before a verdict, batch cf08_01 stores',
               res['cf08_02'].returncode == 1 and 'REFUSED (pilot gate)' in res['cf08_02'].stdout and res['cf08_01'].returncode == 0 and 'blocks parsed 1' in res['cf08_01'].stdout, (res['cf08_02'].stdout[-200:], res['cf08_01'].stdout[-200:]))
        pilot_gate.write_gate(dict(g5, name='cf06', path=os.path.join(d, 'cf06')), pil)
        pilot_gate.write_verdict('cf06', 1, 0, 0, stp='T1', pilot_dir=pil, out=lambda s: None)
        expect('store gate: a STOP verdict keeps refusing (1 of 1 right passes, so plant 0 of 3)', pilot_gate.write_verdict('cf06', 0, 3, 0, stp='T1', pilot_dir=pil, out=lambda s: None) is False and rf('cf06_02') is not None, rf('cf06_02'))
        expect('pilot prompt names the tool\'s sample, labels and grades paths', all(x in '\n'.join(pilot_gate.audit_prompt(g5, pil)) for x in ('cf05.pilot_blind.json', 'cf05.pilot_labels.json', 'cf05.pilot_grades.json')), '')
        expect('S115 QBLIND: the audit prompt (pilot and final share _prompt) runs step 1 under the blind switch, not per-verb flags',
               'WWE_Q_BLIND=1' in '\n'.join(pilot_gate.audit_prompt(g5, pil)) and '--raw-names' not in '\n'.join(pilot_gate.audit_prompt(g5, pil)), '')
        expect('pilot gate: bar edge cases', pilot_gate.passes(17, 3, 0) and not pilot_gate.passes(16, 4, 0) and not pilot_gate.passes(17, 0, 2) and pilot_gate.passes(19, 0, 1) and not pilot_gate.passes(0, 0, 0), '')
    import triage_gate_selftest          # S115 TRIAGEGATE: next's hand-off refuses an untriaged gather; --page triages it; a single batch passes
    ok = triage_gate_selftest.cases() and ok
    expect('q runs: WWE_Q_TIMEOUT is set below the capped.py cap, so q.py (default 120 s) does not kill a long role pick',
           int(q_env()['WWE_Q_TIMEOUT']) > 120 and int(q_env()['WWE_Q_TIMEOUT']) < TIMEOUT_S, q_env().get('WWE_Q_TIMEOUT'))
    print('selftest ' + ('PASSED' if ok else 'FAILED'))
    return ok


def main(argv=None):
    a = sys.argv[1:] if argv is None else list(argv)
    if '--selftest' in a:
        return 0 if selftest() else 1
    import argparse
    ap = argparse.ArgumentParser(description='one call: measure, recount, pick, plan, print the reader prompts')
    ap.add_argument('prefix')
    ap.add_argument('--dir', required=True)
    ap.add_argument('--per-reader', type=int, default=2)
    ap.add_argument('--dry', action='store_true')
    ap.add_argument('--no-agent', action='store_true')
    ap.add_argument('--changed', action='store_true')
    ap.add_argument('--page', default=None, help='S115 TRIAGEGATE: the system page the pass serves: next triages its gathered folders from the functions it cites')
    ns = ap.parse_args(a)
    return next_run(ns.prefix, ns.dir, ns.per_reader, dry=ns.dry, with_agent=not ns.no_agent, changed=ns.changed, page=ns.page)


if __name__ == '__main__':
    sys.exit(main())
