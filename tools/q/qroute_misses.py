"""The work queue of the held-out check (S111 ROUTEMISSES): why did q route miss a note's truth unit?

    py -I tools\\q\\qroute_check.py --misses [--out FILE]        (default FILE out\\harness\\route_misses.tsv)

For every note of the leave-one-note-out check (plain words, all five card kinds) whose truth units are NOT in the route's top 8: one row per truth
unit (note, the unit, its best reading's confidence / model, the [C] claims on it, its page, its shape line, the top 3 units the route ranked
instead with scores and matched words) and a mechanical CAUSE, the first that fires for the unit, tested in this order:
  NO_PAGE        the unit is member of no stored render100 page                    fix: deep-read batch (a reading that names a page)
  WEAK_READING   no reading, or low / unknown confidence, or it shares no query word   fix: deep-read batch (q read pick --units @FILE)
  NO_CLAIM       no claim card on the unit outside the held-out note               fix: settle probe (a claim to route by)
  WORD_GAP       none of the unit's cards (outside the note) shares a query word the route kept   fix: reading vocabulary
  OUTRANKED      the unit's cards match, but louder cards win                      fix: card weighting
The note's cause is that of its best truth unit (the one the route ranks highest; none ranked: the first by unit id, a NO_PAGE unit last). Words match by their first 5
letters. Files: the TSV (rows per missed truth unit), FILE-stem + _weak_units.txt (the unit ids of WEAK_READING rows, `q read pick --units @FILE`).
Reads stores only; never writes a store.
"""
import collections
import os
import re

CAUSES = ('NO_PAGE', 'WEAK_READING', 'NO_CLAIM', 'WORD_GAP', 'OUTRANKED')
FIX = {'NO_PAGE': 'deep-read batch', 'WEAK_READING': 'deep-read batch', 'NO_CLAIM': 'settle probe', 'WORD_GAP': 'reading vocabulary',
       'OUTRANKED': 'card weighting'}
STRONG = ('medium', 'high')
COLS = ('note', 'note_cause', 'fix', 'unit', 'unit_cause', 'rank', 'confidence', 'model', 'claims', 'claims_outside', 'page', 'shape', 'above', 'query_words')


def stems5(words):
    return {w[:5] for w in words}


def text_words(text):
    return stems5(re.findall(r'[a-z]{3,}', (text or '').lower()))


def classify_unit(has_page, reading, reading_shares, outside_claims, cards_share):
    """-> the cause of one truth unit (see the module doc). reading: the best reading dict or None"""
    if not has_page:
        return 'NO_PAGE'
    if reading is None or (reading.get('confidence') or '') not in STRONG or not reading_shares:
        return 'WEAK_READING'
    if outside_claims == 0:
        return 'NO_CLAIM'
    if not cards_share:
        return 'WORD_GAP'
    return 'OUTRANKED'


class Facts:
    """what the analysis reads beside the router: best {unit: reading dict}, marks {unit: [(note stem, mark)]}, shape_of(unit) -> str"""

    def __init__(self, best, marks, shape_of=None):
        self.best, self.marks, self.shape_of = best, marks, shape_of or (lambda u: '')


def real_facts(data):
    import qclaimview
    import qread
    import qreadbest
    rc = qread.open_ro()
    best = {}
    if rc is not None:
        try:
            best = qreadbest.best_rows(rc)
        finally:
            rc.close()
    unit_of = qclaimview.unit_index()
    marks = collections.defaultdict(list)
    for r in qclaimview.all_rows():
        a = qclaimview.addr_of(r)
        u = unit_of(a) if a is not None else None
        if u is not None:
            marks[u].append((qclaimview._stem(r.get('note')), str(r.get('mark') or '?')))
    shaper = [None]
    lo_of = {u: i.get('lo') for u, i in data['uinfo'].items()}

    def shape_of(u):
        lo = lo_of.get(u)
        if lo is None:
            return 'shape: none (no address)'
        try:
            import qshape
            if shaper[0] is None:
                shaper[0] = qshape.Shaper(cached_only=True)
            return shaper[0].line(lo) or 'shape: none (no cached decomp)'
        except Exception as e:                                      # a store missing is a blank column, never a failed report
            return 'shape: none (%s)' % type(e).__name__
    return Facts(best, marks, shape_of)


def analyze(router, data, queries, facts, top=8):
    """queries [(stem, words, truth units, truth pages)] as qroute_check builds them -> [miss]: one dict per missed note
    {stem, cause, units: [row dict per truth unit], pages}"""
    import qholdout
    import qroute
    by_unit = collections.defaultdict(list)
    for c in data['cards']:
        for u in c['units']:
            by_unit[u].append(c)
    pages_of = collections.defaultdict(set)
    for p, us in data['page_units'].items():
        if p in data['stored'] and p.startswith(qroute.R100):
            for u in us:
                pages_of[u].add(p)
    out = []
    for stem, ws, tu, tp in queries:
        res = router.route(ws, exclude_note=stem)
        rank = {u: i for i, (u, _s) in enumerate(res['units'])}
        if {u for u, _s in res['units'][:top]} & tu:
            continue
        kept = stems5(res['words'])
        qw = stems5(ws)
        above = '; '.join('%d:%.1f:%s' % (u, s, ','.join(res['uwords'].get(u, [])[:4]) or '-') for u, s in res['units'][:3]) or 'nothing matched'
        rows = []
        for u in sorted(tu):
            rd = facts.best.get(u)
            rtext = ' '.join(str(rd.get(k) or '') for k in ('purpose', 'because', 'fun')) if rd else ''
            cards = [c for c in by_unit.get(u, []) if stem not in c['notes'] and not qholdout.any_note(c['notes'])]
            ms = facts.marks.get(u, [])
            outside = [m for s, m in ms if s != stem]
            pg = sorted(pages_of.get(u, ()))
            cause = classify_unit(bool(pg), rd, bool(text_words(rtext) & qw), sum(1 for c in cards if c['kind'] == 'claim'),
                                  any(text_words(c['text']) & kept for c in cards))
            rows.append({'unit': u, 'cause': cause, 'rank': rank.get(u), 'confidence': (rd or {}).get('confidence') or '-', 'model': (rd or {}).get('model') or '-',
                         'claims': ' '.join('%s %d' % kv for kv in sorted(collections.Counter(outside).items())) or '-', 'claims_outside': len(outside),
                         'page': ','.join(pg) or '-', 'shape': facts.shape_of(u), 'above': above})
        best = min(rows, key=lambda r: (r['rank'] is None, r['rank'] if r['rank'] is not None else 0, r['cause'] == 'NO_PAGE', r['unit']))
        out.append({'stem': stem, 'cause': best['cause'], 'units': rows, 'pages': sorted(tp), 'nwords': len(ws)})
    return out


def tsv_lines(misses):
    lines = ['\t'.join(COLS)]
    for m in misses:
        for r in m['units']:
            lines.append('\t'.join(str(x).replace('\t', ' ').replace('\n', ' ') for x in (
                m['stem'], m['cause'], FIX[m['cause']], r['unit'], r['cause'], '-' if r['rank'] is None else r['rank'], r['confidence'], r['model'], r['claims'],
                r['claims_outside'], r['page'], r['shape'], r['above'], m['nwords'])))
    return lines


def weak_units(misses):
    return sorted({r['unit'] for m in misses for r in m['units'] if r['cause'] == 'WEAK_READING'})


def summary(misses, n_notes):
    cnt = collections.Counter(m['cause'] for m in misses)
    out = ['route misses: %d of %d notes (%d truth units)' % (len(misses), n_notes, sum(len(m['units']) for m in misses))]
    for c in CAUSES:
        out.append('  %-13s %4d notes   fix: %s' % (c, cnt.get(c, 0), FIX[c]))
    per = collections.defaultdict(collections.Counter)
    for m in misses:
        for p in m['pages']:
            per[p][m['cause']] += 1
    out.append('per page (notes; a note counts on each of its pages):')
    for p, c in sorted(per.items(), key=lambda kv: (-sum(kv[1].values()), kv[0])):
        out.append('  %-34s %3d   %s' % (p, sum(c.values()), ' '.join('%s %d' % (k, c[k]) for k in CAUSES if c.get(k))))
    out.append('weak-reading units: %d (ids in the _weak_units.txt file)' % len(weak_units(misses)))
    return out


def write(misses, path):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(tsv_lines(misses)) + '\n')
    wp = os.path.splitext(path)[0] + '_weak_units.txt'
    with open(wp, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# WEAK_READING truth units of the route held-out misses: py tools\\q\\q.py read pick --units @%s --out DIR\n' % os.path.basename(wp))
        f.write('\n'.join(str(u) for u in weak_units(misses)) + '\n')
    return wp


def main(router, data, queries, out_path):
    misses = analyze(router, data, queries, real_facts(data))
    wp = write(misses, out_path)
    print('\n'.join(summary(misses, len(queries))))
    print('wrote %s and %s' % (out_path, wp))
    return 0
