r"""qrank (S112): one ranking for the free-text `--any` lookups the probe pack runs (q gates, q drops): a row scores the sum, over the
symptom's words it carries, of each word's rarity across all rows (idf = log((N + 1) / (df + 1))), so a word every row carries ("match",
"the", a system name) adds almost nothing and a rare one ("seat", "weapon", "rotation") decides. GATETEST (S112): "the brief pack (fact /
gates on the whole question) was too broad to help": a count of matched words ranked generic match-type rows above the answer.

    import qrank
    ranked = qrank.rank(rows, words, text_of, bonus=None)     # -> rows with a score > 0, best first (stable for ties)

Question kind served: the pack's first lookups for every symptom shape (only-in: q gates; not drawn: q drops).
"""
import math

STOP = {'the', 'and', 'for', 'with', 'that', 'this', 'from', 'are', 'was', 'its', 'isn', "isn't", 'there', 'when', 'what', 'which',
        'not', 'but', 'into', 'onto', 'our', 'has', 'have', 'does', 'did', 'how', 'why', 'where', 'who', 'all', 'any', 'one'}


def words_of(words):
    """the symptom's words worth scoring: lower case, 3+ letters, no stop words, each once"""
    return sorted({w.lower() for w in words if len(w) >= 3 and w.lower() not in STOP})


def rank(rows, words, text_of, bonus=None):
    """rows sorted by the summed rarity of the words they carry; rows that carry none are dropped. text_of(row) -> lower-case text;
    bonus(row, text) -> an extra score (e.g. the whole phrase present), optional."""
    ws = words_of(words)
    if not ws:
        return []
    texts = [text_of(r) for r in rows]
    n = len(rows)
    df = {w: sum(1 for t in texts if w in t) for w in ws}
    idf = {w: math.log((n + 1) / (df[w] + 1)) for w in ws}
    scored = []
    for i, (r, t) in enumerate(zip(rows, texts)):
        s = sum(idf[w] for w in ws if w in t)
        if s > 0 and bonus:
            s += bonus(r, t)
        if s > 0:
            scored.append((-s, i, r))
    scored.sort()
    return [r for _s, _i, r in scored]


def selftest():
    rows = [{'t': 'match type extreme rules generic'}] * 6 + [{'t': 'extreme rules seat table pick'}]
    got = rank(rows, ['the', 'extreme', 'rules', 'seat', 'table'], lambda r: r['t'])
    ok = got and got[0]['t'].startswith('extreme rules seat') and rank(rows, ['the', 'and'], lambda r: r['t']) == []
    print('qrank selftest: %s' % ('ok' if ok else 'FAIL'))
    return 0 if ok else 1


if __name__ == '__main__':
    import sys
    sys.exit(selftest() if '--selftest' in sys.argv else 2)
