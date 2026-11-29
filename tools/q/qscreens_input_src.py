r"""qscreens_input_src (lane SCREENINPUT): the readers of the real index behind `q screens --input` (qscreens_input.py), and the cache of the class table.

Reads: index.db (ptrs, tables, imms, edges, rtti_vtable / rtti_class), image.bin (the words of a table), units.s1.db (func -> unit), qdecomp (the decomp lines of a
constructor / move / draw, cached by qdecomp itself). The built table is cached in out\harness\index\screens_input.s1.json keyed on the index, the units db and the code of
the two modules (qcodestamp), so an edit of either rebuilds it.
"""
import collections
import json
import os
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import qscreens_input as I  # noqa: E402

CACHE_NAME = 'screens_input.s1.json'


class Real:
    """the readers of the index for qscreens_input.build (the same method names as the planted source of the selftest)"""

    def __init__(self):
        import qdecomp
        import qnames
        import qunits
        import qvtable
        self.qdecomp = qdecomp
        self.con = qnames.ro(qnames.INDEX_DB)
        self.con.row_factory = sqlite3.Row          # qdecomp reads its rows by column name
        self.units = qunits.open_units()
        self.img = qvtable.Img(os.path.join(qnames.IDX, 'image.bin'))
        self._tables = {s: n for s, n in self.con.execute('SELECT start, len FROM tables')}
        self._slots = collections.Counter(v for (v,) in self.con.execute("SELECT value FROM ptrs WHERE kind = 'func'"))
        self._lines, self._unit, self._writes = {}, {}, {}

    # ---- tables
    def is_table(self, a):
        return a in self._tables

    def holders(self, fn):
        out = []
        for (at,) in self.con.execute("SELECT at FROM ptrs WHERE value = ? AND kind = 'func' ORDER BY at", (fn,)):
            t = self.con.execute('SELECT start, len FROM tables WHERE start <= ? ORDER BY start DESC LIMIT 1', (at,)).fetchone()
            if t and at < t[0] + 4 * t[1]:
                out.append((t[0], (at - t[0]) // 4))
        return out

    def table_words(self, vt):
        n = min(self._tables.get(vt, 0), I.SLOT_CAP)
        out = []
        for i in range(n):
            w = self.img.word(vt + 4 * i)
            out.append(w if w is not None else 0)
        return out

    def stores_of(self, vt):
        return [f for (f,) in self.con.execute("SELECT DISTINCT func FROM imms WHERE value = ? AND op LIKE 'lis+%' ORDER BY func", (vt,))]

    def slot_count(self, f):
        return self._slots.get(f, 0)

    def rtti(self, vt):
        r = self.con.execute('SELECT c.name FROM rtti_vtable v JOIN rtti_class c ON c.td = v.td WHERE v.vt = ?', (vt,)).fetchone()
        return r[0] if r else None

    # ---- functions
    def _decomp(self, f):
        if f not in self._lines:
            try:
                r = self.qdecomp.decompile(self.con, f)
                self._lines[f] = r['lines']
                self._writes[f] = [w['addr'] for w in r['summary']['writes']]
            except self.qdecomp.DecompError:       # no body / not in the listing
                self._lines[f], self._writes[f] = None, []
        return self._lines[f]

    def lines(self, f):
        return self._decomp(f)

    def written_fields(self, f):
        self._decomp(f)
        return self._writes[f]

    def unit_of(self, f):
        if f not in self._unit:
            r = self.units.execute('SELECT unit_id FROM units WHERE func = ?', (f,)).fetchone()
            self._unit[f] = r[0] if r else None
        return self._unit[f]

    def callers_of(self, f):
        return {s for (s,) in self.con.execute("SELECT DISTINCT src FROM edges WHERE dst = ? AND kind IN ('call', 'tail')", (f,))}

    def callees_of(self, f):
        return {d for (d,) in self.con.execute("SELECT DISTINCT dst FROM edges WHERE src = ? AND kind IN ('call', 'tail')", (f,))}

    def layout_draws(self):
        """{F: [G]}: G calls the layout update; F is G itself or calls G (one call below)"""
        d = self.callers_of(I.LAYOUT)
        out = collections.defaultdict(list)
        for g in sorted(d):
            out[g].append(g)
        ds = sorted(d)
        for i in range(0, len(ds), 400):
            part = ds[i:i + 400]
            for s, t in self.con.execute("SELECT DISTINCT src, dst FROM edges WHERE kind IN ('call', 'tail') AND dst IN (%s)" % ','.join('?' * len(part)), part):
                if t not in out[s]:
                    out[s].append(t)
        return dict(out)


def key_of():
    import qcodestamp
    import qnames
    import qunits

    def st(p):
        try:
            s = os.stat(p)
            return [int(s.st_mtime), s.st_size]
        except OSError:
            return None
    return {'index': st(qnames.INDEX_DB), 'units': st(qunits.UNITS_DB), 'src': qcodestamp.stamp('qscreens_input.py', 'qscreens_input_src.py', 'qdecomp.py')}


def cache_path():
    import qnames
    return os.path.join(qnames.IDX, CACHE_NAME)


def load(rebuild=False):
    """the class table of the real index: the cache when its key matches, else built (a few minutes the first time: one decomp per constructor) and written"""
    key = key_of()
    p = cache_path()
    if not rebuild and os.path.exists(p):
        try:
            with open(p, encoding='utf-8') as f:
                d = json.load(f)
            if d.get('key') == key:
                return d['table']
        except (OSError, ValueError):
            pass
    table = json.loads(json.dumps(I.build(Real())))      # the cache's own shape (lists, string keys) whether read or built
    tmp = '%s.tmp%d' % (p, os.getpid())
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump({'key': key, 'table': table}, f)
    os.replace(tmp, p)
    return table
