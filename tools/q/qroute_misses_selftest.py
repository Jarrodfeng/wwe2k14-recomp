"""Selftest of qroute_misses (S111 ROUTEMISSES): one planted miss of each cause class on a fixture built with Router.from_cards."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qroute  # noqa: E402
import qroute_misses as M  # noqa: E402

PG = 'render100_a'


def main():
    fails = []

    def ck(name, ok, info=''):
        if not ok:
            fails.append(name)
            print('FAIL %s %s' % (name, info))
    ck('classify: no page', M.classify_unit(False, {'confidence': 'high'}, True, 1, True) == 'NO_PAGE')
    # units: 1 truth of the NO_PAGE note, 2 weak, 3 no claim, 4 word gap, 5 outranked; 9 is the loud winner of every query
    cards = []

    def add(kind, text, units, notes=()):
        cards.append(dict(kind=kind, text=text, units=units, pages=[], ours=[], notes=list(notes), label=text))
    for w in ('lantern', 'harbor', 'copper', 'velvet', 'marble'):
        add('claim', '%s %s %s' % (w, 'ridge', 'fog'), [9])
        add('claim', '%s mist' % w, [9])
    add('claim', 'ridge fog mist', [5], notes=['N5'])                       # the truth unit 5: matched by the held-out note only
    add('claim', 'ridge unrelated', [5])                                     # ... and a claim outside the note whose words are quieter
    add('claim', 'lantern cousin', [4], notes=['N4'])
    add('claim', 'zebra quokka', [4])                                        # WORD_GAP: its only outside card shares no query word
    add('claim', 'harbor tide', [3], notes=['N3'])                           # NO_CLAIM: the only claim is the note's own
    add('claim', 'copper kiln', [2], notes=['N2'])
    add('claim', 'marble quarry', [1], notes=['N1'])
    for u in range(11, 21):                                                  # ten louder units, each carrying every query word and the note's words
        add('claim', 'lantern harbor copper velvet marble ridge fog mist', [u])
    for i in range(80):                                                      # filler so no query word is in a quarter of the cards
        add('doc', 'filler%s' % ''.join(chr(97 + (i // 5 ** k) % 5) for k in range(3)) + ' words', [30])
    pages = {PG: {2, 3, 4, 5, 9}, 'render100_b': {9}}
    info = {u: {'lo': 0x82000000 + u * 16, 'hi': 0x82000000 + u * 16, 'purpose': '', 'conf': ''} for u in (1, 2, 3, 4, 5, 9, 30, *range(11, 21))}
    router = qroute.Router.from_cards(cards, pages, {}, info, stored={PG, 'render100_b'})
    data = {'cards': cards, 'page_units': pages, 'stored': {PG, 'render100_b'}, 'uinfo': info}
    strong = {'confidence': 'high', 'model': 'opus', 'purpose': 'ridge fog mist', 'because': '', 'fun': ''}
    best = {1: strong, 2: dict(strong, confidence='low'), 3: strong, 4: strong, 5: strong, 9: strong}
    best[4] = dict(strong, purpose='ridge fog harbor lantern')
    best[3] = dict(strong, purpose='harbor lantern copper')
    marks = {3: [('N3', 'C')], 4: [('N4', 'C'), ('Z', 'C')], 5: [('N5', 'C'), ('Q', 'L')], 2: [('N2', 'C'), ('Y', 'C')], 1: [('N1', 'C'), ('X', 'C')]}
    facts = M.Facts(best, marks, lambda u: 'shape: test %d' % u)
    q = ['lantern', 'harbor', 'copper', 'velvet', 'marble']
    queries = [('N1', q, {1}, {PG}), ('N2', q, {2}, {PG}), ('N3', q, {3}, {PG}), ('N4', q, {4}, {PG}), ('N5', q + ['ridge', 'fog'], {5}, {PG})]
    got = {m['stem']: m for m in M.analyze(router, data, queries, facts)}
    want = {'N1': 'NO_PAGE', 'N2': 'WEAK_READING', 'N3': 'NO_CLAIM', 'N4': 'WORD_GAP', 'N5': 'OUTRANKED'}
    for n, c in want.items():
        ck('planted %s -> %s' % (n, c), n in got and got[n]['cause'] == c, {k: v['cause'] for k, v in got.items()})
    ck('top 3 above is listed', all(m['units'][0]['above'].startswith('9:') for m in got.values()), [m['units'][0]['above'] for m in got.values()])
    ck('weak ids', M.weak_units(list(got.values())) == [2], M.weak_units(list(got.values())))
    ts = M.tsv_lines(list(got.values()))
    ck('tsv: header + a row per truth unit', len(ts) == 6 and ts[0].split('\t')[0] == 'note' and all(len(x.split('\t')) == len(M.COLS) for x in ts), ts)
    s = M.summary(list(got.values()), 5)
    ck('summary: one count per class and the page', all(any(c in x and ' 1 ' in x for x in s) for c in M.CAUSES) and any(PG in x for x in s), s)
    print('qroute_misses selftest: %s' % ('FAIL %d' % len(fails) if fails else 'ok'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
