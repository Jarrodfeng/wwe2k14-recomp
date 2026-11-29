r"""qscreens_selftest: twins for `q screens` (tools\q\qscreens.py, qscreens_src.py, qscreens_ids.py). No index, no game files: planted string table, planted listings, planted screens.

    py -I tools\q\qscreens_selftest.py

Seen to FAIL before the modules exist BY CONSTRUCTION (the import at the top raises ImportError); each case below also fails on the fault it names.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import qscreens as Q  # noqa: E402
import qscreens_ids as D  # noqa: E402
import qscreens_src as S  # noqa: E402

FAILS = []


def check(ok, what):
    if not ok:
        FAILS.append(what)
        print('FAIL', what)


TEXTS = {40001: 'SELECT SUPERSTAR', 40002: 'Select Superstar!', 40003: 'LOCKED', 40004: 'Planted Bracket Results', 40005: 'Tournament Results Extra Long',
         40006: 'PLAY', 40007: 'A text no unit passes', 2000: 'SELECT SUPERSTAR'}
CONS = {0x822563F8, 0x82C38588, 0x82C38648, 0x82111111}


def insn(addr, mn, ops=''):
    return D.Insn(addr, mn, ops)


def listing_bl(value):
    """li r4,VALUE ; bl a text consumer"""
    return [insn(0x100, 'li', 'r4,%d' % value), insn(0x104, 'mr', 'r3,r29'), insn(0x108, 'bl', '0x82111111'), insn(0x10C, 'blr')]


def listing_virtual(value, observed):
    """the real shape of a virtual GetString call: li r4 ; lwz r9,24(r10) ; mtctr r9 ; bctrl (the bctrl at 0x10C)"""
    return [insn(0x100, 'li', 'r4,%d' % value), insn(0x104, 'lwz', 'r9,24(r10)'), insn(0x108, 'mtctr', 'r9'), insn(0x10C, 'bctrl'), insn(0x110, 'blr')]


def main():
    rev = Q.reverse(TEXTS)
    keys = sorted(rev)
    # ids of a text: equal after folding (case, punctuation), a prefix only when marked and long enough
    ids, mode = Q.ids_for('select superstar', rev, keys)
    check(ids == [2000, 40001, 40002] and mode == 'equal', 'equal text folds case and punctuation: %r %s' % (ids, mode))
    ids, mode = Q.ids_for('Tournament Results', rev, keys)
    check(mode == '~' and ids == [40005], 'a text with no equal string takes the ids that start with it, marked ~: %r %s' % (ids, mode))
    check(Q.ids_for('PLA', rev, keys) == ([], 'none'), 'a short text never takes a prefix')
    check(Q.ids_for('', rev, keys) == ([], 'none'), 'an empty text has no ids')

    # a planted unit passes the title id through a known consumer: found, tier seen
    seen, inf = D.passed_tiers(listing_bl(40001), CONS, frozenset(), TEXTS)
    check(seen == [(40001, 0x100)] and not inf, 'li + bl to a consumer is a seen pass: %r %r' % (seen, inf))
    seen, inf = D.passed_tiers(listing_bl(40007 + 1), CONS, frozenset(), TEXTS)
    check(not seen and not inf, 'a number that is no id is not reported')
    # the virtual call: mtctr must not stop the walk (qreadrole_ids._reaches stops at it); observed site -> seen, unobserved slot +24 -> slot24
    seen, inf = D.passed_tiers(listing_virtual(40003, True), CONS, frozenset({0x10C}), TEXTS)
    check(seen == [(40003, 0x100)], 'an observed bctrl after mtctr is a seen pass: %r %r' % (seen, inf))
    seen, inf = D.passed_tiers(listing_virtual(40003, False), CONS, frozenset(), TEXTS)
    check(not seen and inf == [(40003, 0x100)], 'an unobserved slot +24 bctrl is the inferred tier: %r %r' % (seen, inf))
    other = [insn(0x100, 'li', 'r4,40003'), insn(0x104, 'lwz', 'r9,28(r10)'), insn(0x108, 'mtctr', 'r9'), insn(0x10C, 'bctrl')]
    seen, inf = D.passed_tiers(other, CONS, frozenset(), TEXTS)
    check(not seen and not inf, 'a bctrl through slot +28 is no text pass')

    # S111 GLOBCLASS review: the `seen` tier is the OBSERVED one: a site only the vcall index names GetString a target of (a class-flow candidate set) stays out of it
    import sqlite3

    class FakeLookups:
        def consumers(self, static=True):
            return CONS, ({0x10C} if static else set())

        def listing(self, f):
            return listing_virtual(40003, False)
    ixm = sqlite3.connect(':memory:')
    ixm.execute('create table imms(func integer, value integer, op text)')
    ixm.execute("insert into imms values (?, ?, 'li')", (0xA, 40003))
    unm = sqlite3.connect(':memory:')
    unm.execute('create table units(func integer, unit_id integer)')
    unm.execute('insert into units values (?, ?)', (0xA, 9720))
    bt = D.build(ixm, unm, TEXTS, FakeLookups())
    check(bt == {9720: {40003: [0, 1]}}, 'build: an id at a site only the vcall index names (a candidate) is the slot24 tier, never seen: %r' % (bt,))

    # grouping: functions into units, a function in no unit is dropped
    tab = D.group_by_unit({0xA: ([(40001, 1), (40003, 2)], []), 0xB: ([(40001, 5)], [(40003, 6)]), 0xC: ([(40004, 7)], []), 0xD: ([(40006, 1)], [])},
                          {0xA: 9720, 0xB: 9720, 0xC: 9910})
    check(tab == {9720: {40001: [2, 0], 40003: [1, 1]}, 9910: {40004: [1, 0]}}, 'group_by_unit: %r' % tab)

    # CONSUMERCLOSE review: the table's key stamps every module that decides which ids pass, qreadrole_cons (the consumer set) too, so editing it rebuilds the table
    import qcodestamp
    named, real = [], qcodestamp.stamp
    qcodestamp.stamp = lambda *n: named.extend(n) or real(*n)
    try:
        D.key_of(len(TEXTS))
    finally:
        qcodestamp.stamp = real
    check({'qscreens_ids.py', 'qreadrole_ids.py', 'qreadrole_extra.py', 'qreadrole_cons.py'} <= set(named), 'key_of stamps the consumer-set code too: %r' % named)

    # the join: a planted screen whose title id a planted unit passes joins to it; a screen whose text no unit passes is `missing`
    screens = [{'name': 'grid', 'kind': 'screen', 'source': 'plant', 'texts': [('SELECT SUPERSTAR', 'title'), ('LOCKED', 'legend')]},
               {'name': 'results', 'kind': 'screen', 'source': 'plant', 'texts': [('Planted Bracket Results', 'title')]},
               {'name': 'byid', 'kind': 'screen', 'source': 'plant', 'texts': [('#40004', 'title')]},
               {'name': 'lonely', 'kind': 'screen', 'source': 'plant', 'texts': [('A text no unit passes', 'title')]},
               {'name': 'noid', 'kind': 'screen', 'source': 'plant', 'texts': [('Text in no table', 'title')]}]
    tab[8000] = {40003: [1, 0]}
    j = Q.join(screens, rev, tab, TEXTS)
    by = {s['name']: s for s in j}
    check([e['unit'] for e in by['grid']['units']] == [9720, 8000], 'grid: the unit passing both texts first, then the one passing LOCKED: %r' % by['grid']['units'])
    check(by['grid']['units'][0]['ntexts'] == 2 and by['grid']['units'][0]['ids'] == {40001: [2, 0], 40003: [1, 1]}, 'grid: ids and text count of the first unit')
    check([e['unit'] for e in by['results']['units']] == [9910], 'results joins to its unit')
    check([e['unit'] for e in by['byid']['units']] == [9910], 'a text given as #ID joins like its string')
    check(by['lonely']['units'] == [] and by['lonely']['hits'][0][2] == [40007], 'a screen whose id no unit passes has the id and no unit')
    check(by['noid']['hits'][0][2] == [] and by['noid']['units'] == [], 'a screen whose text is in no table has no id')
    t = Q.totals(j, len(tab), {9720, 1, 2}, {e['unit'] for s in j for e in s['units']})
    check((t['screens'], t['with_ids'], t['with_units'], t['units_reached'], t['menus_units'], t['menus_unreached']) == (5, 4, 3, 3, 3, 2), 'totals: %r' % t)
    check('5 screens' in Q.totals_line(t, 'built'), 'the totals line names the screens')
    out = '\n'.join(Q.screen_lines(by['grid'], {9720: 'draws the grid'}, False))
    check('unit 9720' in out and '40003?' not in out and '40003' in out and 'draws the grid' in out, 'screen lines show the unit, ids and purpose: %s' % out)
    check('40003?' not in out, 'a seen id carries no ?')
    tab2 = {1: {40003: [0, 2]}}
    out2 = '\n'.join(Q.screen_lines(Q.join(screens[:1], rev, tab2, TEXTS)[0], {}, False))
    check('40003?' in out2, 'an id only the slot +24 inference found is marked ?: %s' % out2)

    # sources
    menu = {'lists': {'1': {'rows': [{'i': 0, 'label': 'PLAY'}, {'i': 1, 'label': 'LOCKED'}], 'opened_from': None},
                      '2': {'rows': [{'i': 0, 'label': 'Planted Bracket Results'}], 'opened_from': {'menu': 1, 'item': 0}}},
            'nodes': {'mode:x': {'kind': 'mode', 'label': 'CREATE A THING (3D view)'}, 'screen:1': {'kind': 'screen'}}}
    sc = S.from_menu(menu)
    names = [s['name'] for s in sc]
    check(names == ['list:1', 'list:2', 'mode:x'], 'from_menu: lists and labelled nodes only: %r' % names)
    check(sc[1]['texts'][0] == ('PLAY', 'title'), 'a list page takes the label of the row that opens it as its title: %r' % sc[1]['texts'])
    check(sc[2]['texts'] == [('CREATE A THING', 'title')], 'a node title loses its parenthetical')
    lo = S.from_lodge({'a': {'title': 'The Streak (CStreakMeunSequence)'}}, {'tabs': [('HEAD', '')], 'pages': {'HEAD': ['FACES', '...']}})
    check([s['name'] for s in lo] == ['lodge:a', 'caw:editor', 'caw:HEAD'] and lo[2]['texts'] == [('HEAD', 'title'), ('FACES', 'legend')], 'from_lodge: %r' % lo)
    ex = S.from_extra()
    check({'select superstar grid', 'wm30 timeline'} <= {s['name'] for s in ex}, 'screens_extra.toml loads')

    print('qscreens_selftest: %s' % ('FAIL %d' % len(FAILS) if FAILS else 'ok'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
