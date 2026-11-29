r"""qflow_selftest (S111 CONSRB lane B): the flow walk (tools\q\qflow.py, qflow_targets.py) on planted listings, each case with its twin, then with --real the
acceptance cases of docs\research\s111\CONSRB.md section 3 (2, 3, 5) on the flow index and the old q consumers cases the walk must answer at least as well.

    py -I tools\q\qflow_selftest.py [--real]

Planted (our own invented instruction sequences, run through qflow_pass.summary into an in-memory flow index; the walk is the production qflow.walk over
qflow.Src and qflow_targets.Targets; 0 game code):
  returns    sub X returns the object; its caller passes it on to R that reads +60: listed; a pointer from elsewhere read at +60 in E: not listed
  matching   an identity function I (returns a0) called by the origin's caller with OBJ and by another function with an unrelated pointer: only the
             first call's +8 read is a hit (twin: the context-free return would list the other caller's +12)
  class      the object is built by a constructor that stores table T at +0; a reader of [G] calls [[r3]+4]: the class set resolves the call to T's slot 1,
             whose +20 read is listed (twin: the same reader with no vptr store seen: the call is a named cut, the +20 read is not listed)
  escape     a reader of [G] stores the pointer into a field of its argument: an escape row and NOT PROVEN (twin: a global with no such store: escape
             NONE [C], NO READER of +99 [C])
  subobject  this + 20 passed on to S that reads +4: listed as +24 (seen as +4 from a0 = OBJ+20)
  null path  a getter returns [G] only on the equal edge of `cmplwi r3,0` (null): its caller's +4 read is NOT a hit (twin: the getter without the compare)
  stale      a register left untouched over a direct call reaches a callee that never reads it: no hit there (twin: a callee that reads it: a hit)
The FLOWWALK review's twins (planted_review; each one FAILED on the walk as first built):
  null join  the equal edge of the null compare lands on a return the non-null path ALSO falls into: the object is returned there (a hit in the caller)
  birth      a --arg origin whose walk sees only a base table stored after the call (no birth): the virtual call is not narrowed to that table; the
             derived class's override (whose constructor stores only its own table) is a target
  two slots  the CTR target is loaded from slot 8 on one path and slot 4 on the other (an icall row 'U open'): both slots' functions are targets
  no body    an indirect superset that holds a function with no body: a named cut, never a silent stop
  phi base   the object stored into [phi + 8] where the phi is the object on one path and an argument on the other: an escape cut, not only a self hold
  wide read  a cell of the object that holds the object, read by an 8-byte load: a cut (the pointer leaves inside the wider value)
Exit 0 = all pass, 1 = a check failed.
"""
import os
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qflow  # noqa: E402
import qflow_pass  # noqa: E402
import qflow_targets  # noqa: E402
import qflow_class_cases  # noqa: E402
from qflow_pass_selftest import asm  # noqa: E402

FAILS = []
QUIET = [False]
WALK = [None]       # a planted wrong walk class (planted_walks), else the production qflow.Walk
SRC = [qflow.Src]   # a planted wrong Src class


def check(name, cond, extra=''):
    if not QUIET[0]:
        print('%s %s%s' % ('ok  ' if cond else 'FAIL', name, '' if cond else ': %s' % (str(extra)[:600])))
    if not cond:
        FAILS.append(name)


def run_walk(src, tg, origins):
    return qflow.walk(src, tg, origins, walk_cls=WALK[0])


class Img:
    def __init__(self, words):
        self.w = words

    def word(self, a):
        return self.w.get(a)


class Plant:
    """an in-memory flow index + code index + icall table built from planted functions"""

    def __init__(self):
        self.funcs = {}
        self.tables = {}
        self.icall = []
        self.words = {}
        self.nobody = []

    def add(self, fa, lines):
        self.funcs[fa] = asm(lines, fa)

    def table(self, start, funcs):
        self.tables[start] = funcs
        for i, f in enumerate(funcs):
            self.words[start + 4 * i] = f

    def build(self, fan=24):
        ev = sqlite3.connect(':memory:')
        ev.execute('CREATE TABLE ev(func INTEGER, site INTEGER, kind TEXT, atom TEXT, delta INTEGER, x1, x2, x3)')
        ix = sqlite3.connect(':memory:')
        ix.executescript('''CREATE TABLE funcs(addr INTEGER PRIMARY KEY, name TEXT, has_body INTEGER, file TEXT, line INTEGER);
            CREATE TABLE edges(src INTEGER, dst INTEGER, target INTEGER, site INTEGER, kind TEXT); CREATE TABLE tables(start INTEGER, rule TEXT, len INTEGER);
            CREATE TABLE ptrs(at INTEGER, value INTEGER, kind TEXT); CREATE TABLE imms(func INTEGER, site INTEGER, value INTEGER, op TEXT);
            CREATE TABLE rtti_vtable(vt INTEGER, td INTEGER); CREATE TABLE rtti_class(td INTEGER, name TEXT); CREATE TABLE rtti_base(cls TEXT, base TEXT);''')
        vc = sqlite3.connect(':memory:')
        vc.executescript('''CREATE TABLE icall(site INTEGER, func INTEGER, kind TEXT, shape TEXT, off INTEGER, recv TEXT, status TEXT, n INTEGER);
            CREATE TABLE icall_target(site INTEGER, target INTEGER, how TEXT); CREATE TABLE fstore(kind TEXT, key INTEGER, value INTEGER);''')
        for fa in self.nobody:
            ix.execute('INSERT INTO funcs VALUES (?,?,?,?,?)', (fa, 'sub_%08X' % fa, 0, None, None))
        for fa, insns in self.funcs.items():
            rows = qflow_pass.summary(fa, insns, {}, set(self.tables), getattr(self, 'copiers', {}))
            ev.executemany('INSERT INTO ev VALUES (?,?,?,?,?,?,?,?)', [(fa,) + r for r in rows])
            ix.execute('INSERT INTO funcs VALUES (?,?,?,?,?)', (fa, 'sub_%08X' % fa, 1, None, None))
            for a, mn, ops, _c in insns:
                t, kind = None, None
                if mn in ('bl', 'b') and ops.startswith('0x'):
                    t, kind = int(ops, 16), 'call' if mn == 'bl' else 'tail'
                elif mn[0] == 'b' and mn not in ('blr', 'bctr', 'bctrl') and ',0x' in ops:      # S112 FLOWGAPS: a conditional branch to another function (edge kind cond)
                    t, kind = int(ops.rsplit(',', 1)[1], 16), 'cond'
                if t in self.funcs and (kind != 'cond' or t != fa):
                    ix.execute('INSERT INTO edges VALUES (?,?,?,?,?)', (fa, t, t, a, kind))
        for s, fs in self.tables.items():
            ix.execute('INSERT INTO tables VALUES (?,?,?)', (s, 'code', len(fs)))
            for i, f in enumerate(fs):
                ix.execute('INSERT INTO ptrs VALUES (?,?,?)', (s + 4 * i, f, 'func'))
        ix.executemany('INSERT INTO imms VALUES (?,?,?,?)', getattr(self, 'imms', []))      # S112 FLOWGAPS: (func, site, value, op) the table builders of a --class case
        vc.executemany('INSERT INTO icall VALUES (?,?,?,?,?,?,?,?)', self.icall)
        vc.executemany('INSERT INTO fstore VALUES (?,?,?)', getattr(self, 'fstore', []))      # FLOWCLASS review: a function stored into a field (kind, key, value)
        ev.execute('CREATE INDEX ev_fa ON ev(func, atom)')
        src = SRC[0](con=ev, index_con=ix, insns_fn=lambda f: self.funcs.get(f))
        tg = qflow_targets.Targets(ix, vc, None, fan=fan, img=Img(self.words), fst=[])
        return src, tg


def hits_at(res, off, func=None):
    return [h for h in res.hits.values() if qflow.wanted(h, off, 1) and (func is None or h['func'] == func) and not h['stride']]


def planted():
    G, G2 = 0x83900000, 0x83900010
    gh, gl = 0x8390, 0x0000
    P = Plant()
    X, C1, R, E, I, C2 = 0x82400000, 0x82400100, 0x82400200, 0x82400300, 0x82400400, 0x82400500
    P.add(X, ['lwz r3,0(r4)', 'blr'])
    P.add(R, ['lwz r5,60(r3)', 'blr'])
    P.add(C1, ['bl 0x%08x' % X, 'mr r31,r3', 'bl 0x%08x' % R, 'mr r3,r31', 'bl 0x%08x' % I, 'lwz r6,8(r3)', 'blr'])
    P.add(E, ['lwz r3,4(r30)', 'lwz r6,60(r3)', 'blr'])
    P.add(I, ['blr'])
    P.add(C2, ['lwz r3,8(r29)', 'bl 0x%08x' % I, 'lwz r6,12(r3)', 'blr'])
    # class: ctor K stores T at +0; writer W builds the object and stores it in [G]; reader U calls slot 1 of it
    T, K, M, M2, W, U, ALLOC = 0x82010000, 0x82400600, 0x82400700, 0x82400780, 0x82400800, 0x82400900, 0x82400A00
    P.table(T, [0x82400A80, M])
    P.table(0x82010100, [0x82400A80, M2])
    P.add(0x82400A80, ['blr'])
    P.add(K, ['lis r11,%d' % (T >> 16 if T >> 16 < 0x8000 else (T >> 16) - 0x10000), 'addi r11,r11,%d' % (T & 0xFFFF), 'stw r11,0(r3)', 'blr'])
    P.add(M, ['lwz r4,20(r3)', 'blr'])
    P.add(M2, ['lwz r4,24(r3)', 'blr'])
    P.add(ALLOC, ['lwz r3,0(r13)', 'blr'])
    hi = gh - 0x10000 if gh >= 0x8000 else gh
    P.add(W, ['bl 0x%08x' % ALLOC, 'mr r31,r3', 'bl 0x%08x' % K, 'lis r11,%d' % hi, 'stw r31,%d(r11)' % gl, 'blr'])
    P.add(U, ['lis r11,%d' % hi, 'lwz r3,%d(r11)' % gl, 'lwz r10,0(r3)', 'lwz r10,4(r10)', 'mtctr r10', 'bctrl', 'blr'])
    P.icall.append((U + 20, U, 'call', 'V_open', 4, 'ptr', 'offset', 2))
    # escape: a reader of [G] stores the object into its argument's field
    ESC = 0x82400B00
    P.add(ESC, ['lis r11,%d' % hi, 'lwz r5,%d(r11)' % gl, 'stw r5,8(r4)', 'blr'])
    # the second global: one writer, one reader, no escape
    W2, U2 = 0x82400C00, 0x82400D00
    P.add(W2, ['bl 0x%08x' % ALLOC, 'lis r11,%d' % hi, 'stw r3,%d(r11)' % (gl + 16), 'blr'])
    P.add(U2, ['lis r11,%d' % hi, 'lwz r3,%d(r11)' % (gl + 16), 'lwz r4,8(r3)', 'blr'])
    # sub-object: this + 20 passed on to S
    SO, S = 0x82400E00, 0x82400F00
    P.add(S, ['lwz r5,4(r3)', 'blr'])
    P.add(SO, ['addi r3,r3,20', 'bl 0x%08x' % S, 'blr'])
    # null path getter: returns [G2] only when it is 0
    GT, GTC, GN, GNC = 0x82401000, 0x82401100, 0x82401200, 0x82401300
    P.add(GT, ['lis r11,%d' % hi, 'lwz r3,%d(r11)' % (gl + 16), 'cmplwi cr6,r3,0', 'bne cr6,@L', 'blr', 'L:', 'li r3,1', 'blr'])
    P.add(GTC, ['bl 0x%08x' % GT, 'lwz r6,4(r3)', 'blr'])
    P.add(GN, ['lis r11,%d' % hi, 'lwz r3,%d(r11)' % (gl + 16), 'blr'])
    P.add(GNC, ['bl 0x%08x' % GN, 'lwz r6,4(r3)', 'blr'])
    # stale: r4 = OBJ kept over a direct call, then a callee that does not read r4 / one that does
    ST, NR, RD, Z = 0x82401400, 0x82401500, 0x82401600, 0x82401700
    P.add(Z, ['li r3,0', 'blr'])
    P.add(NR, ['lwz r5,0(r3)', 'blr'])
    P.add(RD, ['lwz r5,44(r4)', 'blr'])
    P.add(ST, ['mr r4,r3', 'bl 0x%08x' % Z, 'bl 0x%08x' % NR, 'bl 0x%08x' % RD, 'blr'])

    src, tg = P.build(fan=1)
    r = run_walk(src, tg, qflow.origins_ret(X))
    check('returns: R reads +60 of what X returns (through C1)', bool(hits_at(r, 60, R)), r.hits)
    check('returns twin: E\'s +60 read of an unrelated pointer is not listed', not hits_at(r, 60, E))
    check('matching: C1 reads +8 of I(OBJ)', bool(hits_at(r, 8, C1)), r.hits)
    check('matching twin: C2\'s +12 read of I(another pointer) is not a hit', not hits_at(r, 12, C2), hits_at(r, 12))
    check('returns: no cut (every hop direct)', not r.cuts, list(r.cuts.values()))
    v = qflow.verdict(r, 'ret', 60)
    check('returns: the verdict counts the +60 hit [C]', '1 hit(s)' in v[0] and '1 [C]' in v[0], v)

    src, tg = P.build(fan=1)
    rg = run_walk(src, tg, qflow.origins_global(G))
    check('class: the vptr store of the constructor is the class set (T at OBJ+0)', rg.vts.get(0) == {T}, rg.vts)
    check('class: the call [[r3]+4] in U resolves to T slot 1 = M, whose +20 read is listed', bool(hits_at(rg, 20, M)), list(rg.cuts.values()))
    check('class: M2 (slot 1 of another table) is not entered', not hits_at(rg, 24, M2))
    check('escape: the store into [a1+8] in ESC is an escape row', any(e['func'] == ESC for e in rg.escapes.values()), rg.escapes)
    vg = qflow.verdict(rg, 'global')
    check('escape: the verdict is NOT PROVEN and names the escape', vg[0].startswith('verdict: NOT PROVEN') and any('escape:' in x and '1 row' in x for x in vg), vg)
    # twin: no constructor store seen (the writer never calls K): the same call is a cut, M's read not listed
    P2 = Plant()
    P2.funcs, P2.tables, P2.words, P2.icall = dict(P.funcs), dict(P.tables), dict(P.words), list(P.icall)
    P2.add(W, ['bl 0x%08x' % ALLOC, 'mr r31,r3', 'lis r11,%d' % hi, 'stw r31,%d(r11)' % gl, 'blr'])
    src2, tg2 = P2.build(fan=1)
    rg2 = run_walk(src2, tg2, qflow.origins_global(G))
    check('class twin: with no vptr store the call is a named cut and M\'s +20 read is not listed',
          not hits_at(rg2, 20, M) and any(c['func'] == U and 'slot +4' in c['reason'] for c in rg2.cuts.values()), list(rg2.cuts.values()))

    src, tg = P.build(fan=1)
    r2 = run_walk(src, tg, qflow.origins_global(G2))
    v2 = qflow.verdict(r2, 'global', 99)
    check('escape twin: [G2] has no escape: escape NONE [C], NO READER of +99 [C]', v2[0].startswith('verdict: NO READER of +99 [C]') and any(x.startswith('escape: NONE [C]') for x in v2), v2)
    check('null path: GTC\'s +4 read of a getter that returns [G2] only when null is not a hit', not hits_at(r2, 4, GTC), hits_at(r2, 4))
    check('null path twin: GNC\'s +4 read through the getter without the compare is a hit', bool(hits_at(r2, 4, GNC)), r2.hits)

    src, tg = P.build(fan=1)
    rs = run_walk(src, tg, qflow.origins_arg(SO, 0))
    h = hits_at(rs, 24, S)
    check('subobject: S\'s +4 read is OBJ+24, seen as +4 from a0 = OBJ+20', bool(h) and h[0]['seen'] == 4 and h[0]['base'] == (20, 0), rs.hits)
    check('subobject twin: no hit at +4 itself', not hits_at(rs, 4, S))

    src, tg = P.build(fan=1)
    rt = run_walk(src, tg, qflow.origins_arg(ST, 0))
    check('stale: RD reads +44 through the kept r4', bool(hits_at(rt, 44, RD)), rt.hits)
    check('stale twin: NR (never reads a1) gets nothing through r4; its +0 read is through r3 only', rt.stale_skipped >= 1, rt.stale_skipped)
    planted_review()
    qflow_class_cases.planted(check, Plant, run_walk, hits_at, WALK[0])      # S111 FLOWCLASS: lane C's rules


def lis_addi(reg, addr):
    hi = addr >> 16
    lo = addr & 0xFFFF
    if lo >= 0x8000:
        hi += 1
        lo -= 0x10000
    return ['lis %s,%d' % (reg, hi - 0x10000 if hi >= 0x8000 else hi), 'addi %s,%s,%d' % (reg, reg, lo)]


def planted_review():
    """the FLOWWALK review's twins: each FAILED on the walk as the builder handed it back (the module docstring)"""
    P = Plant()
    hi = 0x8390 - 0x10000
    # null join (sub_82C30860 +0xE4..+0x14C: beq to the epilogue the non-null path falls into): GJ returns [G3] on the non-null path
    GJ, GJC = 0x82402000, 0x82402100
    P.add(GJ, ['lis r11,%d' % hi, 'lwz r3,32(r11)', 'cmplwi cr6,r3,0', 'beq cr6,@L', 'lwz r4,0(r3)', 'L:', 'blr'])
    P.add(GJC, ['bl 0x%08x' % GJ, 'lwz r6,4(r3)', 'blr'])
    # birth: O calls [[a0]+4], then BD stores TB on a0; the derived class TD (DC stores only TD) overrides slot 1 with MD
    TB, TD, T3, TN = 0x82011000, 0x82011100, 0x82011200, 0x82011300
    O, BD, DC, MB, MD, DUM = 0x82402200, 0x82402300, 0x82402400, 0x82402500, 0x82402600, 0x82402700
    P.add(DUM, ['blr'])
    P.add(MB, ['lwz r4,20(r3)', 'blr'])
    P.add(MD, ['lwz r4,24(r3)', 'blr'])
    P.table(TB, [DUM, MB])
    P.table(TD, [DUM, MD])
    P.add(BD, lis_addi('r11', TB) + ['stw r11,0(r3)', 'blr'])
    P.add(DC, lis_addi('r11', TD) + ['stw r11,0(r3)', 'blr'])
    P.add(O, ['mr r31,r3', 'lwz r10,0(r3)', 'lwz r10,4(r10)', 'mtctr r10', 'bctrl', 'mr r3,r31', 'bl 0x%08x' % BD, 'blr'])
    P.icall.append((O + 16, O, 'call', 'V_open', 4, 'ptr', 'offset', 2))
    # two slots: the factory F3 builds a T3 object (born); C3 calls slot 8 or slot 4 of it through one CTR
    F3, K3, AL3, C3, M3 = 0x82402800, 0x82402900, 0x82402A00, 0x82402B00, 0x82402C00
    P.add(M3, ['lwz r4,28(r3)', 'blr'])
    P.table(T3, [DUM, MB, M3])
    P.add(AL3, ['lwz r3,0(r13)', 'blr'])
    P.add(K3, lis_addi('r11', T3) + ['stw r11,0(r3)', 'blr'])
    P.add(F3, ['bl 0x%08x' % AL3, 'mr r31,r3', 'bl 0x%08x' % K3, 'mr r3,r31', 'blr'])
    P.add(C3, ['bl 0x%08x' % F3, 'lwz r10,0(r3)', 'cmpwi cr6,r5,0', 'beq cr6,@A', 'lwz r10,8(r10)', 'b @B', 'A:', 'lwz r10,4(r10)', 'B:', 'mtctr r10',
               'bctrl', 'blr'])
    P.icall.append((C3 + 36, C3, 'call', 'U', None, None, 'open', 0))
    # no body: NBC calls slot +0 of an unknown class; the slot set holds NBF, a function with no body
    NBC, NBF = 0x82402D00, 0x82402E00
    P.nobody.append(NBF)
    P.table(TN, [NBF])
    P.add(NBC, ['lwz r10,0(r3)', 'lwz r10,0(r10)', 'mtctr r10', 'bctrl', 'blr'])
    P.icall.append((NBC + 12, NBC, 'call', 'V_open', 0, 'ptr', 'offset', 2))
    # phi base: PH stores a0 into [phi + 8], the phi = a0 on one path and a1 on the other
    PH = 0x82402F00
    P.add(PH, ['cmpwi cr6,r5,0', 'beq cr6,@L', 'mr r4,r3', 'L:', 'stw r3,8(r4)', 'blr'])
    # wide read: SH stores a0 at a0+16, then WR reads 8 bytes at +12 (over the cell) and stores them elsewhere
    SH, WR = 0x82403000, 0x82403100
    P.add(WR, ['ld r5,12(r3)', 'std r5,0(r4)', 'blr'])
    P.add(SH, ['stw r3,16(r3)', 'bl 0x%08x' % WR, 'blr'])

    src, tg = P.build(fan=24)
    r = run_walk(src, tg, qflow.origins_global(0x83900020))
    check('null join: GJC reads +4 of what GJ returns on its non-null path (the beq target is also the fall-through)', bool(hits_at(r, 4, GJC)), r.hits)
    r = run_walk(src, tg, qflow.origins_arg(O, 0))
    check('birth: with no birth seen the call [[a0]+4] is not narrowed to TB: the derived override MD (+24) is a target',
          bool(hits_at(r, 24, MD)) or any(c['func'] == O for c in r.cuts.values()), (r.hits, list(r.cuts.values())))
    check('birth twin: MB (+20, the seen table\'s slot) is a target too', bool(hits_at(r, 20, MB)) or any(c['func'] == O for c in r.cuts.values()))
    r = run_walk(src, tg, qflow.origins_ret(F3))
    check('two slots: born class T3: slot 8 (M3 reads +28) is a target', bool(hits_at(r, 28, M3)) or any(c['func'] == C3 for c in r.cuts.values()),
          (r.hits, list(r.cuts.values())))
    check('two slots twin: slot 4 (MB reads +20) is a target', bool(hits_at(r, 20, MB)) or any(c['func'] == C3 for c in r.cuts.values()))
    r = run_walk(src, tg, qflow.origins_arg(NBC, 0))
    check('no body: the slot set holds NBF (no body): a named cut', any('no body' in c['reason'] for c in r.cuts.values()), list(r.cuts.values()))
    r = run_walk(src, tg, qflow.origins_arg(PH, 0))
    check('phi base: the store into [phi + 8] (the phi may be a1) is an escape cut', any(c['func'] == PH and c['site'] == PH + 12 for c in r.cuts.values()),
          list(r.cuts.values()))
    r = run_walk(src, tg, qflow.origins_arg(SH, 0))
    check('wide read: WR\'s 8-byte read over the cell OBJ+16 that holds OBJ is a cut', any(c['func'] == WR and c['site'] == WR for c in r.cuts.values()),
          list(r.cuts.values()))
    check('wide read twin: WR\'s read is listed as a hit at +12', bool(hits_at(r, 12, WR)), r.hits)


# ------------------------------------------------------------------ planted wrong walks: each breaks one rule; the planted suite must fail on each
def planted_walks():
    class ContextFreeReturns(qflow.Walk):          # an entered callee's return goes to every caller (no call / return matching)
        def ret(self, func, site, d2, ent, rank, fid, hops):
            return qflow.Walk.ret(self, func, site, d2, None, rank, fid, hops)

    class NoClass(qflow.Walk):                     # the vptr stores are never a class set (every receiver call falls to the icall rules)
        def resolve_receivers(self):
            self.res.vts.clear()
            return qflow.Walk.resolve_receivers(self)

    class DropsEscapes(qflow.Walk):                # a store into memory that is not the object is silently dropped
        def hold(self, func, site, base, x2, stride, vd, ent, rank, fid, hops):
            if base not in ('K', 's', '?') and not self.tracked.get((func, base)):
                return
            return qflow.Walk.hold(self, func, site, base, x2, stride, vd, ent, rank, fid, hops)

    class NullBlind(qflow.Src):                    # a getter's null path is a return of the object
        def null_return(self, func, atom, t_site):
            return False

    class StaleAlways(qflow.Src):                  # a stale register is an argument of every callee
        def reads_arg(self, func, k):
            return True

    class DeltaDropped(qflow.Walk):                # a call argument loses its offset (this+20 passed on is this)
        def enter(self, callee, k, d2, cont, rank, fid, text, site, hops):
            return qflow.Walk.enter(self, callee, k, (0, 0), cont, rank, fid, text, site, hops)
    class NarrowWithoutBirth(qflow.Walk):          # FLOWWALK review: any vptr store narrows a receiver call (the walk as first built)
        def resolve_receivers(self):
            self.born = set(self.res.vts)
            return qflow.Walk.resolve_receivers(self)

    class NoBodySilent(qflow.Walk):                # FLOWWALK review: an indirect target with no body ends the path without a cut
        def enter(self, callee, k, d2, cont, rank, fid, text, site, hops):
            if not self.t.has_body(callee):
                return None
            return qflow.Walk.enter(self, callee, k, d2, cont, rank, fid, text, site, hops)

    class PhiBaseSelfOnly(qflow.Walk):             # FLOWWALK review: a store through a phi that holds the object is a self hold only
        def may_base(self, func, site, base, x2, vd, fid):
            return None

    class WideReadsIgnored(qflow.Walk):            # FLOWWALK review: an 8-byte / indexed read over a cell holding the object is no cut
        def wide_cut(self, func, site, d2, width, stride, cell, fid):
            return None
    out = {'context-free returns': (ContextFreeReturns, None), 'no class set': (NoClass, None), 'escapes dropped': (DropsEscapes, None),
           'null path blind': (None, NullBlind), 'stale always an argument': (None, StaleAlways), 'argument offset dropped': (DeltaDropped, None),
           'narrowed without a birth': (NarrowWithoutBirth, None), 'no-body target silent': (NoBodySilent, None),
           'phi base a self hold only': (PhiBaseSelfOnly, None), 'wide reads over a held cell ignored': (WideReadsIgnored, None)}
    out.update(qflow_class_cases.planted_walks())      # S111 FLOWCLASS
    return out


def planted_check():
    bad = []
    for name, (wc, sc) in planted_walks().items():
        WALK[0], SRC[0], QUIET[0] = wc, sc or qflow.Src, True
        n = len(FAILS)
        try:
            planted()
        finally:
            WALK[0], SRC[0], QUIET[0] = None, qflow.Src, False
        caught = FAILS[n:]
        del FAILS[n:]
        if not caught:
            bad.append(name)
            print('FAIL planted walk "%s": the planted suite did not notice it' % name)
        else:
            print('planted walk "%s": caught by %d check(s): %s' % (name, len(caught), '; '.join(caught[:2])))
    return bad


# ------------------------------------------------------------------ the real cases (the flow index of this checkout)
def real():
    import qflow_db
    import qx7
    try:
        con = qx7._index_con()
    except Exception as ex:  # noqa: BLE001
        print('SKIP real (no code index: %s)' % ex)
        return
    c = qflow_db.open_db(wait=False)
    if c is None:
        print('SKIP real (the flow index is being built)')
        return
    src = qflow.Src(con=c, index_con=con)
    tg = qflow_targets.Targets.open(con)
    # case 2: MC_REMAIN Q3.2
    t0 = time.time()
    r = run_walk(src, tg, qflow.origins_ret(0x83424808))
    dt = time.time() - t0
    print('case 2: %d facts, %d hits, %d cuts, %.1f s' % (r.facts, len(r.hits), len(r.cuts), dt))
    check('case 2: no hit at +60 of what sub_83424808 returns', not [h for h in r.hits.values() if qflow.wanted(h, 60, 1)])
    check('case 2 twin: the walk finds the record\'s other reads (+0 / +40)', bool(hits_at(r, 0)) and bool(hits_at(r, 40)))
    chain = qflow.why(r, 0x82842C08 + 0x700)
    txt = '\n'.join(chain)
    check('case 2: the chain sub_8283F3B0 -> sub_82841180 -> sub_82842C08 is followed', all(x in txt for x in ('sub_8283F3B0', 'sub_82841180', 'sub_82842C08')), txt)
    slot = [x for x in r.cuts.values() if x['func'] == 0x82842C08 and 'at +64' in x['reason']]
    check('case 2: the slot-16 return is one named cut with its count', len(slot) == 1, [x['reason'] for x in r.cuts.values() if x['func'] == 0x82842C08])
    if slot:
        print('    ' + slot[0]['reason'])
    check('case 2: the observed tail caller sub_823BE6D8 is walked', any('sub_823BE6D8' in n for n in r.notes), r.notes[:4])
    check('case 2: wall time under 10 s', dt < 10, dt)
    # case 5: MC_SMLAYOUT
    t0 = time.time()
    r5 = run_walk(src, tg, qflow.origins_arg(0x8283FE70, 0))
    dt = time.time() - t0
    print('case 5: %d facts, %d hits, %d cuts, %.1f s' % (r5.facts, len(r5.hits), len(r5.cuts), dt))
    ramp = [h for h in r5.hits.values() if qflow.wanted(h, 420, 32) and h['base'] == (420, 0)]
    check('case 5: --off 420 --span 32: the ramp-set methods that get this+420 by address, each access with both offsets (OBJ+420+k seen as +k)',
          len({h['func'] for h in ramp}) >= 3 and all(h['d'][0] == 420 + h['seen'] for h in ramp), sorted({'sub_%08X' % h['func'] for h in ramp}))
    check('case 5 twin: no ramp access is reported at its own offset only (seen as == OBJ offset)', not any(h['seen'] == h['d'][0] for h in ramp))
    sm = [h for h in r5.hits.values() if qflow.wanted(h, 11656, 1) and not h['stride']]
    check('case 5: +11656 has its setter sub_8283AFC0 and the origin\'s own store', any(h['func'] == 0x8283AFC0 for h in sm) and any(h['func'] == 0x8283FE70 for h in sm),
          sorted({'sub_%08X' % h['func'] for h in sm}))
    reentry = qflow_class_cases.real_reentry(r5)
    print('    case 5 re-entry sub_82842868 at +11656 (seen as +11636 from this = OBJ+20): %s' % (
        'LISTED [%s] (%d LEAD facts, %d typed holds)' % ('/'.join(sorted({h['mark'] for h in reentry})), r5.leads, r5.typed) if reentry else
        'NOT REACHED: this+20 is linked into a list by sub_82C307B0 (an escape cut; %d LEAD facts, %d typed holds); the dispatcher sub_823BE6D8 that calls slot +56 is reached only through that list' % (r5.leads, r5.typed)))
    # FLOWWALK review: an --arg origin's object exists before the walk, so its class (the vptr stores the walk sees) narrows no receiver call: the slot
    # +16 calls on OBJ+20 go to the icall / slot rules (walked as a superset or a named cut), never to the stored tables alone
    check('case 5: an --arg origin has no birth: no receiver call narrowed by its class', not r5.born and not any('birth seen' in (p[1] or '') for p in r5.parents.values()),
          sorted(r5.born))
    s16 = [x for x in r5.cuts.values() if 'slot +16' in x['reason']]
    print('    case 5: %d slot +16 cut(s) (the calls on OBJ+20 the builder resolved through its class; superset over --fan)' % len(s16))
    # case 3: MC_DEADSLOTS
    t0 = time.time()
    r3 = run_walk(src, tg, qflow.origins_global(0x839294BC))
    dt = time.time() - t0
    w4 = [x for x in r3.origin_loads if x[2] in ('direct', 'phi') and x[3] == 4]
    print('case 3: %d loads in %d functions; %d facts, %d hits, %d cuts, %d escapes, %.1f s' % (len(w4), len({x[0] for x in w4}), r3.facts, len(r3.hits), len(r3.cuts),
                                                                                         len(r3.escapes), dt))
    check('case 3: the origin is 851 loads in 497 functions', len(w4) == 851 and len({x[0] for x in w4}) == 497, (len(w4), len({x[0] for x in w4})))
    check('case 3: the box\'s class 0x82047548 is seen at OBJ+0', 0x82047548 in r3.vts.get(0, set()), r3.vts.get(0))
    check('case 3: the birth is seen at OBJ+0 (every writer of [G] stores a value its own constructor chain gave a vptr)', 0 in r3.born, sorted(r3.born))
    check('case 3: the box\'s receiver calls resolve through its class (no slot +108 cut on the box, QMISS5: 292 sites)',
          not any('slot +108' in x['reason'] for x in r3.cuts.values()), [x['reason'] for x in r3.cuts.values() if 'slot +108' in x['reason']][:3])
    check('case 3 twin: getter null paths are not returns of the box (sub_82A1A9D8 returns [G] only when 0)', r3.null_returns >= 1 and not any(
        x['func'] == 0x82A925B8 for x in r3.escapes.values()), r3.null_returns)
    for line in qflow.verdict(r3, 'global')[:3]:
        print('    ' + line[:240])
    ret_cuts = [x for x in r3.cuts.values() if x['reason'].startswith(('returned by a slot', 'its address is taken'))]
    print('    case 3: %d cut(s), of them %d return-receiver cuts (slot / open sites)' % (len(r3.cuts), len(ret_cuts)))
    print('    case 3 wall time %.1f s (CONSRB: under 10 s warm)' % dt)
    qflow_class_cases.real(check, src, tg, run_walk)      # S111 FLOWCLASS: cases 1 and 4
    old_cases(con, src, tg)


def old_cases(con, src, tg):
    """the old q consumers (qslice facts, depth 1) found these hits: the walk must list every one of them"""
    import qconsumers
    import qslice
    qs = qslice.QSource(con)
    # FLOWWALK review: the old walk must HAVE hits for the comparison to mean anything (sub_82842C08 and --off 525458 have 0: a check that cannot fail)
    for func, off in ((0x827D9440, 525456), (0x83424808, None)):
        t0 = time.time()
        sc, _extra = qconsumers.run_ret(qs, func, con, 1)
        old = qconsumers.result_of(sc, _extra, off, 'ret')
        oldset = {(h['func_addr'], h['site']) for hs in old['offsets'].values() for h in hs if h['off'] != '?'}
        r = run_walk(src, tg, qflow.origins_ret(func))
        new = {(h['func'], h['site']) for h in r.hits.values() if off is None or qflow.wanted(h, off, 1)}
        miss = sorted(oldset - new)
        print('old case --from sub_%08X%s: old %d paths / %d functions, %d hits; new %d facts, %d hits; %.1f s' % (
            func, ' --off %d' % off if off is not None else '', old['coverage']['paths_followed'], old['coverage']['functions_scanned'], len(oldset), r.facts, len(new),
            time.time() - t0))
        check('old case --from sub_%08X%s: every hit of the old walk is a hit of the new one' % (func, ' --off %d' % off if off is not None else ''), not miss,
              ['sub_%08X 0x%08X' % m for m in miss[:8]])
        check('old case --from sub_%08X%s twin: the old walk has hits (the comparison can fail)' % (func, ' --off %d' % off if off is not None else ''), bool(oldset))


def main(argv):
    planted()
    for name in planted_check():
        FAILS.append('planted walk not caught: %s' % name)
    if '--real' in argv:
        real()
    print('qflow_selftest: %s' % ('OK' if not FAILS else 'FAILED (%d): %s' % (len(FAILS), '; '.join(FAILS[:6]))))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
