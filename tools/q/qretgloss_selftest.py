"""Selftest of qretgloss (S112 lane RETGLOSS): a callee whose every return is a constant (or a 0/1 test) says what it returns and when, once per
decompiled function, wherever q shows it to a reader.

A. gloss_of on planted rows: a constant, a constant select (the row's `...` cut kept), the 0/1 test; a non-constant return, a tail edge, an extra
   bctr and a function with no return row get nothing; the cap and `+k more`; the when clipped.
B. annotate: under the first line naming a callee, once per section (a `-- sub_X` block, a facts header line), never the section's own function;
   indented two more than the line; idempotent; a text without such a callee untouched.
C. the hooks, each through the real function: qreadcodefirst.compose, qreadtopup.compose, qdecomp.main (text, not --json), q.py print_fn (`q fn`
   on a planted record). Planted: each hook removed -> its check fails.
D. the real store and code index (SKIP when not built): sub_82823FC8 (unit 9538) says 1 if its +2C call returns 0; sub_827AB1A8 (unit 8619) says
   1 at +B0; the twin sub_822BBFA8 (a subfe return) gets nothing.
Run: py -I tools\\q\\qretgloss_selftest.py   (exit 0 = all pass)
"""
import contextlib
import io
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qretgloss as R  # noqa: E402

FAILS = []


def check(ok, what, got=''):
    print('%s  %s%s' % ('PASS' if ok else 'FAIL', what, '' if ok else '\n      got: %s' % got))
    if not ok:
        FAILS.append(what)


def ret(at, text, when=None):
    return {'at': at, 'kind': 'return', 'text': text, 'when': when}


C1, SEL, TST, VAR, TAIL, BCTR, NORET, MANY, SW, CALLER, OTHER = (0x82100000 + 0x100 * k for k in range(11))
ROWS = {
    C1: [{'at': '+8', 'kind': 'call', 'text': 'sub_82200000(r3=1)', 'when': None}, ret('+13C', 'r3=1, f1=L-16@+F4', '(+1 earlier exit)'),
         ret('+144', 'r3=0, f1=L-16@+F4', '(d <= -half)')],
    SEL: [ret('+9C', 'r3=r3@827AB23C{0 | 0 | 1 | 1 | ...}', '([in_r3+20] == 0)'), ret('+B0', 'r3=1', '(+2 earlier exits)')],
    TST: [ret('+44', 'r3=(rotl32(cntlzw(ret#2C),27) & 1)', '([in_r3+12] == -1)')],
    VAR: [ret('+10', 'r3=1'), ret('+20', 'r3=subfe(ret#88-1,ret#88,(ret#88 != 0))')],
    TAIL: [ret('+10', 'r3=0')],
    BCTR: [ret('+10', 'r3=0')],
    NORET: [{'at': '+8', 'kind': 'call', 'text': 'sub_82200000(r3=1)', 'when': None}],
    MANY: [ret('+%X' % (4 * k), 'r3=%d' % (k & 1), '([in_r3+%d] == 0) && ([[in_r3+%d]+16] != 0) && ([[[in_r3+%d]+8]+4] != 12345678)' % (k, k, k))
           for k in range(5)],
    SW: [{'at': '+4', 'kind': 'switch', 'text': 'on r3: 0 -> @1', 'when': None}, ret('+10', 'r3=2')],
}


class Planted:
    def rows(self, f):
        return ROWS.get(f)

    def exits_ok(self, f, n_switch):
        return f not in (TAIL, BCTR) and (f != SW or n_switch >= 1)


P = Planted()
G_C1 = '[sub_%08X returns: 1 at +13C when (+1 earlier exit); 0 at +144 when (d <= -half)]' % C1
G_TST = '[sub_%08X returns: 1 if ret#2C == 0 else 0 at +44 when ([in_r3+12] == -1) (ret#H = its own call at +H)]' % TST


def case_a():
    g = lambda f: R.gloss_of(f, P)  # noqa: E731
    check(g(C1) == G_C1, 'A constant: both returns with their when, f1 left out', g(C1))
    check(g(SEL) == '[sub_%08X returns: one of {0, 1, ...} at +9C when ([in_r3+20] == 0); 1 at +B0 when (+2 earlier exits)]' % SEL,
          'A constant select: the values deduped, the row\'s cut kept', g(SEL))
    check(g(TST) == G_TST, 'A 0/1 test: cntlzw idiom read as `1 if X == 0 else 0`, ret# said to be its own', g(TST))
    for f, why in ((VAR, 'a non-constant return'), (TAIL, 'a tail edge'), (BCTR, 'an indirect jump past its switch rows'), (NORET, 'no return row'),
                   (0x82999999, 'not in the store')):
        check(g(f) is None, 'A: %s -> nothing' % why, g(f))
    check(g(SW) == '[sub_%08X returns: 2 at +10]' % SW, 'A: a bctr matched by a switch row is fine, a row with no when has none', g(SW))
    m = g(MANY)
    check(m is not None and m.count(' at +') == R.MAX_ROWS and m.endswith('; +2 more: q branches sub_%08X]' % MANY) and '...' in m
          and all(len(p) < R.WHEN_MAX + 30 for p in m[len(R.HEAD % MANY):].split('; ')),'A: capped at MAX_ROWS, `+k more` with the q call, the when clipped', m)
    check(R.value_text('f1=1') is None and R.value_text('r3=r3@8{0 | ret#4}') is None and R.value_text('r3=0x10, f1=2') == '0x10',
          'A value_text: no r3 / a non-constant select -> None; hex kept')


def case_b():
    text = ('Q\n-- sub_%08X (240 B)\n  sub_%08X  0x%08X  size 240\n  calls:          sub_%08X, sub_%08X, sub_%08X\n  body:\n'
            '    +10  call#10 sub_%08X(r3=1)\n    +20  call#20 sub_%08X(r3=2)\n-- sub_%08X (100 B)\n  body:\n    +8  call#8 sub_%08X(r3=1)\n'
            '-- sub_%08X (64 B)\n  body:\n    +4  call#4 sub_%08X(r3=1)\n'
            'index of every function of the unit (2):\n  sub_%08X 64B br1\nobjects (who stores):\n  0x83000000: stored by sub_%08X\n'
            'facts:\n%08X 240B 60i  sub_%08X\n callees: sub_%08X\n%08X 64B 16i  sub_%08X\n') % (
                CALLER, CALLER, CALLER, C1, VAR, TST, C1, TST, OTHER, C1, C1, C1, TST, TST, CALLER, CALLER, C1, C1, C1)
    t = R.annotate(text, src=P)
    ls = t.split('\n')
    i = ls.index('  calls:          sub_%08X, sub_%08X, sub_%08X' % (C1, VAR, TST))
    check(ls[i + 1] == '    ' + G_C1 and ls[i + 2] == '    ' + G_TST and ls[i + 3] == '  body:', 'B: under the first naming line, in its order, indented +2',
          '\n'.join(ls[i:i + 4]))
    check(t.count(G_C1) == 3 and t.count(G_TST) == 1, 'B: once per section (CALLER block, OTHER block, CALLER facts); C1 never glosses itself; '
          'the index / objects blocks get none', t)
    j = ls.index('    +8  call#8 sub_%08X(r3=1)' % C1)
    check(ls[j + 1] == '      ' + G_C1, 'B: a new `-- sub_X` block is a new section', ls[j + 1])
    check(R.annotate(t, src=P) == t, 'B: idempotent')
    plain = 'Q\n  +10 call#10 sub_%08X(r3=1)\n' % VAR
    check(R.annotate(plain, src=P) == plain, 'B: no qualifying callee -> the text unchanged')
    d = R.annotate('sub_%08X  0x%08X  size 240\n  calls: sub_%08X\n  +4 call#4 sub_%08X()' % (C1, C1, C1, TST), C1, P)
    check(d.count(G_TST) == 1 and G_C1 not in d, 'B: q decomp text: own given, never glossed itself', d)


DEEP = 'deep read (code-first part 1 of 1):\n-- sub_%08X (240 B)\n  body:\n    +14C  call#14C sub_%08X(r3=1)\n' % (CALLER, C1)


def fn_record():
    return {'func': 'sub_%08X' % CALLER, 'addr': '0x%08X' % CALLER, 'size': 240, 'insns': 60, 'where': None, 'host_rva': None, 'db': [],
            'claims': [], 'docs': [], 'callers': {'n_sites': 0, 'n_funcs': 0, 'list': []}, 'data_pointers': [], 'vtable_slots': [],
            'callees': [{'func': 'sub_%08X' % C1, 'n': 1, 'kinds': ['call']}, {'func': 'sub_%08X' % VAR, 'n': 1, 'kinds': ['call']}],
            'indirect_calls': 0, 'indirect_jumps': 0, 'strings': [], 'addresses': [], 'constants': [], 'decomp': [], 'coverage': None}


def case_c():
    import qreadcodefirst
    import qreadtopup
    import qdecomp
    real_src, real_run = R.SRC, qdecomp.run
    try:
        R.SRC = P
        t = qreadcodefirst.compose(7, '# unit 7  x\n%08X 240B 60i  sub_%08X\n' % (CALLER, CALLER), DEEP, {CALLER})
        check(G_C1 in t, 'C hook qreadcodefirst.compose: the code-first sheet carries the gloss', t)
        t = qreadtopup.compose(7, {}, [(CALLER, 240, 'cut', ['  +14C  call#14C sub_%08X(r3=1)' % C1])])
        check(G_C1 in t, 'C hook qreadtopup.compose: the top-up sheet carries the gloss', t)
        qdecomp.run = lambda con, addr, a: '{"x": 1}' if a.json else 'sub_%08X  0x%08X  size 240\n  +14C  call#14C sub_%08X(r3=1)' % (CALLER, CALLER, C1)
        for argv, want in ((['sub_%08X' % CALLER], True), (['sub_%08X' % CALLER, '--json'], False)):
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                qdecomp.main(argv, None, lambda con, f: (CALLER, None))
            check((G_C1 in buf.getvalue()) == want, 'C hook qdecomp.main %s: %s' % (' '.join(argv[1:]) or 'text', 'glossed' if want else 'json untouched'),
                  buf.getvalue())
        import q
        args = type('A', (), {'limit': 8})()
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            try:
                q.print_fn(fn_record(), args)
            except Exception as e:  # noqa: BLE001 - a helper of print_fn this record lacks: the lines printed before it are still checked
                print('(print_fn stopped: %r)' % e)
        o = buf.getvalue().split('\n')
        k = next((n for n, ln in enumerate(o) if ln.startswith('  callees (')), None)
        check(k is not None and o[k + 1] == '  ' + G_C1 and 'sub_%08X returns' % VAR not in buf.getvalue(),
              'C hook q.py print_fn: under the callees line, only the qualifying callee', buf.getvalue())
    finally:
        R.SRC, qdecomp.run = real_src, real_run


def case_d():
    try:
        src = R.StoreSrc()
    except Exception as e:  # noqa: BLE001
        print('SKIP  D: no branches store / code index here (%s)' % e)
        return
    a = R.gloss_of(0x82823FC8, src) or ''
    check('1 if ret#2C == 0 else 0 at +44' in a and '1 if L80@+60 == 0 else 0 at +78' in a, 'D unit 9538: sub_82823FC8 is 1 when its call returns 0', a)
    b = R.gloss_of(0x827AB1A8, src) or ''
    check('1 at +B0 when (+2 earlier exits)' in b and 'one of {0, 1, ...} at +9C' in b, 'D unit 8619: sub_827AB1A8 says 1 at +B0', b)
    check(R.gloss_of(0x822BBFA8, src) is None, 'D twin: sub_822BBFA8 (a subfe return) -> nothing', R.gloss_of(0x822BBFA8, src))


if __name__ == '__main__':
    case_a()
    case_b()
    case_c()
    case_d()
    print('FAILED %d: %s' % (len(FAILS), '; '.join(FAILS)) if FAILS else 'all qretgloss checks passed')
    sys.exit(1 if FAILS else 0)
