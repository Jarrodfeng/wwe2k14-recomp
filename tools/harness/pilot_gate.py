r"""S112 PILOTGATE (Jarrod, 2026-11-29: "Ensure these mistakes don't happen again ... Optimized, always"): a NEW role / code-first folder is piloted by its batch 01 and the rest
stays withheld until BOTH `measure` printed GO and a blind audit of the pilot passed. Used by tools\harness\batch_next.py; the verdict is written by
  py -I tools\harness\batch_tool.py pilot-verdict FOLDER --grades PATH        (FOLDER = its name, e.g. rl03, or its path; the tool counts the grader's file itself, which must
                                                                              grade EXACTLY the tool's sample, one RIGHT / PARTLY / WRONG per unit; no typed counts)
  q read store ... --role / --deep REFUSES batch 02+ of a gated folder (FOLDER.gate.json, written by `batch_tool next` or `batch_tool plan`) until that verdict passes: store_refusal. Batch 01 and a batch
  name with no gate file always store. `batch_tool final-audit PAGE` / `final-verdict PAGE --grades PATH` do the same for the 20-unit grade of a system (a record, no bar).

Files (OUT\readaudit of the main checkout, `pilot_dir` in the functions):
  FOLDER.pilot_blind.json   {"folder", "kind", "batch", "units": [pilot batch unit ids]}            written by `batch_tool next` when it first shows the folder's batch 01
                            (S115 PILOTPLAN: also by `batch_tool plan KIND --sheets DIR`, FOLDER = KIND, for a `q read pick --from` gather; both through pilot_step)
  FOLDER.pilot_labels.json  {"unit id": purpose}   of those units: each one's BEST reading (tools\q\qreadbest.py best_row, as final_audit), rewritten each time the audit
                            prompt prints (S115 PILOTPLAN review: the verifier's correction batch and the top-ups stored after the reader's are what the auditor grades)
  FOLDER.pilot.json         {"right","partly","wrong","n","pass","kind","stamp","when","path"}     the verdict. PASS = RIGHT >= 85 % of the graded units and WRONG <= 1
S112 LISTINGTOPUP: pilot-verdict and final-audit are REFUSED while a unit of the pilot batches / of the page says `listing needed: yes` and is not read at full listing
(tools\q\qreadtopup.py: its top-up sheet, the full decomp, comes first; `batch_tool next` picks it as a tuNN folder).
A folder kind (cf / rl) whose pilot passed under the SAME sheet-tool stamp (sha1 of tools\q\qreadrole*.py + qreadparts.py) is not gated again; any edit of those files makes
the next folder of that kind a pilot again.
"""
import glob
import hashlib
import json
import os
import random
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'q'))
import qnames  # noqa: E402

PILOT_DIR = os.environ.get('WWE_PILOT_DIR') or os.path.join(qnames.MAIN, 'out', 'readaudit')       # the env var is for the selftests
QDIR = os.path.normpath(os.path.join(HERE, '..', 'q'))
BAR_RIGHT, BAR_WRONG = 0.85, 1
READ_DB = os.path.join(qnames.IDX, 'read.s2.db')


def topup_refusal(blind, db=None):
    """S112 LISTINGTOPUP: the refusal text while a unit of the pilot batches (or of the sample) says `listing needed: yes` and is not read at full listing yet
    (tools\\q\\qreadtopup.py), else None"""
    import qreadtopup
    db = db or READ_DB
    if not os.path.exists(db):
        return None
    c = sqlite3.connect('file:%s?mode=ro' % db.replace('\\', '/'), uri=True)
    try:
        us = {int(u) for u in blind.get('units', [])} | qreadtopup.batch_units(c, blind.get('batches') or [blind.get('batch')])
        return qreadtopup.gate_text(qreadtopup.blocking(c, us), 'the pilot of %s' % blind.get('folder'))
    except sqlite3.OperationalError:
        return None
    finally:
        c.close()


def stamp(qdir=None):
    """the sheet tool stamp: sha1 of qreadrole*.py and qreadparts.py (names and bytes)"""
    qdir = qdir or QDIR
    h = hashlib.sha1()
    for p in sorted(glob.glob(os.path.join(qdir, 'qreadrole*.py')) + glob.glob(os.path.join(qdir, 'qreadparts.py'))):
        if p.endswith('_selftest.py'):
            continue
        h.update(os.path.basename(p).encode() + b'\0')
        with open(p, 'rb') as f:
            h.update(f.read())
    return h.hexdigest()[:12]


def fname(folder, what, pilot_dir=None):
    return os.path.join(pilot_dir or PILOT_DIR, '%s.%s.json' % (os.path.basename(os.path.normpath(folder)), what))


def _load(p):
    try:
        with open(p, encoding='utf-8') as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def passes(right, partly, wrong):
    n = right + partly + wrong
    return n > 0 and right >= BAR_RIGHT * n and wrong <= BAR_WRONG


def read_grades(path, blind_units):
    """-> (counts {RIGHT, PARTLY, WRONG}, sha1 of the file) of a grader's file [{unit, grade, ...}]; ValueError when its unit set is not EXACTLY blind_units (one grade each) or a grade is not RIGHT / PARTLY / WRONG"""
    with open(path, 'rb') as f:
        raw = f.read()
    g = json.loads(raw.decode('utf-8'))
    if not isinstance(g, list):
        raise ValueError('the grades file must be a JSON list of {"unit", "grade"}')
    units = [int(x['unit']) for x in g]
    if len(units) != len(set(units)) or set(units) != set(int(u) for u in blind_units):
        raise ValueError('the grades file covers units %s, the tool\'s sample is %s: grade EXACTLY the sample, one grade each' % (sorted(set(units)), sorted(int(u) for u in blind_units)))
    cnt = {'RIGHT': 0, 'PARTLY': 0, 'WRONG': 0}
    for x in g:
        k = str(x.get('grade', '')).strip().upper()
        if k not in cnt:
            raise ValueError('unit %s: grade %r is not RIGHT / PARTLY / WRONG' % (x.get('unit'), x.get('grade')))
        cnt[k] += 1
    return cnt, hashlib.sha1(raw).hexdigest()[:16]


def import_notes(grades, out=print, db=None):
    """S112 AUDITFEED: the PARTLY / WRONG grades of the file become audit notes of the read store (tools\\q\\qreadaudit.py), read once by the next role sheet of the unit"""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'q'))
    try:
        import qreadaudit
        r = qreadaudit.import_file(grades, db=db)
        out('audit-notes: %d PARTLY / WRONG grades stored for the next role sheets (%d new)' % (r['new'] + r['have'], r['new']))
    except Exception as e:      # the verdict is recorded already; a store that cannot be written is said, not hidden
        out('audit-notes: NOT imported: %s' % e)


def verdict_from_grades(folder, grades, pilot_dir=None, out=print, audit_db=None):
    """`batch_tool pilot-verdict FOLDER --grades PATH`: counts the grader's file itself over the tool's sample (FOLDER.pilot_blind.json) and records the verdict -> 0 pass, 1 stop, 2 refused"""
    blind = _load(fname(folder, 'pilot_blind', pilot_dir))
    if not blind:
        out('pilot-verdict: no %s: the tool has not written this folder\'s sample (run `batch_tool next` first)' % fname(folder, 'pilot_blind', pilot_dir))
        return 2
    why = topup_refusal(blind, audit_db)        # audit_db: the read store (its audit_note table gets the notes below)
    if why:
        out('pilot-verdict: REFUSED: %s' % why)
        return 2
    try:
        cnt, sha = read_grades(grades, blind['units'])
    except (ValueError, KeyError, TypeError, OSError) as e:
        out('pilot-verdict: REFUSED: %s' % e)
        return 2
    ok = write_verdict(folder, cnt['RIGHT'], cnt['PARTLY'], cnt['WRONG'], pilot_dir=pilot_dir, out=out, grades_sha=sha)
    import_notes(grades, out, audit_db)
    return 0 if ok else 1


def final_verdict(page, grades, pilot_dir=None, out=print, audit_db=None):
    """`batch_tool final-verdict PAGE --grades PATH`: records the system's grade over the final sample (no bar: a record) -> 0, 2 refused"""
    name = re.sub(r'\W+', '_', page)
    blind = _load(fname(name, 'final_blind', pilot_dir))
    if not blind:
        out('final-verdict: no %s: run `batch_tool final-audit %s` first' % (fname(name, 'final_blind', pilot_dir), page))
        return 2
    try:
        cnt, sha = read_grades(grades, blind['units'])
    except (ValueError, KeyError, TypeError, OSError) as e:
        out('final-verdict: REFUSED: %s' % e)
        return 2
    n = sum(cnt.values())
    rec = dict(right=cnt['RIGHT'], partly=cnt['PARTLY'], wrong=cnt['WRONG'], n=n, pct_right=round(100.0 * cnt['RIGHT'] / n, 1), grades_sha=sha, stamp=stamp(), when=time.strftime('%Y-%m-%d %H:%M'), page=page)
    with open(fname(name, 'final', pilot_dir), 'w', encoding='utf-8', newline='\n') as f:
        json.dump(rec, f, indent=1, sort_keys=True)
    out('final-verdict %s: RIGHT %d, PARTLY %d, WRONG %d of %d = %.1f %% right (recorded in %s)' % (page, cnt['RIGHT'], cnt['PARTLY'], cnt['WRONG'], n, rec['pct_right'], fname(name, 'final', pilot_dir)))
    import_notes(grades, out, audit_db)
    return 0


GATE_RX = re.compile(r'^(?:role_)?(\w+?)_(\d+)$')      # S115 PILOTPLAN: any NAME_NN (a plan KIND as well as cfNN / rlNN); a NAME with no NAME.gate.json is not gated


def write_gate(f, pilot_dir=None):
    """FOLDER.gate.json: the record the store gate finds a batch's folder by (batch names are FOLDER_NN)"""
    os.makedirs(pilot_dir or PILOT_DIR, exist_ok=True)
    with open(fname(f['name'], 'gate', pilot_dir), 'w', encoding='utf-8', newline='\n') as fh:
        json.dump({'folder': f['name'], 'kind': f['kind'], 'path': os.path.abspath(f['path']), 'n_batches': len(f['batches']), 'n_pilot': n_pilot(f)}, fh)


def store_refusal(batch, pilot_dir=None, stp=None):
    """the `q read store` gate: None when the batch may be stored, else the refusal text. Batch 01 (the pilot) and a batch name the gate does not know (no FOLDER.gate.json) always store;
    batch 02+ of a folder whose pilot has no passing verdict yet (state none / stop) is refused"""
    m = GATE_RX.match(batch or '')
    if not m or int(m.group(2)) <= 1:
        return None
    g = _load(fname(m.group(1), 'gate', pilot_dir))
    if not g or int(m.group(2)) <= int(g.get('n_pilot', 1)):      # a pilot batch always stores
        return None
    f = {'name': g['folder'], 'kind': g['kind'], 'path': g['path'], 'batches': [None] * int(g.get('n_batches', 2))}
    st = state(f, pilot_dir, stp)
    if st in ('open', 'pass'):
        return None
    return ('REFUSED (pilot gate): batch %s is batch %s of folder %s, whose pilot (batch 01) has %s. Nothing stored. Needed: %s with a passing grade, written by '
            '`py -I tools\\harness\\batch_tool.py pilot-verdict %s --grades %s` (grade the tool\'s blind sample %s).' %
            (batch, m.group(2), g['folder'], 'a STOP verdict (fix the sheet tool, then re-pick the pilot with --changed)' if st == 'stop' else 'no audit verdict yet',
             fname(g['folder'], 'pilot', pilot_dir), g['folder'], fname(g['folder'], 'pilot_grades', pilot_dir), fname(g['folder'], 'pilot_blind', pilot_dir)))


def pilot_step(f, stored, go, db, pilot_dir=None, stp=None, out=print, who='batch_next', no_triage=None):
    """S115 PILOTPLAN: the pilot part of one folder, ONE code path for `batch_tool next` (each cfNN / rlNN folder of a page) and `batch_tool plan KIND --sheets DIR`
    (a `q read pick --from` gather, f['name'] = KIND). f = {name, kind, path, batches [(batch name, list path, [sheets])]}; stored = {stored batch names};
    go = measure printed GO for batch 01. Unless the folder is open (state): writes FOLDER.gate.json and FOLDER.pilot_blind.json, the labels once every pilot batch is
    stored, says a STOP, and prints the blind audit prompt once the pilot is stored and GO (held while a pilot unit waits for its top-up, tools\\harness\\batch_topup.py)
    -> (state, n_pilot). S115 TRIAGEGATE: an untriaged gather (tools\\harness\\triage_gate.py refusal) -> ('triage', 0): hand out NO batch of it"""
    import triage_gate
    why = triage_gate.refusal(f, no_triage)
    if why:
        out('%s: PROBLEM: %s' % (who, why))
        out('%s: %s: no batch handed to a reader until it is triaged' % (who, f['name']))
        return 'triage', 0
    if no_triage and triage_gate.applies(f):
        out('%s: triage skipped on purpose: %s' % (who, no_triage))
    gs = state(f, pilot_dir, stp)
    npil = n_pilot(f)
    if gs == 'open':
        return gs, npil
    pilot_done = all(b in stored for b, _l, _s in f['batches'][:npil])
    write_gate(f, pilot_dir)             # the record `q read store` finds the folder of a batch by (the store gate)
    write_blind(f, pilot_dir)            # only the audit's input files: no state, so a dry run writes them too
    if gs == 'stop':
        out('%s: pilot %s: the blind audit STOPPED it: fix the sheet tool, then re-pick the pilot with --changed (the rest stays withheld)' % (who, f['name']))
    elif gs == 'none' and pilot_done and go:
        import batch_topup
        hold = batch_topup.pilot_blocked(f, npil, db)      # S112 LISTINGTOPUP: the audit waits for the pilot's top-up
        if hold:
            out('%s: pilot %s: measure is GO; the blind audit is withheld until the top-up is read: %s' % (who, f['name'], hold))
        else:
            write_labels(f, db, pilot_dir)          # the labels when the prompt prints: the best reading after the verifier and the top-ups
            out('%s: pilot %s: measure is GO, the blind audit is still to do (the rest withheld until `batch_tool pilot-verdict %s` passes):' % (who, f['name'], f['name']))
            for ln in audit_prompt(f, pilot_dir):
                out(ln)
    return gs, npil


def write_verdict(folder, right, partly, wrong, kind=None, stp=None, pilot_dir=None, out=print, grades_sha=None):
    """-> True when the pilot passed. FOLDER may be a path (its path is kept: another page's rl03 does not borrow this verdict)"""
    name = os.path.basename(os.path.normpath(folder))
    m = re.match(r'^(cf|rl)\d+$', name)
    ok = passes(right, partly, wrong)
    rec = {'right': right, 'partly': partly, 'wrong': wrong, 'n': right + partly + wrong, 'pass': ok, 'kind': kind or (m.group(1) if m else None), 'grades_sha': grades_sha,
           'stamp': stp or stamp(), 'when': time.strftime('%Y-%m-%d %H:%M'), 'path': os.path.abspath(folder) if os.path.isdir(folder) else None}
    os.makedirs(pilot_dir or PILOT_DIR, exist_ok=True)
    with open(fname(folder, 'pilot', pilot_dir), 'w', encoding='utf-8', newline='\n') as f:
        json.dump(rec, f, indent=1, sort_keys=True)
    out('pilot-verdict %s: RIGHT %d, PARTLY %d, WRONG %d of %d (bar: RIGHT >= %d %%, WRONG <= %d): %s' % (name, right, partly, wrong, rec['n'], int(BAR_RIGHT * 100), BAR_WRONG, 'PASS' if ok else 'STOP'))
    if not ok:
        out('pilot-verdict %s: STOP: fix the sheet tool, then re-pick the pilot with --changed (batches 02+ stay withheld)' % name)
    return ok


def state(f, pilot_dir=None, stp=None):
    """-> 'open' (no gate: one batch, or the folder kind passed before under this stamp), 'pass', 'stop' or 'none' (no verdict yet)"""
    if len(f['batches']) <= 1 or f.get('kind') == 'tu':        # a top-up folder (S112 LISTINGTOPUP) is no pilot
        return 'open'
    stp = stp or stamp()
    mine = _load(fname(f['name'], 'pilot', pilot_dir))
    if mine is not None and (mine.get('path') in (None, os.path.abspath(f['path']))):
        return 'pass' if mine.get('pass') else 'stop'
    for p in glob.glob(os.path.join(pilot_dir or PILOT_DIR, '*.pilot.json')):
        r = _load(p)
        if r and r.get('pass') and r.get('kind') == f['kind'] and r.get('stamp') == stp:
            return 'open'
    return 'none'


SAMPLE = 10         # the pilot audit grades at most this many units of batch 01
FINAL_N = 20        # the final audit of a system (when a percentage is claimed)


def sample(units, seed, n=SAMPLE):
    """-> sorted list: all of `units` when there are n or fewer, else a random n seeded by `seed` (the same seed gives the same sample on every run)"""
    us = sorted(set(units))
    if len(us) <= n:
        return us
    return sorted(random.Random('pilot:' + str(seed)).sample(us, n))


def _units_of(sheets):
    return [int(re.match(r'\d+', s).group(0)) for s in sheets if re.match(r'\d+', s)]


def n_pilot(f):
    """S111: the number of leading batches that form the pilot: as many as it takes to hold SAMPLE distinct units (60 KB role batches hold 2-5 units each,
    so batch 01 alone gave a 3-unit pilot), at least 1, at most half the folder's batches (a pilot never takes most of a pass)"""
    seen, k = set(), 0
    for b in f['batches']:
        k += 1
        seen.update(_units_of(b[2]))
        if len(seen) >= SAMPLE:
            break
    return max(1, min(k, len(f['batches']) // 2))


def pilot_units(f):
    """the unit ids of the pilot audit: the pilot batches' units (n_pilot), at most SAMPLE of them (seeded by the folder name)"""
    us = []
    for b in f['batches'][:n_pilot(f)]:
        us += _units_of(b[2])
    return sample(us, f['name'])


def write_blind(f, pilot_dir=None):
    """writes FOLDER.pilot_blind.json once -> True when written now"""
    p = fname(f['name'], 'pilot_blind', pilot_dir)
    if os.path.exists(p):
        return False
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'w', encoding='utf-8', newline='\n') as fh:
        json.dump({'folder': f['name'], 'kind': f['kind'], 'batch': f['batches'][0][0], 'batches': [b[0] for b in f['batches'][:n_pilot(f)]], 'units': pilot_units(f)}, fh, indent=1)
    return True


def write_labels(f, db, pilot_dir=None):
    """when the blind audit prompt prints (pilot_step): FOLDER.pilot_labels.json = {unit: the purpose of its BEST reading (tools\\q\\qreadbest.py best_row, as
    final_audit)}, rewritten each time, so a verifier's correction batch (troncorrect_NN) and the top-ups stored after the reader's are what the auditor grades
    -> True when written now"""
    import qreadbest
    p = fname(f['name'], 'pilot_labels', pilot_dir)
    if not db or not os.path.exists(db):
        return False
    names = [b[0] for b in f['batches'][:n_pilot(f)]]
    names += ['role_' + b for b in names]
    mine = {str(u) for u in pilot_units(f)}
    c = sqlite3.connect('file:%s?mode=ro' % db.replace('\\', '/'), uri=True)
    try:
        read = {str(u) for (u,) in c.execute('select distinct unit_id from unit_read where batch in (%s)' % ','.join('?' * len(names)), names)}
        if not mine <= read:          # every sampled unit's pilot batch must be stored first
            return False
        lab = {u: (qreadbest.best_row(c, int(u)) or {}).get('purpose') or '' for u in sorted(mine, key=int)}
    finally:
        c.close()
    with open(p, 'w', encoding='utf-8', newline='\n') as fh:
        json.dump(lab, fh, indent=1)
    return True


def audit_prompt(f, pilot_dir=None):
    """the text to launch the blind audit of the pilot (the READAUDIT method)"""
    n, d = f['name'], pilot_dir or PILOT_DIR
    return _prompt('pilot ' + n, n, fname(n, 'pilot_blind', d), fname(n, 'pilot_labels', d), len(pilot_units(f)), d, fname(n, 'pilot_grades', d),
                   'py -I tools\\harness\\batch_tool.py pilot-verdict %s --grades %s      (the tool counts the grades itself over exactly its sample; bar: RIGHT >= 85 %%, WRONG <= 1; '
                   'a batch 02+ answer is refused by `q read store` until it passes)' % (n, fname(n, 'pilot_grades', d)))


def _prompt(what, n, blind, labels, count, d, grades, last):
    return ['  blind audit of the %s, %d units (launch one reader; the READAUDIT method):' % (what, count),
            '    step 1 (blind): run EVERY q call of this step blind: set WWE_Q_BLIND=1 (bash: `WWE_Q_BLIND=1 py tools\\q\\q.py ...`; or `--blind` on each call): '
            'q then prints raw sub_ names, no db name, fact card, claim or note, and answers only the game-code verbs (tools\\q\\qblind.py ALLOW); every other verb is refused. '
            'For each unit in %s: `py tools\\q\\q.py unitfacts UNIT --blind`, then `decomp` / `asm` / `branches` / `switch` / `callers` / `callees` / `field` / `words` of its functions; '
            'write your own reading to %s as {"unit": "what it IS"}'
            % (blind, os.path.join(d, n + '.mine.json')),
            '    step 2 (grade): compare mine.json with %s; write ONE grade per sampled unit to %s as [{"unit": N, "grade": "RIGHT|PARTLY|WRONG", "note": "..."}]; then run' % (labels, grades),
            '    ' + last]


def pick_final(role_units, excluded, n, seed):
    """-> the final-audit sample: n random units of `role_units` (those with a current role reading) that no earlier audit sampled"""
    return sample(sorted(set(role_units) - set(excluded)), seed, n)


def earlier_samples(pilot_dir=None):
    """{unit} of every pilot / final blind sample recorded in the audit folder"""
    seen = set()
    for p in glob.glob(os.path.join(pilot_dir or PILOT_DIR, '*_blind.json')):
        r = _load(p)
        if isinstance(r, dict):
            seen |= {int(u) for u in r.get('units', [])}
    return seen


def final_audit(prefix, n=FINAL_N, pilot_dir=None, db=None, out=print):
    """`batch_tool final-audit PAGE --n 20`: writes PAGE.final_blind.json / .final_labels.json over the page's current role readings (units of earlier samples left out), prints the prompt"""
    import qclaimview
    import qreadbest
    import qreadrole
    import qreadsys
    import qread
    c = qread.open_ro(db) if db else qread.open_ro()
    if c is None:
        out('final-audit: no read store')
        return 2
    try:
        members = set()
        for p in qreadsys.stored_names(c):
            if p.startswith(prefix):
                members |= qclaimview.page_units(c, p)
        per = {}
        for r in qreadbest.rows(c):
            if r['unit_id'] in members:
                per.setdefault(r['unit_id'], []).append(r)
        import qreadtopup
        why = qreadtopup.gate_text(qreadtopup.blocking(c, members | qreadtopup.system_units(c, prefix), stuck=True), 'final-audit %s' % prefix)      # S112 LISTINGTOPUP: no audit while a top-up is out or a unit is stuck
        if why:
            out('final-audit: REFUSED: %s' % why)
            return 2
        roled = [u for u, rows in per.items() if qreadrole.has_role(rows)]
        got = pick_final(roled, earlier_samples(pilot_dir), n, prefix)
        labels = {str(u): (qreadbest.best_row(c, u) or {}).get('purpose', '') for u in got}
    finally:
        c.close()
    d = pilot_dir or PILOT_DIR
    os.makedirs(d, exist_ok=True)
    name = re.sub(r'\W+', '_', prefix)
    with open(fname(name, 'final_blind', d), 'w', encoding='utf-8', newline='\n') as fh:
        json.dump({'page': prefix, 'units': got}, fh, indent=1)
    with open(fname(name, 'final_labels', d), 'w', encoding='utf-8', newline='\n') as fh:
        json.dump(labels, fh, indent=1)
    out('final-audit %s: %d units sampled of %d with a current role reading (units of earlier audit samples left out)' % (prefix, len(got), len(roled)))
    for ln in _prompt('final grade of %s' % prefix, name, fname(name, 'final_blind', d), fname(name, 'final_labels', d), len(got), d, fname(name, 'final_grades', d),
                      'py -I tools\\harness\\batch_tool.py final-verdict %s --grades %s      (records the system grade: RIGHT / %d; no bar)' % (prefix, fname(name, 'final_grades', d), len(got))):
        out(ln)
    return 0
