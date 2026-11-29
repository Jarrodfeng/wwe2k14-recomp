"""q slots g:ADDR | 0xADDR [--slots N] [--max-refs N] [--no-ops]   (S111 QMISS6): a global that holds a TABLE POINTER, read slot by slot.
Answers "which slots of this table are written, by whom, and which of them does anything READ" for a table that callers index by a constant (the render
thread's three-slot GPU-timing table [0x8392E970], whose interrupt callbacks write slots nobody reads: E1THREAD, GAPSORT E list).

How (all of it from `q decomp`'s text, qdecomp_lines.py; the same text a person reads; nothing typed in per table):
  1  The functions that hold the pointer: the index's code refs to the global's address (the list `q addr` prints).
  2  In each, every load / store whose address is  [ADDR] + c + stride * x  (the decomp's linear form; a join `one of:` gives one alternative per block, with the
     `if` conditions that guard it). The stride is the one coefficient the indexed accesses share. Slot = x + c / stride, field = c % stride.
  3  The pointer handed on is followed: to a callee that returns argument + K (`sub_83216400`: r3 + 8) the value is the pointer + K; to any other callee
     (depth <= 3, with a decomp body) its accesses through that argument are the accesses of the slot.
  4  An INTERRUPT CALLBACK: a call to d3d_insert_interrupt (INSERT below: callback in r5, its argument in r6, the callback runs with that argument as r3) with
     the slot's address as the argument. The callback's accesses through its r3 are accesses of that slot ("callback" rows), also through a tail call.
  5  The slot INDEX of a writer that takes it as a parameter: per caller (the index's call / tail edges), the constant the caller passes in that register
     (the decomp's argument text at the site); the `if` conditions on that parameter are evaluated per caller, so `if (in_r3 == 1)` picks the branch each
     caller takes. A caller that passes no constant is a CUT. An index that is a loaded value (a pass counter + 1) is a DYNAMIC slot `X + k`: it covers the
     slots k .. N-1 (N = the header word the initialiser stores at the block base, else --slots N, else it stays `k+`).
  6  Readers: a read is a CONSUMER read unless it is made by a function that also writes that slot or by the slot's own interrupt callback (the bracket's
     own bookkeeping). A slot that is written and has no consumer read is FLAGGED.
  The verdict is [C] only with 0 cuts: a cut is an access the walk could not place (an opaque address, an argument no caller makes constant, a pointer
  stored away, a callee with no body). A header pointer (the block's base, below slot 0) handed to a library free is listed, not a cut.
  `ops` = the render opcodes whose handler reaches the caller within 3 call levels (q rcmd).
Not walked: computed (non-lis) references to the address; a function the index lists no ref in. Same basis as `q addr`.
Unit: tools/q/qslots_selftest.py (planted tables with twins; the E1THREAD slots 1..2 re-found on the real tree; a planted reader added = not flagged).
"""
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qdecomp_lines as dl  # noqa: E402

INSERT = {0x82CB71D0: ('r5', 'r6')}     # d3d_insert_interrupt(dev, mask, callback, arg): E1THREAD "inserts the interrupt with callback 0x82C16978, slot+8"
MAX_REFS = 12
MAX_DEPTH = 3
HEX_RE = re.compile(r'^(?:g:)?(?:0x)?([0-9A-Fa-f]{8})$')


class SlotsError(Exception):
    pass


def sub(a):
    return 'sub_%08X' % a


# ------------------------------------------------------------------ the sources (the q index + decomp; the selftest plants its own)
class RealSrc:
    def __init__(self, con):
        import qdecomp
        self.con, self.qdecomp = con, qdecomp
        self._names, self._ops = None, None

    def fx(self, addr):
        try:
            return dl.parse_fx(addr, self.qdecomp.decompile(self.con, addr)['lines'])
        except Exception:  # noqa: BLE001 - no generated body (an import / helper) = no fx
            return None

    def refs(self, G):
        return sorted({r[0] for r in self.con.execute('SELECT func FROM imms WHERE value = ?', (G,))})

    def callers(self, addr):
        return sorted({(r[0], r[1]) for r in self.con.execute("SELECT src, site FROM edges WHERE dst = ? AND kind IN ('call', 'tail')", (addr,))})

    def name(self, addr):
        if self._names is None:
            try:
                self._names = {k: v.get('name') for k, v in self.qdecomp.db_index().items() if v.get('name')}
            except Exception:  # noqa: BLE001
                self._names = {}
        return self._names.get(addr)

    def handler_ops(self):
        if self._ops is None:
            self._ops = {}
            try:
                import qrcmd
                for r in qrcmd.build(self.con)['ops']:
                    if r['handler']:
                        self._ops.setdefault(r['handler'], []).append(r['op'])
            except Exception:  # noqa: BLE001 - no rcmd table here: the ops column stays empty
                pass
        return self._ops


# ------------------------------------------------------------------ the walk
class Walk:
    def __init__(self, src, G, ops=True):
        self.src, self.G, self.want_ops = src, G, ops
        self.hits, self.cuts, self.notes, self.pw, self.cbs = [], [], [], [], []
        self._fx, self._ev, self._pt, self._busy = {}, {}, {}, set()

    def fx(self, a):
        if a not in self._fx:
            self._fx[a] = self.src.fx(a)
        return self._fx[a]

    def ev(self, a):
        if a not in self._ev:
            self._ev[a] = dl.Eval(self.fx(a), self.G, self.passthru)
        return self._ev[a]

    def passthru(self, t):
        """(reg, K) when every return of t is argument + K (sub_83216400: r3 + 8)"""
        if t in self._pt:
            return self._pt[t]
        self._pt[t] = None
        fx = self.fx(t) if t not in self._busy else None
        if fx is None:
            return None
        self._busy.add(t)
        try:
            rets = [e for e in fx.events if e['k'] == 'RET']
            res = set()
            for e in rets:
                if 'r3' not in e['vals']:
                    return None
                al = self.ev(t).alts(e['vals']['r3'])
                if len(al) != 1:
                    return None
                lin = al[0][1]
                regs = [k for k in lin if k != '']
                if len(regs) != 1 or lin[regs[0]] != 1 or not re.match(r'^in_r\d+$', regs[0]):
                    return None
                res.add((regs[0][3:], lin.get('', 0)))
            self._pt[t] = next(iter(res)) if len(res) == 1 else None
        finally:
            self._busy.discard(t)
        return self._pt[t]

    def alts_of(self, fn, text):
        return [(tuple((fn, l) for l in labs), lin) for labs, lin in self.ev(fn).alts(text)]

    def cut(self, text):
        if text not in self.cuts:
            self.cuts.append(text)

    def use(self, fn, text, key, binds, what):
        """-> [(labels, absolute linear form)] of the alternatives of `text` that hold `key` once; an opaque text that mentions the key is a cut"""
        marker = ('[0x%08X]' % self.G) if key == 'T' else key
        out = []
        for labs, lin in self.alts_of(fn, text):
            if lin.get(key) == 1:
                for bl, bin_ in (binds or [((), None)]):
                    out.append((bl + labs, dl.l_subst(lin, key, bin_) if bin_ is not None else lin))
            elif any(k.startswith('?') and marker in k for k in lin):
                self.cut('%s sub_%08X: %s is not a linear address (%s)' % (what, fn, 'the expression', text[:60]))
        return out

    def scan(self, fn, key, binds, depth, root, own, rg=()):
        """rg = the `if` conditions of the root function that lead to this call chain (they hold for every access found below it)"""
        fx = self.fx(fn)
        if fx is None:
            self.cut('sub_%08X has no decomp body: the pointer reaches it' % fn)
            return
        for ev in fx.events:
            k = ev['k']
            if k in ('R', 'W'):
                for labs, lin in self.use(fn, ev['addr'], key, binds, 'access in'):
                    self.hits.append({'k': k, 'fn': fn, 'off': ev['off'], 'w': ev['w'], 'lin': lin, 'labs': labs, 'guards': ev['guards'], 'root': root, 'own': own, 'rg': rg})
                if k == 'W':
                    if depth == 0 and key == 'T':
                        for _l, lin in self.alts_of(fn, ev['addr']):
                            if lin == {'': self.G}:
                                self.pw.append((fn, ev['off'], ev['val']))
                    if self.use(fn, ev['val'], key, binds, 'store in'):
                        self.cut('sub_%08X +%X stores a pointer into the table away: %s' % (fn, ev['off'], ev['val'][:50]))
            elif k in ('C', 'TAIL'):
                self.call(fn, ev, key, binds, depth, root, own, rg)

    def call(self, fn, ev, key, binds, depth, root, own, rg=()):
        tgt = ev['target']
        rg = rg + (ev['guards'] if fn == root else ())
        if tgt in INSERT:
            cbreg, argreg = INSERT[tgt]
            cbs = [lin for _l, lin in self.alts_of(fn, ev['args'].get(cbreg, '?'))]
            for labs, lin in self.use(fn, ev['args'].get(argreg, '?'), key, binds, 'interrupt argument in'):
                cb = next((l[''] for l in cbs if dl.is_const(l) and l.get('', 0)), None)
                if cb is None:
                    self.cut('sub_%08X +%X inserts an interrupt with a callback that is not a constant: its slot writes are not followed' % (fn, ev['off']))
                    continue
                self.cbs.append({'fn': fn, 'off': ev['off'], 'cb': cb})
                self.scan(cb, 'in_r3', [(labs, lin)], depth + 1, root, {'fn': fn, 'off': ev['off'], 'cb': cb}, rg)
            return
        for reg, text in ev['args'].items():
            for labs, lin in self.use(fn, text, key, binds, 'argument of the call in'):
                if tgt is None:
                    self.cut('sub_%08X +%X passes the pointer to an indirect call' % (fn, ev['off']))
                    continue
                pt = self.passthru(tgt)
                if pt and pt[0] == reg:
                    continue                      # returns argument + K: its result is evaluated where it is used (ret#SITE)
                c = dl.l_const(lin)
                only_base = all(kk in ('', 'T') for kk in lin)
                if only_base and c < 0:
                    self.notes.append('sub_%08X +%X passes the block base (%+d: below slot 0, not a slot) to sub_%08X%s'
                                      % (fn, ev['off'], c, tgt, ' (%s)' % self.src.name(tgt) if self.src.name(tgt) else ''))
                    continue
                if depth >= MAX_DEPTH or self.fx(tgt) is None:
                    self.cut('sub_%08X +%X passes slot memory (+%d) to sub_%08X, which is not read (no body, or deeper than %d)' % (fn, ev['off'], c, tgt, MAX_DEPTH))
                    continue
                self.scan(tgt, 'in_' + reg, [(labs, lin)], depth + 1, root, own, rg)


def find_header(w):
    """the u32 stored at the block base by the function that stores the table pointer: -> (count, function, offset) or None"""
    for fn, _off, val in w.pw:
        for _l, lin in w.alts_of(fn, val):
            names = [k for k in lin if k != '']
            if len(names) != 1 or lin[names[0]] != 1 or lin.get('', 0) <= 0:
                continue
            base = names[0]
            for e in w.fx(fn).events:
                if e['k'] != 'W':
                    continue
                for _l2, al in w.alts_of(fn, e['addr']):
                    if al == {base: 1}:
                        for _l3, vl in w.alts_of(fn, e['val']):
                            if dl.is_const(vl) and vl.get('', 0):
                                return vl[''], fn, e['off']
    return None


def stride_of(hits):
    cnt = collections.Counter()
    for h in hits:
        for k, v in h['lin'].items():
            if k not in ('', 'T') and abs(v) > 1:
                cnt[abs(v)] += 1
    return cnt.most_common(1)[0][0] if cnt else None


def caller_value(w, cfn, csite, param):
    """the constant the caller passes in the register of `param` (in_r3 -> r3) at the call site, else None"""
    fx = w.fx(cfn)
    if fx is None:
        return None
    for e in fx.events:
        if e['k'] in ('C', 'TAIL') and cfn + e['off'] == csite:
            text = e['args'].get('r' + param[4:])
            if text is None:
                return None
            al = w.alts_of(cfn, text)
            return al[0][1].get('', 0) if len(al) == 1 and dl.is_const(al[0][1]) else None
    return None


def climb_ops(w, fn, ops):
    """the opcodes whose handler is fn or one of its callers within 3 call levels"""
    found, seen, level = set(), {fn}, [fn]
    for _ in range(4):
        nxt = []
        for f in level:
            found.update(ops.get(f, ()))
            for c, _s in w.src.callers(f)[:40]:
                if c not in seen:
                    seen.add(c)
                    nxt.append(c)
        level = nxt
    return sorted(found)


def place(w, S):
    """every access -> slot hits [{spec, field, k, fn, ...}]; unplaceable accesses become cuts"""
    placed = []
    for h in w.hits:
        lin, c = h['lin'], dl.l_const(h['lin'])
        if c < 0:
            continue                                   # the block header: not a slot
        gl = [(h['fn'], h['guards'])] + [(f, w.fx(f).bguards.get(l, ())) for f, l in h['labs'] if w.fx(f)]
        root_guards = tuple(h['rg']) + tuple(g for f, gs in gl if f == h['root'] for g in gs)
        idx = [k for k in lin if k not in ('', 'T')]
        params = {k for k in idx if re.match(r'^in_r\d+$', k)} | dl.guard_params(root_guards)
        envs = [({}, None)]
        if params:
            callers = w.src.callers(h['root'])
            if not callers:
                w.cut('sub_%08X +%X: the slot index is a parameter and the index shows no caller' % (h['fn'], h['off']))
                continue
            envs = [({p: caller_value(w, cf, cs, p) for p in params}, (cf, cs)) for cf, cs in callers]
        for env, via in envs:
            env = {p: v for p, v in env.items() if v is not None}
            if not dl.guards_hold(root_guards, env):
                continue
            l2 = lin
            for p in [k for k in idx if k in env]:
                l2 = dl.l_subst(l2, p, {'': env[p]})
            rest = [k for k in l2 if k not in ('', 'T')]
            c2 = dl.l_const(l2)
            base = {'k': h['k'], 'fn': h['fn'], 'off': h['off'], 'w': h['w'], 'own': h['own'], 'root': h['root'], 'via': via, 'env': env}
            if not rest:
                placed.append(dict(base, spec=('c', c2 // S), field=c2 % S))
            elif len(rest) == 1 and l2[rest[0]] == S and not rest[0].startswith('?') and not re.match(r'^in_r\d+$', rest[0]):
                placed.append(dict(base, spec=('d', rest[0], c2 // S), field=c2 % S))
            else:
                w.cut('sub_%08X +%X: slot index %s is not placed%s' % (h['fn'], h['off'], '+'.join(rest) or '?', ' (caller %s passes no constant)' % sub(via[0]) if via else ''))
    return placed


def aggregate(placed, N):
    """-> (slots, plus): slots {s: {'W': [hit], 'R': [hit]}} for the concrete slots 0..N-1 (or the slots seen); plus = a dynamic index with no N"""
    cons = {h['spec'][1] for h in placed if h['spec'][0] == 'c'}
    dyn = {h['spec'][2] for h in placed if h['spec'][0] == 'd'}
    universe = set(range(N)) if N else cons | dyn
    plus = bool(dyn) and not N
    slots = {s: {'W': [], 'R': []} for s in sorted(universe | cons)}
    for h in placed:
        sp = h['spec']
        covered = [sp[1]] if sp[0] == 'c' else [s for s in slots if s >= sp[2]]
        for s in covered:
            if s in slots:
                slots[s][h['k']].append(h)
    return slots, plus


def classify(slots):
    """per slot: writers, consumer reads, own reads; flagged = written and no consumer read"""
    out = {}
    for s, d in slots.items():
        wroots = {h['root'] for h in d['W']}
        cons = [h for h in d['R'] if not h['own'] and h['root'] not in wroots]
        own = [h for h in d['R'] if h['own'] or h['root'] in wroots]
        out[s] = {'W': d['W'], 'cons': cons, 'own': own, 'flag': bool(d['W']) and not cons}
    return out


def analyse(src, G, slots_n=None, max_refs=MAX_REFS, ops=True):
    w = Walk(src, G, ops)
    refs = src.refs(G)
    res = {'G': G, 'refs': refs, 'walk': w, 'stride': None, 'N': slots_n, 'header': None, 'rows': {}, 'plus': False, 'skipped': None}
    if len(refs) > max_refs:
        res['skipped'] = '%d functions hold the pointer (> %d): ask with --max-refs %d' % (len(refs), max_refs, len(refs))
        return res
    for fn in refs:
        w.scan(fn, 'T', None, 0, fn, None)
    res['header'] = find_header(w)
    if res['N'] is None and res['header']:
        res['N'] = res['header'][0]
    S = stride_of(w.hits)
    res['stride'] = S
    if not S:
        return res
    placed = place(w, S)
    slots, res['plus'] = aggregate(placed, res['N'])
    res['rows'] = classify(slots)
    res['placed'] = placed
    return res


# ------------------------------------------------------------------ printing
def group(w, hits, src, ops_map):
    """the accesses as text lines: one per (function, caller site), the fields of that function in it"""
    rows = collections.defaultdict(set)
    for h in hits:
        nm = src.name(h['fn'])
        head = '%s%s' % (sub(h['fn']), ' (%s)' % nm if nm else '')
        if h['own'] and h['own'].get('fn') is not None:
            cb = h['own']['cb']
            head = 'callback %s%s (inserted by %s +%X)' % (sub(cb), ' -> ' + head if cb != h['fn'] else '', sub(h['own']['fn']), h['own']['off'])
        tail = ''
        if h['via']:
            cf, cs = h['via']
            pv = ', '.join('r%s=%d' % (p[4:], v) for p, v in sorted(h['env'].items()))
            o = climb_ops(w, cf, ops_map) if ops_map is not None else []
            tail = '  <- %s 0x%08X%s%s' % (sub(cf), cs, ' %s' % pv if pv else '', '  [op %s]' % '/'.join(str(x) for x in o) if o else '')
        rows[(head, tail)].add((h['field'], h['w']))
    return sorted('%s %s%s' % (head, ', '.join('+%d %s' % f for f in sorted(fs)), tail) for (head, tail), fs in rows.items())


def lines(res, src, g_label, ops=True):
    w = res['walk']
    out = []
    if res['skipped']:
        return ['q slots %s: skipped: %s' % (g_label, res['skipped'])]
    if not res['stride']:
        return ['q slots %s: no slot-indexed access: %d functions hold the pointer, none indexes a table through it (no stride)' % (g_label, len(res['refs']))]
    N = res['N']
    ops_map = src.handler_ops() if ops and hasattr(src, 'handler_ops') else None
    hdr = res['header']
    out.append('q slots %s: the pointer [0x%08X] leads to a slot table: stride %d, %s; %d functions hold the pointer (the index\'s code refs), %d slot accesses placed'
               % (g_label, res['G'], res['stride'], ('%d slots (the header word stored by %s +%X)' % (N, sub(hdr[1]), hdr[2])) if hdr and N == hdr[0] else
                  ('%d slots (--slots)' % N) if N else 'slot count not known (--slots N)', len(res['refs']), len(res.get('placed', []))))
    if w.pw:
        out.append('pointer word written by: ' + '; '.join('%s +%X = %s' % (sub(f), o, v[:30]) for f, o, v in w.pw))
    rows = res['rows']
    keys = sorted(rows)
    sigs = {}
    for s in keys:
        r = rows[s]
        sigs[s] = (tuple(group(w, r['W'], src, ops_map)), tuple(group(w, r['cons'], src, ops_map)), tuple(group(w, r['own'], src, None)), r['flag'])
    i = 0
    flagged = []
    while i < len(keys):
        j = i
        while j + 1 < len(keys) and sigs[keys[j + 1]] == sigs[keys[i]] and keys[j + 1] == keys[j] + 1:
            j += 1
        a, b = keys[i], keys[j]
        label = ('slot %d' % a) if a == b else 'slots %d..%d' % (a, b)
        if res['plus'] and j == len(keys) - 1 and any(h['spec'][0] == 'd' for h in rows[b]['W']):
            label += '+'
        wr, cons, own, flag = sigs[keys[i]]
        out.append(label + ('   FLAG: written, never read by a consumer' if flag else ''))
        out.append('    writers   ' + ('\n              '.join(wr) if wr else 'none'))
        out.append('    readers   ' + ('\n              '.join(cons) if cons else 'none (consumers)'))
        if own:
            out.append('    own reads ' + '\n              '.join(own) + '   (the slot\'s own callback / writer bookkeeping)')
        if flag:
            flagged.append((a, b))
        i = j + 1
    ncut = len(w.cuts)
    for f in flagged:
        lab = ('slot %d' % f[0]) if f[0] == f[1] else 'slots %d..%d' % f
        out.append('FLAG %s: written, no consumer reads it  [%s over the %d functions that hold the pointer, %d cut(s)]' % (lab, 'C' if not ncut else 'L', len(res['refs']), ncut))
    if not flagged:
        out.append('no slot is written and unread  [%s over the %d functions that hold the pointer, %d cut(s)]' % ('C' if not ncut else 'L', len(res['refs']), ncut))
    for c in w.cuts[:8]:
        out.append('cut: ' + c)
    for n in w.notes[:4]:
        out.append('note: ' + n)
    return out


def parse(argv):
    G, slots_n, max_refs, ops = None, None, MAX_REFS, True
    i = 0
    while i < len(argv):
        a = argv[i]
        if a in ('--slots', '--max-refs'):
            if i + 1 >= len(argv) or not argv[i + 1].isdigit():
                raise SlotsError('%s wants a number' % a)
            if a == '--slots':
                slots_n = int(argv[i + 1])
            else:
                max_refs = int(argv[i + 1])
            i += 2
        elif a == '--no-ops':
            ops = False
            i += 1
        elif a.startswith('--'):
            raise SlotsError('unknown option %s (q slots -h)' % a)
        else:
            m = HEX_RE.match(a)
            if not m or G is not None:
                raise SlotsError('one global as g:ADDR or 0xADDR, got %r' % a)
            G = int(m.group(1), 16)
            i += 1
    if G is None:
        raise SlotsError('a global is needed: q slots g:0x8392E970 (q slots -h)')
    return G, slots_n, max_refs, ops


def main(argv, con):
    if not argv or argv[0] in ('-h', '--help'):
        print(__doc__)
        return 0 if argv else 2
    G, slots_n, max_refs, ops = parse(argv)
    src = RealSrc(con)
    res = analyse(src, G, slots_n, max_refs, ops)
    for ln in lines(res, src, 'g:0x%08X' % G, ops):
        print(ln)
    return 0
