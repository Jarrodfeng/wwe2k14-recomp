r"""qflow_walksound_lint (S111 FLOWCLASS, asked by the FLOWWALK review): the walk (tools\q\qflow.py) against a brute-force path enumeration of the same
planted listings. 0 game runs, 0 game data: every listing is our own invented instruction sequence.

    py -I tools\q\qflow_walksound_lint.py [--selftest]

For each planted shape (every row kind of the pass: R / W, A (a sub-object, a stale register), T (a return), H (a self hold read back, an escaped
stack slot), C (a phi join), U, V (a class born and called), B (a block copy and its alias)), the ENUMERATOR runs the listing concretely on every path
(both ways of every conditional branch, loops to LOOP visits per path, calls followed into their bodies, a memcpy copying cells, an allocator
returning the object, a vptr read back from memory resolving the CTR target through the planted tables): every load / store whose address is the
object + k (or a cell of a copy of the object) is an ACCESS (function, site, k, the call stack of (caller, call site)). The lint FAILS when an access is
neither a hit of the walk at that site whose offset lattice holds k, nor under a cut: a cut in the access's own function, a cut AT a call site on its
call stack (the call it was reached through), or, for an access through a pointer the enumerator read back from memory that is not the object, the
stack or a copy (it left through that memory) or got back from an indirect call, an escape cut or a cut at a return (FLOWCLASS review: a cut anywhere in
a function on the stack excused every access below it, so a cut in the entry function made a shape check nothing; an escape the walk cut correctly
could not be expressed). For a --ret origin the accesses made inside the origin function's own call (before it returns: its construction) are not the
walk's question and are not counted.
Review shapes (FLOWCLASS review): a must caller entering before a phi-fed one, a base delta arriving after its hold, a continuation joining an entry
after its return, a vptr store reached on an entry lattice (> MAX_DELTAS deltas) with the birth seen, a frame copy read through a frame pointer and in a
loop, a return through a field call (shape F) and through an open member-pointer call after a virtual call, a class born and called through its slot.
S112 FLOWGAPS shapes (tools\q\qflow_walksound_gaps.py): strided R / W rows and holds into globals, tail-call returns, registers past r10 read at entry
(the enumerator passes r14 .. r31 to a callee), class objects whose table pointer is copied / loaded (a --class origin: its class-level cuts excuse the
case's accesses), and the r13 twin.
--selftest: planted wrong walks (an argument offset dropped, block copies not walked, a stale register never an argument, one per review shape, entry
registers ignored, a leaving class table pointer ignored) must each FAIL the lint.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qflow  # noqa: E402
import qflow_class_cases as cc  # noqa: E402
import qflow_selftest as qs  # noqa: E402

LOOP = 3
MAX_STATES = 20000
OBJ = 'o'


class Enum:
    """the concrete runner: a value is (base, off) with base 'o' (the object), ('x', n) (another object), ('s', n) (a stack frame), 'i' (a plain
    number: off is the number) or 'u' (unknown)"""

    def __init__(self, plant, alloc=(), copiers=None):
        self.P, self.alloc, self.copiers = plant, set(alloc), copiers or {}
        self.alloc2 = set(getattr(plant, 'alloc2', ()))      # S112 FLOWGAPS: allocators that return a fresh object (a template of a copy)
        self.n = 0
        self.acc = []
        self.states = 0

    def fresh(self):
        self.n += 1
        return (('x', self.n), 0)

    def addr(self, v, k):
        if v[0] == 'i':
            return ('g', v[1] + k)
        if v[0] == 'u':
            return None
        return (v[0], v[1] + k)

    def access(self, func, site, a, w, rw, stack, mem, esc=False):
        if a is None:
            return
        if a[0] == OBJ:
            self.acc.append((func, site, a[1], w, rw, tuple(stack), esc))
        sh = mem.get(('shadow', a))
        if sh is not None:
            self.acc.append((func, site, sh, w, rw, tuple(stack), esc))

    @staticmethod
    def loaded(ad, v):
        """the value read from the cell ad: an object pointer read back from memory that is not the object, the stack or a global is marked 'esc'
        (it reached that memory through an escape)"""
        if v[0] == OBJ and ((isinstance(ad[0], tuple) and ad[0][0] == 'x') or ad[0] == 'g'):      # S112: a global word too (a hold into a global that left the walk)
            return (v[0], v[1], 'esc')
        return v

    def run(self, func, regs, mem, stack):
        """-> [(regs, mem)] of every path through func"""
        ins = self.P.funcs[func]
        at = {x[0]: i for i, x in enumerate(ins)}
        out = []
        todo = [(0, dict(regs), dict(mem), {})]
        while todo:
            i, r, m, vis = todo.pop()
            while True:
                self.states += 1
                if self.states > MAX_STATES or i >= len(ins):
                    break
                a, mn, ops, _c = ins[i]
                vis[i] = vis.get(i, 0) + 1
                if vis[i] > LOOP:
                    break
                o = [x.strip() for x in ops.split(',')] if ops else []
                g = lambda x: r.get(x, ('u', 0))      # noqa: E731
                mn = mn.rstrip('.')
                if mn in ('lwz', 'lbz', 'lhz', 'ld', 'lfd'):
                    k, b = o[1][:-1].split('(')
                    ad = self.addr(g(b), int(k))
                    w = {'lwz': 4, 'lbz': 1, 'lhz': 2, 'ld': 8, 'lfd': 8}[mn]
                    self.access(func, a, ad, w, 'R', stack, m, len(g(b)) > 2)
                    if ad is not None and ad[0] == 'g' and ad[1] in self.P.words:
                        r[o[0]] = ('i', self.P.words[ad[1]])
                    elif mn == 'lwz' and ad is not None:
                        if ad not in m:
                            m[ad] = self.fresh()
                        r[o[0]] = self.loaded(ad, m[ad])
                    else:
                        r[o[0]] = ('u', 0)
                elif mn in ('lwzx', 'stwx'):      # S112 FLOWGAPS: the indexed forms
                    x, y = g(o[1]) if o[1] != '0' else ('i', 0), g(o[2])
                    ad = (x[0], x[1] + y[1]) if y[0] == 'i' else (y[0], y[1] + x[1]) if x[0] == 'i' else None
                    if ad is not None and ad[0] == 'i':
                        ad = ('g', ad[1])
                    self.access(func, a, ad, 4, 'R' if mn == 'lwzx' else 'W', stack, m, len(x) > 2 or len(y) > 2)
                    if mn == 'lwzx':
                        r[o[0]] = self.loaded(ad, m[ad]) if ad is not None and ad in m else ('u', 0)
                    elif ad is not None:
                        m[ad] = g(o[0])[:2]
                elif mn in ('stw', 'stb', 'sth', 'std', 'stwu'):
                    k, b = o[1][:-1].split('(')
                    ad = self.addr(g(b), int(k))
                    w = {'stw': 4, 'stwu': 4, 'stb': 1, 'sth': 2, 'std': 8}[mn]
                    self.access(func, a, ad, w, 'W', stack, m, len(g(b)) > 2)
                    if ad is not None:
                        m[ad] = g(o[0])[:2] if w == 4 else ('u', 0)
                    if mn == 'stwu':
                        r[b] = (g(b)[0], g(b)[1] + int(k))
                elif mn == 'addi':
                    v = g(o[1]) if o[1] != '0' else ('i', 0)
                    r[o[0]] = (v[0], v[1] + int(o[2], 0)) + tuple(v[2:])
                elif mn == 'add':
                    x, y = g(o[1]), g(o[2])
                    r[o[0]] = (x[0], x[1] + y[1]) + tuple(x[2:]) if y[0] == 'i' else (y[0], y[1] + x[1]) + tuple(y[2:]) if x[0] == 'i' else ('u', 0)
                elif mn == 'mr':
                    r[o[0]] = g(o[1])
                elif mn == 'li':
                    r[o[0]] = ('i', int(o[1], 0))
                elif mn == 'lis':
                    r[o[0]] = ('i', (int(o[1], 0) << 16) & 0xFFFFFFFF)
                elif mn == 'rlwinm':
                    r[o[0]] = g(o[1]) if o[2] == '0' else ('u', 0)
                elif mn == 'slwi':      # S112 FLOWGAPS: a scaled index (a plain number shifted; anything else is unknown)
                    v = g(o[1])
                    r[o[0]] = ('i', (v[1] << int(o[2], 0)) & 0xFFFFFFFF) if v[0] == 'i' else ('u', 0)
                elif mn.startswith('cmp'):
                    pass
                elif mn == 'mtctr':
                    r['ctr'] = g(o[0])
                elif mn in ('beq', 'bne', 'blt', 'bgt', 'ble', 'bge'):
                    t = int(o[-1], 16)
                    if t not in at:      # S112 FLOWGAPS: a conditional branch to another function: a tail call on that path
                        for r2, m2 in self.call(t, r, m, stack + [(func, a)]):
                            out.append((r2, m2))
                    else:
                        todo.append((at[t], dict(r), dict(m), dict(vis)))
                elif mn == 'b':
                    t = int(o[0], 16)
                    if t in at:
                        i = at[t]
                        continue
                    for r, m in self.call(t, r, m, stack + [(func, a)]):
                        out.append((r, m))
                    break
                elif mn == 'bl':
                    t = int(o[0], 16)
                    res = self.call(t, r, m, stack + [(func, a)])
                    for r2, m2 in res[1:]:
                        todo.append((i + 1, r2, m2, dict(vis)))
                    if not res:
                        break
                    r, m = res[0]
                elif mn in ('bctrl', 'bctr'):
                    t = r.get('ctr', ('u', 0))
                    if t[0] != 'i' or t[1] not in self.P.funcs:
                        r = dict(r)
                        r['r3'] = ('u', 0)      # an unresolved target: its effects are outside the enumeration
                    else:
                        res = [(dict(r2, r3=self.indirect_ret(r2.get('r3', ('u', 0)))), m2) for r2, m2 in self.call(t[1], r, m, stack + [(func, a)])]
                        if mn == 'bctr':
                            out.extend(res)
                            break
                        for r2, m2 in res[1:]:
                            todo.append((i + 1, r2, m2, dict(vis)))
                        if not res:
                            break
                        r, m = res[0]
                elif mn == 'blr':
                    out.append((r, m))
                    break
                else:
                    raise ValueError('the enumerator does not model %s %s (sub_%08X+0x%X)' % (mn, ops, func, a - func))
                i += 1
        return out

    @staticmethod
    def indirect_ret(v):
        """r3 after an indirect call: an object pointer it returns is marked 'esc' (a return the walk may not place: a cut at the return excuses it)"""
        return (v[0], v[1], 'esc') if v[0] == OBJ else v

    def call(self, t, r, m, stack):
        if t in self.alloc:
            r = dict(r)
            r['r3'] = (OBJ, 0)
            return [(r, m)]
        if t in self.alloc2:
            r = dict(r)
            r['r3'] = self.fresh()
            return [(r, m)]
        if t in self.copiers:
            s, d, z = self.copiers[t]
            sv, dv, zv = r.get('r%d' % s, ('u', 0)), r.get('r%d' % d, ('u', 0)), r.get('r%d' % z, ('u', 0))
            m = dict(m)
            if zv[0] == 'i':
                for k in range(zv[1]):
                    sa, da = self.addr(sv, k), self.addr(dv, k)
                    if sa is None or da is None:
                        continue
                    self.access(stack[-1][0], None, sa, 1, 'R', stack, m)
                    if sa[0] == OBJ:
                        m[('shadow', da)] = sa[1]
                    elif ('shadow', sa) in m:
                        m[('shadow', da)] = m[('shadow', sa)]
                    if sa in m and k % 4 == 0:
                        m[da] = m[sa][:2]
            r = dict(r)
            r['r3'] = dv
            return [(r, m)]
        if t not in self.P.funcs or len(stack) > 12:
            return [(r, m)]
        regs = {k: v for k, v in r.items() if k in ('r%d' % n for n in range(1, 32))}      # S112 FLOWGAPS: r14..r31 too (an LTCG callee reads them)
        regs['r1'] = (('s', len(stack)), 0)
        outs = self.run(t, regs, m, stack)
        res = []
        for r2, m2 in outs:
            rr = dict(r)
            for k in ('r0', 'r3', 'r4', 'r5', 'r6', 'r7', 'r8', 'r9', 'r10', 'r11', 'r12'):
                if k in r2:
                    rr[k] = r2[k]
            res.append((rr, m2))
        return res


def base_shapes(P):
    """lane B's row shapes on the plant (sub-object, phi join, stale register, identity return, held cell, escaped slot, a class born and called)"""
    f = {}
    f['SO'], f['S'] = 0x82408000, 0x82408100
    P.add(f['S'], ['lwz r5,4(r3)', 'blr'])
    P.add(f['SO'], ['addi r3,r3,20', 'bl 0x%08x' % f['S'], 'blr'])
    f['PJ'] = 0x82408200
    P.add(f['PJ'], ['cmpwi cr6,r5,0', 'beq cr6,@L', 'addi r3,r3,8', 'L:', 'lwz r6,4(r3)', 'blr'])
    f['ST'], f['Z'], f['RD'] = 0x82408300, 0x82408400, 0x82408500
    P.add(f['Z'], ['li r3,0', 'blr'])
    P.add(f['RD'], ['lwz r5,44(r4)', 'blr'])
    P.add(f['ST'], ['mr r4,r3', 'bl 0x%08x' % f['Z'], 'bl 0x%08x' % f['RD'], 'blr'])
    f['ID'], f['IC'] = 0x82408600, 0x82408700
    P.add(f['ID'], ['blr'])
    P.add(f['IC'], ['bl 0x%08x' % f['ID'], 'lwz r6,12(r3)', 'blr'])
    f['HC'] = 0x82408800
    P.add(f['HC'], ['stw r3,16(r3)', 'lwz r5,16(r3)', 'lwz r6,8(r5)', 'blr'])
    f['ES'], f['ER'] = 0x82408900, 0x82408A00
    P.add(f['ER'], ['lwz r5,4(r3)', 'lwz r6,28(r5)', 'blr'])
    P.add(f['ES'], ['mr r30,r3', 'stwu r1,-64(r1)', 'addi r3,r1,20', 'stw r30,24(r1)', 'bl 0x%08x' % f['ER'], 'addi r1,r1,64', 'blr'])
    T = 0x82016000
    f['K'], f['M'], f['DUM'], f['AL'], f['W'], f['U'] = 0x82408B00, 0x82408C00, 0x82408D00, 0x82408E00, 0x82408F00, 0x82409000
    P.add(f['DUM'], ['blr'])
    P.add(f['M'], ['lwz r4,20(r3)', 'blr'])
    P.table(T, [f['DUM'], f['M']])
    P.add(f['AL'], ['lwz r3,0(r13)', 'blr'])
    P.add(f['K'], cc.lis_addi('r11', T) + ['stw r11,0(r3)', 'blr'])
    # FLOWCLASS review: the factory FW makes the object born (its constructor K is on the chain of what it returns) and W calls its slot +4 (an icall
    # row names the slot): the walk narrows through the class. As handed back the origin was AL's return (no birth), the call had no icall row and its
    # cut in the entry function excused every access of the shape
    f['FW'] = 0x82409300
    P.add(f['FW'], ['bl 0x%08x' % f['AL'], 'mr r31,r3', 'bl 0x%08x' % f['K'], 'mr r3,r31', 'blr'])
    P.add(f['W'], ['bl 0x%08x' % f['FW'], 'lwz r10,0(r3)', 'lwz r10,4(r10)', 'mtctr r10', 'bctrl', 'blr'])
    P.icall.append((f['W'] + 16, f['W'], 'call', 'V_this', 4, 'ptr', 'offset', 2))
    f['MASK'] = 0x82409100
    P.add(f['MASK'], ['rlwinm r4,r3,0,0,29', 'lwz r5,8(r4)', 'blr'])
    return f


def review_shapes(P):
    """FLOWCLASS review: the shapes the walk got wrong (each FAILED this lint on the walk as the lane handed it back) -> [(name, origins, entry, regs)],
    the allocators they add"""
    other = (('x', 900), 0)
    arg = lambda fa, **kw: (qflow.origins_arg(fa, 0), fa, dict({'r3': (OBJ, 0), 'r4': other, 'r5': ('u', 0), 'r13': (('x', 901), 0)}, **kw))      # noqa: E731
    out, alloc = [], set()
    # a must caller enters ST1 first, then a phi(OBJ, other) caller at the same entry: OBJ is stored into other+8, read back and dereferenced
    ST1, MF1 = 0x8240A000, 0x8240A100
    P.add(ST1, ['stw r4,8(r3)', 'blr'])
    P.add(MF1, ['mr r30,r3', 'mr r29,r4', 'mr r4,r30', 'bl 0x%08x' % ST1, 'mr r3,r30', 'cmpwi cr6,r5,0', 'beq cr6,@L', 'mr r3,r29', 'L:', 'mr r4,r30',
                'bl 0x%08x' % ST1, 'lwz r5,8(r29)', 'lwz r6,12(r5)', 'blr'])
    out.append(('must bit, a must caller first (H into a may base)',) + arg(MF1))
    # a base delta (OBJ+32, through H2) reaches G2 after G2's hold of OBJ was resolved on the base OBJ+16
    G2, H2, F2 = 0x8240A200, 0x8240A300, 0x8240A400
    P.add(G2, ['stw r4,0(r3)', 'blr'])
    P.add(H2, ['mr r4,r3', 'addi r3,r3,32', 'bl 0x%08x' % G2, 'blr'])
    P.add(F2, ['mr r31,r3', 'bl 0x%08x' % H2, 'mr r4,r31', 'addi r3,r31,16', 'bl 0x%08x' % G2, 'lwz r5,32(r31)', 'lwz r6,12(r5)', 'blr'])
    out.append(('late base delta (H self, the base fact after the hold)',) + arg(F2))
    # G3 returns phi(OBJ, other); H3 joins G3's entry after its return was recorded and stores OBJ into [result + 8]
    G3, H3, F3 = 0x8240A500, 0x8240A600, 0x8240A700
    P.add(G3, ['cmpwi cr6,r5,0', 'beq cr6,@L', 'mr r3,r4', 'L:', 'blr'])
    P.add(H3, ['mr r28,r3', 'mr r27,r4', 'bl 0x%08x' % G3, 'stw r28,8(r3)', 'lwz r5,8(r27)', 'lwz r6,12(r5)', 'blr'])
    P.add(F3, ['mr r30,r3', 'mr r29,r4', 'bl 0x%08x' % H3, 'mr r3,r30', 'mr r4,r29', 'bl 0x%08x' % G3, 'blr'])
    out.append(('late continuation (T of a may fact to a later caller)',) + arg(F3))
    # FX4 makes OBJ born of T41; F4 runs the constructor K42 (table T42) on OBJ+16 .. +144 and then on OBJ+0 (the 10th delta: an entry lattice),
    # then calls slot +4 of OBJ: the real target is T42's M42
    T41, T42 = 0x82017000, 0x82017100
    D4, M41, M42, AL4, K41, K42, FX4, F4 = 0x8240A800, 0x8240A900, 0x8240AA00, 0x8240AB00, 0x8240AC00, 0x8240AD00, 0x8240AE00, 0x8240AF00
    P.add(D4, ['blr'])
    P.add(M41, ['lwz r4,20(r3)', 'blr'])
    P.add(M42, ['lwz r4,24(r3)', 'blr'])
    P.table(T41, [D4, M41])
    P.table(T42, [D4, M42])
    P.add(AL4, ['lwz r3,0(r13)', 'blr'])
    P.add(K41, cc.lis_addi('r11', T41) + ['stw r11,0(r3)', 'blr'])
    P.add(K42, cc.lis_addi('r11', T42) + ['stw r11,0(r3)', 'blr'])
    P.add(FX4, ['bl 0x%08x' % AL4, 'mr r31,r3', 'bl 0x%08x' % K41, 'mr r3,r31', 'blr'])
    body = ['bl 0x%08x' % FX4, 'mr r31,r3']
    for k in range(1, 10):
        body += ['addi r3,r31,%d' % (16 * k), 'bl 0x%08x' % K42]
    body += ['mr r3,r31', 'bl 0x%08x' % K42, 'mr r3,r31', 'lwz r10,0(r3)', 'lwz r10,4(r10)', 'mtctr r10', 'bctrl', 'blr']
    P.add(F4, body)
    P.icall.append((F4 + 4 * (len(body) - 2), F4, 'call', 'V_this', 4, 'ptr', 'offset', 2))
    alloc.add(AL4)
    out.append(('vptr store on an entry lattice (V, birth seen, slot call)', [('ret', FX4)], F4, {'r13': (('x', 901), 0)}))
    # a block copy of OBJ+0..+15 into the frame, read through the frame pointer r31; and one read in a loop above the copy
    CPF, CPL = 0x8240B000, 0x8240B100
    P.add(CPF, ['mr r30,r3', 'stwu r1,-64(r1)', 'mr r31,r1', 'addi r3,r1,16', 'mr r4,r30', 'li r5,16', 'bl 0x%08x' % cc.MEMCPY, 'lwz r5,20(r31)',
                'addi r1,r1,64', 'blr'])
    out.append(('frame copy read through a frame pointer (B into s)',) + arg(CPF))
    P.add(CPL, ['mr r30,r3', 'stwu r1,-64(r1)', 'li r6,0', 'L:', 'lwz r7,20(r1)', 'addi r3,r1,16', 'mr r4,r30', 'li r5,16', 'bl 0x%08x' % cc.MEMCPY,
                'cmpwi cr6,r6,0', 'beq cr6,@L', 'addi r1,r1,64', 'blr'])
    out.append(('frame copy read in a loop above the copy (B into s)',) + arg(CPL))
    # RF7 (a slot function of T7B, stored into field +8) returns OBJ; CAF calls the field [r3 + 8] of a born T7 object (T7's slot +8 is OF72);
    # CAO calls T7's slot +4 and then the member [r31 + 8] (an open site): both read +60 of the result
    T7, T7B = 0x82017200, 0x82017300
    RF7, OF7, OF72, D7, AL7, KY7, FY7, CAF, CAO = 0x8240B200, 0x8240B300, 0x8240B400, 0x8240B500, 0x8240B600, 0x8240B700, 0x8240B800, 0x8240B900, 0x8240BA00
    P.add(RF7, ['lwz r3,4(r13)', 'blr'])
    P.add(OF7, ['li r3,0', 'blr'])
    P.add(OF72, ['li r3,0', 'blr'])
    P.add(D7, ['blr'])
    P.table(T7, [D7, OF7, OF72])
    P.table(T7B, [D7, RF7])
    P.add(AL7, ['lwz r3,0(r13)', 'blr'])
    P.add(KY7, cc.lis_addi('r11', T7) + ['stw r11,0(r3)', 'blr'])
    P.add(FY7, ['bl 0x%08x' % AL7, 'mr r31,r3', 'bl 0x%08x' % KY7, 'mr r3,r31', 'blr'])
    body = ['bl 0x%08x' % FY7] + cc.lis_addi('r11', RF7) + ['stw r11,8(r3)', 'lwz r11,8(r3)', 'mtctr r11', 'bctrl', 'lwz r4,60(r3)', 'blr']
    P.add(CAF, body)
    P.icall.append((CAF + 4 * (len(body) - 3), CAF, 'call', 'F', 8, 'ptr', 'offset', 2))
    P.fstore = getattr(P, 'fstore', []) + [('field', 8, RF7)]
    body = ['bl 0x%08x' % FY7, 'mr r31,r3', 'lwz r10,0(r3)', 'lwz r10,4(r10)', 'mtctr r10', 'bctrl', 'mr r3,r31'] + cc.lis_addi('r11', RF7) + [
        'stw r11,8(r31)', 'lwz r11,8(r31)', 'mtctr r11', 'bctrl', 'lwz r4,60(r3)', 'blr']
    P.add(CAO, body)
    P.icall.append((CAO + 20, CAO, 'call', 'V_open', 4, 'ptr', 'offset', 2))
    P.icall.append((CAO + 4 * (len(body) - 3), CAO, 'call', 'U', None, None, 'open', 0))
    alloc.add(RF7)
    out.append(('return through a field call of a born object (T, icall F)', [('ret', RF7)], CAF, {'r13': (('x', 901), 0)}))
    out.append(('return through an open member call after a slot call (T, icall open)', [('ret', RF7)], CAO, {'r13': (('x', 901), 0)}))
    return out, alloc


def typed_driver(P, f):
    """TH2 hands OBJ and a holder to TH (which stores TT on the holder and OBJ at holder+12), then calls the holder's slot +4 (TT's MT reads +12 back)"""
    TH2 = 0x82409200
    P.add(TH2, ['mr r31,r4', 'bl 0x%08x' % f['TH'], 'mr r3,r31', 'lwz r10,0(r3)', 'lwz r10,4(r10)', 'mtctr r10', 'bctrl', 'blr'])
    return TH2


def shapes():
    """-> (plant, [(name, origin, entry function, entry regs)], allocators)"""
    P, f = cc.build_plant(qs.Plant)
    b = base_shapes(P)
    th2 = typed_driver(P, f)
    other = (('x', 900), 0)
    arg = lambda fa: (qflow.origins_arg(fa, 0), fa, {'r3': (OBJ, 0), 'r4': other, 'r5': ('u', 0), 'r13': (('x', 901), 0)})      # noqa: E731
    out = []
    for name, fa in (('must bit (H into a phi-fed base)', f['MF']), ('byte read over a held cell', f['SHB']), ('frame copy (B of an escaped slot)', f['FS']),
                     ('copy alias (B)', f['CP']), ('lead class (V unborn, icall open)', f['OL']), ('typed hold (H into another object)', th2),
                     ('masked pointer (U)', b['MASK']), ('sub-object (A this+20)', b['SO']), ('phi join (C)', b['PJ']), ('stale register (A kind 4)', b['ST']),
                     ('identity return (T)', b['IC']), ('held cell read back (H self)', b['HC']), ('escaped stack slot (H into s)', b['ES'])):
        out.append((name,) + arg(fa))
    out.append(('a class born and called (V, R through the slot)', [('ret', b['FW'])], b['W'], {'r13': (('x', 901), 0)}))
    rv, alloc = review_shapes(P)
    import qflow_walksound_gaps as gaps
    gp, galloc, P.alloc2 = gaps.shapes(P, b)
    return P, out + rv + gp, {b['AL']} | alloc | galloc


def lint(walk_cls=None, quiet=False):
    """-> the list of failures (empty = sound on every shape)"""
    P, cases, alloc = shapes()
    fails = []
    src, tg = P.build(fan=24)
    import qflow_class
    import qflow_walksound_gaps as gaps
    for name, origins, entry, regs in cases:
        e = Enum(P, alloc, getattr(P, 'copiers', {}))
        class_ok = None
        if origins and origins[0] == 'class':      # S112 FLOWGAPS: a class origin (qflow_class.origins_class); class-level cuts in origins[2] excuse its accesses
            class_ok = origins[2]
            origins, info = qflow_class.origins_class(src, tg, origins[1])
            origins = origins + [qflow_class.vptr_origin(info)]
        regs = dict(regs)
        regs.setdefault('r1', (('s', 0), 0))
        variants = [{}]
        for k, v in list(regs.items()):      # a LIST of values: the entry runs once per value (the index registers)
            if isinstance(v, list):
                variants = [dict(x, **{k: y}) for x in variants for y in v]
        try:
            for vr in variants:
                e.run(entry, dict(regs, **vr), {}, [])
        except ValueError as ex:
            fails.append('%s: %s' % (name, ex))
            continue
        r = qflow.walk(src, tg, origins, walk_cls=walk_cls)
        cut_funcs = {c['func'] for c in r.cuts.values()}
        cut_sites = {(c['func'], c['site']) for c in r.cuts.values()}
        escaped = any(c['reason'].startswith('escape') or c['atom'] == 'r3' for c in r.cuts.values())
        made = {o[1] for o in origins if o[0] == 'ret'}
        miss = []
        for func, site, k, w, rw, stack, esc in sorted(set(e.acc), key=lambda x: (x[0], x[1] or 0, x[2])):
            if site is None:      # a copier's own byte reads: the B row at the call site is the walk's access
                continue
            if func in made or any(s in made for s, _c in stack):      # inside the --ret origin's own call: before the value is returned
                continue
            hit = any(h['func'] == func and h['site'] == site and qflow.dmatch(h['d'], max(h['width'] or 1, 1), h['stride'], k, max(w, 1)) for h in r.hits.values())
            under = func in cut_funcs or any(fs in cut_sites for fs in stack) or (esc and escaped)
            if class_ok is not None:
                under = under or any(c['func'] in class_ok and c['reason'].startswith(gaps.CLASS_CUTS) for c in r.cuts.values())
            if not hit and not under:
                miss.append('sub_%08X+0x%X %s OBJ%+d w%d (stack %s)' % (func, site - func, rw, k, w, ' > '.join('sub_%08X+0x%X' % (s, c - s) for s, c in stack) or '-'))
        n = len({(x[0], x[1], x[2]) for x in e.acc if x[1] is not None})
        if not quiet:
            print('%s %s: %d access(es) enumerated (%d states), %d hit(s), %d cut(s)%s' % ('ok  ' if not miss else 'FAIL', name, n, e.states, len(r.hits), len(r.cuts),
                                                                                    '' if not miss else ': not a hit and under no cut: ' + '; '.join(miss[:4])))
        if miss:
            fails.append('%s: %s' % (name, miss[0]))
        if not n:
            fails.append('%s: the enumeration reached no access through the object (the shape cannot fail)' % name)
    return fails


def selftest():
    class DeltaDropped(qflow.Walk):
        def enter(self, callee, k, d2, cont, rank, fid, text, site, hops):
            return qflow.Walk.enter(self, callee, k, (0, 0), cont, rank, fid, text, site, hops)

    class StaleNever(qflow.Src):
        def reads_arg(self, func, k):
            return False
    class MayDeduped(qflow.Walk):          # FLOWCLASS review: a may fact is dropped as a duplicate of a must one at the same entry and delta
        def may_again(self, v, d, must):
            return False

    class NoRehold(qflow.Walk):            # FLOWCLASS review: a base fact that comes after its hold was resolved gets no self hold / may-base check
        def rehold(self, func, atom, d, rank):
            return None

    class LateMust(qflow.Walk):            # FLOWCLASS review: a continuation joining after the return takes the caller's must bit
        def ret_may(self, e, d2):
            return False

    class LatticeVptrIgnored(qflow.Walk):  # FLOWCLASS review: a vptr store on a lattice / an index leaves the born class whole
        def vt_lost(self, d0):
            return False

    class FrameLoadsNone(qflow.Walk):      # FLOWCLASS review: a frame copy's readers are never looked for (no cut)
        def frame_window_loads(self, func, site, lo, size):
            return []

    class ReturnSitesDropped(qflow.Walk):  # FLOWCLASS review: an indirect return site is dropped (the born-class exclusion as handed back did this)
        def __init__(self, *a):
            qflow.Walk.__init__(self, *a)
            orig = self.t.receivers

            def recv(func):
                r = dict(orig(func))
                r['indirect'], r['cuts'] = [], []
                return r
            self.t.receivers = recv

    class EntryRegsIgnored(qflow.Walk):    # S112 FLOWGAPS: a callee's entry registers past r10 are not looked at (the walk as handed back by FLOWCLASS)
        def entry_cuts(self, func, fid):
            return None

    class VptrBlind(qflow.Walk):           # S112 FLOWGAPS: a read of the class table pointer that leaves is no cut (the walk as handed back by FLOWCLASS)
        def hit(self, *a, **k):
            t, self.vptr_tables = self.vptr_tables, None
            try:
                return qflow.Walk.hit(self, *a, **k)
            finally:
                self.vptr_tables = t
    ok = True
    for name, wc, sc in (('an argument offset dropped', DeltaDropped, None), ('block copies not walked', qflow_class_copies_off(), None),
                         ('a stale register never an argument', None, StaleNever), ('a may fact deduplicated against a must one', MayDeduped, None),
                         ('a later base fact without its self hold', NoRehold, None), ('a late continuation takes the caller\'s must bit', LateMust, None),
                         ('a vptr store on a lattice ignored', LatticeVptrIgnored, None), ('frame copy readers not looked for', FrameLoadsNone, None),
                         ('indirect return sites dropped', ReturnSitesDropped, None), ('entry registers past r10 ignored', EntryRegsIgnored, None),
                         ('a leaving class table pointer ignored', VptrBlind, None)):
        qs.SRC[0] = sc or qflow.Src
        try:
            f = lint(wc, quiet=True)
        finally:
            qs.SRC[0] = qflow.Src
        print('%s planted wrong walk "%s": %s' % ('ok  ' if f else 'FAIL', name, ('caught: ' + f[0]) if f else 'the lint did not notice it'))
        ok &= bool(f)
    return ok


def qflow_class_copies_off():
    return cc.planted_walks()['block copy destinations not walked'][0]


def main(argv):
    fails = lint()
    for f in fails:
        print('FAIL ' + f)
    import qflow_walksound_gaps as gaps
    for t in gaps.twin_r13(qs.Plant):
        fails.append(t)
        print('FAIL ' + t)
    ok = not fails
    ok &= selftest()      # the planted wrong walks run every time (the lint is cheap): a lint that cannot fail is no lint
    print('qflow_walksound_lint: %s' % ('ok' if ok else 'FAIL'))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
