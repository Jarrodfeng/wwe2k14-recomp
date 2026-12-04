r"""q baseoff (S112 QBASEOFF): the reads / writes of a struct reached through a pointer DERIVED first as base + an added offset
(`addi rX,rY,OFF`, the split `addis rX,rY,HI` + `addi rX,rX,LO`, `add rX,rY,rK` with a constant rK, an index added on top), then
loaded / stored / walked through rX, so the struct offset is the derived offset + the access's own immediate.

    py tools/q/q.py baseoff OFF [--span N] [--window W] [--in FUNC | --range A..B] [--loads | --stores] [--limit N] [--json]

What `q field OFF` misses and this finds (LOGOSTORE / LOGOHOOKS, S112): the logo store's +148004 (addis 2 + addi 16932) walkers, the
picture area +14884 handed to a copy as `addi r5,r10,14884` after a scaled index was added, the EDIT LAYERS table +4440 read as
`addi r11,r30,4480` then `lwz r7,-40(r11)` in a loop: the field index loses a pointer stepped in a loop (the join of its entry and
its stepped value), an index added with `add`, and a base it cannot name (root u).

The target is T = [OFF, OFF+N) (--span N, default 1). Per function a forward dataflow over the listing's basic blocks gives each
integer register a value (origin, delta, step, index, chain): origin = aN (argument at entry) / r:SITE (a call's return) / p(O,D)
(a word loaded from O+D, depth <= 3) / v:SITE (any other value, named where it was made) / phi:BLOCK:rN (two origins met);
delta = the immediates added since the origin (addi, addis, addic, add of a constant register), chain = the sites that added them
(two sites = joined addis + addi halves). At a join a register keeps the value that reached the block FIRST; a later different delta
of the same origin makes it a WALK with step = gcd of the differences (a pointer stepped in a loop; a join of two different offsets
of the same base reads as a walk too: k = 0 / 1). Rows (only through an ADDED offset: delta != 0, a walk, or an index; a plain
`lwz r,OFF(r3)` is `q field OFF`'s):
  A  the derivation itself (the add that made delta)           R / W  a load / store through it: effective = delta + imm
  C  the derived pointer handed to a call in r3..r10 (a copy's destination, a texture's pixels)
A row hits T when delta + imm is in T, or, for a walk, delta + imm + k*step is (1 <= k <= WALK_MAX = 16 and |k*step| <= the
window: a far step of a long walk is a guess, read it with --in). A function is listed
when a row hits; under it the rows that hit and every row through a derivation that hits (the accesses at its own immediates).
--loads / --stores keep only R / W rows. Windows: `--window W` (default 256) = how far below / above T a derivation's delta may lie
and still reach T through the access immediate (base + 4480, then -40 = 4440); the access immediate itself is a signed 16-bit
displacement, so W above 32768 adds nothing.
Which functions are read: --in FUNC = that one; --range A..B = every function starting in [A, B) (cap 3000); else the candidates
from the indexes already built: index.db `imms` (an addi / addic / addis whose immediate is the low half of some D in
[OFF-W, OFF+N+W), or D itself when it fits; an addis when D's low half is 0) united with fields.s<SCHEMA>.db rows (any root but K /
the stack) at an offset in that window (an addis-only base whose low half is the access displacement). Cap 1500 candidates (~10 ms
per function read): a small OFF is everywhere, narrow it with --in / --range. Not found without --in / --range: a derivation whose
immediates hold no low half near T and whose base the field index cannot name.
Store: out\harness\index\baseoff.s1.json (WWE_QBASEOFF_STORE overrides; the selftest's cold cache), the rows of every function
read so far, keyed on this code's stamp (qcodestamp: qbaseoff.py, qdecomp.py) and the generated sources' signature
(build_fields.signature): a new codegen or an edit here starts it empty. Selftest: tools\q\qbaseoff_selftest.py (planted listings
+ the LOGOSTORE / LOGOHOOKS rows from a cold store, each with its twin: the addis / addi join disabled). 0 game runs.
A row is a lead to read in the listing (`q asm sub_X`), not a proof by itself.
"""
import argparse
import json
import math
import os
import re
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qcodestamp  # noqa: E402
import qdecomp  # noqa: E402

STORE_NAME = 'baseoff.s1.json'
WINDOW = 256
WALK_MAX = 16
CAND_MAX = 1500
RANGE_MAX = 3000
MAXDEPTH = 3
M32 = 0xFFFFFFFF
JOIN = True        # the addis half joined to the value it adds to (the selftest's twin turns it off: an addis then makes a fresh value)
ADD_IMM = ('addi', 'addic', 'addis')
VOLATILE = (0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12)


class BaseoffError(Exception):
    pass


def hx(a):
    return '0x%08X' % (a & M32)


def store_path():
    return os.environ.get('WWE_QBASEOFF_STORE') or os.path.join(qdecomp.REPO, 'out', 'harness', 'index', STORE_NAME)


def code_stamp():
    return qcodestamp.stamp('qbaseoff.py', 'qdecomp.py')


def store_key(gen=None):
    import build_fields as bf
    return 'v1|%s|%s|join=%d' % (code_stamp(), bf.signature(gen or qdecomp.GEN, ''), 1 if JOIN else 0)


def regn(tok):
    tok = tok.strip()
    return int(tok[1:]) if len(tok) > 1 and tok[0] == 'r' and tok[1:].isdigit() else None


def num(s):
    try:
        return int(str(s).strip(), 0)
    except ValueError:
        raise BaseoffError('%r: not a number (decimal or 0xHEX)' % s)


def sext16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


# ------------------------------------------------------------------ values: (origin, delta, step, index, chain)
def fresh(at):
    return ('v:%08X' % at, 0, 0, False, ())


def tracked(v):
    return v is not None and v[0] not in ('K', 's')


def added(v):
    return tracked(v) and (v[1] != 0 or v[2] != 0 or v[3])


def gcd_signed(s, x):
    g = math.gcd(abs(s), abs(x))
    sign = (1 if s > 0 else -1) if s else (1 if x > 0 else -1)
    return sign * g


def meet_val(a, b, blk, r):
    """the in-state value of a register when value b reaches a block that already holds a (a reached first)"""
    if a[0] == b[0]:
        if a[0] == 'K':
            return None
        step = a[2]
        if b[1] != a[1]:
            step = gcd_signed(step, b[1] - a[1])
        if b[2]:
            step = gcd_signed(step, b[2])
        return (a[0], a[1], step, a[3] or b[3], a[4])
    if 'K' in (a[0], b[0]) or 's' in (a[0], b[0]):
        return None
    name = 'phi:%08X:r%d' % (blk, r)
    if a[0] == name and not b[3]:
        return a
    return (name, 0, 0, a[3] or b[3], ())


def merge(old, new, blk):
    out = {}
    for r, a in old.items():
        b = new.get(r)
        if b is None:
            continue
        if a == b:
            out[r] = a
            continue
        m = meet_val(a, b, blk, r)
        if m is not None:
            out[r] = m
    return out


def base_rank(v):
    if v is None or v[0] in ('K', 's'):
        return (0,)
    return (1, 1 if (v[1] or v[2] or v[4]) else 0, 0 if v[0].startswith('v:') else 1)


def add_vals(a, b, at):
    """rD = rA + rB"""
    if a is not None and b is not None and a[0] == 'K' and b[0] == 'K':
        return ('K', (a[1] + b[1]) & M32, 0, False, ())
    if b is not None and b[0] == 'K' and tracked(a):
        return (a[0], a[1] + sext32(b[1]), a[2], a[3], a[4] + (at,))
    if a is not None and a[0] == 'K' and tracked(b):
        return (b[0], b[1] + sext32(a[1]), b[2], b[3], b[4] + (at,))
    ra, rb = base_rank(a), base_rank(b)
    if ra == (0,) and rb == (0,):
        return fresh(at)
    base, other = (a, b) if ra > rb else (b, a)      # a tie: rB (the listings add the index first: `add r10,r5,r3`)
    d = base[1] + (other[1] if tracked(other) else 0)
    chain = base[4] + (other[4] if tracked(other) else ())
    return (base[0], d, base[2], True, chain)


def sext32(v):
    v &= M32
    return v - (1 << 32) if v & 0x80000000 else v


# ------------------------------------------------------------------ one function
def step(st, ins, rows, helpers, inside):
    """apply one instruction to st; append rows (when rows is not None): [at, kind, width, delta, imm, step, index, origin, chain, target]"""
    mn, at = ins.mn, ins.addr
    ops = qdecomp.split_ops(ins.ops)

    def emit(kind, width, v, imm, target=None):
        if rows is not None and added(v):
            rows.append([at, kind, width, v[1], imm, v[2], 1 if v[3] else 0, v[0], list(v[4]), target])

    if mn in qdecomp.LOADS or mn in qdecomp.STORES:
        store = mn in qdecomp.STORES
        width = (qdecomp.STORES if store else qdecomp.LOADS)[mn][0]
        upd = mn in qdecomp.UPDATE_FORMS
        m = qdecomp.MEM_RE.match(ops[1]) if len(ops) >= 2 else None
        if m:
            imm = qdecomp.int_of(m.group(1))
            b = regn(m.group(2))
            bv = st.get(b)
            emit('W' if store else 'R', width, bv, imm)
            newb = (bv[0], bv[1] + imm, bv[2], bv[3], bv[4]) if bv is not None and bv[0] != 'K' else (('K', (bv[1] + imm) & M32, 0, False, ()) if bv else None)
            loaded = None
            if not store and bv is not None and b != 1 and mn in ('lwz', 'lwzu'):
                if bv[0] == 'K':
                    loaded = ('g:%08X' % ((bv[1] + imm) & M32), 0, 0, False, ())
                elif bv[0] != 's' and not bv[2] and not bv[3] and bv[0].count('p(') < MAXDEPTH:
                    loaded = ('p(%s,%d)' % (bv[0], bv[1] + imm), 0, 0, False, ())
        elif len(ops) == 3:
            ra, rb = regn(ops[1]), regn(ops[2])
            va = st.get(ra) if ra else ('K', 0, 0, False, ())
            vb = st.get(rb)
            bv = add_vals(va, vb, at) if (tracked(va) or tracked(vb)) else None
            if bv is not None and not (va and va[0] == 'K') and not (vb and vb[0] == 'K'):
                bv = (bv[0], bv[1], bv[2], True, bv[4])
            emit('W' if store else 'R', width, bv, 0)
            b, newb, loaded = ra, bv, None
        else:
            return
        d = regn(ops[0]) if ops else None
        if not store and d is not None:
            st[d] = loaded if loaded is not None else fresh(at)
        if upd and b and b != 1:
            if newb is not None:
                st[b] = newb
            else:
                st.pop(b, None)
        return
    if mn in ('bl', 'bctrl', 'blrl') or (mn == 'b' and not inside(qdecomp.branch_target(ins))):
        t = qdecomp.branch_target(ins) if mn in ('bl', 'b') else None
        if t is not None and t in helpers:
            return
        for r in range(3, 11):
            emit('C', 0, st.get(r), 0, ('sub_%08X' % t if t is not None else mn) + ' r%d' % r)
        if mn == 'b':
            return
        for r in VOLATILE:
            st.pop(r, None)
        st[3] = ('r:%08X' % at, 0, 0, False, ())
        return
    base_mn = mn.rstrip('.')
    if mn.startswith(qdecomp.NO_DEST) or not ops:
        return
    d = regn(ops[0])
    if d is None:
        return
    if base_mn == 'li' and len(ops) == 2:
        st[d] = ('K', qdecomp.int_of(ops[1]) & M32, 0, False, ())
    elif base_mn == 'lis' and len(ops) == 2:
        st[d] = ('K', (qdecomp.int_of(ops[1]) << 16) & M32, 0, False, ())
    elif base_mn in ADD_IMM and len(ops) == 3:
        s = regn(ops[1])
        try:
            imm = qdecomp.int_of(ops[2]) << (16 if base_mn == 'addis' else 0)
        except ValueError:
            st[d] = fresh(at)
            return
        sv = st.get(s) if s else ('K', 0, 0, False, ())
        if sv is None:
            st[d] = fresh(at)
        elif sv[0] == 'K':
            st[d] = ('K', (sv[1] + imm) & M32, 0, False, ())
        elif base_mn == 'addis' and not JOIN:
            st[d] = fresh(at)
        else:
            nv = (sv[0], sv[1] + imm, sv[2], sv[3], sv[4] + (at,))
            st[d] = nv
            if sv[0] != 's' and nv[1] != 0:
                emit('A', 0, nv, 0)
    elif base_mn == 'add' and len(ops) == 3:
        va, vb = st.get(regn(ops[1])), st.get(regn(ops[2]))
        nv = add_vals(va, vb, at)
        st[d] = nv
        if tracked(nv) and nv[1] != 0 and ((va is not None and va[0] == 'K') or (vb is not None and vb[0] == 'K')):
            emit('A', 0, nv, 0)      # a constant register added: a derivation (an index added keeps the delta: no new A row)
    elif base_mn == 'mr' and len(ops) == 2:
        sv = st.get(regn(ops[1]))
        if sv is not None:
            st[d] = sv
        else:
            st[d] = fresh(at)
    elif base_mn == 'or' and len(ops) == 3 and ops[1] == ops[2]:
        sv = st.get(regn(ops[1]))
        st[d] = sv if sv is not None else fresh(at)
    elif base_mn == 'ori' and len(ops) == 3:
        sv = st.get(regn(ops[1]))
        imm = qdecomp.int_of(ops[2])
        if sv is not None and sv[0] == 'K':
            st[d] = ('K', sv[1] | imm, 0, False, ())
        elif sv is not None and imm == 0:
            st[d] = sv
        else:
            st[d] = fresh(at)
    else:
        st[d] = fresh(at)


def analyse(insns, labels, start, helpers=frozenset()):
    """-> rows of one function (see step)"""
    if not insns:
        return []
    fn = qdecomp.Func('sub_%08X' % start, start, insns, labels, None, None)
    fn.build_blocks()
    blocks = fn.blocks
    idx = {b.start: i for i, b in enumerate(blocks)}
    inside = fn.target_inside
    entry = {3 + i: ('a%d' % i, 0, 0, False, ()) for i in range(8)}
    entry[1] = ('s', 0, 0, False, ())
    ins_ = [None] * len(blocks)
    ins_[0] = dict(entry)
    work = {0}
    guard = 0
    while work and guard < 40 * len(blocks) + 100:
        guard += 1
        j = min(work)
        work.discard(j)
        st = dict(ins_[j])
        for ins in blocks[j].insns:
            step(st, ins, None, helpers, inside)
        for _kind, t in blocks[j].succ:
            s = idx.get(t)
            if s is None:
                continue
            new = dict(st) if ins_[s] is None else merge(ins_[s], st, blocks[s].start)
            if new != ins_[s]:
                ins_[s] = new
                work.add(s)
    rows = []
    for j, b in enumerate(blocks):
        st = dict(ins_[j]) if ins_[j] is not None else {}
        for ins in b.insns:
            step(st, ins, rows, helpers, inside)
    return rows


# ------------------------------------------------------------------ matching
def hit_k(row, lo, hi, reach=WINDOW):
    """None, or the walk count k (0 = the row's own offset) that puts the row's effective offset in [lo, hi)"""
    e = row[3] + row[4]
    if lo <= e < hi:
        return 0
    s = row[5]
    if s:
        for k in range(1, WALK_MAX + 1):
            x = e + k * s
            if abs(k * s) > reach:
                break
            if lo <= x < hi:
                return k
            if (s > 0 and x >= hi) or (s < 0 and x < lo):
                break
    return None


def select(rows, lo, hi, kinds=None, reach=WINDOW):
    """-> [(row, k or None)] of one function: the rows that hit and the rows through a derivation that hits; [] when none hits"""
    hits = {}
    for i, r in enumerate(rows):
        k = hit_k(r, lo, hi, reach)
        if k is not None:
            hits[i] = k
    if not hits:
        return []
    deriv = {rows[i][0] for i in hits if rows[i][1] == 'A'}
    out = []
    for i, r in enumerate(rows):
        if kinds and r[1] not in kinds and r[1] != 'A':
            continue
        if i in hits or (deriv and deriv & set(r[8])):
            out.append((r, hits.get(i)))
    if kinds and not any(r[1] in kinds for r, _k in out):
        return []
    out.sort(key=lambda x: (x[0][0], x[0][1]))
    return out


# ------------------------------------------------------------------ candidates
def value_ranges(lo, hi, window):
    """the u32 imms values (as ranges) an addi / addis making a delta D in [lo-window, hi+window) can carry"""
    vals = set()
    for D in range(lo - window, hi + window):
        vals.add(sext16(D) & M32)
        if -0x8000 <= D <= 0x7FFF:
            vals.add(D & M32)
    vs = sorted(vals)
    out = []
    for v in vs:
        if out and v == out[-1][1] + 1:
            out[-1][1] = v
        else:
            out.append([v, v])
    his = sorted({D & 0xFFFF0000 for D in range(lo - window, hi + window) if (D & 0xFFFF) == 0})
    return out, his


def field_db_path():
    import build_fields as bf
    return bf.default_paths(None, None)[2]


def candidates(con, lo, hi, window):
    """-> (set of function starts, {source: count}, note)"""
    rngs, his = value_ranges(lo, hi, window)
    got, src = set(), {}
    q = []
    params = []
    for a, b in rngs:
        q.append('(value BETWEEN ? AND ?)')
        params += [a, b]
    n = set()
    for i in range(0, len(q), 200):
        sql = "SELECT DISTINCT func FROM imms WHERE op IN ('addi','addic','addic.') AND (%s)" % ' OR '.join(q[i:i + 200])
        n.update(r[0] for r in con.execute(sql, params[2 * i:2 * (i + 200)]))
    for v in his:
        n.update(r[0] for r in con.execute("SELECT DISTINCT func FROM imms WHERE op = 'addis' AND value = ?", (v,)))
    src['imms'] = len(n)
    got |= n
    note = ''
    db = field_db_path()
    if os.path.exists(db):
        try:
            fc = sqlite3.connect('file:%s?mode=ro' % db, uri=True)
            try:
                bad = [r[0] for r in fc.execute("SELECT id FROM roots WHERE text IN ('K', 's')")]
                sql = 'SELECT DISTINCT func FROM rows WHERE off >= ? AND off < ?' + (' AND root NOT IN (%s)' % ','.join('?' * len(bad)) if bad else '')
                f = {r[0] for r in fc.execute(sql, [lo - window, hi + window] + bad)}
            finally:
                fc.close()
            src['field rows'] = len(f)
            got |= f
        except sqlite3.Error as e:
            note = 'field index not read (%s)' % e
    else:
        note = 'no field index (%s): the imms candidates only' % db
    return got, src, note


# ------------------------------------------------------------------ the store
def load_store(key):
    p = store_path()
    try:
        with open(p, encoding='utf-8') as f:
            d = json.load(f)
        if d.get('key') == key:
            return d.get('funcs', {})
    except (OSError, ValueError):
        pass
    return {}


def save_store(key, funcs):
    p = store_path()
    os.makedirs(os.path.dirname(os.path.abspath(p)), exist_ok=True)
    tmp = '%s.%d.tmp' % (p, os.getpid())
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump({'key': key, 'funcs': funcs}, f, separators=(',', ':'))
    try:
        os.replace(tmp, p)
    except OSError:
        try:
            os.remove(tmp)
        except OSError:
            pass


def helper_addrs(con):
    return frozenset(r[0] for r in con.execute(r"SELECT addr FROM funcs WHERE name LIKE '\_\_save%' ESCAPE '\' OR name LIKE '\_\_rest%' ESCAPE '\'"))


def rows_of(con, addrs, use_store=True, gen=None):
    """-> ({addr: rows}, read now, from the store, without a listing)"""
    gen = gen or qdecomp.GEN
    key = store_key(gen) if use_store else None
    have = load_store(key) if use_store else {}
    helpers = helper_addrs(con)
    out, fresh_n, cached, nolist = {}, 0, 0, 0
    for a in sorted(addrs):
        k = '%08X' % a
        if k in have:
            out[a] = have[k]
            cached += 1
            continue
        f = con.execute('SELECT name, file, line FROM funcs WHERE addr = ?', (a,)).fetchone()
        if f is None or not f[1]:
            nolist += 1
            continue
        try:
            insns, labels = qdecomp.read_listing(os.path.join(gen, f[1]), f[2], f[0], a)[:2]
        except (qdecomp.DecompError, OSError):
            nolist += 1
            continue
        out[a] = have[k] = analyse(insns, labels, a, helpers)
        fresh_n += 1
    if use_store and fresh_n:
        save_store(key, have)
    return out, fresh_n, cached, nolist


def parse_func(s):
    m = re.match(r'^(?:sub_)?(?:0x)?([0-9A-Fa-f]{8})$', s.strip())
    if not m:
        raise BaseoffError('FUNC must be sub_XXXXXXXX or an 8-digit hex address, got %r' % s)
    return int(m.group(1), 16)


def query(con, off, span=1, window=WINDOW, func=None, rng=None, kinds=None, use_store=True):
    lo, hi = off, off + span
    info = {}
    if func is not None:
        addrs = {func}
        info['read'] = 'the function %s' % ('sub_%08X' % func)
    elif rng is not None:
        addrs = {r[0] for r in con.execute('SELECT addr FROM funcs WHERE addr >= ? AND addr < ? AND file IS NOT NULL', rng)}
        if len(addrs) > RANGE_MAX:
            raise BaseoffError('%d functions start in %s..%s (cap %d): narrow the range' % (len(addrs), hx(rng[0]), hx(rng[1]), RANGE_MAX))
        info['read'] = 'the %d functions starting in %s..%s' % (len(addrs), hx(rng[0]), hx(rng[1]))
    else:
        addrs, src, note = candidates(con, lo, hi, window)
        if len(addrs) > CAND_MAX:
            raise BaseoffError('%d candidate functions for %d (window %d; %s): too many to read (cap %d): add --in sub_X or --range A..B, or a smaller --window'
                               % (len(addrs), off, window, ', '.join('%s %d' % kv for kv in src.items()), CAND_MAX))
        info['read'] = '%d candidates (%s; window %d)' % (len(addrs), ', '.join('%s %d' % kv for kv in src.items()), window) + ('; ' + note if note else '')
    rows, fresh_n, cached, nolist = rows_of(con, addrs, use_store)
    info['analysed'] = {'now': fresh_n, 'from_store': cached, 'without_listing': nolist}
    res = []
    for a in sorted(rows):
        sel = select(rows[a], lo, hi, kinds, window)
        if sel:
            res.append((a, sel))
    return res, info


# ------------------------------------------------------------------ output
def row_text(r, k):
    at, kind, width, d, imm, stp, ix, origin, chain, target = r
    eff = d + imm
    s = '  %08X  %s %-3s %+8d  = %s %+d' % (at, kind, ('w%d' % width) if width else '', eff, origin, d)
    if imm:
        s += ' %+d' % imm
    if ix:
        s += ' +index'
    if stp:
        s += '  walk %+d/step' % stp + (' (k=%d)' % k if k else '')
    if len(chain) >= 2:
        s += '  [joined: %s]' % ' + '.join('%08X' % c for c in chain[-4:])
    elif chain:
        s += '  [via %08X]' % chain[0]
    if target:
        s += '  -> %s' % target
    if k is None:
        s += '  (through a hit base)'
    return s


def fname(con, a):
    r = con.execute('SELECT name FROM funcs WHERE addr = ?', (a,)).fetchone()
    n = r[0] if r else None
    return 'sub_%08X' % a + ('  (%s)' % n if n and n != 'sub_%08X' % a else '')


def main(argv, con):
    ap = argparse.ArgumentParser(prog='q baseoff', description=__doc__.split('\n')[0])
    ap.add_argument('off', help='the struct offset (decimal or 0xHEX; negative ok)')
    ap.add_argument('--span', type=int, default=1, help='the target is [OFF, OFF+N) (a field of N bytes, a table)')
    ap.add_argument('--window', type=int, default=WINDOW, help='how far a derivation may lie from the target (default %d)' % WINDOW)
    ap.add_argument('--in', dest='func', metavar='FUNC', help='only this function (no candidate lookup)')
    ap.add_argument('--range', metavar='A..B', help='every function starting in [A, B) (no candidate lookup; cap %d)' % RANGE_MAX)
    ap.add_argument('--loads', action='store_true', help='only loads (R rows)')
    ap.add_argument('--stores', action='store_true', help='only stores (W rows)')
    ap.add_argument('--limit', type=int, default=60, help='functions shown (default 60)')
    ap.add_argument('--no-store', action='store_true', help='read every listing again, do not use or write the store')
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    off = num(a.off)
    if a.span < 1 or a.window < 0:
        raise BaseoffError('--span must be >= 1 and --window >= 0')
    rng = None
    if a.range:
        p = re.split(r'\.\.|-', a.range)
        if len(p) != 2:
            raise BaseoffError('--range %r: A..B' % a.range)
        rng = (num(p[0]), num(p[1]))
        if rng[1] <= rng[0]:
            raise BaseoffError('--range %s: B is not above A' % a.range)
    func = parse_func(a.func) if a.func else None
    kinds = ({'R'} if a.loads else set()) | ({'W'} if a.stores else set()) or None
    res, info = query(con, off, a.span, a.window, func, rng, kinds, not a.no_store)
    tgt = '+%d' % off if a.span == 1 else '+%d..+%d' % (off, off + a.span - 1)
    if a.json:
        print(json.dumps({'target': [off, off + a.span], 'info': info, 'functions': [
            {'func': 'sub_%08X' % fa, 'rows': [dict(zip(('at', 'kind', 'width', 'delta', 'imm', 'step', 'index', 'origin', 'chain', 'target'),
                                                        [hx(r[0])] + r[1:8] + [[hx(c) for c in r[8]], r[9]]), k=k) for r, k in sel]}
            for fa, sel in res[:a.limit]]}, indent=1))
        return 0
    an = info['analysed']
    print('q baseoff %s: %d function(s) reach it through an added offset; read %s; listings read now %d, from the store %d%s' % (
        tgt, len(res), info['read'], an['now'], an['from_store'], (', without a listing %d' % an['without_listing']) if an['without_listing'] else ''))
    print('  rows: SITE KIND WIDTH EFFECTIVE = ORIGIN +DELTA +IMM (A derivation, R load, W store, C handed to a call)')
    for fa, sel in res[:a.limit]:
        print(fname(con, fa))
        for r, k in sel:
            print(row_text(r, k))
    if len(res) > a.limit:
        print('  ... %d more functions: q baseoff %s --limit %d' % (len(res) - a.limit, a.off, len(res)))
    return 0
