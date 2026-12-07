"""Self-test of the reach guards of tools/q/qdecomp_lines.parse_fx (S111 PARSEFX): `py -I tools/q/qdecomp_lines_selftest.py [--no-real]`   (0 game runs)

A. Planted decomp text (the real printed shape, invented addresses) through the production parser:
   the two nested then-blocks that both return and skip to the same label (the code after them runs when either condition is false, not only the outer);
   an ordinary if / else join (each arm its own guard, the code after the join none); a then-body that falls through (no guard after it);
   a forward goto past a return (the label runs only when the goto's condition holds); a `do { } while` inside an `if` (the code after the loop keeps
   the `if`); a backward jump to a shared return (its guard is not known from the text above it: none); the OR literal's text and its evaluation.
   Each with its twin (the wrong expectation must FAIL); the twins of the two-return join, the loop and the goto are what the parser before PARSEFX gave.
B. The real tree (SKIP without the q index / generated tree): sub_828ED218's three stores and its return of 1 run when the word at +8 is 0 or 3
   (TOOLREAD2 read it from the listing), not only when it is 0.
Exit 0 = all pass, 1 = a check failed, 2 = a planted twin was NOT caught.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qdecomp_lines as dl  # noqa: E402

FAILS, TWINS = [], []


def check(name, cond, detail=''):
    if cond:
        print('ok   ' + name)
    else:
        FAILS.append(name)
        print('FAIL %s %s' % (name, str(detail)[:600]))


def twin(name, wrong_holds):
    if wrong_holds:
        TWINS.append(name)
        print('TWIN NOT CAUGHT ' + name)
    else:
        print('ok   twin %s (the wrong expectation fails)' % name)


def terms(guards):
    """a guard tuple -> its paths as a set of frozensets of literals (the common literals joined to each term of the OR literal)"""
    plain = [g for g in guards if isinstance(g[0], str)]
    ors = [g for g in guards if not isinstance(g[0], str)]
    if not ors:
        return {frozenset(plain)}
    return {frozenset(plain + list(t)) for t in ors[0][0]}


def ev_at(fx, off):
    return next(e for e in fx.events if e['off'] == off)


def runs(fx, off, r4):
    return dl.guards_hold(ev_at(fx, off)['guards'], {'in_r4': r4})


TWO_RET = [
    '@82F10000  [listing :1]',
    '  +0  r10 = u32 [in_r3+8]',
    'if (in_r4 != 0) {   // +C, skips to @82F10020',
    '  @82F10010  [listing :2]',
    '  if (in_r4 != 3) {   // +14, skips to @82F10020',
    '    @82F10018  [listing :3]',
    '      +1C  return r3=0',
    '  }',
    '}',
    '@82F10020  [listing :4]',
    '  +24  [in_r3] = in_r5  (u32)',
    '  +34  return r3=1',
]

IF_ELSE = [
    '@82F20000  [listing :1]',
    'if (in_r4 == 1) {   // +8, else @82F20018',
    '  @82F2000C  [listing :2]',
    '    +10  [in_r3] = 5  (u32)',
    '} else {',
    '  @82F20018  [listing :3]',
    '    +18  [in_r3] = 7  (u32)',
    '}   // join @82F20020',
    '@82F20020  [listing :4]',
    '  +20  [in_r3+4] = 1  (u32)',
    '  +24  return r3=0',
]

FALLS = [
    '@82F30000  [listing :1]',
    'if (in_r4 == 1) {   // +8, skips to @82F30014',
    '  @82F3000C  [listing :2]',
    '    +C  [in_r3] = 5  (u32)',
    '}',
    '@82F30014  [listing :3]',
    '  +14  [in_r3+4] = 1  (u32)',
    '  +18  return r3=0',
]

GOTO = [
    '@82F40000  [listing :1]',
    '  +C  if (in_r4 == 0) goto @82F40020',
    '@82F40010  [listing :2]',
    '  +10  [in_r3] = 2  (u32)',
    '  +14  return r3=0',
    '@82F40020  [listing :3]',
    '  +20  [in_r3] = 1  (u32)',
    '  +24  return r3=1',
]

LOOP = [
    '@82F50000  [listing :1]',
    'if (in_r4 != 0) {   // +8, skips to @82F50040',
    '  @82F5000C  [listing :2]',
    '  do {',
    '    @82F50010  [listing :3]  (loop head; back edge from @82F50010)',
    '      +14  [in_r3] = 0  (u32)',
    '  } while (r31@82F50010+1 <u 8);   // +1C',
    '  @82F50020  [listing :4]',
    '    +24  [in_r3+4] = 1  (u32)',
    '}',
    '@82F50040  [listing :5]',
    '  +44  return r3=0',
]

# reviewer (S111 PARSEFX): a jump from above into a `do {` head (the decomp's do-while test leaves the head's own predecessors free): the loop is entered
# by the fall-through into `do {` OR that jump, so the code after the loop (and a label in the loop that falls back to the loop's entry) runs for r4 == 0 too
GOTO_INTO_DO = [
    '@82F70000  [listing :1]',
    '  +0  if (in_r4 == 0) goto @82F70010',
    '@82F70004  [listing :2]',
    '  +4  [in_r3] = 1  (u32)',
    'do {',
    '  @82F70010  [listing :3]  (loop head; back edge from @82F70030)',
    '    +14  r10 = u32 [in_r3+4]',
    '  if (r10@+14 != 0) {   // +18, skips to @82F70028',
    '    @82F7001C  [listing :4]',
    '      +20  return r3=1',
    '  }',
    '  @82F70028  [listing :5]',
    '    +28  [in_r3+8] = 2  (u32)',
    '  @82F70030  [listing :6]  (loop head; back edge from @82F70030)',
    '    +30  [in_r3+C] = 2  (u32)',
    '} while (r31@82F70010+1 <u 8);   // +34',
    '@82F70038  [listing :7]',
    '  +38  [in_r3+10] = 1  (u32)',
    '  +3C  return r3=0',
]

BACK = [
    '@82F60000  [listing :1]',
    '  +C  if (in_r4 == 0) goto @82F60018',
    '@82F60010  (loop head; back edge from @82F60018)',
    '  +14  return r3=0',
    '@82F60018  [listing :2]',
    '  +1C  if (in_r5 != 0) goto @82F60010 (loop back)',
    '@82F60020  [listing :3]',
    '  +24  return r3=1',
]


def planted():
    f = dl.parse_fx(0x82F10000, TWO_RET)
    want = {frozenset({('in_r4 != 0', False)}), frozenset({('in_r4 != 3', False)})}
    check('A two returning then-blocks into one label: the code after them has two paths, r4 == 0 or r4 == 3', terms(ev_at(f, 0x24)['guards']) == want,
          ev_at(f, 0x24)['guards'])
    check('A ... decided per value: runs for r4 = 0 and r4 = 3, not for r4 = 5; the return of 1 likewise',
          runs(f, 0x24, 0) and runs(f, 0x24, 3) and not runs(f, 0x24, 5) and runs(f, 0x34, 3), '')
    check('A ... the block guard of the join label is the same OR', terms(f.bguards['82F10020']) == want, f.bguards)
    check('A ... the inner return keeps both conditions', terms(ev_at(f, 0x1C)['guards']) == {frozenset({('in_r4 != 0', True), ('in_r4 != 3', True)})},
          ev_at(f, 0x1C)['guards'])
    twin('A two-return join: the store runs only when r4 == 0 (the parser before PARSEFX)', ev_at(f, 0x24)['guards'] == (('in_r4 != 0', False),))
    twin('A two-return join: the store does not run for r4 = 3', not runs(f, 0x24, 3))
    check('A the OR literal reads as text', dl.guard_text(*ev_at(f, 0x24)['guards'][0]) in ('(!in_r4 != 3 || !in_r4 != 0)', '(!in_r4 != 0 || !in_r4 != 3)'),
          dl.guard_text(*ev_at(f, 0x24)['guards'][0]))
    check('A the OR literal names its parameter', dl.guard_params(ev_at(f, 0x24)['guards']) == {'in_r4'}, dl.guard_params(ev_at(f, 0x24)['guards']))

    e = dl.parse_fx(0x82F20000, IF_ELSE)
    check('A if / else: the then-arm under r4 == 1, the else-arm under its negation, the code after the join under nothing',
          ev_at(e, 0x10)['guards'] == (('in_r4 == 1', True),) and ev_at(e, 0x18)['guards'] == (('in_r4 == 1', False),) and ev_at(e, 0x20)['guards'] == (),
          [x['guards'] for x in e.events])
    twin('A if / else: the code after the join keeps the else-arm guard', ev_at(e, 0x20)['guards'] == (('in_r4 == 1', False),))

    t = dl.parse_fx(0x82F30000, FALLS)
    check('A a then-body that falls through: the code after it has no guard', ev_at(t, 0x14)['guards'] == () and ev_at(t, 0xC)['guards'] == (('in_r4 == 1', True),),
          [x['guards'] for x in t.events])
    twin('A a then-body that falls through guards the code after it', ev_at(t, 0x14)['guards'] != ())

    g = dl.parse_fx(0x82F40000, GOTO)
    check('A a forward goto past a return: its label runs only when r4 == 0, the code before the return only when r4 != 0',
          runs(g, 0x20, 0) and not runs(g, 0x20, 1) and runs(g, 0x10, 1) and not runs(g, 0x10, 0), [x['guards'] for x in g.events])
    twin('A the goto target runs for any r4 (the parser before PARSEFX)', runs(g, 0x20, 1))

    lp = dl.parse_fx(0x82F50000, LOOP)
    check('A a do-while inside an `if`: the code after the loop keeps the `if`, the code after the `if` has none',
          ev_at(lp, 0x24)['guards'] == (('in_r4 != 0', True),) and ev_at(lp, 0x44)['guards'] == () and ev_at(lp, 0x14)['guards'] == (('in_r4 != 0', True),),
          [x['guards'] for x in lp.events])
    twin('A the loop close pops the `if` (the parser before PARSEFX)', ev_at(lp, 0x24)['guards'] == ())

    gd = dl.parse_fx(0x82F70000, GOTO_INTO_DO)
    check('A a goto from above into a do-loop head: the code after the loop and the in-loop fallback label run for any r4, the code the goto skips only for r4 != 0',
          ev_at(gd, 0x38)['guards'] == () and ev_at(gd, 0x30)['guards'] == () and runs(gd, 0x3C, 0) and not runs(gd, 0x4, 0),
          [(hex(x['off']), x['guards']) for x in gd.events])
    twin('A goto into a do head: the code after the loop runs only when r4 != 0 (the do frame entered by the fall-through alone)', not runs(gd, 0x38, 0))

    b = dl.parse_fx(0x82F60000, BACK)
    check('A a backward jump into a shared return: no guard on it (its other path is below it)', ev_at(b, 0x14)['guards'] == (),
          [x['guards'] for x in b.events])
    twin('A the shared return runs only when r4 != 0', not runs(b, 0x14, 0))
    check('A ... the code after the backward goto runs when r4 == 0 and r5 == 0',
          terms(ev_at(b, 0x24)['guards']) == {frozenset({('in_r4 == 0', True), ('in_r5 != 0', False)})}, ev_at(b, 0x24)['guards'])


def real():
    try:
        import q as qmod
        import qdecomp
        con = qmod.connect(qmod.DB)
    except Exception as ex:  # noqa: BLE001
        print('SKIP B (no q index: %s)' % ex)
        return
    if not os.path.isdir(qdecomp.GEN):
        print('SKIP B (no generated/ tree)')
        return
    f = dl.parse_fx(0x828ED218, qdecomp.decompile(con, 0x828ED218)['lines'])
    want = {frozenset({('[in_r3+8] != 0', False)}), frozenset({('[in_r3+8] != 3', False)})}
    ws = [x for x in f.events if x['k'] == 'W']
    rets = [x for x in f.events if x['k'] == 'RET']
    check('B real: sub_828ED218 three stores, each when [+8] == 0 or [+8] == 3', len(ws) == 3 and all(terms(x['guards']) == want for x in ws),
          [(hex(x['off']), x['guards']) for x in ws])
    check('B real: sub_828ED218 its last return (r3 = 1) under the same two paths', rets and terms(rets[-1]['guards']) == want, rets[-1]['guards'] if rets else None)
    twin('B real: the stores run only when [+8] == 0 (the parser before PARSEFX)', any(x['guards'] == (('[in_r3+8] != 0', False),) for x in ws))


def memo_cases():
    """S115 QTAIL2: Eval.resolve is memoised; on loop-carried (cyclic) phis one Eval asked many texts in turn answers exactly what a fresh Eval per
    text answers, and a chain of phis that re-expanded per use (the 120 s `q slots g:0x835E4CD8`) resolves in a bounded number of expansions"""
    class Fx:
        events = []
        defs = {'a': 'b + 4', 'c': 'a * 2', 'd': 'e + a'}
        phis = {'b': [('L1', '0x10'), ('L2', 'b + 8')], 'e': [('L3', 'd'), ('L4', 'c - 4')]}
    texts = ['c + a', 'd', 'e', 'b', 'a + e + 4', 'd + d']
    one = dl.Eval(Fx())
    got = [one.alts(t) for t in texts]
    fresh = [dl.Eval(Fx()).alts(t) for t in texts]
    check('memo: one Eval asked in turn = a fresh Eval per text (cyclic phis)', got == fresh, (got, fresh))

    class Chain:
        events = []
        defs = {}
        phis = {'v%d' % i: [('A%d' % i, 'v%d + 4' % (i + 1)), ('B%d' % i, 'v%d + 8' % (i + 1))] for i in range(14)}
    calls = [0]
    ev = dl.Eval(Chain())
    real = ev.alts

    def counted(text):
        calls[0] += 1
        return real(text)
    ev.alts = counted
    ev.alts('v0')
    check('memo: a 14-deep phi chain parses each arm once (%d texts; per use it was 2^15)' % calls[0], calls[0] <= 2 * 15 + 1, calls[0])

    # QTAIL2 review: the reference is the UNMEMOISED resolve (main's code), not a fresh memo Eval. Cyclic phis whose expansion overflows MAX_ALTS
    # (an Opaque raised before the cut was reached): a result kept by plain name after "no cycle met" was reused under another busy set
    # (fuzz: 2 of 16,000 random graphs; these are the two found)
    class Ref(dl.Eval):
        def resolve(self, name):
            if name in self.busy:
                return None
            return self._resolve(name)
    graphs = [
        ({'v3': 'v0 - 0x3B', 'v6': 'v5 * 2 + v5 + v1 * 4'},
         {'v0': [('Lv0_0', 'v2 + v5 + v2')], 'v1': [('Lv1_0', 'v6 - 0x24'), ('Lv1_1', 'v0 * 3 + v2'), ('Lv1_2', 'v6 + 0x1E + v5 * 2')],
          'v2': [('Lv2_0', 'v1 * 2 + 0x1F'), ('Lv2_1', '0x2A + v2')], 'v4': [('Lv4_0', 'v3'), ('Lv4_1', 'v0 - v5'), ('Lv4_2', '0x14 + 0x2')],
          'v5': [('Lv5_0', 'v6 + v0 + v0 * 4')]},
         ['v6', 'v3', 'v4 + v3', 'v1 + v0']),
        ({'v0': 'v8 * 4', 'v3': 'v1', 'v6': 'v4', 'v7': 'v2'},
         {'v1': [('Lv1_0', 'v0 * 2 - v2'), ('Lv1_1', 'v8 + v0'), ('Lv1_2', '0xD + v7 * 3 + v4')],
          'v2': [('Lv2_0', '0x2D + v0 * 2 + v1'), ('Lv2_1', 'v3'), ('Lv2_2', 'v1 * 3 + v3')],
          'v4': [('Lv4_0', 'v2 * 3 + v0 + v1'), ('Lv4_1', 'v0 + v5 + 0x37'), ('Lv4_2', 'v4 + v6')], 'v5': [('Lv5_0', 'v5')],
          'v8': [('Lv8_0', 'v4 + v4 + v3')]},
         ['v0', 'v5 + v5', 'v7', 'v2', 'v4', 'v8', 'v7 + v7', 'v3']),
    ]
    for gi, (defs, phis, asked) in enumerate(graphs):
        G2 = type('G2', (), {'events': [], 'defs': defs, 'phis': phis})
        one = dl.Eval(G2())
        diff = [t for t in asked if one.alts(t) != Ref(G2()).alts(t)]
        check('memo: cyclic phis past MAX_ALTS, one Eval asked in turn = the unmemoised resolve (graph %d)' % gi, not diff, diff)


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    planted()
    memo_cases()
    if '--no-real' not in argv:
        real()
    print('qdecomp_lines_selftest: %d failed, %d twins not caught' % (len(FAILS), len(TWINS)))
    return 1 if FAILS else (2 if TWINS else 0)


if __name__ == '__main__':
    sys.exit(main())
