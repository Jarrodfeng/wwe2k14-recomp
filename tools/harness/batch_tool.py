#!/usr/bin/env python3
r"""S111 BATCHTOOL (docs\research\s111\MAINSLOW.md fix 4): a batch of agent work is made by a tool, never by a hand-written brief.

  py -I tools\harness\batch_tool.py plan KIND --sheets DIR --expect N [--accept "WHO; WHEN; COST"] [--agent sheet-labeller] [--no-triage "WHY"]
  py -I tools\harness\batch_tool.py triage run|heads|import|apply|store|status KIND --sheets DIR ...   (S115 TRIAGE, tools\q\qtriage.py)
  py -I tools\harness\batch_tool.py measure KIND_NN [--min PCT=30] [--db read.s2.db] [--no-agent]
  py -I tools\harness\batch_tool.py --selftest

plan: DIR holds the lists `batch_list_NN` (one sheet per line, first tab column `UNIT.txt`; every `q read pick --out DIR` mode and `q ours sheet --queue` write them through
  tools\q\qbatches.py: PER_BATCH sheets and a byte budget a batch). The ORDER of the sheets across the lists is the pick's priority (S112 BATCHPRIO,
  tools\q\qprio.py: the system's entries / dispatchers, then units our code touches inside the reach, then units recent notes / claims cite, then the rest by call depth;
  each line's `tier N: ...` column says why), so batch 01, the pilot the blind audit grades, holds the priority spots; plan never reorders, and a
  hand-ordered unit list is not the way (`q read pick ... --order given` keeps a pick's own order, on purpose only). It prints each list's sheets and bytes, checks every
  list exists (at least one), is non-empty, and names sheets that exist in DIR, counts the units, and prints ONE line per batch for the agent type whose definition
  (.claude\agents\NAME.md) holds the instructions:    label batch_list_NN in DIR as batch KIND_NN
  The agent stores its answers under the batch name KIND_NN (`q read store ... --batch KIND_NN`). With more than one batch, ONLY the first line is printed until
  `measure` has printed GO for the first batch (the verdict is kept in out\harness\batch\KIND_NN.verdict of the main checkout); then every line is printed.
  S115 PILOTPLAN: plan is also the pilot gate of its folder (tools\harness\pilot_gate.py pilot_step, the code path `next` uses): with more than one batch it writes
  KIND.pilot_blind.json (the blind sample of the pilot batches, drawn as `next` draws it), KIND.gate.json (so `q read store --deep / --role` refuses KIND_02+) and, once the
  pilot batches are stored and measure printed GO, the audit prompt with KIND.pilot_labels.json (each sampled unit's best reading, qreadbest); the lines past the pilot are printed only when measure printed GO AND
  `batch_tool pilot-verdict KIND --grades PATH` passed (RIGHT >= 85 %, WRONG <= 1). A top-up folder (named tuNN, or whose sheets carry the TOP-UP head of
  tools\q\qreadtopup.py HEAD, whatever `q topup --out DIR` named it) is never a pilot; a folder named as KIND that is cfNN / rlNN
  is gated as `next` gates it (a kind that passed under the same sheet-tool stamp is open); any other gather is kind `plan` and gated on its own verdict only.
  S115 REACHGUARD (tools\harness\reach_guard.py): a multi-batch gather's plan states its expected unit count, `--expect N`, on its first plan (set once, kept in
  KIND.reach.json beside the verdicts). When the real reach (the units of the lists) is 2x the estimate or more, the batches past the pilot stay held until the plan
  carries `--accept "WHO; WHEN; COST"`; it prints the reach by family, the share inside the entries' own system against what shared dispatchers pulled in, and the
  projected cost (the pilot reader's tokens a unit x the units), and once GO and the pilot verdict would release the rest plan REFUSES (exit 3).
  S115 TRIAGE (tools\q\qtriage.py): a gather folder of code-first sheets (DIR\batch.txt present, more than one batch, not a top-up) is planned only
  once it is triaged: `batch_tool triage run` labels every unit core / touches / unrelated (library blocks and the entry functions' own walk by
  tool, the rest by the triage-labeller from the sheets' header lines), `triage apply` keeps core + touches in the lists. The hand-off refuses (plan
  exit 2) a gather with no triage.tsv, with pending units, or whose lists still hold an unrelated unit; `--no-triage "WHY"` passes it on purpose.
  S115 TRIAGEGATE: that check is tools\harness\triage_gate.py refusal, called by pilot_gate.pilot_step, the one hand-off of plan AND `next`.
measure: reads what the stored batch KIND_NN (unit_read.batch) did to the readings in read.s2.db: for each unit of the batch, the best reading BEFORE the batch's rows
  (tools\q\qreadbest.py's rule) against the best reading up to the batch's last row. Counted: units that were unknown / low (or unread) and are now medium / high with a
  stated purpose; units that had no page (`system`) and now have one. GO when the share of units improved by either is at least PCT (default 30), else STOP, with the numbers.
  It then prints what the batch's agent spent its calls on (tools\harness\tool_calls.py: the call kinds of the subagent whose prompt names `batch KIND_NN`), so the tool
  question is asked: a column of `q` calls a tool could have made is a tool to write before the next batch.
Exit: plan 0 / 2 (a list missing or empty, a sheet missing, no estimate, a bad --accept) / 3 (the reach holds the batches past the pilot); measure 0 GO / 1 STOP /
2 nothing stored. Stdlib only; 0 game runs."""
import argparse
import glob
import json
import os
import re
import sqlite3
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'q'))
sys.path.insert(0, HERE)
import qnames  # noqa: E402
import qreadbest  # noqa: E402

READ_DB = os.path.join(qnames.IDX, 'read.s2.db')
GATE_DIR = os.path.join(os.path.dirname(qnames.IDX), 'batch')
LIST = re.compile(r'^batch_list_(\d+)$')
STRONG = ('medium', 'high')


def read_list(path):
    """-> sheet file names of a batch list (first tab column of each non-empty line)"""
    with open(path, encoding='utf-8', errors='replace') as f:
        return [ln.split('\t')[0].strip() for ln in f if ln.strip()]


def check_lists(folder):
    """-> (batches [(nn, path, [sheets])], problems [text])"""
    if not os.path.isdir(folder):
        return [], ['sheets folder %s does not exist' % folder]
    found = sorted((m.group(1), os.path.join(folder, n)) for n in os.listdir(folder) for m in [LIST.match(n)] if m)
    if not found:
        return [], ['no batch_list_NN file in %s (write the lists first: `q read pick ... --out DIR`)' % folder]
    batches, problems = [], []
    for nn, p in found:
        sheets = read_list(p)
        if not sheets:
            problems.append('%s is empty' % os.path.basename(p))
            continue
        gone = [s for s in sheets if not os.path.isfile(os.path.join(folder, s))]
        if gone:
            problems.append('%s names %d sheet(s) missing from the folder (first: %s)' % (os.path.basename(p), len(gone), gone[0]))
        batches.append((nn, p, sheets))
    return batches, problems


def verdict_path(name, gate_dir=None):
    return os.path.join(gate_dir or GATE_DIR, name + '.verdict')


def sheet_bytes(folder, sheet):
    try:
        return os.path.getsize(os.path.join(folder, sheet))
    except OSError:
        return 0


def is_code_first(folder, batches):
    """S111 2026-11-29 (Jarrod: code reading on Opus low, labelling stays Sonnet): a folder of code-first sheets (qreadcodefirst: their first line
    starts `code-first sheet`) is read by the `code-reader` agent type, not the sheet-labeller"""
    for _nn, _p, sheets in batches[:1]:
        for s in sheets[:3]:
            try:
                with open(os.path.join(folder, s), encoding='utf-8', errors='replace') as fh:
                    if fh.readline().lower().startswith('code-first sheet'):
                        return True
            except OSError:
                pass
    return False


def is_screen_input(folder, batches):
    """S111 SCREENJOIN2: a folder of screen-input sheets (`q screens --input --sheet`: first line `screen-input sheet`) is read by the
    code-reader, which answers in the sheet's own Answer format and stores with `q screens --input --store FILE` (never `q read store`)"""
    for _nn, _p, sheets in batches[:1]:
        for s in sheets[:3]:
            try:
                with open(os.path.join(folder, s), encoding='utf-8', errors='replace') as fh:
                    if fh.readline().lower().startswith('screen-input sheet'):
                        return True
            except OSError:
                pass
    return False


def is_topup(folder, batches):
    """S115 PILOTPLAN review: a folder of top-up sheets (`q topup --out DIR`, any DIR name): the first line of its sheets is tools\\q\\qreadtopup.py HEAD
    (`code-first sheet (unit N) TOP-UP:`)"""
    import qreadtopup
    pre, post = qreadtopup.HEAD.split('%d', 1)
    rx = re.compile(re.escape(pre) + r'\d+' + re.escape(post.split(':', 1)[0] + ':'))
    for _nn, _p, sheets in batches[:1]:
        for s in sheets[:3]:
            try:
                with open(os.path.join(folder, s), encoding='utf-8', errors='replace') as fh:
                    if rx.match(fh.readline()):
                        return True
            except OSError:
                pass
    return False


def pilot_record(kind, folder, batches):
    """S115 PILOTPLAN: the folder record pilot_gate takes (as batch_next.scan makes it) for `plan KIND --sheets DIR`: name KIND, batches KIND_NN. Kind: tu for a top-up
    folder (tuNN, or TOP-UP sheets under any name: is_topup; never a pilot), cf / rl when the folder is cfNN / rlNN named as KIND (as `next` plans it), else `plan` (no other
    folder's verdict opens it)"""
    base = os.path.basename(os.path.normpath(folder))
    m = re.match(r'^(cf|rl|tu)\d+$', base)
    fk = 'tu' if (m and m.group(1) == 'tu') or is_topup(folder, batches) else m.group(1) if m and base == kind else 'plan'
    return {'name': kind, 'kind': fk, 'path': folder, 'batches': [('%s_%s' % (kind, nn), p, sheets) for nn, p, sheets in batches]}


def plan(kind, folder, agent=None, gate_dir=None, out=print, pilot=True, db=None, pilot_dir=None, stp=None, expect=None, accept=None, no_triage=None):
    batches, problems = check_lists(folder)
    for p in problems:
        out('batch_tool: PROBLEM: ' + p)
    if problems:
        out('batch_tool: plan refused: fix the lists first (no prompt printed)')
        return 2
    screen = is_screen_input(folder, batches)
    agent = agent or ('code-reader' if (screen or is_code_first(folder, batches)) else 'sheet-labeller')
    if screen:
        out('batch_tool: screen-input sheets: answer in each sheet\'s Answer format, write the answers to %s, store with '
            '`py tools\\q\\q.py screens --input --store %s --into %s` (the pilot copy, never db\\screens\\input_screens.json, until audited)'
            % (os.path.join(folder, 'answers_%s.txt' % kind), os.path.join(folder, 'answers_%s.txt' % kind), os.path.join(folder, 'input_%s.json' % kind)))
    n_units = sum(len(b[2]) for b in batches)
    out('batch_tool: %d batches, %d units (agent type %s)' % (len(batches), n_units, agent))
    for nn, p, sheets in batches:                    # S112 BATCHSPLIT: the sizes, so the main session sees what each labeller will read (limits: tools\q\qbatches.py)
        out('batch_tool:   %s: %d sheets, %d B' % (os.path.basename(p), len(sheets), sum(sheet_bytes(folder, s) for s in sheets)))
    rec = pilot_record(kind, folder, batches) if pilot and len(batches) > 1 else None
    reach = 'ok'
    if rec is not None and rec['kind'] != 'tu':     # S115 REACHGUARD: the estimate against the real reach (a top-up folder is no gather)
        import reach_guard
        reach = reach_guard.guard(kind, folder, batches, expect, accept, gate_dir or GATE_DIR, out)
        if reach == 'refuse':
            out('batch_tool: plan refused (no prompt printed)')
            return 2
    first = '%s_%s' % (kind, batches[0][0])
    go = False
    try:
        with open(verdict_path(first, gate_dir), encoding='utf-8') as f:
            go = f.readline().strip() == 'GO'
    except OSError:
        pass
    head, released, gated = 1, go, False
    if rec is not None:                              # S115 PILOTPLAN: the pilot files and the store gate, through the code path `next` uses
        import batch_next
        import pilot_gate
        db = db or READ_DB
        gs, npil = pilot_gate.pilot_step(rec, batch_next.stored_set(db), go, db, pilot_dir, stp, out, who='batch_tool', no_triage=no_triage)
        if gs == 'triage':                           # S115 TRIAGEGATE: the hand-off's triage check refused the gather (tools\harness\triage_gate.py)
            out('batch_tool: plan refused (no prompt printed)')
            return 2
        gated = gs != 'open'
        head, released = npil, go and gs in ('open', 'pass')
    held = released and reach == 'held'              # S115 REACHGUARD: GO and the pilot verdict would release the rest; the reach holds it
    released = released and not held
    shown = batches if (released or len(batches) == 1) else batches[:head]
    for nn, p, sheets in shown:
        out('%s: label %s in %s as batch %s_%s   (%d units)' % (agent, os.path.basename(p), folder, kind, nn, len(sheets)))
    if len(shown) < len(batches):
        out('batch_tool: %d prompts withheld until `py -I tools\\harness\\batch_tool.py measure %s` prints GO for the first batch%s' % (len(batches) - len(shown), first,
            ' AND `py -I tools\\harness\\batch_tool.py pilot-verdict %s --grades PATH` passes (the blind audit of the pilot)' % kind if gated else '')
            + (' AND the reach is accepted (`--accept`)' if reach == 'held' else ''))
    if held:
        out(reach_guard.refused(kind, folder))
        return 3
    return 0


def measure_rows(db, batch):
    """-> (units, per-unit [(uid, before, after)]); before / after are the best readings (dicts) or None"""
    c = sqlite3.connect('file:%s?mode=ro' % db.replace('\\', '/'), uri=True)
    try:
        allrows = qreadbest.rows(c)
    finally:
        c.close()
    per = {}
    for r in allrows:
        per.setdefault(r['unit_id'], []).append(r)
    res = []
    for uid, rs in sorted(per.items()):
        mine = [r for r in rs if r['batch'] == batch]
        if not mine:
            continue
        lo, hi = min(r['id'] for r in mine), max(r['id'] for r in mine)
        pre = [r for r in rs if r['id'] < lo]
        upto = [r for r in rs if r['id'] <= hi]
        b = qreadbest._with_system(qreadbest.ranked(pre)) if pre else None
        res.append((uid, b, qreadbest._with_system(qreadbest.ranked(upto))))
    return res


def weak(r):
    return r is None or r.get('confidence') not in STRONG or (r.get('purpose') or '').strip().lower().startswith('unknown')


def judge(rows, min_pct):
    n = len(rows)
    up = sum(1 for _u, b, a in rows if weak(b) and not weak(a))
    paged = sum(1 for _u, b, a in rows if not (b or {}).get('system') and a.get('system'))

    def deeped(b, a):        # S111 READ100: a unit whose best reading becomes code-backed (stored --deep, medium / high) gained, even at the same confidence
        return not (b or {}).get('deep') and bool(a.get('deep')) and not weak(a)
    code = sum(1 for _u, b, a in rows if deeped(b, a))

    def roled(b, a):         # S111 UNITROLE: a big unit whose purpose now comes from a role reading (qreadbest.purpose_rule) gained what the role sheet asked for;
        if a.get('purpose_part') is None:       # a RE-READ counts when its role became the purpose in place of an older role (another purpose_from row)
            return False
        return (b or {}).get('purpose_part') is None or (b or {}).get('purpose_from') != a.get('purpose_from')
    role = sum(1 for _u, b, a in rows if roled(b, a))
    either = sum(1 for _u, b, a in rows if (weak(b) and not weak(a)) or (not (b or {}).get('system') and a.get('system')) or deeped(b, a) or roled(b, a))
    unread = sum(1 for _u, b, _a in rows if b is None)
    pct = 100.0 * either / n if n else 0.0
    return {'units': n, 'unread_before': unread, 'weak_to_strong': up, 'got_page': paged, 'became_code_read': code, 'got_role': role, 'improved': either, 'pct': pct,
            'go': n > 0 and pct >= min_pct}


def func_cited(db, batch, units):
    """{unit} of `units` with >= 1 function whose code a reading OF THIS BATCH cites (qreadfunc evidence rule); None when no function rows exist"""
    try:
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'q'))
        import qreadfunc
        c = sqlite3.connect('file:%s?mode=ro' % db.replace('\\', '/'), uri=True)
        try:
            issued = qreadfunc.load(c)
            if not issued:
                return None
            reads = qreadfunc.reads_by_unit(c)
        finally:
            c.close()
    except Exception:
        return None
    out = set()
    for u in units:
        mine = [r for r in reads.get(u, []) if r.get('batch') == batch]
        if mine and issued.get(u) and qreadfunc.funcs_read(issued[u], mine):
            out.add(u)
    return out


def agent_calls(batch, limit_sessions=6):
    """the call kinds of the newest subagent whose first prompt names `batch NAME` (tools\\harness\\tool_calls.py), or None"""
    import tool_calls
    sessions = sorted(glob.glob(os.path.join(tool_calls.ROOT, '*', 'subagents')), key=os.path.getmtime, reverse=True)[:limit_sessions]
    pat = re.compile(r'label batch_list_\d+ in \S+ as batch %s\b' % re.escape(batch))      # the plan's own prompt line, not any text that mentions the name
    for folder in sessions:
        for f in sorted(glob.glob(os.path.join(folder, 'agent-*.jsonl')), key=os.path.getmtime, reverse=True):
            try:
                with open(f, encoding='utf-8', errors='replace') as fh:
                    head = fh.read(20000)
            except OSError:
                continue
            if pat.search(head):
                name, kinds, per_msg, cut, edits, md, pv = tool_calls.audit(f)
                return name, kinds, len(per_msg), cut
    return None


def measure(batch, min_pct=30.0, db=None, gate_dir=None, with_agent=True, out=print):
    db = db or READ_DB
    if not os.path.exists(db):
        out('batch_tool: no read store at %s' % db)
        return 2
    planned = batch                                         # the plan's name: the verdict is written under it
    rows = measure_rows(db, batch)
    if not rows and not batch.startswith('role_'):        # S111 UNITROLE: `q read store --role` stores a role sheet's answer as role_NAME (qreadrole.role_batch)
        rows = measure_rows(db, 'role_' + batch)
        if rows:
            batch = 'role_' + batch
    if not rows:
        out('batch_tool: nothing stored under batch %s (the agent stores with `q read store ... --batch %s`)' % (batch, batch))
        return 2
    j = judge(rows, min_pct)
    fc = func_cited(db, batch, [u for u, _b, _a in rows])
    if fc is not None:
        # S111 2026-11-29 (r100p_01 measured STOP 0 % while its readings were real): a PART batch reads a few functions of a big unit, which only
        # counts as read once all its parts land. Its gain is a unit with at least one function whose code this batch's readings cite (qreadfunc).
        j['func_cited'] = len(fc)
        new = [u for u, b, a in rows if u in fc and not ((weak(b) and not weak(a)) or (not (b or {}).get('system') and a.get('system')))]
        j['improved'] += len(new)
        j['pct'] = 100.0 * j['improved'] / j['units'] if j['units'] else 0.0
        j['go'] = j['units'] > 0 and j['pct'] >= min_pct
        out('measure %s: %d of %d units have a function whose code this batch cites (part sheets, qreadfunc)' % (batch, len(fc), j['units']))
    out('measure %s: %d units; %d unread before; %d went from unknown / low to medium / high; %d got a page; %d became read in code (deep); %d got their role (role sheets); %d improved = %.0f %% (threshold %.0f %%)'
        % (batch, j['units'], j['unread_before'], j['weak_to_strong'], j['got_page'], j['became_code_read'], j['got_role'], j['improved'], j['pct'], min_pct))
    out('%s: %.0f %% of the units improved %s %.0f %%' % ('GO' if j['go'] else 'STOP', j['pct'], 'at or above' if j['go'] else 'under', min_pct))
    os.makedirs(gate_dir or GATE_DIR, exist_ok=True)
    with open(verdict_path(planned, gate_dir), 'w', encoding='utf-8', newline='\n') as f:
        f.write('%s\n%s %s\n' % ('GO' if j['go'] else 'STOP', time.strftime('%Y-%m-%d %H:%M'), json.dumps(j)))
    if with_agent:
        ac = agent_calls(planned)
        if ac is None:
            out('agent calls: no subagent transcript names `batch %s` (the prompt line is `label batch_list_NN in DIR as batch %s`)' % (batch, batch))
        else:
            name, kinds, replies, cut = ac
            out('agent %s spent %d calls in %d replies: %s%s' % (name, sum(kinds.values()), replies, ', '.join('%s %d' % kv for kv in kinds.most_common(8)),
                                                               '; %d q outputs cut by head / tail' % cut if cut else ''))
            out('tool question: every `q ...` / `shell grep` / `script run` call above that fetches the same fact for each sheet is a tool to write before the next batch')
    return 0 if j['go'] else 1


# ---------------------------------------------------------------------------------------------------------------------------------- selftest
def selftest():
    ok = True

    def expect(name, cond, detail=''):
        nonlocal ok
        print('%s  %s%s' % ('ok  ' if cond else 'FAIL', name, '' if cond else '   <- ' + str(detail)))
        ok = ok and bool(cond)

    def collect(fn, *a, **k):
        buf = []
        code = fn(*a, out=buf.append, **k)
        return code, '\n'.join(buf)

    with tempfile.TemporaryDirectory() as d:
        gate = os.path.join(d, 'gate')
        import pilot_gate                          # S115 PILOTPLAN: plan writes pilot files: into the temp folder, never out\readaudit
        pilot_gate.PILOT_DIR = os.path.join(d, 'pil')
        globals()['READ_DB'] = os.path.join(d, 'none.db')
        # plan: a missing folder, no lists, an empty list, a missing sheet
        code, text = collect(plan, 'k', os.path.join(d, 'nope'), gate_dir=gate)
        expect('plan: a missing sheets folder is refused', code == 2 and 'does not exist' in text and 'as batch' not in text, text)
        os.makedirs(os.path.join(d, 's'))
        code, text = collect(plan, 'k', os.path.join(d, 's'), gate_dir=gate)
        expect('plan: no batch_list is refused', code == 2 and 'no batch_list_NN' in text, text)
        for nn, n in (('01', 3), ('02', 2)):
            for i in range(n):
                open(os.path.join(d, 's', '%s%d.txt' % (nn, i)), 'w').write('sheet\n')
        with open(os.path.join(d, 's', 'batch_list_01'), 'w') as f:
            f.write(''.join('01%d.txt\tunit 1%d\t10 B\tweak\n' % (i, i) for i in range(3)))
        open(os.path.join(d, 's', 'batch_list_02'), 'w').write('\n')
        code, text = collect(plan, 'k', os.path.join(d, 's'), gate_dir=gate)
        expect('plan: an empty list is refused and no prompt is printed', code == 2 and 'batch_list_02 is empty' in text and 'as batch' not in text, text)
        with open(os.path.join(d, 's', 'batch_list_02'), 'w') as f:
            f.write('020.txt\tu\t1 B\tweak\nmissing.txt\tu\t1 B\tweak\n')
        code, text = collect(plan, 'k', os.path.join(d, 's'), gate_dir=gate)
        expect('plan: a list naming a sheet that is absent is refused', code == 2 and 'missing from the folder (first: missing.txt)' in text, text)
        with open(os.path.join(d, 's', 'batch_list_02'), 'w') as f:
            f.write('020.txt\tu\t1 B\tweak\n021.txt\tu\t1 B\tweak\n')
        code, text = collect(plan, 'k', os.path.join(d, 's'), gate_dir=gate, expect=5)
        expect('plan: counts the units and prints ONLY the first prompt before a GO', code == 0 and '2 batches, 5 units' in text and 'as batch k_01' in text and 'as batch k_02' not in text
               and '1 prompts withheld' in text, text)
        expect('plan: prints the sheets and bytes of every list (S112)', 'batch_list_01: 3 sheets, ' in text and 'batch_list_02: 2 sheets, ' in text, text)

        # measure on a planted store
        db = os.path.join(d, 'read.db')
        c = sqlite3.connect(db)
        c.execute('create table unit_read(id integer primary key, unit_id, purpose, confidence, because, missing, listing_needed, batch, model, when_, system, fun, verdict, v_note, v_source, v_when)')

        def put(unit, conf, batch, system='', purpose='does a thing'):
            c.execute('insert into unit_read(unit_id,purpose,confidence,batch,model,when_,system) values (?,?,?,?,?,?,?)', (unit, purpose, conf, batch, 'sonnet', '2026-01-01 00:00:00', system))
        for u in range(1, 11):                       # GO batch: 10 units; 5 go low -> medium, of which 3 also get a page
            put(u, 'low', 'old')
        for u in range(1, 6):
            put(u, 'medium', 'go_01', system='menus' if u <= 3 else '')
        for u in range(11, 21):                      # STOP batch: 10 units, one improves
            put(u, 'low', 'old')
            put(u, 'medium' if u == 11 else 'low', 'stop_01', purpose='does a thing' if u == 11 else 'unknown')
        c.commit()
        c.close()
        code, text = collect(measure, 'go_01', db=db, gate_dir=gate, with_agent=False)
        expect('measure: GO with the numbers (5 of 5 improved from low / 3 got a page = 100 %)', code == 0 and 'GO: 100 %' in text and '5 went from unknown / low' in text and '3 got a page' in text, text)
        code, text = collect(measure, 'stop_01', db=db, gate_dir=gate, with_agent=False)
        expect('measure: STOP when 1 of 10 improved (10 % under 30 %)', code == 1 and 'STOP: 10 %' in text and '1 went from unknown / low' in text, text)
        code, text = collect(measure, 'nothing_01', db=db, gate_dir=gate, with_agent=False)
        expect('measure: a batch with no stored rows exits 2', code == 2 and 'nothing stored' in text, text)
        # S111 READ100: a deep batch over units that already had medium readings gains by becoming code-backed (it measured STOP 0 % before)
        med = {'confidence': 'medium', 'purpose': 'x', 'system': 'p'}
        jd = judge([(u, dict(med), dict(med, deep=1)) for u in range(10)], 30.0)
        jn = judge([(u, dict(med), dict(med)) for u in range(10)], 30.0)
        jl = judge([(u, dict(med), dict(med, deep=1, confidence='low')) for u in range(10)], 30.0)
        expect('measure: units that became deep-read (medium) count as improved', jd['go'] and jd['became_code_read'] == 10, jd)
        expect('measure: the same readings without --deep do not', not jn['go'] and jn['became_code_read'] == 0, jn)
        expect('measure: a LOW deep reading does not count', jl['became_code_read'] == 0, jl)
        # S111 UNITROLE: a role batch leaves `best` (the part reading) as it was; its gain is the unit's purpose now coming from the role reading
        jr = judge([(u, dict(med, purpose_part=None), dict(med, purpose_part='x', purpose='the menu layout system')) for u in range(10)], 30.0)
        js = judge([(u, dict(med, purpose_part='x'), dict(med, purpose_part='x')) for u in range(10)], 30.0)
        expect('measure: units whose purpose now comes from a role reading count as improved', jr['go'] and jr['got_role'] == 10, jr)
        expect('measure: a unit that already had its role does not count again', not js['go'] and js['got_role'] == 0, js)
        jx = judge([(u, dict(med, purpose_part='x', purpose_from=10 + u), dict(med, purpose_part='x', purpose_from=100 + u)) for u in range(10)], 30.0)
        expect('measure: a re-read whose role replaced the older role as the purpose counts (S111: role re-reads measured 0 %)', jx['go'] and jx['got_role'] == 10, jx)
        code, text = collect(plan, 'k', os.path.join(d, 's'), gate_dir=gate)
        expect('plan: after a STOP (or no verdict for k_01) the rest stays withheld', 'as batch k_02' not in text, text)
        with open(verdict_path('k_01', gate), 'w') as f:
            f.write('GO\n')
        code, text = collect(plan, 'k', os.path.join(d, 's'), gate_dir=gate)
        expect('plan: a GO alone does not release batch 02 (S115 PILOTPLAN: the pilot verdict is missing)', code == 0 and 'as batch k_02' not in text and 'pilot-verdict k' in text, text)
        pilot_gate.write_verdict('k', 3, 0, 0, pilot_dir=pilot_gate.PILOT_DIR, out=lambda s: None)
        code, text = collect(plan, 'k', os.path.join(d, 's'), gate_dir=gate)
        expect('plan: after a GO and a passing pilot verdict every prompt is printed', code == 0 and 'as batch k_01' in text and 'as batch k_02' in text and 'withheld' not in text, text)
        import plan_pilot_selftest                 # S115 PILOTPLAN: plan on a `q read pick --from` gather writes the pilot files and the store gate
        plan_pilot_selftest.cases(expect, collect, d)
        import reach_guard_selftest                # S115 REACHGUARD: the planted twin (estimate 400, reach 3955 refused; accepted or 600 passes)
        reach_guard_selftest.cases(expect, collect, d)
    print('selftest ' + ('PASSED' if ok else 'FAILED'))
    return ok


def main(argv=None):
    a = sys.argv[1:] if argv is None else argv
    if '--selftest' in a:
        return 0 if selftest() else 1
    ap = argparse.ArgumentParser(description='plan and measure batches of agent work')
    sub = ap.add_subparsers(dest='cmd', required=True)
    p = sub.add_parser('plan', help='one reader prompt per batch_list_NN of a pick; the lists come in priority order (S112 BATCHPRIO, tools\\q\\qprio.py: '
                                    'entries / dispatchers > ours in the reach > cited > rest by depth; the tier column of each line), plan never reorders')
    p.add_argument('kind')
    p.add_argument('--sheets', required=True)
    p.add_argument('--agent', default=None, help='default: code-reader for code-first sheets, else sheet-labeller')
    p.add_argument('--expect', type=int, default=None, help='S115 REACHGUARD: the plan\'s expected unit count (required on the first plan of a multi-batch gather; set once)')
    p.add_argument('--accept', default=None, help='S115 REACHGUARD: "WHO; WHEN; COST": who accepted a reach of 2x the estimate or more, when, the projected cost')
    p.add_argument('--no-triage', default=None, help='S115 TRIAGE: "WHY": plan a gather folder that was not triaged, on purpose')
    m = sub.add_parser('measure')
    m.add_argument('batch')
    m.add_argument('--min', type=float, default=30.0)
    m.add_argument('--db', default=None)
    m.add_argument('--no-agent', action='store_true')
    nx = sub.add_parser('next', help='S111 PIPELINE: one call = measure, recount, pick, plan, print the reader prompts (tools\\harness\\batch_next.py)')
    nx.add_argument('prefix')
    nx.add_argument('--dir', required=True)
    nx.add_argument('--per-reader', type=int, default=2)
    nx.add_argument('--dry', action='store_true')
    nx.add_argument('--no-agent', action='store_true')
    nx.add_argument('--changed', action='store_true', help='S112 PILOTGATE: the role pick re-picks a unit with a role reading only when its sheet facts changed')
    pv = sub.add_parser('pilot-verdict', help='S112 PILOTGATE: the blind audit grade of a folder\'s pilot batch (tools\\harness\\pilot_gate.py); PASS releases its batches 02+')
    pv.add_argument('folder')
    pv.add_argument('--grades', required=True, help='the grader\'s file [{"unit","grade"}]: the tool counts it itself over exactly its sample (FOLDER.pilot_blind.json)')
    fv = sub.add_parser('final-verdict', help='S112 PILOTGATE: record the system grade over the final-audit sample (no bar)')
    fv.add_argument('page')
    fv.add_argument('--grades', required=True)
    fa = sub.add_parser('final-audit', help='S112 PILOTGATE: a blind sample (default 20 units) over the page\'s current role readings, for the final grade of a system')
    fa.add_argument('page')
    fa.add_argument('--n', type=int, default=20)
    sub.add_parser('topup', help='S112 LISTINGTOPUP: = `q topup ...` (tools\\q\\qreadtopup.py): the top-up sheets (full listing) of readings that say listing needed', add_help=False)
    sub.add_parser('triage', help='S115 TRIAGE: run|heads|import|apply|store|status KIND --sheets DIR: the relevance triage of a gather (tools\\q\\qtriage.py)', add_help=False)
    if a and a[0] == 'topup':
        import qreadtopup
        return qreadtopup.main(a[1:])
    if a and a[0] == 'triage':
        import qtriage
        return qtriage.main(a[1:])
    ns = ap.parse_args(a)
    if ns.cmd == 'final-audit':
        import pilot_gate
        return pilot_gate.final_audit(ns.page, ns.n)
    if ns.cmd == 'pilot-verdict':
        import pilot_gate
        return pilot_gate.verdict_from_grades(ns.folder, ns.grades)
    if ns.cmd == 'final-verdict':
        import pilot_gate
        return pilot_gate.final_verdict(ns.page, ns.grades)
    if ns.cmd == 'next':
        import batch_next
        return batch_next.next_run(ns.prefix, ns.dir, ns.per_reader, dry=ns.dry, with_agent=not ns.no_agent, changed=ns.changed)
    if ns.cmd == 'plan':
        return plan(ns.kind, ns.sheets, ns.agent, expect=ns.expect, accept=ns.accept, no_triage=ns.no_triage)
    return measure(ns.batch, ns.min, ns.db, with_agent=not ns.no_agent)


if __name__ == '__main__':
    sys.exit(main())
