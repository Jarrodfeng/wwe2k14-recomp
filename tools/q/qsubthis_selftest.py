"""Selftest of qsubthis (S112 lane SUBTHIS): a slot function of a table an owner's constructor stores at +N says `receives this = owner + N`.

A. lines_for / annotate on a planted source: F (slot of VI, stored at +28 of VO by C1 and C2) gets the +28 line; H (slot of VH, stored at +20 by one owner
   and +44 by another) gets one line each; G (slot of a table stored only at +0) gets none; K (slot of VK, stored at +12 of VO and at +0 of its own
   object) gets the +12 line and the own-object line; a function in no table gets none. annotate puts the line under the `-- sub_F (` block line and,
   for a function with no block, under its facts header line and its `vslot` lines; idempotent; a text without such functions is unchanged.
B. the hooks, each through the real function: qreadcodefirst.compose (every code-first sheet), qreadtopup.compose, qdecomp.main (`q decomp` print,
   not --json). Planted: a hook removed -> its check fails.
C. the real index (SKIPPED without one): the RENDER100 checker cases: unit 25475 sub_8334F998 +28, unit 9671 sub_82842C08 +20, unit 9704
   sub_82856D28 +44, unit 10017 sub_828C3120 +28; sub_8334D0E0 (no table) none.
Run: py -I tools\\q\\qsubthis_selftest.py   (exit 0 = all pass)
"""
import contextlib
import io
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qsubthis as S  # noqa: E402

FAILS = []


def check(ok, what, got=''):
    print('%s  %s%s' % ('PASS' if ok else 'FAIL', what, '' if ok else '\n      got: %s' % got))
    if not ok:
        FAILS.append(what)


F, G, H, K, N = 0x82000100, 0x82000200, 0x82000300, 0x82000400, 0x82000500
VI, VG, VH, VK, VO, VP = 0x82100000, 0x82100100, 0x82100200, 0x82100300, 0x82100400, 0x82100500
C1, C2, C3, C4 = 0x82000010, 0x82000020, 0x82000030, 0x82000040


class Planted:
    SLOTS = {F: [VI], G: [VG], H: [VH], K: [VK], N: []}
    EMB = [dict(outer=VO, off=28, inner=VI, ctor=C1, store=C1 + 8), dict(outer=VO, off=28, inner=VI, ctor=C2, store=C2 + 8),
           dict(outer=VO, off=20, inner=VH, ctor=C1, store=C1 + 12), dict(outer=VP, off=44, inner=VH, ctor=C3, store=C3 + 8),
           dict(outer=VO, off=12, inner=VK, ctor=C1, store=C1 + 16)]
    OWN = {VG: [C4], VK: [C4]}

    def slot_types(self, f):
        return self.SLOTS.get(f, [])

    def embeds(self, inner):
        return [e for e in self.EMB if e['inner'] == inner]

    def own_ctors(self, inner):
        return self.OWN.get(inner, [])

    def class_name(self, vt):
        return 'Owner' if vt == VO else None


P = Planted()
LF = S.LINE % ('vt 0x%08X object (Owner)' % VO, 28, VI, 28, 'sub_%08X, sub_%08X' % (C1, C2), 28)


def case_a():
    check(S.lines_for(F, P) == [LF], 'A F: the +28 line names the owner, the table and both storing functions', S.lines_for(F, P))
    h = S.lines_for(H, P)
    check(len(h) == 2 and '+ 20 (vtable 0x%08X stored at +20 by sub_%08X)' % (VH, C1) in h[0] and
          'vt 0x%08X object + 44 (vtable 0x%08X stored at +44 by sub_%08X)' % (VP, VH, C3) in h[1], 'A H: two owners / offsets, one line each', h)
    check(S.lines_for(G, P) == [], 'A G: a table stored only at +0 -> nothing', S.lines_for(G, P))
    k = S.lines_for(K, P)
    check(len(k) == 2 and '+ 12 (vtable' in k[0] and k[1] == S.OWN % (VK, 'sub_%08X' % C4), 'A K: the +12 line and the own-object line', k)
    check(S.lines_for(N, P) == [] and S.lines_for(0x82999999, P) == [], 'A: a function in no table -> nothing')
    sheet = ('Q\ndeep read (x):\n-- sub_%08X (240 B)\n  sub_%08X  0x%08X  size 240\n  body:\n    +0  r3=[in_r3+4]\n'
             'facts the code does not show:\n%08X 240B 60i \n vslot vt%08X[+12]\n%08X 64B 16i \n vslot vt%08X[+4]\n vslot vt%08X[+8]\n'
             '%08X 32B 8i \n vslot vt%08X[+0]\n') % (F, F, F, F, VI, H, VH, VH, G, VG)
    t = S.annotate(sheet, P)
    ls = t.split('\n')
    i = ls.index('-- sub_%08X (240 B)' % F)
    check(ls[i + 1] == '  ' + LF, 'A annotate: the line under the decomp block line', ls[i + 1])
    check(t.count(LF) == 1, 'A annotate: a function with a block is not repeated in the facts block', t)
    j = ls.index(' vslot vt%08X[+8]' % VH)
    check(ls[j + 1].startswith(' ' + S.TAG) and ls[j + 2].startswith(' ' + S.TAG) and ls[j + 3].startswith('%08X' % G),
          'A annotate: a facts function gets its lines after its header and vslot lines', '\n'.join(ls[j - 3:j + 4]))
    check(S.annotate(t, P) == t, 'A annotate: idempotent')
    plain = 'Q\n%08X 32B 8i \n vslot vt%08X[+0]\n' % (G, VG)
    check(S.annotate(plain, P) == plain, 'A annotate: no sub-object slot -> the text unchanged')
    d = S.after_header('sub_%08X  0x%08X  size 240\n  fields read: x' % (F, F), F, P)
    check(d.split('\n')[1] == '  ' + LF and d.split('\n')[2] == '  fields read: x', 'A after_header: under the q decomp header line', d)


DEEP = 'deep read (code-first part 1 of 1):\n-- sub_%08X (240 B)\n  body:\n    +14  r3=[in_r3+4]\n' % F


def case_b():
    import qreadcodefirst
    import qreadtopup
    import qdecomp
    real_src, real_run = S.SRC, qdecomp.run
    try:
        S.SRC = P
        t = qreadcodefirst.compose(7, '# unit 7  x\n%08X 240B 60i  sub_%08X\n' % (F, F), DEEP, {F})
        check(LF in t, 'B hook qreadcodefirst.compose: the code-first sheet carries the line', t)
        t = qreadtopup.compose(7, {}, [(F, 240, 'cut', ['  +14  r3=[in_r3+4]'])])
        check(LF in t, 'B hook qreadtopup.compose: the top-up sheet carries the line', t)
        qdecomp.run = lambda con, addr, a: '{"x": 1}' if a.json else 'sub_%08X  0x%08X  size 240\n  +14  r3=[in_r3+4]' % (F, F)
        for argv, want in ((['sub_%08X' % F], True), (['sub_%08X' % F, '--json'], False)):
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                qdecomp.main(argv, None, lambda con, f: (F, None))
            check((LF in buf.getvalue()) == want, 'B hook qdecomp.main %s: %s' % (' '.join(argv[1:]) or 'text', 'the line' if want else 'json untouched'),
                  buf.getvalue())
    finally:
        S.SRC, qdecomp.run = real_src, real_run


def case_c():
    try:
        src = S.IndexSrc()
    except Exception as e:  # noqa: BLE001
        print('SKIP  C: no field / code index here (%s)' % e)
        return
    for f, off, vt, unit in ((0x8334F998, 28, 0x821B5CF4, 25475), (0x82842C08, 20, 0x82037A18, 9671), (0x82856D28, 44, 0x82038500, 9704),
                             (0x828C3120, 28, 0x820414C0, 10017)):
        ls = S.lines_for(f, src)
        want = '+ %d (vtable 0x%08X stored at +%d by sub_' % (off, vt, off)
        check(any(want in ln for ln in ls), 'C unit %d: sub_%08X receives this = owner + %d' % (unit, f, off), ls)
    check(S.lines_for(0x8334D0E0, src) == [], 'C twin: sub_8334D0E0 (no table) -> nothing', S.lines_for(0x8334D0E0, src))


if __name__ == '__main__':
    case_a()
    case_b()
    case_c()
    print('FAILED %d: %s' % (len(FAILS), '; '.join(FAILS)) if FAILS else 'all qsubthis checks passed')
    sys.exit(1 if FAILS else 0)
