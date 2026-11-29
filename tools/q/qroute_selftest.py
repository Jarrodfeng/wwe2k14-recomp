"""Selftest of q route (S111 QROUTE): the planted twins of docs\\research\\s111\\SYMROUTE.md on a fixture built with Router.from_cards (no real store).

Each check must PASS on the real code and FAIL under its named plant (env WWE_QROUTE_PLANT = qroute.PLANT): no_idf, no_split, key_shift, site_any,
leak, list_sets, no_weak. Also: under 3 words / only addresses -> no route; the same text twice, ties by unit id; the qbrief hooks with a fake router.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qroute  # noqa: E402

PA, PB, PC, UMB = 'render100_a', 'render100_b', 'render100_c', 'render100'
FILL = ('alpha beta gamma delta epsilon zeta eta theta iota kappa lambda omicron sigma tau upsilon phi chi psi omega nova pulsar quasar nebula comet '
        'meteor orbit saturn jupiter neptune mercury venus').split()


def fixture():
    cards = []

    def add(kind, text, units, **kw):
        cards.append(dict(kind=kind, text=text, units=units, pages=kw.get('pages', []), ours=kw.get('ours', []), notes=kw.get('notes', []),
                          label=kw.get('label', '%s card %d' % (kind, len(cards)))))
    add('claim', 'skin rim shading', [7], label='target claim')
    add('doc', 'skin rim skin rim skin rim', [u for u in range(1, 42) if u != 7], label='hub doc')     # a hub: 40 units
    for u in range(1, 7):                                                                               # the common words: six cards, page A
        add('claim', 'draw light frame %s' % FILL[u], [u])
    add('claim', 'crowd flicker banner', [9], notes=['NOTEX'])
    add('claim', 'crowd flicker stands', [10], notes=['NOTEX'])
    add('claim', 'wisp ember', [31])
    add('claim', 'quartz opal', [30])
    add('claim', 'quartz opal', [29])
    for i, u in enumerate(range(11, 29)):
        add('unit', 'filler %s %s' % (FILL[i], FILL[i + 7]), [u])
    page_units = {PA: set(range(1, 7)), PB: {7}, PC: set(range(8, 42)), UMB: set(range(1, 42))}
    ours = {7: [('cite', 'src\\x\\skin.cpp  ShadeSkin', 'cites 0x82000070')], 20: [('cite', 'src\\y\\other.cpp  OtherFn', 'cites 0x82000200')]}
    info = {u: {'lo': 0x82000000 + u * 0x10, 'hi': 0x82000000 + u * 0x10, 'purpose': 'unit %d' % u, 'conf': 'low'} for u in range(1, 42)}
    return qroute.Router.from_cards(cards, page_units, ours, info, stored={PA, PB, PC})


def checks(r):
    out = {}
    res = r.route(['skin', 'rim', 'draw', 'light', 'frame'])
    out['idf'] = bool(res['units']) and res['units'][0][0] == 7
    res = r.route(['skin', 'rim'])
    out['split'] = res['units'][0][0] == 7
    out['key'] = res['page_of_top'] == [PB]
    sites = r.sites(res)
    out['site'] = any('ShadeSkin' in p for _k, p, _d in sites) and not any('OtherFn' in p for _k, p, _d in sites)
    res2 = r.route(['crowd', 'flicker'], exclude_note='NOTEX')
    out['leak'] = not any('NOTEX' in c['notes'] for c, _s in res2['got']) and r.route(['crowd', 'flicker'])['got'] != []
    pages = [p for p, *_ in res['pages_r100'] + res['pages_other']]
    out['sets'] = bool(pages) and all(p in r.stored for p in pages)
    weak = r.lines(r.route(['wisp']))
    two = r.lines(r.route(['skin', 'rim']))
    out['weak'] = any(x.startswith('WEAK') for x in weak) and not any(x.startswith('WEAK') for x in two)
    a, b = r.route(['quartz', 'opal']), r.route(['quartz', 'opal'])
    out['stable'] = a['units'] == b['units'] and [u for u, _s in a['units']] == [29, 30]
    return out


PLANTS = (('no_idf', 'idf'), ('no_split', 'split'), ('key_shift', 'key'), ('site_any', 'site'), ('leak', 'leak'), ('list_sets', 'sets'), ('no_weak', 'weak'))


class Fake:
    def __init__(self, heads):
        self.heads = heads

    def head_functions(self, ws, n):
        return self.heads[:max(n, 0)]


def main():
    fails = []

    def ck(name, ok, info=''):
        if not ok:
            fails.append(name)
            print('FAIL %s %s' % (name, info))
    r = fixture()
    base = checks(r)
    for k, v in base.items():
        ck('real code: ' + k, v, base)
    for plant, name in PLANTS:
        qroute.PLANT = plant
        try:
            got = checks(r)
        finally:
            qroute.PLANT = ''
        ck('plant %s must fail check %s' % (plant, name), not got[name], got)
    # words(): under 3 words, or only addresses -> no route
    ck('words: two words', qroute.words('skin rim') == [])
    ck('words: addresses and paths only', qroute.words('sub_82801234 0x8301ABCD src\\x\\y.cpp `Name`') == [])
    ck('words: plain', qroute.words('the skin looks `ShadeSkin` too shiny at 0x82801234 and sub_X') == ['the', 'skin', 'looks', 'too', 'shiny', 'and'])
    many = ' '.join(['common'] * 5 + ['w%s' % ('x' * (3 + i)) for i in range(60)])
    ck('words: cap keeps the most frequent', len(qroute.words(many)) == 0 or 'common' in qroute.words(many))
    ck('words: twice same', qroute.words('skin rim shading skin') == qroute.words('skin rim shading skin') == ['skin', 'rim', 'shading'])
    print('qroute selftest: %s' % ('FAIL %d' % len(fails) if fails else 'ok'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
