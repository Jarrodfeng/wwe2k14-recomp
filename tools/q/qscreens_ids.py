r"""qscreens_ids (lane SCREENJOIN): which text ids each UNIT's code passes to the text lookup, for every unit (not only big ones), built once and cached.

The pass is qreadrole_extra.unit_extra's, over the whole index: an immediate that equals an id of the string tables (imms, op li / lis+ori) is read from its function's
listing and kept only when qreadrole_ids.passed_ids says it REACHES a text consumer. Two tiers per (unit, id):
  seen      the id reaches a call of a known consumer, or a `bctrl` at a site the seen db observed calling GetString (qreadrole_ids' own rule; not the sites the vcall
            index names GetString a target of: those are class-flow candidates, Lookups.consumers(static=False))
  slot24    NOT proved: the id reaches a `bctrl` whose target was loaded from a vtable slot +24 (`lwz rA,24(rB)` ... `mtctr rA`), the slot GetString has on the text manager. A
            site no run observed is missed by `seen`; slot +24 is also the slot of other classes, so this tier is an inference and the output marks it `?`
Result {unit id: {text id: [seen sites, slot24 sites]}}. The cache (out\harness\index\screens_ids.json) is keyed on the index, the units db, the seen db, the string-table
size and the four source files (qscreens_ids, qreadrole_ids, qreadrole_extra, qreadrole_cons); a changed input rebuilds it.
"""
import collections
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import qreadrole_extra as X  # noqa: E402
import qreadrole_ids as I  # noqa: E402

CACHE_NAME = 'screens_ids.json'
SLOT = 24
LOOK = 8        # instructions back from a bctrl where its mtctr is looked for
LOAD_BACK = 3   # instructions back from that mtctr where the `lwz rA,24(rB)` is looked for


def cache_path():
    import qnames
    return os.path.join(qnames.IDX, CACHE_NAME)


def _stamp(p):
    try:
        st = os.stat(p)
        return [int(st.st_mtime), st.st_size]
    except OSError:
        return None


def key_of(ntexts):
    """the inputs the table depends on"""
    import qcodestamp
    import qnames
    import qseen
    import qunits
    return {'index': _stamp(qnames.INDEX_DB), 'units': _stamp(qunits.UNITS_DB), 'seen': _stamp(qseen.SEEN_DB), 'texts': ntexts,
            'src': qcodestamp.stamp('qscreens_ids.py', 'qreadrole_ids.py', 'qreadrole_extra.py', 'qreadrole_cons.py')}      # qreadrole_cons: the consumer set (CONSUMERCLOSE)


def slot_sites(insns, slot=SLOT):
    """{address of a bctrl}: the call's target register was loaded by `lwz rA,slot(rB)` at most LOAD_BACK instructions before its `mtctr rA`, which sits at most LOOK before the call"""
    out = set()
    for k, ins in enumerate(insns):
        if ins.mn != 'bctrl':
            continue
        for m in range(max(0, k - LOOK), k):
            if insns[m].mn != 'mtctr':
                continue
            reg = (insns[m].ops or '').strip()
            for j in range(max(0, m - LOAD_BACK), m):
                o = [x.strip() for x in (insns[j].ops or '').split(',')]
                if insns[j].mn == 'lwz' and len(o) == 2 and o[0] == reg and o[1].startswith('%d(' % slot):
                    out.add(ins.addr)
    return out


Insn = collections.namedtuple('Insn', 'addr mn ops')


def passed_tiers(insns, cons, sites, texts):
    """-> (seen [(id, site)], slot24 [(id, site)]): the ids of `texts` one function passes, by tier (slot24 holds only what `seen` does not).
    (The mtctr -> nop workaround is removed: qreadrole_ids._reaches no longer stops at mtctr / mtlr, S111.)"""
    extra = slot_sites(insns)
    walk = insns
    seen = [(v, s) for v, s in I.passed_ids(walk, cons, sites, texts) if v in texts]
    inf = []
    if extra:
        have = set(seen)
        inf = [(v, s) for v, s in I.passed_ids(walk, cons, frozenset(sites) | extra, texts) if v in texts and (v, s) not in have]
    return seen, inf


def group_by_unit(passed_by_func, unit_of):
    """{unit: {id: [seen, slot24]}}: passed_by_func {func: (seen [(id, site)], slot24 [(id, site)])}, unit_of {func: unit}; a function in no unit is dropped"""
    out = collections.defaultdict(lambda: collections.defaultdict(lambda: [0, 0]))
    for f, (seen, inf) in passed_by_func.items():
        u = unit_of.get(f)
        if u is None:
            continue
        for v, _s in set(seen):
            out[u][v][0] += 1
        for v, _s in set(inf):
            out[u][v][1] += 1
    return {u: {i: list(c) for i, c in ids.items()} for u, ids in out.items()}


def build(ix, units, texts, lk, progress=None):
    """-> {unit: {id: [seen, slot24]}} from the real index, or None when no text consumer is known. ix / units = read-only connections, texts {id: str}, lk = qreadrole_extra.Lookups"""
    cons, sites = lk.consumers(static=False)      # S111 GLOBCLASS review: `seen` = observed sites only; a site the vcall index names (a candidate) is slot24's
    if not cons or len(cons) <= len(I.WRAPPERS) + 1:
        return None
    lo, hi = min(texts), max(texts)
    cand = {f for f, v in ix.execute("select func, value from imms where value between ? and ? and op in ('li','lis+ori')", (max(lo, X.MIN_TEXT_ID), hi)) if v in texts}
    passed = {}
    for n, f in enumerate(sorted(cand)):
        seen, inf = passed_tiers(lk.listing(f), cons, sites, texts)
        if seen or inf:
            passed[f] = (seen, inf)
        if progress and n % 2000 == 0:
            progress(n, len(cand))
    unit_of = dict(units.execute('select func, unit_id from units'))
    return group_by_unit(passed, unit_of)


def load(ix, units, texts, lk, rebuild=False, progress=None):
    """-> (table {unit: {id: [seen, slot24]}}, how 'cache' | 'built' | 'none')"""
    key = key_of(len(texts))
    p = cache_path()
    if not rebuild and os.path.exists(p):
        try:
            d = json.load(open(p, encoding='utf-8'))
            if d.get('key') == key:
                return {int(u): {int(i): n for i, n in ids.items()} for u, ids in d['ids'].items()}, 'cache'
        except (ValueError, OSError, KeyError):
            pass
    t = build(ix, units, texts, lk, progress)
    if t is None:
        return {}, 'none'
    try:
        with open(p + '.tmp', 'w', encoding='utf-8') as f:
            json.dump({'key': key, 'ids': {str(u): {str(i): n for i, n in ids.items()} for u, ids in t.items()}}, f)
        os.replace(p + '.tmp', p)
    except OSError:
        pass
    return t, 'built'
