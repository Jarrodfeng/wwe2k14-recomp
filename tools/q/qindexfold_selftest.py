"""Selftest of qindexfold (S112 lane INDEXFOLD): an indexed address in the shifted PowerPC form gets its exact folded form once, wherever q shows
it to a reader.

A. fold_line on the unit 2427 shapes: `((x+C << k) + base)` with and without a trailing +D, the 40-stride `(((x + (x << 2)) << 3) + base)+48`, a
   call argument, a bare `((x << 6) + base)+1824`; once per line per distinct expression; idempotent.
B. what must stay bare: a one-name value `((r10 + (r10 << 1)) << 1)`, `>>`, a register-amount shift, a load inside, a call / `@` token, a group
   after `-` or before `*`, a line with no `<<`.
C. the hooks, each through the real function: qreadcodefirst.compose, qreadtopup.compose, qdecomp.main (text, not --json), q.py print_fn (`q fn`
   decomp lines). Without the hooks these fail.
Run: py -I tools\\q\\qindexfold_selftest.py   (exit 0 = all pass)
"""
import contextlib
import io
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qindexfold as F  # noqa: E402

FAILS = []


def check(ok, what, got=''):
    print('%s  %s%s' % ('PASS' if ok else 'FAIL', what, '' if ok else '\n      got: %s' % got))
    if not ok:
        FAILS.append(what)


A2144 = '[((in_r4+2144 << 2) + in_r3)]'
A250 = '[((in_r4+250 << 4) + in_r3)+8]'
A40 = '[(((in_r4 + (in_r4 << 2)) << 3) + in_r3)+48]'


def case_a():
    for src, want in ((A2144, A2144 + ' {= in_r3+8576 + 4*in_r4}'),
                      ('[((in_r4+2191 << 2) + in_r3)] u32 x2', '[((in_r4+2191 << 2) + in_r3)] {= in_r3+8764 + 4*in_r4} u32 x2'),
                      (A250, A250 + ' {= in_r3+4008 + 16*in_r4}'),
                      ('[((in_r4+216 << 4) + in_r3)] u64', '[((in_r4+216 << 4) + in_r3)] {= in_r3+3456 + 16*in_r4} u64'),
                      ('[((in_r4+267 << 4) + in_r3)+8] u64', '[((in_r4+267 << 4) + in_r3)+8] {= in_r3+4280 + 16*in_r4} u64'),
                      (A40, A40 + ' {= in_r3+48 + 40*in_r4}'),
                      ('[(((in_r4 + (in_r4 << 2)) << 4) + in_r3)+4816] u64', '[(((in_r4 + (in_r4 << 2)) << 4) + in_r3)+4816] {= in_r3+4816 + 80*in_r4} u64'),
                      ('[((in_r4 << 6) + in_r3)+1824] vec', '[((in_r4 << 6) + in_r3)+1824] {= in_r3+1824 + 64*in_r4} vec'),
                      ('call sub_82417068(r3=(((in_r4 + (in_r4 << 2)) << 3) + in_r3)+48, r4=sp+96)',
                       'call sub_82417068(r3=(((in_r4 + (in_r4 << 2)) << 3) + in_r3)+48 {= in_r3+48 + 40*in_r4}, r4=sp+96)'),
                      ('[((in_r4+0x10 << 2) + in_r3)-4]', '[((in_r4+0x10 << 2) + in_r3)-4] {= in_r3+60 + 4*in_r4}')):
        got = F.fold_line(src)
        check(got == want, 'A: %s' % src, got)
    ln = '    if (%s <= [((in_r4+2191 << 2) + in_r3)]) { x = %s }' % (A2144, A2144)
    got = F.fold_line(ln)
    check(got.count('{= in_r3+8576 + 4*in_r4}') == 1 and got.count('{= in_r3+8764 + 4*in_r4}') == 1,
          'A: once per line per distinct expression; two distinct both folded', got)
    t = 'x\n  +7C  %s = (divwu(60,[0x8392DC40]) + %s)  (u32)\n' % (A2144, A2144)
    once = F.fold(t)
    check(F.fold(once) == once and once != t, 'A: idempotent', once)


def case_b():
    for src in ('r10@+8C = ((r10 + (r10 << 1)) << 1)',
                '[((in_r4+267 >> 4) + in_r3)]',
                '[((in_r4 << in_r5) + in_r3)]',
                '[in_r7+12] = ((rotl32([[in_r4]+3],8) | [[in_r4]+2]) << 1)',
                '(([(X)+60] - ((r10@+8C + (r10@+8C << 1)) << 1)) == 5)',
                'y = in_r5 - ((in_r4 << 2) + in_r3)+8',
                'y = ((in_r4 << 2) + in_r3) * 3',
                'y = extsh((in_r4 << 2) + in_r3)',
                '[in_r3+8952] u32, [L80@+17C+4] u8'):
        got = F.fold_line(src)
        check(got == src, 'B: bare: %s' % src, got)


DEEP = 'deep read (code-first part 1 of 1):\n-- sub_82417E00 (240 B)\n  body:\n    +7C  %s = 1  (u32)\n' % A2144
WANT = A2144 + ' {= in_r3+8576 + 4*in_r4}'


def fn_record():
    return {'func': 'sub_82417E00', 'addr': '0x82417E00', 'size': 240, 'insns': 60, 'where': None, 'host_rva': None, 'db': [],
            'claims': [], 'docs': [], 'callers': {'n_sites': 0, 'n_funcs': 0, 'list': []}, 'data_pointers': [], 'vtable_slots': [],
            'callees': [], 'indirect_calls': 0, 'indirect_jumps': 0, 'strings': [], 'addresses': [], 'constants': [],
            'decomp': ['  +7C  %s = 1  (u32)' % A2144], 'coverage': None}


def case_c():
    import qreadcodefirst
    import qreadtopup
    import qdecomp
    import qretgloss
    import qsubthis
    saved = (qretgloss.SRC, getattr(qsubthis, 'SRC', None), qdecomp.run)
    try:
        qretgloss.SRC = False      # no store loads: this case checks the fold hook only
        if hasattr(qsubthis, 'SRC'):
            qsubthis.SRC = False
        t = qreadcodefirst.compose(7, '# unit 7  x\n82417E00 240B 60i  sub_82417E00\n', DEEP, {0x82417E00})
        check(WANT in t, 'C hook qreadcodefirst.compose: the code-first sheet carries the fold', t)
        t = qreadtopup.compose(7, {}, [(0x82417E00, 240, 'cut', ['  +7C  %s = 1  (u32)' % A2144])])
        check(WANT in t, 'C hook qreadtopup.compose: the top-up sheet carries the fold', t)
        qdecomp.run = lambda con, addr, a: '{"x": "%s"}' % A2144 if a.json else 'sub_82417E00  0x82417E00  size 240\n  +7C  %s = 1' % A2144
        for argv, want in ((['sub_82417E00'], True), (['sub_82417E00', '--json'], False)):
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                qdecomp.main(argv, None, lambda con, f: (0x82417E00, None))
            check((' {= ' in buf.getvalue()) == want, 'C hook qdecomp.main %s: %s' % (' '.join(argv[1:]) or 'text', 'folded' if want else 'json untouched'),
                  buf.getvalue())
        import q
        args = type('A', (), {'limit': 8})()
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            try:
                q.print_fn(fn_record(), args)
            except Exception as e:  # noqa: BLE001 - a helper of print_fn this record lacks: the lines printed before it are still checked
                print('(print_fn stopped: %r)' % e)
        check(WANT in buf.getvalue(), 'C hook q.py print_fn: the decomp line carries the fold', buf.getvalue())
    finally:
        qretgloss.SRC, sub_src, qdecomp.run = saved
        if hasattr(qsubthis, 'SRC'):
            qsubthis.SRC = sub_src


if __name__ == '__main__':
    case_a()
    case_b()
    case_c()
    print('FAILED %d: %s' % (len(FAILS), '; '.join(FAILS)) if FAILS else 'all qindexfold checks passed')
    sys.exit(1 if FAILS else 0)
