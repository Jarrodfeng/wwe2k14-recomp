"""The held-out check of q route (S111 QROUTE; docs\\research\\s111\\SYMROUTE.md "Held-out check"): leave one note out, on the real stores.

    py -I tools\\q\\qroute_check.py [--json] [--update-baseline]

For every lodged note whose claims sit in a render100 page: the query is the note's TITLE with every identifier removed (backticked text, the note's own name,
camelCase, all-caps words); the index is asked with every card that names that note removed; the truth is the units / pages of that note's own claims.
Rows: all five card kinds (title words and plain words = only words that also occur in the plain-language page prose), claims + docs only, and without
claims and docs; beside every page number the two baselines (the commonest page; the 3 commonest pages, always said). Gates: (1) the unit number for plain
words is not more than 3 points under qroute_baseline.json; (2) page hit@1 beats the commonest-page baseline; (3) shuffle twin: with the cards' unit keys
permuted the unit number falls under 5 %; (4) leak twin: with the exclusion off the unit number RISES; (5) the page membership of this check equals
qclaimview.page_units on three pages. Reads db\\claims, the stores and note titles only; it never opens out\\render100_sealed. Exit 1 when a gate fails.
"""
import collections
import json
import os
import random
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qroute  # noqa: E402

BASELINE = os.path.join(HERE, 'qroute_baseline.json')
MARGIN = 0.03
KEY = ('unit8', 'page1', 'page3', 'n')


def clean_title(title, stem):
    t = re.sub(r'`[^`]*`', ' ', title)
    out = []
    for tok in t.split():
        core = re.sub(r'^\W+|\W+$', '', tok)
        if not core or core == stem or core.upper() == stem.upper():
            continue
        if re.search(r'[a-z][A-Z]', core) or re.fullmatch(r'[A-Z][A-Z0-9_]+', core):
            continue
        out.append(tok)
    return ' '.join(out)


def load_notes(data):
    """-> [(stem, title, truth units, truth r100 pages)]"""
    import q
    import qclaimview
    import qfact
    unit_of = qclaimview.unit_index()
    pages_of = collections.defaultdict(set)
    for p, us in data['page_units'].items():
        if p in data['stored'] and p.startswith(qroute.R100):
            for u in us:
                pages_of[u].add(p)
    by = collections.defaultdict(list)
    for r in q.load_claims():
        by[str(r.get('note') or '')].append(r)
    out = []
    for note, rows in sorted(by.items()):
        stem = qclaimview._stem(note)
        us = {unit_of(a) for a in (qclaimview.addr_of(r) for r in rows) if a is not None} - {None}
        pg = set()
        for u in us:
            pg |= pages_of.get(u, set())
        if not pg:
            continue
        title = qfact._note_title(note)
        if title:
            out.append((stem, title, us, pg))
    return out


def run(router, queries, exclude=True):
    """queries: [(stem, words, truth units, truth pages)] -> counts {unit8, page1, page3, n} and the baselines"""
    res = {'unit8': 0, 'page1': 0, 'page3': 0, 'n': 0}
    truths = []
    for stem, ws, tu, tp in queries:
        r = router.route(ws, exclude_note=stem if exclude else None)
        res['n'] += 1
        top = {u for u, _s in r['units'][:qroute.TOP_UNITS]}
        res['unit8'] += bool(top & tu)
        pg = [p for p, *_ in r['pages_r100']]
        res['page1'] += bool(pg[:1]) and pg[0] in tp
        res['page3'] += bool(set(pg[:3]) & tp)
        truths.append(tp)
    cnt = collections.Counter(p for tp in truths for p in tp)
    best = [p for p, _c in sorted(cnt.items(), key=lambda kv: (-kv[1], kv[0]))]
    res['base1'] = sum(1 for tp in truths if best[:1] and best[0] in tp)
    res['base3'] = sum(1 for tp in truths if set(best[:3]) & tp)
    return res


def fmt(name, r):
    n = max(r['n'], 1)
    return '%-34s unit in top 8 %4d / %-4d (%4.1f%%)   page@1 %4d (baseline %4d)   page@3 %4d (baseline %4d)' % (
        name, r['unit8'], r['n'], 100.0 * r['unit8'] / n, r['page1'], r['base1'], r['page3'], r['base3'])


def main(argv):
    data = qroute.collect()
    notes = load_notes(data)
    cards = data['cards']
    ps = data['page_units']
    vocab = set()
    for c in cards:
        if c['kind'] == 'page':
            vocab.update(re.findall(r'[a-z]{3,}', c['text'].lower()))

    def queries(plain):
        out = []
        for stem, title, tu, tp in notes:
            ws = qroute.words(clean_title(title, stem))
            if plain:
                ws = [w for w in ws if w in vocab]
            if len(ws) >= 3:
                out.append((stem, ws, tu, tp))
        return out
    q_title, q_plain = queries(False), queries(True)
    if '--misses' in argv:                              # S111 ROUTEMISSES: the misses of the plain-words row as a work queue
        import qroute_misses
        out = argv[argv.index('--out') + 1] if '--out' in argv and argv.index('--out') + 1 < len(argv) else os.path.join(
            os.path.dirname(os.path.dirname(HERE)), 'out', 'harness', 'route_misses.tsv')
        return qroute_misses.main(qroute.Router.from_cards(cards, ps, data['usites'], data['uinfo'], data['stored']), data, q_plain, out)

    def router(kinds=None, shuffle=False):
        cs = [c for c in cards if kinds is None or c['kind'] in kinds]
        if shuffle:
            ids = sorted(data['uinfo'])                     # a random one-to-one relabelling of the unit keys: every card keeps its words and its unit count
            perm = dict(zip(ids, random.Random(1).sample(ids, len(ids))))
            cs = [dict(c, units=[perm.get(u, u) for u in c['units']]) for c in cs]
        return qroute.Router.from_cards(cs, ps, data['usites'], data['uinfo'], data['stored'])
    full = router()
    rows = collections.OrderedDict()
    rows['title_all'] = run(full, q_title)
    rows['plain_all'] = run(full, q_plain)
    rows['plain_claim_doc'] = run(router(('claim', 'doc')), q_plain)
    rows['plain_no_claim_doc'] = run(router(('unit', 'page', 'ours')), q_plain)
    rows['plain_page_ours'] = run(router(('page', 'ours')), q_plain)
    rows['plain_all_shuffled'] = run(router(shuffle=True), q_plain)
    rows['plain_all_leak'] = run(full, q_plain, exclude=False)
    print('qroute held-out check (leave one note out): %d notes with a render100 truth; %d with 3+ title words, %d with 3+ plain words' % (
        len(notes), len(q_title), len(q_plain)))
    labels = {'title_all': 'all five kinds, title words', 'plain_all': 'all five kinds, plain words', 'plain_claim_doc': 'claims + docs only, plain',
              'plain_no_claim_doc': 'unit + page + ours (no claim/doc)', 'plain_page_ours': 'page prose + ours only', 'plain_all_shuffled': 'twin: unit keys shuffled',
              'plain_all_leak': 'twin: exclusion off (leak)'}
    for k, r in rows.items():
        print(fmt(labels[k], r))
    gates = []
    base = json.load(open(BASELINE, encoding='utf-8')) if os.path.exists(BASELINE) else None
    pa = rows['plain_all']
    if base:
        b = base['plain_all']
        ok = pa['unit8'] / max(pa['n'], 1) >= b['unit8'] / max(b['n'], 1) - MARGIN
        gates.append(('1 unit rate not 3 points under baseline (%d / %d)' % (b['unit8'], b['n']), ok))
        if pa['unit8'] / max(pa['n'], 1) > b['unit8'] / max(b['n'], 1) + 0.01:
            print('(better than the baseline: --update-baseline raises it)')
    else:
        gates.append(('1 baseline file missing (run --update-baseline once)', False))
    gates.append(('2 page@1 %d beats the commonest-page baseline %d' % (pa['page1'], pa['base1']), pa['page1'] > pa['base1']))
    sh = rows['plain_all_shuffled']
    gates.append(('3 shuffle twin under 5%% (%.1f%%)' % (100.0 * sh['unit8'] / max(sh['n'], 1)), sh['unit8'] < 0.05 * sh['n']))
    gates.append(('4 leak twin rises (%d -> %d)' % (pa['unit8'], rows['plain_all_leak']['unit8']), rows['plain_all_leak']['unit8'] > pa['unit8']))
    import qclaimview
    import qread
    rc = qread.open_ro()
    ok5 = True
    try:
        for p in sorted(data['stored'])[:3]:
            ok5 = ok5 and qclaimview.page_units(rc, p) == qroute.page_membership(rc, [p])[p]
    finally:
        if rc is not None:
            rc.close()
    gates.append(('5 page membership equals qclaimview.page_units', ok5))
    bad = 0
    for g, ok in gates:
        print('gate %s: %s' % (g, 'PASS' if ok else 'FAIL'))
        bad += not ok
    if '--update-baseline' in argv:
        old = base['plain_all'] if base else None
        if old and pa['unit8'] / max(pa['n'], 1) < old['unit8'] / max(old['n'], 1):
            print('baseline NOT lowered (ratchet)')
        else:
            json.dump({k: {x: r[x] for x in KEY} for k, r in rows.items() if k in ('title_all', 'plain_all', 'plain_claim_doc')},
                      open(BASELINE, 'w', encoding='utf-8'), indent=1)
            print('baseline written: ' + BASELINE)
            bad -= 0 if base else 0
            if not base:
                bad = sum(1 for g, ok in gates if not ok and not g.startswith('1 '))
    if '--json' in argv:
        print(json.dumps(rows, indent=1))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
