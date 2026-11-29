"""Selftest of qroutefold (S111 READFOLD): a PLANTED note A whose truth unit U is found only through its OTHER note B's folded claims (honest), and not through
A's own words (the per-note stripping); the leak twin (fold cards with no note) finds U through A's own words.

    py -I tools\\q\\qroutefold_selftest.py            exit 0 = all pass
    py -I tools\\q\\qroutefold_selftest.py --plant    the leak twin: the stripping checks must FAIL (exit 1)
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
if '--plant' in sys.argv:
    os.environ['WWE_QROUTE_PLANT'] = 'fold_leak'
import qroute  # noqa: E402
import qroutefold  # noqa: E402

fails = []


def check(ok, what):
    if not ok:
        fails.append(what)
    print('%s %s' % ('ok  ' if ok else 'FAIL', what))


def row(note, addr, claim, mark='C', **kw):
    d = {'note': 'docs/research/s111/%s.md' % note, 'address': '0x%08X' % addr, 'function': '0x%08X' % addr, 'mark': mark, 'claim': claim}
    d.update(kw)
    return d


UNIT_OF = {0x82100000: 1, 0x82200000: 2, 0x82300000: 3}
rows = [
    row('NOTEA', 0x82100000, 'The zorblax gadget spools quibblefrost into the flimflam queue'),     # A's own words on unit 1
    row('NOTEB', 0x82100000, 'Wumbleton bracket chain pairs each flapdoodle with a mizzenmast'),    # B's words on unit 1
    row('NOTEA', 0x82200000, 'Snickerdoodle gizmo hoists the crumplehorn'),                          # A only, unit 2
    row('NOTEC', 0x82300000, 'Unrelated thingamajig does other business entirely', mark='L'),        # not [C]: never folded
]
cards = qroutefold.fold_cards(rows, lambda n: os.path.splitext(os.path.basename(str(n)))[0], lambda a: UNIT_OF.get(a), lambda r: int(r['address'], 16),
                              lambda rs: (rs, 0), {1, 2, 3}, {'pg': {1, 2, 3}}, {'pg'})
check(not any('thingamajig' in c['text'] for c in cards), 'a non-[C] claim is not folded')
check(len([c for c in cards if c['kind'] == 'unit' and c['units'] == [1]]) == 2, 'unit 1 has one fold card per source note (A, B)')
check(any(c['kind'] == 'page' and c['pages'] == ['pg'] and c['units'] for c in cards), 'page cards carry the page and the member units of the note claims (no new kind)')
cards += [{'kind': 'doc', 'label': 'filler %d' % i, 'text': 'filler section number %s' % ('x' * (i % 7 + 1)), 'units': [], 'pages': [], 'ours': [], 'notes': []}
          for i in range(30)]                  # the stop rule drops a word found in over a quarter of the cards
rt = qroute.Router.from_cards(cards, {'pg': {1, 2, 3}}, {}, {1: {}, 2: {}, 3: {}}, {'pg'})


def top(ws, ex):
    return [u for u, _s in rt.route(ws, exclude_note=ex)['units']]


# A held out: its truth unit 1 is found by B's words, never by A's own
check(1 in top(['wumbleton', 'flapdoodle', 'mizzenmast'], 'NOTEA'), 'honest: unit 1 is found through the OTHER note B folded claim')
check(1 not in top(['zorblax', 'quibblefrost', 'flimflam'], 'NOTEA'), 'honest: unit 1 is NOT found through A own folded words (stripped)')
check(2 not in top(['snickerdoodle', 'crumplehorn', 'gizmo'], 'NOTEA'), 'honest: unit 2 (A only) is not found with A held out')
check(1 in top(['zorblax', 'quibblefrost', 'flimflam'], None), 'no exclusion: A own words find unit 1 (the leak row)')
rp = rt.route(['wumbleton', 'flapdoodle', 'mizzenmast'], exclude_note='NOTEA')
check(any(p == 'pg' for p, *_ in rp['pages_other']), 'the page prose fold routes to the page through B words')
print('%d failed' % len(fails))
sys.exit(1 if fails else 0)
