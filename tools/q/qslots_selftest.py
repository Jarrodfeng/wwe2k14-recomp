"""Self-test of `q slots` and its text reader (qslots.py, qdecomp_lines.py, S111 QMISS6): `py -I tools/q/qslots_selftest.py [--no-real]`   (0 game runs)

A. qdecomp_lines on planted decomp text: the linear forms of the printed address expressions, the `if` guards (also the block after a then-body that always
   returns: only reached when the condition is false), the joins, the pass-through return (r3 + 8).
B. A planted three-slot table in the real shape (invented addresses): an initialiser (header word 3), a bracket writer with `if (in_r3 == 1)` (pass count + 1) and
   `else` (slot r3), an interrupt callback registered through d3d_insert_interrupt with the slot's address, an accessor returning r3 + 8, a reader of slot 0 through it,
   two callers (r3 = 0 and r3 = 1, the second one an op handler). Expected: slot 0 has its reader; slots 1..2 are written (by the writer and the callback, per caller)
   and FLAGGED. Each twin changes one thing and the flag must change with it: a reader of slots 1 and 2 added = no flag; a reader of slot 1 only = slot 2 alone flagged;
   no caller with r3 = 1 = nothing written there; a caller passing a non-constant = a CUT and the verdict [L]; a function that reads constant offsets only = no stride.
C. The real tree (SKIP without the q index / generated tree): E1THREAD's table [0x8392E970]: header 3 slots, slot 0 read by sub_824D7988 and sub_827F09E0 (+16),
   slots 1..2 FLAGGED, written by ops 73 and 74 (through sub_82BA7488 / sub_82BA74D8), 0 cuts; the same real tree with a planted reader of slots 1 and 2 added = no flag.
Exit 0 = all pass, 1 = a check failed, 2 = a planted twin was NOT caught.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qdecomp_lines as dl  # noqa: E402
import qslots  # noqa: E402

FAILS, TWINS = [], []
G = 0x83A00000
INSERT_FN = 0x82CB71D0
INIT, WRITER, CB, ACC, RDR0, C0, C1, RDR1, RDR1B, RDR_OFF = 0x82F00000, 0x82F00100, 0x82F00200, 0x82F00300, 0x82F00400, 0x82F00500, 0x82F00600, 0x82F00700, 0x82F00800, 0x82F00900

TEXT = {
    INIT: ['@82F00000  [listing :1]', '  +24  call#24 sub_82C2DCD8(r3=128, r4=2, r5=0)', '  r3@82F00028 = one of: @82F00000 ret#24',
           '  +4C  [r3@82F00028] = 3  (u32)', '  +8C  [0x83A00000] = r3@82F00028+8  (u32)'],
    WRITER: ['@82F00100  [listing :1]', 'if (in_r3 == 1) {   // +20, else @82F001B4', '  @82F00130  [listing :5]', '    +30  r10 = u32 [0x83A00000]',
             '    +3C  r11 = u32 [([0x83A00008] << 2)+2208235532]',
             '    +4C  r11@+4C = (([([0x83A00008] << 2)+2208235532]+1 + ([([0x83A00008] << 2)+2208235532]+1 << 2)) << 3)',
             '    +54  [(r11@+4C + [0x83A00000])] = 1  (u32)', '} else {', '  @82F001B4  [listing :9]', '    +74  r11 = u32 [0x83A00000]',
             '    +80  [(((in_r3 + (in_r3 << 2)) << 3) + [0x83A00000])] = 1  (u32)', '}   // join @82F001DC', '@82F001DC  [listing :12]',
             '  r31@82F001DC = one of: @82F00130 (r11@+4C + [0x83A00000]), @82F001B4 (((in_r3 + (in_r3 << 2)) << 3) + [0x83A00000])',
             '  +9C  call#9C sub_82CB71D0(r3=0, r4=0x10000000, r5=0x82F00200, r6=r31@82F001DC+8)', '  +B0  return r3=ret#9C'],
    CB: ['@82F00200  [listing :1]', '  +1C  r11 = u64 [in_r3]', '  +24  r9 = u64 [in_r3+16]', '  +2C  [in_r3+8] = (r9 - r11)  (u64)'],
    ACC: ['@82F00300  [listing :1]', '  +4  return r3=in_r3+8'],
    RDR0: ['@82F00400  [listing :1]', '  +10  r3 = u32 [0x83A00000]', '  +14  call#14 sub_82F00300(r3=[0x83A00000])', '  +18  f0 = f64 [ret#14+8]'],
    C0: ['@82F00500  [listing :1]', '  +30  call#30 sub_82F00100(r3=0)'],
    C1: ['@82F00600  [listing :1]', '  +30  call#30 sub_82F00100(r3=1)'],
    RDR1: ['@82F00700  [listing :1]', '  +10  r3 = u32 [0x83A00000]', '  +14  r4 = u32 [([0x83A00000]+56)]', '  +18  r5 = u32 [([0x83A00000]+96)]'],
    RDR1B: ['@82F00800  [listing :1]', '  +10  r3 = u32 [0x83A00000]', '  +14  r4 = u32 [([0x83A00000]+56)]'],
    RDR_OFF: ['@82F00900  [listing :1]', '  +10  r3 = u32 [0x83A00000]', '  +14  r4 = u32 [([0x83A00000]+16)]'],
}
REFS = [INIT, WRITER, RDR0]
CALLERS = {WRITER: [(C0, C0 + 0x30), (C1, C1 + 0x30)]}


class Planted:
    def __init__(self, text=None, refs=None, callers=None):
        self.text = dict(TEXT)
        self.text.update(text or {})
        self.r = list(REFS if refs is None else refs)
        self.c = dict(CALLERS if callers is None else callers)

    def fx(self, a):
        return dl.parse_fx(a, self.text[a]) if a in self.text else None

    def refs(self, g):
        return sorted(self.r)

    def callers(self, a):
        return self.c.get(a, [])

    def name(self, a):
        return {WRITER: 'bracket_begin', C1: 'scene_pass_begin'}.get(a)

    def handler_ops(self):
        return {C1: [73]}


class Aug:
    """the real tree plus planted functions (a reader added)"""

    def __init__(self, real, text, refs):
        self.real, self.text, self.r = real, text, refs

    def fx(self, a):
        return dl.parse_fx(a, self.text[a]) if a in self.text else self.real.fx(a)

    def refs(self, g):
        return sorted(set(self.real.refs(g)) | set(self.r))

    def callers(self, a):
        return self.real.callers(a)

    def name(self, a):
        return self.real.name(a)

    def handler_ops(self):
        return self.real.handler_ops()


def check(name, cond, detail=''):
    if cond:
        print('ok   ' + name)
    else:
        FAILS.append(name)
        print('FAIL %s %s' % (name, str(detail)[:900]))


def twin(name, wrong_holds):
    if wrong_holds:
        TWINS.append(name)
        print('TWIN NOT CAUGHT ' + name)
    else:
        print('ok   twin %s (the wrong expectation fails)' % name)


def flags(res):
    return sorted(s for s, r in res['rows'].items() if r['flag'])


def run(src, g=G, **kw):
    res = qslots.analyse(src, g, **kw)
    return res, '\n'.join(qslots.lines(res, src, 'g:0x%08X' % g))


def part_a():
    fx = dl.parse_fx(WRITER, TEXT[WRITER])
    E = dl.Eval(fx, G)
    alts = E.alts('(((in_r3 + (in_r3 << 2)) << 3) + [0x83A00000])')
    check('A linear form: 40 * in_r3 + T', alts == [((), {'T': 1, 'in_r3': 40})], alts)
    twin('A linear form: 5 * in_r3', alts[0][1].get('in_r3') == 5)
    al = E.alts('r31@82F001DC+8')
    check('A a join gives one alternative per block, each + 8', [(l, x.get('')) for l, x in al] == [(('82F00130',), 48), (('82F001B4',), 8)], al)
    check('A the then-block holds only for in_r3 == 1, the else-block only otherwise',
          fx.bguards['82F00130'] == (('in_r3 == 1', True),) and fx.bguards['82F001B4'] == (('in_r3 == 1', False),), fx.bguards)
    check('A guards are decided per caller: r3 = 0 prunes the then-block, r3 = 1 the else-block, an unknown r3 keeps both',
          not dl.guards_hold(fx.bguards['82F00130'], {'in_r3': 0}) and not dl.guards_hold(fx.bguards['82F001B4'], {'in_r3': 1}) and
          dl.guards_hold(fx.bguards['82F00130'], {}) and dl.guards_hold(fx.bguards['82F001B4'], {}), '')
    ret = ['@82F00A00  [listing :1]', 'if (in_r3 == 1) {   // +14, skips to @82F00A40', '  @82F00A18  [listing :2]', '    +1C  [0x83A00100] = 5  (u32)', '    +94  return r3=1',
           '}', '@82F00A40  [listing :3]', 'if ([0x83A00104] != 0) {   // +B4, skips to @82F00A80', '  @82F00A50  [listing :4]', '    +C0  [0x83A00108] = 0  (u32)', '}',
           '@82F00A80  [listing :5]', '    +D0  [0x83A0010C] = 7  (u32)', '    +E4  return r3=0']
    f2 = dl.parse_fx(0x82F00A00, ret)
    ev = {e['off']: e for e in f2.events if e['k'] == 'W'}
    check('A the block after a then-body that always returns is guarded by the negation, also inside a later `if`',
          set(ev[0xC0]['guards']) == {('in_r3 == 1', False), ('[0x83A00104] != 0', True)} and ev[0xD0]['guards'] == (('in_r3 == 1', False),) and ev[0x1C]['guards'] == (('in_r3 == 1', True),),
          [e['guards'] for e in ev.values()])
    nores = [l if '+94  return' not in l else '    +94  [0x83A00110] = 1  (u32)' for l in ret]
    f3 = dl.parse_fx(0x82F00A00, nores)
    ev3 = {e['off']: e for e in f3.events if e['k'] == 'W'}
    twin('A twin: a then-body that falls through also guards the code after it', ev3[0xD0]['guards'] == (('in_r3 == 1', False),))
    pa = dl.Eval(dl.parse_fx(RDR0, TEXT[RDR0]), G, lambda t: ('r3', 8) if t == ACC else None)
    check('A the accessor that returns r3 + 8: ret#14+8 = T + 16', pa.alts('ret#14+8') == [((), {'T': 1, '': 16})], pa.alts('ret#14+8'))
    twin('A without the pass-through the accessor result is opaque', dl.Eval(dl.parse_fx(RDR0, TEXT[RDR0]), G).alts('ret#14+8')[0][1].get('T') == 1)


def part_b():
    res, text = run(Planted())
    check('B stride 40, 3 slots from the header word the initialiser stores', res['stride'] == 40 and res['N'] == 3 and res['header'][1] == INIT, (res['stride'], res['N'], res['header']))
    check('B slots 1..2 are FLAGGED, slot 0 is not', flags(res) == [1, 2], (flags(res), text))
    check('B slot 0 has the consumer read (through the accessor, +16)', [(h['fn'], h['field']) for h in res['rows'][0]['cons']] == [(RDR0, 16)], text)
    wr1 = {(h['fn'], h['own']['cb'] if h['own'] else None) for h in res['rows'][1]['W']}
    check('B slots 1..2 are written by the writer and by the interrupt callback registered with the slot address', wr1 == {(WRITER, None), (CB, CB)}, wr1)
    check('B the else-block (slot r3) is only slot 0, from the r3 = 0 caller; slots 1..2 come from the r3 = 1 caller', all(h['via'][0] == C1 for h in res['rows'][1]['W']) and
          all(h['via'][0] == C0 for h in res['rows'][0]['W']), text)
    check('B the op that reaches the r3 = 1 caller is named', '[op 73]' in text and 'FLAG slots 1..2' in text and '0 cut(s)' in text, text)
    check('B the callback\'s own reads of its slot are own reads, not consumers', all(h['own'] or h['root'] == WRITER for h in res['rows'][1]['own']) and not res['rows'][1]['cons'], text)
    twin('B twin: slot 0 is flagged', 0 in flags(res))
    twin('B twin: the callback writes are not part of slot 1', all(h['own'] is None for h in res['rows'][1]['W']))
    r2, t2 = run(Planted(refs=REFS + [RDR1]))
    check('B twin world: a reader of slots 1 and 2 added = no slot flagged', flags(r2) == [] and 'no slot is written and unread' in t2, (flags(r2), t2))
    r3, t3 = run(Planted(refs=REFS + [RDR1B]))
    check('B half twin: a reader of slot 1 only = slot 2 alone flagged', flags(r3) == [2], flags(r3))
    r4, t4 = run(Planted(callers={WRITER: [(C0, C0 + 0x30)]}))
    check('B twin: no caller with r3 = 1 = slots 1..2 are not written, nothing flagged', flags(r4) == [], (flags(r4), t4))
    bad = dict(TEXT)
    bad[C1] = ['@82F00600  [listing :1]', '  +30  call#30 sub_82F00100(r3=in_r3)']
    r5, t5 = run(Planted(text=bad))
    check('B twin: a caller that passes a non-constant is a CUT and the verdict is [L]', r5['walk'].cuts and '[L ' in t5.replace('[L over', '[L ') and 'passes no constant' in t5, t5)
    twin('B twin: the same case keeps the verdict [C]', 'FLAG' in t5 and '[C over' in t5 and not r5['walk'].cuts)
    r6, t6 = run(Planted(refs=[RDR_OFF]))
    check('B a function that reads constant offsets only has no stride: "no slot-indexed access"', r6['stride'] is None and 'no slot-indexed access' in t6, t6)
    r7, t7 = run(Planted(refs=REFS + list(range(0x82F10000, 0x82F10000 + 20))), max_refs=12)
    check('B more holders than --max-refs is skipped with the call to widen it', r7['skipped'] and 'skipped' in t7 and '--max-refs' in t7, t7)


def part_c():
    try:
        import q as qmod
        con = qmod.connect(qmod.DB)
        import qdecomp
    except Exception as ex:  # noqa: BLE001
        print('SKIP C (no q index: %s)' % ex)
        return
    if not os.path.isdir(qdecomp.GEN):
        print('SKIP C (no generated/ tree)')
        return
    real = qslots.RealSrc(con)
    g = 0x8392E970
    res, text = run(real, g)
    check('C real: stride 40, 3 slots from sub_82C16A28\'s header word', res['stride'] == 40 and res['N'] == 3 and res['header'][1] == 0x82C16A28, (res['stride'], res['N'], res['header']))
    check('C real: E1THREAD re-found: slots 1..2 written and never read (FLAGGED), slot 0 not', flags(res) == [1, 2], text)
    check('C real: slot 0 is read by sub_824D7988 and sub_827F09E0 at +16', sorted((h['fn'], h['field']) for h in res['rows'][0]['cons']) == [(0x824D7988, 16), (0x827F09E0, 16)], text)
    check('C real: the writers of slots 1..2 are reached from ops 73 and 74 (sub_82BA7488 / sub_82BA74D8)', '[op 73]' in text and '[op 74]' in text and 'sub_82BA7488' in text
          and 'sub_82BA74D8' in text and 'FLAG slots 1..2' in text, text)
    check('C real: 0 cuts, verdict [C]', not res['walk'].cuts and '[C over' in text, res['walk'].cuts)
    rdr = {0x8FFF0000: ['@8FFF0000  [listing :1]', '  +10  r3 = u32 [0x8392E970]', '  +14  r4 = u32 [([0x8392E970]+56)]', '  +18  r5 = u32 [([0x8392E970]+96)]']}
    res2, text2 = run(Aug(real, rdr, [0x8FFF0000]), g)
    check('C real + a planted reader of slots 1 and 2 = no slot flagged (the past bug is not re-reported when it has a reader)', flags(res2) == [], text2)
    twin('C real twin: the planted reader changes nothing', flags(res2) == [1, 2])


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    part_a()
    part_b()
    if '--no-real' not in argv:
        part_c()
    print('qslots_selftest: %d failed, %d twins not caught' % (len(FAILS), len(TWINS)))
    return 1 if FAILS else 2 if TWINS else 0


if __name__ == '__main__':
    sys.exit(main())
