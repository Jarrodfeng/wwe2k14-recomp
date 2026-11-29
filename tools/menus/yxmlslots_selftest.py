r"""S111 YXMLSLOTS selftest: tools\menus\yxmlslots.py (yxmlbin.py --slots) on a synthetic layout (no game bytes), and, when the
player's own image and pac are there, on table entry 0 (one-on-one: rows 0 / 1 have slots, rows 4 / 5 none).

    py -I tools\menus\yxmlslots_selftest.py [--no-game]

Synthetic: a bar record (index 0, group 0) whose child 6 is a group element at (10, 0) scale 2 linking a piece record (group 1)
holding a centred 8 x 4 picture at (5, 5) and a top-left (anchor 0) picture; the dummy element sits at (100, 50). Expected box
of the centred picture: place 100 + 10 + 5 * 2 = 120, 50 + 0 + 5 * 2 = 60, size 16 x 8 -> (112, 56, 128, 64) x 2.
Twins: the anchor filter dropped must change the box (the anchor-0 picture joins the union); the scale dropped must miss it.
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import yxmlslots as S  # noqa: E402

FAILS = []


def ok(cond, what):
    print('  %s %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        FAILS.append(what)


def el(index, link, x, y, w=0.0, h=0.0, sx=1.0, sy=1.0, anchor=4):
    return {'index': index, 'link': link, 'x': x, 'y': y, 'w': w, 'h': h, 'sx': sx, 'sy': sy, 'anchor': anchor, 'name': 'e',
            'name2': '', '+64': 0}


def synthetic():
    recs = [{'index': 0, 'id': 1, 'kind': 11, 'group': 0, 'name': 'bar'},
            {'index': 1, 'id': 2, 'kind': 9, 'group': 1, 'name': 'set'},
            {'index': 2, 'id': 3, 'kind': 3, 'group': 2, 'name': 'pic'}]
    bar = [el(i, 2, 0, 0) for i in range(6)] + [el(6, 1, 10, 0, sx=2.0, sy=2.0)]
    pieces = [el(8, 2, 5, 5, w=8, h=4), el(9, 2, 0, 0, w=10, h=10, anchor=0)]
    dummy = el(7, 2, 100, 50)
    els = bar[:6] + [bar[6]] + [dummy] + pieces
    for i, e in enumerate(els):
        e['index'] = i
    groups = [{'index': 0, 'count': 7, 'first': 0, 'record': 0}, {'index': 1, 'count': 2, 'first': 8, 'record': 1},
              {'index': 2, 'count': 0, 'first': 10, 'record': 2}]
    return {'records': recs, 'groups': groups, 'elements': els, 'tail': []}


def main():
    print('1. synthetic layout')
    lay = synthetic()
    row = {'row': 0, 'kind': 0, 'side': 0, 'dummy': 7, 'record': 0}
    b = S.slot_box(lay, row)
    ok(b == (224.0, 112.0, 256.0, 128.0), 'slot box (224, 112, 256, 128), got %s' % (b,))
    ok(S.slot_box(lay, dict(row, dummy=-1)) is None, 'dummy -1: no slot')
    ok(S.slot_box(lay, dict(row, kind=14)) is None, 'kind 14: no slot')
    t = S.slot_box(lay, row, S.SlotRule(anchor_only=False))
    ok(t != b, 'twin without the anchor-4 filter differs (got %s)' % (t,))
    t = S.slot_box(lay, row, S.SlotRule(scale_mult=False))
    ok(t != b, 'twin without the scale differs (got %s)' % (t,))
    if '--no-game' in sys.argv:
        print('2. skipped (--no-game)')
    else:
        print('2. table entry 0 from the player\'s image')
        try:
            img = S.Image(open(S.image_path(), 'rb').read())
            rows = S.read_rows(img, 0)
        except SystemExit as ex:
            print('  skipped: %s' % ex)
        else:
            ok([r['dummy'] for r in rows[:4]] == [802, 801, 800, 799] and rows[4]['dummy'] == -1 and rows[5]['dummy'] == -1,
               'entry 0 dummies 802 801 800 799 -1 -1, got %s' % [r['dummy'] for r in rows])
    print('selftest: %d failed' % len(FAILS))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
