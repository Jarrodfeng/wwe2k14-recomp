r"""Selftest of qshape (S111 lane SHAPECLASS): `py -I tools/q/qshape_selftest.py`   (0 game runs, no index needed)

A. planted decomp texts (the exact line forms `q decomp` prints, taken from real functions), one or more per class: each must classify as planted, with the
   evidence the shape line names. Logic cases (a conditional tail call, a loop, a call with work around it) must stay logic.
B. the twin: a classifier that labels everything `logic` must FAIL these cases (at least one failure per non-logic planted case) - a selftest the twin passes proves nothing.
C. the deep block (qreaddeep.deep_block): a unit whose functions are all mechanical shapes prints "all shapes mechanical: no decomp body needed" and no body lines;
   a unit with one logic function keeps its body lines; the twin loses the first.
"""
import os
import sqlite3
import sys
import types

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qshape  # noqa: E402


def D(addr, *lines, insns=8):
    return {'addr': addr, 'insns': insns, 'lines': ['@%08X  [listing :1]' % addr] + list(lines)}


# (name, decomp dict, expected class, [substrings of the shape line], mech)
CASES = [
    ('stub returns this', D(0x828B31D0, '  +0  return r3=in_r3'), 'stub', ['returns r3=r3'], True),
    ('forwarder: this-adjust tail', D(0x82255190, '  +4  tail sub_82255210(r3=in_r3-16)'), 'forwarder', ['tail sub_82255210', 'r3=r3-16'], True),
    ('forwarder: plain tail', D(0x822A7240, '  +0  tail sub_822AA2F8(r3=in_r3, r4=in_r4, r5=in_r5)'), 'forwarder', ['args passed through'], True),
    ('forwarder: call + return', D(0x82BCDE98, '  +14  call#14 sub_82BC8FA8(r3=in_r3, r4=1)', '  +3C  return r3=ret#14'), 'forwarder', ['call+return', 'r4=1'], True),
    ('forwarder: vtable tail', D(0x82000100, '  +4  r11 = u32 [in_r3]', '  +8  tail *([in_r3]+12)(r3=in_r3)'), 'forwarder', ['via *([r3]+12)'], True),
    ('getter', D(0x82291918, '  +0  r3 = u32 [in_r3+448]', '  +4  return r3=[in_r3+448]'), 'getter', ['load r3+448 u32'], True),
    ('setter const', D(0x8233D648, '  +4  [in_r3+128] = 1  (u32)', '  +8  return r3=in_r3'), 'setter', ['r3+128 u32 = 1'], True),
    ('setter arg', D(0x82000200, '  +0  [in_r3+8] = in_r4  (u16)'), 'setter', ['r3+8 u16 = r4'], True),
    ('reset consts', D(0x828C57D0, '  +14  f0 = f32 [0x82004D54]  = 0.05 (1/20) (image)', '  +18  [in_r3+16] = 0  (u32)', '  +24  [in_r3+20] = 3  (u32)',
                      '  +2C  [in_r3+32] = 0.05 (1/20)[0x82004D54]  (f32)', '  +38  return r3=in_r3'), 'reset', ['r3+16 u32', 'r3+32 f32'], True),
    ('predicate: id set', D(0x822AA500, 'if (in_r3 != 23) {   // +4, skips to @822AA52C', '  @822AA508  [listing :510]',
                            '  if (in_r3 != 24) {   // +C, skips to @822AA52C', '    @822AA510  [listing :514]', '      +28  if (in_r3 != 27) return r3=0', '  }', '}',
                            '@822AA52C  [listing :529]', '  +30  return r3=1'), 'predicate', ['r3 in {23,24,27}', 'returns bool'], True),
    ('predicate: field in range', D(0x82000300, '  +0  r11 = u16 [in_r3+28]', 'if ([in_r3+28] != 7017) {   // +8, skips to @82000320', '  @8200030C  [listing :2]',
                                    '    +C  if ([in_r3+28] != 7018) return r3=0', '}', '@82000320  [listing :3]', '  +14  return r3=1'), 'predicate', ['r3+28 u16 in {7017,7018}'], True),
    ('predicate: bit test result', D(0x822A6EF0, '  +4  r10 = u8 [in_r3+45]', '  +18  return r3=subfe([in_r3+45]-1,[in_r3+45],([in_r3+45] != 0))'), 'predicate',
     ['returns bool'], True),
    ('map: constants by field', D(0x82000400, 'if ([in_r3+36] != 5) {   // +4, skips to @82000410', '  @82000408  [listing :2]', '    +8  return r3=910', '}',
                                  '@82000410  [listing :3]', '  +C  return r3=911'), 'map', ['r3+36', 'returns {910,911}'], True),
    ('jump-table', D(0x822A0BB8, '  +10  if ((in_r4 & 255)-3 >u 19) return r3=0', '  +20  r0 = u32 [0x822A0BE4]  = 0x822A0C34 (image)',
                     '  +28  switch (0x822A0C34[0x822A0BE4]) -> @822A0C34 @822A0C38', '@822A0C38  [listing :511]', '  +80  return r3=r3@822A0C38'), 'jump-table',
     ['2 entries, 2 distinct targets'], True),
    ('jump-table whose cases call', D(0x82000500, '  +28  switch ([in_r3+4]) -> @82000530 @82000540', '@82000530  [listing :2]', '  +30  call#30 sub_82000900(r3=in_r3)',
                                      '  +34  return r3=ret#30'), 'jump-table', ['cases store or call'], False),
    ('logic: conditional tail', D(0x822A1808, '  +0  r3 = u32 [in_r3+56]', 'if ([in_r3+56] != 0) {   // +8, skips to @822A1818', '  @822A1814  [listing :435]',
                                  '    +C  tail sub_822B0300(r3=[in_r3+56])', '}', '@822A1818  [listing :439]', '  +14  return r3=1'), 'logic', [], False),
    ('logic: loop', D(0x82000600, 'do {', '  @82000610  [listing :2]  (loop head; back edge from @82000610)', '    +2C  r9 = u32 [in_r3+4]', '} while (--ctr != 0);   // +34'), 'logic', [], False),
    ('logic: two calls', D(0x82000700, '  +14  call#14 sub_82000900(r3=in_r3)', '  +18  call#18 sub_82000A00(r3=ret#14)', '  +20  return r3=ret#18'), 'logic', [], False),
    ('logic: call then store', D(0x82BCDE98, '  +14  call#14 sub_82BC8FA8(r3=in_r3)', '  +24  [in_r3+640] = 0  (u32)',
                                 '  +28  [in_r3+496] = ([in_r3+496] | 1)  (u32)', '  +3C  return r3=ret#14'), 'logic', [], False),
]


def run_cases(classify):
    """-> list of failure texts (empty = every case matched its plant)"""
    bad = []
    for name, d, cls, subs, mech in CASES:
        s = classify(d)
        if s.cls != cls:
            bad.append('%s: got %s, want %s' % (name, s.cls, cls))
            continue
        for x in subs:
            if x not in s.line():
                bad.append('%s: shape line %r lacks %r' % (name, s.line(), x))
        if bool(s.mech) != mech:
            bad.append('%s: mech %s, want %s' % (name, s.mech, mech))
    return bad


def twin(d):
    return qshape.Shape('logic')


def deep_cases(classify):
    """qreaddeep.deep_block on planted units; -> list of failures"""
    import qdecomp
    import qreaddeep
    ux = sqlite3.connect(':memory:')
    ix = sqlite3.connect(':memory:')
    ux.execute('create table unit(unit_id, lo, hi)')
    ux.execute('create table units(unit_id, func)')
    ix.execute('create table funcs(addr, size)')
    for u, fs in ((1, [0x1000, 0x1010]), (2, [0x2000, 0x2010])):
        ux.execute('insert into unit values (?,?,?)', (u, fs[0], fs[-1]))
        for f in fs:
            ux.execute('insert into units values (?,?)', (u, f))
            ix.execute('insert into funcs values (?,?)', (f, 16))
    by_addr = {0x1000: D(0x1000, '  +0  return r3=in_r3'), 0x1010: D(0x1010, '  +4  tail sub_82255210(r3=in_r3-16)'),
               0x2000: D(0x2000, '  +4  tail sub_82255210(r3=in_r3-16)'), 0x2010: D(0x2010, 'do {', '} while (--ctr != 0);   // +34')}

    class Fake:
        def shape(self, a):
            return classify(by_addr[a])

    ctx = types.SimpleNamespace(units=ux, ix=ix, shapes=Fake())
    real_run = qdecomp.run

    def fake_run(con, addr, args):
        head = 'sub_%08X  header' % addr
        return head if args.fields else head + '\n\n  +0  BODYLINE'
    qdecomp.run = fake_run
    bad = []
    try:
        a = qreaddeep.deep_block(ctx, 1, 2, con=object())
        b = qreaddeep.deep_block(ctx, 2, 2, con=object())
    finally:
        qdecomp.run = real_run
    if 'all shapes mechanical: no decomp body needed' not in a or 'BODYLINE' in a or 'shape: ' not in a:
        bad.append('all-mechanical unit: header sentence missing, a body printed, or no shape line: %r' % a)
    if 'all shapes mechanical' in b or 'BODYLINE' not in b:
        bad.append('unit with a logic function: must keep its body lines: %r' % b)
    return bad


def main():
    fails = []
    real = run_cases(qshape.classify)
    fails += ['real classifier: ' + x for x in real]
    n_plain = sum(1 for c in CASES if c[2] != 'logic')
    twin_bad = run_cases(twin)
    if len(twin_bad) < n_plain:
        fails.append('the all-logic twin failed only %d of the %d non-logic cases: the cases do not discriminate' % (len(twin_bad), n_plain))
    fails += ['deep block: ' + x for x in deep_cases(qshape.classify)]
    if not deep_cases(twin):
        fails.append('the all-logic twin passed the deep-block cases: they do not discriminate')
    for f in fails:
        print('FAIL', f)
    print('qshape_selftest: %d cases, twin failed %d of %d non-logic cases, %d failure(s)' % (len(CASES), len(twin_bad), n_plain, len(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
