r"""qbaseoff_selftest (S112 QBASEOFF): `q baseoff` (tools\q\qbaseoff.py), 0 game runs.

A. A PLANTED listing (our own invented function in a temp .cpp, read by qdecomp.read_listing -> qbaseoff.analyse, the production order):
   addis 2 + addi 16932 = +148004 walked by 4 in a loop, `addi r4,r3,4480` then `-40(r4)` = +4440, an index added then `14872(r8)`,
   a scaled index + `addi r5,r7,14884` handed to a call in r5. Each check has its twin: the addis / addi join disabled
   (qbaseoff.JOIN = False) must LOSE the +148004 rows (the check that finds them must fail on the twin).
B. The REAL rows LOGOSTORE / LOGOHOOKS (S112) found by hand-scanning the listings, re-found through `q.py baseoff OFF --json` (the verb's
   dispatch, the candidates from index.db imms + the field index) from a COLD store (WWE_QBASEOFF_STORE = a temp file): +148004 /
   +188964 walkers (sub_822D5090, sub_8338EF28), the picture area +14884 (sub_822FDCB8, sub_822D4C68, sub_8338FD68), the EDIT
   LAYERS table +4544 (sub_8338FD68 and its users) and +4440 / +4480 (sub_8338EF28); a second call answers from the store. Twin:
   the join disabled in-process loses the +148004 / +188964 rows. Skipped (said so) without generated\ or index.db.
Exit 1 = a check failed."""
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qbaseoff  # noqa: E402
import qdecomp  # noqa: E402

fails = []


def check(what, ok, detail=''):
    print('%s %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else '  ' + str(detail)[:400]))
    if not ok:
        fails.append(what)


PLANT = '''// planted by qbaseoff_selftest
DEFINE_REX_FUNC(sub_90000000) {
\t// mr r11,r3
\t// li r10,0
\t// addis r11,r11,2
\t// addi r11,r11,16932
loc_90000010:
\t// lwz r9,0(r11)
\t// addi r10,r10,1
\t// addi r11,r11,4
\t// cmpwi cr6,r10,2
\t// blt cr6,0x90000010
\tif (x) goto loc_90000010;
\t// addi r4,r3,4480
\t// lwz r5,-40(r4)
\t// add r8,r10,r3
\t// lbz r9,14872(r8)
\t// rlwinm r6,r5,10,0,21
\t// add r7,r6,r3
\t// addi r5,r7,14884
\t// bl 0x90001000
\t// blr
}
'''


def sites(sel):
    return {(r[1], r[0]) for r, _k in sel}


def planted_rows(d):
    p = os.path.join(d, 'plant.cpp')
    with open(p, 'w', encoding='utf-8', newline='\n') as f:
        f.write(PLANT)
    insns, labels = qdecomp.read_listing(p, 2, 'sub_90000000', 0x90000000)[:2]
    return qbaseoff.analyse(insns, labels, 0x90000000, frozenset())


def has(rows, off, need, span=1):
    """the (kind, site) pairs of `need` that the query for off does NOT list"""
    got = sites(qbaseoff.select(rows, off, off + span))
    return [n for n in need if n not in got]


def part_a(d):
    rows = planted_rows(d)
    need148 = [('A', 0x9000000C), ('R', 0x90000010)]
    miss = has(rows, 148004, need148)
    check('A1 planted +148004: the joined addis + addi derivation and the loop read through it', not miss, miss)
    j = [r for r in rows if r[0] == 0x9000000C and r[1] == 'A']
    check('A2 the derivation names both halves (chain 0x90000008 + 0x9000000C)', j and j[0][8] == [0x90000008, 0x9000000C], j)
    walk = [r for r in rows if r[0] == 0x90000010 and r[1] == 'R']
    check('A3 the loop read is a walk of +4', walk and walk[0][5] == 4, walk)
    k = [kk for r, kk in qbaseoff.select(rows, 148008, 148009) if r[0] == 0x90000010]
    check('A4 +148008 = the walk at k=1', k == [1], k)
    miss = has(rows, 4440, [('R', 0x90000028)])
    check('A5 +4440 = addi 4480 then -40(r4)', not miss, miss)
    ix = [r for r in rows if r[0] == 0x90000030]
    check('A6 +14872 through an added index (add r8,r10,r3; lbz 14872(r8))', not has(rows, 14872, [('R', 0x90000030)]) and ix and ix[0][6] == 1, ix)
    c = [r for r in rows if r[0] == 0x90000040 and r[1] == 'C' and r[3] == 14884]
    check('A7 +14884 handed to the call in r5 (scaled index + addi)', not has(rows, 14884, [('C', 0x90000040)]) and len(c) == 1 and c[0][9] == 'sub_90001000 r5' and c[0][6] == 1, c)
    qbaseoff.JOIN = False
    try:
        twin = planted_rows(d)
    finally:
        qbaseoff.JOIN = True
    miss = has(twin, 148004, need148)
    check('A8 twin (join disabled) loses the +148004 rows: the A1 check FAILS on it', len(miss) == 2, miss)
    check('A9 twin keeps the rows that need no join (+4440)', not has(twin, 4440, [('R', 0x90000028)]))


REAL = [   # (OFF, {func: [(kind, site)]}) from docs\research\s112\LOGOSTORE.md / LOGOHOOKS.md
    (148004, {0x822D5090: [('A', 0x822D50D0), ('R', 0x822D50D4)], 0x8338EF28: [('A', 0x8338EFB8), ('R', 0x8338EFCC)]}),
    (188964, {0x822D5090: [('A', 0x822D50A8), ('R', 0x822D50AC)], 0x8338EF28: [('A', 0x8338F00C)]}),
    (14884, {0x822FDCB8: [('C', 0x822FDDBC)], 0x822D4C68: [('C', 0x822D4CC0), ('C', 0x822D4D28)], 0x8338FD68: [('A', 0x8338FDAC)]}),
    (4544, {0x8338FD68: [('A', 0x8338FDA8), ('R', 0x8338FDBC), ('W', 0x8338FEC8)], 0x8338FF08: [], 0x8338F220: [], 0x8338F278: [], 0x8338FF80: []}),
    (4440, {0x8338EF28: [('R', 0x8338EFBC), ('R', 0x8338F010)]}),
    (4480, {0x8338EF28: [('R', 0x8338EFD0), ('R', 0x8338F024)]}),
]
JOINED = (148004, 188964)


def missing(funcs, need):
    """funcs = {addr: set((kind, site))}; -> the expected functions / rows not there"""
    out = []
    for fa, rows in need.items():
        if fa not in funcs:
            out.append('sub_%08X' % fa)
            continue
        out += ['sub_%08X %s %08X' % (fa, k, s) for k, s in rows if (k, s) not in funcs[fa]]
    return out


def via_q(off, store):
    env = dict(os.environ, WWE_QBASEOFF_STORE=store)
    r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'q.py'), 'baseoff', str(off), '--json', '--limit', '500'], capture_output=True,
                       text=True, encoding='utf-8', errors='replace', env=env, stdin=subprocess.DEVNULL, timeout=600)
    if r.returncode != 0:
        return None, r.stderr.strip()[-300:]
    d = json.loads(r.stdout)
    funcs = {int(f['func'][4:], 16): {(x['kind'], int(x['at'], 16)) for x in f['rows']} for f in d['functions']}
    return funcs, d['info']


def part_b(d):
    idx = os.path.join(qdecomp.REPO, 'out', 'harness', 'index', 'index.db')
    if not os.path.isdir(qdecomp.GEN) or not os.path.exists(idx):
        print('skip B: no generated\\default or index.db (%s, %s): the real rows are not checked' % (qdecomp.GEN, idx))
        return
    store = os.path.join(d, 'baseoff.json')
    for off, need in REAL:
        funcs, info = via_q(off, store)
        if funcs is None:
            check('B q baseoff %d runs' % off, False, info)
            continue
        miss = missing(funcs, need)
        check('B q baseoff %d (cold store): %s' % (off, ', '.join('sub_%08X' % f for f in need)), not miss, miss)
    funcs, info = via_q(148004, store)
    check('B the store answers a repeat (listings read now 0)', funcs is not None and info['analysed']['now'] == 0 and info['analysed']['from_store'] > 0, info)
    import qpublish
    con = qpublish.open_ro(idx)
    qbaseoff.JOIN = False
    try:
        for off in JOINED:
            need = dict(REAL)[off]
            res, _info = qbaseoff.query(con, off, use_store=False)
            funcs = {fa: sites(sel) for fa, sel in res}
            miss = missing(funcs, need)
            check('B twin %d (join disabled): the rows are lost, the B check FAILS on it' % off, bool(miss), miss)
    finally:
        qbaseoff.JOIN = True


def main():
    d = tempfile.mkdtemp(prefix='qbaseoff_')
    try:
        part_a(d)
        part_b(d)
    finally:
        shutil.rmtree(d, ignore_errors=True)
    print('qbaseoff selftest: %s (%d failed)' % ('FAIL' if fails else 'ok', len(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
