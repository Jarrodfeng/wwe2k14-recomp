r"""S114 LAYOUTSLOTS selftest: tools\q\qlayslots.py (q layout) against the facts the S114 mouse lanes and earlier notes settled.

    py -I tools\q\qlayslots_selftest.py [--no-game]

1. Synthetic (no game bytes): the manager word -> slot rule of sub_829055E0 ([(s + 1) << 2] layout, [(s + 33) << 2] animation),
   the two-level getter sub_823BE9A0 (group g, child c = groups[g].first + c, 0 out of range), a linked group's children.
2. The player's files (read-only; skipped with --no-game or when game_data / image.bin is absent, and then said so):
   - the table sub_82907070 walks names slots 17..22; every slot but 24 resolves to a pac leaf; slot 24 has no loader;
   - [[0x839294B4] + 12] is MnLayHD p13/7000 (select_layout.md claim 3) and + 24 is p22/7000 (FIXCOLOUR + CREATEINPUT);
   - Match Type rows: element 133 + k of [[0x839294B4] + 120] are text elements of one group, top to bottom (MS_MATCHSETUP_B);
   - Universe hub tabs: elements 9 / 10 / 11 / 12 / 14 of + 72 are text elements of one group with distinct text ids (MS_UNIVERSE_A);
   - Match Up panel: elements 22..45 of + 64 are exactly one group (MS_MATCHSETUP_B);
   - Universe calendar: + 84 is slot 20, and each of the 28 day records at 0x820410A0 (32 bytes: group +4, child +20) names a
     distinct element through sub_823BE9A0, one group per week, left to right by weekday (MS_UNIVERSE_A);
   - 30 Years: + 16 resolves (slot 3) and holds the era-card elements 602 + 12 c, c < 9 (MS_WM30).
3. Twins (ONE rule wrong, via WWE_QLAYOUT_PLANT): `slot_off` (the slot without sub_829055E0's + 1) and `child_record` (the two-level
   index through the record nodes, not the group table) must each FAIL part 2.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qlayslots as Q  # noqa: E402

FAILS = []
CAL_TABLE = 0x820410A0     # the calendar's day records (MS_UNIVERSE_A): 32 bytes each, week x 7 + weekday


def ok(cond, what):
    print('  %s %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        FAILS.append(what)


def synthetic():
    print('1. synthetic')
    ok(Q.slot_of_offset(4) == (0, 'layout'), '+4 is slot 0')
    ok(Q.slot_of_offset(72) == (17, 'layout'), '+72 is slot 17')
    ok(Q.slot_of_offset(84) == (20, 'layout'), '+84 is slot 20')
    ok(Q.slot_of_offset(128) == (31, 'layout'), '+128 is slot 31')
    ok(Q.slot_of_offset(132) == (0, 'anim'), '+132 is slot 0\'s animation object')
    ok(Q.slot_of_offset(140) == (2, 'anim'), '+140 is slot 2\'s animation object')
    for bad in (0, 2, 260):
        try:
            Q.slot_of_offset(bad)
            ok(False, '+%d refused' % bad)
        except Q.LayoutError:
            ok(True, '+%d refused' % bad)
    lay = {'records': [{'index': 0, 'kind': 0, 'group': 0, 'name': 'a'}, {'index': 1, 'kind': 9, 'group': 2, 'name': 'b'},
                       {'index': 2, 'kind': 11, 'group': 1, 'name': 'c'}],
           'groups': [{'index': 0, 'first': 0, 'count': 1, 'record': 0}, {'index': 1, 'first': 1, 'count': 2, 'record': 2},
                      {'index': 2, 'first': 3, 'count': 3, 'record': 1}],
           'elements': [{'group': 0, 'link': 0}, {'group': 1, 'link': 1}, {'group': 1, 'link': 0},
                        {'group': 2, 'link': 0}, {'group': 2, 'link': 0}, {'group': 2, 'link': 0}]}
    ok(Q.group_element(lay, 2, 1) == 4, 'sub_823BE9A0(X, 2, 1) = groups[2].first + 1 = 4')
    ok(Q.group_element(lay, 2, 3) is None and Q.group_element(lay, 3, 0) is None and Q.group_element(lay, 1, -1) is None,
       'out of range child / group returns none (the getter returns 0)')
    ch = Q.children_of(lay, lay['elements'][1])
    ok(ch is not None and ch[1] == 2 and ch[2] == [3, 4, 5], 'element 1 links record 1 (kind 9, group 2): children 3..5')
    ok(Q.children_of(lay, lay['elements'][2]) is None, 'a link to a kind-0 record has no children')


def game_checks():
    """-> [failure text] of part 2 (each check once; the caller prints)"""
    bad = []

    def need(cond, what):
        if not cond:
            bad.append(what)

    img = Q.Image()
    pacs = Q.Pacs()
    slots = sorted(s for s, _ in Q.table_17(img))
    need(slots == [17, 18, 19, 20, 21, 22], 'the table at 0x8204684C names slots 17..22 (got %s)' % slots)
    found = {}
    for s in range(Q.NSLOTS):
        r = Q.resolve(img, pacs, s)
        found[s] = r
    need(found[24]['loader'] is None, 'slot 24 has no loader')
    missing = [s for s in range(Q.NSLOTS) if s != 24 and found[s]['leaf'] is None]
    need(not missing, 'every slot but 24 resolves to a leaf (missing %s)' % missing)

    def at(off):
        s, what = Q.slot_of_offset(off)
        r = found[s]
        return s, r, (Q.layout_of(pacs, r) if r['leaf'] else None)

    s, r, _ = at(12)
    need(r['pac'] == 'MnLayHD.pac' and r['leaf'] == 'p13/7000', '+12 is MnLayHD p13/7000 (got slot %d %s %s)' % (s, r['pac'], r['leaf']))
    s, r, _ = at(24)
    need(r['pac'] == 'MnLayHD.pac' and r['leaf'] == 'p22/7000', '+24 is MnLayHD p22/7000 (got slot %d %s %s)' % (s, r['pac'], r['leaf']))

    def kind_of(lay, parent, i):
        el = lay['elements'][i]
        if el['link'] >= 0:
            return lay['records'][el['link']]['kind'] if el['link'] < len(lay['records']) else None
        return parent['records'][-el['link']]['kind'] if parent and -el['link'] < len(parent['records']) else None

    parent = Q.layout_of(pacs, found[0])
    # Match Type rows
    s, r, lay = at(120)
    if lay is None or lay['counts']['elements'] <= 137:
        bad.append('+120 (slot %d) has elements 133..137' % s)
    else:
        idx = range(133, 138)
        els = [lay['elements'][i] for i in idx]
        need(all(kind_of(lay, parent, i) == 1 for i in idx), '+120 elements 133..137 are text (kind 1)')
        need(len({e['group'] for e in els}) == 1, '+120 elements 133..137 are one group')
        need(all(els[k]['y'] < els[k + 1]['y'] for k in range(4)), '+120 elements 133..137 run top to bottom')
    # Universe hub tabs
    s, r, lay = at(72)
    if lay is None or lay['counts']['elements'] <= 14:
        bad.append('+72 (slot %d) has elements 9..14' % s)
    else:
        idx = (9, 10, 11, 12, 14)
        els = [lay['elements'][i] for i in idx]
        need(all(kind_of(lay, parent, i) == 1 for i in idx), '+72 elements 9 / 10 / 11 / 12 / 14 are text (kind 1)')
        need(len({e['group'] for e in els}) == 1, '+72 elements 9 / 10 / 11 / 12 / 14 are one group')
        ids = [Q.text_id(lay, e) for e in els]
        need(None not in ids and len(set(ids)) == 5, '+72 tab elements carry 5 distinct text ids (got %s)' % ids)
    # Match Up panel
    s, r, lay = at(64)
    need(lay is not None and any(g['first'] == 22 and g['count'] == 24 for g in lay['groups']),
         '+64 (slot %d) elements 22..45 are exactly one group' % s)
    # Universe calendar
    s, r, lay = at(84)
    need(s == 20, '+84 is slot 20 (got %d)' % s)
    if lay is None:
        bad.append('+84 has a layout')
    else:
        cells, weeks = [], {}
        for w in range(4):
            for d in range(7):
                rec = CAL_TABLE + 32 * (7 * w + d)
                g, c = img.u32(rec + 4), img.u32(rec + 20)
                i = Q.group_element(lay, g, c)
                cells.append(i)
                weeks.setdefault(w, set()).add(lay['elements'][i]['group'] if i is not None else None)
        need(None not in cells, 'each calendar day record names an element through sub_823BE9A0 (none missing)')
        need(len(set(cells)) == 28, 'the 28 day cells are distinct elements')
        need(all(len(v) == 1 and None not in v for v in weeks.values()) and len({next(iter(v)) for v in weeks.values()}) == 4,
             'one group per week, four weeks')
        if None not in cells:
            xs = [lay['elements'][i]['x'] for i in cells]
            need(all(xs[7 * w + d] < xs[7 * w + d + 1] for w in range(4) for d in range(6)), 'day cells run left to right by weekday')
    # 30 Years
    s, r, lay = at(16)
    need(lay is not None and lay['counts']['elements'] > 602 + 12 * 8, '+16 (slot %d) holds the era-card elements 602 + 12 c' % s)
    return bad


def main():
    synthetic()
    no_game = '--no-game' in sys.argv
    if not no_game:
        try:
            Q.Image()
            Q.Pacs()._load('MnLayHD.pac')
        except (Q.LayoutError, SystemExit, OSError) as ex:
            print('2. the player\'s files: SKIPPED (%s)' % ex)
            no_game = True
    if no_game:
        print('2. / 3. SKIPPED (no game files or --no-game)')
    else:
        print('2. the player\'s files')
        bad = game_checks()
        for b in bad:
            ok(False, b)
        ok(not bad, 'every re-find holds (%d failed)' % len(bad))
        print('3. twins')
        for plant in ('slot_off', 'child_record'):
            Q.PLANT = plant
            try:
                tb = game_checks()
            except (Q.LayoutError, IndexError, KeyError) as ex:
                tb = ['raised %s' % ex]
            finally:
                Q.PLANT = ''
            ok(bool(tb), 'twin %s FAILS part 2 (%d checks failed%s)' % (plant, len(tb), (': ' + tb[0]) if tb else ''))
    print('qlayslots_selftest: %s' % ('FAIL (%d)' % len(FAILS) if FAILS else 'PASS'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
