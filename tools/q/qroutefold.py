r"""qroutefold (S111 READFOLD): the subject words of the lodged live [C] claims, folded into the unit and page-prose cards of the q route index.

The unit readings (read.s2.db) do not carry the claims their units were probed for, so the maps-only route rows (unit + page + ours) lagged far behind the claims
rows. This module gives every unit the words of the live [C] claims on its functions, and every stored page the words of the claims on its member units. No
model: the words are the claim's own text (content words, function / field names split at `_` and camelCase, game strings), the row's `name` / `key` /
`seam` / `ours` fields.

Every word keeps its source note: one card per (unit, note) and one per (page, note), the card's `notes` = that note's stem (plus the stems its text names).
So the held-out exclusion (qroute.Router.route `exclude_note`, qholdout `WWE_QROUTE_EXCLUDE`) drops a note's own folded words from every unit and page card
the same way it drops the note's own claim cards. No new card kind: the cards are kind `unit` (units=[u]) and kind `page` (pages=[page]).

Plant (env WWE_QROUTE_PLANT=fold_leak, selftest and the leak twin only): the fold cards carry no note, so nothing strips them.

    py -I tools\q\qroutefold_selftest.py [--plant]
"""
import collections
import os
import re

PLANT = os.environ.get('WWE_QROUTE_PLANT', '')
UNIT_WORDS = 60              # words of one (unit, note) card
PAGE_WORDS = 80              # words of one (page, note) card
RX_CAMEL = re.compile(r'([a-z0-9])([A-Z])')
RX_WORD = re.compile(r'[A-Za-z]{3,}')
SKIP = {'sub', 'the', 'and', 'for', 'with', 'from', 'this', 'that', 'are', 'not', 'its', 'but', 'has', 'was'}


def row_words(r):
    """the ordered, distinct subject words of one claim row"""
    text = ' '.join(str(r.get(k) or '') for k in ('claim', 'name', 'key', 'seam', 'ours'))
    text = RX_CAMEL.sub(r'\1 \2', text)
    out, seen = [], set()
    for w in RX_WORD.findall(text.replace('_', ' ')):
        w = w.lower()
        if w not in seen and w not in SKIP:
            seen.add(w)
            out.append(w)
    return out


def _top(seqs, cap):
    """the words of several rows: the `cap` most frequent (ties: first appearance), in order of first appearance"""
    cnt, first = collections.Counter(), {}
    for ws in seqs:
        for w in ws:
            cnt[w] += 1
            first.setdefault(w, len(first))
    keep = set(sorted(first, key=lambda w: (-cnt[w], first[w]))[:cap])
    return [w for w in sorted(first, key=first.get) if w in keep]


def fold_cards(rows, stem_of, unit_of, addr_of, live, known, page_units, stored, notes_in=None):
    """-> [card dicts]. rows: the claim rows of the maps (any order); live(rows) -> (rows kept, n struck) is qclaimview.live; known: the unit ids of the index;
    page_units {page: units}; stored: the pages with a stored explanation."""
    notes_in = notes_in or (lambda t: [])
    by_un = collections.defaultdict(lambda: collections.defaultdict(list))      # unit -> stem -> [word lists]
    kept = live([r for r in rows if str(r.get('mark') or '') == 'C'])[0]
    for r in kept:
        a = addr_of(r)
        u = unit_of(a) if a is not None else None
        if u is None or u not in known:
            continue
        ws = row_words(r)
        if ws:
            by_un[u][stem_of(r.get('note'))].append(ws)
    cards = []
    leak = PLANT == 'fold_leak'

    def notes(stem, text):
        return [] if leak else sorted({stem} | set(notes_in(text)))
    for u in sorted(by_un):
        for stem, seqs in sorted(by_un[u].items()):
            text = ' '.join(_top(seqs, UNIT_WORDS))
            cards.append({'kind': 'unit', 'label': 'unit %d fold (%s)' % (u, stem), 'text': text, 'units': [u], 'pages': [], 'ours': [], 'notes': notes(stem, text)})
    for sy in sorted(stored):
        per, uns = collections.defaultdict(list), collections.defaultdict(list)
        for u in sorted(page_units.get(sy, ())):
            for stem, seqs in by_un.get(u, {}).items():
                per[stem].extend(seqs)
                uns[stem].append(u)
        for stem, seqs in sorted(per.items()):
            text = ' '.join(_top(seqs, PAGE_WORDS))
            cards.append({'kind': 'page', 'label': 'page %s fold (%s)' % (sy, stem), 'file': sy, 'text': text, 'units': uns[stem], 'pages': [sy], 'ours': [],
                          'notes': notes(stem, text)})
    return cards
