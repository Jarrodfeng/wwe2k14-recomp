r"""Self-test of tools/q/qlib.py: planted units for the `strings` and `range` rules (and their refusals), then the real index
(SKIPPED without one). py -I tools/q/qlib_selftest.py"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qlib  # noqa: E402

FAILS = []


def check(name, cond):
    print(('ok   ' if cond else 'FAIL ') + name)
    if not cond:
        FAILS.append(name)


def unit(texts=(), nstr=0, dbs=()):
    return {'texts': list(texts), 'nstr': nstr, 'dbs': list(dbs)}


def spans(n, step=0x100, base=0x82000000):
    return {u: (base + u * step, base + u * step + 0x80) for u in range(n)}


# --- the patterns
for t, lib in [('hkp3AxisSweep', 'Havok'), ('Compression\\Predictive\\hkaPredictiveBlockCompression.cpp', 'Havok'), ('hclClothState', 'Havok'),
               ('AK::BankManager', 'Wwise'), ('Lua\\source\\lapi.cpp', 'Lua'), ('luaO_nilobject', 'Lua'),
               ('C:\\devel\\projects\\bink\\src\\sdk\\decode\\binkread.c', 'Bink'), ('invalid block type', 'zlib'), ('R6002', 'CRT')]:
    check('pattern %s -> %s' % (t[:30], lib), qlib.libs_of(t) == {lib})
for t in ('hk', 'Akira', 'Break', 'SmartMenu', 'g_fHdLigLvl', '[%d] %d', 'Block (', '', None, 'x' * 700 + 'hkpWorld'):
    check('no library: %r' % (t if t is None or len(t) < 20 else t[:20]), qlib.libs_of(t) == set())

# --- strings rule
per = {0: unit([('rtti', 'hkpWorld')]),                                   # Havok by RTTI
       1: unit([('str', 'LuaAPI failure: %s')], nstr=1),                  # Lua by a string
       2: unit([('rtti', 'hkpWorld'), ('game', 'wrestler.getName')]),     # a Lua binding name: game code inside
       3: unit([('str', 'hkpWorld'), ('str', 'lua_pushnil')], nstr=2),    # two libraries: unsure
       4: unit([('rtti', 'hkpWorld'), ('rtti', 'CWrestler')]),            # a game class inside
       5: unit([('name', 'AK::BankManager')]),                            # a fn_string name
       6: unit([], nstr=3)}                                               # strings that match nothing
r = qlib.classify(per, spans(7))
check('strings: Havok by rtti', r.get(0, ('',))[0:2] == ('Havok', 'strings'))
check('strings: Lua by a string', r.get(1, ('',))[0:2] == ('Lua', 'strings'))
check('strings: a game name inside voids it', 2 not in r)
check('strings: two libraries is unsure', 3 not in r)
check('strings: a game RTTI class inside voids it', 4 not in r)
check('strings: Wwise by a fn_string name', r.get(5, ('',))[0:2] == ('Wwise', 'strings'))
check('strings: nothing matched', 6 not in r)

# --- range rule
H = ('rtti', 'hkpWorld')


def blocks(**mid):
    p = {0: unit([H]), 3: unit([H])}
    p.update(mid)
    return p


r = qlib.classify(blocks(), spans(4))
check('range: clean units between two Havok units', r.get(1, ('',))[0:2] == ('Havok', 'range') and r.get(2, ('',))[0:2] == ('Havok', 'range'))
check('range: the evidence says where', r[1][2] == 'between 0 and 3')
r = qlib.classify({0: unit([H]), 1: unit(nstr=1), 2: unit(), 3: unit([H])}, spans(4))
check('range: one string reference voids the whole block', 1 not in r and 2 not in r)
check('range: a game name voids the block', 2 not in qlib.classify({0: unit([H]), 1: unit([('name', 'CWrestler::Draw')]), 2: unit(), 3: unit([H])}, spans(4)))
check('range: a db name that is not the library voids it', 1 not in qlib.classify({0: unit([H]), 1: unit(dbs=['draw_wrestler']), 2: unit(), 3: unit([H])}, spans(4)))
check('range: a db name of the library does not', 1 in qlib.classify({0: unit([H]), 1: unit(dbs=['hkp_world_step']), 2: unit(), 3: unit([H])}, spans(4)))
check('range: a wide address span is refused', 1 not in qlib.classify(blocks(), spans(4, step=0x10000)))
check('range: two different libraries at the ends', 1 not in qlib.classify({0: unit([H]), 1: unit(), 2: unit([('str', 'lua_pushnil')], nstr=1)}, spans(3)))
check('range: no unit between is not a range', set(qlib.classify({0: unit([H]), 1: unit([H])}, spans(2))) == {0, 1})
check('range: another library between the two voids the span',
      1 not in qlib.classify({0: unit([H]), 1: unit(), 2: unit([('str', 'lua_pushnil')], nstr=1), 3: unit(), 4: unit([H])}, spans(5)) and
      3 not in qlib.classify({0: unit([H]), 1: unit(), 2: unit([('str', 'lua_pushnil')], nstr=1), 3: unit(), 4: unit([H])}, spans(5)))

# --- S111 LIBSLOT: a folded tiny slot (a body shared with the game's RTTI-less vtables) gives no RTTI evidence (qlib.folded_slots)
import sqlite3  # noqa: E402


def planted():
    """-> (ix, un, nm): unit 1 game widgets, an 8-byte getter that is slot 3 of a library RTTI vtable AND a word of a game vtable, plus a
    200-byte function with a string matching no library; unit 2 library, an 8-byte slot only in the RTTI vtable and a 100-byte slot
    also in a game vtable; unit 3 library, a 100-byte slot in the RTTI vtable and a game vtable (inheritance)"""
    ix, un, nm = sqlite3.connect(':memory:'), sqlite3.connect(':memory:'), sqlite3.connect(':memory:')
    ix.executescript('create table funcs(addr integer primary key, size integer); create table strrefs(func integer, site integer, addr integer);'
                     'create table strings(addr integer primary key, text text); create table ptrs(at integer, value integer, kind text);'
                     'create table rtti_class(td integer primary key, mangled text, name text);'
                     'create table rtti_vtable(vt integer primary key, col integer, td integer, nslots integer);')
    ix.executemany('insert into funcs values (?,?)', [(0x8293AD50, 8), (0x8293B000, 200), (0x83000000, 8), (0x83000100, 100), (0x83000200, 100)])
    ix.execute('insert into strings values (?,?)', (0x82060000, 'planted widget text'))
    ix.execute('insert into strrefs values (?,?,?)', (0x8293B000, 0x8293B010, 0x82060000))
    ix.execute('insert into rtti_class values (?,?,?)', (1, '', H[1]))
    ix.executemany('insert into rtti_vtable values (?,?,?,?)', [(0x82100000, 0, 1, 4), (0x82100100, 0, 1, 2)])
    ix.executemany('insert into ptrs values (?,?,?)', [(0x8210000C, 0x8293AD50, 'func'), (0x82048768, 0x8293AD50, 'func'),
                                                        (0x82100000, 0x83000000, 'func'), (0x82100004, 0x83000100, 'func'),
                                                        (0x82050000, 0x83000100, 'func'), (0x82100100, 0x83000200, 'func'),
                                                        (0x82050010, 0x83000200, 'func')])
    un.executescript('create table units(func integer, unit_id integer); create table unit(unit_id integer, lo integer, hi integer);')
    un.executemany('insert into units values (?,?)', [(0x8293AD50, 1), (0x8293B000, 1), (0x83000000, 2), (0x83000100, 2), (0x83000200, 3)])
    un.executemany('insert into unit values (?,?,?)', [(1, 0x8293AD50, 0x8293B0C8), (2, 0x83000000, 0x83000164), (3, 0x83000200, 0x83000264)])
    nm.execute('create table names(func integer, name text, source text)')
    return ix, un, nm


pix, pun, pnm = planted()
check('folded: only the 8-byte slot a game vtable shares is folded', qlib.folded_slots(pix) == {0x8293AD50})
r = qlib.classify(*qlib.gather(pix, pun, pnm, {}))
check('folded twin: a game unit is not library by its shared tiny slot (the old rule said Havok)', 1 not in r)
check('folded twin: a tiny slot only in library vtables is still library', r.get(2, ('',))[0:2] == ('Havok', 'strings'))
check('folded twin: a longer slot shared with a game vtable (inheritance) is still library', r.get(3, ('',))[0:2] == ('Havok', 'strings'))

# --- S111 QMISS7: a layer-window thunk out of the layer is not labelled as a D3D function (the same judgement as q gapsort, qgapsort.non_layer_targets)
import sqlite3  # noqa: E402
import subprocess  # noqa: E402
db = sqlite3.connect(':memory:')
db.executescript('create table funcs(addr integer primary key, size integer); create table edges(src integer, dst integer, kind text);')
db.executemany('insert into funcs values (?,?)', [(0x82CEBA60, 12), (0x82CA87B8, 4), (0x82CE0000, 64)])
db.executemany('insert into edges values (?,?,?)', [(0x82CEBA60, 0x82C79530, 'tail'), (0x82CA87B8, 0x82CA76F8, 'tail'), (0x82CE0000, 0x82C79530, 'tail')])
check('thunk: a 12-byte tail call out of the layer is named', (qlib.thunk_out_of_layer(0x82CEBA60, db) or '').startswith('thunk out of the layer to sub_82C79530'))
check('thunk twin: a thunk INTO the layer is still D3D', qlib.thunk_out_of_layer(0x82CA87B8, db) is None)
check('thunk twin: a 64-byte function is not a thunk', qlib.thunk_out_of_layer(0x82CE0000, db) is None)
check('thunk twin: an address outside the layer window is never asked', qlib.thunk_out_of_layer(0x82300000, db) is None)
if os.path.exists(qlib.qnames.INDEX_DB):
    p = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'q.py'), 'lib', '82CEBA60'], capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=600)
    check('real: q lib 82CEBA60 says thunk, not "image (span, low)"', 'thunk out of the layer to sub_82C79530' in p.stdout and 'image (span, low)' not in p.stdout)

# --- the real index
if os.path.exists(qlib.qnames.INDEX_DB) and os.path.exists(qlib.qunits.UNITS_DB) and os.path.exists(qlib.qnames.NAMES_DB):
    tmp = os.path.join(tempfile.mkdtemp(), 'lib.s1.db')
    qlib.build(tmp)
    con = qlib.open_lib(tmp)
    for u, lib in ((34859, 'Bink'), (17772, 'Wwise'), (15064, 'Lua'), (20906, 'Havok'), (22569, 'Havok')):
        r = qlib.lookup(u, con)
        check('real unit %d is %s' % (u, lib), bool(r) and r[0] == lib)
    for u in (1784, 5600, 4638, 14500, 9671, 10554, 100):
        check('real unit %d is NOT library' % u, qlib.lookup(u, con) is None)
    con.close()
else:
    print('SKIPPED real-index part (no index)')
print('FAILED: %s' % ', '.join(FAILS) if FAILS else 'all passed')
sys.exit(1 if FAILS else 0)
