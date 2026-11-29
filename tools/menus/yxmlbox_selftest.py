r"""S111 YXMLBOX selftest: tools\menus\yxmlbox.py (yxmlbin.py --boxes) against the draw arithmetic of docs\research\s111\MOUSEGRID.md.

    py -I tools\menus\yxmlbox_selftest.py [--no-game]

1. A synthetic layout (no game bytes): a group element at (10, 20) with scale 2 holding a centred 8 x 4 leaf at (5, 5) lands at
   screen (24, 52, 56, 68); the twin that drops the scale multiply and the twin that drops the x 2 each must MISS it.
2. The player's MnLayHD p13/7000 record 125 (DrawFacePanel) against S67's measured lattice: cell centres x 155.05 + 44.05 c,
   y 409 + 50 r (rows 0-3, columns 0-22) within 4 px; the tab pictures against S67's measured tabs (MOUSEGRID: within 4-6 px
   across, the hand-measured band 588-634 against the picture's 578-642). The twin without the x 2 must miss the lattice. The
   scale twin is the same as the game rule on this chain (every grid element's scale is 1: said, not hidden).
3. p35/7000 record DrawArenaSelect: LB #621 / RB #622 centres at S67's measured 301 / 445 (x), within 4 px.
Skipped (and said so) with --no-game or when game_data is absent.
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import yxmlbin as Y  # noqa: E402
import yxmlbox as B  # noqa: E402

FAILS = []
TOL = 4.0


def ok(cond, what):
    print('  %s %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        FAILS.append(what)


def el(index, link, x, y, w=0.0, h=0.0, sx=1.0, sy=1.0, anchor=4, name='e'):
    return {'index': index, 'link': link, 'x': x, 'y': y, 'w': w, 'h': h, 'sx': sx, 'sy': sy, 'anchor': anchor, 'name': name,
            'name2': '', '+64': 0}


def synthetic_layout():
    recs = [{'index': 0, 'id': 11000, 'kind': 11, 'group': 0, 'name': 'scene'},
            {'index': 1, 'id': 9000, 'kind': 9, 'group': 1, 'name': 'set'},
            {'index': 2, 'id': 3000, 'kind': 3, 'group': 0, 'name': 'pic'}]
    els = [el(0, 1, 10, 20, sx=2.0, sy=2.0, name='grp'), el(1, 2, 5, 5, w=8, h=4, name='leaf')]
    return {'records': recs, 'groups': [{'index': 0, 'count': 1, 'first': 0, 'record': 0},
                                        {'index': 1, 'count': 1, 'first': 1, 'record': 1}], 'elements': els, 'tail': []}


def near(a, b, tol=TOL):
    return all(abs(p - q) <= tol for p, q in zip(a, b))


def synthetic():
    print('1. synthetic layout')
    lay = synthetic_layout()
    rows = B.walk(lay, 0)
    leaf = [r for r in rows if r['name'] == 'leaf']
    ok(len(leaf) == 1 and leaf[0]['box'] == (24.0, 52.0, 56.0, 68.0), 'group scale 2: the leaf box is (24, 52, 56, 68), got %s' % ([leaf[0]['box'] if leaf else None],))
    ok(B.find_record(lay, 'set') == 1 and B.find_record(lay, 'id:3000') == 2 and B.find_record(lay, 2) == 2 and B.find_record(lay, 'nope') is None,
       'record named by index / id: / name')
    for what, rule in (('drops the scale multiply', B.BoxRule(scale_mult=False)), ('drops the x 2 to screen', B.BoxRule(to_screen=1.0))):
        t = [r for r in B.walk(lay, 0, rule) if r['name'] == 'leaf']
        ok(t and not near(t[0]['box'], (24.0, 52.0, 56.0, 68.0), 0.5), 'twin that %s misses the synthetic leaf' % what)


def game():
    try:
        pac = Y.pac_module()
    except SystemExit as ex:
        print('2. SKIPPED: %s' % ex)
        return False
    if not os.path.isdir(os.path.join(pac.GAME, 'pac', 'menu')):
        print('2. SKIPPED: no game_data\\extracted\\pac\\menu on this checkout')
        return False
    print('2. MnLayHD p13/7000 record 125 against S67\'s grid lattice')
    lay = B.load('p13/7000', 'menu/MnLayHD.pac')
    rec = B.find_record(lay, 125)
    ok(lay['records'][rec]['name'] == 'DrawFacePanel', 'record 125 is DrawFacePanel')
    rows = {r['index']: r for r in B.walk(lay, rec)}
    twin = {r['index']: r for r in B.walk(lay, rec, B.BoxRule(to_screen=1.0))}
    noscale = {r['index']: r for r in B.walk(lay, rec, B.BoxRule(scale_mult=False))}
    bases = (602, 625, 648, 671)

    def centre(r):
        b = r['box']
        return ((b[0] + b[2]) / 2, (b[1] + b[3]) / 2)

    cells = [(bases[r] + c, 155.05 + 44.05 * c, 409.0 + 50.0 * r) for r in range(4) for c in range(23)]
    ok(all(i in rows for i, _, _ in cells), 'all 92 cell elements (602..693) are drawn under record 125')
    worst = max(max(abs(centre(rows[i])[0] - x), abs(centre(rows[i])[1] - y)) for i, x, y in cells if i in rows)
    ok(worst <= TOL, 'the 92 cell centres are within %g px of S67\'s lattice (worst %.2f px)' % (TOL, worst))
    ok(all(not near(centre(twin[i]), (x, y), TOL) for i, x, y in cells[:1]), 'twin without the x 2 misses the lattice (cell 602 at %s)' % (centre(twin[602]),))
    ok(all(noscale[i]['box'] == rows[i]['box'] for i in rows), 'the scale-dropping twin cannot tell on this chain: every grid element\'s scale is 1')
    tabs = ((694, 135, 262), (695, 266, 396), (696, 882, 1012), (698, 1016, 1146))
    worst = max(max(abs(rows[i]['box'][0] - a), abs(rows[i]['box'][2] - b)) for i, a, b in tabs)
    ok(worst <= 6.0, 'the four tab pictures\' x edges are within 6 px of S67\'s hand-measured tabs (worst %.1f px)' % worst)
    ok(all(rows[i]['box'][1] == 578.0 and rows[i]['box'][3] == 642.0 for i, _, _ in tabs), 'the tab pictures span y 578-642 (S67\'s hand band 588-634: 10 px inside)')
    print('3. MnLayHD p35/7000 DrawArenaSelect header')
    arena = B.load('p35/7000', 'menu/MnLayHD.pac')
    ar = B.find_record(arena, 'DrawArenaSelect')
    arows = {r['index']: r for r in B.walk(arena, ar)}
    lb, rb = arows.get(621), arows.get(622)
    ok(lb is not None and rb is not None, 'LB #621 and RB #622 are drawn under DrawArenaSelect')
    if lb and rb:
        ok(abs(centre(lb)[0] - 301) <= TOL and abs(rb['box'][0] - 445) <= TOL, 'LB centre x %.0f vs S67 301, RB centre x %.0f vs S67 445' % (centre(lb)[0], centre(rb)[0]))
        t = B.walk(arena, ar, B.BoxRule(to_screen=1.0))
        tl = [r for r in t if r['index'] == 621][0]
        ok(abs(centre(tl)[0] - 301) > TOL, 'twin without the x 2 misses LB (x %.0f)' % centre(tl)[0])
    return True


def main():
    synthetic()
    ran = False if '--no-game' in sys.argv else game()
    print('yxmlbox_selftest: %s, %d failed%s' % ('FAIL' if FAILS else 'PASS', len(FAILS), '' if ran else ' (synthetic only)'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
