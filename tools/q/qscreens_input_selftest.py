r"""qscreens_input_selftest: twins for `q screens --input` (tools\q\qscreens_input.py). Planted vtables, ctors, decomp lines and units; no index.

    py -I tools\q\qscreens_input_selftest.py

Seen to FAIL before the module exists by construction (the import raises ImportError); each case also fails on the fault it names (a mixin stored at the wrong offset, a
destructor taken for the ctor, a shared base joining its derived classes, a rect field read from the wrong argument).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import qscreens_input as I  # noqa: E402

FAILS = []


def check(ok, what):
    if not ok:
        FAILS.append(what)
        print('FAIL', what)


MOVE_LINES = [
    'if ([in_r3+32] != 0) {   // +24',
    '  if ([in_r3+24] != 0) {   // +30',
    '    +40  r8 = u32 [([in_r3+12] << 4)+2181100816]',
    '    if (([([in_r3+12] << 4)+2181100816] & [in_r3+56]) != 0) {   // +4C',
    '      +58  [in_r3+20] = [in_r3+20]-1  (u32)',
    '      if (cr0.lt) {',
    '        if ([in_r3+28] != 0) {   // +68',
    '          +78  [in_r3+20] = [in_r3+24]-1  (u32)',
    '          +90  [in_r3+80] = ([in_r3+80] | 1)  (u32)',
    '    +E0  [in_r3+20] = [in_r3+20]+1  (u32)',
    '    if ([in_r3+20]+1 >= [in_r3+24]) {   // +E8',
    '      +158  r11 = u32 [in_r3+36]',
    '      +160  [in_r3+36] = [in_r3+36]-1  (u32)',
    '      +168  r11 = u32 [in_r3+44]',
    '      +170  if ([in_r3+44] == 0) goto @823BCB18',
    '      if ([in_r3+36]+1 >= [in_r3+40]) {',
]
OTHER_MOVE = ['  +10  [in_r3+8] = 1  (u32)']
VT_A, V0_A, VN_A = 0x90000000, 0x90000100, 0x90000200      # mixin table, object table, draw-node table
VT_B, V0_B = 0x90000300, 0x90000400                        # a class with its own move
VT_C, V0_C = 0x90000500, 0x90000600                        # a class whose ctor calls A's ctor
VT_D, VT_E, VT_F, VT_G, VT_HUB = 0x90000700, 0x90000800, 0x90000900, 0x90000A00, 0x90000B00
CTOR = {VT_A: 0x91000000, VT_B: 0x91000100, VT_C: 0x91000200, VT_D: 0x91000300, VT_E: 0x91000400, VT_F: 0x91000500, VT_G: 0x91000600, VT_HUB: 0x91000700}
DTOR_A, DRAW_A, DRAW_WRAP, OWN_A, MOVE_B, RECORD_CALLER = 0x92000000, 0x92000100, 0x92000200, 0x92000300, 0x92000400, 0x92000500
REC = I.RECORDERS[0]
STUB = 0x92000F00


def store(base, off, vt):
    return '  +20  [%s%s] = 0x%08X  (u32)' % (base, '+%d' % off if off else '', vt)


def mixin_words(fill_slot_fn, move_fn, extra=None):
    w = [STUB] * 12
    w[1], w[4], w[8] = I.TICK, move_fn, fill_slot_fn
    if extra:
        w[extra[0]] = extra[1]
    return w


class Fake:
    def __init__(self):
        self.tables = {VT_A: mixin_words(I.FILL, I.MOVE, (2, OWN_A)), V0_A: [STUB, DRAW_WRAP, STUB, RECORD_CALLER], VN_A: [STUB, DRAW_A],
                       VT_B: mixin_words(I.FILL, MOVE_B), V0_B: [STUB, STUB],
                       VT_C: mixin_words(I.FILL, I.MOVE), V0_C: [STUB]}
        for v in (VT_D, VT_E, VT_F, VT_G, VT_HUB):
            self.tables[v] = mixin_words(I.FILL, I.MOVE)
        self.body = {
            CTOR[VT_A]: [store('in_r3', 0, V0_A), store('in_r3', 28, VT_A), store('in_r3', 248, VN_A)],
            DTOR_A: [store('in_r3', 0, V0_A), store('in_r3', 28, VT_A)],
            CTOR[VT_B]: [store('in_r3', 0, V0_B), store('in_r3', 12, VT_B)],
            CTOR[VT_C]: [store('in_r3', 28, VT_C)],
            I.MOVE: MOVE_LINES, MOVE_B: OTHER_MOVE,
            DRAW_A: ['    +E0  call#E0 sub_823C6668 (menu_layout_update)(r3=[in_r3+408], r4=[in_r3+200], r5=1, r6=[in_r3+636], r7=1)'],
            DRAW_WRAP: ['    +24  call#24 sub_%08X(r3=in_r3+248)' % DRAW_A],
            RECORD_CALLER: ['    +1D0  call#1D0 sub_%08X(r3=in_r3, r4=ret#124, r5=0)' % REC],
            REC: ['  +40  [((in_r5+78 << 2) + in_r3)] = in_r4  (u32)'],
        }
        for v in (VT_D, VT_E, VT_F, VT_G, VT_HUB):
            self.body[CTOR[v]] = [store('in_r3', 28, v)]
        self.calls = {CTOR[VT_C]: {CTOR[VT_A]}, CTOR[VT_D]: {CTOR[VT_HUB]}, CTOR[VT_E]: {CTOR[VT_HUB]}, CTOR[VT_F]: {CTOR[VT_HUB]}, CTOR[VT_G]: {CTOR[VT_HUB]}}
        self.units = {CTOR[VT_A]: 1, DTOR_A: 1, OWN_A: 7, DRAW_A: 1, CTOR[VT_B]: 2, MOVE_B: 2, CTOR[VT_C]: 3, I.MOVE: 100, STUB: 100, I.TICK: 100, I.FILL: 100,
                      CTOR[VT_D]: 4, CTOR[VT_E]: 5, CTOR[VT_F]: 6, CTOR[VT_G]: 8, CTOR[VT_HUB]: 9, 0x93000000: 11}
        self.slot_n = {DTOR_A: 1, STUB: 500, I.TICK: 415, I.FILL: 415, I.MOVE: 370, OWN_A: 1, MOVE_B: 1, DRAW_A: 1, DRAW_WRAP: 1, RECORD_CALLER: 1}

    def holders(self, fn):
        if fn == 0x82B49A70:
            return []
        out = []
        for vt, ws in self.tables.items():
            for k, w in enumerate(ws):
                if w == fn:
                    out.append((vt, k))
        return out

    def table_words(self, vt):
        return list(self.tables.get(vt, []))

    def is_table(self, a):
        return a in self.tables

    def stores_of(self, vt):
        return sorted(f for f, ls in self.body.items() if any('0x%08X' % vt in ln for ln in ls) and f != I.MOVE)

    def slot_count(self, f):
        return self.slot_n.get(f, 0)

    def lines(self, f):
        return self.body.get(f)

    def written_fields(self, f):
        return ['in_r3+8']

    def unit_of(self, f):
        return self.units.get(f)

    def callers_of(self, f):
        if f == 0x82B49A70:
            return {0x93000000}
        return {c for c, ds in self.calls.items() if f in ds} | ({RECORD_CALLER} if f == REC else set())

    def callees_of(self, f):
        return set(self.calls.get(f, ()))

    def layout_draws(self):
        return {DRAW_A: [DRAW_A], DRAW_WRAP: [DRAW_A]}

    def rtti(self, vt):
        return 'CPlanted' if vt == VT_A else None


def main():
    # pure readers of decomp text
    st = I.parse_stores(MOVE_LINES + [store('in_r3', 28, VT_A), '  +10  [in_r3+4] = 0x00000005  (u32)'], lambda a: a == VT_A)
    check(st == [('in_r3', 28, VT_A)], 'parse_stores: only table addresses: %r' % st)
    cu = I.cursor_of(MOVE_LINES)
    check(cu['press'] == 56 and [a['field'] for a in cu['axes']] == [20, 36] and cu['axes'][0] == {'field': 20, 'count': 24, 'wrap': 28}
          and cu['axes'][1] == {'field': 36, 'count': 40, 'wrap': 44} and cu['moved'] == 80 and cu['gates'] == [32, 24], 'cursor_of: %r' % cu)
    check(I.cursor_of(OTHER_MOVE) == {} and I.cursor_of(None) == {}, 'cursor_of: a function with no step pattern gives {}')
    la = I.layout_args(['call#E0 sub_823C6668 (menu_layout_update)(r3=[in_r3+408], r4=[in_r3+200], r5=1, r6=[in_r3+636], r7=1)', 'call#F0 sub_823C6668(r3=[[in_r3+4]+8], r4=-1)'])
    check(la[0] == {'layout': 408, 'record': 200, 'arg6': 636} and la[1] == {'layout': None, 'record': None, 'arg6': None}, 'layout_args: plain fields only: %r' % la)
    check(I.this_shift(['call#24 sub_92000100(r3=in_r3+248)'], 0x92000100) == 248 and I.this_shift(['call sub_92000100(r3=in_r3)'], 0x92000100) == 0
          and I.this_shift(['call sub_92000100(r3=r30)'], 0x92000100) is None, 'this_shift')
    check(I.recorder_base(['[((in_r5+78 << 2) + in_r3)] = in_r4']) == 312, 'recorder_base: 4 * 78')

    t = I.build(Fake())
    by = {c['vt']: c for c in t['classes']}
    a = by[VT_A]
    check(t['slots'] == {'tick': 1, 'fill': 8, 'move': 4} and sorted(by) == sorted([VT_A, VT_B, VT_C, VT_D, VT_E, VT_F, VT_G, VT_HUB]), 'modal slots / class set: %r %r' % (t['slots'], [hex(v) for v in by]))
    check([c['func'] for c in a['ctors']] == [CTOR[VT_A]], 'the destructor (a function in a table word) is not the ctor: %r' % a['ctors'])
    check(a['mixin_off'] == 28 and a['object_vt'] == V0_A and a['siblings'] == [[0, V0_A], [248, VN_A]] and a['rtti'] == 'CPlanted', 'mixin at this+28, siblings: %r' % a)
    check(a['generic'] and a['cursor']['axes'][0]['field'] == 20, 'a generic class takes the generic move: %r' % a['cursor'])
    check(len(a['draws']) == 2 and all(d['layout'] == 656 and d['record'] == 448 and d['arg6'] == 884 for d in a['draws']), 'rects: node table +248 + the draw\'s fields: %r' % a['draws'])
    check([d['func'] for d in a['draws']] == [DRAW_WRAP, DRAW_A] or sorted(d['func'] for d in a['draws']) == sorted([DRAW_WRAP, DRAW_A]), 'the draw one call below a slot function is found')
    check(a['highlight'] and a['highlight'][0]['base'] == 312 and a['highlight'][0]['recorder'] == REC, 'highlight: recorded at +312: %r' % a['highlight'])
    check(a['units'] == [1, 7] and a['ctor_units'] == [1], 'units: ctor + own slot function (not the shared stub): %r' % a['units'])
    b = by[VT_B]
    check(b['mixin_off'] == 12 and not b['generic'] and b['move'] == MOVE_B and b['cursor'] == {} and not b['draws'], 'own move: not generic, no cursor, mixin at +12: %r' % b)
    check('rects: unknown' in I.rect_text(b) and 'move override' in I.cursor_text(b), 'unknown is said plainly')
    check(by[VT_C]['links'] == [VT_A] and by[VT_A]['links'] == [VT_C], 'a ctor that calls another class\'s ctor links the two: %r %r' % (by[VT_C]['links'], by[VT_A]['links']))
    check(all(by[v]['links'] == [] for v in (VT_D, VT_E, VT_F, VT_G, VT_HUB)), 'a base ctor called by more than %d ctors joins nothing' % I.HUB_MAX)
    check(t['steps'] and t['steps'][0]['step'] == 0x82B49A70 and t['steps'][0]['callers'] == [0x93000000] and t['steps'][0]['units'] == [11], 'the UI list step is a class per caller: %r' % t['steps'])

    # screens: tier 1 by unit, tier 2 by ctor link, tier 3 by the linked class's ctor unit
    scr = lambda n, *us: {'name': n, 'hits': [], 'units': [{'unit': u} for u in us]}
    sel = dict(I.classes_for(t, [scr('s1', 3), scr('s2', 7), scr('s3', 99), scr('s4', 11)]))
    how = lambda n: {(c.get('vt') or c['step']): h for c, u, h, r in sel[n]}
    check(how('s1') == {VT_C: 'ctor', VT_A: 'link'}, 's1: ctor of C, then A through the link: %r' % how('s1'))
    check(how('s2') == {VT_A: 'slot'}, 's2: unit 7 holds only A\'s own slot function: %r' % how('s2'))
    check(sel['s3'] == [] and [h for c, u, h, r in sel['s4']] == ['slot'] and 'step' in sel['s4'][0][0], 's3 no class, s4 the step')
    check(I.classes_for(t, [], unit=2)[0][1][0][0]['vt'] == VT_B and I.classes_for(t, [], vt=VN_A)[0][1][0][0]['vt'] == VT_A, '--unit / --vt select')
    lines = I.render('s1', sel['s1'])
    txt = '\n'.join(lines)
    check('mixin at this+28' in txt and 'row +20 (obj +48) of +24 wrap +28' in txt and 'layout this+656 record this+448' in txt and 'via unit 3 ctor' in txt and 'its ctor calls' in txt, 'render: %s' % txt)
    check(I.totals_line(t, 3, 4).startswith('input totals: 8 classes') and 'tick 8' in I.totals_line(t, 3, 4), 'totals line: %s' % I.totals_line(t, 3, 4))

    # the row rule (lane ROWRULE): planted decomp lines of the shapes the five known screens use
    G, WRAP = I.GETTER, 0x92000600
    getter = (lambda c: c in (G, WRAP))
    call = (lambda r4, f=G, r3='[in_r3+280]': '    +40  call#40 sub_%08X (planted_name)(r3=%s, r4=%s, r5=0)' % (f, r3, r4))
    loop = (lambda v, s, step=1: ['  do {', '    %s = one of: @90000010 %d, @90000020 %s+%d (previous iteration)' % (v, s, v, step)])
    end = (lambda v, rhs: '  } while (%s < %s);   // +90' % (v, rhs))
    moves = ['  +204  [in_r3+52] = 14  (u32)'] + loop('r30@90000020', 0) + [call('r30@90000020+776', WRAP, 'in_r3'), end('r30@90000020+1', '14')]
    entrance = [call(str(594 + k), r3='in_r4') for k in range(6)]
    menu = (loop('r31@90000030', 0) + [call('r31@90000030+3219'), end('r31@90000030+1', '10')] + [call(str(3214 + k)) for k in range(5)]
            + loop('r31@90000040', 3214) + [call('r31@90000040'), '      if (r31@90000040-3214 == [in_r3+48]) {   // +270', end('r31@90000040-3213', '[in_r3+52]')])
    story = loop('r24@90000050', 0) + ['      if ([in_r3+48] == r24@90000050) {   // +2AC', call('(r24@90000050 + [in_r3+428])'), end('r24@90000050+1', '[in_r3+416]')]
    cas = (loop('r31@90000060', 0) + [call('r31@90000060+114', r3='[in_r3+656]'), end('r31@90000060+1', '16')]
           + loop('r31@90000070', 0) + [call('r31@90000070+97', r3='[in_r3+656]'), end('r31@90000070+1', '16')])
    grid = loop('r30@90000080', 62) + [call('r30@90000080-36'), call('r30@90000080+18'), call('r30@90000080'), end('r30@90000080-61', '19')]
    fr = {'row': 48, 'count': 52}
    rule = (lambda ls: [{k: r[k] for k in ('kind', 'base', 'field', 'count', 'tie')} for r in I.loop_rules(ls, fr, getter)])
    check(rule(moves) == [{'kind': 'static', 'base': 776, 'field': None, 'count': 14, 'tie': 'count store'}], 'moves: 776 + k, k < 14 through a getter wrapper: %r' % rule(moves))
    check(rule(entrance) == [{'kind': 'static', 'base': 594, 'field': None, 'count': 6, 'tie': 'order'}], 'entrance part page: 594 + k, k < 6: %r' % rule(entrance))
    mr = [r for r in rule(menu) if r['tie']]
    check(mr == [{'kind': 'static', 'base': 3214, 'field': None, 'count': ['f', 52, 0], 'tie': 'cursor =='}] and len(rule(menu)) == 2,
          'system menu: the cursor-tied loop 3214 + k, not the 3219 loop or the 3214..3218 run: %r' % rule(menu))
    check(rule(story) == [{'kind': 'field', 'base': 0, 'field': 428, 'count': ['f', 416, 0], 'tie': 'cursor =='}], 'story base: a run-time base: %r' % rule(story))
    check(all(r['tie'] is None for r in rule(cas)) and len(rule(cas)) == 2, 'CAS base bars: loops with no cursor tie: %r' % rule(cas))
    check(rule(grid) == [{'kind': 'mixed', 'base': 26, 'field': None, 'count': 19, 'tie': None}], 'select grid: three element sets, no tie: %r' % rule(grid))
    twin = loop('r29@90000090', 0, 3) + [call('r29@90000090+40'), '    if (r29@90000090 == [in_r3+48]) {', end('r29@90000090+3', '9')]
    flat = [ln.replace('r29@90000090+3 (previous', 'r29@90000090+1 (previous') for ln in twin]
    check(rule(twin)[0]['kind'] == 'stride' and rule(flat)[0]['kind'] == 'static', 'planted twin: a stride-3 loop is not base + k (the same lines stepping by 1 are): %r %r'
          % (rule(twin), rule(flat)))
    check(I.wrapper_of(['  +18  call#18 sub_%08X (planted_name)(r3=[in_r3+636])' % G]) and not I.wrapper_of([call('5')]), 'wrapper: the getter with the caller\'s own r4')

    # the CAS 0x821BA8C0 shape (sub_833B4A68): hide 68..84, then show 68 + k for k < count (and one more): count-bound, but a visibility pass a
    # count-sized decoration (dividers, dots) fits as well; no element is named at the cursor
    vis = (loop('r31@90000100', 0) + [call('r31@90000100+68', r3='[in_r3+656]'), end('r31@90000100+1', '17')]
           + loop('r31@90000110', 0) + [call('r31@90000110+68', r3='[in_r3+656]'), end('r31@90000110+1', '[in_r3+52]')])

    class RowSrc:
        body = {0x94000000: ['  +104  call#104 sub_94000100(r3=in_r3)'], 0x94000100: moves, 0x94000200: menu, 0x94000300: story, 0x94000400: grid, 0x94000500: entrance,
                0x94000600: vis, 0x94000700: ['  +2C  call#2C sub_94000800(r3=in_r3-248, r4=[in_r3+35292])'], 0x94000800: [call('[in_r3+48]+776', WRAP, 'in_r3')],
                WRAP: ['  +18  call#18 sub_%08X (planted_name)(r3=[in_r3+636])' % G]}
        calls = {0x94000000: {0x94000100}, 0x94000100: {WRAP}, WRAP: {G}, 0x94000200: {G}, 0x94000300: {G}, 0x94000400: {G}, 0x94000500: {G}, 0x94000600: {G},
                 0x94000700: {0x94000800}, 0x94000800: {WRAP}}

        def callees_of(self, f):
            return set(self.calls.get(f, ()))

        def lines(self, f):
            return self.body.get(f)

        def slot_count(self, f):
            return 1
    cur = {'axes': [{'field': 20, 'count': 24, 'wrap': 28}, {'field': 36, 'count': 40, 'wrap': 44}]}
    rr = (lambda ctors, words: I.row_rule(RowSrc(), ctors, [(0, 0x95000000, words)], 28, cur, {}))
    ctor = [{'func': 0x94000000, 'base': 'in_r3', 'off': 28}]
    one = I.row_rule(RowSrc(), ctor, [(0, 0x95000000, []), (248, 0x95000100, [0x94000700])], 28, cur, {})
    check(one['kind'] == 'static' and one['base'] == 776 and one['func'] == 0x94000100 and one['axis'] == 'row' and one['tie'] == 'count store + element at the cursor',
          'row_rule: the ctor\'s callee, one call below, confirmed by the element the +248 table names at the cursor (r3=in_r3-248): %r' % one)
    bare = rr(ctor, [])
    check(bare['kind'] == 'unknown' and 'no element at the cursor' in bare['why'], 'row_rule: a count-store loop with no element named at the cursor is not a ready row: %r' % bare)
    cv = rr([], [0x94000600])
    check(cv['kind'] == 'unknown' and 'count bound loop 68 + k' in cv['why'] and 'no element at the cursor' in cv['why'],
          'planted twin (CAS 0x821BA8C0): a count-bound visibility loop is a lead, not 68 + k: %r' % cv)
    check(I.this_shift(['call#2C sub_94000800(r3=in_r3-248, r4=1)'], 0x94000800) == -248, 'this_shift: a negative shift (the +248 table calls its object base)')
    two = rr([], [0x94000200, 0x94000300])
    check(two['kind'] == 'unknown' and 'disagree' in two['why'], 'row_rule: two tied rules that differ give unknown: %r' % two)
    g = rr([], [0x94000400])
    check(g['kind'] == 'unknown' and 'none tied' in g['why'], 'row_rule: untied loops give unknown: %r' % g)
    s = rr([], [0x94000300])
    check(I.rule_text({'row_rule': s}) == 'row rule: row k -> element unknown: run-time base [obj+428] + k, k < [obj+416] (sub_94000300; tie: cursor ==)'
          and I.rule_text({'row_rule': one}).startswith('row rule: row k -> element 776 + k, k < 14') and I.rule_text({'row_rule': g}).startswith('row rule: unknown ('),
          'rule_text: %s | %s | %s' % (I.rule_text({'row_rule': s}), I.rule_text({'row_rule': one}), I.rule_text({'row_rule': g})))
    e = rr([], [0x94000500])
    check(e['tie'] == 'order' and I.rule_text({'row_rule': e}).startswith('row rule: unknown: an untied run 594 + k, k < 6 in call order'),
          'row_rule: an in-order run is printed as an untied lead, not a ready row: %s' % I.rule_text({'row_rule': e}))
    check(a['row_rule']['kind'] == 'unknown' and 'row rule: unknown' in txt, 'build: a class with no element loop prints unknown: %r' % a['row_rule'])

    print('qscreens_input_selftest: %s' % ('FAIL %d' % len(FAILS) if FAILS else 'ok'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
