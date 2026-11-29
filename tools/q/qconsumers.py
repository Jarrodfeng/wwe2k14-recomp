r"""q consumers (S111 PTRORIGIN): every load / store through a pointer whose ORIGIN is a named value, followed forward.

    py tools/q/q.py consumers --from sub_X [--ret | --arg rN] [--off N] [--depth K] [--json]
    py tools/q/q.py consumers --field OFF [--from FUNC ...] [--off N] [--limit N] [--depth K]
    py tools/q/q.py consumers --stores OFF [--from FUNC ...] [--hit 80,81] [--depth K]

The origin
  --ret      the value sub_X RETURNS (r3): at each call site of sub_X (the q index's call edges + the indirect callers the runs observed) the
             value `ret#SITE` of qdecomp's interpreter is the origin.
  --arg rN   the argument rN sub_X receives (`in_rN`).
  --field OFF  a pointer LOADED from field +OFF (a 4-byte load whose address is base+OFF) in the functions named by --from, or, with no
             --from, in every function the field index holds a read of +OFF in (--limit, default 300; the cut is said).
Followed forward over qslice's per-function facts (the one value engine: qdecomp's interpreter, so a register copy keeps the same
expression), through
  * register copies and `base+K` arithmetic (the offset shifts), joins (a phi with a tracked input, marked `phi`),
  * a stack slot: a store of the pointer to a local and a reload after a call (marked `slot`; flow-insensitive: the slot is `slot?` when
    another value is also stored there),
  * an argument of a call into a callee with a body (`--depth K` hops, default 1), the callee's `in_rN` being the origin.
Per offset (from the origin, shifted by every `+K` on the way): the functions that read / write it, with addresses.
Cuts, counted by reason in the coverage line (never silent): depth, indirect call (the target is unknown), no body, returned onward
(the pointer is the function's own result), tail call, stored into memory (the pointer escapes into an object), indexed address (base+reg,
the offset unknown: listed as `+?`, not followed).
S111 QMISS5: every cut is printed with its function, offset, register and reason, grouped by reason then function (--cuts N functions per reason, 0 = all;
--json coverage.cut_at holds every site). A tail call passes the result on: the tail caller's callers are followed. --holders N: a pointer stored into a fixed
location (a global word [G], or [[G]+K]) is followed to the readers of that location, N hops (`held`); a store into a field of any other object stays a cut
(its readers are class-blind). Not here (review S111 QMISS5): the indirect call sites of a slot and an escape verdict for a global need the call-target /
class-flow engine (each costs minutes and answers class-blind: 3160 open sites at slot +4).
--stores OFF: the other direction, for a field: every 4-byte store at +OFF in the functions (--from, else the field index's W rows), its
value as `q slice` walks it (constant, value set, or ?); --hit V,V lists the stores whose value set holds one of them. No offset claim.
Every row is a lead read off the listing by a tool [C tool]; confirm a surprising one with q asm FUNC --at OFF.
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qcallargs  # noqa: E402
import qconsumers_hold as hold  # noqa: E402
import qdecomp  # noqa: E402
import qslice  # noqa: E402

ARGS = [f'r{i}' for i in range(3, 11)]
FIELD_FUNCS = 300
MAX_PATHS_KEPT = 3


class ConsumersError(Exception):
    pass


def hx(a):
    return f'0x{a:08X}'


# ------------------------------------------------------------------ matching an address against the tracked pointers
def strip(e):
    """base expression and the summed constant offset of an address expression"""
    off = 0
    while isinstance(e, tuple) and e and e[0] == 'add':
        off += e[2]
        e = e[1]
    return e, off


def match(F, e, tracked, level=0):
    """-> (offset from the origin, via) | ('?', via) for an indexed address | None. tracked: atom -> (delta, via)."""
    if not isinstance(e, tuple) or not e or level > 4:
        return None
    b, off = strip(e)
    if b and b[0] == 'def' and not str(b[1]).startswith('L') and b not in tracked:
        full = F['defs'].get(f'{b[1]}@{b[2]:X}')
        if full is not None:
            m = match(F, full, tracked, level + 1)
            return None if m is None else ((m[0] + off) if m[0] != '?' else '?', m[1])
    hit = tracked.get(b)
    if hit is not None:
        return off + hit[0], hit[1]
    if b and b[0] == 'op' and b[1] == '+' and len(b) == 4:
        for x in (b[2], b[3]):
            m = match(F, x, tracked, level + 1)
            if m is not None:
                return '?', m[1]
    return None


def close(F, ins, tracked):
    """grow `tracked` with the values that carry the same pointer: long defs, joins, stack-slot reloads"""
    for _ in range(6):
        n = len(tracked)
        for key, full in F['defs'].items():
            r, rel = key.split('@')
            atom = ('def', r, int(rel, 16))
            if atom in tracked:
                continue
            m = match(F, full, tracked)
            if m is not None and m[0] != '?':
                tracked[atom] = (m[0], m[1])
        for j, regs in F['phis'].items():
            for key, inputs in regs.items():
                atom = ('phi', key, j)
                if atom in tracked:
                    continue
                for _p, v in inputs:
                    m = match(F, v, tracked) if v is not None else None
                    if m is not None and m[0] != '?':
                        tracked[atom] = (m[0], (m[1] + ' phi').strip())
                        break
        slots = {}
        for s in F['stores']:
            if s['stk'] is None:
                continue
            m = match(F, s['val'], tracked) if isinstance(s['val'], tuple) else None
            cur = slots.get(s['stk'])
            if m is not None and m[0] != '?':
                slots[s['stk']] = (m[0], (m[1] + ' slot').strip()) if cur is None or cur[1].endswith('slot') else (m[0], 'slot?')
            elif cur is not None:
                slots[s['stk']] = (cur[0], 'slot?')
            else:
                slots.setdefault(s['stk'], None)
        for rel, rec in ins.items():
            a = rec.get('a')
            if a and a[0] == 'def' and str(a[1]).startswith('L') and a not in tracked:
                try:
                    k = int(a[1][1:])
                except ValueError:
                    continue
                sl = slots.get(k)
                if sl is not None:
                    tracked[a] = sl
        if len(tracked) == n:
            break
    return tracked


# ------------------------------------------------------------------ the walk
class Scan:
    def __init__(self, src, depth=1, con=None, holders=0, limit=FIELD_FUNCS, field_funcs_fn=None):
        self.src, self.depth, self.con = src, depth, con
        self.holders, self.limit = holders, limit        # --holders N hops, --limit
        self.field_funcs = field_funcs_fn or field_funcs
        self.hits = {}                      # (off, rw, func, site) -> hit dict
        self.funcs = set()
        self.cuts = {}                      # reason -> {key: detail}: every cut is kept with where it was and what it followed (qconsumers_hold.cut_sites)
        self.paths = 0
        self.via = {}
        self.visited = set()
        self.memo = True                    # scan() once per (function, atoms); False only for the selftest twin
        self.scanned = {}                   # (function, frozen atoms) -> (level, holder hops) of the scan done
        self.nscans = 0

    def cut(self, reason, key, detail=''):
        self.cuts.setdefault(reason, {})[key] = detail

    def add_hit(self, off, rw, func, rel, width, path):
        k = (off, rw, func, func + rel)
        h = self.hits.get(k)
        if h is None:
            self.hits[k] = {'off': off, 'rw': rw, 'func': self.src.name(func), 'func_addr': func, 'site': func + rel, 'rel': rel,
                            'width': width, 'paths': [path]}
        elif path not in h['paths'] and len(h['paths']) < MAX_PATHS_KEPT:
            h['paths'].append(path)

    def returned_onward(self, addr, o, v, level, trail, hl=0):
        """the function returns the pointer (+v[0]): its callers get it as the value `ret#SITE`, one more hop"""
        if level >= self.depth:
            self.cut('returned onward (depth)', (addr, o), f'returns +{v[0]} (depth {self.depth} reached)')
            return
        self.forward(addr, v, level + 1, trail, hl)

    def forward(self, addr, v, level, trail, hl=0):
        """`addr` hands the pointer (+v[0]) to whoever receives its result: its callers scan at `level`; a TAIL caller passes the result on to its
        own callers (same level) (S111 QMISS5)"""
        key = ('ret', addr, v[0], hl)
        if key in self.visited:
            return
        self.visited.add(key)
        rows, _known = qcallargs.sites_of(self.src, addr, self.con)
        for caller, site, kind in sorted(rows):
            if kind == 'tail' or not site:
                self.forward(caller, v, level, trail + f' > tail-called by {self.src.name(caller)}', hl)
                continue
            F = self.src.facts(caller)
            rel = site - caller
            if F is None or rel not in F['calls']:
                self.cut('returned onward (no body / no call record at the caller)', (caller, rel), f'+{v[0]} returned by {self.src.name(addr)} arrives here')
                continue
            self.scan(caller, {('ret', rel, 'r3'): (v[0], (v[1] + ' ret').strip())}, level,
                      trail + f' > returned by {self.src.name(addr)} to {self.src.name(caller)}+0x{rel:X}', hl)

    def follow_store(self, addr, s, v, level, trail, hl):
        """the pointer is stored into memory: the readers of that location load it back (--holders; S111 QMISS5). A global word [G]: the field index's reads
        at the absolute address; [[G]+K]: its reads at +K rooted at g:G. A field +K of any other object is a cut: its readers are every class with a +K"""
        tgt = hold.hold_target(s['af'])
        if tgt is None:
            self.cut('stored into memory (no usable address)', (addr, s['o']), f'+{v[0]} stored at {hold.clip(s["af"])}')
            return
        kind, target = tgt
        label = hold.where_text(s['af'])
        if kind == 'field':
            self.cut('stored into memory (a field of another object: class-blind, not followed)', (addr, s['o']), f'+{v[0]} stored at {label}')
            return
        key = ('hold', kind, target, v[0])
        if key in self.visited:
            return
        self.visited.add(key)
        try:
            if kind == 'gfield' and self.field_funcs is field_funcs:
                funcs, total = hold.gfield_funcs(target[0], target[1], self.limit)
            else:
                funcs, total = self.field_funcs(target, self.limit, 'R')
        except Exception as ex:  # noqa: BLE001 - no field index: said, not silent
            self.cut('stored into memory (no field index)', (addr, s['o']), f'{label}: {ex}')
            return
        nm = self.src.name(addr)
        for f in funcs:
            F2 = self.src.facts(f)
            if F2 is None:
                self.cut('no body', (f,))
                continue
            atoms = hold.holder_atoms(self, F2, self.src.ins(F2), kind, target)
            if atoms:
                self.scan(f, {a: (v[0], (v[1] + ' held').strip()) for a in atoms}, level,
                          trail + f' > stored at {label} by {nm}+0x{s["o"]:X}, read in {self.src.name(f)}', hl + 1)
        if total > len(funcs):
            self.cut('holder readers beyond --limit', (total - len(funcs),), f'{total - len(funcs)} more functions read {label}')

    def scan(self, addr, tracked, level, trail, hl=0):
        F = self.src.facts(addr)
        if F is None:
            self.cut('no body', (addr,))
            return
        if self.memo:
            # S111 QPERF F8: the same function with the same atoms is scanned once, unless it comes again with MORE budget left (a lower level or fewer holder hops)
            mk = (addr, frozenset(tracked.items()))
            seen = self.scanned.get(mk)
            if seen is not None and seen[0] <= level and seen[1] <= hl:
                return
            self.scanned[mk] = (level, hl) if seen is None else (min(seen[0], level), min(seen[1], hl))
        self.funcs.add(addr)
        self.nscans += 1
        ins = self.src.ins(F)
        tracked = close(F, ins, dict(tracked))
        self.paths += 1
        for t in tracked.values():
            for tag in t[1].split():
                self.via[tag] = self.via.get(tag, 0) + 1
        nm = self.src.name(addr)
        for rel, rec in sorted(ins.items()):
            if rec['mn'] not in qdecomp.LOADS:
                continue
            a = rec.get('a')
            if a is None:
                continue
            if a[0] == 'def' and not str(a[1]).startswith('L'):
                a = F['defs'].get(f'{a[1]}@{a[2]:X}', a)
            if a[0] != 'ld':
                continue
            m = match(F, a[2], tracked)
            if m is None:
                continue
            if m[0] == '?':
                self.cut('indexed address', (addr, rel), hold.indexed_text('load', F, a[2], tracked))
            self.add_hit(m[0], 'R', addr, rel, a[1], trail + (f' [{m[1]}]' if m[1] else ''))
        for s in F['stores']:
            m = match(F, s['af'], tracked)
            if m is not None:
                if m[0] == '?':
                    self.cut('indexed address', (addr, s['o']), hold.indexed_text('store', F, s['af'], tracked))
                self.add_hit(m[0], 'W', addr, s['o'], s['w'], trail + (f' [{m[1]}]' if m[1] else ''))
            elif s['stk'] is None and isinstance(s['val'], tuple):
                v = match(F, s['val'], tracked)
                if v is not None and v[0] != '?':
                    if self.holders > hl:
                        self.follow_store(addr, s, v, level, trail, hl)
                    else:
                        self.cut('stored into memory', (addr, s['o']), f'+{v[0]} stored at {hold.where_text(s["af"])}'
                                 + ('; --holders N follows its readers' if (hold.hold_target(s['af']) or ('',))[0] in ('global', 'gfield') else ''))
        for r in F['rets']:
            v = match(F, r['r3'], tracked) if isinstance(r['r3'], tuple) else None
            if v is not None and v[0] != '?':
                self.returned_onward(addr, r['o'], v, level, trail, hl)
        for rel, call in sorted(F['calls'].items()):
            for reg in ARGS:
                e = call['regs'].get(reg)
                m = match(F, e, tracked) if isinstance(e, tuple) else None
                if m is None or m[0] == '?':
                    continue
                kind = call['k']
                if kind in ('V', 'TAILV') or call.get('t') is None:
                    self.cut('indirect call, receiver r3 (a virtual call on this object)' if reg == 'r3' and not m[0] else 'indirect call, argument', (addr, rel, reg),
                             f'+{m[0]} into a call whose target is unknown')
                    continue
                if level >= self.depth:
                    self.cut('depth', (addr, rel, reg), f'+{m[0]} -> {self.src.name(call["t"])} (depth {self.depth} reached)')
                    continue
                key = (call['t'], reg, m[0])
                if key in self.visited:
                    continue
                self.visited.add(key)
                self.scan(call['t'], {('in', reg): (m[0], '')},
                          level + 1, trail + f' > {self.src.name(call["t"])}({reg}{("+%d" % m[0]) if m[0] else ""})'
                          + (f' [{m[1]}]' if m[1] else ''), hl)


# ------------------------------------------------------------------ the origins
def run_ret(src, addr, con, depth, indirect=True, holders=0, limit=FIELD_FUNCS, field_funcs_fn=None):
    sc = Scan(src, depth, con if indirect else None, holders, limit, field_funcs_fn)
    rows, known = qcallargs.sites_of(src, addr, con if indirect else None)
    nm = src.name(addr)
    kinds = {'direct': 0, 'tail': 0, 'indirect': 0}
    for caller, site, kind in sorted(rows):
        if kind == 'tail' or not site:
            kinds['tail'] += 1
            sc.forward(caller, (0, ''), 0, f'{src.name(caller)} (tail-calls {nm}: its result is ours)')      # S111 QMISS5: on to the tail caller's callers
            continue
        kinds['indirect' if kind == 'indirect' else 'direct'] += 1
        F = src.facts(caller)
        rel = site - caller
        if F is None or rel not in F['calls']:
            sc.cut('no body', (caller,))
            continue
        sc.scan(caller, {('ret', rel, 'r3'): (0, '')}, 0, f'{src.name(caller)}+0x{rel:X} (result of {nm})')
    return sc, {'origin': f'the value returned by {nm}', 'sites': len(rows), 'kinds': kinds, 'indirect_known': known}


def run_arg(src, addr, reg, depth, holders=0, limit=FIELD_FUNCS, field_funcs_fn=None):
    sc = Scan(src, depth, None, holders, limit, field_funcs_fn)
    nm = src.name(addr)
    sc.scan(addr, {('in', reg): (0, '')}, 0, f'{nm} argument {reg}')
    return sc, {'origin': f'argument {reg} of {nm}', 'sites': 1, 'kinds': {}, 'indirect_known': True}


def field_funcs(off, limit, rw='R'):
    import qfield
    a = argparse.Namespace(root=None, gen=None, image=None, db=None, no_rebuild=True, rebuild=False)
    db = qfield.open_db(a, quiet=True)
    try:
        rows = [r[0] for r in db.execute('select distinct func from rows where off=? and rw=? and width=4 order by func', (off, rw))]
    finally:
        db.close()
    return rows[:limit], len(rows)


def load_offset(a):
    """the +OFF of a 4-byte load's value expression ('ld', 4, addr, img) off a non-stack base"""
    b, off = strip(a[2])
    return off, b


def run_field(src, off, funcs, depth, total=None, limit=None, holders=0, field_funcs_fn=None):
    sc = Scan(src, depth, None, holders, limit or FIELD_FUNCS, field_funcs_fn)
    n_atoms = 0
    for f in funcs:
        F = src.facts(f)
        if F is None:
            sc.cut('no body', (f,))
            continue
        ins = src.ins(F)
        atoms = {}
        for rel, rec in sorted(ins.items()):
            a = rec.get('a')
            if rec['mn'] in qdecomp.LOADS and a and a[0] == 'ld' and a[1] == 4:
                o, b = load_offset(a)
                if o == off and b[0] not in ('sp', 'c'):
                    atoms[a] = (0, '')
                    n_atoms += 1
        if atoms:
            sc.scan(f, atoms, 0, f'{src.name(f)} (pointer loaded from +{off})')
    extra = {'origin': f'a pointer loaded from field +{off}', 'sites': n_atoms, 'kinds': {'loads': n_atoms}, 'indirect_known': True}
    if total is not None and limit is not None and total > limit:
        extra['truncated'] = f'{limit} of {total} functions with a read of +{off} in the field index (--limit)'
        sc.cut('functions beyond --limit', (total - limit,))
    return sc, extra


# ------------------------------------------------------------------ output
def result_of(sc, extra, off_filter, mode):
    by = {}
    for h in sc.hits.values():
        if off_filter is not None and h['off'] != off_filter:
            continue
        by.setdefault(h['off'], []).append(h)
    for v in by.values():
        v.sort(key=lambda h: (h['rw'], h['site']))
    cuts = {k: len(v) for k, v in sorted(sc.cuts.items())}
    if 'functions beyond --limit' in sc.cuts:
        cuts['functions beyond --limit'] = sum(x[0] for x in sc.cuts['functions beyond --limit'])
    return {'mode': mode, 'origin': extra['origin'], 'origin_sites': extra['sites'], 'origin_kinds': extra['kinds'],
            'indirect_known': extra['indirect_known'], 'truncated': extra.get('truncated'),
            'offsets': {str(k): v for k, v in sorted(by.items(), key=lambda kv: (kv[0] == '?', kv[0] if kv[0] != '?' else 0))},
            'coverage': {'functions_scanned': len(sc.funcs), 'paths_followed': sc.paths, 'via': dict(sorted(sc.via.items())),
                         'cut': cuts, 'cut_at': hold.cut_sites(sc), 'hits': sum(len(v) for v in by.values())}}


def coverage_line(r):
    c = r['coverage']
    cut = ', '.join(f'{v} {k}' for k, v in c['cut'].items()) or 'none'
    via = ', '.join(f'{v} {k}' for k, v in c['via'].items())
    k = r['origin_kinds']
    kinds = ', '.join(f'{v} {n}' for n, v in k.items() if v) if k else ''
    return (f'coverage: origin {r["origin"]}: {r["origin_sites"]} site(s)' + (f' ({kinds})' if kinds else '') +
            f'; {c["paths_followed"]} consumer paths followed in {c["functions_scanned"]} functions' + (f' (tracked values by how they carry the pointer: {via})' if via else '') +
            f'; cut: {cut}' + ('' if r['indirect_known'] else '; the observed-run index is not here: indirect callers NOT listed') +
            (f'; {r["truncated"]}' if r['truncated'] else ''))


def print_result(r, out=print, cuts=hold.CUT_FUNCS):
    out(f'q consumers: {r["origin"]}')
    if not r['offsets']:
        out('  no load or store through this pointer was found')
    for off, hs in r['offsets'].items():
        rd = [h for h in hs if h['rw'] == 'R']
        wr = [h for h in hs if h['rw'] == 'W']
        out(f'+{off}: {len(rd)} read(s) in {len({h["func_addr"] for h in rd})} function(s), {len(wr)} write(s) in {len({h["func_addr"] for h in wr})} function(s)')
        for h in hs:
            out(f'    {h["rw"]} {hx(h["site"])} {h["func"]}+0x{h["rel"]:X} w{h["width"]}   {h["paths"][0]}' +
                (f'   (+{len(h["paths"]) - 1} more path(s))' if len(h['paths']) > 1 else ''))
    out(coverage_line(r))
    hold.print_cuts(r['coverage']['cut_at'], out, cuts)


# ------------------------------------------------------------------ --stores
def run_stores(src, off, funcs, depth, budget, hits):
    sl = qcallargs.slicer(src, depth, budget, None)      # budget per value, no run total (a row carries no cut mark), constants free, no writers (review S111 QMISS5)
    rows = []
    for f in funcs:
        F = src.facts(f)
        if F is None:
            continue
        for s in F['stores']:
            if s['w'] != 4 or s['stk'] is not None:
                continue
            b, o = strip(s['af'])
            if o != off or b[0] in ('sp', 'c'):
                continue
            nm = src.name(f)
            v = s['val']
            if isinstance(v, tuple) and v[0] == 'c':
                rows.append({'func': nm, 'site': f + s['o'], 'how': 'immediate', 'kind': 'const', 'values': [v[1]], 'unknown': [], 'def': ''})
                continue
            try:
                r = qcallargs.value_of(sl, F, v, f'{nm}+0x{s["o"]:X}')
            except (qslice.SliceError, qdecomp.DecompError, RecursionError) as ex:
                r = {'kind': 'unknown', 'values': [], 'unknown': [f'error: {ex}'], 'def': ''}
            rows.append({'func': nm, 'site': f + s['o'], 'how': 'register', 'kind': r['kind'], 'values': r['values'],
                         'unknown': r['unknown'][:3], 'def': r['def']})
    want = set(hits)
    for r in rows:
        r['hit'] = sorted(want & set(r['values']))
    return rows


def print_stores(rows, off, hits, out=print):
    n_imm = sum(1 for r in rows if r['how'] == 'immediate')
    reg = [r for r in rows if r['how'] == 'register']
    k = {x: sum(1 for r in reg if r['kind'] == x) for x in ('const', 'set', 'unknown')}
    out(f'q consumers --stores {off}: {len(rows)} 4-byte stores at +{off} in {len({r["func"] for r in rows})} functions: {n_imm} immediate, '
        f'{len(reg)} register-valued ({k["const"]} trace to one constant, {k["set"]} to a value set, {k["unknown"]} stay unknown)')
    if hits:
        hh = [r for r in rows if r['hit']]
        out(f'stores whose value (set) holds {sorted(hits)}: {len(hh)}')
        for r in hh:
            out(f'  {hx(r["site"])} {r["func"]} {r["how"]} {r["kind"]} {r["values"]}' + (f' unknown {r["unknown"]}' if r['unknown'] else ''))
        imm = sorted({v for r in rows if r['how'] == 'immediate' for v in r['values'] if v in hits})
        out(f'immediate stores of {sorted(hits)}: {imm or "none"}')
    cons = {}
    for r in reg:
        if r['kind'] == 'const':
            cons.setdefault(r['values'][0], []).append(r)
    out('register-valued stores that trace to one constant, by value: ' + (', '.join(f'{v} x{len(x)}' for v, x in sorted(cons.items())[:40]) or 'none'))


def _resolve(con, name):
    import q as qmod
    try:
        return qmod.resolve(con, name)[0]
    except Exception as ex:  # noqa: BLE001
        if type(ex).__name__ == 'QError':
            raise ConsumersError(str(ex))
        raise


# ------------------------------------------------------------------ the verb
def main(argv, con):
    ap = argparse.ArgumentParser(prog='q consumers', description=__doc__.split('\n')[0])
    ap.add_argument('--from', dest='frm', action='append', default=[], metavar='FUNC', help='the function (repeat with --field / --stores)')
    ap.add_argument('--ret', action='store_true', help='the origin is the value FUNC returns (default with --from)')
    ap.add_argument('--arg', metavar='rN', help='the origin is the argument rN of FUNC')
    ap.add_argument('--field', type=int, metavar='OFF', help='the origin is a pointer loaded from field +OFF')
    ap.add_argument('--stores', type=int, metavar='OFF', help='list the stores at +OFF with their values (no pointer origin)')
    ap.add_argument('--hit', default='', help='with --stores: values to look for (80,81)')
    ap.add_argument('--off', type=lambda s: int(s, 0), help='report only this offset (an access that overlaps it)')
    ap.add_argument('--span', type=int, default=0, metavar='M', help='with --off: the accesses that overlap [OFF, OFF + M) (--from / --global)')
    ap.add_argument('--global', dest='glob', metavar='ADDR', help='the origin is the object whose pointer the global word ADDR holds (S111 CONSRB: escape verdict)')
    ap.add_argument('--depth', type=int, default=None, help='--from / --global: an optional hop cap (default none); --field: callee hops (default 1); --stores: the slice depth (default 3)')
    ap.add_argument('--budget', type=int, default=400)
    ap.add_argument('--limit', type=int, default=FIELD_FUNCS, help=f'--field / --stores: functions read from the field index (default {FIELD_FUNCS})')
    ap.add_argument('--no-indirect', action='store_true')
    ap.add_argument('--holders', type=int, default=0, metavar='N', help='--field: a pointer stored into a global word [G] / [[G]+K]: follow the readers of that location, N hops')
    ap.add_argument('--slot-sites', action='store_true', help='accepted and ignored (S111 CONSRB: slot returns are edges of the walk)')
    ap.add_argument('--fan', type=int, default=24, metavar='N', help='--from / --global: a superset call / return set larger than N is a named cut (default 24)')
    ap.add_argument('--wide', action='store_true', help='--from / --global: walk every superset set whatever its size')
    ap.add_argument('--max-facts', type=int, default=200000, metavar='N', help='--from / --global: the walk\'s budget (a cut `budget` when reached)')
    ap.add_argument('--why', metavar='SITE', help='--from / --global: the path from the origin to the hit or cut at SITE')
    ap.add_argument('--cuts', type=int, default=hold.CUT_FUNCS, metavar='N', help=f'cut sites: functions printed per reason (default {hold.CUT_FUNCS}; 0 = all)')
    ap.add_argument('--no-cache', action='store_true', help='--from: no flow index (the pass run on demand); --field / --stores: no slice cache')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--class', dest='cls', metavar='VT', help='the origin is every object of the class whose vtable is VT (S111 FLOWCLASS; with --field OFF: the words read at +OFF of it)')
    ap.add_argument('--reads', action='store_true', help='--from / --global / --class / --field: list and count the reads only')
    ap.add_argument('--writes', action='store_true', help='--from / --global / --class / --field: list and count the writes only')
    ap.add_argument('--value', action='store_true', help='the origin is a plain value: an instruction that consumes it is listed (rw U), not a cut')
    a = ap.parse_args(argv)
    if a.stores is None and (a.glob is not None or a.cls is not None or a.field is not None or a.frm):      # S111 CONSRB lanes B / C: the flow walk (tools/q/qconsumers_flow.py)
        if a.glob is not None and (a.field is not None or a.cls is not None):
            raise ConsumersError('name one origin: --global ADDR, or --from FUNC [--ret | --arg rN], or --class VT, or --field OFF [--from FUNC ... | --class VT], or --stores OFF')
        import qconsumers_flow
        a.limit_default = FIELD_FUNCS
        try:
            return qconsumers_flow.main(a, con, lambda f: _resolve(con, f))
        except qconsumers_flow.FlowConsumersError as ex:
            raise ConsumersError(str(ex))

    def res(name):
        return _resolve(con, name)
    src = qslice.QSource(con, use_cache=not a.no_cache)
    modes = sum(x is not None and x is not False for x in (a.field, a.stores)) + (1 if a.frm and a.field is None and a.stores is None else 0)
    if modes != 1:
        raise ConsumersError('name one origin: --from FUNC [--ret | --arg rN], or --field OFF [--from FUNC ...], or --stores OFF')
    if a.stores is not None:
        funcs = [res(f) for f in a.frm]
        total = None
        if not funcs:
            funcs, total = field_funcs(a.stores, a.limit, 'W')
        hits = [int(x, 0) for x in a.hit.split(',') if x.strip()]
        rows = run_stores(src, a.stores, funcs, 3 if a.depth is None else a.depth, a.budget, hits)
        if a.json:
            print(json.dumps({'off': a.stores, 'functions': len(funcs), 'functions_total': total or len(funcs), 'rows': rows}, indent=1))
        else:
            print_stores(rows, a.stores, hits)
            if total is not None and total > len(funcs):
                print(f'coverage: {len(funcs)} of {total} functions with a W row at +{a.stores} (--limit)')
            else:
                print(f'coverage: {len(funcs)} functions scanned')
        return 0
    depth = 1 if a.depth is None else a.depth
    if a.field is not None:
        total = None
        funcs = [res(f) for f in a.frm]
        if not funcs:
            funcs, total = field_funcs(a.field, a.limit)
        sc, extra = run_field(src, a.field, funcs, depth, total, a.limit, a.holders)
        mode = 'field'
    elif a.arg:
        if not qslice.REG_RE.match(a.arg):
            raise ConsumersError(f'{a.arg!r} is not a register (r3 ... r10)')
        sc, extra = run_arg(src, res(a.frm[0]), a.arg, depth, a.holders, a.limit)
        mode = 'arg'
    else:
        sc, extra = run_ret(src, res(a.frm[0]), con, depth, not a.no_indirect, a.holders, a.limit)
        mode = 'ret'
    r = result_of(sc, extra, a.off, mode)
    if a.json:
        print(json.dumps(r, indent=1))
    else:
        print_result(r, cuts=a.cuts)
        if a.off is not None and r['coverage']['cut_at']:
            print(f'  (the cut sites are every path the walk cut, for every offset: --off {a.off} filters the hits only)')
    return 0
