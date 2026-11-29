"""Selftest of qreadunseen (S112 lane PICKUNSEEN): `q read pick --unseen` gives the functions no reading cites to a code reader, whole.

    py -I tools/q/qreadunseen_selftest.py

Planted (a temp read store, plain-string decomp blocks, no index):
  unit 1  4 functions (big 400 insns, two mid, one small); a stored reading cites the block of the 2nd: the biggest is `unseen` and gets a sheet carrying its block whole
          (no `... more body lines` cut), without the cited function; the sheet is recorded as issued per function.
  unit 2  every function cited: no function is unseen, so no sheet.
  record  a reading stored after the sheet and citing the unseen function's offset reads that function (qreadfunc.funcs_read), so the next pick does not offer it again.
Every twin fails on the code before PICKUNSEEN: qreadunseen does not exist and qreadparts.write has no first_of.
"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadbest  # noqa: E402
import qreadcode  # noqa: E402
import qreadfunc  # noqa: E402
import qreadissued  # noqa: E402
import qreadparts  # noqa: E402
import qreadunseen  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


BIG, MID, MID2, SMALL = 0x1000, 0x2000, 0x3000, 0x4000
BLOCKS = {
    BIG: ['  sub_00001000  0x00001000  size 1600', '  fields read:    [in_r3+10464] u32', '  constants:      4660', '  body:', '    +0  r11 = u32 [in_r3+10464]', '    +4  call sub_82001234'],
    MID: ['  sub_00002000  0x00002000  size 240', '  fields read:    [in_r3+20470] u32', '  body:', '    +0  r11 = u32 [in_r3+20470]'],
    MID2: ['  sub_00003000  0x00003000  size 200', '  fields read:    [in_r3+30470] u32', '  body:', '    +0  r11 = u32 [in_r3+30470]'],
    SMALL: ['  sub_00004000  0x00004000  size 80', '  fields read:    [in_r3+40470] u32', '  body:', '    +0  r11 = u32 [in_r3+40470]'],
}
TABLE = [(BIG, 400, 'logic'), (MID, 60, 'logic'), (MID2, 50, 'logic'), (SMALL, 20, 'logic')]
BASE = '# unit 1  4 funcs\npage: p\n' + ''.join('%08X %dB %di f_%d\n fld r3+4\n' % (a, n * 4, n, a) for a, n, _c in TABLE)


def blocks(a):
    return (BLOCKS[a], 1.0)


def row(rid, unit, because, when):
    return {'id': rid, 'unit_id': unit, 'because': because, 'when_': when, 'confidence': 'medium', 'model': 'sonnet', 'verdict': None, 'purpose': 'p', 'missing': '', 'batch': 'b'}


def main():
    tmp = tempfile.mkdtemp(prefix='qunseen_t')
    db = os.path.join(tmp, 'read.s2.db')
    qread.open_rw(db).close()
    # an earlier sheet of unit 1 with the 2nd function's block, and a reading after it citing that block
    os.makedirs(os.path.join(tmp, 'old'))
    old = qreadparts.part_text(1, 1, 1, BASE, [MID], blocks, {MID: 240})
    with open(os.path.join(tmp, 'old', '1.txt'), 'w', encoding='utf-8') as fh:
        fh.write(old)
    qreadissued.record([1], os.path.join(tmp, 'old'), db, when='2026-11-29 09:00:00')
    qread.store('## U1\nunit: 1\npurpose: x | confidence: medium | because: reads +20470 of the second function\nsystem: s\nmissing: x\nlisting needed: no\n', 'b0', 'sonnet', db)
    c = qread.open_ro(db)
    rows = [r for r in qreadbest.rows(c) if r['unit_id'] == 1]
    iss = qreadfunc.load(c)
    c.close()
    check(qreadfunc.funcs_read(iss[1], rows) and set(qreadfunc.funcs_read(iss[1], rows)) == {MID}, 'setup: the stored reading cites function %X only' % MID)
    un = qreadunseen.unseen_of(TABLE, rows, iss[1], qreadcode.TRIVIAL)
    check(un[0] == BIG and MID not in un, 'unseen_of: the biggest uncited function is unseen, the cited one is not (got %s)' % [hex(a) for a in un])
    # the sheet: only the unseen, whole
    ps = qreadparts.unit_parts(1, TABLE, {MID: 1.0}, qreadcode.TRIVIAL, blocks, BASE, per_part=3, share=0.0, gpu=un)
    text = ps[0][1] if ps else ''
    check(len(ps) == 1 and ps[0][2] == un, 'sheet: one part holding exactly the unseen functions (got %s)' % [p[2] for p in ps])
    check('sub_00001000' in text and '+4  call sub_82001234' in text and 'more body lines' not in text and 'sub_00002000' not in text, 'sheet: the biggest unseen function whole, the cited one absent')
    # fully cited unit: nothing
    rows_all = [row(5, 2, 'x', '2026-11-29 10:00:00')]
    cites_all = {a for a, _n, _c in TABLE}
    import qreadrole_extra
    check(qreadrole_extra.unseen_pick(TABLE, cites_all, qreadcode.TRIVIAL) == [], 'a fully cited unit has no unseen function (so first_of is empty and write() gives it no sheet)')
    check(rows_all and not qreadparts.unit_parts(2, TABLE, {a: 1.0 for a in cites_all}, qreadcode.TRIVIAL, blocks, BASE, per_part=3, share=0.0, gpu=[]), 'a unit with nothing unseen: no sheet')
    # recorded as issued, a citing reading counts
    os.makedirs(os.path.join(tmp, 'new'))
    with open(os.path.join(tmp, 'new', ps[0][0]), 'w', encoding='utf-8') as fh:
        fh.write(text)
    n = qreadissued.record([1], os.path.join(tmp, 'new'), db, when='2026-11-29 11:00:00', files=[(1, ps[0][0])])
    c = qread.open_rw(db)
    got = [r[0] for r in c.execute("select func from deep_issued_func where outdir like '%new' order by func")]
    c.close()
    check(n == 1 and got == [BIG, MID2], 'recorded: one deep_issued_func row per unseen function (got %s)' % got)
    qread.store('## U1\nunit: 1\npurpose: y | confidence: medium | because: the call to sub_82001234 and the +10464 field of the big function\nsystem: s\nmissing: x\nlisting needed: no\n', 'b1', 'sonnet', db)
    c = qread.open_ro(db)
    rows2 = [r for r in qreadbest.rows(c) if r['unit_id'] == 1]
    rd = qreadfunc.funcs_read(qreadfunc.load(c)[1], rows2)
    c.close()
    check(BIG in rd, 'a reading citing the unseen function\'s block counts for it (read: %s)' % sorted(hex(a) for a in rd))
    import inspect
    check('first_of' in inspect.signature(qreadparts.write).parameters, 'qreadparts.write takes first_of (the hook of the mode)')
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
