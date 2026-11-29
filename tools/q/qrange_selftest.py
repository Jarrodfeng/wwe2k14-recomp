"""Self-test of `q range` (qrange.py), S111 QVCALLVT (moved out of qvcallvt_selftest.py when `q vcall --vt` was removed, QOBJ-RM):
`py -I tools/q/qrange_selftest.py [--no-real]`   (0 game runs)

A. Planted listings (invented instruction sequences in a TEMP folder, no game code): the load of +1056 (forwarders; the holder's ctor store is not a
   load), the store of +1056, the call of the ctor, --exclude, and two filters at once. Each check has its twin: the wrong expectation must FAIL.
B. The real re-find (a machine without generated/ or the q index SKIPs): `range 0x82B55000 0x82B56000 --loads 1056` lists the page forwarders.
Exit 0 = all pass, 1 = a check failed, 2 = a planted twin was NOT caught.
"""
import os
import shutil
import sqlite3
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qrange  # noqa: E402
import qstruct_selftest as qs  # noqa: E402  the planted source the q struct selftest uses

FAILS, TWINS_MISSED = [], []
check, twin = qs.check, qs.twin
qs.FAILS, qs.TWINS_MISSED = FAILS, TWINS_MISSED

VT, HVT = 0x82300000, 0x82300100
SL0, SL1, CTOR, HCTOR, HFWD = 0x82301000, 0x82301100, 0x82301200, 0x82301300, 0x82301400
LOCAL, MAKER, ALLOC = 0x82302000, 0x82302500, 0x82302600
DCTOR, H2FWD, STORER = 0x82301600, 0x82301700, 0x82301800
CALL = ['lwz r11,0(r31)', 'lwz r10,48(r11)', 'mtctr r10', 'mr r3,r31', 'bctrl ', 'blr']


class Src(qs.PlantSource):
    pass


def lis_hi(a):
    h = a >> 16
    return h - 0x10000 if h >= 0x8000 else h


def vptr(reg, vt):
    return [f'lis {reg},{lis_hi(vt)}', f'addi {reg},{reg},{vt & 0xFFFF}', f'stw {reg},0(r31)']


def plant(S):
    S.add(CTOR, ['mr r31,r3'] + vptr('r11', VT) + ['mr r3,r31', 'blr'])
    S.add(HCTOR, ['mr r31,r3'] + vptr('r11', HVT) + ['li r3,1056', f'bl 0x{ALLOC:08x}', f'bl 0x{CTOR:08x}', 'stw r3,1056(r31)', 'mr r3,r31', 'blr'])
    S.add(ALLOC, ['blr'])
    S.edge(HCTOR, HCTOR + 28 + 4 * 0, ALLOC)
    S.edge(HCTOR, HCTOR + 32, CTOR)
    S.add(SL0, ['mr r31,r3'] + CALL)
    S.add(SL1, ['blr'])
    S.add(LOCAL, [f'bl 0x{CTOR:08x}', 'mr r31,r3'] + CALL)
    S.edge(LOCAL, LOCAL, CTOR)
    S.add(HFWD, ['lwz r31,1056(r3)'] + CALL)
    S.add(MAKER, [f'bl 0x{CTOR:08x}', 'lis r11,-31998', 'stw r3,512(r11)', 'blr'])
    S.edge(MAKER, MAKER, CTOR)
    S.add(DCTOR, ['mr r31,r3', f'bl 0x{CTOR:08x}'] + vptr('r11', 0x82300300) + ['mr r3,r31', 'blr'])
    S.edge(DCTOR, DCTOR + 4, CTOR)
    S.add(H2FWD, ['lwz r31,1056(r3)'] + CALL)
    S.add(STORER, [f'bl 0x{CTOR:08x}', 'stw r3,1056(r4)', 'blr'])
    S.edge(STORER, STORER, CTOR)


def planted_range(tmp):
    S = Src(tmp)
    plant(S)
    con = sqlite3.connect(':memory:')
    con.execute('CREATE TABLE funcs(addr INTEGER PRIMARY KEY, name TEXT, file TEXT, line INTEGER, size INTEGER)')
    for f, d in S.funcs.items():
        con.execute('INSERT INTO funcs VALUES (?,?,?,?,?)', (f, d['name'], os.path.basename(d['path']), 1, 16))
    gen = tmp
    n, res, _ = qrange.scan(con, 0x82301000, 0x82302000, loads=1056, gen=gen)
    check('range --loads 1056: only the two holder forwarders load it', [r['addr'] for r in res] == [HFWD, H2FWD], f'{n} {[hex(r["addr"]) for r in res]}')
    n, res, _ = qrange.scan(con, 0x82301000, 0x82302000, stores=1056, gen=gen)
    check('range --stores 1056: the holder constructor and STORER', [r['addr'] for r in res] == [HCTOR, STORER], f'{[hex(r["addr"]) for r in res]}')
    n, res, _ = qrange.scan(con, 0x82300000, 0x82303000, calls=CTOR, gen=gen)
    check('range --calls CTOR: the holder ctor, the derived ctor, STORER, LOCAL and MAKER', sorted(r['addr'] for r in res) == sorted([HCTOR, DCTOR, STORER, LOCAL, MAKER]), f'{[hex(r["addr"]) for r in res]}')
    n, res, _ = qrange.scan(con, 0x82300000, 0x82303000, calls=CTOR, exclude=(0x82302000, 0x82303000), gen=gen)
    check('range --calls CTOR --exclude: LOCAL and MAKER are dropped', [r['addr'] for r in res] == [HCTOR, DCTOR, STORER], f'{[hex(r["addr"]) for r in res]}')
    n, res, _ = qrange.scan(con, 0x82300000, 0x82303000, calls=CTOR, stores=1056, gen=gen)
    check('range: two filters must both hold', [r['addr'] for r in res] == [HCTOR, STORER], f'{[hex(r["addr"]) for r in res]}')
    n, res, _ = qrange.scan(con, 0x82301000, 0x82301300, gen=gen)
    check('range LO HI: [LO, HI) by function start (no filter lists every function)', n == 3 and len(res) == 3, f'{n} {len(res)}')
    twin('range --loads 1056: the constructor\'s store counts as a load', HCTOR in [r['addr'] for r in qrange.scan(con, 0x82301000, 0x82302000, loads=1056, gen=gen)[1]])
    twin('range: HI is inclusive', n == 4)
    twin('range --loads 1060: finds the forwarder', HFWD in [r['addr'] for r in qrange.scan(con, 0x82301000, 0x82302000, loads=1060, gen=gen)[1]])


def real():
    try:
        import q as qmod
        import qdecomp
        con = qmod.connect(qmod.DB)
    except Exception as e:  # noqa: BLE001 - no q index on this machine: part B is skipped, said so
        print(f'SKIP B (no q index: {e})')
        return
    if not os.path.isdir(qdecomp.GEN):
        print('SKIP B (no generated/ tree)')
        return
    t0 = time.time()
    n, res, _ = qrange.scan(con, 0x82B55000, 0x82B56000, loads=1056)
    got = {r['addr'] for r in res}
    check(f'real range 0x82B55000..0x82B56000 --loads 1056 ({time.time() - t0:.1f} s): the slot 12 / 13 forwarders, the destructor, 34 of 54',
          {0x82B55B28, 0x82B55B50, 0x82B559B8} <= got and len(res) == 34 and n == 54, f'{n} {len(res)}')
    twin('real range: the frame base default stub sub_82B07FC0 loads +1056', 0x82B07FC0 in got)


def main():
    tmp = tempfile.mkdtemp(prefix='qrange_selftest_')
    try:
        planted_range(tmp)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    if '--no-real' not in sys.argv:
        real()
    print(f'qrange_selftest: {len(FAILS)} failed, {len(TWINS_MISSED)} twins not caught')
    return 1 if FAILS else (2 if TWINS_MISSED else 0)


if __name__ == '__main__':
    sys.exit(main())
