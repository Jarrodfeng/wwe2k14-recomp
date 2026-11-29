"""Selftest of qreadflow (S112 lane TOOLREAD2): small branched functions read whole from their decomp, and the near misses it must refuse.

    py -I tools/q/qreadflow_selftest.py

Planted decomps (plain strings in the form qdecomp prints; no index, no database):
  NEST     two nested tests that both skip to the same label, then stores (the asm of sub_828ED218: the stores run when [r3+8] is 0 OR 3): flow-set, and the
           rendering keeps the nesting (a flat guard per step would say "only when 0").
  TAILG    a guarded tail call (sub_822555A8 form): flow-call.        DTOR  call, a flag-bit guarded free, f1 joined from the callees: flow-call, f1 noted.
  PRED     a two-test predicate that qshape calls `predicate` (no polarity in its detail): shape_of answers flow-ret with which result each path returns.
  ELSE     an empty then-part with an else: rendered `if (!(C))`.     PASS  a tail call whose r4..r6 are the entry registers: folded `passed through`.
Near misses, each refused: a field named again after a store to it, a field loaded before a call and named after it, an integer join, a `?(simplified` mark, a
`cr0` condition, a goto, three calls, a loop, five conditions, a rendering over CAP. Hooks: qreadaccessor.shape_of / ACC and qreadcode.ACCESSOR / tool_reading.
On the code before TOOLREAD2 the shape_of checks FAIL (they answer logic / predicate) and qreadflow does not import.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qreadaccessor  # noqa: E402
import qreadcode  # noqa: E402
import qshape  # noqa: E402
try:
    import qreadflow  # noqa: E402
except ImportError:
    qreadflow = None
import qreadflow_args  # noqa: E402  (S112 FLOWARGS)

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


def dec(lines, insns=16, addr=0x82000000):
    return {'addr': addr, 'insns': insns, 'lines': lines}


NEST = ['@828ED218  [listing :1]', '  +0  r10 = u32 [in_r3+8]',
        'if ([in_r3+8] != 0) {   // +C, skips to @828ED238', '  @828ED228  [listing :2]',
        '  if ([in_r3+8] != 3) {   // +14, skips to @828ED238', '    @828ED230  [listing :3]', '      +1C  return r3=0', '  }', '}',
        '@828ED238  [listing :4]', '  +24  [in_r3] = in_r4  (u32)', '  +28  [in_r3+4] = in_r5  (u32)', '  +30  [in_r3+8] = 1  (u32)', '  +34  return r3=1']
TAILG = ['@822555A8  [listing :7]', '  +0  r3 = u32 [in_r3+184]', 'if ([in_r3+184] >= 0) {   // +8, skips to @822555B8', '  @822555B4  [listing :13]',
         '    +C  tail sub_822BCE48(r3=[in_r3+184])', '}', '@822555B8  [listing :17]', '  +14  return r3=1']
DTOR = ['@82270178  [listing :108]', '  +1C  call#1C sub_8226FF68(r3=in_r3)', 'if ((in_r4 & 1) != 0) {   // +2C, skips to @822701B4', '  @822701A8  [listing :135]',
        '    +34  call#34 sub_82C2EA58(r3=in_r3, r4=1)', '}', '@822701B4  [listing :143]', '  f1@822701B4 = one of: @82270178 ret#1C.f1, @822701A8 ret#34.f1',
        '  +50  return r3=in_r3, f1=f1@822701B4']
PRED = ['@8289B018  [listing :11418]', '  +0  r11 = u32 [in_r3+24]', 'if ([in_r3+24] != 7) {   // +8, skips to @8289B030', '  @8289B024  [listing :11424]',
        '    +14  if ([in_r3+24] != 0) return r3=0', '}', '@8289B030  [listing :11431]', '  +1C  return r3=1']
ELSE = ['@82000100  [listing :1]', '  +0  r11 = u32 [in_r3+16]', 'if ([in_r3+16] == 0) {   // +8, else @82000120', '  @82000110  [listing :2]', '} else {',
        '  @82000120  [listing :3]', '    +20  return r3=5', '}', '@82000130  [listing :4]', '  +30  return r3=0']
PASS = ['@82000200  [listing :1]', '  +0  r11 = u32 [in_r3+28076]', '  +8  if ([in_r3+28076] != 0) return r3=in_r3',
        '@82000210  [listing :2]', '  +10  tail sub_8294D470(r3=in_r3, r4=in_r4, r5=in_r5, r6=in_r6)']
# near misses
AFTER_STORE = ['@82000300  [listing :1]', '  +0  r9 = u32 [in_r3+104]', '  +4  [in_r3+104] = [in_r3+104]-1  (u32)', '  +8  call#8 sub_82275DF8(r3=in_r3, r9=[in_r3+104])',
               '  +C  return r3=in_r3']
AFTER_CALL = ['@82000400  [listing :1]', '  +0  r11 = u32 [in_r3+20]', '  +4  call#4 sub_82A1BE80(r3=in_r3)', '  +8  call#8 sub_82A90B18(r3=[in_r3+20])', '  +C  return r3=ret#8']
INT_JOIN = ['@82000500  [listing :1]', 'if (in_r4 != 0) {   // +4, skips to @82000510', '  @82000508  [listing :2]', '    +8  call#8 sub_82274580(r3=in_r3)', '}',
            '@82000510  [listing :3]', '  r3@82000510 = one of: @82000500 in_r3, @82000508 ret#8', '  +10  return r3=r3@82000510']
SIMPL = ['@82000600  [listing :1]', 'if (in_r4 != 0) {   // +4, skips to @82000610  ?(simplified: see listing :1-:4)', '  @82000608  [listing :2]', '    +8  return r3=1', '}',
         '@82000610  [listing :3]', '  +10  return r3=0']
CRCOND = ['@82000700  [listing :1]', 'if (cr0.lt) {   // +4, skips to @82000710', '  @82000708  [listing :2]', '    +8  return r3=1', '}', '@82000710  [listing :3]', '  +10  return r3=0']
GOTO = ['@82000800  [listing :1]', '  +0  if (in_r4 == 0) goto @82000810', '  +4  [in_r3] = 1  (u32)', '@82000810  [listing :2]', '  +10  return r3=0']
THREE = ['@82000900  [listing :1]', '  +0  call#0 sub_82001000(r3=in_r3)', '  +4  call#4 sub_82001100(r3=in_r3)', '  +8  call#8 sub_82001200(r3=in_r3)', '  +C  return r3=ret#8']
LOOP = ['@82000A00  [listing :1]', 'do {', '  @82000A04  [listing :2]  (loop head; back edge from @82000A08)', '    +4  [in_r3] = 0  (u32)', '} while (!cr0.eq);   // +8',
        '  +C  return r3=0']
FIVE = ['@82000B00  [listing :1]'] + ['  +%X  if (in_r%d == %d) return r3=%d' % (4 * i, 4 + i, i, i) for i in range(5)] + ['  +20  return r3=9']


def main():
    check(qreadflow is not None, 'qreadflow imports (the module of S112 TOOLREAD2)')
    if qreadflow is None:
        print('FAILED %d: %s' % (len(fails), '; '.join(fails)))
        return 1
    n = qreadaccessor.shape_of(dec(NEST, 14, 0x828ED218))
    check(n.cls == 'flow-set' and 'if ([r3+8] != 0) { if ([r3+8] != 3) { return r3=0 } }; [r3] = r4 (u32); [r3+4] = r5 (u32); [r3+8] = 1 (u32); return r3=1' in n.detail,
          'NEST: flow-set, the nesting kept, the stores outside both blocks (got %s)' % n)
    check('!([r3+8] != 0)' not in n.detail, 'NEST: no flat guard that would say the stores run only when [r3+8] is 0')
    t = qreadaccessor.shape_of(dec(TAILG, 6, 0x822555A8))
    check(t.cls == 'flow-call' and 'reads r3+184 u32; steps: if ([r3+184] >= 0) { tail sub_822BCE48(r3=[r3+184]) }; return r3=1' in t.detail, 'TAILG: guarded tail call (got %s)' % t)
    dt = qreadaccessor.shape_of(dec(DTOR, 21, 0x82270178))
    check(dt.cls == 'flow-call' and 'call#1C sub_8226FF68(r3=r3); if ((r4 & 1) != 0) { call#34 sub_82C2EA58(r3=r3, r4=1) }; return r3=r3; f1 never written here' in dt.detail,
          'DTOR: two calls, the flag guard, f1 left out and said so (got %s)' % dt)
    check(qshape.classify(dec(PRED, 8, 0x8289B018)).cls == 'predicate', 'PRED: qshape alone calls it a predicate (constants, no polarity)')
    p = qreadaccessor.shape_of(dec(PRED, 8, 0x8289B018))
    check(p.cls == 'flow-ret' and 'steps: if ([r3+24] != 7) { if ([r3+24] != 0) return r3=0 }; return r3=1' in p.detail, 'PRED: shape_of answers flow-ret with each path (got %s)' % p)
    e = qreadflow.classify(dec(ELSE))
    check(e is not None and 'if (!([r3+16] == 0)) { return r3=5 }; return r3=0' in e.detail, 'ELSE: an empty then-part with an else is the negated test (got %s)' % e)
    ps = qreadflow.classify(dec(PASS))
    check(ps is not None and 'tail sub_8294D470(r3=r3; r4 r5 r6 passed through)' in ps.detail, 'PASS: entry registers passed on are folded (got %s)' % ps)
    for name, lines in (('a field named after a store to it', AFTER_STORE), ('a field loaded before a call and named after it', AFTER_CALL),
                        ('an integer join', INT_JOIN), ('a ?(simplified mark', SIMPL), ('a cr0 condition', CRCOND), ('a goto', GOTO),
                        ('three calls', THREE), ('a loop', LOOP), ('five conditions', FIVE)):
        check(qreadflow.classify(dec(lines)) is None, 'refused: %s' % name)
    cap = qreadflow.CAP
    qreadflow.CAP = 40
    check(qreadflow.classify(dec(NEST, 14)) is None, 'refused: a rendering over CAP is never cut, the function is not flow')
    qreadflow.CAP = cap
    check(qreadflow.classify(dec(NEST, qreadflow.MAX_INSNS + 1)) is None, 'refused: over the instruction cap')
    # S112 FLOWARGS: a call shows the registers its callee reads
    D40 = ['@827D40D0  [listing :1]', '  +24  [in_r3] = 0x820335B4  (u32)', '  +28  call#28 sub_827D1908(r3=in_r3, r10=0x820335B4)',
           'if ((in_r4 & 1) != 0) {   // +38, skips to @827D4118', '  @827D410C  [listing :2]', '    +40  call#40 sub_82C2EA58(r3=in_r3, r4=1, r9=(in_r4 & 1))', '}',
           '@827D4118  [listing :3]', '  f1@827D4118 = one of: @827D40D0 ret#28.f1, @827D410C ret#40.f1', '  +5C  return r3=in_r3, f1=f1@827D4118']
    CALLEE = {0x827D1908: ['@827D1908  [listing :1]', '  +0  [in_r3] = 0x82033308  (u32)', '  +4  return r3=in_r3'],
              0x82C2EA58: ['@82C2EA58  [listing :1]', '  +0  if (in_r4 != 0) return r3=in_r3', '  +4  tail sub_82C2E000(r3=in_r3, r9=in_r9)'],
              0x82C2E000: ['@82C2E000  [listing :1]', '  +0  return r3=in_r3']}
    prov = qreadflow_args.callee_reads(lambda a: CALLEE[a])
    g = qreadflow.classify(dec(D40, 24, 0x827D40D0), prov)
    check(g is not None and 'call#28 sub_827D1908(r3=r3)' in g.detail and 'call#40 sub_82C2EA58(r3=r3, r4=1)' in g.detail and 'r10' not in g.detail and 'r9' not in g.detail,
          'FLOWARGS: only the registers the callee reads are shown (r10 and r9 are leftovers; r9 reaches only a tail whose callee ignores it) (got %s)' % g)
    g0 = qreadflow.classify(dec(D40, 24, 0x827D40D0))
    check(g0 is not None and 'r10=0x820335B4' in g0.detail and 'r9=(r4 & 1)' in g0.detail and 'args?' not in g0.detail, 'no provider: every printed argument, as before (got %s)' % g0)
    CALLEE2 = dict(CALLEE)
    del CALLEE2[0x82C2EA58]
    gm = qreadflow.classify(dec(D40, 24, 0x827D40D0), qreadflow_args.callee_reads(lambda a: CALLEE2[a]))
    check(gm is not None and 'call#40 sub_82C2EA58(r3=r3, r4=1, r9=(r4 & 1); args?)' in gm.detail and 'call#28 sub_827D1908(r3=r3)' in gm.detail,
          'FLOWARGS: a callee that cannot be decoded keeps the list, marked args? (got %s)' % gm)
    # the idioms
    CNT = ['@82000C00  [listing :1]', '  +0  r9 = u32 [in_r3+34176]', '  +8  return r3=(rotl32(cntlzw([in_r3+34176]),27) & 1)']
    c = qreadflow.classify(dec(CNT))
    check(c is not None and 'return r3=([r3+34176] == 0)' in c.detail, 'cntlzw: rotl(cntlzw(X),27)&1 is (X == 0) (got %s)' % c)
    CNT2 = ['@82000C10  [listing :1]', '  +0  r9 = u32 [in_r3+8]', '  +8  return r3=(cntlzw([in_r3+8]) >> 5 & 1)']
    c2 = qreadflow.classify(dec(CNT2))
    check(c2 is not None and 'return r3=([r3+8] == 0)' in c2.detail, 'cntlzw: the shift form is (X == 0) (got %s)' % c2)
    CNT3 = ['@82000C20  [listing :1]', '  +0  r9 = u32 [in_r3+8]', '  +8  return r3=(rotl32(cntlzw([in_r3+8]),26) & 1)']
    c3 = qreadflow.classify(dec(CNT3))
    check(c3 is not None and 'rotl32(cntlzw([r3+8]),26) & 1' in c3.detail and '== 0' not in c3.detail, 'near miss: another rotate count stays as printed (got %s)' % c3)
    INS = ['@82CAA578  [listing :1]', '  +0  r11 = u32 [in_r3+10568]', '  +8  [in_r3+10568] = rlwimi([in_r3+10568],in_r4,21,10,10)  (u32)', '  +18  return r3=in_r3']
    i1 = qreadflow.classify(dec(INS))
    check(i1 is not None and '[r3+10568] bit 0x200000 = r4 bit 0 (other bits kept, u32)' in i1.detail, 'rlwimi: one destination bit is `bit MASK = SRC bit N` (got %s)' % i1)
    INS2 = [INS[0], INS[1], '  +8  [in_r3+10568] = rlwimi([in_r3+10568],in_r4,21,10,11)  (u32)', INS[3]]
    i2 = qreadflow.classify(dec(INS2))
    check(i2 is not None and 'rlwimi([r3+10568],r4,21,10,11)' in i2.detail and 'bit 0x' not in i2.detail, 'near miss: a two-bit insert stays raw (got %s)' % i2)
    INS3 = [INS[0], INS[1], '  +8  [in_r3+10568] = rlwimi([in_r3+10572],in_r4,21,10,10)  (u32)', INS[3]]
    i3 = qreadflow.classify(dec(INS3))
    check(i3 is not None and 'rlwimi(' in i3.detail and 'bit 0x' not in i3.detail, 'near miss: an insert into another word stays raw (got %s)' % i3)
    # hooks
    check(set(qreadflow.FLOW) <= set(qreadaccessor.ACC) and set(qreadaccessor.ACC) == set(qreadcode.ACCESSOR), 'ACC and qreadcode.ACCESSOR hold the flow classes')
    check(qreadcode.is_trivial({1: n, 2: dt}) and not qreadcode.is_trivial({1: n, 2: qshape.Shape('logic')}), 'flow functions settle a unit by tool; one logic function does not')
    check(qreadcode.is_trivial({1: qshape.Shape('predicate', 'r3+4 in {1}; returns bool')}) is False, 'a bare qshape predicate is still not trivial')
    tr = qreadcode.tool_reading({0x1000: n, 0x1004: dt}, ['menus_a'])
    check('read whole from its decomp' in tr['purpose'] and 'what each called function does' in tr['missing'] and 'flow-call' in tr['because'],
          'tool reading of a flow unit: says how it was read, leaves the callees open (got %s)' % tr)
    tr0 = qreadcode.tool_reading({0x1000: qshape.Shape('getter', 'load r3+16 u32; returns it')}, ['menus_a'])
    check('every one a trivial shape (' in tr0['purpose'] and 'called function' not in tr0['missing'], 'a unit with no flow function keeps the old wording')
    trb = qreadcode.tool_reading({0x1000: qshape.Shape('acc-set', 'stores r3+16 u64 = ([r3+16] | 2048)')}, ['menus_a'])
    check('| 2048' not in trb['because'] and '/ 2048' not in trb['because'] and 'bitor 2048' in trb['because'], 'a bit-or is written `bitor`, never `/` (got %s)' % trb['because'])
    print('%s (%d failed)' % ('FAILED' if fails else 'all ok', len(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
