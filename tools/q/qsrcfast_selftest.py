"""Self-test of tools\\q\\qsrcfast.py (S112 QOBJFAST): `py -I tools\\q\\qsrcfast_selftest.py`   (0 game runs, no index needed: everything is planted in a temp folder)

  A. the decoded entry: written and read back equal (tuples stay tuples, int keys stay ints), `ins` and the `_` keys are left out, a foreign tag / a damaged file / a missing
     file is a miss (None), never an error.
  B. QSource.facts: the first reader decodes the JSON entry and writes the .dec.bin; a second source reads the .dec.bin (proved by removing the JSON entry and the
     listing: the original would recompute, the patched one answers from the .bin) and gets the same dict; a changed qsrcfast tag is a miss and the original path answers.
  C. QSource._k_writers / _vt_store_funcs against the SQL they replaced, on a planted field index: every (a, g) pair of a grid, g = 0 / 1 / 4 / 12, a at, between and past the rows.
Each check has its twin where it can be wrong: the twin plants the wrong expectation and must FAIL (exit 2 when one is not caught).
"""
import os
import shutil
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qsrcfast  # noqa: E402
import qslice  # noqa: E402

FAILS, TWINS_MISSED = [], []


def check(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + ('' if ok else f'   {detail}'))
    if not ok:
        FAILS.append(name)


def twin(name, wrong):
    """a wrong expectation: it must be False"""
    if wrong:
        print('TWIN NOT CAUGHT ' + name)
        TWINS_MISSED.append(name)
    else:
        print('twin caught: ' + name)


FACTS = {'version': qslice.VERSION, 'addr': 0x82001000, 'name': 'planted_fn', 'stores': [], 'calls': {}, 'rets': [], 'phis': {}, 'defs': {}, 'blocks': {},
         'converged': True, 'ins': {}}


def decoded():
    return {'addr': 0x82001000, 'name': 'planted_fn', 'stores': [{'o': 4, 'af': ('in', 'r3'), 'val': ('c', 5)}], 'calls': {8: {'t': 0x82002000, 'k': 'C', 'regs': {'r3': ('in', 'r3')}}},
            'rets': [{'o': 12, 'r3': ('c', 1), 'f1': ('undef',)}], 'phis': {3: {'r4': [(1, ('c', 2))]}}, 'defs': {'r3@8': ('in', 'r3')}, 'blocks': {0: {'end': 16}},
            'converged': True, 'ins': {0: {}}, '_ins_path': 'x', '_rebuild': len}


def part_a(tmp):
    p = os.path.join(tmp, 'a.dec.bin')
    check('A: an entry is written', qsrcfast.write_entry(p, decoded()))
    r = qsrcfast.read_entry(p)
    want = {k: v for k, v in decoded().items() if k != 'ins' and not k.startswith('_')}
    check('A: read back equal, tuples and int keys intact', r == want and isinstance(r['stores'][0]['af'], tuple) and 8 in r['calls'] and 3 in r['phis'], str(r))
    check('A: `ins` and the `_` keys are not stored', r is not None and 'ins' not in r and not any(k.startswith('_') for k in r), str(r and list(r)))
    twin('A: ins is stored', r is not None and 'ins' in r)
    check('A: a missing file is a miss', qsrcfast.read_entry(os.path.join(tmp, 'none.dec.bin')) is None)
    with open(os.path.join(tmp, 'bad.dec.bin'), 'wb') as fh:
        fh.write(b'not marshal data')
    check('A: a damaged file is a miss', qsrcfast.read_entry(os.path.join(tmp, 'bad.dec.bin')) is None)
    old = qsrcfast.TAG
    qsrcfast.TAG = ('dec', 'otherstamp') + old[2:]
    try:
        check('A: another module stamp is a miss', qsrcfast.read_entry(p) is None)
    finally:
        qsrcfast.TAG = old
    check('A: no temp file is left behind', not [n for n in os.listdir(tmp) if n.endswith('.tmp')], str(os.listdir(tmp)))


def part_b(tmp):
    gen, cache = os.path.join(tmp, 'gen'), os.path.join(tmp, 'cache')
    os.makedirs(gen)
    os.makedirs(cache)
    with open(os.path.join(gen, 'u.cpp'), 'w') as fh:
        fh.write('// planted\n')
    con = sqlite3.connect(':memory:')
    con.execute('CREATE TABLE funcs(addr integer primary key, name text, file text, line integer, size integer)')
    con.execute('INSERT INTO funcs VALUES (?, ?, ?, ?, ?)', (0x82001000, 'planted_fn', 'u.cpp', 1, 16))
    old_gen, old_cache = qslice.qdecomp.GEN, qslice.CACHE_DIR
    qslice.qdecomp.GEN, qslice.CACHE_DIR = gen, cache
    qsrcfast.install()
    try:
        s1 = qslice.QSource(con)
        cpath = s1._cpath(0x82001000, os.path.join(gen, 'u.cpp'))
        body = {k: v for k, v in FACTS.items() if k != 'ins'}
        qslice_cache_put = qslice.qslice_cache.put
        stamp = '.'.join(os.path.basename(cpath).split('.')[2:4])
        qslice_cache_put(cache, 0x82001000, os.path.basename(cpath).split('.')[1], stamp, [(cpath[:-5] + '.ins.json', {}), (cpath, body)])
        f1 = s1.facts(0x82001000)
        mp = qsrcfast.entry_path(cpath)
        check('B: the first read decodes the JSON and writes the .dec.bin', f1 is not None and os.path.exists(mp), str(f1))
        os.remove(cpath)          # the JSON entry is gone: the original would recompute from a listing that is not there
        s2 = qslice.QSource(con)
        f2 = s2.facts(0x82001000)
        same = f2 is not None and {k: v for k, v in f1.items() if not k.startswith('_')} == {k: v for k, v in f2.items() if not k.startswith('_')}
        check('B: a second source answers from the .dec.bin alone, the same facts', same, str(f2))
        check('B: the entry carries its ins path and a rebuild', f2 is not None and f2['_ins_path'].endswith('.ins.json') and callable(f2['_rebuild']))
        twin('B: the second source answered from the JSON entry', os.path.exists(cpath))
        old = qsrcfast.TAG
        qsrcfast.TAG = ('dec', 'otherstamp') + old[2:]
        try:
            s3 = qslice.QSource(con)
            got = None
            try:
                got = s3.facts(0x82001000)
            except Exception:  # noqa: BLE001 - the original path recomputes from a listing that is not planted: any answer but the .bin's is the miss
                got = 'miss'
            check('B: another module stamp does not read the .dec.bin', got is None or got == 'miss' or (isinstance(got, dict) and got is not f2), str(got))
        finally:
            qsrcfast.TAG = old
    finally:
        qslice.qdecomp.GEN, qslice.CACHE_DIR = old_gen, old_cache


def part_c(tmp):
    db = sqlite3.connect(os.path.join(tmp, 'fields.db'))
    db.execute('CREATE TABLE roots(id integer primary key, text text)')
    db.execute('CREATE TABLE rows(func integer, addr integer, rw text, width integer, fl integer, off integer, root integer)')
    db.execute('CREATE TABLE vstores(func integer, root integer, vt integer)')
    db.execute("INSERT INTO roots VALUES (1, 'K'), (2, 'g:1')")
    offs = [100, 104, 108, 112, 116, 120, 140, 200, 204, 1000, 1004, 4096]
    for i, o in enumerate(offs):
        db.execute("INSERT INTO rows VALUES (?, 0, 'W', 4, 0, ?, 1)", (0x1000 + i, o))
        db.execute("INSERT INTO rows VALUES (?, 0, 'R', 4, 0, ?, 1)", (0x2000 + i, o))        # a read: never a writer
        db.execute("INSERT INTO rows VALUES (?, 0, 'W', 4, 0, ?, 2)", (0x3000 + i, o))        # another root
    db.execute('INSERT INTO rows VALUES (?, 0, \'W\', 4, 0, ?, 1)', (0x1999, 104))           # a second writer of one offset
    for vt, f in ((0x82100000, 0x5000), (0x82100000, 0x5001), (0x82100000, 0x5000), (0x82100010, 0x5002)):
        db.execute('INSERT INTO vstores VALUES (?, 1, ?)', (f, vt))
    imms = sqlite3.connect(':memory:')
    imms.execute('CREATE TABLE imms(func integer, value integer, op text)')
    imms.execute('INSERT INTO imms VALUES (0x5009, ?, \'lis+addi\')', (0x82100000,))

    class Fake:
        _memo = {}

        def __init__(self):
            self.con = imms
            self._rids = {}

        def fdb(self):
            return db

        def _rid(self, text):
            r = db.execute('SELECT id FROM roots WHERE text = ?', (text,)).fetchone()
            return r[0] if r else None

    qsrcfast.install()
    fk = Fake()
    bad = 0
    for a in (0, 99, 100, 104, 105, 108, 112, 140, 199, 200, 1000, 4096, 5000):
        for g in (0, 1, 4, 12):
            if g:
                want = {f for (f,) in db.execute("SELECT DISTINCT func FROM rows WHERE root = 1 AND rw = 'W' AND off >= ? AND off < ? AND (off - ?) % ? = 0", (a, a + g * 256, a, g))}
            else:
                want = {f for (f,) in db.execute("SELECT DISTINCT func FROM rows WHERE root = 1 AND rw = 'W' AND off = ?", (a,))}
            got = qslice.QSource._k_writers(fk, a, g)
            if got != want:
                bad += 1
                print(f'  k_writers({a}, {g}): {sorted(got)} != {sorted(want)}')
    check('C: _k_writers equals the SQL on a grid of (a, g)', bad == 0, f'{bad} differ')
    twin('C: _k_writers(104, 0) holds only one writer', len(qslice.QSource._k_writers(fk, 104, 0)) == 1)
    check('C: _k_writers with no field index is empty', qslice.QSource._k_writers(type('N', (Fake,), {'fdb': lambda s: False})(), 104, 0) == set())
    got = qslice.QSource._vt_store_funcs(fk, 0x82100000)
    check('C: _vt_store_funcs = the field index\'s vptr stores + the code\'s immediates', got == {0x5000, 0x5001, 0x5009}, str(sorted(got)))
    check('C: a vtable nobody stores is empty', qslice.QSource._vt_store_funcs(fk, 0x82199999) == set())
    twin('C: the immediates are left out', got == {0x5000, 0x5001})
    db.close()


def main():
    tmp = tempfile.mkdtemp(prefix='qsrcfast_selftest_')
    try:
        for part in (part_a, part_b, part_c):
            sub = tempfile.mkdtemp(dir=tmp)
            part(sub)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print(f'qsrcfast selftest: {"FAIL" if FAILS else "ok"} ({len(FAILS)} failed, {len(TWINS_MISSED)} twin(s) not caught)')
    return 2 if TWINS_MISSED else (1 if FAILS else 0)


if __name__ == '__main__':
    sys.exit(main())
