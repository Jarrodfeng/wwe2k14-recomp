r"""qcomputed (S111 QMISS7): the COMPUTED-ADDRESS index. The game reaches a table as `lis` base + constant adds + index * stride (`mulli`, `rlwinm` shift, `add`
of the index to itself). The `lis+addi` row names only the function that forms the base; the ACCESS (`lwzx` / `stwx` at base + stride * index, or a field
`lwz d(rX)` of such a record) is in no row, so neither is any address past the base (`q addr 0x83945700`, a field of the menu button table 0x839456F0 that
`sub_82C49120` writes: no plain use). This module scans the generated listing once and keeps, per memory access / `addi` whose address is
CONST + stride * index (CONST in the image's pages 0x82000000..0x83FFFFFF: data, and the switch tables inside code), one row per index term:  function, site,
op, c (the constant part INCLUDING the displacement), disp, stride, the index register (+ what it was loaded from), all terms.

    py tools/q/q.py imm 0x839456F0      the plain uses, then `computed address, constant part == ...`: the sites whose constant part is that address
    py tools/q/q.py addr 0x83945700     an address INSIDE a table: the stride rows whose constant part lies less than one record below it (group "record"), the
                                        rows k whole strides below it ("element"), the rows up to 1 KB above it ("within"); an address inside a game function gets
                                        only the exact group, an RTTI vtable's window ends at its last slot (scope())
    py -I tools/q/qcomputed.py build | info | rows ADDR

The flow is one forward pass per function (a register is a linear form: constant + sum of coeff * opaque term; `lis`, `li`, `addi`, `ori` on a pure constant, `mr`,
`add`, `subf`, `mulli`, `mullw` by a constant, `rlwinm sh,0,31-sh` = shift; `mr` / `extsw` / `clrldi` (to 32 bits) pass the value on, `clrlwi` / `extsh` / `extsb`
pass an index on and compute a constant (narrow()); a load from a constant address makes the loaded word a term `[0xADDR]`; every linking branch (`bl`, `bctrl`,
`blrl`, a conditional `b..l`) kills r0 / r3..r12 except a `bl` to a save / restore helper). Paths meet at labels (a register survives a join only when every incoming
path agrees); a label a BACKWARD branch reaches keeps only the registers its loop never writes, the loop being every instruction after the head that reaches
one of its back branches without passing the head (an out-of-line block that jumps back into the body is in it, an enclosing loop's code is not; a jump from
before the head into the loop, as into a rotated loop's test, meets the head's state; loop_body()). What it does not see: an
index kept in a vector / float register, a stride built by a loop (`add` in a loop), a table address passed through a call (the callee sees `in` r3), `sld` / `srw`
scaled indices. A missing row is therefore never "no table use". Built into
out\harness\index\computed.s<VERSION>.db (game-derived, gitignored; WWE_QCOMPUTED_DB=FILE = another file); a missing / stale one (listing fingerprint, version) is
rebuilt by the next lookup, one process at a time (`<db>.lock`, build_fields.acquire_lock: the others wait for it and use its file).
"""
import glob
import json
import os
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qx7  # noqa: E402

VERSION = 2      # 2: linking branches kill the volatiles, narrow(), loop_body()
M32 = 0xFFFFFFFF
LO, HI = 0x82000000, 0x84000000          # the data pages: a constant part in here is a game address
LOADS = {'lbz', 'lhz', 'lha', 'lwz', 'ld', 'lfs', 'lfd', 'lwa'}
STORES = {'stb', 'sth', 'stw', 'std', 'stfs', 'stfd'}
IDX_LOADS = {'lbzx', 'lhzx', 'lhax', 'lwzx', 'ldx', 'lfsx', 'lfdx', 'lwax', 'lvx', 'lvlx', 'lvrx', 'lvewx'}
IDX_STORES = {'stbx', 'sthx', 'stwx', 'stdx', 'stfsx', 'stfdx', 'stvx', 'stvewx'}
PASS = {'extsb', 'extsh', 'extsw', 'clrlwi', 'clrldi', 'mr'}      # the value goes on (a narrowed index is still the index)
UPD = {m + 'u' for m in LOADS | STORES}                            # `ldu rD,d(rA)`: the access at rA + d, then rA = rA + d
UPDX = {m[:-1] + 'ux' for m in IDX_LOADS | IDX_STORES}             # `lwzux rD,rA,rB`: the access at rA + rB, then rA = rA + rB
MEM = re.compile(r'^(-?\d+|0x[0-9a-fA-F]+)\((r\d+)\)$')
REG = re.compile(r'^r\d+$')


def db_name():
    return 'computed.s%d.db' % VERSION


def db_path():
    return os.environ.get('WWE_QCOMPUTED_DB') or os.path.join(qx7.IDX, db_name())


# ------------------------------------------------------------------ the linear forms
# a value = (const, terms): terms = tuple of (atom, coeff) sorted; an atom = (reg, def site or tag, text)
def lin_atom(reg, tag, text=''):
    return (0, (((reg, tag, text), 1),))


def lin_add(a, b, sign=1):
    t = dict(a[1])
    for k, c in b[1]:
        t[k] = t.get(k, 0) + sign * c
        if t[k] == 0:
            del t[k]
    return ((a[0] + sign * b[0]) & M32, tuple(sorted(t.items(), key=lambda kv: repr(kv[0]))))


def lin_scale(a, k):
    k &= M32
    if k >= 1 << 31:
        k -= 1 << 32
    if k == 0:
        return (0, ())
    return ((a[0] * k) & M32, tuple((x, c * k) for x, c in a[1]))


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def imm(s):
    try:
        return int(s, 0)
    except (ValueError, TypeError):
        return None


class St:
    """registers at one point: d = explicit values, tag = the opaque-term tag a register nobody wrote carries ('in' at entry, 'jADDR' after a join)"""
    __slots__ = ('d', 'tag')

    def __init__(self, d=None, tag='in'):
        self.d = d if d is not None else {}
        self.tag = tag

    def get(self, r):
        v = self.d.get(r)
        return v if v is not None else lin_atom(r, self.tag, 'arg ' + r if self.tag == 'in' else '')

    def copy(self):
        return St(dict(self.d), self.tag)


def meet(states, label):
    states = [s for s in states if s is not None]
    if len(states) == 1:
        return states[0].copy()
    tag = 'j%X' % label
    out = St({}, tag)
    for r in set().union(*[set(s.d) for s in states]):
        vals = [s.get(r) for s in states]
        if all(v == vals[0] for v in vals):
            out.d[r] = vals[0]
    return out


def is_call(mn):
    """a branch that links (bl, bctrl, blrl, bcctrl, a conditional bnel ...): the callee may change every volatile register"""
    return mn[0] == 'b' and mn.endswith('l')


def narrow(mn, p, x):
    """the value of a PASS instruction on the linear form x, or None (opaque). mr / extsw / clrldi to 32 bits or more keep the 32-bit value; clrlwi n /
    clrldi past 32 / extsb / extsh change it: a pure constant is computed, a pure index (no constant part) is still that index, anything else is opaque"""
    n = imm(p[2]) if len(p) > 2 else None
    if mn in ('mr', 'extsw') or (mn == 'clrldi' and n is not None and n <= 32):
        return x
    if mn == 'clrlwi' and n is not None:
        bits, signed = 32 - n, False
    elif mn == 'clrldi' and n is not None:
        bits, signed = 64 - n, False
    elif mn in ('extsb', 'extsh'):
        bits, signed = (8 if mn == 'extsb' else 16), True
    else:
        return None
    if not x[1]:
        v = x[0] & ((1 << bits) - 1)
        if signed and v & (1 << (bits - 1)):
            v -= 1 << bits
        return (v & M32, ())
    return x if x[0] == 0 else None


def _walk(start, edges, stop):
    seen = {stop}
    stack = list(start)
    while stack:
        n = stack.pop()
        if n in seen:
            continue
        seen.add(n)
        stack.extend(edges[n])
    return seen


def loop_body(h, srcs, preds):
    """-> the instructions whose writes the head of the loop at instruction index h (back branches at srcs) must forget. The forward pass has already
    made a state for every instruction before the head that holds for every way the code reaches it (induction: each earlier loop head applied this
    rule). A path to a back branch that does not pass the head again either starts at the head or last comes from an instruction before the head; from
    there on it runs over instructions AFTER the head that reach a back branch without passing the head. So the region = the head + every such
    instruction (walked backwards over preds from srcs, stopping at the head): an out-of-line block that jumps back into the body is in it; an enclosing
    loop's code reaches the inner back branch only through the head, so it is not (its writes come in through the head's forward state). The caller
    meets into the head's state the states the pass holds for the region's labels (pend = the jumps from before the head: a rotated loop's jump to its
    test, a loop that shares its body with an earlier one)."""
    return {n for n in _walk(srcs, preds, h) if n >= h}


def written(mn, p):
    """registers an instruction writes (for the loop rule)"""
    if is_call(mn):
        return set(qx7.VOLATILE)
    if mn in UPDX:
        out = {p[1]} if len(p) > 1 and REG.match(p[1]) else set()
        return out | ({p[0]} if mn[0] == 'l' and p and REG.match(p[0]) else set())
    if mn in qx7.STORES or mn in qx7.UPDATE_STORES:
        m = MEM.match(p[1]) if len(p) > 1 else None
        return {m.group(2)} if m and mn in qx7.UPDATE_STORES else set()
    if mn in qx7.NODEST or mn[0] == 'b' or mn.startswith('cmp') or mn.startswith('mt') or mn.startswith('fcmp'):
        return set()
    out = set()
    if p and REG.match(p[0]):
        out.add(p[0])
    if mn.endswith('u') and len(p) > 1:
        m = MEM.match(p[1])
        if m:
            out.add(m.group(2))
    return out


def scan_function(fa, insns, helpers):
    """-> [(site, op, c, disp, stride, idx_reg, idx_text, terms_text, nterms)] of the function"""
    addrs = {x[0]: i for i, x in enumerate(insns)}
    targets, back = set(), {}
    preds = [[] for _ in insns]
    for i, (a, mn, ops, cases) in enumerate(insns):
        tg, falls = qx7.branch_info(mn, ops, cases)
        if falls and i + 1 < len(insns):
            preds[i + 1].append(i)
        for t in tg:
            if t in addrs:
                targets.add(t)
                preds[addrs[t]].append(i)
                if addrs[t] <= i:
                    back.setdefault(t, []).append(i)
    rows = []
    pend = {}
    cur = St()
    reach = True

    def emit(site, mn, lin, disp):
        c = (lin[0] + disp) & M32
        if not lin[1] or not LO <= c < HI:
            return
        terms = '; '.join('%d*%s%s' % (k, a[0], ' (= %s)' % a[2] if a[2] else '') for a, k in lin[1])
        for (reg, tag, text), k in lin[1]:
            rows.append((site, mn, c, disp, k, reg, text, terms, len(lin[1])))

    for i, (a, mn, ops, cases) in enumerate(insns):
        if a in targets:
            ins = pend.get(a, [])
            if a in back:
                # a loop head: keep what the loop body never writes
                w = set()
                lst = ([cur] if reach else []) + ins
                for k in loop_body(i, back[a], preds):
                    x = insns[k]
                    w |= written(x[1], [y.strip() for y in x[2].split(',')] if x[2] else [])
                    if k != i:      # the jumps from before the head into the region: their registers must agree too
                        lst += pend.get(x[0], [])
                base = meet(lst, a) if lst else St({}, 'j%X' % a)
                cur = St({r: v for r, v in base.d.items() if r not in w}, 'j%X' % a)
            else:
                lst = ([cur] if reach else []) + ins
                cur = meet(lst, a) if lst else St({}, 'j%X' % a)
            reach = True
        elif not reach:
            cur = St({}, 'u%X' % a)
            reach = True
        p = [x.strip() for x in ops.split(',')] if ops else []
        d = cur.d
        site = a
        if mn in LOADS or mn in STORES:
            m = MEM.match(p[1]) if len(p) > 1 else None
            if not m and mn in LOADS and p and REG.match(p[0]):
                d[p[0]] = lin_atom(p[0], site)
            if m:
                disp, base = imm(m.group(1)), m.group(2)
                lin = cur.get(base)
                emit(site, mn, lin, disp)
                if mn in LOADS and p[0].startswith('r'):
                    if not lin[1] and LO <= (lin[0] + disp) & M32 < HI:
                        d[p[0]] = lin_atom(p[0], site, '[0x%08X]' % ((lin[0] + disp) & M32))
                    else:
                        d[p[0]] = lin_atom(p[0], site)
        elif mn in IDX_LOADS or mn in IDX_STORES:
            if len(p) == 3 and REG.match(p[1]) and REG.match(p[2]):
                lin = lin_add(cur.get(p[1]), cur.get(p[2]))
                emit(site, mn, lin, 0)
                if mn in IDX_LOADS and REG.match(p[0]):
                    d[p[0]] = lin_atom(p[0], site)
        elif mn in UPD or mn in UPDX:
            # the update forms: the access, then the base register moves to the accessed address (a load's own result is opaque)
            m = MEM.match(p[1]) if len(p) > 1 else None
            if mn in UPD and m:
                lin = lin_add(cur.get(m.group(2)), (imm(m.group(1)) & M32, ()))
                emit(site, mn, cur.get(m.group(2)), imm(m.group(1)))
                d[m.group(2)] = lin
            elif mn in UPDX and len(p) == 3 and REG.match(p[1]) and REG.match(p[2]):
                lin = lin_add(cur.get(p[1]), cur.get(p[2]))
                emit(site, mn, lin, 0)
                d[p[1]] = lin
            else:
                for r in written(mn, p):
                    d[r] = lin_atom(r, site)
            if mn[0] == 'l' and p and REG.match(p[0]):
                d[p[0]] = lin_atom(p[0], site)
        elif is_call(mn):
            tgt = qx7._imm(p[0]) if (mn == 'bl' and p) else None
            kill = ('r0', 'r11', 'r12') if (tgt is not None and tgt in helpers) else qx7.VOLATILE
            for r in kill:
                d[r] = lin_atom(r, site)
            if tgt is None or tgt not in helpers:
                d['r3'] = lin_atom('r3', site, 'result of the call at 0x%08X' % a)
        elif mn in qx7.NODEST or mn[0] == 'b' or mn.startswith('cmp') or mn.startswith('mt') or mn.startswith('fcmp') or mn in qx7.STORES:
            pass
        elif p and REG.match(p[0]):
            rd = p[0]
            v = None
            if mn == 'lis' and len(p) >= 2 and imm(p[1]) is not None:
                v = ((imm(p[1]) & 0xFFFF) << 16 & M32, ())
            elif mn == 'li' and len(p) >= 2 and imm(p[1]) is not None:
                v = (imm(p[1]) & M32, ())
            elif mn in PASS and len(p) >= 2 and REG.match(p[1]) and (mn == 'mr' or len(p) == 2 or imm(p[2]) is not None):
                v = narrow(mn, p, cur.get(p[1]))
            elif mn == 'addi' and len(p) == 3 and REG.match(p[1]) and imm(p[2]) is not None:
                lin = cur.get(p[1])
                emit(site, 'addi', lin, imm(p[2]))
                v = lin_add(lin, (imm(p[2]) & M32, ()))
            elif mn == 'addis' and len(p) == 3 and REG.match(p[1]) and imm(p[2]) is not None:
                v = lin_add(cur.get(p[1]), (((imm(p[2]) & 0xFFFF) << 16) & M32, ()))
            elif mn == 'ori' and len(p) == 3 and imm(p[2]) is not None and not cur.get(p[1])[1]:
                v = (cur.get(p[1])[0] | (imm(p[2]) & 0xFFFF), ())
            elif mn == 'add' and len(p) == 3 and REG.match(p[1]) and REG.match(p[2]):
                v = lin_add(cur.get(p[1]), cur.get(p[2]))
            elif mn == 'subf' and len(p) == 3 and REG.match(p[1]) and REG.match(p[2]):
                v = lin_add(cur.get(p[2]), cur.get(p[1]), -1)
            elif mn == 'mulli' and len(p) == 3 and REG.match(p[1]) and imm(p[2]) is not None:
                v = lin_scale(cur.get(p[1]), imm(p[2]))
            elif mn == 'mullw' and len(p) == 3 and REG.match(p[1]) and REG.match(p[2]):
                x, y = cur.get(p[1]), cur.get(p[2])
                if not y[1]:
                    v = lin_scale(x, y[0])
                elif not x[1]:
                    v = lin_scale(y, x[0])
            elif mn == 'rlwinm' and len(p) == 5 and REG.match(p[1]):
                sh, mb, me = imm(p[2]), imm(p[3]), imm(p[4])
                if sh is not None and mb == 0 and me == 31 - sh:
                    v = lin_scale(cur.get(p[1]), 1 << sh)
            if v is None:
                v = lin_atom(rd, site)
            d[rd] = v
        tg, falls = qx7.branch_info(mn, ops, cases)
        for t in tg:
            if t in addrs and addrs[t] > i:
                pend.setdefault(t, []).append(cur.copy())
        reach = falls
    return rows


# ------------------------------------------------------------------ the scan and the table
_W = {}


def _init(helpers):
    _W['helpers'] = helpers
    try:
        import ctypes
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x00004000)
    except Exception:
        pass


def scan_file(path):
    with open(path, encoding='utf-8', errors='replace') as f:
        text = f.read()
    if '// lis ' not in text:
        return []
    lines = text.split('\n')
    out, i, n = [], 0, len(lines)
    while i < n:
        m = qx7.DEF_RE.match(lines[i])
        if not m:
            i += 1
            continue
        fa = int(m.group(1), 16)
        insns, j = qx7._read_body(lines, i, fa)
        i = j + 1
        for r in scan_function(fa, insns, _W['helpers']):
            out.append((fa,) + r)
    return out


try:      # S112 QTIMELOG: a rebuild is noted in the call log (tools/q/qcalllog.py)
    from qcalllog import timed as _timed
except ImportError:
    def _timed(_name):
        return lambda f: f


@_timed('computed table')
def build(path=None, gen=None, jobs=None, quiet=False, files=None, index_con=None):
    from concurrent.futures import ProcessPoolExecutor
    path = path or db_path()
    gen = gen or qx7.GEN
    t0 = time.time()
    con = index_con or qx7._index_con()
    helpers = frozenset(r[0] for r in con.execute("SELECT addr FROM funcs WHERE name GLOB '__save*' OR name GLOB '__rest*'"))
    files = files or sorted(glob.glob(os.path.join(gen, 'wwe2k14_recomp.*.cpp')))
    if not files:
        raise qx7.XError('no generated .cpp under %s (generated\\ is local only)' % gen)
    tmp = '%s.%d.tmp' % (path, os.getpid())
    if os.path.exists(tmp):
        os.remove(tmp)
    try:
        out = sqlite3.connect(tmp)
        out.executescript('''CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT);
            CREATE TABLE rows(func INTEGER, site INTEGER, op TEXT, c INTEGER, disp INTEGER, stride INTEGER, reg TEXT, text TEXT, terms TEXT, nterms INTEGER);''')
        jobs = jobs or min(qx7.workers(), 3)
        with ProcessPoolExecutor(max_workers=jobs, initializer=_init, initargs=(helpers,)) as ex:
            for rows in ex.map(scan_file, files, chunksize=4):
                out.executemany('INSERT INTO rows VALUES (?,?,?,?,?,?,?,?,?,?)', rows)
        out.executescript('CREATE INDEX rows_c ON rows(c); CREATE INDEX rows_stride ON rows(stride, c);')
        n = out.execute('SELECT COUNT(*) FROM rows').fetchone()[0]
        out.executemany('INSERT INTO meta VALUES (?,?)', [('version', str(VERSION)), ('fingerprint', qx7._fingerprint()), ('built', time.strftime('%Y-%m-%d %H:%M')),
                                                           ('seconds', '%.1f' % (time.time() - t0)), ('files', str(len(files)))])
        out.commit()
        out.close()
        for k in range(40):      # Windows refuses the rename while another process has the old file open (a q reading it): it reads for a moment only
            try:
                os.replace(tmp, path)
                break
            except PermissionError:
                if k == 39:
                    raise
                time.sleep(0.25)
    except BaseException:
        try:
            os.remove(tmp)
        except OSError:
            pass
        raise
    if not quiet:
        print('q: built %s: %d computed-address rows, %d files, %.1f s' % (path, n, len(files), time.time() - t0), file=sys.stderr)
    return path


def is_stale(path):
    """missing, unreadable, another VERSION, or (the default file) built from another listing (codegen.stamp fingerprint)"""
    if not os.path.exists(path):
        return True
    try:
        c = sqlite3.connect('file:%s?mode=ro' % path, uri=True)
        try:
            meta = dict(c.execute('SELECT key, value FROM meta').fetchall())
        finally:
            c.close()
    except sqlite3.Error:
        return True
    return meta.get('version') != str(VERSION) or (path == db_path() and meta.get('fingerprint') != qx7._fingerprint() and os.path.isdir(qx7.GEN))


LOCK_WAIT = 300      # s a process waits for another one's build (the build takes ~15 s)


def build_locked(path, force=False):
    """build under `<path>.lock` (build_fields.acquire_lock: pid inside, a dead holder's lock taken over): one builder at a time; a process that finds the
    lock held waits and uses the file the holder made (S110 L6: N agents meeting a stale index must not start N builds of 3 workers each)"""
    import build_fields as bf
    t0 = time.time()
    lk = None
    while lk is None:
        try:
            lk = bf.acquire_lock(path)
        except bf.Busy as e:
            if not force and not is_stale(path):
                return
            if time.time() - t0 > LOCK_WAIT:
                raise qx7.XError('another process (pid %s) has been building %s for over %d s' % (e, path, LOCK_WAIT))
            time.sleep(0.5)
    try:
        if force or is_stale(path):
            build(path)
    finally:
        bf.release_lock(lk)


def open_db(path=None, build_if_stale=True):
    path = path or db_path()
    if build_if_stale and is_stale(path):
        build_locked(path)
    c = sqlite3.connect('file:%s?mode=ro' % path, uri=True)
    c.row_factory = sqlite3.Row
    return c


# ------------------------------------------------------------------ the lookup
WINDOW = 0x400      # `inside`: a block starting at the asked address holds its records / selector within this many bytes


def lookup(c, a, window=WINDOW, kinds=('exact', 'record', 'element', 'inside')):
    """-> {'exact': rows whose constant part is a (a + stride * index);
           'record': rows with a stride > 4 whose constant part lies 1 .. stride-1 bytes below a: a is a field of record 0 of the table the row indexes, nearest first
                     (the row's own field is at +0 of the offset it prints);
           'element': rows with a stride > 4 whose constant part is below a by a whole number k (1..256) of strides: a is element k of the table the row indexes;
           'inside': rows (any stride) whose constant part lies in a+1 .. a+window: if a block starts at a, each row gives a field's offset in it}.
    a is a game address; kinds = the groups asked for (scope())."""
    def rows(sql, *args):
        return [dict(r) for r in c.execute(sql, args).fetchall()]
    out = {k: [] for k in ('exact', 'record', 'element', 'inside')}
    if 'exact' in kinds:
        out['exact'] = rows('SELECT * FROM rows WHERE c = ? ORDER BY func, site', a)
    if 'inside' in kinds and window > 0:
        out['inside'] = rows('SELECT * FROM rows WHERE c > ? AND c <= ? ORDER BY c, func, site', a, a + window)
    if 'record' in kinds:
        out['record'] = rows('SELECT * FROM rows WHERE c < ? AND c + stride > ? AND stride > 4 AND c >= ? ORDER BY c DESC, func, site', a, a, a - 0x100000)
    if 'element' in kinds:
        below = rows('SELECT * FROM rows WHERE c < ? AND c >= ? AND stride > 4 ORDER BY c, func, site', a, a - 256 * 4096)
        out['element'] = [r for r in below if (a - r['c']) % r['stride'] == 0 and (a - r['c']) // r['stride'] <= 256]
    return out


def scope(icon, a):
    """-> (kinds, window) for the hook: an address inside a game function (or a function start) gets only 'exact' (a switch table's own start; a function
    is no block of tables), an RTTI vtable's window ends at its last slot; icon None = the index is not at hand: every group, the whole window"""
    if icon is None:
        return ('exact', 'record', 'element', 'inside'), WINDOW
    try:
        f = icon.execute('SELECT addr, size FROM funcs WHERE addr <= ? AND has_body = 1 ORDER BY addr DESC LIMIT 1', (a,)).fetchone()
        if (f and a < f[0] + (f[1] or 0)) or icon.execute('SELECT 1 FROM funcs WHERE addr = ?', (a,)).fetchone():
            return ('exact',), 0
        v = icon.execute('SELECT vt, nslots FROM rtti_vtable WHERE vt <= ? ORDER BY vt DESC LIMIT 1', (a,)).fetchone()
        if v and a < v[0] + 4 * max(v[1], 1):
            return ('exact', 'record', 'element', 'inside'), min(WINDOW, v[0] + 4 * max(v[1], 1) - 4 - a)
    except sqlite3.Error:
        pass
    return ('exact', 'record', 'element', 'inside'), WINDOW


def fmt_row(r, a):
    off = r['c'] - a
    kind = {'addi': 'lea'}.get(r['op'], r['op'])
    s = 'sub_%08X %s %-5s base 0x%08X%s + stride %d * index %s%s' % (r['func'], '0x%08X' % r['site'], kind, r['c'], (' (%s0x%X from the asked address)' % ('+' if off > 0 else '-', abs(off)) if off else ''),
                                                                    r['stride'], r['reg'], ' (= %s)' % r['text'] if r['text'] else '')
    if r['nterms'] > 1:
        s += '  [terms: %s]' % r['terms']
    return s


def lines(res, a, limit=12, window=WINDOW):
    """the answer as text lines (q imm / q addr print them under their own rows)"""
    ex, rec, el, ins = res['exact'], res.get('record', []), res['element'], res['inside']
    out = []
    for title, rs in (('computed address, constant part == 0x%08X (lis base + adds + stride * index)' % a, ex),
                      ('computed address, 0x%08X lies in record 0 of the table the site indexes (constant part less than one stride below it)' % a, rec),
                      ('computed address, 0x%08X is element k of the table the site indexes (constant part + k * stride)' % a, el),
                      ('computed address, constant part within +%d of 0x%08X (if a block starts here, the site gives a field\'s offset in it)' % (window, a), ins)):
        if not rs:
            continue
        funcs = []
        for r in rs:
            if r['func'] not in funcs:
                funcs.append(r['func'])
        strides = {}
        for r in rs:
            strides[r['stride']] = strides.get(r['stride'], 0) + 1
        out.append('%s: %d sites in %d functions; strides %s' % (title, len(rs), len(funcs), ', '.join('%d x%d' % kv for kv in sorted(strides.items()))))
        shown = [(r, 0) for r in rs]
        if rs is rec:      # one line per (constant part, stride): each field of the record has many sites; the table they share is the answer
            first = {}
            for r in rs:
                k = (r['c'], r['stride'])
                first.setdefault(k, [r, 0])[1] += 1
            shown = [(r, n - 1) for r, n in first.values()]
        for r, more in shown[:limit]:
            out.append('  ' + fmt_row(r, a) + ('  (+%d more sites at this base)' % more if more else ''))
        if len(shown) > limit:
            out.append('  ... %d more of this group (py -I tools\\q\\qcomputed.py rows 0x%08X lists all)' % (len(shown) - limit, a))
    return out


def for_query(a, icon=None):
    """the computed-address lines for an image address (q imm / q addr hook; icon = the code index, for scope()): [] when there is none; one line saying so
    when the index cannot be had"""
    if not LO <= a < HI:
        return []
    kinds, window = scope(icon, a)
    try:
        c = open_db()
    except (qx7.XError, sqlite3.Error, OSError) as e:
        return ['computed-address index unavailable (%s)' % e]
    try:
        return lines(lookup(c, a, window, kinds), a, window=window)
    finally:
        c.close()


def all_rows(a):
    for title, rs in lookup(open_db(), a).items():
        print('%s: %d' % (title, len(rs)))
        for r in rs:
            print('  ' + fmt_row(r, a))


def main(argv):
    if argv and argv[0] == 'build':
        build_locked(db_path(), force=True)
        return 0
    if argv and argv[0] == 'info':
        c = open_db(build_if_stale=False)
        print(dict(c.execute('SELECT key, value FROM meta').fetchall()), c.execute('SELECT COUNT(*) FROM rows').fetchone()[0], 'rows')
        return 0
    if len(argv) == 2 and argv[0] == 'rows':
        all_rows(int(argv[1], 0))
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
