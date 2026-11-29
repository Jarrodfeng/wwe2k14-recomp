"""Selftest for q pach (S111 PACHTABLE). 0 game runs: a PLANTED word array (never the game's) through the shape rules, each rule with a planted
twin that must be left out and is seen to appear when its rule is switched off (WWE_QPACH_PLANT=nosort / nofunc); then the real index
(the MC_UNLOCK rows) when out/harness/index exists, else SKIP. Exit 1 = a check failed."""
import importlib
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qpach  # noqa: E402

fails = []


def check(what, ok, detail=''):
    print('%s %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else '  ' + str(detail)))
    if not ok:
        fails.append(what)


F = {0x82100000 + 0x10 * i for i in range(40)}
BASE = qpach.BASE


def planted():
    w = [0xDEAD0000, 0xDEAD0001]                                                  # +0 filler
    w += [1, 0x82100010, 2, 0x82100020, 9, 0x82100030, 12, 0x82100040]            # +8 table A: 4 sorted rows, all function starts
    w += [0xDEAD0002, 0xDEAD0003]
    w += [7, 0x82100010, 3, 0x82100020, 5, 0x82100030]                            # +30 twin B: not sorted (7, 3, 5)
    w += [0xDEAD0004, 0xDEAD0005]
    w += [1, 0x83000001, 2, 0x83000002, 3, 0x83000003]                            # +50 twin C: sorted, handlers are not functions
    w += [0xDEAD0006, 0xDEAD0007]
    w += [4, 0x82100050, 6, 0x82100060]                                           # +70 twin D: only 2 rows
    w += [0xDEAD0008, 0xDEAD0009]
    return w


def shape(plant):
    os.environ['WWE_QPACH_PLANT'] = plant
    m = importlib.reload(qpach)
    try:
        return m.shape_tables(planted(), F)
    finally:
        os.environ.pop('WWE_QPACH_PLANT', None)
        importlib.reload(qpach)


def starts(t):
    return sorted(s - BASE for s, _r in t)


def q(argv):
    r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'q.py')] + argv, capture_output=True, text=True, timeout=600)
    return r.returncode, r.stdout


def main():
    t = shape('')
    check('shape: only the sorted function-start 4-row table is found', starts(t) == [8] and len(t[0][1]) == 4, starts(t))
    check('twin: the unsorted table appears when the sort rule is off (seen to fail on old code)', 0x30 in starts(shape('nosort')), starts(shape('nosort')))
    check('twin: the non-function table appears when the function rule is off', 0x50 in starts(shape('nofunc')), starts(shape('nofunc')))
    check('twin: a 2-row run is below the minimum', 0x70 not in starts(shape('')) and 0x70 not in starts(shape('nosort')), '')
    check('holders: the root global of each write, first-seen, no duplicates',
          qpach.holders_of(['[0x836F2C20]+4', '[(r10@822BF930 + [[0x836F2C20]])+12]', '[r3@8+4]', '[0x836F2C24]']) == [0x836F2C20, 0x836F2C24], '')
    dec = qpach.holders_of(['[((((r27@826E1568 + r29@826E1568) * 21) + r28@826E1568) << 2)+2205588448]', '[r24@82612345]', '[in_r3+2181038079]'])
    check('holders: an indexed global the summary prints in decimal is a holder; an 8-digit register tag and a value below the image are not',
          dec == [0x83769BE0], [hex(x) for x in dec])
    taken, skipped = qpach.via_pick([('sub_82C2D940', [0x8392F67C]), ('sub_822C42D8', [0x836F2C38])], {'sub_82C2D940': 467, 'sub_822C42D8': 1})
    check('via: a shared utility callee (467 callers) is not followed; a worker with one caller is', taken == [('sub_822C42D8', [0x836F2C38])] and skipped == ['sub_82C2D940'],
          (taken, skipped))
    lines = ['    +B4  call#B4 sub_83424528(r3=r3@8280441C, r4=sp+80, r5=0x836264C0, r6=11, r7=0)', '    +BC  [r3@8280441C+64] = 0  (u32)',
             '    +D0  [r3@8280441C] = 0x820346BC  (u32)', '      +140  call#140 sub_83424528(r3=r3@828044AC, r4=0x820346B0, r5=0x83626518, r6=1, r7=0)',
             '      +144  [in_r3+8] = ret#140  (u32)']
    check('class: the vtable word stored at +0 of the object a ctor site built; a site whose object gets none has no class (the ctor default)',
          qpach.site_class(lines, 0xB4) == 0x820346BC and qpach.site_class(lines, 0x140) is None, (qpach.site_class(lines, 0xB4), qpach.site_class(lines, 0x140)))
    check('addr: g: / 0x / sub_ forms parse', qpach.parse_addr('g:0x836F2C20') == qpach.parse_addr('836F2C20') == qpach.parse_addr('sub_836F2C20') == 0x836F2C20, '')
    check('cstr: a printable NUL-ended name, not binary bytes',
          qpach.cstr(b'/BATL/ABCD\0\x01\x02\x03\x00', BASE) == '/BATL/ABCD' and qpach.cstr(b'/BATL/ABCD\0\x01\x02\x03\x00', BASE + 11) is None, '')
    sel = qpach.select({'tables': [{'addr': 1, 'pacs': ['/X/ONE'], 'rows': [{'leaf': 6, 'handler': 7, 'holders': [100]}, {'leaf': 9, 'handler': 8, 'holders': [101]}]},
                                   {'addr': 2, 'pacs': ['/X/TWO'], 'rows': [{'leaf': 3, 'handler': 7, 'holders': [100]}]}]}, holder=100)
    check('select: --holder keeps only the rows that fill it, across tables', [(t['addr'], [r['leaf'] for r in rows]) for t, rows in sel] == [(1, [6]), (2, [3])], sel)
    if not _main_index():
        print('SKIP real index rows: no q index here')
    else:
        rc, out = q(['pach', '--holder', '0x836F2C20'])
        check('real: HID leaf 6 -> sub_822BF850 -> 0x836F2C20 (MC_UNLOCK)', rc == 0 and 'leaf    6' in out and 'sub_822BF850' in out, out)
        check('real: leaves 7 / 13 fill the same holder; the SAVE table 0x83626D00 leaf 3 too',
              'leaf    7' in out and 'leaf   13' in out and 'table 0x83626D00' in out and 'leaf    3' in out, out)
        rc, out = q(['pach', '--leaf', '5'])
        check('real: COS leaf 5 -> sub_822CEB50 in the MSC1 table', 'sub_822CEB50' in out and '/BATL/MSC1' in out, out)
        rc, out = q(['pach', '--leaf', '141'])
        check('real: leaf 141 fills its own indexed global 0x83769BE0, not the thread table 0x8392F67C of the utility it calls',
              '0x83769BE0' in out and '0x8392F67C' not in out, out)
        rc, out = q(['pach', '--shape'])
        cp = [ln for ln in out.splitlines() if 'sub_828047E8+0x14C' in ln]
        check('real: the register site sub_828047E8+0x14C is resolved as a copy of its own reader table (0x83626340 and 0x836264C0), not left opaque',
              'register-passed' not in out and any('0x83626340' in ln and '0x836264C0' in ln for ln in cp), cp)
        check('real: shape-only finds are labelled as not passed to the reader, and 0x820664F0 carries the fact that names it (the UIPR opcode table)',
              'not passed to the reader' in out and any('0x820664F0' in ln and 'named:' in ln for ln in out.splitlines()), out[-1500:])
        rc, out = q(['look', 'g:0x836F2C20'])
        check('real: q look g:HOLDER prints the pach part', 'look: pach' in out and 'sub_822BF850' in out, out[:300])
        rc, out = q(['pach', '--holder', '0x83000000'])
        check('twin: a global nothing fills prints no row', rc == 0 and 'no row matches' in out, out)
    print('FAILED: %d' % len(fails) if fails else 'all ok')
    return 1 if fails else 0


def _main_index():
    try:
        import qwords
        return qwords.image_path() is not None
    except Exception:  # noqa: BLE001
        return False


if __name__ == '__main__':
    sys.exit(main())
