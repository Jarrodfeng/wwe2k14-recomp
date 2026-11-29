r"""qflow_targets (S111 CONSRB lane B): who a call reaches and who receives a return, with the strength of each answer.

Strengths: 'exact' (the one target / the full set), 'superset' (a sound over-approximation: the real target is inside), 'lead' (candidates or
observations only: never part of a [C] verdict), None + a reason (a named cut). The table is docs\research\s111\CONSRB.md section 2:
    direct bl / tail b                      the A row's target                                                exact (no body: a cut)
    receiver = the tracked object           only when the walk saw the object's birth (qflow.Walk.born): the tables stored on it -> the
                                            words at the slot(s) (class_targets)                                 exact (one target) / superset;
                                            no birth, or no table reaches the slot: the next rows
    icall exact / narrow, how without L     vcall.s4.db icall_target (S110 CLASSFLOW)                           exact (n 1) / superset
    any other site with a slot offset       every function at that offset in a known table (+ the stored field values for an F site) + the
                                            icall candidates + the observed targets (seen.s1.db)              superset while <= fan, else a cut with the count
    icall status open / no icall row        -                                                                  cut
Receivers of a return (receivers()): the direct callers (index.db edges 'call'), the tail callers (their own receivers, walked by qflow), the
indirect sites whose icall_target names the function (exact without L, else superset), the sites at the function's slot / field offsets whose
status is not exact / narrow (the qx7.icall_callers rule: a site whose class set is known and does not hold the function is excluded; the rest
are a superset while <= fan, else a cut with the count), the observed callers (seen.s1.db) and, when the function's address is taken, the open
sites as a cut. Read only: the vcall / seen tables are opened read-only and never built here.
"""
import os
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

EXACT, SUPERSET, LEAD = 'exact', 'superset', 'lead'
RANK = {EXACT: 2, SUPERSET: 1, LEAD: 0}
SLOT_SHAPES = ('V_this', 'V_open', 'F')


def weaker(a, b):
    return a if RANK.get(a, 0) <= RANK.get(b, 0) else b


def _ro(path):
    if not path or not os.path.exists(path):
        return None
    try:
        return sqlite3.connect('file:%s?mode=ro' % path.replace('\\', '/'), uri=True)
    except sqlite3.Error:
        return None


class Targets:
    def __init__(self, index_con, vcall_con, seen_con=None, fan=24, wide=False, img=None, fst=None):
        self.index_con, self.vcall_con, self.seen_con, self.fan, self.wide = index_con, vcall_con, seen_con, fan, wide
        self._img, self._fst = img, fst
        self._R = None
        self._body = {}
        self._used = set()
        self._recv = {}
        self._derived = {}
        self._bases = {}
        self._open = None
        self.reads_result = lambda func, site: True      # qflow.walk: does func read r3 after the call at site (rows on r:SITE)
        self.flow_con = None      # the flow index (qflow.walk sets it from its Src): derived_struct reads the constructor chains there
        self._rr = {}             # site -> reads_result (a caller's own rows: the same for every returned function)
        self._open_rd = None      # the open sites that read r3 after the call (computed once)
        self._edges = {}          # S112 FLOWGAPS: func -> [(site, callee)] (call_edges)

    def image_words(self, value, limit=64):
        """S112 FLOWGAPS: -> the aligned addresses of the image's data holding the word `value` (at most `limit`; the planted image: its words)"""
        import struct
        import qx7
        if self._img is None:
            self._img = qx7.Img()
        data = getattr(self._img, 'data', None)
        if data is None:
            return sorted(a for a, w in getattr(self._img, 'w', {}).items() if w == value)[:limit]
        out, pat = [], struct.pack('>I', value)
        i = data.find(pat)
        while i >= 0 and len(out) < limit:
            if not i & 3:
                out.append(qx7.IMAGE_BASE + i)
            i = data.find(pat, i + 1)
        return out

    def call_edges(self, func):
        """S112 FLOWGAPS: -> [(site, callee)] the edges out of func (call / tail / cond) and its indirect sites' icall targets (the vcall index; none when
        it is absent), for the entry registers of a callee (qflow_entry)"""
        r = self._edges.get(func)
        if r is None:
            r = [(s, d) for s, d in self.index_con.execute('SELECT site, dst FROM edges WHERE src = ?', (func,)) if d]
            if self.vcall_con is not None:
                try:
                    r += [(s, t) for s, t in self.vcall_con.execute('SELECT i.site, t.target FROM icall i JOIN icall_target t ON t.site = i.site WHERE i.func = ?', (func,)) if t]
                except sqlite3.Error:
                    pass
            self._edges[func] = r
        return r

    @classmethod
    def open(cls, index_con, fan=24, wide=False):
        """the shared tables of this PC (read-only; a missing vcall / seen table = every indirect edge a cut / no observed callers)"""
        import qx7
        try:
            import qseen
            seen = _ro(qseen.SEEN_DB)
        except Exception:      # noqa: BLE001  (no observed-run index here)
            seen = None
        return cls(index_con, _ro(qx7.vdb_path()), seen, fan, wide)

    # ------------------------------------------------------------------ the class resolver
    def resolver(self):
        if self._R is None:
            import qx7
            img = self._img if self._img is not None else qx7.Img()
            fst = self._fst
            if fst is None:
                fst = [tuple(r) for r in self.vcall_con.execute('SELECT kind, key, value FROM fstore')] if self.vcall_con is not None else []
            self._R = qx7.Resolver(self.index_con, img, fst)
        return self._R

    def has_body(self, f):
        b = self._body.get(f)
        if b is None:
            r = self.index_con.execute('SELECT has_body FROM funcs WHERE addr = ?', (f,)).fetchone()
            b = self._body[f] = bool(r and r[0])
        return b

    def _vrows(self, vt):
        return self.flow_con.execute("SELECT func, site, atom, delta FROM ev WHERE kind = 'V' AND x1 = ?", (vt,)).fetchall()

    def bases(self, vt):
        """-> the tables a constructor of vt's class stores on the same object BEFORE vt (the base constructors it calls with this + e, the base stores
        it inlines), read off the flow index's V / A rows (no RTTI needed); a destructor's pattern (own table, then the base destructor) gives the same"""
        if self.flow_con is None:
            return set()
        memo = self._bases.get(vt)
        if memo is not None:
            return memo
        self._bases[vt] = set()
        out = set()
        todo, seen = [], set()
        for f, s, a, d in self._vrows(vt):
            for x in self.flow_con.execute("SELECT site, kind, delta, x1, x2, x3 FROM ev WHERE func = ? AND atom = ?", (f, a)):
                if x[1] == 'V' and x[2] == d and x[0] < s and x[3] != vt:
                    out.add(x[3])
                elif x[1] == 'A' and x[3] == 0 and (x[4] & 3) in (0, 1) and x[5] and x[0] < s:
                    todo.append((x[5], d - x[2], 0))
        while todo:
            c, o, lv = todo.pop()
            if (c, o) in seen or lv > 8 or len(seen) > 400:
                continue
            seen.add((c, o))
            for x in self.flow_con.execute("SELECT site, kind, delta, x1, x2, x3 FROM ev WHERE func = ? AND atom = 'a0'", (c,)):
                if x[1] == 'V' and x[2] == o:
                    out.add(x[3])
                elif x[1] == 'A' and x[3] == 0 and (x[4] & 3) in (0, 1) and x[5]:
                    todo.append((x[5], o - x[2], lv + 1))
        out.discard(vt)
        self._bases[vt] = out
        return out

    def derived_struct(self, vt):
        """-> vt and the tables of the classes derived from it as the constructor chains of the flow index show them (no RTTI needed): a function that
        stores vt on its own a0 + d is a constructor; its direct callers that pass X + e as r3 and store a table T2 on X + e + d AFTER the call make T2
        a derived table, and a caller that passes its own a0 on is a constructor in turn; a table stored on the same (atom, offset) after vt in one
        function is derived too (an inlined base) unless it is one of vt's bases (a destructor). None without the flow index"""
        if self.flow_con is None:
            return None
        memo = self._derived.get(vt)
        if memo is not None:
            return memo
        self._derived[vt] = {vt}
        out, todo = {vt}, [vt]
        while todo:
            t = todo.pop()
            bs = self.bases(t)
            ctors, seen = set(), set()
            for f, s, a, d in self._vrows(t):
                for t2, s2 in self.flow_con.execute("SELECT x1, site FROM ev WHERE func = ? AND atom = ? AND kind = 'V' AND delta = ?", (f, a, d)):
                    if s2 > s and t2 not in out and t2 not in bs:
                        out.add(t2)
                        todo.append(t2)
                if a == 'a0':
                    ctors.add((f, d))
            while ctors:
                f, d = ctors.pop()
                if (f, d) in seen or len(seen) > 2000:
                    continue
                seen.add((f, d))
                for src, site in self.index_con.execute("SELECT src, site FROM edges WHERE dst = ? AND kind IN ('call', 'tail')", (f,)):
                    for a, e in self.flow_con.execute("SELECT atom, delta FROM ev WHERE func = ? AND site = ? AND kind = 'A' AND x1 = 0", (src, site)):
                        for t2, s2 in self.flow_con.execute("SELECT x1, site FROM ev WHERE func = ? AND atom = ? AND kind = 'V' AND delta = ?", (src, a, e + d)):
                            if s2 > site and t2 not in out and t2 not in bs:
                                out.add(t2)
                                todo.append(t2)
                        if a == 'a0':
                            ctors.add((src, e + d))
        self._derived[vt] = out
        return out

    def class_set(self, vts):
        """-> the tables an object whose vptr stores were vts can carry at a virtual call, or None: the seen tables that are no other seen table's base
        (a base constructor's store is overwritten by the derived one) and every table derived from them (the constructor chains, and RTTI's
        rtti_base where the table has RTTI). NOT a sound closure, so the walk never narrows with it (FLOWWALK review, measured on tables with RTTI,
        counting the derived tables some code stores: derived_struct misses 15 of hclOperator's 34 (0x8211BB60) and all 586 of hkBaseObject's
        (0x8211B6FC); bases() reads a destructor's order, own table then the base's, as a constructor's, so a derived table can land in its own
        base's bases() and be dropped): class_targets takes the stored tables of an object whose birth the walk saw"""
        R = self.resolver()
        if not vts:
            return None
        top = {t for t in vts if not any(t in self.bases(u) for u in vts if u != t)}
        allv = set()
        for vt in top:
            s = self.derived_struct(vt)
            if s is None and vt not in R.cls_of_vt:
                return None
            allv |= s or {vt}
        rt = {v for v in allv if v in R.cls_of_vt}
        if rt:
            allv |= R.derived_vts(rt)
        return allv

    def class_targets(self, vts, off):
        """-> (targets, strength, n tables) for a call through slot +off (an int, or every candidate slot) of an object whose class is one of vts: the
        tables stored on it, its birth seen (qflow.Walk.born: no class but those, so no derived closure), or None (no table reaches the slot). A table
        whose word at +off is not a function (shorter than the slot) is no table that object has at that call"""
        R = self.resolver()
        if not vts:
            return None
        offs = [off] if isinstance(off, int) else list(off)
        t = set()
        for vt in vts:
            e = R.tables.get(vt)
            for o in offs:
                w = e[o // 4] if (e is not None and o // 4 < len(e)) else R.img.word(vt + o)
                if w in R.funcs:
                    t.add(w)
        if not t:
            return None
        self._used |= set(vts)
        return sorted(t), (EXACT if len(t) == 1 else SUPERSET), len(vts)

    def icall(self, site):
        if self.vcall_con is None:
            return None
        return self.vcall_con.execute('SELECT shape, off, status, n, recv FROM icall WHERE site = ?', (site,)).fetchone()

    def seen_targets(self, site):
        if self.seen_con is None:
            return []
        try:
            return [r[0] for r in self.seen_con.execute('SELECT target FROM seen WHERE site = ?', (site,))]
        except sqlite3.Error:
            return []

    def slot_set(self, shape, off, site):
        """every function at slot +off of a known table (+ the field values stored at +off for an F site), the icall candidates, the observed targets"""
        R = self.resolver()
        t = set(R.by_off.get(off, set()))
        if shape == 'F':
            t |= R.fptr.get(('field', off), set())
        if self.vcall_con is not None:
            t |= {r[0] for r in self.vcall_con.execute('SELECT target FROM icall_target WHERE site = ?', (site,))}
        t |= set(self.seen_targets(site))
        self._used.add(('offset', off))
        return t

    def callees(self, func, site, kind, direct, recv_vts=None, slot=None):
        """the targets of the call at site -> ([target, ...], strength, how) or ([], None, reason). kind: the A row's call kind (0 bl, 1 tail b,
        2 bctrl, 3 tail bctr); recv_vts / slot: the receiver's class set and the slot offset when r3 is the tracked object and the target was
        loaded from [[r3] + slot]"""
        if kind & 3 in (0, 1):
            if not direct:
                return [], None, 'a direct call with no target'
            if not self.has_body(direct):
                return [], None, 'call into a function with no body in the code index'
            return [direct], EXACT, 'direct'
        if recv_vts and slot is not None:
            r = self.class_targets(recv_vts, slot)
            if r:
                return r[0], r[1], 'class (%d table(s) seen, %d with the derived ones) slot +%d' % (len(recv_vts), r[2], slot)
        row = self.icall(site)
        if row is None:
            return [], None, 'indirect call with no icall row'
        shape, off, status, n, _recv = row
        if status == 'open':
            return [], None, 'indirect call: CTR not resolved (icall open)'
        if status in ('exact', 'narrow'):
            tl = [(r[0], r[1]) for r in self.vcall_con.execute('SELECT target, how FROM icall_target WHERE site = ?', (site,))]
            if tl and not any('L' in (h or '') for _t, h in tl):
                return sorted({t for t, _h in tl}), (EXACT if len(tl) == 1 and status == 'exact' else SUPERSET), 'icall %s (%s)' % (status, ','.join(sorted({h for _t, h in tl})))
        if shape in SLOT_SHAPES and off is not None:
            t = self.slot_set(shape, off, site)
            if not t:
                return [], None, 'indirect call at slot +%d: no known function at that offset' % off
            if len(t) > self.fan and not self.wide:
                return [], None, 'indirect call at slot +%d: %d candidate targets (over --fan %d; --wide walks them)' % (off, len(t), self.fan)
            return sorted(t), SUPERSET, 'every function at slot +%d (%d)' % (off, len(t))
        if status in ('exact', 'narrow', 'cand'):
            tl = sorted({r[0] for r in self.vcall_con.execute('SELECT target FROM icall_target WHERE site = ?', (site,))})
            return [], None, 'indirect call (%s %s, %d target(s) through an unchecked rule L / cand): not a sound set' % (shape, status, len(tl))
        return [], None, 'indirect call (%s, %s): no sound target set' % (shape, status)

    # ------------------------------------------------------------------ who receives a return
    def receivers(self, func):
        """who gets func's return value -> {'direct': [(caller, site)], 'tail': [caller], 'indirect': [(caller, site, strength, how, tail)],
        'observed': [(caller, site)] (site 0 = an observed tail call), 'cuts': [(site or None, reason)]}"""
        r = self._recv.get(func)
        if r is not None:
            return r
        out = {'direct': [], 'tail': [], 'indirect': [], 'observed': [], 'cuts': []}
        for src, site, kind in self.index_con.execute('SELECT src, site, kind FROM edges WHERE dst = ?', (func,)):
            if kind == 'call':
                out['direct'].append((src, site))
            else:
                out['tail'].append(src)
        out['direct'] = sorted(set(out['direct']))
        out['tail'] = sorted(set(out['tail']))
        listed = set()
        if self.vcall_con is not None:
            for site, caller, status, how, kind in self.vcall_con.execute(
                    'SELECT i.site, i.func, i.status, t.how, i.kind FROM icall_target t JOIN icall i ON i.site = t.site WHERE t.target = ? ORDER BY i.site', (func,)):
                st = EXACT if (status == 'exact' and 'L' not in (how or '')) else SUPERSET
                out['indirect'].append((caller, site, st, '%s %s' % (status, how), kind == 'tail'))
                if status in ('exact', 'narrow'):
                    listed.add(site)
            slots, fields = set(), set()
            for (at,) in self.index_con.execute("SELECT at FROM ptrs WHERE value = ? AND kind = 'func'", (func,)).fetchall():
                t = self.index_con.execute('SELECT start, len FROM tables WHERE start <= ? ORDER BY start DESC LIMIT 1', (at,)).fetchone()
                if t and at < t[0] + 4 * t[1]:
                    slots.add(at - t[0])
            for (k,) in self.vcall_con.execute("SELECT DISTINCT key FROM fstore WHERE kind = 'field' AND value = ?", (func,)):
                fields.add(k)
            have = {x[1] for x in out['indirect']}
            for off in sorted(slots | fields):
                allr = [(s, f, k) for s, f, k in self.vcall_con.execute(
                    "SELECT site, func, kind FROM icall WHERE off = ? AND shape IN ('V_this', 'V_open', 'F') AND status NOT IN ('exact', 'narrow')", (off,))
                    if s not in listed and s not in have]
                rows = [x for x in allr if x[2] == 'tail' or self._reads(x[1], x[0])]      # a caller that never reads r3 after the call takes no return
                if not rows:
                    continue
                if len(rows) > self.fan and not self.wide:
                    out['cuts'].append((None, 'returned by a slot / field function: %d indirect sites at +%d may call it and read the result (of %d; over --fan %d; '
                                        '--wide walks them)' % (len(rows), off, len(allr), self.fan)))
                else:
                    for s, f, k in rows:
                        out['indirect'].append((f, s, SUPERSET, 'any site at +%d' % off, k == 'tail'))
                        have.add(s)
            taken = bool(slots or fields or self.index_con.execute(
                "SELECT 1 FROM imms WHERE value = ? AND op IN ('lis+addi', 'lis+ori', 'lis+addi?', 'lis+ori?') LIMIT 1", (func,)).fetchone())
            if taken:
                if self._open is None:
                    self._open = [(s, f, k) for s, f, k in self.vcall_con.execute("SELECT site, func, kind FROM icall WHERE status = 'open'")]
                if self._open_rd is None:
                    self._open_rd = [x for x in self._open if x[2] == 'tail' or self._reads(x[1], x[0])]
                rd = self._open_rd
                if rd:
                    out['cuts'].append((None, 'its address is taken: %d indirect sites whose target is not resolved (icall open) may call it and read the result (of %d)'
                                        % (len(rd), len(self._open))))
        elif self.index_con.execute("SELECT 1 FROM ptrs WHERE value = ? AND kind = 'func' LIMIT 1", (func,)).fetchone():
            out['cuts'].append((None, 'no icall table here: its indirect callers are unknown'))
        if self.seen_con is not None:
            try:
                for f, site in self.seen_con.execute('SELECT func, site FROM seen WHERE target = ?', (func,)):
                    out['observed'].append((f, site))      # site 0: an observed tail call from f (its result is f's)
            except sqlite3.Error:
                pass
        self._recv[func] = out
        return out

    def _reads(self, func, site):
        r = self._rr.get(site)
        if r is None:
            r = self._rr[site] = bool(self.reads_result(func, site))
        return r

    def tables_used(self):
        """-> the count of tables the class / superset rows were drawn from (printed in the verdict line)"""
        n = sum(1 for x in self._used if not isinstance(x, tuple))
        if any(isinstance(x, tuple) for x in self._used):
            n = max(n, len(self.resolver().tables))
        return n
