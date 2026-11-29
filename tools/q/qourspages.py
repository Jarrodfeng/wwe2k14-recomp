r"""qourspages (S111 lane SHEETPAGES, RENDER100 OURS100): the `pages:` line of a `q ours sheet`.

A labeller must answer `system:` with a stored render100_* page; most answered `unknown` because the sheet never said which page a function
of ours belongs near. The line is mechanical: every game address the sheet already shows (cites, pairs rows, feed rows, bridge cells) ->
the game function that holds it (index.db funcs: entry + size) -> its unit (units.s1.db) -> the render100_* pages whose unit list holds that unit.

A page's unit list = the units its bundle reached (read.s2.db system_unit: `q read system NAME --from ..` and `q read members` record them; a page stored
with none is flagged by store-system). Since S111 COVREPORT the page's own prose ("unit 14500") is no longer read: every render100_* page has its members.
The list is the bundle's, a LEAD, never a fact; the line says "(lead)".
Output: `pages: render100_a (3 addr), render100_b (1 addr)` (up to 3, most addresses first), `pages: none (no game address on the sheet)`,
or, with no address of its own, the callees' cited addresses one level down: `pages (via callee Foo): render100_a (2 addr)`.
WWE_QOURSSHEET_PLANT=bad_pages shifts every unit by one (the selftest's planted twin: a wrong unit -> page mapping).
"""
import bisect
import os
import re
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

OFF = object()          # sheet_text's default: no pages line (the old callers)
PREFIX = 'render100_'
MAX_PAGES = 3
_ADDR = re.compile(r'(?:sub_|0x)([0-9A-Fa-f]{8})\b')


def addrs_in(text):
    """the game addresses a piece of sheet text names, in order, once each"""
    out = []
    for m in _ADDR.finditer(text):
        a = int(m.group(1), 16)
        if a not in out:
            out.append(a)
    return out


class Pager:
    """units_of(addr) -> the unit ids the address belongs to (a function address: its unit; a data address: the units of the functions that load it);
    page_units {page: set of unit ids}. Build the real one with Pager.real()."""

    def __init__(self, units_of, page_units, plant=''):
        self.units_of = units_of
        self.page_units = {p: set(u) for p, u in page_units.items() if p.startswith(PREFIX)}
        self.plant = plant
        self.by_unit = {}
        for p, us in self.page_units.items():
            for u in us:
                self.by_unit.setdefault(u, set()).add(p)

    @classmethod
    def real(cls, plant=''):
        """the pager of the real stores (index.db, units.s1.db, read.s2.db) or None when one is missing"""
        import qnames
        import qread
        import qreadsys
        import qunits
        try:
            ix = qnames.ro(qnames.INDEX_DB)
            ix.row_factory = None
            un = qunits.open_units()
            rc = qread.open_ro()
        except Exception:
            return None
        if rc is None:
            return None
        rows = sorted(ix.execute('select addr,size from funcs'))
        starts = [a for a, _s in rows]
        sizes = [s or 4 for _a, s in rows]
        ids = dict(un.execute('select func,unit_id from units'))

        def units_of(a):
            i = bisect.bisect_right(starts, a) - 1
            if 0 <= i and a < starts[i] + max(sizes[i], 4):
                u = ids.get(starts[i])
                return {u} if u is not None else set()
            # a data address (a string, a table): the functions that load it (index.db imms, the rows `q addr` lists as code_refs)
            out = set()
            for (fa,) in ix.execute("select distinct func from imms where value = ? and op like 'lis+%' limit 200", (a,)):
                u = ids.get(fa)
                if u is not None:
                    out.add(u)
            return out
        pu = {}
        try:
            for sy, us in qreadsys.members(rc).items():
                pu.setdefault(sy, set()).update(us)
        finally:
            rc.close()
            un.close()
        return cls(units_of, pu, plant)

    def count(self, addrs):
        """{page: set of addresses that support it}"""
        out = {}
        for a in addrs:
            for u in self.units_of(a):
                if self.plant == 'bad_pages':
                    u += 1
                for p in self.by_unit.get(u, ()):
                    out.setdefault(p, set()).add(a)
        return out


def _top(cnt):
    return sorted(cnt.items(), key=lambda kv: (-len(kv[1]), kv[0]))[:MAX_PAGES]


def pages_line(pager, direct, via=None):
    """direct: the addresses on the sheet; via: {callee name: [addresses its own sites cite]} (used only when `direct` is empty)"""
    if pager is None:
        return 'pages: unavailable (no index / units / read store here)'
    if direct:
        top = _top(pager.count(direct))
        if not top:
            return 'pages: none of the %d sheet address(es) lies in a unit of a stored page' % len(direct)
        return 'pages (lead): ' + ', '.join('%s (%d addr)' % (p, len(a)) for p, a in top)
    per = {}
    for name, addrs in sorted((via or {}).items()):
        for p, a in pager.count(addrs).items():
            e = per.setdefault(p, [set(), []])
            e[0].update(a)
            e[1].append(name)
    if not per:
        return 'pages: none (no game address on the sheet)'
    top = sorted(per.items(), key=lambda kv: (-len(kv[1][0]), kv[0]))[:MAX_PAGES]
    return 'pages (lead): ' + ', '.join('%s (%d addr via callee %s)' % (p, len(a), ', '.join(sorted(set(n))[:3])) for p, (a, n) in top)
