r"""qflow_pass (S111 CONSRB lane A): the per-function FLOW SUMMARY. One forward pass over a function's instructions, no iteration.

    summary(fa, insns, helpers, tables, copiers) -> [(site, kind, atom, delta, x1, x2, x3)]

Value domain: a register / stack slot holds a linear form (const, ((atom, coeff), ...)) (qcomputed's lin_add / lin_scale). Atoms (text):
    a0..a7      r3..r10 at entry            s          r1 at entry (a slot is keyed by its offset from s)     e14 ..   any other register at entry
    r:SITE      r3 after the call at SITE   l:SITE     the word the 4- / 8-byte load at SITE read      v:SITE   a narrower load
    p:LABEL:rN  p:LABEL:sK   the phi at a join / loop head (register rN / stack slot K)
    u:SITE      the result of an instruction the pass does not model       x:TAG:rN   a register of unreachable code
Rules that make it a MAY summary (docs\research\s111\CONSRB.md section 1):
    * a join where the paths disagree makes a phi atom and one C row per incoming path: a value is never dropped at a join. A phi is LAZY: its C rows
      are written when the phi atom is first read (a register nobody reads after the join costs nothing);
    * a loop head (qcomputed.loop_body: the head + every instruction that reaches a back branch without passing the head) makes a phi atom for every
      register the loop body writes and for every stack slot; a slot first read inside a loop makes the head's phi on demand; the back branch adds its C row;
    * stack slots are state (stw / std to K(r1), lwz / ld from it; any other width over a slot is a U row); a stack address that leaves the function (a call
      argument, a stored value, a phi copy: the phi may go anywhere) makes H rows for the values at or above it, and from then on (in pass order) every stw
      into a slot at or above it is an H row too (a callee that got the address may keep it); a slot first read in a loop gets a phi at its innermost loop
      head that every enclosing loop's back edge also feeds;
    * an instruction that reads a register and is not modelled writes a U row and gives its destination a fresh u:SITE atom: nothing is consumed silently;
    * an INDIRECT call kills r0 / r3..r12: a killed register is DEAD (no argument row, no phi row). A DIRECT call (bl X) leaves them STALE: this image's
      LTCG code reads volatile registers a direct callee keeps (sub_83334AF0 reads r6 after bl 0x83333F08, sub_83318600 passes r4 on after bl 0x83318200:
      363 functions read one, FLOWPASS review), so a stale register that the code reads is its old value, and one left alone reaches the next call as an A
      row flagged CALL_STALE (an argument only if that callee reads it). r3 after any call is r:SITE (a callee that keeps r3 returns it: its own T row
      says so). A save / restore helper kills only r0 / r11 / r12 (DEAD); a restore helper gives r(N)..r31 their entry values back.
Event kinds (the row means; x1 / x2 / x3):
    R W   load / store at [atom + delta] (a constant base: atom 'K', delta = the address)      width / stride (0 exact, n, -1 unknown index) / flags
          flags: 1 float, 2 vector, 4 update form, 8 indexed mnemonic, 16 block (dcbz / dcbzl: the aligned block of `width` bytes that holds atom + delta).
          A stack slot access (base s) writes no row.  A constant base below 0x10000 writes none.
    A     at the call SITE argument k holds atom + delta                                        k / call kind (0 bl, 1 tail b, 2 bctrl, 3 tail bctr; + CALL_STALE 4:
          the register was not written since an earlier direct call) / direct target or 0
    T     at a return, r3 = atom + delta
    H     the 4-byte value atom + delta is stored into the cell [x1 + x2]                      base atom ('K' = a global word, 's' = a stack slot) / base offset / stride
    C     phi copy: atom x1 = atom + delta on one incoming path                                phi atom / 0 / 0     (a constant in the image pages is atom 'K')
    U     atom (+ delta) consumed by an unmodelled instruction                                  mnemonic class / 0 / 0
    V     the constant x1 (an image table start) is stored at [atom + delta]                   table address / stride / 0
    B     the block copy at SITE copies FROM atom + delta                                      dest atom ('K' / '?' too) / dest delta / size or -1
A form with an index term (`p + 4*idx`) is a row only where the row can say the stride (R / W / V / H bases); passed on, returned, stored or phi-copied
it is a U row of class 'scale' (the offset is not a constant: a cut, never a follow). Constants outside 0x82000000..0x84000000 write no A / T / H / C row
(the image is 0x82000000..0x83A60000: no image address lies outside; a heap address is never a constant, it comes from a call, a load or an argument).
What the rows cannot say, for the walk (lane B) to cut on: an H row into a base that is not the tracked object (an argument, a loaded word, a phi that may
be a stack address) is an escape; a callee that writes through a stack address it was passed changes the caller's slot without a row in the caller (the
caller's later read of that slot keeps the value the pass last saw there).
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qcomputed as qc  # noqa: E402  (lin_add / lin_scale / narrow / loop_body / written / is_call: QMISS7's, reviewed)
import qx7  # noqa: E402

VERSION = 2      # 2 (FLOWPASS review): stale registers over direct calls, sticky stack escapes, nested-loop slot phis, rotlwi 0 a move, lvsl / lvsr no read
KINDS = ('R', 'W', 'A', 'T', 'H', 'C', 'U', 'V', 'B')
CALL_BL, CALL_TAIL, CALL_IND, CALL_IND_TAIL = 0, 1, 2, 3
CALL_STALE = 4
USE_CLASSES = ('cmp', 'arith', 'scale', 'logic', 'float', 'idxstore', 'store8', 'vector', 'other')
M32 = 0xFFFFFFFF
LO, HI = qc.LO, qc.HI
MAXTERMS = 5
F_FLOAT, F_VEC, F_UPD, F_IDX, F_BLOCK = 1, 2, 4, 8, 16
lin_add, lin_scale, imm, MEM, REG = qc.lin_add, qc.lin_scale, qc.imm, qc.MEM, qc.REG

LD = {'lbz': 1, 'lhz': 2, 'lha': 2, 'lwz': 4, 'lwa': 4, 'ld': 8, 'lfs': 4, 'lfd': 8}
ST = {'stb': 1, 'sth': 2, 'stw': 4, 'std': 8, 'stfs': 4, 'stfd': 8}
LDX = {'lbzx': 1, 'lhzx': 2, 'lhax': 2, 'lwzx': 4, 'lwax': 4, 'ldx': 8, 'lfsx': 4, 'lfdx': 8, 'lwbrx': 4, 'lhbrx': 2, 'ldbrx': 8, 'lwarx': 4, 'ldarx': 8}
STX = {'stbx': 1, 'sthx': 2, 'stwx': 4, 'stdx': 8, 'stfsx': 4, 'stfdx': 8, 'stwbrx': 4, 'sthbrx': 2, 'stdbrx': 8, 'stwcx': 4, 'stdcx': 8, 'stfiwx': 4}
FLOATS = {'lfs', 'lfd', 'stfs', 'stfd', 'lfsx', 'lfdx', 'stfsx', 'stfdx', 'stfiwx'}
DCBZ = {'dcbz': 32, 'dcbz128': 128, 'dcbzl': 128, 'dcbzl128': 128}      # the generated code: dcbzl zeroes the 128-byte block, dcbz the 32-byte one
PASS = {'extsb', 'extsh', 'extsw', 'clrlwi', 'clrldi', 'mr'}
INSERT = {'rlwimi', 'rldimi'}
LOGIC = ('and', 'or', 'xor', 'nor', 'nand', 'not', 'eqv', 'cntlz', 'ori', 'xori', 'oris', 'xoris')
ARITH = ('add', 'sub', 'neg', 'mul', 'div')
SCALE = ('rl', 'sl', 'sr', 'rot', 'clr', 'exts')


class _Dead:
    __slots__ = ()


DEAD = _Dead()


class Stale:
    """a volatile register after a direct call: the callee may have kept it (LTCG). Read by the code, it is its old value v; passed to a call untouched,
    an A row flagged CALL_STALE"""
    __slots__ = ('v',)

    def __init__(self, v):
        self.v = v

    def __eq__(self, o):
        return o.__class__ is Stale and (o.v is self.v or o.v == self.v)

    def __ne__(self, o):
        return not self.__eq__(o)

    __hash__ = None


def fresh(v):
    """the value a READ of the register sees (a stale register: the value the callee kept)"""
    return v.v if v.__class__ is Stale else v


def s32(v):
    v &= M32
    return v - (1 << 32) if v & 0x80000000 else v


_AT = {}


def atomf(text):
    f = _AT.get(text)
    if f is None:
        f = _AT[text] = (0, ((text, 1),))
        if len(_AT) > 200000:
            _AT.clear()
    return f


class P:
    """a phi atom: its incoming (site, raw value) list; the C rows are written when it goes live (first read)"""
    __slots__ = ('text', 'incoming', 'live')

    def __init__(self, text):
        self.text, self.incoming, self.live = text, [], False


def entry_form(r, tag):
    if tag == 'in':
        n = int(r[1:])
        return atomf('a%d' % (n - 3)) if 3 <= n <= 10 else atomf('s') if n == 1 else atomf('e%d' % n)
    return atomf('x:%s:%s' % (tag, r))


class S:
    """registers (d: register -> a form, a P or DEAD) and stack slots (sl: offset from s -> (raw, width)) at one point; tag = what a register nobody wrote holds"""
    __slots__ = ('d', 'sl', 'tag')

    def __init__(self, d=None, sl=None, tag='in'):
        self.d = d if d is not None else {}
        self.sl = sl if sl is not None else {}
        self.tag = tag

    def raw(self, r):
        v = self.d.get(r)
        return v if v is not None else entry_form(r, self.tag)

    def copy(self):
        return S(dict(self.d), dict(self.sl), self.tag)


def _toks(ops):
    return [x.strip() for x in ops.split(',')] if ops else []


def _gcd_stride(others):
    g = 0
    for _a, c in others:
        g = math.gcd(g, abs(c))
    return g


def use_class(mn):
    if mn.startswith('cmp') or mn.startswith('fcmp'):
        return 'cmp'
    if mn.startswith('v'):
        return 'vector'
    if mn.startswith('f'):
        return 'float'
    if mn.startswith(SCALE):
        return 'scale'
    if mn.startswith(LOGIC):
        return 'logic'
    if mn.startswith(ARITH):
        return 'arith'
    return 'other'


class Pass:
    def __init__(self, fa, insns, helpers, tables, copiers):
        self.fa, self.insns, self.helpers, self.tables, self.copiers = fa, insns, helpers, tables, copiers
        self.rows, self.seen = [], set()
        self.cur = None
        self.site = 0
        self.inner = []
        self.encl = []
        self.loopP = {}
        self.esc = None

    # ---------------------------------------------------------------- rows
    def add(self, site, kind, atom, delta, x1=0, x2=0, x3=0):
        r = (site, kind, atom, delta, x1, x2, x3)
        if r not in self.seen:
            self.seen.add(r)
            self.rows.append(r)

    def use(self, site, form, cls):
        c, terms = form
        one = len(terms) == 1 and terms[0][1] == 1
        for atom, _k in terms:
            self.add(site, 'U', atom, s32(c) if one else 0, cls, 0, 0)

    def crow(self, site, q, raw):
        raw = fresh(raw)
        if raw is DEAD or raw is None:
            return
        f = atomf(raw.text) if raw.__class__ is P else raw
        c, terms = f
        if not terms:
            if LO <= c < HI:
                self.add(site, 'C', 'K', c, q.text, 0, 0)
        elif len(terms) == 1 and terms[0][1] == 1:
            self.add(site, 'C', terms[0][0], s32(c), q.text, 0, 0)
            if terms[0][0] == 's':
                self.stack_escape(site, s32(c))      # a stack address in a phi may go anywhere the phi goes
        else:
            self.use(site, f, 'scale')

    def live(self, p):
        if p.live:
            return
        stack = [p]
        while stack:
            q = stack.pop()
            if q.live:
                continue
            q.live = True
            for site, raw in q.incoming:
                if raw.__class__ is P and not raw.live:
                    stack.append(raw)
                self.crow(site, q, raw)

    def add_incoming(self, p, site, raw):
        raw = fresh(raw)
        if raw is DEAD or raw is None or raw is p:
            return
        p.incoming.append((site, raw))
        if p.live:
            if raw.__class__ is P:
                self.live(raw)
            self.crow(site, p, raw)

    # ---------------------------------------------------------------- values
    def res(self, v):
        if v.__class__ is Stale:
            v = v.v
        if v is DEAD:
            return atomf('x:dead')
        if v.__class__ is P:
            if not v.live:
                self.live(v)
            return atomf(v.text)
        return v

    def val(self, r):
        return self.res(self.cur.raw(r))

    def zval(self, tok):
        """a register operand that may be the literal 0 (rA of an indexed form / addi; the token `0` or r0 in the rA position)"""
        if tok == '0' or tok == 'r0':
            return (0, ())
        return self.val(tok)

    def emit_ptr(self, kind, site, form, x1, x2, x3):
        c, terms = form
        if not terms:
            if LO <= c < HI:
                self.add(site, kind, 'K', c, x1, x2, x3)
        elif len(terms) == 1 and terms[0][1] == 1:
            self.add(site, kind, terms[0][0], s32(c), x1, x2, x3)
            if terms[0][0] == 's' and kind in ('A', 'H'):
                self.stack_escape(site, s32(c))
        else:
            self.use(site, form, 'scale')

    def stack_escape(self, site, k):
        self.esc = k if self.esc is None else min(self.esc, k)
        for key, (raw, _w) in list(self.cur.sl.items()):
            if key >= k and raw is not DEAD:
                f = self.res(raw)
                if len(f[1]) == 1 and f[1][0][1] == 1:
                    self.add(site, 'H', f[1][0][0], s32(f[0]), 's', key, 0)
                elif not f[1] and LO <= f[0] < HI:
                    self.add(site, 'H', 'K', f[0], 's', key, 0)

    def bases(self, form, disp):
        """-> [(atom, delta, stride)] the cells a memory access at form + disp can touch ([] = a stack slot / a constant that is no address)"""
        c, terms = form
        c = (c + disp) & M32
        if not terms:
            return [('K', c, 0)] if c >= 0x10000 else []
        if any(a == 's' for a, _k in terms):
            return []
        ones = [(a, k) for a, k in terms if k == 1]
        if not ones:
            return [('K', c, _gcd_stride(terms))]
        out = []
        for a, k in ones:
            others = [t for t in terms if t[0] != a]
            out.append((a, s32(c), _gcd_stride(others) if others else 0))
        return out

    def slot_key(self, form, disp):
        c, terms = form
        if len(terms) == 1 and terms[0] == ('s', 1):
            return s32(c + disp)
        return None

    # ---------------------------------------------------------------- stack slots
    def slot_overlap(self, k, w):
        sl = self.cur.sl
        out = []
        for kk in range(k - 7, k + w):
            e = sl.get(kk)
            if e is not None and kk + e[1] > k and kk < k + w:
                out.append(kk)
        return out

    def slot_read(self, site, k, w, full):
        """-> the raw value a load of w bytes at slot k reads (full = a whole-register load: lwz / lwa / ld)"""
        sl = self.cur.sl
        e = sl.get(k)
        if full and e is not None and e[1] == w:
            return e[0]
        for kk in self.slot_overlap(k, w):
            if kk == k and full and sl[kk][1] == w:
                continue
            raw = sl[kk][0]
            if raw is not DEAD:
                self.use(site, self.res(raw), 'other')
        if full and e is None and not self.slot_overlap(k, w):
            h = self.inner[self.i]
            if h is not None:
                key = 's%d' % k
                lp = self.loopP[h]
                p = lp.get(key)
                if p is None:
                    p = lp[key] = P('p:%X:%s' % (self.insns[h][0], key))
                    for hh in self.encl[self.i]:      # an enclosing loop's back edge reaches this read too (the slot written after the inner loop)
                        if hh != h:
                            self.loopP[hh].setdefault(key, p)
                sl[k] = (p, w)
                return p
        return atomf(('l:%X' if full else 'v:%X') % site)

    def slot_write(self, k, w, raw):
        sl = self.cur.sl
        for kk in self.slot_overlap(k, w):
            del sl[kk]
        if raw is not None and raw is not DEAD:
            sl[k] = (raw, w)

    # ---------------------------------------------------------------- joins
    def merge(self, lst, a, extras=(), loopregs=(), loop=False):
        """the state at label a from the incoming (site, state) list (+ the extra incomings of a loop head)"""
        if not lst and not extras:
            return S(tag='j%X' % a)
        if len(lst) == 1 and not extras and not loop:
            return lst[0][1]
        allin = list(lst) + list(extras)
        tags = {s.tag for _x, s in allin}
        out = S(tag=tags.pop() if len(tags) == 1 else 'j%X' % a)
        keys = set()
        for _x, s in allin:
            keys.update(s.d)
        lp = self.loopP.get(self.i) if loop else None
        for key in keys | set(loopregs):
            raws = [(x, s.raw(key)) for x, s in allin]
            first = raws[0][1]
            if key not in loopregs and all(v is first or v == first for _x, v in raws):
                out.d[key] = first
                continue
            p = P('p:%X:%s' % (a, key))
            stale = any(v.__class__ is Stale for _x, v in raws) and all(v is DEAD or v.__class__ is Stale for _x, v in raws)
            for x, v in raws:
                v = fresh(v)
                if v is not DEAD:
                    p.incoming.append((x, v))
            out.d[key] = Stale(p) if stale else p
            if lp is not None and key in loopregs:
                lp[key] = p
        skeys = set()
        for _x, s in allin:
            skeys.update(s.sl)
        for key in skeys:
            es = [(x, s.sl.get(key)) for x, s in allin]
            first = es[0][1]
            if not loop and all(e == first for _x, e in es) and first is not None:
                out.sl[key] = first
                continue
            ws = {e[1] for _x, e in es if e is not None}
            p = P('p:%X:s%d' % (a, key))
            for x, e in es:
                if e is not None and e[0] is not DEAD:
                    p.incoming.append((x, e[0]))
            out.sl[key] = (p, ws.pop() if len(ws) == 1 else 0)
            if lp is not None:
                lp['s%d' % key] = p
        return out

    def back_edge(self, h, site):
        lp = self.loopP.get(h)
        if not lp:
            return
        cur = self.cur
        for key, p in lp.items():
            if key[0] == 'r':
                raw = cur.raw(key)
            else:
                e = cur.sl.get(int(key[1:]))
                raw = e[0] if e is not None else None
            if raw is None or raw is p:
                continue
            self.add_incoming(p, site, raw)

    # ---------------------------------------------------------------- the pass
    def run(self):
        insns = self.insns
        n = len(insns)
        addrs = {x[0]: i for i, x in enumerate(insns)}
        targets, back = set(), {}
        preds = [[] for _ in insns]
        norm = [x[1].rstrip('+-') for x in insns]
        for i, (a, mn, ops, cases) in enumerate(insns):
            tg, falls = qx7.branch_info(norm[i], ops, cases)
            if falls and i + 1 < n:
                preds[i + 1].append(i)
            if qc.is_call(norm[i]):
                tg = []
            for t in tg:
                if t in addrs:
                    targets.add(t)
                    preds[addrs[t]].append(i)
                    if addrs[t] <= i:
                        back.setdefault(t, []).append(i)
        self.inner = [None] * n
        self.encl = [[] for _ in insns]
        region_w = {}
        for t in sorted(back, key=lambda t: addrs[t]):
            h = addrs[t]
            reg = qc.loop_body(h, back[t], preds)
            w = set()
            for k in reg:
                x = insns[k]
                w |= qc.written(norm[k], _toks(x[2]))
                if norm[k] == 'lmw' and x[2] and REG.match(_toks(x[2])[0]):
                    w |= {'r%d' % j for j in range(int(_toks(x[2])[0][1:]), 32)}
                self.inner[k] = h
                self.encl[k].append(h)
            region_w[h] = (w, reg)
        pend = {}
        self.cur = S()
        reach = True
        for i in range(n):
            self.i = i
            a, mn, ops, cases = insns[i]
            if a in targets:
                lst = ([(insns[i - 1][0] if i else a, self.cur)] if reach else []) + pend.pop(a, [])
                if a in back:
                    w, reg = region_w[i]
                    extras = []
                    for k in reg:
                        if k != i:
                            extras += pend.get(insns[k][0], [])
                    self.loopP[i] = {}
                    self.cur = self.merge(lst, a, extras, w, True)
                else:
                    self.cur = self.merge(lst, a)
                reach = True
            elif not reach:
                self.cur = S(tag='u%X' % a)
                reach = True
            self.step(a, mn, norm[i], _toks(ops))
            tg, falls = qx7.branch_info(norm[i], ops, cases)
            if not qc.is_call(norm[i]):
                for t in tg:
                    if t in addrs:
                        if addrs[t] > i:
                            pend.setdefault(t, []).append((a, self.cur.copy()))
                        else:
                            self.back_edge(addrs[t], a)
            reach = falls
        out = self.rows
        out.sort(key=lambda r: r[0])
        return out

    # ---------------------------------------------------------------- one instruction
    def step(self, site, mn0, mn, p):
        cur = self.cur
        d = cur.d
        base = mn.rstrip('.')
        if mn[0] == 'b':
            self.branch(site, mn, p)
            return
        if base in LD or (base.endswith('u') and base[:-1] in LD):
            self.dform(site, base, p, True)
            return
        if base in ST or (base.endswith('u') and base[:-1] in ST):
            self.dform(site, base, p, False)
            return
        if base in ('lvsl', 'lvsr') and len(p) == 3:      # a permute control from the address: no memory is read
            for tok in ([] if p[1] in ('0', 'r0') else [p[1]]) + [p[2]]:
                if REG.match(tok):
                    self.use_reg(site, tok, 'vector')
            return
        xl = base in LDX or base.startswith('lv') or (base.endswith('ux') and base[:-2] + 'x' in LDX)
        xs = base in STX or base.startswith('stv') or (base.endswith('ux') and base[:-2] + 'x' in STX)
        if xl or xs:
            if len(p) == 3:
                self.xform(site, base, p, xl)
                return
        if base in DCBZ and len(p) == 2:      # rA = 0 is the literal 0, rB is always a register
            f = lin_add(self.zval(p[0]), self.val(p[1]))
            for atom, delta, stride in self.bases(f, 0):
                self.add(site, 'W', atom, delta, DCBZ[base], stride, F_IDX | F_BLOCK)
            return
        if base in ('lmw', 'stmw') and len(p) == 2:
            m = MEM.match(p[1])
            if m and REG.match(p[0]):
                bf = (0, ()) if m.group(2) == 'r0' else self.val(m.group(2))
                disp = imm(m.group(1))
                first = int(p[0][1:])
                for atom, delta, stride in self.bases(bf, disp):
                    self.add(site, 'R' if base == 'lmw' else 'W', atom, delta, 4 * (32 - first), stride, 0)
                for r in range(first, 32):
                    if base == 'lmw':
                        d['r%d' % r] = atomf('l:%X' % site)
                    else:
                        self.use_reg(site, 'r%d' % r, 'other')
                return
        if base in ('mtctr', 'mtlr'):
            return
        if base in ('nop', 'sync', 'isync', 'eieio', 'lwsync', 'ptesync') or base.startswith(('dcb', 'icbi', 'tw', 'td')):
            return
        self.arith(site, base, p)

    def use_reg(self, site, r, cls):
        v = self.cur.raw(r)
        if v is DEAD:
            return
        f = self.res(v)
        if f[1]:
            self.use(site, f, cls)

    # ---------------------------------------------------------------- calls, branches, returns
    def args(self, site, kind, target):
        for k in range(8):
            r = 'r%d' % (3 + k)
            v = self.cur.raw(r)
            flag = 0
            if v.__class__ is Stale:
                v, flag = v.v, CALL_STALE
            if v is DEAD:
                continue
            self.emit_ptr('A', site, self.res(v), k, kind | flag, target)

    def call_kill(self, site, direct=True):
        cur = self.cur
        d = cur.d
        for r in qx7.VOLATILE:
            if direct:
                v = cur.raw(r)
                d[r] = v if (v is DEAD or v.__class__ is Stale) else Stale(v)
            else:
                d[r] = DEAD
        d['r3'] = atomf('r:%X' % site)

    def branch(self, site, mn, p):
        cur = self.cur
        d = cur.d
        tgt = imm(p[-1]) if p and imm(p[-1]) is not None and not p[-1].startswith('r') else None
        if qc.is_call(mn):
            hn = self.helpers.get(tgt) if (mn == 'bl' and isinstance(self.helpers, dict)) else None
            if mn == 'bl' and tgt is not None and tgt in self.helpers:
                for r in ('r0', 'r11', 'r12'):
                    d[r] = DEAD
                if hn and 'rest' in hn and 'gpr' in hn:
                    try:
                        for j in range(int(hn.rsplit('_', 1)[1]), 32):
                            d.pop('r%d' % j, None)
                    except ValueError:
                        pass
                return
            kind = CALL_BL if tgt is not None else CALL_IND
            self.args(site, kind, tgt or 0)
            self.copy_call(site, tgt)
            self.call_kill(site, tgt is not None)
            return
        if mn == 'blr' or (mn.endswith('lr') and not mn.endswith('rl')):
            v = cur.raw('r3')
            if v is not DEAD:
                self.emit_ptr('T', site, self.res(v), 0, 0, 0)
            return
        if mn == 'bctr' or (mn.endswith('ctr') and not mn.endswith('ctrl')):
            return self._ctr_branch(site, mn)
        if tgt is not None and not self._inside(tgt):
            if tgt in self.helpers and mn == 'b':
                v = cur.raw('r3')
                if v is not DEAD:
                    self.emit_ptr('T', site, self.res(v), 0, 0, 0)
                return
            self.args(site, CALL_TAIL, tgt)
            self.copy_call(site, tgt)

    def _ctr_branch(self, site, mn):
        if mn == 'bctr' and self.insns[self.i][3]:
            return
        self.args(site, CALL_IND_TAIL, 0)

    def _inside(self, t):
        s = getattr(self, '_as', None)
        if s is None:
            s = self._as = {x[0] for x in self.insns}
        return t in s

    def copy_call(self, site, tgt):
        cp = self.copiers.get(tgt) if tgt is not None else None
        if not cp:
            return
        src, dst, size = cp
        sf = fresh(self.cur.raw('r%d' % src))
        df = fresh(self.cur.raw('r%d' % dst))
        zf = fresh(self.cur.raw('r%d' % size))
        if sf is DEAD:
            return
        sf = self.res(sf)
        if df is DEAD:
            da, dd = '?', 0
        else:
            df = self.res(df)
            if len(df[1]) == 1 and df[1][0][1] == 1:
                da, dd = df[1][0][0], s32(df[0])
            elif not df[1]:
                da, dd = 'K', df[0]
            else:
                da, dd = '?', 0
        sz = -1
        if zf is not DEAD:
            zf = self.res(zf)
            if not zf[1]:
                sz = zf[0]
        c, terms = sf
        if not terms:
            if LO <= c < HI:
                self.add(site, 'B', 'K', c, da, dd, sz)
        elif len(terms) == 1 and terms[0][1] == 1:
            self.add(site, 'B', terms[0][0], s32(c), da, dd, sz)
        else:
            self.use(site, sf, 'scale')

    # ---------------------------------------------------------------- loads / stores
    def dform(self, site, base, p, is_load):
        cur = self.cur
        d = cur.d
        upd = base.endswith('u') and base[:-1] in (LD if is_load else ST)
        name = base[:-1] if upd else base
        w = (LD if is_load else ST)[name]
        m = MEM.match(p[1]) if len(p) > 1 else None
        if not m or not p:
            self.arith(site, base, p)
            return
        disp, breg = imm(m.group(1)), m.group(2)
        bf = (0, ()) if breg == 'r0' else self.val(breg)
        flags = (F_FLOAT if name in FLOATS else 0) | (F_UPD if upd else 0)
        k = self.slot_key(bf, disp)
        rd = p[0]
        gpr = bool(REG.match(rd))
        if is_load:
            if k is not None:
                if gpr:
                    full = name in ('lwz', 'lwa', 'ld')
                    v = self.slot_read(site, k, w, full)
                    d[rd] = v
                else:
                    for kk in self.slot_overlap(k, w):
                        raw = cur.sl[kk][0]
                        if raw is not DEAD:
                            self.use(site, self.res(raw), 'float')
            else:
                for atom, delta, stride in self.bases(bf, disp):
                    self.add(site, 'R', atom, delta, w, stride, flags)
                if gpr:
                    d[rd] = atomf(('l:%X' if w >= 4 else 'v:%X') % site)
        else:
            raw = fresh(cur.raw(rd)) if gpr else None
            if k is not None:
                self.slot_write(k, w, raw if (gpr and name in ('stw', 'std')) else None)
                if gpr and name not in ('stw', 'std') and raw is not DEAD:
                    self.use_reg(site, rd, 'other')
                elif gpr and raw is not DEAD and self.esc is not None and k + w > self.esc:      # into an escaped slot: a callee may hold its address
                    if name == 'stw':
                        self.emit_ptr('H', site, self.res(raw), 's', k, 0)
                    else:
                        self.use(site, self.res(raw), 'store8')
            else:
                bs = self.bases(bf, disp)
                for atom, delta, stride in bs:
                    self.add(site, 'W', atom, delta, w, stride, flags)
                if gpr and raw is not DEAD:
                    self.store_value(site, name, self.res(raw), bs, False)
        if upd:
            d[breg] = lin_add(bf, (disp & M32, ()))
            if is_load and gpr and rd == breg:
                d[rd] = atomf('l:%X' % site)

    def store_value(self, site, name, f, bs, idx):
        c, terms = f
        if not terms and not (LO <= c < HI):
            return
        if not terms and name == 'stw' and not idx and c in self.tables:
            for atom, delta, stride in bs:
                self.add(site, 'V', atom, delta, c, stride, 0)
            return
        if idx:
            self.use(site, f, 'idxstore')
        elif name == 'stw':
            for atom, delta, stride in bs:
                self.emit_ptr('H', site, f, atom, delta, stride)
            if not bs:
                self.emit_ptr('H', site, f, '?', 0, 0)
        elif name == 'std':
            self.use(site, f, 'store8')
        else:
            self.use(site, f, 'other')

    def xform(self, site, base, p, is_load):
        cur = self.cur
        d = cur.d
        upd = base.endswith('ux') and (base[:-2] + 'x') in (LDX if is_load else STX)
        name = base[:-2] + 'x' if upd else base
        vec = base.startswith('lv') or base.startswith('stv')
        if vec:
            w = 4 if 'ewx' in base else 2 if 'ehx' in base else 1 if 'ebx' in base else 16
        else:
            w = (LDX if is_load else STX).get(name, 4)
        flags = F_IDX | (F_UPD if upd else 0) | (F_FLOAT if name in FLOATS else 0) | (F_VEC if vec else 0)
        ra, rb = p[1], p[2]
        fa = (0, ()) if ra in ('0', 'r0') else self.val(ra)
        fb = (0, ()) if rb == '0' else self.val(rb)
        bf = lin_add(fa, fb)
        if len(bf[1]) > MAXTERMS:
            self.use(site, bf, 'scale')
            bf = (0, ())
        k = self.slot_key(bf, 0)
        rd = p[0]
        gpr = bool(REG.match(rd))
        if is_load:
            if k is not None:
                if gpr:
                    d[rd] = self.slot_read(site, k, w, name in ('lwzx', 'lwax', 'ldx'))
                else:
                    for kk in self.slot_overlap(k, w):
                        raw = cur.sl[kk][0]
                        if raw is not DEAD:
                            self.use(site, self.res(raw), 'vector' if vec else 'float')
            else:
                for atom, delta, stride in self.bases(bf, 0):
                    self.add(site, 'R', atom, delta, w, stride, flags)
                if gpr:
                    d[rd] = atomf(('l:%X' if w >= 4 else 'v:%X') % site)
        else:
            raw = fresh(cur.raw(rd)) if gpr else None
            if k is not None:
                self.slot_write(k, w, None)
                if gpr and raw is not DEAD:
                    self.use_reg(site, rd, 'idxstore')
            else:
                bs = self.bases(bf, 0)
                for atom, delta, stride in bs:
                    self.add(site, 'W', atom, delta, w, stride, flags)
                if gpr and raw is not DEAD:
                    f = self.res(raw)
                    if f[1]:
                        self.use(site, f, 'idxstore')
        if upd:
            if ra not in ('0', 'r0'):
                d[ra] = bf
            if is_load and gpr and rd == ra:
                d[rd] = atomf('l:%X' % site)

    # ---------------------------------------------------------------- arithmetic and the default arm
    def arith(self, site, mn, p):
        cur = self.cur
        d = cur.d
        if not p:
            return
        rd = p[0]
        nodest = mn.startswith(('cmp', 'fcmp', 'mt')) or mn in ('sc',)
        if nodest or not REG.match(rd):
            cls = use_class(mn)
            for tok in p:
                if REG.match(tok):
                    self.use_reg(site, tok, cls)
            return
        v = None
        a = p[1] if len(p) > 1 else ''
        if mn == 'lis' and imm(a) is not None:
            v = ((imm(a) & 0xFFFF) << 16 & M32, ())
        elif mn == 'li' and imm(a) is not None:
            v = (imm(a) & M32, ())
        elif (mn == 'mr' and REG.match(a)) or (mn == 'rotlwi' and len(p) == 3 and REG.match(a) and imm(p[2]) == 0):      # rotlwi rD,rA,0: a 32-bit move
            d[rd] = fresh(cur.raw(a))
            return
        elif mn in PASS and REG.match(a) and (len(p) == 2 or imm(p[2]) is not None):
            v = qc.narrow(mn, p, self.val(a))
        elif mn in ('addi', 'addic') and len(p) == 3 and REG.match(a) and imm(p[2]) is not None:
            v = lin_add(self.zval(a) if (a == 'r0' and mn == 'addi') else self.val(a), (imm(p[2]) & M32, ()))
        elif mn == 'subfic' and len(p) == 3 and REG.match(a) and imm(p[2]) is not None:
            v = lin_add((imm(p[2]) & M32, ()), self.val(a), -1)
        elif mn == 'addis' and len(p) == 3 and REG.match(a) and imm(p[2]) is not None:
            v = lin_add(self.val(a), (((imm(p[2]) & 0xFFFF) << 16) & M32, ()))
        elif mn == 'ori' and len(p) == 3 and imm(p[2]) is not None:
            x = self.val(a)
            if not x[1]:
                v = (x[0] | (imm(p[2]) & 0xFFFF), ())
        elif mn == 'oris' and len(p) == 3 and imm(p[2]) is not None:
            x = self.val(a)
            if not x[1]:
                v = (x[0] | ((imm(p[2]) & 0xFFFF) << 16), ())
        elif mn == 'add' and len(p) == 3 and REG.match(a) and REG.match(p[2]):
            v = lin_add(self.val(a), self.val(p[2]))
        elif mn == 'subf' and len(p) == 3 and REG.match(a) and REG.match(p[2]):
            v = lin_add(self.val(p[2]), self.val(a), -1)
        elif mn == 'neg' and REG.match(a):
            v = lin_scale(self.val(a), -1)
        elif mn == 'mulli' and len(p) == 3 and REG.match(a) and imm(p[2]) is not None:
            v = lin_scale(self.val(a), imm(p[2]))
        elif mn == 'mullw' and len(p) == 3 and REG.match(a) and REG.match(p[2]):
            x, y = self.val(a), self.val(p[2])
            if not y[1]:
                v = lin_scale(x, y[0])
            elif not x[1]:
                v = lin_scale(y, x[0])
        elif mn == 'rlwinm' and len(p) == 5 and REG.match(a):
            sh, mb, me = imm(p[2]), imm(p[3]), imm(p[4])
            if sh is not None and mb == 0 and me == 31 - sh:
                v = lin_scale(self.val(a), 1 << sh)
        elif mn in ('mflr', 'mfctr', 'mfcr', 'mfocrf', 'mfmsr', 'mftb', 'mfspr', 'mfvscr') or (len(p) == 1):
            d[rd] = atomf('u:%X' % site)
            return
        if v is not None and len(v[1]) > MAXTERMS:
            self.use(site, v, 'scale')
            v = None
        if v is None:
            cls = use_class(mn)
            for tok in (p if mn in INSERT else p[1:]):
                if REG.match(tok):
                    self.use_reg(site, tok, cls)
            v = atomf('u:%X' % site)
        d[rd] = v


def summary(fa, insns, helpers, tables, copiers):
    """fa: the function's address. insns: qx7._read_body's list [[addr, mnemonic, operands, switch cases or None], ...].
    helpers: {save / restore helper address: name} (a set works too: a call of one kills r0 / r11 / r12 only and makes no r:SITE; a __rest*gpr* helper gives
    r(N)..r31 their entry values back). tables: a container of image table starts (a V row). copiers: {callee: (src reg number, dest reg number, size reg number)}.
    -> the event rows of the function, in address order."""
    return Pass(fa, insns, helpers, tables, copiers).run()


def atoms_of(rows):
    """-> {atom: [rows]}: the summary grouped by the value it is about (what `q flow FUNC` prints)"""
    out = {}
    for r in rows:
        out.setdefault(r[2], []).append(r)
    return out
