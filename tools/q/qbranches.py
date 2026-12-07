r"""qbranches (S112 BRANCHES): what each game function DOES, one row per effect with the condition path it sits under, read mechanically off its
BLIND `q decomp` listing (no label of ours, no meaning: every row is a fact read off the listing). The q fact kind `branch` ([C tool]).

    py -I tools\q\qbranches.py sub_X [sub_Y ...] [--json]     the rows of those functions (the store when it holds them, else read live)
    py -I tools\q\qbranches.py --fn sub_X | --unit ID | --pass render100 [--jobs 2] [--no-store]
    py -I tools\q\qbranches.py --selftest [--plant nopath]    the planted twin: condition paths off -> a conditional call with no condition, exit 1

Rows (in listing order; `at` is the +OFFSET of the instruction):
  call sub_X(args)            args as the listing gives them (r4=[in_r3+1284], a constant, a phi argument as `rN@BLK{v1 | v2}`)
  vcall slot N on OBJ(args)   a call through [[OBJ]+4N]
  store [obj+OFF] = value     a store into memory (not the function's own stack locals)
  return r3=..., f1=...       the returned values (a phi resolved the same way)
  switch on EXPR: i -> @blk   a jump table
  select rN@BLK = v from @SRC when C | ...   a phi whose values are all constants / absolute addresses, each with its source block's path and edge
Condition path: the listing's own `if (C) {` text of the enclosing branches, innermost two (`} else {` negates; a line's own `if (C)
return / tail` and a select value's edge condition innermost), `(+k outer)` when more enclose, `(+m earlier exits)` when m earlier lines
(a return, a tail call, a goto or switch past the row's block, not one in the other branch of an if / else around both) can skip the row;
`ret#HH = sub_X` names the call a condition tests. A loop (`do {`) is no condition of its body's rows.
Tables: every absolute address 0x82xxxxxx / 0x83xxxxxx (hex, or the decimal base of an indexed read) the listing mentions other than a direct
global read `[0x...]` and function entries / vtables, with its first 8 words from `q words` (a word that is a function entry is named).
Store: out\harness\index\branches.s1.json (code-stamped: qbranches.py, qlisting.py, qdecomp.py, qdecomp_phi.py), built ONLY by
`--pass render100` (~2 min): q fact never builds it, it reads the store there is (a stale one, or none, is one warning line);
every q call is blind and capped (tools\harness\capped.py, via qlisting.qmulti).
A `when` is NECESSARY, not always sufficient: the listing's if blocks are single-entry, but an earlier return / goto past the row is no
block around it, so it is counted as `(+m earlier exits)`. A select row is made only when every value's edge into the join is read
exactly (a direct edge; no other edge into a block other lines branch to); else no row.
"""
import json
import os
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qlisting  # noqa: E402
import qswitch  # noqa: E402  S112 QSWITCH: the `; [case]` notes of the decomp listing
from qlisting import (CONST, EXIT, IFRX, LABEL, PFX, STORE, edge_cond, enclosing, phi_values, split_args, targets,  # noqa: E402
                      when_text, qmulti)

ROOT = qlisting.ROOT
VERSION = 2     # S112 BRANCHES review: earlier exits, conditional return / tail rows, selects only with every source edge known
CHUNK_ROWS = 30
TABLE_MAX = 6
STORE_NAME = 'branches.s1.json'


class BranchesError(Exception):
    pass


def idx_dir():
    p = os.path.join(ROOT, 'out', 'harness', 'index')
    if os.path.exists(os.path.join(p, 'units.s1.db')):
        return p
    import subprocess
    r = subprocess.run(['git', '-C', ROOT, 'rev-parse', '--git-common-dir'], capture_output=True, text=True)
    common = os.path.abspath(os.path.join(ROOT, r.stdout.strip()))
    return os.path.join(os.path.dirname(common), 'out', 'harness', 'index')


def store_path():
    return os.path.join(ROOT, 'out', 'harness', 'index', STORE_NAME)    # this checkout's own index folder (where q fact looks); the source indexes come from idx_dir()


def code_stamp():
    import qcodestamp
    return qcodestamp.stamp('qbranches.py', 'qlisting.py', 'qdecomp.py', 'qdecomp_phi.py', 'qswitch.py')    # the rows are read off qdecomp's listing text


def ro(name):
    return sqlite3.connect('file:%s?mode=ro' % os.path.join(idx_dir(), name).replace('\\', '/'), uri=True)


# ---------------------------------------------------------------- one listing -> rows
CALL = re.compile(r'^(?:call#(\w+)|tail)\s+(sub_[0-9A-F]+)\((.*)\)\s*$')
VCALL = re.compile(r'^(?:vcall#(\w+)|tail)\s+\*\(\[\[(.+?)\]\+(\d+)\]\)\((.*)\)\s*$')
ICALL = re.compile(r'^(?:call#(\w+)|tail)\s+(\*.*)$')
SWITCH = re.compile(r'^switch \((.*?)\) -> (.*)$')
PHINAME = re.compile(r'^[rf]\d+@[0-9A-F]+$')
PHILINE = re.compile(r'^\s*([rf]\d+@[0-9A-F]+) = one of: ')
RETREF = re.compile(r'ret#([0-9A-F]+)')
ADDR = re.compile(r'\b0x(8[23][0-9A-F]{6})\b|(?<![\w.])(2[12]\d{8})\b')
ADDRVAL = re.compile(r'^0x8[23][0-9A-F]{6}$')
CONDPFX = re.compile(r'^if \((.*)\) ((?:return|tail)\b.*)$')      # an event with its own condition: `if (C) return ...` / `if (C) tail sub_X(...)`
PHIDEF = re.compile(r'^@[0-9A-F]{8} \S+(?:, @[0-9A-F]{8} \S+)*$')      # a join whose every input is one block and one token (no @entry, no cut)


def _ident(c):
    return c


def phi_text(lines, name, cap=4):
    ph = phi_values(lines, name)
    if not ph:
        return name
    vs = [v[:90] for v, _b in ph[:cap]]
    return '%s{%s%s}' % (name, ' | '.join(vs), ' | ...' if len(ph) > cap else '')


def arg_text(lines, a):
    m = re.match(r'^([rf]\d+)=([rf]\d+@[0-9A-F]+)$', a)
    return '%s=%s' % (m.group(1), phi_text(lines, m.group(2))) if m else a


def frames(lines):
    """per line: the open frames around it, outermost first: (line of the `if`, '+' then / '-' else) or (line of the `do {`, 'do')"""
    st, out = [], []
    for i, l in enumerate(lines):
        out.append(tuple(st))
        s = l.strip()
        if IFRX.match(l):
            st.append((i, '+'))
        elif s == '} else {':
            if st:
                st[-1] = (st[-1][0], '-')
        elif s == 'do {':
            st.append((i, 'do'))
        elif s.startswith('}') and st:
            st.pop()
    return out


def exclusive(a, b):
    """two lines in the two branches of one if / else"""
    for x, y in zip(a, b):
        if x != y:
            return x[0] == y[0] and x[1] != 'do'
    return False


def block_of(lines, i):
    for j in range(i, -1, -1):
        m = LABEL.match(lines[j])
        if m:
            return int(m.group(1), 16)
    return 0


def exits_before(lines, fr, i):
    """how many earlier lines can leave the function or jump past line i's block (a return, a tail call, a goto that is no loop back,
    a switch with a target past the block); a line in the other branch of an if / else around both is none"""
    b, n = block_of(lines, i), 0
    for j in range(i):
        m = PFX.match(lines[j])
        e = EXIT.match(m.group(2).strip()) if m else None
        if not e or exclusive(fr[j], fr[i]):
            continue
        if e.group(1) and ('(loop back)' in lines[j] or int(e.group(1), 16) <= b):
            continue
        if e.group(2) is not None and not any(int(t, 16) > b for t in re.findall(r'@([0-9A-F]{8})', e.group(2))):
            continue
        n += 1
    return n


def cond_text(lines, i, callof, fr, paths=True, own=None):
    """the condition path of line i, the listing's own text: the `if (C) {` blocks around it (innermost two, `} else {` negated; `own` =
    the line's own `if (C)` or the edge a select value takes, innermost), `(+k outer)` when more enclose, `(+m earlier exits)` when m
    earlier lines can leave the function or jump past it (their conditions are not in the path)"""
    if not paths:
        return None
    g = enclosing(lines, i) + ([own] if own else [])
    w = when_text([], g, _ident)
    ex = exits_before(lines, fr, i)
    bits = [w] if w else []
    if len(g) > 2:
        bits.append('(+%d outer)' % (len(g) - 2))
    if ex:
        bits.append('(+%d earlier exit%s)' % (ex, '' if ex == 1 else 's'))
    if not bits:
        return None
    rets = []
    for m in RETREF.finditer(w or ''):
        if m.group(1) in callof and m.group(1) not in rets:
            rets.append(m.group(1))
    out = ' '.join(bits)
    notes = ['ret#%s = %s' % (h, callof[h]) for h in rets]
    for pn in dict.fromkeys(re.findall(r'\b[rf]\d+@[0-9A-F]+\b', w or '')):     # a phi the condition tests: its values
        if phi_values(lines, pn):
            notes.append(phi_text(lines, pn).replace(pn, pn + ' =', 1))
    if notes:
        out += '   [%s]' % '; '.join(notes)
    return out


def parse(txt, paths=True):
    """-> (rows, addrs): rows [{at, kind, text, when}] in listing order"""
    all_lines = txt.splitlines()
    i0 = next((i for i, l in enumerate(all_lines) if l.startswith('@')), len(all_lines))
    lines = all_lines[i0:]
    callof = {}
    for l in lines:
        m = PFX.match(l)
        if m:
            c = re.match(r'^call#(\w+)\s+(sub_[0-9A-F]+)\(', m.group(2))
            if c:
                callof[c.group(1)] = c.group(2)
    rows = []
    fr = frames(lines)
    targeted = targets(lines)

    def add(at, kind, text, i, own=None):
        rows.append({'at': at, 'kind': kind, 'text': text,      # S112 QSWITCH: a row only one switch case reaches gets `(X == k)` first
                     'when': qswitch.with_case(lines, i, cond_text(lines, i, callof, fr, paths, own), paths)})

    for i, raw in enumerate(lines):
        m = PFX.match(raw)
        at, body = ('+' + m.group(1), m.group(2)) if m else (None, raw.strip())
        s = body.strip()
        if at is None:
            sm = PHILINE.match(raw)
            if sm:      # a select: every value a constant / absolute address, each with the condition of its own edge into the join
                ph = phi_values(lines, sm.group(1))
                rest = raw.split(' = one of: ', 1)[1].strip()
                if ph and len(ph) >= 2 and PHIDEF.match(rest) and all(CONST.match(v) for v, _b in ph) and len({v for v, _b in ph}) >= 2:
                    join, parts = sm.group(1).split('@')[1], []
                    for v, blk in ph:
                        bj = next((j for j, b in enumerate(lines) if b.strip().startswith(blk + ' ')), None)
                        ec = edge_cond(lines, bj, join, targeted)
                        if ec is False:     # an edge the listing does not give exactly: no row (never a wrong condition)
                            parts = None
                            break
                        c = cond_text(lines, bj, callof, fr, paths, ec)
                        parts.append('%s from %s%s' % (v, blk, ' when %s' % c if c else ''))
                    if parts:
                        rows.append({'at': None, 'kind': 'select', 'text': '%s = %s' % (sm.group(1), ' | '.join(parts)), 'when': None})
            continue
        own = None
        cp = CONDPFX.match(s)
        if cp:      # `if (C) return ...` / `if (C) tail ...`: a row with its own condition innermost
            own, s = '(%s)' % cp.group(1), cp.group(2)
        c = CALL.match(s)
        if c:
            args = [arg_text(lines, a) for a in split_args(c.group(3))]
            add(at, 'call', '%s(%s)' % (c.group(2), ', '.join(args)), i, own)
            continue
        v = VCALL.match(s)
        if v:
            off = int(v.group(3))
            args = [arg_text(lines, a) for a in split_args(v.group(4))]
            add(at, 'vcall', 'slot %s on %s(%s)' % (off // 4 if off % 4 == 0 else '+%d' % off, v.group(2), ', '.join(args)), i)
            continue
        ic = ICALL.match(s)
        if ic:
            add(at, 'call', ic.group(2), i)
            continue
        st = STORE.match(s)
        if st:
            add(at, 'store', '[%s] = %s (%s)' % (st.group(1), phi_text(lines, st.group(2)) if PHINAME.match(st.group(2)) else st.group(2), st.group(3)), i)
            continue
        sw = SWITCH.match(s)
        if sw:
            add(at, 'switch', 'on %s: %s' % (sw.group(1), ', '.join('%d -> %s' % (k, t) for k, t in enumerate(sw.group(2).split()))), i)
            continue
        if re.match(r'^return\b', s):
            add(at, 'return', ', '.join(arg_text(lines, p) for p in split_args(s[len('return'):])), i, own)
    addrs = set()
    for l in lines:
        t = re.sub(r'\[0x8[23][0-9A-F]{6}\]', '', l)       # a direct global read `[0x...]` is a scalar, not a table
        for m in ADDR.finditer(t):
            a = int(m.group(1), 16) if m.group(1) else int(m.group(2))
            if 0x82000000 <= a < 0x84000000:       # the decimal form spans 2.1e9 .. 2.3e9: only the image's 0x82 / 0x83 range is a table
                addrs.add(a)
    return rows, sorted(addrs)


# ---------------------------------------------------------------- the world around the functions
class World:
    def __init__(self):
        self.units_funcs, self.unit_of, self.vts = set(), {}, set()
        try:
            self.unit_of = {f: u for f, u in ro('units.s1.db').execute('select func, unit_id from units')}
            self.units_funcs = set(self.unit_of)
            self.vts = {r[0] for r in ro('fields.s2.db').execute('select vt from vtables')}
        except sqlite3.Error:
            pass
        self.join = None
        try:
            import qdrops
            self.join = qdrops.Join()
        except Exception:    # noqa: BLE001 - the names are a courtesy; the rows do not need them
            pass

    def info(self, fn):
        a = int(fn[4:], 16)
        name = None
        if self.join is not None:
            name = self.join.info(a).get('name')
        return name, self.unit_of.get(a)


def words_of(addrs, world, threads=6):
    """{addr: 'w w w ...'} the first 8 words, a word that is a function entry named"""
    need = sorted(addrs)
    out = {}
    for a, t in zip(need, qmulti(['words 0x%08X 8' % a for a in need], threads)):
        ws = [int(m.group(1), 16) for m in re.finditer(r'^0x[0-9A-F]{8}: 0x([0-9A-F]{8})', t, re.M)]
        out[a] = ' '.join('sub_%08X' % w if w in world.units_funcs else '0x%X' % w for w in ws) if ws else None
    return out


def build_functions(fns, threads=6, world=None, paths=True):
    """-> {fn: {name, unit, rows, tables:[{addr, words}]}}"""
    world = world or World()
    texts = qmulti(['decomp %s' % f for f in fns], threads)
    res, tab = {}, set()
    for f, t in zip(fns, texts):
        if not t.strip() or not HDR_OK(t):
            continue
        rows, addrs = parse(t, paths)
        addrs = [a for a in addrs if a not in world.units_funcs and a not in world.vts][:TABLE_MAX]
        tab.update(addrs)
        name, unit = world.info(f)
        res[f] = {'name': name, 'unit': unit, 'rows': rows, 'tables': [{'addr': '0x%08X' % a} for a in addrs]}
    ws = words_of(tab, world, threads)
    for d in res.values():
        for t in d['tables']:
            t['words'] = ws.get(int(t['addr'], 16))
    return res


def HDR_OK(t):
    return bool(qlisting.HDR.match(t.splitlines()[0])) if t.strip() else False


# ---------------------------------------------------------------- text
def row_line(r):
    at = r['at'] or '  '
    when = ' when %s' % r['when'] if r.get('when') else ''
    return '%s %s %s%s' % (at, r['kind'], r['text'], when)


def table_line(t):
    return 'table %s: %s' % (t['addr'], t.get('words') or '(no words)')


def pick_rows(rows, cap):
    """at most cap rows: effects other than stores first (listing order kept), stores fill what is left"""
    keep = [i for i, r in enumerate(rows) if r['kind'] != 'store'][:cap]
    keep += [i for i, r in enumerate(rows) if r['kind'] == 'store'][:max(0, cap - len(keep))]
    return [rows[i] for i in sorted(keep)]


def chunk_body(fn, d):
    who = '%s%s' % (' db name %s' % d['name'] if d.get('name') else ' no db name', ', unit %s' % d['unit'] if d.get('unit') is not None else ', no unit')
    body = ['%s branches [C tool]: what the function does, one row per effect with the if blocks around it (+m earlier exits = returns / gotos that can skip it), read off the blind listing;%s' % (fn, who)]
    shown = pick_rows(d['rows'], CHUNK_ROWS)
    body += [row_line(r) for r in shown]
    if len(d['rows']) > len(shown):
        body.append('(+%d more rows: q branches %s)' % (len(d['rows']) - len(shown), fn))
    body += [table_line(t) for t in d.get('tables', [])]
    return body


def fact_chunks(path):
    """q fact kind `branch`: [(heading, line, [lines])], one per function"""
    try:
        with open(path, encoding='utf-8') as f:
            d = json.load(f)
    except (OSError, ValueError) as e:
        print('q fact: WARNING cannot read %s (%s): left out of the index' % (path, e), file=sys.stderr)
        return []
    return [('%s branches [C tool]' % fn, k + 1, chunk_body(fn, fd)) for k, (fn, fd) in enumerate(sorted(d.get('funcs', {}).items())) if fd.get('rows') or fd.get('tables')]


# ---------------------------------------------------------------- the store
def load_store():
    """the store when it exists and its stamp is this code's, else None"""
    try:
        with open(store_path(), encoding='utf-8') as f:
            d = json.load(f)
    except (OSError, ValueError):
        return None
    return d if d.get('version') == VERSION and d.get('stamp') == code_stamp() else None


def pass_functions(rx):
    u = ro('units.s1.db')
    ids = {x for s, x in ro('read.s2.db').execute('select system, unit_id from system_unit') if re.match(rx, s)}    # the units qfieldpass.units takes
    fns = []
    for uid in sorted(ids):
        fns += [nm(f) for (f,) in u.execute('select func from units where unit_id=?', (uid,))]
    return sorted(set(fns))


def nm(a):
    return 'sub_%08X' % a


def run_pass(rx, jobs, write=True):
    t0 = time.time()
    fns = pass_functions(rx)
    res = build_functions(fns, jobs)
    secs = time.time() - t0
    nrows = sum(len(d['rows']) for d in res.values())
    data = {'version': VERSION, 'stamp': code_stamp(), 'built': time.strftime('%Y-%m-%d %H:%M:%S'), 'systems': rx, 'functions_asked': len(fns),
            'secs': round(secs, 1), 'funcs': res}
    size = 0
    if write:
        p = store_path()
        os.makedirs(os.path.dirname(p), exist_ok=True)
        tmp = '%s.%d.tmp' % (p, os.getpid())
        with open(tmp, 'w', encoding='utf-8') as f:
            json.dump(data, f)
        os.replace(tmp, p)
        size = os.path.getsize(p)
    print('pass %s: %d functions asked, %d read, %d rows, %d tables, %.0f s, store %s (%.1f MB)' % (
        rx, len(fns), len(res), nrows, sum(len(d['tables']) for d in res.values()), secs, STORE_NAME if write else 'not written', size / 1e6))
    return data


def store_warning(path):
    """q fact: one line when the store is missing or stale, None when fresh. q fact never builds it (the pass takes ~2 min and q fact
    runs inside the 15 s probe-pack hook); the head of the file holds version and stamp (json.dump keeps the key order)"""
    how = 'py -I tools\\q\\qbranches.py --pass render100, ~2 min'
    try:
        with open(path, encoding='utf-8') as f:
            head = f.read(400)
    except OSError:
        return 'branch rows left out: %s is not built (%s)' % (STORE_NAME, how)
    m = re.search(r'"version": (\d+), "stamp": "(\w+)"', head)
    if not m or int(m.group(1)) != VERSION or m.group(2) != code_stamp():
        return 'branch rows read from a stale %s (built by older code; rebuild: %s)' % (STORE_NAME, how)
    return None


def unit_functions(uid):
    return [nm(f) for (f,) in ro('units.s1.db').execute('select func from units where unit_id=? order by func', (uid,))]


# ---------------------------------------------------------------- selftest
FIXTURE = """sub_82000000  0x82000000  size 64 (16 insns)  listing generated/x.cpp:1
fields read:    -

@82000000  [listing :2]
  +10  call#10 sub_82000100(r3=in_r3)
if (ret#10 != 0) {   // +14, skips to @82000040
  @82000018  [listing :4]
  if ([in_r3+25] >=u 128) {   // +18, else @82000030
    @82000020  [listing :6]
      +20  call#20 sub_82000200(r3=in_r3+80, r4=7)
      +24  [in_r3+80] = 0x3F800000  (u32)
  }
}
@82000040  [listing :9]
  +40  return r3=ret#10
"""


# S112 BRANCHES review: a row after a do-while inside an if, a row in an else beside a then-branch that returns, a conditional
# return / tail, the selects of an if-triangle and of a conditional goto (every source edge known), and the earlier exits.
FIXTURE2 = """sub_82100000  0x82100000  size 160 (40 insns)  listing generated/x.cpp:1
fields read:    -

@82100000  [listing :2]
  +4  if ([in_r3+4] == 0) return r3=0
  +8  call#8 sub_82100800(r3=in_r3)
if ([in_r3+8] != 0) {   // +C, else @82100040
  @82100010  [listing :4]
  do {
    @82100018  [listing :5]  (loop head; back edge from @82100018)
      +18  call#18 sub_82100900(r3=in_r3)
  } while (ret#18 != 0);   // +1C
  @82100020  [listing :6]
    +20  call#20 sub_82100A00(r3=in_r3)
    +24  return r3=1
} else {
  @82100040  [listing :8]
    +40  call#40 sub_82100B00(r3=in_r3)
}   // join @82100050
@82100050  [listing :9]
  +50  r11 = u32 [in_r3+16]
if ([in_r3+16] <=u 5) {   // +54, skips to @82100070
  @82100060  [listing :10]
    +60  call#60 sub_82100D00(r3=in_r3)
}
@82100070  [listing :11]
  r10@82100070 = one of: @82100060 7, @82100050 9
  +70  call#70 sub_82100C00(r3=r10@82100070)
  +74  if ([in_r3+20] <=u 9) goto @82100090
@82100080  [listing :12]
  +80  [in_r3+24] = 1  (u32)
@82100090  [listing :13]
  r9@82100090 = one of: @82100070 3, @82100080 4
  +90  if ([in_r3+28] != 0) tail sub_82100E00(r3=in_r3)
  +94  return r3=2
"""

# the shape of sub_82BBAA50 +B4: the value -17 reaches the join on BOTH edges of the goto (the fall-through passes an empty join
# block @82300020), 0x1111111 only through the skip edge to that empty block: no source edge is known exactly -> no select row
FIXTURE3 = """sub_82300000  0x82300000  size 48 (12 insns)  listing generated/x.cpp:1
fields read:    -

@82300000  [listing :2]
  +4  r31 = u32 [in_r3+20]
if ([in_r3+20] <=u 0x1111111) {   // +8, skips to @82300020
  @82300010  [listing :3]
    +10  if (([in_r3+20] * 240) <=u -17) goto @82300024
}
@82300020  [listing :4]
@82300024  [listing :5]
  r10@82300024 = one of: @82300010 -17, @82300000 0x1111111
  r9@82300024 = one of: @82300010 1, @82300000 2, +3 more not shown: see listing :1-:9
  +24  call#24 sub_82300100(r9=r9@82300024, r10=r10@82300024)
  +28  return r3=0
"""


FIXTURE4 = """sub_82400000  0x82400000  size 48 (12 insns)  listing generated/x.cpp:1
fields read:    -

@82400000  [listing :1]
  +4  call#4 sub_82400100(r3=in_r3)
if ([ret#4] != 0) {   // +8, skips to @82400020
  @82400010  [listing :2]
    +10  call#10 sub_82400200(r3=ret#4)
}
@82400020  [listing :3]
  +20  call#20 sub_82400300(r3=in_r3)
  +24  if (ret#20 != 0) goto @82400020 (loop back)
  +28  call#28 sub_82400400(r3=in_r3)
  +2C  return r3=0
"""


def selftest_review(fails):
    rows, _a = parse(FIXTURE2)

    def one(kind, start):
        got = [r for r in rows if r['kind'] == kind and r['text'].startswith(start)]
        return got[0] if got else None

    def need(r, what, *parts, exact=None):
        if r is None:
            fails.append('%s: the row is missing' % what)
        elif exact is not None and r['when'] != exact:
            fails.append('%s: when is %r, want %r' % (what, r['when'], exact))
        elif any(p not in (r['when'] or '') for p in parts):
            fails.append('%s: when %r lacks %s' % (what, r['when'], [p for p in parts if p not in (r['when'] or '')]))

    need(one('call', 'sub_82100A00'), 'a call after a do-while inside an if keeps the if', '([in_r3+8] != 0)')
    need(one('call', 'sub_82100B00'), 'a call in the else (the then-branch return is exclusive, the +4 return is not)', '!([in_r3+8] != 0)', '(+1 earlier exit)')
    need(one('return', 'r3=0'), 'the conditional return at +4 is a row with its own condition', exact='([in_r3+4] == 0)')
    need(one('call', 'sub_82100800'), 'a call after a conditional return says an earlier exit can skip it', exact='(+1 earlier exit)')
    need(one('call', 'sub_82100E00'), 'the conditional tail call at +90 is a row with its own condition', '([in_r3+28] != 0)', '(+2 earlier exits)')
    sel = {r['text'].split(' = ', 1)[0]: r['text'] for r in rows if r['kind'] == 'select'}
    t = sel.get('r10@82100070', '')
    if '7 from @82100060 when ([in_r3+16] <=u 5)' not in t or '9 from @82100050 when !([in_r3+16] <=u 5)' not in t:
        fails.append('the if-triangle select names each value with its edge condition: %r' % t)
    t = sel.get('r9@82100090', '')
    if '3 from @82100070 when ([in_r3+20] <=u 9)' not in t or '4 from @82100080' not in t:
        fails.append('the conditional-goto select names the taken edge: %r' % t)
    rows4, _a = parse(FIXTURE4)      # a bare [ret#C] read (offset 0) as the if's condition; a loop back is no exit
    r = [x for x in rows4 if x['text'].startswith('sub_82400200')]
    if not r or r[0]['when'] != '([ret#4] != 0)   [ret#4 = sub_82400100]':
        fails.append('a call under if ([ret#4] != 0): %r' % (r[0]['when'] if r else None))
    r = [x for x in rows4 if x['text'].startswith('sub_82400400')]
    if not r or r[0]['when'] is not None:
        fails.append('a call after a loop-back goto carries no exit: %r' % (r[0]['when'] if r else None))
    rows3, _a = parse(FIXTURE3)
    s3 = [r['text'] for r in rows3 if r['kind'] == 'select']
    if s3:
        fails.append('a select whose source edges are not known exactly (or whose phi is cut) is no row: %s' % s3)


def selftest(plant=None):
    fails = []
    for paths in (True,):
        rows, _a = parse(FIXTURE, paths=(plant != 'nopath'))
        calls = [r for r in rows if r['kind'] == 'call' and r['text'].startswith('sub_82000200')]
        if not calls:
            fails.append('fixture: the call to sub_82000200 is missing')
        else:
            c = calls[0]
            if not c['when']:
                fails.append('a conditional call (sub_82000200 under two ifs) has no condition')
            elif '>=u 128' not in c['when'] or 'ret#10 != 0' not in c['when'] or 'ret#10 = sub_82000100' not in c['when']:
                fails.append('the condition path of sub_82000200 is incomplete: %s' % c['when'])
        un = [r for r in rows if r['kind'] == 'call' and r['text'].startswith('sub_82000100')]
        if not un or un[0]['when']:
            fails.append('an unconditional call carries a condition')
        st = [r for r in rows if r['kind'] == 'store']
        if len(st) != 1 or not st[0]['when']:
            fails.append('the store under the if has no condition')
    if plant != 'nopath':
        selftest_review(fails)
    for f in fails:
        print('FAIL ' + f)
    print('qbranches selftest: ' + ('FAILED %d' % len(fails) if fails else 'ok') + (' (planted: %s)' % plant if plant else ''))
    return 1 if fails else 0


# ---------------------------------------------------------------- main
def main(argv):
    import argparse
    ap = argparse.ArgumentParser(prog='q branches', description='what a function does, one row per effect with its condition path [C tool]')
    ap.add_argument('fns', nargs='*')
    ap.add_argument('--fn', action='append', default=[])
    ap.add_argument('--unit', type=int)
    ap.add_argument('--pass', dest='pass_rx', metavar='RX')
    ap.add_argument('--jobs', type=int, default=2)
    ap.add_argument('--no-store', action='store_true')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--plant')
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest(a.plant)
    if a.pass_rx:
        run_pass(a.pass_rx, a.jobs, not a.no_store)
        return 0
    fns = [f if f.startswith('sub_') else 'sub_%s' % f.replace('0x', '').upper() for f in a.fns + a.fn]
    if a.unit is not None:
        fns += unit_functions(a.unit)
    if not fns:
        raise BranchesError('give sub_X, --fn sub_X, --unit ID or --pass render100')
    st = load_store() or {'funcs': {}}
    got = {f: st['funcs'][f] for f in fns if f in st['funcs']}
    miss = [f for f in fns if f not in got]
    if miss:
        got.update(build_functions(miss, min(a.jobs, 6)))
    import qblind
    if qblind.on():      # S115 QBLIND: the store and qdrops.Join carry the db name; a blind call prints none
        got = {f: dict(d, name=qblind.withheld('db name')) for f, d in got.items()}
    if a.json:
        print(json.dumps({f: got[f] for f in fns if f in got}, indent=1))
        return 0
    rc = 0
    for f in fns:
        d = got.get(f)
        if d is None:
            print('%s: no listing' % f)
            rc = 1
            continue
        print('%s branches [C tool]  (%s, unit %s)' % (f, d.get('name') or 'no db name', d.get('unit') if d.get('unit') is not None else '-'))
        import qcallgloss
        for r in d['rows']:
            print('  ' + qcallgloss.gloss(row_line(r)))      # S112 ALLOCGLOSS: printed rows only; row_line stays bare
        for t in d.get('tables', []):
            print('  ' + table_line(t))
        if not d['rows']:
            print('  (no call / store / return row)')
    return rc


if __name__ == '__main__':
    for _s in (sys.stdout, sys.stderr):
        try:
            _s.reconfigure(errors='replace')
        except (AttributeError, ValueError):
            pass
    try:
        sys.exit(main(sys.argv[1:]))
    except BranchesError as e:
        print('q branches: %s' % e, file=sys.stderr)
        sys.exit(2)
