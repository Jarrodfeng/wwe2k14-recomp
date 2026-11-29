r"""qflow (S111 CONSRB lane B): the walk over the flow index. A FACT (func, atom, d) means: in func, atom MAY hold OBJ + d.

    walk(src, targets, origins, ...) -> Result            origins: origins_ret(src, func) / origins_arg(func, k) / origins_global(src, addr)
    verdict(result, mode) -> [lines]                      why(result, site) -> [lines]

Per popped fact, the function's ev rows for that atom (docs\research\s111\CONSRB.md sections 1-2; the rows: tools\q\qflow_pass.py):
    R / W [atom + o]    a hit at OBJ + d + o (seen as +o); stride n: the lattice d + o + n*k; stride -1: cut 'indexed, index unknown'. An R of width 4
                        at a cell that holds the object (a self hold, below) gives (func, l:SITE, the held delta)
    A  atom + o, arg k  a direct callee gets (callee, a<k>, d + o) as an ENTRY: its returns of that entry go back to THIS call site only (call / return
                        matching: an entry is (callee, k, d + o) with its continuations), a tail call's to this function's own receivers. A stale
                        argument (call kind & 4: the register was not written since an earlier direct call) is one only when the callee has rows on
                        a<k>. An indirect call with r3 = the object and the target loaded from [[r3] + K] (every K loaded there: a target picked on two
                        paths has two): when the walk saw the object's BIRTH at that delta (Walk.born: every origin's value got a vptr store from its own
                        constructor chain, seed_class), the tables stored on it give the slot-K targets (qflow_targets.Targets.class_targets, no derived
                        closure), entered like a direct callee; resolved at the end of each round, so a table seen later still counts. No birth seen
                        (an --arg origin; a writer whose value has no vptr store): the icall / slot superset / cut rules, never a narrowing
    T  atom + o         a FREE fact (an origin, a load, a hold): every receiver (caller, site) gets (caller, r:SITE, d + o); an ENTRY's: its call sites
    C  phi = atom + o   (func, phi, d + o)
    H  into [K + G]     every reader of [G] (qflow_db.loads_of_global) gets (reader, l:SITE, d + o): an escape row 'held in [G]' (followed)
       into [s + K]     a stack slot whose address escaped: the callees given s + K' (K' <= K) read it back at a<k> + (K - K'); the escaped address
                        going on through a phi / store / return / indirect call is a cut
       into [b + x]     b tracked (the object itself): a self hold, followed (b a phi / a word loaded back: ALSO an escape cut, b may be another
                        object); b anything else (an argument, a loaded word, '?'): an escape cut. A read wider than the word / indexed over a cell
                        that holds the object: a cut (the pointer goes on inside a value the walk does not follow)
    V  table at [atom + o]   the object's vptr set at d + o grows
    U                   a cut 'consumed by <class>' ('cmp': no value leaves a compare: counted, not a cut)
    B  copy FROM atom + o    a read of size bytes at d + o (size -1: a cut); a block copy INTO the object (x1 = atom): a write
A (func, atom, entry) that collects more than MAX_DELTAS deltas collapses to the lattice d = r (mod g). A hit's mark is the weakest edge on its path.
Every cut is kept whole: (func, site, atom, reason, what was followed). The walk is bounded only by max_facts (a cut 'budget').
Lane C (FLOWCLASS, tools\q\qflow_class.py): a fact carries a MUST bit (Walk.must): one reached through a phi or loaded back from a cell MAY be another
object, so a store into [base + x] whose base has a may fact is an escape cut too (not only a self hold); a read of any width but the exact word over a
held cell (a byte / halfword copy loop, an 8-byte / vector load, a block copy) is a cut, and so is a block copy / another-width read of an escaped stack
slot; a receiver call on an object whose class was seen without its birth gets the stored tables' slot targets as LEAD edges beside its cut; a hold into
another object's field gives that class's readers as LEAD facts (qflow_class.typed_readers); a block copy FROM the object walks the destination as an
alias object (qflow_class.follow_copies); --value lists U rows as consumers (rw 'U').
FLOWCLASS review: the must bit is part of a fact's identity (a MAY fact at an entry and delta a MUST fact already took is walked again: Walk.may_again),
a return carries it to a continuation that joins later (ret_may), a hold whose base is tracked is kept so a LATER base fact (another delta, a may fact)
gets its self hold and the may-base check (rehold), a vptr store at a lattice offset / an index makes the class unknown at every offset on it (vt_lost:
no narrowing there; a call already narrowed gets the icall / slot rules too), and a vptr store is a write of its 4 bytes.
S112 FLOWGAPS (the shapes are in tools\q\qflow_walksound_gaps.py): a callee that reads a register past r10 at entry (r12, r30 ...: the call rows carry r3 ..
r10 only) is a cut at the call site of every function the walk has a fact in (Walk.entry_cuts, tools\q\qflow_entry.py; r13 is the thread's PCR, not an
object); in a --class walk (origin ('vptr', tables)) a read of the object's first word whose loaded table pointer is stored / passed / returned, or that
is not a plain word load, is a cut (tools\q\qflow_vptr.py: a copy of the class is no origin), and a data word of the image holding a table is a cut of
the class origin (qflow_class.origins_class). A hit prints [C] only on an exact path at an exact offset: a lattice / strided row is [L] (hit_letter).
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qflow_targets as qt  # noqa: E402

MAX_DELTAS = 8
MAX_FACTS = 200000
LEAD_HOPS = 1       # S111 FLOWCLASS: a LEAD fact (never part of a [C] verdict) is followed this many call / return hops from its lead edge
RANK = qt.RANK
EXACT, SUPERSET, LEAD = qt.EXACT, qt.SUPERSET, qt.LEAD


# ------------------------------------------------------------------ deltas: (v, 0) exact, (r, g) every value = r (mod g)
def dn(v, g=0):
    if g:
        return (v % g, g)
    v &= 0xFFFFFFFF
    return (v - (1 << 32) if v & 0x80000000 else v, 0)


def dadd(d, o):
    return dn(d[0] + o, d[1])


def dtext(d):
    if not d[1]:
        return '%+d' % d[0] if d[0] else '+0'
    return '+%d+%d*n' % (d[0], d[1])


def dmatch(d, width, stride, off, span):
    """does the access of `width` bytes at OBJ + d (+ stride*k) overlap [off, off + span)?"""
    g = math.gcd(d[1], abs(stride)) if (d[1] or stride) else 0
    w = max(width, 1)
    if not g:
        return d[0] < off + span and off < d[0] + w
    for x in range(off, off + span):
        if (x - d[0]) % g < w:
            return True
    return False


class Src:
    """the event rows: the flow index (con = qflow_db.open_db) or the pass run now (lazy: index_con + the listing), cached per function"""

    def __init__(self, con=None, index_con=None, rows_fn=None, insns_fn=None):
        self.con, self.index_con, self.rows_fn, self.insns_fn = con, index_con, rows_fn, insns_fn
        self._cache = {}
        self._ctx = None
        self._text = {}
        self._lines = {}
        self._null = {}
        self.entry_memo = {}      # S112 FLOWGAPS: func -> the registers past r10 it reads at entry (qflow_entry)

    def entry_regs(self, func):
        import qflow_entry
        return qflow_entry.entry_regs(self, func)

    def rows(self, func):
        r = self._cache.get(func)
        if r is None:
            if self.rows_fn is not None:
                rows = self.rows_fn(func)
            elif self.con is not None:
                rows = [tuple(x) for x in self.con.execute('SELECT site, kind, atom, delta, x1, x2, x3 FROM ev WHERE func = ? ORDER BY site', (func,))]
            else:
                rows = self._lazy(func)
            by, base = {}, {}
            for x in rows:
                by.setdefault(x[2], []).append(x)
                if x[1] in ('H', 'B') and isinstance(x[4], str):
                    base.setdefault(x[4], []).append(x)
            r = self._cache[func] = (by, base)
            if len(self._cache) > 20000:
                self._cache.clear()
                self._cache[func] = r
        return r

    def _lazy(self, func):
        import qflow_db
        import qx7
        f = self.index_con.execute('SELECT file FROM funcs WHERE addr = ? AND has_body = 1', (func,)).fetchone()
        if not f or not f[0]:
            return []
        if self._ctx is None:
            self._ctx = qflow_db._context(self.index_con)
        t = self._text.get(f[0])
        if t is None:
            if len(self._text) > 6:
                self._text.clear()
            with open(os.path.join(qx7.GEN, f[0]), encoding='utf-8', errors='replace') as fh:
                t = self._text[f[0]] = fh.read()
        return [x[1:] for x in qflow_db.scan_text(t, self._ctx, only=func)]

    def insns(self, func):
        """-> qx7._read_body's instruction list of func read off the listing (cached per file), or None"""
        import qx7
        if self.insns_fn is not None:
            return self.insns_fn(func)
        if self.index_con is None:
            return None
        f = self.index_con.execute('SELECT file, line FROM funcs WHERE addr = ? AND has_body = 1', (func,)).fetchone()
        if not f or not f[0]:
            return None
        t = self._lines.get(f[0])
        if t is None:
            if len(self._lines) > 6:
                self._lines.clear()
            try:
                with open(os.path.join(qx7.GEN, f[0]), encoding='utf-8', errors='replace') as fh:
                    t = self._lines[f[0]] = fh.read().split('\n')
            except OSError:
                return None
        near = [k for k in range(max(0, (f[1] or 1) - 3), min(len(t), (f[1] or 1) + 3))] if f[1] else []
        for i in near + list(range(len(t))):
            ln = t[i]
            m = qx7.DEF_RE.match(ln)
            if m and int(m.group(1), 16) == func:
                return qx7._read_body(t, i, func)[0]
        return None

    def null_return(self, func, atom, t_site):
        """is the return at t_site reached only on the EQUAL edge of `cmpwi / cmplwi crN,r3,0` (a U 'cmp' row of atom before it): a straight line from
        that edge to the blr, no write of r3, and EVERY instruction of the line, its first one too, has that one way in? Then r3 is 0 there, not the
        object (a getter's null path). FLOWWALK review: the first instruction was not checked, so a beq target that the non-null path also reaches
        (sub_82C30860: beq cr6 at +0xEC to the epilogue at +0x13C, which the beq at +0xFC and the fall-through from +0x138 reach with r3 = the object)
        read as a null return, and the object's return there was dropped"""
        cmps = [x[0] for x in self.by_atom(func, atom) if x[1] == 'U' and x[4] == 'cmp' and x[0] < t_site]
        if not cmps:
            return False
        ins = self.insns(func)
        if not ins:
            return False
        import qcomputed
        import qx7
        at = {x[0]: i for i, x in enumerate(ins)}
        ways = {}      # address -> the ways into it (a fall-through, each branch to it)
        for i, x in enumerate(ins):
            mn0 = x[1].rstrip('+-')
            tg, falls = qx7.branch_info(mn0, x[2], x[3])
            if falls and i + 1 < len(ins):
                ways[ins[i + 1][0]] = ways.get(ins[i + 1][0], 0) + 1
            if not qcomputed.is_call(mn0):
                for t in tg:
                    if t in at:
                        ways[t] = ways.get(t, 0) + 1
        for cs in cmps:
            i = at.get(cs)
            if i is None or i + 1 >= len(ins):
                continue
            mn, ops = ins[i][1].rstrip('.'), [o.strip() for o in ins[i][2].split(',')]
            if mn not in ('cmpwi', 'cmplwi') or len(ops) != 3 or ops[1] != 'r3' or ops[2] != '0':
                continue
            b = ins[i + 1]
            bmn, bops = b[1].rstrip('+-'), [o.strip() for o in b[2].split(',')]
            if not bops or bops[0] != ops[0] or bmn not in ('bne', 'beq'):
                continue
            j = i + 2 if bmn == 'bne' else at.get(int(bops[-1], 16) if bops[-1].startswith('0x') else -1)
            if j is None:
                continue
            while j < len(ins):
                a, m2, o2 = ins[j][0], ins[j][1].rstrip('.+-'), ins[j][2]
                if ways.get(a, 0) != 1:      # another way in (the non-null path): r3 may be the object here
                    break
                if a == t_site:
                    return m2 == 'blr'
                if m2.startswith('b') or (o2.split(',')[0].strip() == 'r3' and not m2.startswith(('st', 'cmp'))):
                    break
                j += 1
        return False

    def by_atom(self, func, atom):
        return self.rows(func)[0].get(atom, ())

    def has_atom(self, func, atom):
        """does func have a row on atom? One indexed probe of ev(func, atom) when the function's rows are not loaded (Targets.receivers asks it of
        thousands of callers: loading each one's rows cost most of a walk's time, S111 FLOWCLASS)"""
        r = self._cache.get(func)
        if r is not None or self.con is None:
            return bool(self.by_atom(func, atom))
        return self.con.execute('SELECT 1 FROM ev WHERE func = ? AND atom = ? LIMIT 1', (func, atom)).fetchone() is not None

    def by_base(self, func, atom):
        return self.rows(func)[1].get(atom, ())

    def reads_arg(self, func, k):
        return bool(self.rows(func)[0].get('a%d' % k))

    def loads_of_global(self, addr):
        import qflow_db
        if self.con is None:
            raise LookupError('the reverse lookup of a global needs the flow index')
        return qflow_db.loads_of_global(self.con, addr)

    def holds_into_global(self, addr):
        """-> [(func, site, value atom, value delta, how)]: the 4-byte stores of a pointer into [addr] (H rows at K / addr; through a phi base that
        carries the page, as loads_of_global follows loads) and [(func, site, how)] the other writes of the word (8-byte / indexed / block: the value
        is not modelled)"""
        import qflow_db
        if self.con is None:
            raise LookupError('the reverse lookup of a global needs the flow index')
        c = self.con
        holds = [(f, s, a, d, 'direct') for f, s, a, d in c.execute("SELECT func, site, atom, delta FROM ev WHERE kind = 'H' AND x1 = 'K' AND x2 = ?", (addr,))]
        other = []
        hs = {(f, s) for f, s, _a, _d, _h in holds}
        for f, s, d, w, st in c.execute("SELECT func, site, delta, x1, x2 FROM ev WHERE kind = 'W' AND atom = 'K' AND delta BETWEEN ? AND ?", (addr - 127, addr + 3)):
            if d + max(w, 1) > addr and d < addr + 4 and not (d == addr and w == 4 and not st):
                other.append((f, s, 'a %d-byte%s write over the word' % (w, ' indexed' if st else '')))
            elif d == addr and (f, s) not in hs and any(x[0] == s and x[1] == 'U' for ys in self.rows(f)[0].values() for x in ys):
                # FLOWWALK review: a stw of a value the pass names no atom for (a scaled / indexed form: a U row at the site, no H row) wrote [G] unseen
                other.append((f, s, 'a 4-byte store of a value the pass does not name (a U row at the site, no H row)'))
        for f, s, d, w in c.execute("SELECT func, site, x2, x3 FROM ev WHERE kind = 'B' AND x1 = 'K' AND x2 BETWEEN ? AND ?", (addr - 0x10000, addr + 3)):
            if w < 0 or d + w > addr:
                other.append((f, s, 'a block copy into the word'))
        bases = {}
        todo = [(f, p, d) for f, p, d in c.execute("SELECT func, x1, delta FROM ev WHERE kind = 'C' AND atom = 'K' AND delta BETWEEN ? AND ?",
                                                  (addr - qflow_db.PHI_REACH, addr + qflow_db.PHI_REACH))]
        while todo:
            f, phi, b = todo.pop()
            bs = bases.setdefault((f, phi), set())
            if b in bs or len(bs) > qflow_db.PHI_BASES:
                continue
            bs.add(b)
            by, base = self.rows(f)
            for x in by.get(phi, ()):
                if x[1] == 'C':
                    todo.append((f, x[4], (b + x[3]) & 0xFFFFFFFF))
            for x in base.get(phi, ()):
                if x[1] == 'H' and ((b + x[5]) & 0xFFFFFFFF) == addr:
                    holds.append((f, x[0], x[2], x[3], 'phi'))
        return sorted(set(holds)), sorted(set(other))


# ------------------------------------------------------------------ the result
class Result:
    def __init__(self):
        self.origin = ''
        self.origin_sites = 0
        self.hits = {}            # (func, site, rw, d) -> hit dict
        self.cuts = {}            # (func, site, reason) -> cut dict
        self.escapes = {}         # (func, site, where) -> escape dict
        self.facts = 0
        self.funcs = set()
        self.vts = {}             # OBJ delta -> {vtable}
        self.birth = []           # the writers / constructors the class came from
        self.budget_hit = False
        self.cmp = 0
        self.null_returns = 0     # returns on the equal edge of a null compare of the returned register (0, not the object)
        self.stale_skipped = 0
        self.parents = {}         # fact id -> (parent id, text, func, site)
        self.notes = []
        self.tables_used = 0
        self.gaddr = None
        self.origin_loads = []
        self.origin_writers = []
        self.born = set()         # the deltas at which every origin's birth was seen (seed_class): receiver calls there resolve through the class
        self.copies = 0           # block copies FROM the object walked as alias objects (qflow_class.follow_copies)
        self.leads = 0            # LEAD facts / edges (an unborn class's slot targets, typed-field readers)
        self.typed = 0            # holds into another object's field whose class readers were pushed as leads
        self.lead_cuts = 0        # cuts met on LEAD paths (counted only: a lead is never part of a [C] verdict)
        self.lead_capped = 0      # LEAD facts past LEAD_HOPS hops from their lead edge (not followed)
        self.entry_lattices = 0   # entries mapped onto a callee's entry lattice (Walk.entry_delta)
        self.vt_lat = set()       # FLOWCLASS review: lattices (r, g) a vptr store was seen on (a lattice fact / an indexed store): no class narrowing there


class Walk:
    def __init__(self, src, targets, max_facts=MAX_FACTS, depth=None, no_indirect=False, global_addr=None):
        self.src, self.t, self.max_facts, self.depth, self.no_indirect, self.gaddr = src, targets, max_facts, depth, no_indirect, global_addr
        self.res = Result()
        self.work = []
        self.vis = {}             # (func, atom, ent) -> {'ex': {delta: rank}, 'lat': delta or None}
        self.tracked = {}         # (func, atom) -> [(delta, ent, fid)]
        self.ents = {}            # entry (func, k, delta) -> {'conts': [...], 'rets': {delta: rank}}
        self.ret_seen = {}        # (func, delta) -> rank: free returns done
        self.reads = {}           # exact cell -> [(func, site, ent, rank, fid)]
        self.held = {}            # exact cell -> {delta: rank}
        self.pending = {}         # (func, base atom) -> [(site, x2, value delta, rank, fid, stride)]
        self.recv = []            # deferred receiver calls
        self.frames = set()
        self.globals_done = set()
        self.nid = 0
        self.born = set()         # walk() sets it from seed_class: the deltas whose class may narrow a receiver call
        self.wide = []            # reads wider than the word / indexed / on a lattice: (func, site, delta, width, stride, fid)
        self.global_l = set()     # (func, l:SITE) loaded from the origin's own word [G]: the object itself, not a word that may hold another
        self.must = {}            # fact id -> False when the fact MAY be another object (a phi, a loaded-back cell upstream): lane C's must bit
        self.copies = []          # (func, site, dest atom, dest delta, size, OBJ delta, rank, fid): block copies FROM the object (qflow_class.follow_copies)
        self.value = False        # --value: a U row is a consumer (a hit, rw 'U'), not a cut
        self.typed_done = set()   # (func, site) holds whose typed readers were pushed
        self.lead_base = {}       # LEAD fact id -> the hop count at its lead edge (LEAD_HOPS bounds a lead's walk; its cuts are counted, not listed)
        self.ent_ds = {}          # (callee, k) -> {'ex': entry deltas, 'lat': the entry lattice once more than MAX_DELTAS came}
        self.base_holds = {}      # FLOWCLASS review: (func, base atom) -> the holds into it resolved on the base facts of their time (rehold)
        self.vptr_tables = None   # S112 FLOWGAPS: a --class walk (origin ('vptr', tables)): a read of the table pointer that leaves is a cut (qflow_vptr)
        self.entry_done = set()   # S112 FLOWGAPS: (func, lead?) whose callees' entry registers were checked (entry_cuts)

    # ---------------------------------------------------------------- bookkeeping
    def fid(self, parent, text, func, site):
        self.nid += 1
        self.res.parents[self.nid] = (parent, text, func, site)
        return self.nid

    def cut(self, func, site, atom, reason, detail, parent):
        if parent in self.lead_base:      # a cut on a LEAD path: the lead edge already stands beside a cut / escape of its own
            self.res.lead_cuts += 1
            return
        k = (func, site, reason)
        if k not in self.res.cuts:
            self.res.cuts[k] = {'func': func, 'site': site, 'atom': atom, 'reason': reason, 'detail': detail, 'fid': parent}

    def escape(self, func, site, where, detail, parent, followed):
        k = (func, site, where)
        if k not in self.res.escapes:
            self.res.escapes[k] = {'func': func, 'site': site, 'where': where, 'detail': detail, 'fid': parent, 'followed': followed}

    def push(self, func, atom, d, ent, rank, parent, text, site=None, hops=0, may=False):
        key = (func, atom, ent)
        must = self.must.get(parent, True) and not may
        v = self.vis.get(key)
        if v is None:
            v = self.vis[key] = {'ex': {}, 'lat': None, 'may': set(), 'lmay': False}
        if v['lat'] is not None:
            lat = v['lat']
            if lat[1] and (d[1] % lat[1] == 0) and (d[0] - lat[0]) % lat[1] == 0:
                if not self.may_again(v, None, must):
                    return
                d = lat
            else:
                g = math.gcd(lat[1], d[1], abs(d[0] - lat[0]))
                d = dn(lat[0], g)
                v['lat'] = d
                v['lmay'] = False      # the wider lattice is a new fact: a may fact on it was not walked yet
        else:
            old = v['ex'].get(d)
            if old is not None and old >= rank and not self.may_again(v, d, must):
                return
            v['ex'][d] = max(rank, old or 0)
            if d[1] or len(v['ex']) > MAX_DELTAS:
                vals = list(v['ex'])
                g = 0
                for x in vals:
                    g = math.gcd(g, x[1])
                    g = math.gcd(g, abs(x[0] - vals[0][0]))
                d = dn(vals[0][0], g or 1)
                v['lat'] = d
        if not must:
            if v['lat'] is not None:
                v['lmay'] = True
            else:
                v['may'].add(d)
        if self.res.facts >= self.max_facts:
            if not self.res.budget_hit:
                self.res.budget_hit = True
                self.cut(func, site or func, atom, 'budget', 'the walk reached --max-facts %d facts' % self.max_facts, parent)
            return
        if rank == RANK[LEAD]:
            lb = self.lead_base.get(parent, hops)
            if hops - lb > LEAD_HOPS:
                self.res.lead_capped += 1
                return
        self.res.facts += 1
        f = self.fid(parent, text, func, site)
        self.must[f] = must
        if rank == RANK[LEAD]:
            self.res.leads += 1
            self.lead_base[f] = lb
        self.tracked.setdefault((func, atom), []).append((d, ent, f))
        self.work.append((func, atom, d, ent, rank, f, hops))
        if atom not in ('K',):
            self.rehold(func, atom, d, rank)
        if atom not in ('K',) and (func, atom) in self.pending:
            for p in self.pending.pop((func, atom)):
                self.self_hold(func, p[0], p[1], d, p[2], min(rank, p[3]), p[4], p[5])
                self.may_base(func, p[0], atom, p[1], p[2], p[4])
                self.base_holds.setdefault((func, atom), []).append(p)

    def may_again(self, v, d, must):
        """FLOWCLASS review: is a fact already walked at this (func, atom, entry) and delta (d None: on its lattice) walked again? Yes when the new one
        is a MAY fact and only a MUST one was walked: the must bit is part of what a fact says (its base holds are escapes, and what it passes on is may)"""
        return not must and (not v['lmay'] if d is None else d not in v['may'])

    def rehold(self, func, atom, d, rank):
        """FLOWCLASS review: a hold [atom + x2] resolved on the base facts of its time (Walk.hold) gets a LATER base fact of atom too: its self hold at
        the new cell and the may-base escape check (a base delta that came through another caller, a may fact walked again)"""
        for site, x2, vd, r2, fid, st in list(self.base_holds.get((func, atom), ())):
            self.self_hold(func, site, x2, d, vd, min(rank, r2), fid, st)
            self.may_base(func, site, atom, x2, vd, fid)

    # ---------------------------------------------------------------- the loop
    def run(self):
        while True:
            while self.work:
                self.step(*self.work.pop())
            if not self.resolve_receivers() and not self.typed_holds():
                break
        for (func, b), ps in self.pending.items():
            for site, x2, vd, rank, fid, _st in ps:
                where = '[%s%+d] in sub_%08X' % (b, x2, func) if b not in ('?',) else 'an address the pass cannot name'
                self.escape(func, site, where, 'OBJ%s stored into %s' % (dtext(vd), where), fid, False)
                self.cut(func, site, b, 'escape: stored into memory that is not the object (an argument, a loaded word, a phi)', 'OBJ%s -> %s' % (dtext(vd), where), fid)
        self.res.tables_used = self.t.tables_used()
        return self.res

    def typed_holds(self):
        """lane C: each pending hold into another object's field [b + x2] (b an argument / a loaded word / a call result the walk does not track): the
        4-byte readers of +x2 of b's class get the loaded word as LEAD facts (qflow_class.typed_readers); the hold stays pending (an escape row + cut).
        -> True when a fact was pushed (another round)"""
        import qflow_class
        n = self.res.facts
        for (func, b), ps in list(self.pending.items()):
            if b in ('?', 'K', 's'):
                continue
            for site, x2, vd, rank, fid, st in ps:
                if st or rank <= RANK[LEAD] or (func, site, vd) in self.typed_done:      # one lead generation: a lead's own holds give no leads
                    continue
                self.typed_done.add((func, site, vd))
                if qflow_class.typed_readers(self, func, b, x2, vd, rank, fid):
                    self.res.typed += 1
        return self.res.facts != n

    def entry_cuts(self, func, fid):
        """S112 FLOWGAPS (qflow_entry): the object is in a function the walk has a fact in, and a callee of it reads a register past r10 at entry (r12, r30,
        ...: this image's LTCG code reads what its caller left): the call rows carry r3 ... r10 only, so the walk would never enter it with the object in
        that register. A cut at the call site, for every direct / tail / cond edge and every indirect site whose icall targets name such a callee (an
        'open' indirect site names none: its cut is the walk's own when it is passed the object). r13 is the PCR, not an object (qflow_entry)"""
        key = (func, fid in self.lead_base)
        if key in self.entry_done:
            return
        self.entry_done.add(key)
        for site, callee in self.t.call_edges(func):
            regs = self.src.entry_regs(callee) if callee else None
            if regs:
                self.cut(func, site, 'e%d' % regs[0], 'a callee reads %s at entry, which the call rows do not carry: the object may be in it' % ', '.join('r%d' % n for n in regs),
                         'sub_%08X reads %s; sub_%08X holds OBJ in a register' % (callee, ', '.join('r%d' % n for n in regs), func), fid)

    def step(self, func, atom, d, ent, rank, fid, hops):
        self.entry_cuts(func, fid)
        self.res.funcs.add(func)
        src = self.src
        for x in src.by_atom(func, atom):
            site, kind, _a, delta, x1, x2, x3 = x
            d2 = dadd(d, delta)
            if kind in ('R', 'W'):
                self.hit(func, site, kind, d2, delta, x1, x2, x3, d, atom, rank, fid, ent)
            elif kind == 'A':
                self.arg(func, site, x1, x2, x3, d2, atom, delta, ent, rank, fid, hops)
            elif kind == 'T':
                if atom != 'K' and src.null_return(func, atom, site):
                    self.res.null_returns += 1
                    continue
                self.ret(func, site, d2, ent, rank, fid, hops)
            elif kind == 'H':
                self.hold(func, site, x1, x2, x3, d2, ent, rank, fid, hops)
            elif kind == 'C':
                self.push(func, x1, d2, ent, rank, fid, 'phi %s at sub_%08X+0x%X' % (x1, func, site - func), site, hops, may=True)
            elif kind == 'U':
                if self.value:
                    self.hit(func, site, 'U', d2, delta, 0, 0, 0, d, atom, rank, fid, ent, how='consumed by %s' % x1)
                elif x1 == 'cmp':
                    self.res.cmp += 1
                else:
                    self.cut(func, site, atom, 'consumed by an unmodelled instruction (%s)' % x1, 'OBJ%s in %s' % (dtext(d2), atom), fid)
            elif kind == 'V':
                self.hit(func, site, 'W', d2, delta, 4, x2, 0, d, atom, rank, fid, ent, how='vptr store of 0x%08X' % x1)      # review: the store writes +0..+3
                if not d2[1] and not x2:
                    s = self.res.vts.setdefault(d2[0], set())
                    if x1 not in s:
                        s.add(x1)
                        self.res.birth.append((func, site, d2[0], x1))
                else:      # FLOWCLASS review: a vptr store at a lattice offset (an entry / fact lattice) or an index: any offset on it may now hold x1
                    g = math.gcd(d2[1], abs(x2 or 0))
                    self.res.vt_lat.add(dn(d2[0], g))
            elif kind == 'B':
                if x3 is None or x3 < 0:
                    self.cut(func, site, atom, 'block copy FROM the object, size unknown', 'OBJ%s' % dtext(d2), fid)
                else:
                    self.hit(func, site, 'R', d2, delta, x3, 0, 0, d, atom, rank, fid, ent, how='block copy')
                    self.copies.append((func, site, x1, x2, x3, d2, rank, fid))
        for x in src.by_base(func, atom):
            site, kind, va, vd, x1, x2, x3 = x
            if kind == 'B':
                d2 = dadd(d, x2)
                if x3 is None or x3 < 0:
                    self.cut(func, site, atom, 'block copy INTO the object, size unknown', 'OBJ%s' % dtext(d2), fid)
                else:
                    self.hit(func, site, 'W', d2, x2, x3, 0, 0, d, atom, rank, fid, ent, how='block copy')

    # ---------------------------------------------------------------- the row kinds
    def hit(self, func, site, rw, d2, seen, width, stride, flags, d, atom, rank, fid, ent, how=''):
        if self.vptr_tables and rw == 'R' and not how:
            import qflow_vptr
            qflow_vptr.check(self, func, site, d2, width, stride, fid, atom)
        if stride is not None and stride < 0:
            self.cut(func, site, atom, 'indexed address, index unknown', '%s at OBJ%s + ?' % ('read' if rw == 'R' else 'write', dtext(d2)), fid)
        if flags and flags & 16:      # dcbz / dcbzl: the aligned block of `width` bytes that holds the address
            d2, width = dadd(d2, -(width - 1)), 2 * width - 1
        k = (func, site, rw, d2)
        h = self.res.hits.get(k)
        if h is None or RANK[h['mark']] < rank:
            self.res.hits[k] = {'func': func, 'site': site, 'rw': rw, 'd': d2, 'seen': seen, 'base': d, 'atom': atom, 'width': width,
                                'stride': stride or 0, 'mark': [m for m, r in RANK.items() if r == rank][0], 'fid': fid, 'how': how}
        if rw == 'R' and width == 4 and not stride and not d2[1]:
            self.reads.setdefault(d2[0], []).append((func, site, ent, rank, fid))
            for vd, r2 in list(self.held.get(d2[0], {}).items()):
                self.push(func, 'l:%X' % site, vd, ent, min(rank, r2), fid, 'loaded back from the cell OBJ%s that holds OBJ%s' % (dtext(d2), dtext(vd)), site, may=True)
        elif rw == 'R':      # lane C: a byte / halfword read too (a byte-copy loop moves the pointer), not only the wider ones
            self.wide.append((func, site, d2, width, stride or 0, fid))
            for cell in list(self.held):
                self.wide_cut(func, site, d2, width, stride or 0, cell, fid)

    def wide_cut(self, func, site, d2, width, stride, cell, fid):
        """FLOWWALK review: a read wider than the word (ld, a vector load, a block copy) / indexed / on a lattice over a cell that holds the object reads
        the pointer inside a value the walk does not follow: a cut. Lane C: a narrower read (lbz / lhz: a byte-copy loop) too"""
        if dmatch(d2, max(width or 1, 1), stride, cell, 4):      # one cut per site and kind (the cell is in the detail): never one per cell
            self.cut(func, site, 'held', 'a cell of the object that holds the object is read here inside a %s / indexed value' % ('narrower' if (width or 0) < 4 else 'wider'),
                     'the cell OBJ%+d; a %d-byte read at OBJ%s%s' % (cell, width, dtext(d2), ' stride %d' % stride if stride else ''), fid)

    def enter(self, callee, k, d2, cont, rank, fid, text, site, hops):
        if self.depth is not None and hops >= self.depth:
            self.cut(cont[0], site, 'a%d' % k, 'depth', 'OBJ%s -> sub_%08X (--depth %d reached)' % (dtext(d2), callee, self.depth), fid)
            return
        if not self.t.has_body(callee):      # FLOWWALK review: an indirect / class target with no body (an import in a table slot) is a cut, not a stop
            self.cut(cont[0], site, 'a%d' % k, 'call into a function with no body in the code index', 'OBJ%s as r%d to sub_%08X' % (dtext(d2), 3 + k, callee), fid)
            return
        d2 = self.entry_delta(callee, k, d2)
        E = (callee, k, d2)
        e = self.ents.get(E)
        if e is None:
            e = self.ents[E] = {'conts': [], 'rets': {}}
        if cont not in e['conts']:
            e['conts'].append(cont)
            for rd, rr in list(e['rets'].items()):
                self.deliver(cont, rd, min(rr, rank), fid, hops, self.ret_may(e, rd))
        self.push(callee, 'a%d' % k, d2, E, rank, fid, text, site, hops + 1)

    def ret_may(self, e, d2):
        """FLOWCLASS review: did the entry return d2 as a MAY fact (a continuation that joins after the return gets it as may, not its caller's bit)?"""
        return d2 in e.get('rmay', ())

    def entry_delta(self, callee, k, d2):
        """S111 FLOWCLASS: the lattice rule of facts applied to ENTRIES: a callee entered at argument k with more than MAX_DELTAS deltas (memcpy given
        OBJ + d for hundreds of d: case 4 spent most of its facts re-walking memcpy once per delta) is entered once on the lattice d = r (mod g) that holds
        them all (widened when a delta off it comes); its returns go back to every call site on the lattice: a superset, never a loss"""
        e = self.ent_ds.get((callee, k))
        if e is None:
            e = self.ent_ds[(callee, k)] = {'ex': set(), 'lat': None}
        if e['lat'] is None and not d2[1]:
            e['ex'].add(d2)
            if len(e['ex']) <= MAX_DELTAS:
                return d2
            vals = sorted(e['ex'])
            g = 0
            for x in vals:
                g = math.gcd(g, abs(x[0] - vals[0][0]))
            e['lat'] = dn(vals[0][0], g or 1)
        lat = e['lat'] if e['lat'] is not None else d2
        g = math.gcd(math.gcd(lat[1], d2[1]), abs(d2[0] - lat[0]))
        e['lat'] = dn(lat[0], g) if g else lat
        self.res.entry_lattices += 1
        return e['lat']

    def deliver(self, cont, rd, rank, fid, hops, may=False):
        f, site, ent, tail, crank = cont
        rank = min(rank, crank)
        if tail:
            self.ret(f, site, rd, ent, rank, fid, hops, may)
        else:
            self.push(f, 'r:%X' % site, rd, ent, rank, fid, 'returned to sub_%08X+0x%X' % (f, site - f), site, hops, may=may)

    def arg(self, func, site, k, ck, target, d2, atom, delta, ent, rank, fid, hops):
        stale = ck & 4
        kind = ck & 3
        tail = kind in (1, 3)
        cont = (func, site, ent, tail, rank)
        if kind in (0, 1):
            tg, st, how = self.t.callees(func, site, kind, target)
            if not tg:
                self.cut(func, site, atom, how, 'OBJ%s as r%d to sub_%08X' % (dtext(d2), 3 + k, target or 0), fid)
                return
            if stale and not self.src.reads_arg(target, k):
                self.res.stale_skipped += 1
                return
            self.enter(target, k, d2, cont, min(rank, RANK[st]), fid, '%s r%d = OBJ%s at sub_%08X+0x%X' % (
                'tail b' if tail else 'call', 3 + k, dtext(d2), func, site - func), site, hops)
            return
        if self.no_indirect:
            self.cut(func, site, atom, 'indirect call (--no-indirect)', 'OBJ%s as r%d' % (dtext(d2), 3 + k), fid)
            return
        if k == 0:
            ks = self.vptr_slot(func, site, atom, delta)
            if ks is not None and not d2[1]:
                self.recv.append({'func': func, 'site': site, 'd': d2, 'Ks': ks[0], 'conf': ks[1], 'cont': cont, 'rank': rank, 'fid': fid, 'hops': hops,
                                  'atom': atom, 'done': set(), 'fallback': None, 'stale': stale})
                if self.res.vts.get(d2[0]):
                    self.resolve_receivers()
                return
        self.indirect(func, site, k, d2, atom, cont, rank, fid, hops, stale)

    def indirect(self, func, site, k, d2, atom, cont, rank, fid, hops, stale, recv=None):
        tg, st, how = self.t.callees(func, site, cont[3] and 3 or 2, 0)
        if not tg:
            self.cut(func, site, atom, how, 'OBJ%s as r%d' % (dtext(d2), 3 + k), fid)
            return None
        for t in tg:
            if stale and not self.src.reads_arg(t, k):
                continue
            self.enter(t, k, d2, cont, min(rank, RANK[st]), fid, 'indirect call r%d = OBJ%s at sub_%08X+0x%X -> sub_%08X (%s)' % (
                3 + k, dtext(d2), func, site - func, t, how), site, hops)
        return tg

    def vptr_slot(self, func, site, atom, delta):
        """-> ([K, ...], confirmed) when the target of the call at site may have been loaded from [[atom + delta] + K] (the vptr of the r3 object), else
        None. The pass does not model mtctr, so every K loaded from that vptr before the site is a candidate (FLOWWALK review: sub_829B8C90 loads slot
        112 on one path and slot 108 on the other into one CTR at +0xB4; the last load in address order alone dropped slot 112); an icall row with a
        slot shape and offset names the one K (confirmed), or refutes the pattern when that K was not loaded"""
        ks = set()
        for x in self.src.by_atom(func, atom):
            if x[1] == 'R' and x[3] == delta and x[4] == 4 and not x[5] and x[0] < site:
                for y in self.src.by_atom(func, 'l:%X' % x[0]):
                    if y[1] == 'R' and y[4] == 4 and not y[5] and x[0] < y[0] < site:
                        ks.add(y[3])
        if not ks:
            return None
        row = self.t.icall(site)
        if row is not None and row[0] in ('V_this', 'V_open', 'V_exact', 'V_const', 'F') and row[1] is not None:
            return ([row[1]], True) if row[1] in ks else None
        return sorted(ks), False

    def resolve_receivers(self):
        """-> True when a deferred receiver call reached a new target (another round). A call whose object's class set is known goes to the slot
        targets of that set; the rest, once per call, to the icall / slot superset / cut rules"""
        more = False
        for c in self.recv:
            if c['d'][0] not in self.born or self.vt_lost(c['d'][0]):      # FLOWWALK review: a class from vptr stores without the birth is no sound narrowing
                continue
            vts = self.res.vts.get(c['d'][0])
            r = self.t.class_targets(vts, c['Ks']) if vts else None
            if r:
                tg, st, nv = r
                if not c['conf']:
                    st = SUPERSET
                for t in tg:
                    if t in c['done']:
                        continue
                    c['done'].add(t)
                    if c['stale'] and not self.src.reads_arg(t, 0):
                        continue
                    more = True
                    self.enter(t, 0, c['d'], c['cont'], min(c['rank'], RANK[st]), c['fid'], 'virtual call [[OBJ%s]+%s] at sub_%08X+0x%X -> sub_%08X (class: %d table(s) stored, birth seen)' % (
                        dtext(c['d']), '/'.join('%d' % k for k in c['Ks']), c['func'], c['site'] - c['func'], t, nv), c['site'], c['hops'])
                c['class'] = (tg, st)
        if more:
            return True
        for c in self.recv:
            if (c.get('class') and not self.vt_lost(c['d'][0])) or c['fallback'] is not None:      # review: narrowed before a lattice vptr store came
                continue
            n = self.res.facts
            tg = self.indirect(c['func'], c['site'], 0, c['d'], c['atom'], c['cont'], c['rank'], c['fid'], c['hops'], c['stale'])
            c['fallback'] = tg or []
            vts = self.res.vts.get(c['d'][0])
            if not tg and vts and c['rank'] > RANK[LEAD]:      # lane C: the class seen without its birth narrows only as a LEAD, beside the cut; one lead generation
                r = self.t.class_targets(vts, c['Ks'])
                for t in (r[0] if r else ()):
                    if c['stale'] and not self.src.reads_arg(t, 0):
                        continue
                    self.enter(t, 0, c['d'], c['cont'], RANK[LEAD], c['fid'], 'LEAD: virtual call [[OBJ%s]+%s] at sub_%08X+0x%X -> sub_%08X (class: %d table(s) stored, birth NOT seen)' % (
                        dtext(c['d']), '/'.join('%d' % k for k in c['Ks']), c['func'], c['site'] - c['func'], t, len(vts)), c['site'], c['hops'])
            if self.res.facts != n:
                more = True
        return more

    def frame_window_loads(self, func, site, lo, size):
        """the loads of func that may read the stack window a block copy at site filled (qflow_class.frame_loads; a method so a planted wrong walk can
        replace it)"""
        import qflow_class
        return qflow_class.frame_loads(self.src, func, site, lo, size)

    def vt_lost(self, d0):
        """FLOWCLASS review: was a vptr store seen on a lattice that holds the offset d0 (the class there may hold a table the exact stores did not show)?"""
        return any((d0 - r) % g == 0 for r, g in self.res.vt_lat)

    def ret(self, func, site, d2, ent, rank, fid, hops, may=False):
        may = may or not self.must.get(fid, True)      # FLOWCLASS review: a may return stays may for every receiver
        if ent is not None:
            e = self.ents[ent]
            old = e['rets'].get(d2)
            rm = e.setdefault('rmay', set())
            if old is not None and old >= rank and (not may or d2 in rm):
                return
            e['rets'][d2] = max(rank, old or 0)
            if may:
                rm.add(d2)
            if e.get('origin'):      # S111 FLOWCLASS: a slot function given the class object (a --class origin): its callers passed other objects too
                self.cut(func, site, 'r3', 'a slot function of the class returns OBJ: its virtual callers are not walked from a --class origin (its direct callers '
                         'pass their own objects)', 'sub_%08X returns OBJ%s' % (func, dtext(d2)), fid)
            for cont in list(e['conts']):
                self.deliver(cont, d2, rank, fid, hops, may)
            return
        key = (func, d2)
        old = self.ret_seen.get(key)
        if old is not None and old[0] >= rank and (not may or old[1]):
            return
        self.ret_seen[key] = (max(rank, old[0] if old else 0), may or bool(old and old[1]))
        if self.depth is not None and hops >= self.depth:
            self.cut(func, site, 'r3', 'returned onward (depth)', 'sub_%08X returns OBJ%s (--depth %d reached)' % (func, dtext(d2), self.depth), fid)
            return
        rc = self.t.receivers(func)
        for caller, s in rc['direct']:
            self.push(caller, 'r:%X' % s, d2, None, rank, fid, 'returned by sub_%08X to sub_%08X+0x%X' % (func, caller, s - caller), s, hops + 1, may=may)
        for caller in rc['tail']:
            self.ret(caller, caller, d2, None, rank, fid, hops + 1, may)
        for caller, s, st, how, tail in rc['indirect']:
            if self.no_indirect:
                self.cut(caller, s, 'r3', 'returned through an indirect call (--no-indirect)', 'sub_%08X returns OBJ%s' % (func, dtext(d2)), fid)
                continue
            if tail:      # an indirect tail call: the caller's result is ours
                self.ret(caller, s, d2, None, min(rank, RANK[st]), fid, hops + 1, may)
                continue
            self.push(caller, 'r:%X' % s, d2, None, min(rank, RANK[st]), fid, 'returned by sub_%08X through the indirect call at sub_%08X+0x%X (%s)' % (
                func, caller, s - caller, how), s, hops + 1, may=may)
        for caller, s in rc['observed']:
            if not s:
                self.res.notes.append('sub_%08X returns OBJ%s to sub_%08X by an observed tail call: its receivers walked' % (func, dtext(d2), caller))
                self.ret(caller, caller, d2, None, rank, fid, hops + 1, may)
                continue
            self.push(caller, 'r:%X' % s, d2, None, rank, fid, 'returned by sub_%08X to the observed caller sub_%08X+0x%X (seen in a run)' % (func, caller, s - caller), s,
                      hops + 1, may=may)
        for s, why in rc['cuts']:
            self.cut(func, site, 'r3', why, 'sub_%08X returns OBJ%s' % (func, dtext(d2)), fid)

    def hold(self, func, site, base, x2, stride, vd, ent, rank, fid, hops):
        if base == 'K':
            if stride:
                self.escape(func, site, 'a table of globals at 0x%08X + index' % (x2 & 0xFFFFFFFF), 'OBJ%s' % dtext(vd), fid, False)
                self.cut(func, site, 'K', 'escape: stored into a global table at an index', 'OBJ%s -> [0x%08X + %d*i]' % (dtext(vd), x2 & 0xFFFFFFFF, stride), fid)
                return
            g = x2 & 0xFFFFFFFF
            if g == self.gaddr:
                return
            self.escape(func, site, '[0x%08X]' % g, 'OBJ%s held in the global word 0x%08X (its readers followed)' % (dtext(vd), g), fid, True)
            self.global_readers(g, vd, rank, fid, func, site)
            return
        if base == 's':
            self.frame_hold(func, site, x2, vd, rank, fid, hops)
            return
        if base == '?':
            self.escape(func, site, 'an address the pass cannot name', 'OBJ%s' % dtext(vd), fid, False)
            self.cut(func, site, '?', 'escape: stored at an address the pass cannot name', 'OBJ%s' % dtext(vd), fid)
            return
        tr = self.tracked.get((func, base))
        if tr:
            for bd, _e, _f in list(tr):
                self.self_hold(func, site, x2, bd, vd, rank, fid, stride)
            self.may_base(func, site, base, x2, vd, fid)
            self.base_holds.setdefault((func, base), []).append((site, x2, vd, rank, fid, stride))      # review: later base facts too (rehold)
            return
        self.pending.setdefault((func, base), []).append((site, x2, vd, rank, fid, stride))

    def may_base(self, func, site, base, x2, vd, fid):
        """FLOWWALK review: a store into [base + x2] where base is a phi or a word loaded back (it holds the object on some paths, maybe another object
        on others): the self hold is followed, and the store into the other object's field is an escape the walk does not follow: a cut. A word loaded
        from the origin's own [G] is the object (the --global question's own value)"""
        may = (not base.startswith(('p:', 'l:'))) and any(not self.must.get(f, True) for _d, _e, f in self.tracked.get((func, base), ()))
        if base.startswith('p:') or (base.startswith('l:') and (func, base) not in self.global_l) or may:
            where = '[%s%+d] in sub_%08X' % (base, x2, func)
            self.escape(func, site, where, 'OBJ%s stored into %s (%s may hold another object)' % (dtext(vd), where, base), fid, False)
            self.cut(func, site, base, 'escape: stored through a %s that may hold another object' % (
                'phi' if base.startswith('p:') else 'loaded word' if base.startswith('l:') else 'base a phi fed upstream (a may fact: lane C must bit)'),
                     'OBJ%s -> %s' % (dtext(vd), where), fid)

    def self_hold(self, func, site, x2, bd, vd, rank, fid, stride):
        cell = dadd(bd, x2)
        if cell[1] or stride:
            self.cut(func, site, 'held', 'held in the object itself at an unknown offset', 'OBJ%s stored at OBJ%s' % (dtext(vd), dtext(cell)), fid)
            return
        hv = self.held.setdefault(cell[0], {})
        if hv.get(vd, -1) >= rank:
            return
        hv[vd] = rank
        for wf, ws, wd, ww, wst, wfid in list(self.wide):
            self.wide_cut(wf, ws, wd, ww, wst, cell[0], wfid)
        for f, s, ent, r2, rf in list(self.reads.get(cell[0], ())):
            self.push(f, 'l:%X' % s, vd, ent, min(rank, r2), fid, 'loaded back from the cell OBJ%s that holds OBJ%s (stored at sub_%08X+0x%X)' % (
                dtext(cell), dtext(vd), func, site - func), s, may=True)

    def global_readers(self, g, vd, rank, fid, func=None, site=None):
        key = (g, vd)
        if key in self.globals_done:
            return
        self.globals_done.add(key)
        try:
            rows = self.src.loads_of_global(g)
        except LookupError as ex:
            self.cut(func, site, 'K', 'held in [0x%08X]: %s' % (g, ex), 'OBJ%s' % dtext(vd), fid)
            return
        for f, s, how, w, stride in rows:
            if how in ('direct', 'phi') and w == 4:
                if g == self.gaddr:
                    self.global_l.add((f, 'l:%X' % s))
                self.push(f, 'l:%X' % s, vd, None, rank, fid, 'loaded from [0x%08X] at sub_%08X+0x%X (%s)' % (g, f, s - f, how), s, may=g != self.gaddr)
            elif how == 'phi loop':      # review: a word near [G] may hold another object (a may fact)
                self.push(f, 'l:%X' % s, vd, None, min(rank, RANK[SUPERSET]), fid, 'loaded near [0x%08X] through a loop-advanced pointer at sub_%08X+0x%X' % (g, f, s - f), s,
                          may=True)
            else:
                self.cut(f, s, 'K', 'the global is read %s (width %d): the pointer goes into a value the pass does not model' % (how, w), '[0x%08X] holds OBJ%s' % (g, dtext(vd)), fid)

    def frame_hold(self, func, site, slot, vd, rank, fid, hops):
        """OBJ + vd stored into the stack slot s + slot after the frame's address escaped: the callees given s + K' read it back"""
        key = (func, slot, vd)
        if key in self.frames:
            return
        self.frames.add(key)
        any_out = False
        for x in self.src.by_atom(func, 's'):
            s2, kind, _a, kk, x1, x2, x3 = x
            if kk > slot:
                continue
            if kind == 'A':
                if (x2 & 3) in (2, 3):
                    self.cut(func, s2, 's', 'the stack address of a slot holding the object goes to an indirect call', 'OBJ%s in s%+d, passed as s%+d' % (dtext(vd), slot, kk), fid)
                    continue
                any_out = True
                self.frame_enter(x3, x1, slot - kk, vd, rank, fid, func, s2, 0)
            elif kind in ('C', 'H', 'T', 'U'):
                self.cut(func, s2, 's', 'the stack address of a slot holding the object leaves through a %s row' % {'C': 'phi', 'H': 'store', 'T': 'return', 'U': 'use'}[kind],
                         'OBJ%s in s%+d, the address s%+d' % (dtext(vd), slot, kk), fid)
            elif kind == 'B' and (x3 is None or x3 < 0 or slot < kk + x3):      # lane C: a block copy of the frame over the slot moves the pointer
                self.cut(func, s2, 's', 'a block copy reads the stack slot that holds the object', 'OBJ%s in s%+d, copied from s%+d (%s bytes)' % (
                    dtext(vd), slot, kk, x3 if x3 is not None and x3 >= 0 else '?'), fid)
        if not any_out:
            self.res.notes.append('sub_%08X+0x%X: OBJ%s into an escaped stack slot s%+d that no call reads' % (func, site - func, dtext(vd), slot))

    def frame_enter(self, g, k, off, vd, rank, fid, cf, cs, depth):
        key = ('frame', g, k, off, vd)
        if key in self.frames or depth > 12:
            return
        self.frames.add(key)
        if not self.t.has_body(g):
            self.cut(cf, cs, 's', 'a stack slot holding the object is passed by address to sub_%08X: no body' % g, 'OBJ%s at a%d%+d' % (dtext(vd), k, off), fid)
            return
        for x in self.src.by_atom(g, 'a%d' % k):
            s2, kind, _a, dl, x1, x2, x3 = x
            if kind == 'R':
                if dl == off and x1 == 4 and not x2:      # review: a may fact (g's other callers pass other frames: the word is another object there)
                    self.push(g, 'l:%X' % s2, vd, None, rank, fid, 'read back through the stack address a%d%+d in sub_%08X+0x%X' % (k, off, g, s2 - g), s2, may=True)
                elif x2 and dl <= off:
                    self.cut(g, s2, 'a%d' % k, 'indexed read through a stack address that holds the object', 'OBJ%s at a%d%+d' % (dtext(vd), k, off), fid)
                elif dmatch((dl, 0), max(x1 or 1, 1), 0, off, 4):      # lane C: a narrower / wider read over the slot (a byte copy, ld, a vector load)
                    self.cut(g, s2, 'a%d' % k, 'a %d-byte read over a stack slot that holds the object' % (x1 or 0), 'OBJ%s at a%d%+d' % (dtext(vd), k, off), fid)
            elif kind == 'B' and (x3 is None or x3 < 0 or dl <= off < dl + x3 or off < dl < off + 4):
                self.cut(g, s2, 'a%d' % k, 'a block copy reads a stack slot that holds the object (through its address)', 'OBJ%s at a%d%+d' % (dtext(vd), k, off), fid)
            elif kind == 'A':
                if (x2 & 3) in (2, 3):
                    self.cut(g, s2, 'a%d' % k, 'a stack address holding the object goes to an indirect call', 'OBJ%s at a%d%+d' % (dtext(vd), k, off), fid)
                elif not (x2 & 4) or self.src.reads_arg(x3, x1):
                    self.frame_enter(x3, x1, off - dl, vd, rank, fid, g, s2, depth + 1)
            elif kind in ('C', 'H', 'T', 'U'):
                self.cut(g, s2, 'a%d' % k, 'a stack address holding the object leaves sub_%08X through a %s row' % (g, {'C': 'phi', 'H': 'store', 'T': 'return', 'U': 'use'}[kind]),
                         'OBJ%s at a%d%+d' % (dtext(vd), k, off), fid)


# ------------------------------------------------------------------ the origins
def origins_ret(func):
    return [('ret', func)]


def origins_arg(func, k):
    return [('fact', func, 'a%d' % k, 0)]


def origins_global(addr):
    return [('global', addr)]


def seed_class(w, func, atom=None, d0=0):
    """the class of what func returns (atom None) or of the object atom holds as OBJ + d0 in func, from the vptr stores on it and its constructor chain
    (r3 = the object passed to a direct call, 6 levels), through the factories that made it (atom r:SITE: what the callee at SITE returns).
    -> the deltas at which the BIRTH was seen: a vptr store from the start's own chain, on every return of a factory and (atom None) on every return of
    func (FLOWWALK review: Walk.born; a class without its birth does not narrow a receiver call)"""
    if atom is None:
        starts = [(func, x[2], -x[3]) for ys in w.src.rows(func)[0].values() for x in ys if x[1] == 'T']
    else:
        starts = [(func, atom, d0)]
    memo, born = {}, None
    for f, a, d in starts:
        b = _seed(w, f, a, d, 0, memo, set())
        born = b if born is None else born & b
    return born or set()


def _seed(w, f, a, d, lv, memo, active):
    key = (f, a, d)
    if key in memo:
        return memo[key]
    if key in active or lv > 6:
        return set()
    active.add(key)
    out = set()
    for y in w.src.by_atom(f, a):
        if y[1] == 'V' and y[5]:      # FLOWCLASS review: an indexed vptr store is no birth at d + delta (the index may be any): the class there is unknown
            w.res.vt_lat.add(dn(d + y[3], abs(y[5])))
        elif y[1] == 'V':
            out.add(d + y[3])
            s = w.res.vts.setdefault(d + y[3], set())
            if y[4] not in s:
                s.add(y[4])
                w.res.birth.append((f, y[0], d + y[3], y[4]))
        elif y[1] == 'A' and y[4] == 0 and (y[5] & 3) in (0, 1) and y[6]:
            out |= _seed(w, y[6], 'a0', d + y[3], lv + 1, memo, active)
    if a.startswith('r:'):      # made by the call at that site: what the callee returns is the object (born when every return of it is)
        for (c,) in w.t.index_con.execute("SELECT dst FROM edges WHERE src = ? AND site = ? AND kind = 'call'", (f, int(a[2:], 16))).fetchall():
            inter = None
            for ys in w.src.rows(c)[0].values():
                for t in ys:
                    if t[1] == 'T':
                        b = _seed(w, c, t[2], d - t[3], lv + 1, memo, active)
                        inter = b if inter is None else inter & b
            out |= inter or set()
    active.discard(key)
    memo[key] = out
    return out


def walk(src, targets, origins, depth=None, max_facts=MAX_FACTS, no_indirect=False, walk_cls=None, value=False, copies=True):
    """-> Result. origins: ('ret', func) the value func returns; ('fact', func, atom, d[, text]) atom holds OBJ + d in func; ('global', G) the object
    whose pointer the word [G] holds (its readers are the origin; its writers' stored values are walked too, which is where the class comes from).
    walk_cls: another Walk class (qflow_selftest's planted wrong walks); value: U rows are consumers; copies: walk block-copy destinations as aliases"""
    import qflow_class
    g = next((o[1] for o in origins if o[0] == 'global'), None)
    if getattr(targets, 'flow_con', None) is None:
        targets.flow_con = src.con
    targets.reads_result = lambda f, s: src.has_atom(f, 'r:%X' % s)
    w = (walk_cls or Walk)(src, targets, max_facts, depth, no_indirect, g)
    w.value = value
    w.res.gaddr = g
    born = None
    for o in origins:
        if o[0] == 'ret':
            b = seed_class(w, o[1])
            born = b if born is None else born & b
            rc = targets.receivers(o[1])
            w.res.origin_sites += len(rc['direct']) + len(rc['tail']) + len(rc['indirect']) + len(rc['observed'])
            w.ret(o[1], o[1], (0, 0), None, RANK[EXACT], 0, 0)
        elif o[0] == 'fact':
            born = set()      # the object exists before the origin: its birth is not in the walk
            w.res.origin_sites += 1
            ent = None
            if len(o) > 5 and o[5] == 'slot':      # this of a slot function: an entry with no call site (its returns are a cut, Walk.ret)
                ent = (o[1], int(o[2][1:]), (o[3], 0))
                w.ents.setdefault(ent, {'conts': [], 'rets': {}})['origin'] = True
            w.push(o[1], o[2], (o[3], 0), ent, RANK[EXACT], 0, o[4] if len(o) > 4 else 'origin: %s of sub_%08X' % (o[2], o[1]), o[1])
        elif o[0] == 'cut':      # FLOWCLASS review: ('cut', func, site, atom, reason, detail): a part of the origin the walk cannot start (a static object, ...)
            w.cut(o[1], o[2], o[3], o[4], o[5], 0)
        elif o[0] == 'vptr':      # S112 FLOWGAPS: ('vptr', tables): a --class walk (qflow_vptr: a copied / loaded table pointer is a cut)
            w.vptr_tables = o[1]
        elif o[0] == 'global':
            G = o[1]
            try:
                loads = src.loads_of_global(G)
                holds, other = src.holds_into_global(G)
            except LookupError as ex:
                w.cut(None, None, 'K', 'the global origin needs the flow index: %s' % ex, '[0x%08X]' % G, 0)
                continue
            w.res.origin_loads = loads
            w.res.origin_sites = len(loads)
            w.res.origin_writers = holds
            gb = None
            for f, s, a, dl, how in holds:
                b = seed_class(w, f, a, -dl)
                gb = b if gb is None else gb & b
                w.push(f, a, (-dl, 0), None, RANK[EXACT], 0, 'the value stored into [0x%08X] at sub_%08X+0x%X (%s): the object at its birth' % (G, f, s - f, how), s)
            gb = gb or set()
            born = gb if born is None else born & gb
            for f, s, why in other:
                w.cut(f, s, 'K', 'the global is written by %s: the stored value is not followed' % why, '[0x%08X]' % G, 0)
            w.global_readers(G, (0, 0), RANK[EXACT], 0)
    w.born = w.res.born = born or set()
    res = w.run()
    if copies and w.copies:
        qflow_class.follow_copies(w)
    return res


# ------------------------------------------------------------------ the verdict and the path
def wanted(h, off, span, rw=None):
    if rw is not None and h['rw'] != rw:
        return False
    if off is None:
        return True
    return dmatch(h['d'], h['width'], h['stride'], off, span or 1)


def hit_letter(h):
    """S112 FLOWGAPS: 'C' only for an exact path to an exact offset; a row on a lattice / a stride (an index the walk does not know) is 'L' whatever its path"""
    return 'C' if h['mark'] == EXACT and not h['stride'] and not h['d'][1] else 'L'


def verdict(result, mode, off=None, span=0, rw=None):
    hits = [h for h in result.hits.values() if wanted(h, off, span, rw)]
    n_c = sum(1 for h in hits if hit_letter(h) == 'C')
    n_l = len(hits) - n_c
    cuts = list(result.cuts.values())
    what = ('of +%d' % off + ('..+%d' % (off + span - 1) if span and span > 1 else '')) if off is not None else 'through the object'
    if rw:
        what = '(%s only) %s' % ({'R': 'reads', 'W': 'writes', 'U': 'consumers'}[rw], what)
    tables = 'the class / slot rows drew on %d tables' % result.tables_used if result.tables_used else 'no table was needed'
    out = []
    if not result.origin_sites and not cuts and mode in ('field', 'class'):      # FLOWCLASS review: an empty origin is no [C] answer about anything
        out.append('verdict: NO ORIGIN: the %s origin matched no load / object (0 origin sites): nothing was walked, so nothing is claimed' % mode)
    elif not hits and not cuts:
        out.append('verdict: NO READER %s [C]: 0 hits; 0 cuts; every hop exact or a sound superset (%s; a table built at run time is outside them)' % (what, tables))
    elif not cuts:
        out.append('verdict: %d hit(s) %s: %d [C] (exact paths, exact offsets), %d [L] (through a superset hop, or an indexed row); 0 cuts (%s)' % (len(hits), what, n_c, n_l, tables))
    else:
        out.append('verdict: NOT PROVEN: %d cut(s) (every one is printed below); %d hit(s) %s: %d [C] exact paths, %d [L] through a superset hop or indexed' % (
            len(cuts), len(hits), what, n_c, n_l))
    n_idx = sum(1 for h in hits if h['stride'] or h['d'][1])
    if n_idx and off is not None:
        out.append('  of them %d at exactly that offset, %d indexed rows (a stride or a loop lattice, the index unbounded) whose lattice reaches it' % (len(hits) - n_idx, n_idx))
    if mode == 'global':
        esc = [e for e in result.escapes.values()]
        if not esc and not cuts:
            out.append('escape: NONE [C]: the pointer stays in locals, the calls it is passed to and [0x%08X]' % (result.gaddr or 0))
        else:
            out.append('escape: %d row(s) (%d followed, %d not)%s' % (len(esc), sum(1 for e in esc if e['followed']), sum(1 for e in esc if not e['followed']),
                                                                  '' if not cuts else '; NOT PROVEN while the %d cut(s) stand' % len(cuts)))
            for e in sorted(esc, key=lambda e: (e['func'] or 0, e['site'] or 0)):
                out.append('    sub_%08X+0x%X  %s%s' % (e['func'], e['site'] - e['func'], e['detail'], '' if e['followed'] else '  (not followed)'))
    lane_c = []
    if result.copies:
        lane_c.append('%d block cop(ies) FROM the object walked as alias objects' % result.copies)
    if result.leads:
        lane_c.append('%d LEAD fact(s) (an unborn class\'s slot targets, typed-field readers: never [C]; followed %d hops from the lead edge, %d past it '
                      'not followed, %d cut(s) on lead paths counted only)' % (result.leads, LEAD_HOPS, result.lead_capped, result.lead_cuts))
    if lane_c:
        out.append('lane C: ' + '; '.join(lane_c))
    if result.vts:
        born = sorted(getattr(result, 'born', ()) or ())
        out.append('class: %s from %d vptr store(s); %s' % (
            '; '.join('OBJ%+d {%s}' % (d, ', '.join('0x%08X' % v for v in sorted(vs))) for d, vs in sorted(result.vts.items())), len(result.birth),
            'birth seen at %s (receiver calls there resolve through the stored tables)' % ', '.join('OBJ%+d' % d for d in born) if born else
            'birth not seen: receiver calls fall to the icall / slot rules'))
    else:
        out.append('class: no vptr store on the object was seen (birth not seen): receiver calls fall to the icall / slot rules')
    return out


def why(result, site):
    """-> the path of facts and edges from the origin to the hit or cut at site"""
    fids = [h['fid'] for h in result.hits.values() if h['site'] == site] + [c['fid'] for c in result.cuts.values() if c['site'] == site]
    if not fids:
        return ['no hit or cut at 0x%08X' % site]
    out = []
    for f in sorted(set(fids))[:3]:
        chain = []
        while f:
            p = result.parents.get(f)
            if p is None:
                break
            chain.append(p[1])
            f = p[0]
        out.append('path to 0x%08X:' % site)
        for i, t in enumerate(reversed(chain)):
            out.append('  %d. %s' % (i + 1, t))
    return out


def path_text(result, fid, n=4):
    chain = []
    while fid and len(chain) < 64:
        p = result.parents.get(fid)
        if p is None:
            break
        chain.append(p[1])
        fid = p[0]
    chain.reverse()
    if len(chain) > n:
        return ' > '.join(chain[:1] + ['... %d hop(s) ...' % (len(chain) - n)] + chain[-(n - 1):])
    return ' > '.join(chain)
