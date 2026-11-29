r"""qflow_walksound_gaps (S112 FLOWGAPS): the shapes the FLOWCLASS review named as not covered by tools\q\qflow_walksound_lint.py, planted as our own
invented instruction sequences (0 game code):

    (1) strided R / W rows (a scaled index: slwi + add) and holds into globals: a strided read / write, a strided read over a held cell, a strided
        store of the object into itself and into another object, a hold into a global word read back elsewhere, a hold into a global table at an index
    (2) tail-call returns: a direct tail call that returns the object (identity), a tail call whose callee returns an argument, an indirect tail call
        through a born object's slot, a conditional branch to another function (an edge of kind 'cond': a tail call on one path)
    (3) registers past r10 at entry (e* atoms): a callee that reads the caller's r30 / r12 as an implicit argument (also through a phi), and the twin
        that proves r13 is not one (the PCR: [r13] is a thread block pointer, never an object the walk starts from)
    (4) objects of a --class whose table pointer is copied from another object or kept in a global / passed in a register, not built with lis+addi
        into the object (class origin cases: ('class', TABLE, functions a class-level cut may be in))

shapes(P, b) -> (cases, allocators that return OBJ, allocators that return a fresh object); a case is (name, origins, entry, regs) as in the lint, regs
values may be a LIST (the lint runs the entry once per value: the index registers); an origin ('class', TABLE, ok) is walked from
qflow_class.origins_class and a cut whose reason begins with CLASS_CUTS in one of the functions `ok` excuses the accesses of the case (a class origin
walk is NOT PROVEN while such a cut stands: the object was not an origin).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qflow  # noqa: E402
import qflow_class_cases as cc  # noqa: E402

OBJ = 'o'
CLASS_CUTS = ('a static object of the class', 'the table 0x', 'the class table pointer', 'data word(s) of the image hold the table')


def shapes(P, b):
    other = (('x', 900), 0)
    base = {'r3': (OBJ, 0), 'r4': other, 'r5': ('u', 0), 'r13': (('x', 901), 0)}
    out, alloc, alloc2 = [], set(), set()
    A = lambda fa, **kw: (qflow.origins_arg(fa, 0), fa, dict(base, **kw))      # noqa: E731
    li = lambda reg, addr: cc.lis_addi(reg, addr)      # noqa: E731
    # ---------------------------------------------------------------- (1) strided rows and holds into globals
    SR, SW, SH, SS, SO = 0x8240C000, 0x8240C100, 0x8240C200, 0x8240C300, 0x8240C400
    scale = ['slwi r6,r4,2', 'add r7,r3,r6']
    P.add(SR, scale + ['lwz r5,8(r7)', 'blr'])
    P.add(SW, scale + ['stw r5,8(r7)', 'blr'])
    P.add(SH, ['stw r3,16(r3)'] + scale + ['lwz r5,0(r7)', 'lwz r8,12(r5)', 'blr'])
    P.add(SS, scale + ['stw r3,8(r7)', 'lwz r5,16(r3)', 'lwz r8,12(r5)', 'blr'])
    P.add(SO, ['slwi r6,r4,2', 'add r7,r5,r6', 'stw r3,8(r7)', 'lwz r9,8(r5)', 'lwz r8,12(r9)', 'blr'])
    idx = [('i', 0), ('i', 1), ('i', 2), ('i', 4), ('i', 5)]
    out.append(('strided read (R stride 4)',) + A(SR, r4=idx))
    out.append(('strided write (W stride 4)',) + A(SW, r4=idx))
    out.append(('strided read over a held cell (wide cut)',) + A(SH, r4=idx))
    out.append(('strided store of the object into itself (self hold at an index)',) + A(SS, r4=idx))
    out.append(('strided store into another object (escape)',) + A(SO, r4=[('i', 0), ('i', 1)], r5=other))
    G = 0x83901000
    GW, GR, GD, GTW, GTR, GTD = 0x8240C500, 0x8240C600, 0x8240C700, 0x8240C800, 0x8240C900, 0x8240CA00
    hi, lo = G >> 16, G & 0xFFFF
    hi = hi - 0x10000 if hi >= 0x8000 else hi
    P.add(GW, ['lis r11,%d' % hi, 'stw r3,%d(r11)' % lo, 'blr'])
    P.add(GR, ['lis r11,%d' % hi, 'lwz r5,%d(r11)' % lo, 'lwz r6,12(r5)', 'blr'])
    P.add(GD, ['mr r31,r3', 'bl 0x%08x' % GW, 'bl 0x%08x' % GR, 'blr'])
    out.append(('hold into a global word, read back elsewhere (H K)',) + A(GD))
    G2 = 0x83902000
    hi2, lo2 = G2 >> 16, G2 & 0xFFFF
    hi2 = hi2 - 0x10000 if hi2 >= 0x8000 else hi2
    tab = ['slwi r6,r4,2', 'lis r11,%d' % hi2, 'add r8,r11,r6']
    P.add(GTW, tab + ['stw r3,%d(r8)' % lo2, 'blr'])
    P.add(GTR, tab + ['lwz r5,%d(r8)' % lo2, 'lwz r7,12(r5)', 'blr'])
    P.add(GTD, ['mr r31,r4', 'bl 0x%08x' % GTW, 'mr r4,r31', 'bl 0x%08x' % GTR, 'blr'])
    out.append(('hold into a global table at an index (H K stride)',) + A(GTD, r4=[('i', 0), ('i', 2), ('i', 3)]))
    # ---------------------------------------------------------------- (2) tail-call returns
    ID2, TA, FT1, RV, TB, FT3 = 0x8240CB00, 0x8240CC00, 0x8240CD00, 0x8240CE00, 0x8240CF00, 0x8240D000
    P.add(ID2, ['blr'])
    P.add(TA, ['b 0x%08x' % ID2])
    P.add(FT1, ['bl 0x%08x' % TA, 'lwz r6,12(r3)', 'blr'])
    out.append(('tail call returns the object (b to an identity)',) + A(FT1))
    P.add(RV, ['mr r3,r4', 'blr'])
    P.add(TB, ['b 0x%08x' % RV])
    P.add(FT3, ['mr r4,r3', 'li r3,0', 'bl 0x%08x' % TB, 'lwz r6,12(r3)', 'blr'])
    out.append(('tail call whose callee returns an argument (a1 through b)',) + A(FT3))
    CT, FT5 = 0x8240D100, 0x8240D200
    P.add(CT, ['cmpwi cr6,r5,0', 'bne cr6,0x%08x' % ID2, 'li r3,0', 'blr'])
    P.add(FT5, ['bl 0x%08x' % CT, 'lwz r6,12(r3)', 'blr'])
    out.append(('conditional branch to another function returns the object (edge kind cond)',) + A(FT5))
    T5, SL5, DM5, K5, FW5, TD, F4T = 0x82017400, 0x8240D300, 0x8240D400, 0x8240D500, 0x8240D600, 0x8240D700, 0x8240D800
    P.add(DM5, ['blr'])
    P.add(SL5, ['blr'])
    P.table(T5, [DM5, SL5])
    P.add(K5, li('r11', T5) + ['stw r11,0(r3)', 'blr'])
    P.add(FW5, ['bl 0x%08x' % b['AL'], 'mr r31,r3', 'bl 0x%08x' % K5, 'mr r3,r31', 'blr'])
    P.add(TD, ['lwz r10,0(r3)', 'lwz r10,4(r10)', 'mtctr r10', 'bctr'])
    P.icall.append((TD + 12, TD, 'tail', 'V_this', 4, 'ptr', 'offset', 2))
    P.add(F4T, ['bl 0x%08x' % FW5, 'bl 0x%08x' % TD, 'lwz r6,12(r3)', 'blr'])
    out.append(('indirect tail call through a born object\'s slot (bctr)', [('ret', FW5)], F4T, {'r13': (('x', 901), 0)}))
    alloc.add(b['AL'])
    # ---------------------------------------------------------------- (3) registers past r10 at entry
    EC, ED, EC2, ED2, EC4, ED4 = 0x8240D900, 0x8240DA00, 0x8240DB00, 0x8240DC00, 0x8240DD00, 0x8240DE00
    P.add(EC, ['lwz r5,8(r30)', 'blr'])
    P.add(ED, ['mr r30,r3', 'li r3,0', 'bl 0x%08x' % EC, 'blr'])
    out.append(('callee reads the caller\'s r30 (e30 at entry)',) + A(ED))
    P.add(EC2, ['lwz r5,4(r12)', 'blr'])
    P.add(ED2, ['mr r12,r3', 'li r3,0', 'bl 0x%08x' % EC2, 'blr'])
    out.append(('callee reads the caller\'s r12 (e12 at entry)',) + A(ED2))
    P.add(EC4, ['cmpwi cr6,r5,0', 'beq cr6,@L', 'li r30,0', 'L:', 'lwz r6,4(r30)', 'blr'])
    P.add(ED4, ['mr r30,r3', 'li r3,0', 'bl 0x%08x' % EC4, 'blr'])
    out.append(('callee reads r30 through a phi (e30 on one path, 0 on the other)',) + A(ED4))
    # ---------------------------------------------------------------- (4) class objects whose table pointer is not built into the object
    TV = 0x82017500
    DUMV, SLV, KV, AL2, RD68, CD = 0x8240E000, 0x8240E100, 0x8240E200, 0x8240E300, 0x8240E400, 0x8240E500
    P.add(DUMV, ['blr'])
    P.add(SLV, ['lwz r4,24(r3)', 'blr'])
    P.table(TV, [DUMV, SLV])
    P.add(KV, li('r11', TV) + ['stw r11,0(r3)', 'blr'])
    P.add(AL2, ['lwz r3,4(r13)', 'blr'])
    P.add(RD68, ['lwz r4,68(r3)', 'blr'])
    P.add(CD, ['bl 0x%08x' % AL2, 'mr r30,r3', 'bl 0x%08x' % KV, 'bl 0x%08x' % b['AL'], 'mr r31,r3', 'lwz r11,0(r30)', 'stw r11,0(r31)', 'mr r3,r31',
               'bl 0x%08x' % RD68, 'blr'])
    alloc2.add(AL2)
    out.append(('class object whose table pointer is copied from another object (R +0 -> H)', ('class', TV, {CD}), CD, {'r13': (('x', 901), 0)}))
    TV2 = 0x82017600
    DUMW, SLW, KW, CW, CWR, CGD = 0x8240E600, 0x8240E700, 0x8240E800, 0x8240E900, 0x8240EA00, 0x8240EB00
    G3 = 0x83903000
    hi3, lo3 = G3 >> 16, G3 & 0xFFFF
    hi3 = hi3 - 0x10000 if hi3 >= 0x8000 else hi3
    P.add(DUMW, ['blr'])
    P.add(SLW, ['lwz r4,24(r3)', 'blr'])
    P.table(TV2, [DUMW, SLW])
    P.add(KW, li('r11', TV2) + ['stw r11,0(r3)', 'blr'])
    P.add(CW, li('r12', TV2) + ['lis r11,%d' % hi3, 'stw r12,%d(r11)' % lo3, 'blr'])
    P.add(CWR, ['bl 0x%08x' % b['AL'], 'mr r31,r3', 'lis r11,%d' % hi3, 'lwz r11,%d(r11)' % lo3, 'stw r11,0(r31)', 'lwz r4,68(r31)', 'blr'])
    P.add(CGD, ['bl 0x%08x' % CW, 'bl 0x%08x' % CWR, 'blr'])
    out.append(('class object whose table pointer is loaded from a global (V K: a static word)', ('class', TV2, {CW, CWR, CGD}), CGD, {'r13': (('x', 901), 0)}))
    TV3 = 0x82017700
    DUMX, SLX, KX, INIT, CPB = 0x8240EC00, 0x8240ED00, 0x8240EE00, 0x8240EF00, 0x8240F000
    P.add(DUMX, ['blr'])
    P.add(SLX, ['lwz r4,24(r3)', 'blr'])
    P.table(TV3, [DUMX, SLX])
    P.add(KX, li('r11', TV3) + ['stw r11,0(r3)', 'blr'])
    P.add(INIT, ['stw r4,0(r3)', 'blr'])
    P.add(CPB, ['bl 0x%08x' % b['AL'], 'mr r31,r3'] + li('r4', TV3) + ['mr r3,r31', 'bl 0x%08x' % INIT, 'lwz r4,68(r31)', 'blr'])
    TV4, G4 = 0x82017800, 0x83905000
    DUMY, SLY, CSD = 0x8240F100, 0x8240F200, 0x8240F300
    P.add(DUMY, ['blr'])
    P.add(SLY, ['lwz r4,24(r3)', 'blr'])
    P.table(TV4, [DUMY, SLY])
    P.words[G4] = TV4      # the image holds the table at a data word (a static initializer); the enumerator reads it like the image
    hi4 = G4 >> 16
    hi4 = hi4 - 0x10000 if hi4 >= 0x8000 else hi4
    P.add(CSD, ['bl 0x%08x' % b['AL'], 'mr r31,r3', 'lis r11,%d' % hi4, 'lwz r11,%d(r11)' % (G4 & 0xFFFF), 'stw r11,0(r31)', 'lwz r4,68(r31)', 'blr'])
    out.append(('class object whose table pointer is loaded from a data word of the image', ('class', TV4, {None}), CSD, {'r13': (('x', 901), 0)}))
    P.imms = getattr(P, 'imms', []) + [(CPB, CPB + 8, TV3, 'lis+addi'), (KX, KX, TV3, 'lis+addi')]
    out.append(('class object whose table pointer is passed in a register (built here, stored by INIT)', ('class', TV3, {CPB, INIT}), CPB, {'r13': (('x', 901), 0)}))
    return out, alloc, alloc2


def twin_r13(Plant):
    """the twin of (3): r13 is the thread's PCR (qflow_entry), never an object. A callee that reads only [r13 + k] and a caller that holds the object in
    r30 give no cut about an entry register (a callee that also read r30 would). -> [failure text]"""
    P = Plant()
    EC, ED, EC2 = 0x8240F400, 0x8240F500, 0x8240F600
    P.add(EC, ['lwz r5,12(r13)', 'blr'])
    P.add(ED, ['mr r30,r3', 'li r3,0', 'bl 0x%08x' % EC, 'blr'])
    P.add(EC2, ['lwz r5,12(r13)', 'lwz r6,4(r30)', 'blr'])
    src, tg = P.build(fan=24)
    r = qflow.walk(src, tg, qflow.origins_arg(ED, 0))
    out = ['r13 twin: a callee that reads only [r13+12] drew an entry-register cut: %s' % c['reason'] for c in r.cuts.values() if c['atom'].startswith('e')]
    P.add(ED, ['mr r30,r3', 'li r3,0', 'bl 0x%08x' % EC2, 'blr'])
    src, tg = P.build(fan=24)
    r = qflow.walk(src, tg, qflow.origins_arg(ED, 0))
    if not [c for c in r.cuts.values() if c['atom'] == 'e30']:
        out.append('r13 twin: a callee that reads [r13+12] and r30 drew no cut for r30')
    return out
