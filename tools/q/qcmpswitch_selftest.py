"""Self-test of `q cmpswitch` (S111 QMISS7): `py -I tools/q/qcmpswitch_selftest.py [--no-real]`   (0 game runs)

A. A planted compare-and-branch tree (our own invented listing in a TEMP folder, run through qdecomp.read_listing -> qcmpswitch.analyse), each check with a
   twin (a WRONG expectation must FAIL; exit 2 = a twin was not caught):
     tree   `cmpwi r11,50 ; bgt HI ; beq A` then `addic. r11,r11,-7 ; beq B` (a subtract node: the case is W = 7, not 0) then `cmpwi r11,3 ; bne D` whose FALL
            THROUGH is the case W = 10; the high side compares 60 and a `lis`/`ori` constant in a register (`cmpw r11,r10`, W = 0x10002). Five cases, four target
            blocks that store a vtable-like constant, two of which store the same one: 5 cases -> 5 targets -> 4 stored constants.
     twin   a function with 3 compares is no switch (MIN_CASES): analyse -> None, no hint (q tables must not point at it)
B. The real converter factory sub_82CE0598 (R100_B8): 40 case values -> 34 distinct stored constants (the class vtables), DXT1 / 2_3 / 4_5 (0x1A200012 / 13 / 14)
   in blocks that store the one vtable 0x8208B658, the three YUV words 0x1828000B / 1A20000B / 1A20000C one vtable 0x8208B668. SKIPs without generated/ or the index.
"""
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qcmpswitch  # noqa: E402
import qdecomp  # noqa: E402
import qtables  # noqa: E402
from qslice_selftest import check, twin  # noqa: E402
import qslice_selftest as qs  # noqa: E402
from qtables_selftest import listing  # noqa: E402

ALLOC = 0x82250050


def block(label, vt_lo):
    return [('label', label), 'li r3,128', f'bl 0x{ALLOC:08x}', 'mr r31,r3', 'lis r11,-32000', f'addi r11,r11,{vt_lo}', 'stw r11,0(r31)', 'b <J>']


def tree():
    items = ['lwz r11,4(r3)', 'cmpwi cr6,r11,50', 'bgt cr6,<HI>', 'beq cr6,<A>', 'addic. r11,r11,-7', 'beq <B>', 'cmpwi cr6,r11,3', 'bne cr6,<D>']
    items += block('C', 48) + [('label', 'D'), 'li r3,0', 'b <J>']
    items += [('label', 'HI'), 'cmpwi cr6,r11,60', 'beq cr6,<E>', 'lis r10,1', 'ori r10,r10,2', 'cmpw cr6,r11,r10', 'beq cr6,<F>', 'li r3,0', 'b <J>']
    items += block('A', 16) + block('B', 32) + block('E', 32) + block('F', 64)
    items += [('label', 'J'), 'blr']
    return items


def planted():
    tmp = tempfile.mkdtemp(prefix='qcmpswitch_selftest_')
    try:
        insns, _labs, L, _p = listing(tmp, 0x82300000, tree())
        res = qcmpswitch.analyse(insns)
        got = {v: t for r in (res['rows'] if res else []) for v in r['values'] for t in [r['target']]}
        check('tree: selector r11, 5 case values 50 / 7 / 10 / 60 / 0x10002', res is not None and res['root'] == 'r11' and sorted(got) == [7, 10, 50, 60, 0x10002], str(sorted(got)))
        check('tree: the subtract node: addic. -7 + beq is the case W = 7 (block B), not 0', got.get(7) == L['B'] and 0 not in got, str(got))
        check('tree: the fall through of `bne` is a case (W = 3 + 7 = 10, block C)', got.get(10) == L['C'], str(got))
        check('tree: cmpw with a lis/ori constant register is the case 0x10002 (block F)', got.get(0x10002) == L['F'], str(got))
        check('tree: 5 cases -> 5 targets -> 4 stored constants (blocks B and E store the same one)', res['cases'] == 5 and res['targets'] == 5 and res['consts'] == 4, str((res['cases'], res['targets'], res['consts'])))
        row = {r['target']: r for r in res['rows']}[L['A']]
        check('tree: block A allocates 128 and stores 0x83000010 at 0(r31)', row['calls'] and row['calls'][0][0] == ALLOC and row['calls'][0][1].get('r3') == 128
              and row['stores'] == [('0(r31)', 0x83000010)], str(row))
        twin('tree: the case is W = 0 (the delta forgotten)', 0 in got)
        twin('tree: 6 cases', res['cases'] == 6)
        twin('tree: 4 distinct stored constants are 5', res['consts'] == 5)
        check('hint: q tables is pointed at cmpswitch', bool(qcmpswitch.hint(insns)) and 'q cmpswitch sub_82300000' in qcmpswitch.hint(insns), str(qcmpswitch.hint(insns)))
        small = ['lwz r11,4(r3)', 'cmpwi cr6,r11,1', 'beq cr6,<X>', 'cmpwi cr6,r11,2', 'beq cr6,<X>', 'cmpwi cr6,r11,3', 'beq cr6,<X>', ('label', 'X'), 'blr']
        insns, _labs, L, _p = listing(tmp, 0x82301000, small)
        check('three compares are no switch (None, no hint)', qcmpswitch.analyse(insns) is None and qcmpswitch.hint(insns) is None, '')
        twin('three compares are a switch', qcmpswitch.analyse(insns) is not None)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def real():
    try:
        import q as qmod
        con = qmod.connect(qmod.DB)
    except Exception as ex:  # noqa: BLE001
        print(f'SKIP B (no q index: {ex})')
        return
    if not os.path.isdir(qdecomp.GEN):
        print('SKIP B (no generated/ tree)')
        return
    addr = qmod.resolve(con, 'sub_82CE0598')[0]
    f = con.execute('SELECT * FROM funcs WHERE addr = ?', (addr,)).fetchone()
    insns, _l, _a, _b = qdecomp.read_listing(os.path.join(qdecomp.GEN, f['file']), f['line'], f['name'], addr)
    res = qcmpswitch.analyse(insns)
    const = {v: r['const'] for r in res['rows'] for v in r['values']}
    check('real: sub_82CE0598 = 40 case values -> 34 distinct stored constants (R100_B8)', res['cases'] == 40 and res['consts'] == 34, str((res['cases'], res['consts'])))
    check('real: DXT1 / 2_3 / 4_5 store the one vtable 0x8208B658', {const.get(v) for v in (0x1A200012, 0x1A200013, 0x1A200014)} == {0x8208B658}, str(const))
    check('real: the YUV words store 0x8208B668', {const.get(v) for v in (0x1828000B, 0x1A20000B, 0x1A20000C)} == {0x8208B668}, str(const))
    check('real: 0x18280006 (A8R8G8B8) -> 0x8208B458', const.get(0x18280006) == 0x8208B458, str(const.get(0x18280006)))
    twin('real: 41 cases', res['cases'] == 41)
    twin('real: 0x18280006 -> 0x8208B468', const.get(0x18280006) == 0x8208B468)


def main():
    planted()
    if '--no-real' not in sys.argv:
        real()
    nf, nt = len(qs.FAILS), len(qs.TWINS_MISSED)
    print(f'qcmpswitch_selftest: {nf} failed, {nt} twins not caught')
    return 1 if nf else 2 if nt else 0


if __name__ == '__main__':
    sys.exit(main())
