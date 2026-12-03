r"""S114 CELLAUDIT selftest: the checker (tools\menus\cell_audit.py) on planted pages, no index, no layouts read.

    py -I tools\menus\cell_audit_selftest.py        (or py -I tools\menus\cell_audit.py --selftest)
    exit 0 = every case passes

The planted decomp lines have the shape `q decomp` prints (numbers only: addresses, offsets, element numbers). Twins: each of the four
cases of the class (WM30LIST, the TOURNEY review, STORYMISS twice, SELECT2) is planted as the page's own show / hide code with the OLD
rule (must be flagged) and the rule as fixed (must not be); each checker fix made while running it over the 211 rules (a false alarm
proved from the code) is planted with the case it once flagged wrongly.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import cell_audit as A  # noqa: E402

GET = 'call#%s sub_823BF6B8 (get_element_192_by_index_with_optional_remap)(r3=%s, r4=%s)'
GRP = 'call#%s sub_823BE9A0 (get_element_ptr_two_level_checked_stride_192)(r3=%s, r4=%s, r5=%s)'

FAILS = []


def check(what, ok, detail=''):
    if not ok:
        FAILS.append('%s%s' % (what, (': ' + detail) if detail else ''))


class plant:
    """undo one checker fix inside a with block (cell_audit.PLANT)"""

    def __init__(self, name):
        self.name = name

    def __enter__(self):
        A.PLANT = self.name

    def __exit__(self, *_exc):
        A.PLANT = ''


class Planted:
    """the RealSource interface over planted functions: {func: lines}, {vt: [slot functions]}"""

    def __init__(self, funcs, tables, cls, callers=None):
        self.funcs, self.tables, self.cls, self.callers = funcs, tables, cls, callers or {}

    def classes(self):
        return [self.cls]

    def table_words(self, vt):
        return self.tables.get(vt, [])

    def is_table(self, a):
        return a in self.tables

    def is_func(self, f):
        return f in self.funcs

    def slot_count(self, f):
        return sum(1 for ws in self.tables.values() if f in ws)

    def lines(self, f):
        return self.funcs.get(f, [])

    def callers_of(self, f):
        return self.callers.get(f, {0})


def store(rel, site, layout, idx, value, ind='  '):
    """one getter call and its hide-word store under the null test, as the decomp prints them"""
    return [ind + '+%X  ' % site + GET % ('%X' % site, layout, idx),
            ind + 'if (ret#%X != 0) {   // +%X' % (site, site + 8),
            ind + '    +%X  [ret#%X+144] = %s  (u32)' % (rel, site, value),
            ind + '}']


def gstore(rel, site, layout, g, c, value, ind='  '):
    return [ind + '+%X  ' % site + GRP % ('%X' % site, layout, g, c),
            ind + 'if (ret#%X != 0) {   // +%X' % (site, site + 8),
            ind + '    +%X  [ret#%X+144] = %s  (u32)' % (rel, site, value),
            ind + '}']


def loop(var, start, bound, body, step=1, ind='  '):
    head = var.split('@')[1]
    return ([ind + 'do {', ind + '  @%s  [listing :1]  (loop head; back edge from @%s)' % (head, head),
             ind + '    %s = one of: @82000000 %d, @%s %s+%d (previous iteration)' % (var, start, head, var, step)]
            + ['  ' + ln for ln in body] + [ind + '} while (%s+%d < %d);   // +F0' % (var, step, bound)])


def rule(name, vt, page_off, layout_off, first, row=None, col=None, row_step=1, col_step=0, adapter=None, **cells):
    c = dict(layout_off=layout_off, first=first, row_step=row_step, col_step=col_step, settled=1, layout_via=0, band_first=-1, layout_global=0,
             group=-1, group_row_step=0, group_col_step=0, group_kind=0, placed_record=0)
    c.update(cells)
    return {'name': name, 'page_vt': vt, 'page_off': page_off, 'row': row or {'cur': 0, 'fixed': 0}, 'col': col or {'cur': 0, 'fixed': 0},
            'cells': c, 'adapter': adapter or {}, 'whole_screen': 0}


def audit(src, r, geometry=None):
    stores, aliases, _f = A.page_stores(src, src.cls, r['page_vt'])
    return A.audit_rule(r, src.cls, stores, aliases, geometry)


def codes(res):
    return sorted(c for c, _t in res['flags'])


# ---------------------------------------------------------------------------------------------------------------- the four cases
def era_cards():
    """WM30LIST: the setup hides frame 585 + c and shadow 540 + c of every card and shows the saved era's frame alone (a loop var ==
    page word); the post-move (mixin + 44) hides the new column's frame (sub_82875790 / sub_82874FE8, shapes as `q decomp` prints)"""
    setup = loop('r26@82875890', 585, 594,
                 store(0x12C, 0x120, '[in_r3+264]', 'r26@82875890', 1)
                 + store(0x148, 0x13C, '[in_r3+264]', 'r26@82875890-45', 1)
                 + ['if (r26@82875890-585 == [in_r3+356]) {   // +174, else @82875A30']
                 + store(0x19C, 0x190, '[in_r3+264]', 'r26@82875890', 0, '    ')
                 + ['}'])
    post = store(0x144, 0x134, '[in_r3+220]', '[in_r3+36]+585', 1)
    cls = {'vt': 0x82039990, 'mixin_off': 44, 'siblings': [[0, 0x82039A70]], 'ctors': []}
    src = Planted({0x82875790: setup, 0x82874FE8: post}, {0x82039990: [0x82874FE8], 0x82039A70: [0x82875790]}, cls)
    col = {'cur': 36, 'count_off': 40}
    old = rule('wm30_era_cards', 0x82039A70, 44, 264, 585, col=col, row_step=0, col_step=1)
    res = audit(src, old)
    check('twin era cards: the old rule (frame 585 + c) is flagged (a)', codes(res) == ['a'], str(res))
    fixed = rule('wm30_era_cards', 0x82039A70, 44, 264, 540, col=col, row_step=0, col_step=1, placed_key=183)
    res = audit(src, fixed)
    check('era cards: the fixed rule (shadow 540 + c placed under record 183) is clean', res['verdict'] == 'clean', str(res))
    unplaced = rule('wm30_era_cards', 0x82039A70, 44, 264, 540, col=col, row_step=0, col_step=1)
    res = audit(src, unplaced)
    check('twin era cards: the shadows without the placed key are flagged (b) (hidden, shown by none)', codes(res) == ['b'], str(res))


def bracket():
    """TOURNEY review: the entrant highlight (sub_828A6748) hides its frame on every call and shows it only when r6 is set; the bracket
    draw calls it once per slot with r6 = 1 for the cursor's slot alone (a constant set the branch picks)"""
    hl = (store(0x3BC, 0x3B0, '[in_r3+15888]', 'in_r5+487', 1)
          + ['if (in_r6 != 0) {   // +3C4, skips to @828A6B78']
          + store(0x42C, 0x420, '[in_r3+15888]', 'in_r5+487', 0, '    ')
          + ['}'])
    draw = loop('r30@828A8200', 0, 8, ['  r6@828A8210 = one of: @828A8204 0, @828A8208 1',
                                       '  +A10  call#A10 sub_828A6748(r3=in_r3, r5=r30@828A8200, r6=r6@828A8210)'])
    cls = {'vt': 0x8203E580, 'mixin_off': 28, 'siblings': [[0, 0x8203E658]], 'ctors': []}
    src = Planted({0x828A79A8: draw, 0x828A6748: hl}, {0x8203E580: [], 0x8203E658: [0x828A79A8]}, cls)
    row = {'cur': 20, 'count_off': 24}
    old = rule('tourney_match_pick', 0x8203E658, 28, 15888, 487, row=row)
    res = audit(src, old)
    check('twin bracket: the old rule (the highlight frames) is flagged (a)', codes(res) == ['a'], str(res))
    fixed = rule('tourney_match_pick', 0x8203E658, 28, 15888, 700, row=row)
    res = audit(src, fixed)
    check('bracket: a rule on the entrant frames the page never hides is clean', res['verdict'] == 'clean', str(res))
    # the same draw with r6 a constant 0: the show never runs (the test is decided at the call): the frames are hidden, (b)
    src.funcs[0x828A79A8] = loop('r30@828A8200', 0, 8, ['  +A10  call#A10 sub_828A6748(r3=in_r3, r5=r30@828A8200, r6=0)'])
    res = audit(src, old)
    check('bracket: r6 = 0 at the call drops the show (flagged (b))', codes(res) == ['b'], str(res))


def moment_pair_layout():
    """STORYMISS: record 159's group as `q layout 9 --group 43` prints it (screen boxes): 0 a title text, 1 / 2 the tile pictures, 3 / 4
    their frames, 5 / 6 the labels under the tiles"""
    recs = [{'kind': 1}, {'kind': 3}, {'kind': 8}]
    kinds = [0, 1, 1, 2, 2, 0, 0]
    lay = {'elements': [{'group': 0, 'link': k} for k in kinds], 'groups': [{'first': 0, 'count': 7}], 'records': recs}
    boxes = {0: (620, 396, 980, 396), 1: (472, 414, 776, 574), 2: (826, 414, 1130, 574), 3: (472, 414, 776, 574),
             4: (826, 414, 1130, 574), 5: (533, 584, 715, 584), 6: (887, 584, 1069, 584)}
    return lay, boxes, (lambda i: kinds[i] == 0)


def moment_pair():
    lay, boxes, is_text = moment_pair_layout()
    col = {'cur': 36, 'count_off': 40}
    old = rule('story_scene_pair', 0x8205C648, 28, 280, 6, col=col, row_step=0, col_step=-1)
    t = A.label_check(lay, boxes, A.cell_family(old), old, is_text)
    check('twin moment type: the old cells (labels 6 / 5) are flagged (c)', bool(t), str(t))
    src = Planted({}, {}, {'vt': 0x8205C570, 'mixin_off': 28, 'siblings': [[0, 0x8205C648]], 'ctors': []})
    res = audit(src, old, lambda r, fam: A.label_check(lay, boxes, fam, r, is_text))
    check('twin moment type: audit_rule carries the (c) flag', codes(res) == ['c'], str(res))
    fixed = rule('story_scene_pair', 0x8205C648, 28, 280, 1, col=col, row_step=0, col_step=1)
    t = A.label_check(lay, boxes, A.cell_family(fixed), fixed, is_text)
    check('moment type: the fixed cells (the pictures 1 + c) are not flagged', t is None, str(t))
    # a list label on its own row band (the band holds the label): Cells::band_first's case, not (c)
    lay2 = {'elements': [{'group': 0, 'link': 1}, {'group': 0, 'link': 1}, {'group': 0, 'link': 0}, {'group': 0, 'link': 0}],
            'groups': [{'first': 0, 'count': 4}], 'records': [{'kind': 1}, {'kind': 3}]}
    boxes2 = {0: (100, 100, 460, 164), 1: (100, 164, 460, 228), 2: (120, 132, 300, 132), 3: (120, 196, 300, 196)}
    lst = rule('list', 1, 28, 280, 2, row={'cur': 20, 'count_off': 24})
    t = A.label_check(lay2, boxes2, A.cell_family(lst), lst, lambda i: i >= 2)
    check('a row label on its band is not (c) (the band holds it; the next band holds the next label)', t is None, str(t))


def calendar():
    """STORYMISS: the planner highlight (sub_82A7FE40) shows child T[[O+64]][0] of group 62 + [O+48]: the week is the rule's row
    (mixin + 20), the show column O+64 is no axis of the old rule"""
    hl = gstore(0x9C, 0x90, '[in_r3+280]', '[in_r3+48]+62', '[([in_r3+64] * 28)+2204273344]', 0)
    cls = {'vt': 0x8205CA20, 'mixin_off': 28, 'siblings': [[0, 0x8205CAF8]], 'ctors': []}
    src = Planted({0x82A7FE40: hl}, {0x8205CA20: [], 0x8205CAF8: [0x82A7FE40]}, cls)
    old = rule('story_f_planner_grid', 0x8205CAF8, 28, 280, 0, row={'cur': 20, 'count_off': 24}, row_step=0, group=62, group_row_step=1,
               adapter={'element': 1})
    res = audit(src, old)
    check('twin calendar: the old rule (the week only) is flagged (d)', codes(res) == ['d'], str(res))
    fixed = dict(old, col={'cur': 36})
    res = audit(src, fixed)
    check('calendar: the fixed rule (week x show) is not flagged', res['verdict'] != 'flag', str(res))


def select_bar():
    """SELECT2: the panel's state step hides children 0..30 of its group every frame; the name bar (child 6 here) is shown only by a
    callee of the done states, at the child the page word [panel + 37020] names; the plate (child 0) is shown every frame"""
    step = loop('r29@82861DAC', 0, 31, gstore(0x74, 0x68, '[in_r3+268]', '33', 'r29@82861DAC', 1)) \
        + gstore(0xFC, 0xF0, '[in_r3+268]', '33', '0', 0)
    done = gstore(0xB0, 0xA4, '[in_r3+268]', '33', '[in_r3+37020]', 0)
    cls = {'vt': 0x82038500, 'mixin_off': 44, 'siblings': [[0, 0x820385E0]], 'ctors': []}
    src = Planted({0x82861D50: step, 0x82861BE0: done}, {0x82038500: [], 0x820385E0: [0x82861D50, 0x82861BE0]}, cls)
    old = rule('select_slot', 0x820385E0, 44, 268, 6, row_step=0, group=33)
    res = audit(src, old)
    check('twin select: the old slot box (the name bar) is flagged (b)', codes(res) == ['b'], str(res))
    fixed = rule('select_slot', 0x820385E0, 44, 268, 0, row_step=0, group=33)
    res = audit(src, fixed)
    check('select: the plate (shown every frame) is clean', res['verdict'] == 'clean', str(res))


# ---------------------------------------------------------------------------------------------------------------- the checker's fixes
def far_cells():
    """era cards: the twinkles 597 + 12k are hidden by a loop that reaches cell 12 of the SPAN family only (the column count is a run-time
    word): the verdict reads cells 0 and 1"""
    f = loop('r27@82875890', 597, 700, store(0x268, 0x25C, '[in_r3+264]', 'r27@82875890', 1), step=12)
    cls = {'vt': 0x82039990, 'mixin_off': 44, 'siblings': [[0, 0x82039A70]], 'ctors': []}
    src = Planted({0x82875790: f}, {0x82039990: [], 0x82039A70: [0x82875790]}, cls)
    r = rule('x', 0x82039A70, 44, 264, 585, col={'cur': 36, 'count_off': 40}, row_step=0, col_step=1)
    res = audit(src, r)
    check('a hide that reaches only far cells (12, 24, ..) is no flag', res['verdict'] == 'clean', str(res))
    with plant('all_cells'):
        res = audit(src, r)
    check('twin: the verdict on every SPAN cell flags it', res['verdict'] == 'flag', str(res))


def arg_range():
    """match type picker: the picker hides options 133 + k; its draw (r4 = 0 / 1, r5 = the level) shows every option k of the level
    inside argument RANGE tests around the loop: no one item is picked"""
    hide = loop('r29@82897BD0', 133, 145, store(0xD0, 0xC4, '[[0x839294B4]+120]', 'r29@82897BD0', 1))
    show = (['if (in_r4 >= 0) {   // +38'] + ['  ' + ln for ln in
            loop('r29@82897908', 0, 12, ['  r30@82897934 = one of: @82897924 r29@82897908+121, @82897930 r29@82897908+133']
                 + store(0xB0, 0xA4, '[[0x839294B4]+120]', 'r30@82897934', 0))] + ['}'])
    cls = {'vt': 0x8203CC80, 'mixin_off': 0, 'siblings': [], 'ctors': []}
    src = Planted({0x82897B60: hide + ['  +108  call#108 sub_82897898(r3=in_r3, r4=0, r5=r31@82897C5C)'], 0x82897898: show},
                  {0x8203CC80: [0x82897B60]}, cls)
    r = rule('match_type_picker', 0x8203CC80, 0, 120, 133, row={'cur': 20, 'count_off': 24}, layout_off_=0, layout_global=A.MANAGER)
    r['cells']['layout_off'] = 120
    res = audit(src, r)
    check('a show loop inside argument range tests is a show of every item (clean)', res['verdict'] == 'clean', str(res))
    with plant('arg_loop'):
        res = audit(src, r)
    check('twin: an argument test around the loop taken as a pick flags it (a)', codes(res) == ['a'], str(res))


def setter_rows():
    """story flow list: the row-list widget (a setter: element in_r5 + 57) shows row k when its record [in_r6 + 28] is set; the fill
    calls it for k < 10 with r6 = the row's record. The record test is per-item DATA, not a pick; the setter's +57 moves the loop's end too"""
    widget = (['if ([in_r6+28] != 0) {   // +D0, else @8292C3F4']
              + store(0x11C, 0x10C, '[in_r3+16]', 'in_r5+57', 0, '    ')
              + ['} else {']
              + store(0x150, 0x144, '[in_r3+16]', 'in_r5+57', 1, '    ')
              + ['}'])
    hide = loop('r31@8292C664', 57, 67, store(0x80, 0x74, '[in_r3+16]', 'r31@8292C664', 1))
    fill = loop('r31@82A4D6E4', 0, 10, ['  r6@82A4D750 = one of: @82A4D740 ((r11@82A4D720 << 5) + [in_r3+524]), @82A4D74C 0',
                                        '  +DC  call#DC sub_8292C2B0(r3=in_r3+416, r4=[in_r3+64], r5=r31@82A4D6E4, r6=r6@82A4D750)'])
    cls = {'vt': 0x82059670, 'mixin_off': 28, 'siblings': [[0, 0x82059748]], 'ctors': []}
    src = Planted({0x82A4D680: fill, 0x8292C2B0: widget, 0x8292C750: ['  +44  call#44 sub_8292C5F8(r3=in_r3+416)'], 0x8292C5F8: hide},
                  {0x82059670: [], 0x82059748: [0x82A4D680, 0x8292C750]}, cls, {0x8292C2B0: {1, 2, 3, 4, 5}})
    r = rule('story_f_flow_list_a', 0x82059748, 28, 432, 57, row={'cur': 20, 'count_off': 24})
    res = audit(src, r)
    check('a setter show under a test of the row\'s own record is a show of every row (clean)', res['verdict'] == 'clean', str(res))
    with plant('deref_pick'):
        res = audit(src, r)
    check('twin: the record test taken as a pick flags it (a)', codes(res) == ['a'], str(res))
    stores, _al, _f = A.page_stores(src, cls, 0x82059748)
    ends = sorted({s['idx'].get('end') for s in stores if s.get('via') == 0x8292C2B0})
    check('the setter\'s +57 moves the loop end with it (57 .. 66)', ends == [66], str(ends))
    with plant('setter_end'):
        stores, _al, _f = A.page_stores(src, cls, 0x82059748)
    ends = sorted({s['idx'].get('end') for s in stores if s.get('via') == 0x8292C2B0})
    check('twin: a setter offset that leaves the end gives 9', ends == [9], str(ends))


def built_object():
    """CAB part list: a page function builds an object at page + 288 (its vtable stored there) whose constructor part hides rows
    401..409 and whose own slot shows row k for k < the count: the object's table is read as the page's"""
    build = ['  +28  [in_r3+288] = 0x821B5C70  (u32)'] + store(0xDC, 0xCC, '[in_r3+292]', '401', 1) + store(0xF4, 0xE8, '[in_r3+292]', '402', 1)
    rows = loop('r30@83349F00', 401, 410, store(0x40, 0x34, '[in_r3+4]', 'r30@83349F00', 0))
    cls = {'vt': 0x821B5480, 'mixin_off': 28, 'siblings': [[0, 0x821B5558]], 'ctors': []}
    tables = {0x821B5480: [], 0x821B5558: [0x83349D00], 0x821B5C70: [0x83349EE8]}
    r = rule('cab_part_list', 0x821B5558, 28, 292, 401, row={'cur': 20, 'count_off': 24})
    src = Planted({0x83349D00: build, 0x83349EE8: rows}, tables, cls)
    res = audit(src, r)
    check('rows shown by the slot of an object the page builds: clean', res['verdict'] == 'clean', str(res))
    del tables[0x821B5C70]
    src = Planted({0x83349D00: build, 0x83349EE8: rows}, tables, cls)
    res = audit(src, r)
    check('twin: without that object\'s table the rows read as hidden (b)', codes(res) == ['b'], str(res))


def parser():
    dump = ('kRuleCount=1\nrule 0 name=p hook=0 page_vt=0x82039A70 page_off=44 item_stride=0 pad_table=1\n'
            '  row: cur=0 count_off=0 fixed=0 wrap_off=0 wrap_fixed=0 on_off=0\n'
            '  col: cur=36 count_off=40 fixed=0 wrap_off=44 wrap_fixed=0 on_off=48\n'
            '  cells: layout_off=264 first=540 row_step=0 col_step=1 lb_element=-1 rb_element=-1 settled=1 layout_via=0 band_first=-1 '
            'layout_global=0 remap=0 group=-1 group_row_step=0 group_col_step=0 group_kind=0 lb_off=0 rb_off=0 left_element=-1 '
            'right_element=-1 arrows_to_edge=0 row_first=0 placed_record=0 placed_key=183\n'
            '  note=n\n  gate_off=0 gate_states=0x0 edge_paging=0 whole_screen=0 held_walk=0 wheel_pages=0 accept_elsewhere=0 held_press=0 '
            'side=0 wheel_strip=0\n'
            '  adapter: #1 cursor=fn#0 count=fn#0 shown=fn#0 target=fn#3 element=fn#0 group=fn#0\n')
    rs = A.parse_rules(dump)
    check('the dump parser reads a rule', len(rs) == 1 and rs[0]['name'] == 'p' and rs[0]['page_vt'] == 0x82039A70, str(rs))
    if rs:
        c = rs[0]['cells']
        check('the dump parser reads Cells by name (placed_key too)', c['first'] == 540 and c['placed_key'] == 183 and c['col_step'] == 1, str(c))
        check('the dump parser reads the adapter\'s answered questions', rs[0]['adapter'].get('target') == 3 and not rs[0]['adapter'].get('element'))
    i = A.index_of('(([in_r3+36] + ([in_r3+36] << 1)) << 2)+602', {}, 44)
    check('a cursor-word index is a field index (page offset, base)', i['kind'] == 'field' and i['fields'] == [80] and i['bases'] == [602], str(i))
    i = A.index_of('[([in_r3+64] * 28)+2204273344]', {}, 0)
    check('a table word read by a page word is no field index', i['kind'] == 'tabled' and i['fields'] == [64], str(i))
    st, _c, _a, v = A.parse_func(loop('r9@82000100', 4, 9, store(0x10, 0x8, '[in_r3+8]', 'r9@82000100+2', 1)), 0)
    check('a loop index carries its bound (4 .. 8, +2: 6 .. 10)', st and st[0]['idx'].get('start') == 6 and st[0]['idx'].get('end') == 10, str(st))


def main():
    for case in (era_cards, bracket, moment_pair, calendar, select_bar, far_cells, arg_range, setter_rows, built_object, parser):
        try:
            case()
        except Exception as ex:  # noqa: BLE001 - a case that throws is a failed case, named
            FAILS.append('%s raised %s: %s' % (case.__name__, type(ex).__name__, ex))
    if FAILS:
        print('cell_audit_selftest: FAIL')
        for f in FAILS:
            print('  ' + f)
        return 1
    print('cell_audit_selftest: PASS (10 cases: the four cases of the class flagged on their old rules and clean on the fixed ones; 5 checker '
          'fixes, each with its plant bringing the false alarm back)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
