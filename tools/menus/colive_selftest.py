r"""S114 COLIVE selftest: the co-live checker (tools\menus\colive.py) on planted models, no index read.

    py -I tools\menus\colive_selftest.py        (or py -I tools\menus\colive.py --selftest)
    py -I tools\menus\colive_selftest.py --plant NAME   undo one rule of the checker: its twin must FAIL (no_path, side_blind,
                                                        no_handoff, no_handover)

The twins (each a shape the game has, its addresses from the notes):
  1. CALENDAR2: the planner 0x8205CAF8 (own mixin +28) and its month carousel 0x8205C990 built inline at +496 (mixin at its +28), both
     turned on by the state setter sub_82A80B28 on one path (state 1: +17C / +190). Both rows main -> FAIL; the carousel side -> ok.
  2. The same two sites in disjoint switch cases (no block reaches the other) -> no pair.
  3. TABSTRIP: the container 10050 0x82042C30 (own mixin +28) turns the shown tab page's mixin on ([page+300]+28, sub_828D16C0): a
     holder pair; the container side -> ok; the container main -> FAIL.
  4. A holder that turns its own mixin off on the same path as the child's turn-on (a hand-off) -> no pair.
  5. STORYEDIT1's 12267 shape: one object with two own mixins (+28, +620), both main rows; every function turning one on turns the
     other off (one of them in its caller) -> settled (hand-over).
  6. The same object with a function that turns +620 on and leaves +28 alone -> open (FAIL until settled from the code); the 12265
     MATCH CONDITIONS page and the participant grid it builds inline and never turns on: settled by its SETTLED row, open without it.
  7. The receiver parser: qx7's texts -> objects.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import colive as C  # noqa: E402

FAILS = []


def check(name, ok, detail=''):
    if not ok:
        FAILS.append(name)
        print('FAIL %s %s' % (name, detail))


def blocks_line(*starts):
    """a straight-line block chain: each block follows the one before"""
    out, prev = {}, None
    for s, e in starts:
        out[s] = {'end': e, 'preds': [[prev, 'fall']] if prev is not None else []}
        prev = s
    return out


def own(page, x, mvt):
    return {'kind': 'own', 'page': page, 'k': 0, 'at': x, 'mvt': mvt, 'aliases': [(page, x)]}


def inline(holder, page, k, at, mvt):
    return {'kind': 'inline', 'page': page, 'k': k, 'at': at, 'mvt': mvt, 'aliases': [(holder, k + at), (page, at)]}


def rule(name, vt, off, side=False):
    return {'name': name, 'page_vt': vt, 'page_off': off, 'side': side, 'gate': False}


PLANNER, CAROUSEL, PLAN_M, CAR_M = 0x8205CAF8, 0x8205C990, 0x8205CA20, 0x8205C8B8
CONT, CONT_M, TAB, TAB_M = 0x82042C30, 0x82042B58, 0x82044AC0, 0x820449E8
MATCH, MATCH_M1, MATCH_M2 = 0x8205B7C8, 0x8205B6F0, 0x8205B590


def planner_model(disjoint=False):
    # sub_82A80B28: slot 6 on this+28 (0x82A80CA4) and this+524 (0x82A80CB8); called from slot 5 of the planner with its own this
    if disjoint:     # two switch cases: neither block reaches the other
        blocks = {0x82A80C00: {'end': 0x82A80CA8, 'preds': []}, 0x82A80CB0: {'end': 0x82A80CC0, 'preds': []}}
    else:
        blocks = blocks_line((0x82A80C00, 0x82A80CA8), (0x82A80CAC, 0x82A80CC0))
    return {'funcs': {0x82A80B28: {'holders': [(PLANNER, 0, 'planted')], 'blocks': blocks, 'callers': [],
                                   'sites': [(0x82A80CA4, C.SLOT_ON, ((), 28)), (0x82A80CB8, C.SLOT_ON, ((), 524))]}},
            'layouts': {PLANNER: {'mixins': {28: own(PLANNER, 28, PLAN_M), 524: inline(PLANNER, CAROUSEL, 496, 28, CAR_M)},
                                  'held': [], 'fields': {}}}}


def container_model(handoff=False):
    sites = [(0x828D1764, C.SLOT_ON, ((300,), 28))]
    if handoff:
        sites.append((0x828D1750, C.SLOT_OFF, ((), 28)))
    held = [{'vt': TAB_M, 'object': TAB, 'at': 28}]
    return {'funcs': {0x828D16C0: {'holders': [(CONT, 0, 'planted')], 'sites': sites, 'callers': [],
                                   'blocks': blocks_line((0x828D1700, 0x828D1790))}},
            'layouts': {CONT: {'mixins': {28: own(CONT, 28, CONT_M)}, 'held': held, 'fields': {}}}}


def match_model(leak=False):
    lay = {'mixins': {28: own(MATCH, 28, MATCH_M1), 620: own(MATCH, 620, MATCH_M2)}, 'held': [], 'fields': {}}
    b = blocks_line((0x100, 0x200))
    funcs = {
        # the state setter: +28 on and +620 off (case 0); +28 off then the list's own setter (case 1)
        0x82A6DE98: {'holders': [(MATCH, 0, 'p')], 'blocks': b, 'callers': [],
                     'sites': [(0x110, C.SLOT_ON, ((), 28)), (0x120, C.SLOT_OFF, ((), 620)), (0x130, C.SLOT_OFF, ((), 28))]},
        # the list object's setter (this = the list at +592): its mixin on; the off of +28 is in the caller, on a path with the call
        0x82A6DCF8: {'holders': [(MATCH, 592, 'p')], 'blocks': blocks_line((0x300, 0x340)), 'callers': [(0x82A6DE98, 0x140, 592)],
                     'sites': [(0x310, C.SLOT_ON, ((), 28))]},
    }
    if leak:
        funcs[0x82A6E000] = {'holders': [(MATCH, 0, 'p')], 'blocks': blocks_line((0x400, 0x440)), 'callers': [],
                             'sites': [(0x410, C.SLOT_ON, ((), 620))]}
    return {'funcs': funcs, 'layouts': {MATCH: lay}}


def verdicts(rows):
    return sorted((r['kind'], r['verdict']) for r in rows)


def main(argv=()):
    argv = list(argv)
    if '--plant' in argv:
        C.PLANT = argv[argv.index('--plant') + 1]
    # 1. the calendar
    main_rules = [rule('story_f_planner_grid', PLANNER, 28), rule('story_f_show_pick', CAROUSEL, 28)]
    rows = C.analyse(planner_model(), main_rules)
    check('calendar both main: one together pair, flagged', verdicts(rows) == [('together', 'FLAG')], verdicts(rows))
    check('calendar: the known pair is found', C.known_found(rows)[0][1])
    rows = C.analyse(planner_model(), [rule('story_f_planner_grid', PLANNER, 28), rule('story_f_show_pick', CAROUSEL, 28, side=True)])
    check('calendar carousel side: ok', verdicts(rows) == [('together', 'ok')], verdicts(rows))
    rows = C.analyse(planner_model(), [rule('story_f_planner_grid', PLANNER, 28)])
    check('calendar carousel with no row: unserved', verdicts(rows) == [('together', 'unserved')], verdicts(rows))
    # 2. disjoint cases
    rows = C.analyse(planner_model(disjoint=True), main_rules)
    check('disjoint switch cases: no together pair', not [r for r in rows if r['kind'] == 'together'], verdicts(rows))
    # 3. the container
    tab_rules = [rule('universe_container_tabs', CONT, 28, side=True), rule('universe_championships', TAB, 28)]
    rows = C.analyse(container_model(), tab_rules)
    check('container side + tab page: one holder pair, ok', verdicts(rows) == [('holder', 'ok')], verdicts(rows))
    check('container: the known pair is found', C.known_found(rows)[1][1])
    rows = C.analyse(container_model(), [rule('universe_container_tabs', CONT, 28), rule('universe_championships', TAB, 28)])
    check('container main + tab page main: flagged', verdicts(rows) == [('holder', 'FLAG')], verdicts(rows))
    # 4. a hand-off
    rows = C.analyse(container_model(handoff=True), [rule('c', CONT, 28), rule('t', TAB, 28)])
    check('a holder that turns its own mixin off on the path: no pair', not rows, verdicts(rows))
    # 5. / 6. two own mixins of one object
    m_rules = [rule('story_e_match_list', MATCH, 28), rule('story_e_match_sublist', 0x8205B668, 28)]
    lay = match_model()['layouts'][MATCH]
    lay['mixins'][620]['aliases'].append((0x8205B668, 28))     # the list object's vtable at +592 (the holder stores it there)
    model = match_model()
    model['layouts'][MATCH] = lay
    rows = C.analyse(model, m_rules)
    check('12267 shape: hand-over settled', verdicts(rows) == [('layout', 'settled')], verdicts(rows))
    model = match_model(leak=True)
    model['layouts'][MATCH] = lay
    rows = C.analyse(model, m_rules)
    check('12267 shape with a lone turn-on: open', verdicts(rows) == [('layout', 'open')], verdicts(rows))
    # 6b. a layout pair settled from the code (SETTLED: the 12265 page and the grid it builds inline at +432 and never turns on)
    cond = {'funcs': {}, 'layouts': {0x8205B240: {'mixins': {28: own(0x8205B240, 28, 0x8205B168),
                                                             460: inline(0x8205B240, 0x8205ACB8, 432, 28, 0x8205ABE0)},
                                                  'held': [], 'fields': {}}}}
    c_rules = [rule('story_b_conditions', 0x8205B240, 28), rule('story_e_part_grid', 0x8205ACB8, 28)]
    rows = C.analyse(cond, c_rules)
    check('12265 shape: settled (SETTLED)', verdicts(rows) == [('layout', 'settled')], verdicts(rows))
    keep = dict(C.SETTLED)
    C.SETTLED.clear()
    rows = C.analyse(cond, c_rules)
    check('12265 shape without its SETTLED row: open', verdicts(rows) == [('layout', 'open')], verdicts(rows))
    C.SETTLED.update(keep)
    # 7. receivers
    check('recv this+28', C.site_object('field+28 of this', 0) == ((), 28))
    check('recv [this+300]+28', C.site_object('field+28 of field+300 of this', 0) == ((300,), 28))
    check('recv this (via the table)', C.site_object('this', 1) == ((), 0))
    check('recv a global', C.site_object('global 0x836F3A50', 1) is None)
    check('shift a field', C.shift(((300,), 28), -28) == ((272,), 28))
    print('colive_selftest: %s' % ('%d FAILED' % len(FAILS) if FAILS else 'all passed'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
