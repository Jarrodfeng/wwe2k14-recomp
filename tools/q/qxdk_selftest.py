r"""Self-test of tools/q/qxdk.py (S111 XDKLIB): planted functions for every rule and the planted twin of the fault that started the lane
(xcompress / disc cache code inside the old D3D address range), then the real index (SKIPPED without one).
py -I tools/q/qxdk_selftest.py"""
import collections
import hashlib
import os
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qxdk  # noqa: E402

FAILS = []


def check(name, cond):
    print(('ok   ' if cond else 'FAIL ') + name)
    if not cond:
        FAILS.append(name)


def run(funcs, edges=(), texts=None, pm4=None, dbn=None, lo=0x82CA0000, hi=0x82D00000, allocs=None):
    callers, callees = collections.defaultdict(set), collections.defaultdict(set)
    for s, d in edges:
        callers[d].add(s)
        callees[s].add(d)
    return qxdk.classify(funcs, callers, callees, texts or {}, pm4 or {}, dbn or {}, lo, hi, allocs=allocs or {})


# --- the planted twin: an LZX block and the disc cache sit between D3D anchors' address range (the old range gate called all of it D3D)
A1, A2, HELP, FILL, PM = 0x82CB0000, 0x82CB0400, 0x82CB2000, 0x82CB0200, 0x82CB1000
FAR = 0x82CC4000                     # called by A1 alone but 0x14000 away: a public function another library calls, not a static helper
X1, X2, XM = 0x82CA1000, 0x82CA1800, 0x82CA1400
F1, F2, FM = 0x82CA3000, 0x82CA3400, 0x82CA3200
CRT, GAME_CALLER, GN, UNK, OUT = 0x82CA5000, 0x82100000, 0x82CA6000, 0x82CA7000, 0x82CE0000
funcs = {a: 0x80 for a in (A1, A2, HELP, FILL, PM, X1, X2, XM, F1, F2, FM, CRT, GN, UNK, OUT, GAME_CALLER, FAR)}
dbn = {A1: ('d3d_set_indices', 'high'), A2: ('d3d_clear', 'medium'), GN: ('wrestler_ai_update', 'medium'),
       OUT: ('d3d_present', 'high')}
texts = {X1: ['XctdDecompression'], X2: ['XctdDecompression'], F1: ['cache:\\$cache$'], F2: ['DvdCache'],
         UNK: ['D3D: bad thing', 'incorrect data check']}                  # two libraries: no label
pm4 = {PM: {0xC0022100}}
edges = [(A1, HELP), (A1, CRT), (GAME_CALLER, CRT), (A1, A2), (A1, FAR)]
new = run(funcs, edges, texts, pm4, dbn)
check('db name d3d_* -> d3d', new[A1][:2] == ('d3d', 'db') and new[A2][0] == 'd3d')
check('pm4 header -> d3d (rule pm4)', new[PM][:2] == ('d3d', 'pm4'))
check('a helper called only by d3d -> d3d (rule only)', new[HELP][:2] == ('d3d', 'only'))
check('a function between two d3d anchors -> d3d (rule span)', new[FILL][:2] == ('d3d', 'span'))
check('TWIN: a function only d3d calls, but far from it (> ONLY_NEAR), is not "only" d3d', new[FAR][1] != 'only' and new[FAR][0] != 'd3d')
check('strings name xcompress; the function between them is xcomp', new[X1][0] == 'xcomp' and new[XM][:2] == ('xcomp', 'span'))
check('disc cache strings -> file; between them file', new[F1][0] == 'file' and new[FM][:2] == ('file', 'span'))
check('TWIN: the xcomp / file blocks are NOT d3d', all(new[a][0] != 'd3d' for a in (X1, X2, XM, F1, F2, FM)))
old_gate = [a for a in funcs if 0x82CA0000 <= a < 0x82D00000]                 # the old range form
check('TWIN fails the old range gate (it takes every one of them)', all(a in old_gate for a in (X1, X2, XM, F1, F2, FM)))
check('a callee shared with a caller outside the library is not "only": xapi (rule shared)', new[CRT][:2] == ('xapi', 'shared'))
check('a game-named function with no library evidence -> game', new[GN][0] == 'game')
check('two libraries in one function\'s strings: no label from strings', new[UNK][1] != 'str')
check('a function outside the region has no row', GAME_CALLER not in new)
check('a function past the region end has no row', run(funcs, edges, texts, pm4, dbn, 0x82CA0000, 0x82CC0000).get(OUT) is None)
low = run({A1: 0x80, A2: 0x80, HELP: 0x80}, [], {}, {}, {A1: ('d3d_x', 'low'), A2: ('d3d_y', 'high')})
check('a low db name is only "dblow", conf low', low[A1][:3] == ('d3d', 'dblow', 'low') and low[A2][1] == 'db')

# --- pm4 constants: command-buffer headers yes, float constants no
check('is_pm4: DRAW_INDX header', qxdk.is_pm4(0xC0022200 - 0x100))
check('is_pm4: -2.0f is not a header', not qxdk.is_pm4(0xC0000000) and not qxdk.is_pm4(0xC0010000))

# --- names and strings
for n, lib in (('d3d_flush_dirty_state', 'd3d'), ('device_set_bit3_of_10556_mark_dirty', 'd3d'), ('lzx_read_aligned_offset_tree', 'xcomp'),
               ('xg_untile_to_buffer', 'xg'), ('frexp', 'xapi'), ('crt_strchr', 'xapi'), ('wrestler_ai_update', None), ('model_submit', None)):
    check('name %s -> %s' % (n, lib), qxdk.name_lib(n) == lib)
check('string: libpng message', dict(qxdk.str_libs(['Not a PNG file'])) == {'image': 1})
check('string: two libraries counted apart', set(qxdk.str_libs(['D3D x', 'Not a PNG file'])) == {'d3d', 'image'})

# --- the gate form: lib:d3d,xg
check('take_libs: lib:d3d,xg then an address', qxdk.take_libs(['lib:d3d', 'xg', '82CA0000-82D00000']) == (['d3d', 'xg'], ['82CA0000-82D00000']))
check('take_libs: no lib: word leaves the words alone', qxdk.take_libs(['82CA0000', 'xg']) == ([], ['82CA0000', 'xg']))
try:
    qxdk.take_libs(['lib:d3dd'])
    check('take_libs: an unknown library is refused', False)
except qxdk.XdkError:
    check('take_libs: an unknown library is refused', True)
check('XdkError is a ValueError (q read pick / q rjoin report it as usage)', issubclass(qxdk.XdkError, ValueError))

# --- alloc (S111 XDKLIB review): the allocator id a function passes to XMemAlloc / XMemFree names its library; the twin is the old
# labeller, where a block anchored by nothing but two low db names (the xg block) and a D3DX helper named byteswap_copy_* came out xg
G1, G2, GMID, TWO, BSW = 0x82CC0000, 0x82CC0800, 0x82CC0400, 0x82CC1000, 0x82CC1800
al = run({a: 0x80 for a in (G1, G2, GMID, TWO, BSW)}, [], {}, {}, {BSW: ('byteswap_copy_eight_u32_r4_to_r3', 'high')},
         allocs={G1: {0x24870000}, G2: {0x24870000}, TWO: {0x24800000, 0x24870000}})
check('alloc: id 0x87 (XGRAPHICS) -> xg, rule alloc, conf high', al[G1][:3] == ('xg', 'alloc', 'high') and al[G2][:2] == ('xg', 'alloc'))
check('alloc: a function between two xg alloc anchors -> xg (span)', al[GMID][:2] == ('xg', 'span'))
DX = 0x82CC1000                      # a D3DX function (alloc id 0x81) that is GMID's only caller: span runs before only, GMID stays xg
al2 = run({a: 0x80 for a in (G1, G2, GMID, DX)}, [(DX, GMID)], allocs={G1: {0x24870000}, G2: {0x24870000}, DX: {0x24810000}})
check('TWIN: an XG function D3DX alone calls, between two XG anchors, is xg (span first), not image (only)', al2[GMID][:2] == ('xg', 'span'))
check('alloc: two allocator ids in one function: no label from alloc', al[TWO][1] != 'alloc')
check('alloc: 0x83 (XAPI, shared by xcomp and xapi) names no library', qxdk.alloc_lib({0x24830000}) is None)
check('alloc: 0x80 D3D, 0x81 D3DX (image), 0x97 XAUDIO2', [qxdk.alloc_lib({w}) for w in (0x64800000, 0x24810000, 0x24970000)] == ['d3d', 'image', 'xaudio'])
check('TWIN: byteswap_copy_* is no XG name (it sat among D3DX allocations)', qxdk.name_lib('byteswap_copy_eight_u32_r4_to_r3') is None
      and al[BSW][0] != 'xg')

# --- the gate form drops the rows a rule set: lib:d3d,xg,-span
mem = sqlite3.connect(':memory:')
mem.execute('create table xdk_fn(func integer primary key, lib text, rule text, conf text, evidence text, size integer)')
mem.executemany('insert into xdk_fn values (?,?,?,?,?,?)', [(1, 'd3d', 'db', 'high', '', 4), (2, 'd3d', 'span', 'low', '', 4),
                                                            (3, 'xg', 'only', 'medium', '', 4), (4, 'image', 'alloc', 'high', '', 4)])
check('gate: lib:d3d,xg = every d3d / xg row', qxdk.functions_labelled('lib:d3d,xg', mem) == [1, 2, 3])
check('gate: lib:d3d,xg,-span drops the span rows only', qxdk.functions_labelled('lib:d3d,xg,-span', mem) == [1, 3])
check('gate: -span,-only together', qxdk.functions_labelled(['d3d', 'xg', '-span', '-only'], mem) == [1])
check('take_libs: lib:d3d xg -span then an address', qxdk.take_libs(['lib:d3d', 'xg', '-span', '82CA0000']) == (['d3d', 'xg', '-span'], ['82CA0000']))
try:
    qxdk.parse_labels('d3d,-spam')
    check('gate: an unknown rule after - is refused', False)
except qxdk.XdkError:
    check('gate: an unknown rule after - is refused', True)
try:
    qxdk.functions_labelled('-span', mem)
    check('gate: a rule exclusion alone (no library) is refused', False)
except qxdk.XdkError:
    check('gate: a rule exclusion alone (no library) is refused', True)

# --- the cache stamp carries this labeller's code (the twin: a db built by an older rule set was served as current)
with open(qxdk.__file__, 'rb') as fh:
    sha = hashlib.sha1(fh.read()).hexdigest()[:12]
check('stamp: carries the code hash of qxdk.py', qxdk.code_stamp() == sha and ('code ' + sha) in qxdk.stamp())

# --- review (S115 TRIAGE): xdk.s1.db is shared by every checkout (qnames.IDX = the main checkout's index). Its stamp keyed db\*.json by mtime and
# read the RUNNING tree's db\: a worktree (other mtimes) or a tools copy with no db\ rebuilt MAIN's xdk.s1.db from its own (or no) db names.
import tempfile  # noqa: E402
import qnames  # noqa: E402
with tempfile.TemporaryDirectory() as td:
    dd = os.path.join(td, 'db')
    os.makedirs(dd)
    with open(os.path.join(dd, 'a.json'), 'wb') as fh:
        fh.write(b'[{"address": "0x82CA0000", "name": "x", "confidence": "high"}]\r\n')
    s1 = qxdk.stamp(dd)
    os.utime(os.path.join(dd, 'a.json'), (1, 1))
    with open(os.path.join(dd, 'a.json'), 'rb') as fh:
        crlf = fh.read()
    s2 = qxdk.stamp(dd)
    with open(os.path.join(dd, 'a.json'), 'wb') as fh:
        fh.write(crlf.replace(b'\r\n', b'\n'))
    s3 = qxdk.stamp(dd)
    check('stamp (review): the db part is the CONTENT of db\\*.json, not mtimes or line endings (a worktree checks the same files out)', s1 == s2 == s3)
    saved = qxdk.SRC
    qxdk.SRC = td + '_none'          # a tree with no db\ folder
    try:
        check('stamp (review): a tree with no db\\ keys the main checkout\'s db\\ (it never rebuilds the shared xdk.s1.db from no names)',
              qxdk.db_dir() == os.path.join(qnames.MAIN, 'db') and qxdk.stamp() == qxdk.stamp(os.path.join(qnames.MAIN, 'db')))
    finally:
        qxdk.SRC = saved

# --- the real index
try:
    con = qxdk.open_xdk()
except Exception as e:      # no index in this checkout
    print('SKIPPED real index: %s' % e)
    con = None
if con is not None:
    d3d = qxdk.functions_labelled('lib:d3d', con)
    check('real: the flush function is d3d', 0x82CAE7D0 in d3d)
    check('real: the disc cache layer function is not d3d', 0x82C94F80 not in d3d and qxdk.lookup(0x82C94F80, con)[0] == 'file')
    check('real: the pixel converters are not d3d', 0x82D12DE8 not in d3d and qxdk.lookup(0x82D12DE8, con)[0] != 'd3d')
    check('real: the xg_ named functions are xg', all(qxdk.lookup(a, con)[0] == 'xg' for a in (0x82CFA318, 0x82CFD8F0)))
    meta = dict(con.execute('select key,value from meta'))
    if meta.get('alloc', '').startswith('ok'):
        for a, lib in ((0x82CFD8F0, 'xg'), (0x82CA8570, 'd3d'), (0x82CCB5F0, 'image'), (0x82D1D9C8, 'xaudio')):     # the file layer's r4 is a loaded word, no constant
            check('real: %08X allocates as %s (rule alloc)' % (a, lib), tuple(qxdk.lookup(a, con)[:2]) == (lib, 'alloc'))
        check('real: the D3DX byteswap helper is not xg', qxdk.lookup(0x82CD0938, con)[0] != 'xg')
    else:
        print('SKIPPED real alloc rows: %s' % meta.get('alloc'))
print('FAILED: %d' % len(FAILS) if FAILS else 'all ok')
sys.exit(1 if FAILS else 0)
