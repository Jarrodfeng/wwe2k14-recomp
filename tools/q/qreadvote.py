r"""qreadvote (S111 PAGEVOTE): a mechanical page proposal for a read unit, and the slim sheet that carries it.

    py tools/q/q.py read pick --no-page --slim --vote --out DIR [--n N] [--skip N]
    py -I tools/q/qreadvote.py --measure [--sample N] [--prefix nopage_]        numbers on the real set (read-only, no files written)

Why: a sheet-labeller decides the page of a no-page unit from a ~700-line sheet (~30k tokens per 45 units). Most of those units are
called from units that already sit on one page, so the page is a vote, not a reading. The vote is the same one `q read coverage` takes
for an unmapped area (qreadcoverage.aggregate: the pages of the CALLER units, qreadcoverage.load_cache()['edges'] the unit -> unit call
edges, qreadcoverage.page_map the unit -> pages map); this module adds the callees, the weights and the reading-word check.

The vote of one unit:
  callers   the units that call it, each on the pages page_map gives it (a unit on no page casts no vote; one on two pages votes for both)
  callees   the units it calls, same
  strong    >= STRONG_SHARE of the PAGED caller units sit on one page, and at least MIN_PAGED_CALLERS of them are paged
  split     paged callers or callees exist but no page holds STRONG_SHARE of the paged callers
  none      no neighbour sits on a page
  weight    caller 1.0, callee CALLEE_WEIGHT: the order of pages in the `split:` list (callers only decide `strong`)
  word      the unit's best reading (purpose + because) holds a word of the page's own name (a word of >= 4 letters by its first 5 letters at a
            word start, a shorter one as a whole word; `render100` and digits are not words)
The line: `proposed: PAGE (callers 14/16 on page, callees 2/3 on page, reading word match yes)` or `proposed: none (split: a 6, b 5 ...)`.
It is a lead the labeller confirms or overrides with a reason (.claude/agents/sheet-labeller.md), never a stored answer.
WWE_QREADVOTE_PLANT=nocallers makes the vote ignore caller pages (the selftest's twin: it must fail the strong case).
"""
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

STRONG_SHARE = 0.80
MIN_PAGED_CALLERS = 2
CALLEE_WEIGHT = 0.5
LIST_IDS = 6                 # unit ids shown per page group on the neighbour lines
PLANT = os.environ.get('WWE_QREADVOTE_PLANT', '')


# ------------------------------------------------------------------------------------------------------------------ the vote
def neighbours(edges):
    """([(src, dst)] unit -> unit call edges) -> ({unit: callers}, {unit: callees}) as sets"""
    callers, callees = collections.defaultdict(set), collections.defaultdict(set)
    for s, t in edges:
        callers[t].add(s)
        callees[s].add(t)
    return callers, callees


def page_words(page):
    """the page's own words: its name split at `_`, without the render100 prefix and digits"""
    return [t for t in (page or '').lower().split('_') if t and t != 'render100' and not t.isdigit()]


def word_match(page, text):
    """True when `text` holds a word of the page's name (>= 4 letters: its first 5 letters at a word start; shorter: the whole word)"""
    low = (text or '').lower()
    for w in page_words(page):
        if len(w) >= 4:
            if re.search(r'(?<![a-z])' + re.escape(w[:5]), low):
                return True
        elif re.search(r'(?<![a-z])' + re.escape(w) + r'(?![a-z])', low):
            return True
    return False


def tally(units, by_unit):
    """-> (Counter page -> units on it, number of units on some page)"""
    cnt = collections.Counter()
    paged = 0
    for x in units:
        ps = by_unit.get(x)
        if ps:
            paged += 1
            for p in ps:
                cnt[p] += 1
    return cnt, paged


def vote(u, callers, callees, by_unit, text='', plant=None):
    """-> dict: strength 'strong'|'split'|'none', page (strong only), line (the `proposed:` text), and the counts.
    callers / callees: {unit: set of units}; by_unit: {unit: set of pages}; text: the unit's best reading (purpose + because)"""
    plant = PLANT if plant is None else plant
    cs = set() if plant == 'nocallers' else set(callers.get(u, ())) - {u}
    es = set(callees.get(u, ())) - {u}
    cc, cpaged = tally(cs, by_unit)
    ec, epaged = tally(es, by_unit)
    score = collections.Counter()
    for p, n in cc.items():
        score[p] += n
    for p, n in ec.items():
        score[p] += CALLEE_WEIGHT * n
    order = sorted(score, key=lambda p: (-score[p], -cc[p], p))
    r = {'callers': len(cs), 'callers_paged': cpaged, 'callees': len(es), 'callees_paged': epaged, 'page': None, 'strength': 'none',
         'word': False, 'callers_on': 0, 'callees_on': 0, 'order': order}
    if cpaged >= MIN_PAGED_CALLERS and cc:
        top = sorted(cc, key=lambda p: (-cc[p], -score[p], p))[0]
        if cc[top] / cpaged >= STRONG_SHARE:
            r.update(strength='strong', page=top, callers_on=cc[top], callees_on=ec.get(top, 0), word=word_match(top, text))
            r['line'] = 'proposed: %s (callers %d/%d on page, callees %d/%d on page, reading word match %s)' % (
                top, cc[top], cpaged, ec.get(top, 0), epaged, 'yes' if r['word'] else 'no')
            return r
    if order:
        r['strength'] = 'split'
        r['line'] = 'proposed: none (split: %s; paged callers %d of %d, paged callees %d of %d)' % (
            ', '.join('%s %s' % (p, ('%d' % score[p]) if score[p] == int(score[p]) else '%.1f' % score[p]) for p in order[:6]) + (' ...' if len(order) > 6 else ''),
            cpaged, len(cs), epaged, len(es))
    else:
        r['line'] = 'proposed: none (no caller or callee unit sits on a page; %d callers, %d callees)' % (len(cs), len(es))
    return r


def neighbour_line(tag, units, by_unit):
    """`callers 16 units: page_a 14 (1203 1210 ..), (no page) 2 (...)` -> text or None"""
    if not units:
        return None
    groups = collections.defaultdict(list)
    for x in sorted(units):
        ps = by_unit.get(x)
        groups[' + '.join(sorted(ps)) if ps else '(no page)'].append(x)
    parts = []
    for g, us in sorted(groups.items(), key=lambda kv: (kv[0] == '(no page)', -len(kv[1]), kv[0])):
        parts.append('%s %d (%s%s)' % (g, len(us), ' '.join(str(x) for x in us[:LIST_IDS]), ' ..' if len(us) > LIST_IDS else ''))
    return '%s %d units: %s' % (tag, len(units), '; '.join(parts))


# ------------------------------------------------------------------------------------------------------------------ the real maps
class Voter:
    """the page map, the stored best readings and the unit call edges, loaded once"""
    def __init__(self, by_unit, lat, edges):
        self.by_unit, self.lat = by_unit, lat
        self.callers, self.callees = neighbours(edges)

    @classmethod
    def real(cls, drop_units=()):
        import qread
        import qreadsys
        import qreadcoverage
        c = qread.open_ro()
        if c is None:
            raise qread.ReadError('q read pick --vote: no read store (nothing stored yet)')
        try:
            lat = qreadsys.latest_units(c)
            by_unit, _pu = qreadcoverage.page_map(c, '', lat)
        finally:
            c.close()
        for u in drop_units:
            by_unit.pop(u, None)
        return cls(by_unit, lat, qreadcoverage.load_cache()['edges'])

    def text_of(self, u):
        a = self.lat.get(u) or {}
        return '%s %s' % (a.get('purpose', ''), a.get('because', ''))

    def vote(self, u):
        return vote(u, self.callers, self.callees, self.by_unit, self.text_of(u))

    def lines(self, u, with_vote):
        out = [l for l in (neighbour_line('callers', self.callers.get(u, set()) - {u}, self.by_unit),
                           neighbour_line('callees', self.callees.get(u, set()) - {u}, self.by_unit)) if l]
        if with_vote:
            out.append(self.vote(u)['line'])
        return out


# ------------------------------------------------------------------------------------------------------------------ the slim sheet
FUNC_LINE = re.compile(r'[0-9A-F]{8} \d+B ')


def with_lines(text, extra):
    """the sheet text with the EXTRA lines (callers / callees / proposed) after its header, before the first function line"""
    ls = text.splitlines()
    i = next((k for k, ln in enumerate(ls) if FUNC_LINE.match(ln)), len(ls))
    return '\n'.join(ls[:i] + list(extra) + ls[i:]) + '\n'


def slim_text(text, extra):
    """the sheet text -> header + EXTRA lines + each function's header line and its strings; the field lines, call internals, indirect /
    observed / vtable / anchor lines, the footer and the DROPPED line are gone"""
    ls = text.splitlines()
    i = next((k for k, ln in enumerate(ls) if FUNC_LINE.match(ln)), len(ls))
    body = [ln for ln in ls[i:] if FUNC_LINE.match(ln) or ln.startswith(' str')]
    return '\n'.join(ls[:i] + list(extra) + body) + '\n'


# ------------------------------------------------------------------------------------------------------------------ measure
def measure(prefix='nopage_', sample=120):
    import qreadguard
    import qreadunits
    import qread
    import qsheet
    st = qreadguard.stored_batches([prefix])
    drop = {b['unit_id'] for blocks in st.values() for b in blocks}
    v = Voter.real(drop)
    c = qread.open_ro()
    try:
        # the no-page set of today plus the units the stored batches have since paged: every one had no page when it was picked
        sel = [u for u, _w in qreadunits.select(c, None, True)]
    finally:
        c.close()
    pool = sorted(set(sel) | drop)
    cnt = collections.Counter(v.vote(u)['strength'] for u in pool)
    strong80 = sum(1 for u in pool if v.vote(u)['strength'] == 'strong')
    print('units on no page when picked: %d (still on no page: %d; paged since by batches %s*: %d)' % (len(pool), len(sel), prefix, len(drop)))
    for k in ('strong', 'split', 'none'):
        print('  %-7s %5d  %4.1f %%' % (k, cnt[k], 100 * cnt[k] / max(1, len(pool))))
    wm = sum(1 for u in pool if v.vote(u)['strength'] == 'strong' and v.vote(u)['word'])
    print('  strong with a reading word match: %d of %d' % (wm, strong80))
    # agreement with the labellers of the stored batches (their LAST block per unit)
    mine = {}
    for (b, _w), blocks in sorted(st.items()):
        for bl in blocks:
            mine[bl['unit_id']] = (b, bl['system'])
    ag = collections.Counter()
    for u, (b, sysv) in sorted(mine.items()):
        r = v.vote(u)
        named = sysv not in ('', 'unknown', 'other') and not sysv.startswith('family_')
        key = r['strength'] + (' labeller named a page' if named else ' labeller unknown/other/new family')
        ag[key] += 1
        if r['strength'] == 'strong' and named:
            ag['strong: proposal == labeller page' if r['page'] == sysv else 'strong: proposal != labeller page'] += 1
        if r['strength'] == 'split' and named:
            ag['split: labeller page is the top of the list' if r['order'][:1] == [sysv] else
               'split: labeller page in the list, not on top' if sysv in r['order'] else 'split: labeller page not in the list'] += 1
    batches = sorted({b for b, _s in mine.values()})
    print('stored batches %s: %d units' % (', '.join(batches), len(mine)))
    for k in sorted(ag):
        print('  %-52s %4d' % (k, ag[k]))
    # sheet sizes
    ctx = qsheet.Ctx()
    ctx.hooks()
    step = max(1, len(pool) // sample)
    full = slimb = 0
    n = 0
    for u in pool[::step]:
        text, fl = qsheet.build(ctx, u, earlier=False)
        s = slim_text(text, v.lines(u, True))
        full += len(text.encode('utf-8'))
        slimb += len(s.encode('utf-8'))
        n += 1
    print('sheet size over %d units (every %dth of the set): full %d B (avg %d), slim+vote %d B (avg %d): %.1f %% of full' % (
        n, step, full, full // max(1, n), slimb, slimb // max(1, n), 100 * slimb / max(1, full)))
    return 0


def main(argv):
    if '--measure' in argv:
        def opt(flag, default):
            return argv[argv.index(flag) + 1] if flag in argv and argv.index(flag) + 1 < len(argv) else default
        return measure(opt('--prefix', 'nopage_'), int(opt('--sample', '120')))
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
