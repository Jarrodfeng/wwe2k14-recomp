"""Selftest of qcallgloss (S112 lane ALLOCGLOSS): the bytes / units allocator pair is glossed wherever q shows it to a reader.

A. gloss_line on the line shapes the RENDER100 sheets carry (unit 5690): a body call line, a branch-outline row with its `[ret#X = sub_82C2E1E0]` note, a
   writes-by-condition group, the objects block's size chain with both arms, the pick call, the `calls:` header; idempotent; a line without them untouched.
B. the hooks, each through the real function: qreadcodefirst.compose (every code-first sheet), qreadtopup.compose, qdecomp.main (`q decomp` print, not
   --json) and qbranches.main (`q branches` print, not --json). Planted: each hook removed -> its check fails.
Run: py -I tools\\q\\qcallgloss_selftest.py   (exit 0 = all pass)
"""
import contextlib
import io
import os
import sys
import types

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qcallgloss as G  # noqa: E402

FAILS = []


def check(ok, what, got=''):
    print('%s  %s%s' % ('PASS' if ok else 'FAIL', what, '' if ok else '\n      got: %s' % got))
    if not ok:
        FAILS.append(what)


PAIR = G.PAIR % 0x82C2E1E0


def case_a():
    g = G.gloss_line
    body_b = '        +140  call#140 sub_82C2DCD8(r3=80, r4=1, r5=0)'
    body_u = '        +14C  call#14C sub_82C2F5A8(r3=5, r4=1, r5=0)'
    check(g(body_b) == '        +140  call#140 sub_82C2DCD8(r3=80 [bytes allocator: 80 B], r4=1, r5=0)', 'A body: the bytes allocator call says bytes', g(body_b))
    check(g(body_u) == '        +14C  call#14C sub_82C2F5A8(r3=5 [units allocator: 5 x 16 = 80 B], r4=1, r5=0)', 'A body: the units count is turned into bytes', g(body_u))
    named = '  +14C  call#14C sub_82C2F5A8 (some_db_name)(r3=0x6D, r4=2)'
    check('(r3=0x6D [units allocator: 109 x 16 = 1744 B], r4=2)' in g(named), 'A body: a db-named call and a hex count', g(named))
    out = '      +2C4 call sub_82C2F5A8(r3=109, r4=2, r5=0) when ([[0x836F4C74]+28] != 0) && !(ret#2A0 != 0)   [ret#2A0 = sub_82C2E1E0]'
    check('(r3=109 [units allocator: 109 x 16 = 1744 B], r4=2' in g(out) and g(out).endswith(PAIR), 'A outline: size and the one-allocation marker', g(out))
    cond = '    when ([[0x836F4C74]+28] != 0) && !(ret#2A0 != 0): +2C4 sub_82C2F5A8(r3=109, r4=2, r5=0)'
    check(g(cond).endswith('sub_82C2F5A8(r3=109 [units allocator: 109 x 16 = 1744 B], r4=2, r5=0)'), 'A cond_lines: the group row glossed', g(cond))
    obj = '  0x83767B74: stored by sub_8233A2B8 [= sub_825C9580(sub_82C2DCD8(1088) | sub_82C2F5A8(68))]; cleared (= 0) by sub_823C6F38'
    check('sub_82C2DCD8(1088 [bytes allocator: 1088 B]) | sub_82C2F5A8(68 [units allocator: 68 x 16 = 1088 B])' in g(obj) and g(obj).endswith(PAIR),
          'A objects: both arms sized, one marker on the pair', g(obj))
    pick = '      +2A0 call sub_82C2E1E0(r3=ret#200, r6=48) when ([[0x836F4C74]+28] != 0)'
    check(g(pick).endswith(G.PICK_TEXT % (0x82C2E1E0, 0x82C2DCD8, 0x82C2F5A8)), 'A pick: the choice call says what it picks', g(pick))
    calls = '   calls:          sub_82C2E1E0 x3, sub_82C2DCD8 x3, sub_82C2F5A8 x3'
    check(PAIR in g(calls) and '[sub_82C2F5A8 = the units allocator: r3 counts 16-byte units]' in g(calls), 'A calls header: both named, the pair marked', g(calls))
    loose = '  +10  call#10 sub_82C2F5A8(r3=r30@82000010, r4=2)'
    check(g(loose).endswith('[sub_82C2F5A8 = the units allocator: r3 counts 16-byte units]'), 'A: a size that is not a number gets the unit, not a number', g(loose))
    for ln in (body_u, out, obj, pick, calls):
        check(g(g(ln)) == g(ln), 'A idempotent: %s' % ln.strip()[:40], g(g(ln)))
    other = '  +10  call#10 sub_82C2DCD9(r3=5)  sub_82C79000(r3=5)'
    check(g(other) == other and G.gloss('a\nb') == 'a\nb', 'A: other functions untouched')
    check(G.gloss(body_b + '\n' + body_u + '\n') == g(body_b) + '\n' + g(body_u) + '\n', 'A gloss: per line, endings kept')


DEEP = 'deep read (code-first part 1 of 1):\n-- sub_82000000 (240 B)\n  body:\n    +14C  call#14C sub_82C2F5A8(r3=109, r4=2, r5=0)\n'
GLOSSED = '(r3=109 [units allocator: 109 x 16 = 1744 B], r4=2'


def case_b():
    import qreadcodefirst
    import qreadtopup
    t = qreadcodefirst.compose(7, '# unit 7  x\n82000000 240B 60i  sub_82000000\n', DEEP, {0x82000000})
    check(GLOSSED in t, 'B hook qreadcodefirst.compose: the code-first sheet is glossed', t)
    t = qreadtopup.compose(7, {}, [(0x82000000, 240, 'cut', ['  +14C  call#14C sub_82C2F5A8(r3=109, r4=2, r5=0)'])])
    check(GLOSSED in t, 'B hook qreadtopup.compose: the top-up sheet is glossed', t)

    import qdecomp
    real_run = qdecomp.run
    try:
        qdecomp.run = lambda con, addr, a: '{"x": 1}' if a.json else '  +14C  call#14C sub_82C2F5A8(r3=109, r4=2, r5=0)'
        for argv, want in ((['sub_82000000'], True), (['sub_82000000', '--json'], False)):
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                qdecomp.main(argv, None, lambda con, f: (0x82000000, None))
            check((GLOSSED in buf.getvalue()) == want and ('--json' not in argv or buf.getvalue().strip() == '{"x": 1}'),
                  'B hook qdecomp.main %s: %s' % (' '.join(argv), 'glossed' if want else 'json untouched'), buf.getvalue())
    finally:
        qdecomp.run = real_run

    import qbranches
    real_load = qbranches.load_store
    row = {'at': '+14C', 'kind': 'call', 'text': 'sub_82C2F5A8(r3=109, r4=2, r5=0)', 'when': '(ret#140 == 0)'}
    try:
        qbranches.load_store = lambda: {'funcs': {'sub_82000000': {'name': None, 'unit': 7, 'rows': [row], 'tables': []}}}
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            qbranches.main(['sub_82000000'])
        check(GLOSSED in buf.getvalue(), 'B hook qbranches.main: the rows printed glossed', buf.getvalue())
        check(qbranches.row_line(row) == '+14C call sub_82C2F5A8(r3=109, r4=2, r5=0) when (ret#140 == 0)', 'B: qbranches.row_line itself stays bare (parsed by tools)')
    finally:
        qbranches.load_store = real_load


if __name__ == '__main__':
    case_a()
    case_b()
    print('FAILED %d: %s' % (len(FAILS), '; '.join(FAILS)) if FAILS else 'all qcallgloss checks passed')
    sys.exit(1 if FAILS else 0)
