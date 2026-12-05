r"""qfieldpass (S112 step 3): the mechanical pass of the RENDER100 remap: a field sheet (tools\q\qfieldsheet.py --unit) and rule labels
(tools\q\qfieldrules.py) for every unit of the render100* systems, no model. Its totals size the reader pass (the cost told to Jarrod first).

    py -I tools\q\qfieldpass.py --out DIR [--jobs 3] [--limit N] [--systems RX]     build (skips units whose sheet JSON exists)
    py -I tools\q\qfieldpass.py --out DIR --count                                   totals only
    py -I tools\q\qfieldpass.py --out DIR --store NAME                              every field into db\fields\NAME.json (q fact)

S112 QREFRESH review: the store says which code and which units built it, so tools\q\qrefresh.py can tell it stale without an mtime rule.
A pass writes DIR\codestamp.json (the sheet code's stamp, the systems) when it starts, and REFUSES a folder whose sheets other sheet code
built (build skips a unit whose sheet exists, so a mixed folder would be stored as if fresh): rebuild into a FRESH --out folder. --store
writes into the store's `family` head code_stamp = SHEET.LABEL (the folder's sheet stamp, the label code's stamp now) and input_key (the
covered units' function lists, input_key); a folder without codestamp.json stores sheet stamp `unknown`, which qrefresh reads as stale.
    py -I tools\q\qfieldpass.py --out DIR --adopt [--systems RX]    stamp an UNSTAMPED folder with the sheet code of NOW: only when you know
                                                                    its sheets were built by this code (a pass from before the stamp existed)

Question kinds served: holds / source / branch / table (tools\q\qkinds.py: 100 / 221 / 150 / 237 of 363 notes), the kinds a field sheet
carries. Units come from read.s2.db system_unit (render100*), biggest first. A field is counted once per (function, offset) that uses it,
so overlapping families (a unit's expansion reaches its neighbours) are not double counted: AMBIGUOUS PAIRS is what a reader would read.
"""
import hashlib
import json
import os
import re
import sqlite3
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
INDEX = os.path.join(ROOT, 'out', 'harness', 'index')
sys.path.insert(0, HERE)
STAMP_FILE = 'codestamp.json'
SHEET_CODE = ('qfieldsheet.py', 'qlisting.py', 'qdecomp.py', 'qdecomp_phi.py', 'qswitch.py')     # what writes a unit's sheet (and its imports, below)
NO_CLOSURE = ('qdecomp.py', 'qswitch.py')       # hashed, their imports not walked (qswitch imports qdecomp, so its closure is qdecomp's)
LABEL_CODE = ('qfieldpass.py', 'qfieldrules.py')                                    # what turns the sheets into the store's rows


def _stamp(names):
    """qcodestamp over the names and the tools\\q modules each imports (qcodeclosure), except qdecomp.py's: it imports q.py and so all ~209
    q modules (any q edit would call the store stale; the closure walk alone takes ~1.4 s at every session start)"""
    import qcodeclosure
    import qcodestamp
    files = set(names)
    for n in names:
        if n not in NO_CLOSURE:
            files |= set(qcodeclosure.closure(n))
    return qcodestamp.stamp(*sorted(files))


def sheet_stamp():
    return _stamp(SHEET_CODE)


def code_stamp():
    """'SHEET.LABEL': the code stamps (qcodestamp, over each list and the tools\\q modules it imports) a fresh store records"""
    return sheet_stamp() + '.' + _stamp(LABEL_CODE)


def units(rx, index=None):
    index = index or INDEX
    r = sqlite3.connect('file:%s?mode=ro' % os.path.join(index, 'read.s2.db'), uri=True)
    u = sqlite3.connect('file:%s?mode=ro' % os.path.join(index, 'units.s1.db'), uri=True)
    try:
        ids = {x for s, x in r.execute('select system, unit_id from system_unit') if re.match(rx, s)}
        n = dict(u.execute('select unit_id, n_funcs from unit'))
    finally:
        r.close()
        u.close()
    return sorted(ids, key=lambda x: -n.get(x, 0))


def input_key(uids, index=None):
    """the units a store covers, by content: each unit id with its function list (units.s1.db), sorted; 16 hex digits"""
    index = index or INDEX
    u = sqlite3.connect('file:%s?mode=ro' % os.path.join(index, 'units.s1.db'), uri=True)
    want = set(uids)
    by = {}
    try:
        for uid, fn in u.execute('select unit_id, func from units'):
            if uid in want:
                by.setdefault(uid, []).append(fn)
    finally:
        u.close()
    h = hashlib.sha1()
    for uid in sorted(want):
        h.update(('%d:%s\n' % (uid, ','.join(map(str, sorted(by.get(uid, [])))))).encode())
    return h.hexdigest()[:16]


def folder_stamp(out):
    try:
        with open(os.path.join(out, STAMP_FILE), encoding='utf-8') as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def mark_folder(out, rx):
    """-> None when the folder may be built into (its stamp written when new), else the refusal line"""
    now = sheet_stamp()
    d = folder_stamp(out)
    if d is None:
        has = any(f.startswith('fieldsheet_unit') and f.endswith('.json') for f in os.listdir(out))
        with open(os.path.join(out, STAMP_FILE), 'w', encoding='utf-8') as f:
            json.dump({'sheet_stamp': 'unknown' if has else now, 'systems': rx, 'at': time.strftime('%Y-%m-%d %H:%M')}, f)
        return None
    if d.get('sheet_stamp') not in (now, 'unknown'):
        return ('qfieldpass: %s holds sheets built by other sheet code (stamp %s, now %s): build into a FRESH --out folder'
                % (out, d.get('sheet_stamp'), now))
    return None


def build(uid, out):
    js = os.path.join(out, 'fieldsheet_unit%d.json' % uid)
    if os.path.isfile(js):
        return uid, 'cached', 0.0
    t = time.time()
    try:
        p = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'qfieldsheet.py'), '--unit', str(uid), '--out', out],
                           capture_output=True, text=True, timeout=180, cwd=ROOT)
        st = 'ok' if p.returncode == 0 and os.path.isfile(js) else 'fail %d: %s' % (p.returncode, (p.stderr or p.stdout)[-200:])
    except subprocess.TimeoutExpired:
        st = 'timeout'
    return uid, st, time.time() - t


def count(out):
    import qfieldrules
    pairs_rule, pairs_amb, nbytes, nsheets = set(), set(), 0, 0
    by_rule = {}
    for f in os.listdir(out):
        if not (f.startswith('fieldsheet_unit') and f.endswith('.json')):
            continue
        nsheets += 1
        p = os.path.join(out, f)
        nbytes += sum(os.path.getsize(os.path.join(out, x)) for x in os.listdir(out) if x.startswith(f[:-5]) and x.endswith('.txt'))
        sheet = json.load(open(p, encoding='utf-8'))
        rules, amb = qfieldrules.label(sheet)
        for o, off, r, _t in rules:
            fns = _fns(sheet, o, off)
            for fn in fns:
                pairs_rule.add((fn, off))
            by_rule[r] = by_rule.get(r, 0) + 1
        for o, off, _t, fobj in amb:
            for u in fobj.get('uses', []):
                pairs_amb.add((u.get('fn'), off))
    pairs_amb -= pairs_rule
    print('sheets %d (%.1f MB of text); (function, offset) pairs: rule-labelled %d, ambiguous %d; rules: %s' % (
        nsheets, nbytes / 1e6, len(pairs_rule), len(pairs_amb), ', '.join('%s %d' % kv for kv in sorted(by_rule.items(), key=lambda x: -x[1]))))
    return 0


def adopt(out, rx):
    """--adopt: an unstamped folder takes the sheet stamp of now (the caller asserts its sheets were built by this code); a stamped one is left"""
    d = folder_stamp(out)
    if d is not None:
        print('qfieldpass: %s is stamped already (%s): nothing adopted' % (out, d.get('sheet_stamp')), file=sys.stderr)
        return 2
    now = sheet_stamp()
    with open(os.path.join(out, STAMP_FILE), 'w', encoding='utf-8') as f:
        json.dump({'sheet_stamp': now, 'systems': rx, 'at': time.strftime('%Y-%m-%d %H:%M'), 'adopted': True}, f)
    print('adopted %s: sheet stamp %s (asserted by --adopt, not measured)' % (out, now))
    return 0


def store(out, name, index=None):
    """db\\fields\\<name>.json: every field of every unit sheet once per (unit, object, offset): its rule label (`rule:<name>`) or, when no
    rule decides it, `sheet` with a one-line summary of its use kinds (the uses themselves are the mechanical facts); the tables and
    switches of every sheet. q fact reads it as kind `field` (tools\\q\\qfact.py field_chunks)."""
    import qfieldrules
    rows, tables, switches, seen_t, seen_f, uids = [], [], [], set(), set(), []
    fs = folder_stamp(out) or {}
    sheet_st = fs.get('sheet_stamp') or 'unknown'
    if sheet_st != sheet_stamp():
        print('qfieldpass: WARNING %s: sheet stamp %s, the sheet code now %s: the store records the folder\'s stamp and reads stale '
              '(tools\\q\\qrefresh.py --plan) until rebuilt from a fresh --out folder' % (out, sheet_st, sheet_stamp()), file=sys.stderr)
    for f in sorted(os.listdir(out)):
        m = re.fullmatch(r'fieldsheet_unit(\d+)\.json', f)
        if not m:
            continue
        uid = int(m.group(1))
        uids.append(uid)
        sheet = json.load(open(os.path.join(out, f), encoding='utf-8'))
        rules, amb = qfieldrules.label(sheet)
        rl = {(o, off): (r, t) for o, off, r, t in rules}
        for ob in sheet.get('objects', []):
            for fl in ob.get('fields', []):
                uses = fl.get('uses', [])
                if not uses or all(u['cat'] == 'load' for u in uses):
                    continue
                key = (ob['obj'], fl['off'])
                sig = (fl['off'], tuple(sorted({(u.get('fn'), u.get('at')) for u in uses})))
                if sig in seen_f:          # the same field seen through a neighbour unit's expansion
                    continue
                seen_f.add(sig)
                if key in rl:
                    by, label = 'rule:' + rl[key][0], rl[key][1]
                else:
                    cats = {}
                    for u in uses:
                        cats[u['cat']] = cats.get(u['cat'], 0) + 1
                    by, label = 'sheet', 'uses: ' + ', '.join('%s %d' % kv for kv in sorted(cats.items(), key=lambda x: -x[1]))
                rows.append({'obj': 'u%d:%s' % (uid, ob['obj']), 'off': fl['off'], 'by': by, 'label': label, 'uses': uses[:12]})
        for t in sheet.get('tables', []):
            if t.get('addr') not in seen_t:
                seen_t.add(t.get('addr'))
                tables.append(t)
        switches += sheet.get('switches', [])
    path = os.path.join(ROOT, 'db', 'fields', name + '.json')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    fam = {'name': name, 'input': 'qfieldpass --unit over %s*' % (fs.get('systems') or 'render100'),
           'code_stamp': sheet_st + '.' + code_stamp().partition('.')[2], 'input_key': input_key(uids, index),
           'systems': fs.get('systems') or 'render100', 'units': len(uids)}
    tmp = '%s.%d.tmp' % (path, os.getpid())
    with open(tmp, 'w', encoding='utf-8') as fh:      # the family head first (qrefresh reads only the head); written whole, then put in place
        json.dump({'family': fam, 'fields': rows, 'tables': tables, 'switches': switches}, fh)
    os.replace(tmp, path)
    nr = sum(1 for r in rows if r['by'] != 'sheet')
    print('stored %s: %d fields (%d rule-labelled, %d uses only), %d tables, %d switches, %.1f MB' % (
        path, len(rows), nr, len(rows) - nr, len(tables), len(switches), os.path.getsize(path) / 1e6))
    return 0


def _fns(sheet, o, off):
    for ob in sheet.get('objects', []):
        if ob['obj'] == o:
            for f in ob.get('fields', []):
                if f['off'] == off:
                    return {u.get('fn') for u in f.get('uses', [])}
    return set()


def main(argv):
    out = argv[argv.index('--out') + 1]
    os.makedirs(out, exist_ok=True)
    if '--count' in argv:
        return count(out)
    if '--store' in argv:
        return store(out, argv[argv.index('--store') + 1])
    jobs = int(argv[argv.index('--jobs') + 1]) if '--jobs' in argv else 3
    rx = argv[argv.index('--systems') + 1] if '--systems' in argv else r'render100'
    if '--adopt' in argv:
        return adopt(out, rx)
    us = units(rx)
    if '--limit' in argv:
        us = us[:int(argv[argv.index('--limit') + 1])]
    refused = mark_folder(out, rx)
    if refused:
        print(refused, file=sys.stderr)
        return 2
    t0 = time.time()
    log = open(os.path.join(out, 'pass.log'), 'a', encoding='utf-8')
    done = fail = 0
    with ThreadPoolExecutor(jobs) as ex:
        for uid, st, dt in ex.map(lambda x: build(x, out), us):
            done += 1
            fail += st not in ('ok', 'cached')
            log.write('%s unit %d %s %.1fs\n' % (time.strftime('%H:%M:%S'), uid, st, dt))
            log.flush()
    print('pass: %d units, %d failed, %.0f s' % (done, fail, time.time() - t0))
    return count(out)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
