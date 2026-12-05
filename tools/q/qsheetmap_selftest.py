r"""Selftest of qsheetmap (S112 lane SHEETFIX): the code-first sheet's writes-by-condition list, index of every function in clusters, objects block, and blind view.

    py -I tools\q\qsheetmap_selftest.py                      all cases (exit 0 = all pass)
    py -I tools\q\qsheetmap_selftest.py --plant noindex      the index rows removed: the every-member check must FAIL (exit 1)
    py -I tools\q\qsheetmap_selftest.py --plant nocond       the condition paths dropped from the rows: the scope check must FAIL
    py -I tools\q\qsheetmap_selftest.py --plant noobj        the objects block empty: the constructor check must FAIL

A. writes by condition (planted rows of unit 5's shape): the soft-branch `r4=211` sits under its own `when`, not under the other branch's; the plain branch's
   `r4=201` under the negated one; a row past the shown body is left to the cut-tail outline; non-constant arguments (sp+96) are left out; the list goes before
   `body:` (add_conditions on a planted deep block with a cut line).
B. index: every member has a row (missing_members on a code-first sheet = none); a member call and a global shared by 2..HUB members join a cluster; a helper
   called by more than HELPER members and a global used by more than HUB members join none; strip_index (the planted twin's cut) leaves members on no line.
C. objects (unit 4's shape): a global stored as `sub_CTOR(sub_ALLOC(336))` names that chain under its storer; a global a constructor stores as `this` names the
   caller that made it and the size argument (616); `0` stores are listed as clears.
D. real index (SKIPPED without one), the production path: qreadcodefirst.build of unit 5 carries the three blocks, c211 under the soft branch only, every member
   on a line; blind (qblind on): qsheet.build has no db name / stored reading / page line, `q read unit 5` and `q read show 5` print only the withheld line.
"""
import contextlib
import io
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qreadissued  # noqa: E402
import qsheetmap  # noqa: E402

FAILS = []
PLANT = sys.argv[sys.argv.index('--plant') + 1] if '--plant' in sys.argv else None


def check(ok, what):
    print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        FAILS.append(what)


class FakeFacts:
    """the Facts interface over planted dicts"""

    def __init__(self, info, rows=None, storers=None, callers=None, strings=None, sizes=None):
        self._info, self._rows = info, rows or {}
        self._st, self._cl, self._s, self._sz = storers or {}, callers or {}, strings or {}, sizes or {}

    def info(self, a):
        d = self._info.get(a, {})
        import collections
        out = {'calls': collections.Counter(d.get('calls', {})), 'r': collections.defaultdict(set), 'w': collections.defaultdict(set),
               'consts': d.get('consts', []), 'err': None}
        for k in ('r', 'w'):
            for g, kinds in d.get(k, {}).items():
                out[k][g] |= set(kinds)
        return out

    def rows(self, a):
        rs = self._rows.get(a, [])
        if PLANT == 'nocond':
            rs = [dict(r, when=None) for r in rs]
        return rs

    def strings(self, a):
        return self._s.get(a, [])

    def size(self, a):
        return self._sz.get(a, 40)

    def storers(self, g):
        return self._st.get(g, [])

    def callers(self, a):
        return self._cl.get(a, [])


def row(at, kind, text, when=None):
    return {'at': at, 'kind': kind, 'text': text, 'when': when}


SOFT = '(ret#34 != 0) && ([[0x836EE38C]+32] != 0) (+2 outer)   [ret#34 = sub_82BA7748]'
PLAIN = '(ret#34 != 0) && !([[0x836EE38C]+32] != 0) (+2 outer)   [ret#34 = sub_82BA7748]'
F = 0x82254E30


def case_a():
    rows = {F: [row('+F8', 'call', 'sub_82BB27D8(r3=sp+96, r4=201, r5=sp+84, r6=1)', SOFT),
                row('+128', 'call', 'sub_82BB1CF8(r3=sp+96, r4=211, r5=sp+80, r6=1)', SOFT),
                row('+140', 'call', 'sub_82BB27D8(r3=sp+96, r4=201, r5=sp+80, r6=1)', PLAIN),
                row('+150', 'store', '[in_r3+20] = 0 (u8)'),
                row('+1C4', 'call', 'sub_82BB1CF8(r3=sp+96, r4=207, r5=sp+224, r6=4)', SOFT)]}
    deep = '\n'.join(['deep read (planted):', '-- sub_82254E30 (864 B)', '  sub_82254E30  0x82254E30  size 864', '  calls:          sub_82BB27D8 x2', '  body:',
                      '    @82254E30  [listing :9]', '      +F8  call#F8 sub_82BB27D8(r3=sp+96, r4=201, r5=sp+84, r6=1)', '      +128  call#128 sub_82BB1CF8(r3=sp+96, r4=211, r5=sp+80, r6=1)',
                      '      +140  call#140 sub_82BB27D8(r4=201)', '      +150  [in_r3+20] = 0  (u8)',
                      '    ... 20 more body lines (24 in all): py tools\\q\\q.py decomp sub_82254E30'])
    out = qsheetmap.add_conditions(deep, FakeFacts({}, rows)).split('\n')
    i_list = next((i for i, l in enumerate(out) if l.lstrip().startswith(qsheetmap.COND_HEAD)), None)
    i_body = out.index('  body:')
    check(i_list is not None and i_list < i_body, 'A: the writes-by-condition list sits before body:')
    soft = [l for l in out if 'when' in l and '[[0x836EE38C]+32] != 0)' in l and '!(' not in l]
    plain = [l for l in out if 'when' in l and '!([[0x836EE38C]+32] != 0)' in l]
    check(len(soft) == 1 and '+128 sub_82BB1CF8(r4=211, r6=1)' in soft[0] and '+F8' in soft[0], 'A: c211 (+128) under the soft branch\'s own condition')
    check(len(plain) == 1 and '+140' in plain[0] and '211' not in plain[0], 'A: the plain branch\'s row under the negated condition, without c211')
    check(any(l.strip().startswith('always:') and '+150 [in_r3+20]=0' in l for l in out), 'A: an unconditional constant store is listed as always')
    lst = '\n'.join(out[i_list:i_body]) if i_list is not None else ''
    check('+1C4' not in lst, 'A: a row past the shown body is left to the cut-tail outline')
    check('sp+96' not in lst, 'A: only constant / global arguments are kept')
    case_a_partial()


def case_a_partial():
    """SHEETFIX review: a partial path ((+k outer) / (+m earlier exits)) names only part of the scope; rows of two blocks with the same partial text
    (two switch arms, two goto arms) must not share one line, rows of one block do"""
    f2 = 0x82300000
    part = '([in_r3+8] != 0) (+1 earlier exit)'
    rows = {f2: [row('+10', 'store', '[in_r3+40] = 1 (u32)', part), row('+30', 'store', '[in_r3+44] = 2 (u32)', part),
                 row('+38', 'store', '[in_r3+48] = 3 (u32)', part), row('+40', 'store', '[in_r3+52] = 4 (u32)', '([in_r3+8] != 0)'),
                 row('+48', 'store', '[in_r3+56] = 5 (u32)', '([in_r3+8] != 0)')]}
    deep = '\n'.join(['deep read (planted):', '-- sub_82300000 (96 B)', '  body:', '    @82300000  [listing :3]', '      +10  [in_r3+40] = 1  (u32)',
                      '      +14  if (r3 == 0) goto @82300030', '    @82300018  [listing :9]', '      +18  return', '    @82300030  [listing :12]',
                      '      +30  [in_r3+44] = 2  (u32)', '      +38  [in_r3+48] = 3  (u32)', '      +40  [in_r3+52] = 4  (u32)', '      +48  [in_r3+56] = 5  (u32)'])
    out = qsheetmap.add_conditions(deep, FakeFacts({}, rows)).split('\n')
    a = [l for l in out if '+10 [in_r3+40]=1' in l]
    b = [l for l in out if '+30 [in_r3+44]=2' in l]
    check(len(a) == 1 and '+30' not in a[0] and '@82300000' in a[0], 'A: a partial path: the row of block @82300000 has its own line naming the block (%s)' % a)
    check(len(b) == 1 and '+38 [in_r3+48]=3' in b[0] and '@82300030' in b[0], 'A: a partial path: rows of one block share a line naming the block (%s)' % b)
    full = [l for l in out if '+40 [in_r3+52]=4' in l]
    check(len(full) == 1 and '+48 [in_r3+56]=5' in full[0] and '@823' not in full[0], 'A: a complete path still groups its rows on one line')


# B / C: a unit of 16 members
A1, A2, A3, B1, B2, H, C1 = 0x82000000, 0x82000010, 0x82000020, 0x82000030, 0x82000040, 0x82000050, 0x82000060
D = [0x82000100 + 16 * k for k in range(9)]
MEM = [A1, A2, A3, B1, B2, H, C1] + D
G1, GH, GO, GT = 0x836EE434, 0x836F0000, 0x836EE388, 0x836EE380
S, T2, ALLOC, CTOR = 0x82253B70, 0x822500C0, 0x82250050, 0x82253A78


def unit_facts():
    info = {A1: {'calls': {A2: 1, H: 1}}, A2: {'w': {G1: {'[i]'}}}, A3: {'r': {G1: {'[i]'}}, 'calls': {H: 1}},
            B1: {'calls': {B2: 1, H: 1}, 'r': {GT: {''}}}, B2: {'calls': {H: 1}}, H: {}, C1: {'calls': {H: 1}, 'r': {GO: {'>'}}}}
    for d in D:
        info[d] = {'r': {GH: {''}}}
    info[T2] = {'consts': ['18', '600']}
    rows = {S: [row('+38', 'call', 'sub_82250050(r3=336)', '([0x836EE388] == 0)'), row('+44', 'call', 'sub_82253A78(r3=ret#38)'),
                row('+48', 'store', '[0x836EE388] = ret#44 (u32)'), row('+54', 'store', '[0x836EE388] = 0 (u32)'),
                row('+5C', 'call', 'sub_82250050(r3=616)'), row('+68', 'call', 'sub_822500C0(r3=ret#5C)')],
            T2: [row('+3C', 'store', '[0x836EE380] = in_r3 (u32)')],
            0x82252E10: [row('+10', 'store', '[0x836EE388] = 0 (u32)')]}
    many = [0x82400000 + 16 * k for k in range(12)]
    for k, m in enumerate(many):
        rows[m] = [row('+8', 'store', '[0x836EE390] = %d (u32)' % (k + 1))]
    setter = 0x82500000
    rows[setter] = [row('+4', 'store', '[0x836EE394] = in_r3 (u32)')]
    cl4 = [0x82510000 + 16 * k for k in range(4)]
    for c in cl4:
        rows[c] = [row('+C', 'call', 'sub_82500000(r3=7)')]
    info[C1]['w'] = {0x836EE390: {'[i]'}, 0x836EE394: {'>'}}
    return FakeFacts(info, rows, storers={GO: [S, 0x82252E10], GT: [T2], 0x836EE390: many, 0x836EE394: [setter]}, callers={T2: [S], setter: cl4},
                     strings={C1: ['GameWorkerThread'], D[0]: ['line one\nline two']})


def sheet_of(idx):
    return '\n'.join([qreadissued.CF_HEAD + ' (unit 9): planted', '# unit 9', 'deep read (planted):', '-- sub_82000000 (40 B)', '  body:', '    +4 return'] + idx +
                     [qreadissued.CF_FACTS + ' (planted):', '82000000 40B 10i']) + '\n'


def case_b():
    fx = unit_facts()
    idx = qsheetmap.index_lines(MEM, fx, {A1})
    if PLANT == 'noindex':
        idx = idx[:1]
    text = sheet_of(idx)
    miss = qsheetmap.missing_members(text, MEM)
    check(not miss, 'B: every member is on a line of the sheet (missing: %s)' % ' '.join('%08X' % a for a in miss))
    cl, _t = qsheetmap.clusters(MEM, fx)
    by = {a: tuple(c) for c in cl for a in c}
    check(by.get(A1) == (A1, A2, A3), 'B: a member call and a shared global join A1 A2 A3 into one cluster (got %s)' % (by.get(A1),))
    check(by.get(B1) == (B1, B2), 'B: B1 calls B2: one cluster')
    check(by.get(H) == (H,) and by.get(C1) == (C1,), 'B: a helper called by > HELPER members joins none of them')
    check(all(by.get(d) == (d,) for d in D), 'B: a global used by > HUB members joins none')
    check(any(l.startswith(' cluster 1: 3 functions') for l in idx) and any('s:"GameWorkerThread"' in l for l in idx), 'B: the cluster head and a string on a row')
    check(any(l.strip().startswith('sub_82000000 ') and '= decompiled above' in l for l in idx), 'B: a decompiled member is marked = in its cluster')
    cut = qsheetmap.missing_members(qsheetmap.strip_index(sheet_of(qsheetmap.index_lines(MEM, fx, {A1}))), MEM)
    check(len(cut) == len(MEM) - 1, 'B: strip_index (the twin\'s cut) leaves every non-decompiled member on no line (a string with a newline stays on its row): %d' % len(cut))


def case_c():
    fx = unit_facts()
    ob = qsheetmap.object_lines(MEM, fx) if PLANT != 'noobj' else []
    go = next((l for l in ob if l.strip().startswith('0x836EE388:')), '')
    gt = next((l for l in ob if l.strip().startswith('0x836EE380:')), '')
    check('stored by sub_82253B70 [= sub_82253A78(sub_82250050(336))]' in go, 'C: the singleton global names its maker and the alloc chain with 336 (%s)' % go[:160])
    check('cleared (= 0) by sub_82252E10' in go, 'C: a store of 0 is a clear, not a maker')
    check('through it sub_82000060' in go, 'C: the member that goes through the pointer is named')
    check('sub_822500C0 [= r3 (callers pass: sub_82253B70: sub_82250050(616)); consts 18 600]' in gt, 'C: a ctor storing its r3 names its caller and the 616 size argument (%s)' % gt[:160])
    check('read by sub_82000030' in gt, 'C: the member that reads the table global is named')
    gm = next((l for l in ob if l.strip().startswith('0x836EE390:')), '')
    check('12 storers in all' in gm, 'C: a global with more storers than are read says how many there are (%s)' % gm[:200])
    gs = next((l for l in ob if l.strip().startswith('0x836EE394:')), '')
    check('+2 more callers' in gs, 'C: a setter of its r3 with more callers than are shown says so (%s)' % gs[:200])


def case_e():
    """SHEETFIX review: blind, the anchors keep that our code hooks a function but not our file / hook names (gpu_window_overflow.h on unit 76's window alloc)"""
    class HookCtx:
        def __init__(self):
            self._hooks, self.game, self.db, self.dbsys, self.pat, self.prel = None, {}, {1: ('x', 'high')}, {}, {}, {}

        def hooks(self):
            if self._hooks is None:
                self._hooks = ({0x8225F650: ['gpu_window_overflow.h:41']}, [(0x82000010, 'wwe2k14_scn_arena')])
            return self._hooks
    c = HookCtx()
    b = qsheetmap.blind_ctx(c)
    hf, mids = b.hooks()
    t = repr((hf, mids))
    check(0x8225F650 in hf and mids and mids[0][0] == 0x82000010, 'E: blind: the hooked function and the mid-asm address stay')
    check('gpu_window' not in t and 'wwe2k14_' not in t and '.h:' not in t, 'E: blind: no hook file or mid-asm name of ours (%s)' % t)
    check('gpu_window_overflow.h:41' in repr(c.hooks()), 'E: the context it was made from keeps its names')


def case_d():
    import qnames
    if not os.path.exists(qnames.INDEX_DB):
        print('SKIPPED  D: no real index')
        return
    import qblind
    import qread
    import qreadcodefirst
    import qshape
    import qsheet
    ctx = qsheet.Ctx()
    ctx.hooks()
    ctx.shapes = qshape.Shaper()
    try:
        qblind.set_on(True)
        text = qreadcodefirst.build(ctx, 5, 6)[0]
        if PLANT == 'noindex':
            text = qsheetmap.strip_index(text)
        mem = qsheetmap.members_of(ctx, 5)
        check(not qsheetmap.missing_members(text, mem), 'D: unit 5 code-first sheet: every member on a line')
        soft = [l for l in text.split('\n') if l.startswith('    when') and '[[0x836EE38C]+32] != 0)' in l and '!(' not in l]
        check(any('r4=211' in l for l in soft), 'D: unit 5: c211 under the soft branch\'s condition')
        check(qsheetmap.INDEX_HEAD in text and (qsheetmap.OBJ_HEAD + ' (') in text, 'D: unit 5: the index and objects blocks are on the sheet')
        sh = qsheet.build(ctx, 5)[0]
        check(' db ' not in sh and 'read: ' not in sh and '\npage:' not in sh and 'particle_pass_draw' not in sh, 'D: blind: q sheet 5 prints no db name, stored reading or page')
        import re
        check(not re.search(r'\banc .*\.(h|cpp):\d', sh), 'D: blind: q sheet 5 prints no hook file of ours on an anc line')
        if qread.open_ro() is not None:
            import qreadmembers
            for name, fn in (('q read unit 5', lambda: qreadmembers.main('unit', ['5'])), ('q read show 5', lambda: qread.main(['show', '5']))):
                out = io.StringIO()
                with contextlib.redirect_stdout(out):
                    fn()
                o = out.getvalue()
                check('(blind:' in o and 'purpose:' not in o and 'because:' not in o and 'stored reading:' not in o,'D: blind: %s prints only the withheld line' % name)
    finally:
        qblind.set_on(False)
    sh = qsheet.build(ctx, 5)[0]
    check(' db ' in sh, 'D: not blind: q sheet 5 still prints its db names')


def main():
    case_a()
    case_b()
    case_c()
    case_e()
    case_d()
    print('%d failed' % len(FAILS))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
