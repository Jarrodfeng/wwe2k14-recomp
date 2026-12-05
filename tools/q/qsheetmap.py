r"""qsheetmap (S112 lane SHEETFIX): the three blocks a code-first sheet carries besides the decomp, and the blind view of a sheet.

    used by qreadcodefirst.build (the sheets of `q read pick --units / --from / --weak ... --decomp N --code-first`)
    py -I tools\q\qsheetmap.py --check DIR [--units 4,5,76] [--plant noindex]     every member of each unit is on its sheet; exit 1 when one is not
    selftest: py -I tools\q\qsheetmap_selftest.py [--plant noindex|nocond|noobj]

Why: the RENDER100 deep pilot failed its blind audit 3 of 3 PARTLY (out\readaudit\r100deep.pilot_grades.json):
  unit 76  the sheet decompiled the 6 biggest functions only; ~20 others (the physical-memory window allocator) were on no line, so the reading left them out;
  unit 5   two constant writes that only one branch makes were read as made under both techniques (the scope was only in the decomp's indentation);
  unit 4   a 16-slot table was hung on the wrong object, and a second table (another global) was missed: no line said which function makes which global.
Blocks (all inside the decomp block, before the facts line, so a reader cites them like the decomp):
  writes by condition   per decompiled function, before its `body:` line: the `q branches` rows ([C tool], qbranches.py) of the SHOWN body (the cut tail has its
                        own outline, qreadoutline.py) that store, or call with a constant / global argument, grouped by the condition path they sit under; only the
                        constant / global arguments are kept. A partial path (`(+k outer)` / `(+m earlier exits)`: q branches names the innermost two ifs, and a
                        switch arm or goto arm is only an earlier exit) is grouped per basic block `@X` of the shown body, never across blocks (review: two
                        switch arms carry the same partial text, sub_82273450)
  index                 EVERY member function, one row each (`=` marks one decompiled above): size, q branches row count, callees, globals read / written
                        (`>` = through the pointer held at the global, `[i]` = indexed from it), strings; grouped into clusters joined by member calls and by
                        globals shared by at most HUB members, so a reader names each cluster as a subsystem
  objects               each global the members write, dereference as a pointer, or that any game function stores directly (fields.s2.db, root K): the
                        members that read / write / go through it, and the functions that store it with the value they store (a call chain is followed through
                        ret#: `sub_A(sub_B(336))`; a store of `in_r3` is shown as `r3 (callers pass: ..)`, the r3 each caller hands the storer); the innermost
                        constant is the size argument when that call allocates
Blind (blind_ctx, used by qsheet.build under q's one switch qblind.on(): `q sheet N --blind`, `q read pick ... --code-first --blind`): the sheet context with no db
name, no pattern / relation tag, no stored reading (qsheet then reads no read store), and anchors without our hook file / mid-asm hook names (that our code hooks
a function stays); the game's own names (strings, name tables) stay, as qblind.py keeps them.
Every source is read blind: decomp text with raw names and no fact card, branch rows (blind by construction), the index, fields.s2.db.
"""
import bisect
import collections
import copy
import os
import re
import sys
import types

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

HUB = 8                 # a global shared by more members than this joins no cluster (a hub would merge the unit into one)
HELPER = 4              # a member called by more members than this joins none of its callers
WIN = 12                # two members join only when at most WIN members lie between them in address order (a unit is laid out by source file)
COND_ROWS = 16          # rows of the writes-by-condition list of one function
ROW_CALLEES = 3
ROW_STRS = 2
OBJ_STORERS = 3         # makers shown per object
OBJ_SCAN = 8            # storers read per object (the store index can list many)
LO, HI = 0x82000000, 0x84000000
GLOB = re.compile(r'0x([0-9A-Fa-f]{8})\b|(?<![0-9A-Za-z_#@])(\d{10})(?![0-9A-Za-z_])')
NUM = re.compile(r'^-?(0x[0-9A-Fa-f]+|\d+)(\.\d+)?$')
HEAD = re.compile(r'^-- sub_([0-9A-Fa-f]{8}) \(\d+ B\)')
LABEL = re.compile(r'^\s*@([0-9A-Fa-f]{8})\s')          # a basic block's label line in a decomp body
PARTIAL = re.compile(r'\(\+\d+ (?:outer|earlier exits?)\)')      # q branches' marks of a condition path that does not name every condition
INDEX_HEAD = 'index of every function of the unit'
OBJ_HEAD = 'objects'
COND_HEAD = 'writes by condition'


def blind_ctx(c):
    """the qsheet context with our labels off: no db names / systems, no pattern or clone tags (the game's own names stay)"""
    b = copy.copy(c)
    b.db, b.dbsys, b.pat, b.prel = {}, {}, {}, {}
    b.named = sorted(set(c.game))
    hf, mids = c.hooks()        # our hook files (gpu_window_overflow.h on unit 76's window alloc) and mid-asm names are our labels: the hook itself stays
    b._hooks = ({f: ['(ours)'] for f in hf}, [(a, '(ours)') for a, _n in mids])
    return b


def globals_in(s):
    """[(address, kind)] the image addresses in an address expression: kind '' = the global itself, '>' = the object its word points to, '[i]' = indexed from it"""
    out = []
    for m in GLOB.finditer(s or ''):
        a = int(m.group(1), 16) if m.group(1) else int(m.group(2))
        if not LO <= a < HI:
            continue
        st, en = m.span()
        if st > 0 and s[st - 1] == '[' and en < len(s) and s[en] == ']':
            k = '>'
        elif s.strip() == m.group(0):
            k = ''
        else:
            k = '[i]'
        out.append((a, k))
    return out


def gname(a):
    return '0x%08X' % a


class Facts:
    """per function: the decomp summary (calls, globals read / written), the branch rows, strings; every source read once"""

    def __init__(self, ctx, con=None, store=None, live=None):
        import qreaddeep
        self.ctx, self.con = ctx, con or qreaddeep.connect()
        self._store = store
        self._live = live
        self.memo, self.rmemo = {}, {}

    def store(self):
        if self._store is None:
            import qbranches
            self._store = (qbranches.load_store() or {'funcs': {}})['funcs']
        return self._store

    def info(self, a):
        if a not in self.memo:
            import qdecomp
            d = {'calls': collections.Counter(), 'r': collections.defaultdict(set), 'w': collections.defaultdict(set), 'consts': [], 'err': None}
            try:
                s = qdecomp.decompile(self.con, a)['summary']
                for k, v in s['calls'].items():
                    m = re.match(r'sub_([0-9A-Fa-f]{8})$', k)
                    if m:
                        d['calls'][int(m.group(1), 16)] += v
                for rw in ('reads', 'writes'):
                    for x in s[rw]:
                        for g, k in globals_in(x['addr']):      # a write `[[G]+N]` is kind '>': it writes the object G points to
                            d['w' if rw == 'writes' else 'r'][g].add(k)
                for g in s.get('globals') or []:
                    for ga, k in globals_in(g):
                        if ga not in d['r'] and ga not in d['w']:
                            d['r'][ga].add(k)
                d['consts'] = list(s.get('consts') or [])
            except qdecomp.DecompError as e:
                d['err'] = str(e)
            self.memo[a] = d
        return self.memo[a]

    def rows(self, a):
        """the q branches rows of a function (the store, else read in process from the blind decomp text); None when it has no listing"""
        if a not in self.rmemo:
            fn = 'sub_%08X' % a
            st = self.store()
            if fn in st:
                self.rmemo[a] = st[fn]['rows']
            elif self._live is not None:
                self.rmemo[a] = self._live(a)
            else:
                self.rmemo[a] = live_rows(self.con, a)
        return self.rmemo[a]

    def strings(self, a):
        return [t for (t,) in self.ctx.ix.execute('select s.text from strrefs r join strings s on s.addr=r.addr where r.func=? order by r.addr', (a,)) if t]

    def size(self, a):
        r = self.ctx.ix.execute('select size from funcs where addr=?', (a,)).fetchone()
        return r[0] if r else 0

    def storers(self, g):
        """the functions of the whole game that store the global's word directly (fields.s2.db root K)"""
        try:
            return [f for (f,) in self.ctx.fd.execute("select distinct r.func from rows r join roots o on o.id=r.root where o.text='K' and r.off=? and r.rw='W' order by r.func", (g,))]
        except Exception:      # noqa: BLE001 - a context without fields.s2.db: the members' own writes still name storers
            return []

    def callers(self, a):
        return [r[0] for r in self.con.execute("select distinct src from edges where dst=? and kind in ('call','tail') order by src", (a,))]


def live_rows(con, a):
    import qbranches
    import qdecomp
    try:
        t = qdecomp.run(con, a, types.SimpleNamespace(fields=False, callers=0, no_cache=False, json=False, raw_names=True, range=None, facts='none'))
    except qdecomp.DecompError:
        return None
    return qbranches.parse(t)[0]


# ---------------------------------------------------------------- writes by condition
def at_of(r):
    m = re.match(r'^\+([0-9A-Fa-f]+)$', (r.get('at') or '').strip())
    return int(m.group(1), 16) if m else None


def keep_arg(v):
    return bool(NUM.match(v.strip())) or bool(globals_in(v))


def cond_row(r):
    """the short text of a row the list keeps, or None: a store, or a call / vcall with a constant / global argument (only those arguments)"""
    import qlisting
    t = r['text']
    if r['kind'] == 'store':
        m = re.match(r'^\[(.*)\] = (.*) \((\w+)\)$', t)
        tgt, val = (m.group(1), m.group(2)) if m else (t, '')
        if not (NUM.match(val.strip()) or globals_in(tgt) or globals_in(val)):
            return None
        return '[%s]=%s' % (tgt[:48], val[:40])
    if r['kind'] in ('call', 'vcall'):
        m = re.match(r'^(.*?)\((.*)\)$', t)
        if not m:
            return None
        args = [x for x in qlisting.split_args(m.group(2)) if '=' in x and keep_arg(x.split('=', 1)[1])]
        if not args:
            return None
        return '%s(%s)' % (m.group(1), ', '.join(a[:40] for a in args))
    return None


def block_at(blocks, addr):
    """the start of the basic block holding addr: the last label at or before it (None when none is known)"""
    if not blocks or addr is None:
        return None
    i = bisect.bisect_right(blocks, addr) - 1
    return blocks[i] if i >= 0 else None


def body_blocks(lines):
    """{function address: [block start]} the `@X` labels of each decompiled function's shown body"""
    out, cur, body = {}, None, False
    for ln in lines:
        m = HEAD.match(ln)
        if m:
            cur, body = int(m.group(1), 16), False
            out[cur] = []
            continue
        if cur is None:
            continue
        if ln.startswith('  body:'):
            body = True
            continue
        b = LABEL.match(ln) if body else None
        if b:
            out[cur].append(int(b.group(1), 16))
    return {a: sorted(v) for a, v in out.items()}


def cond_lines(fn, rows, last=None, cap=COND_ROWS, blocks=None, base=None):
    """the writes-by-condition lines of one function: rows up to `last` (the last shown body offset; None = all), grouped by condition path; a partial
    path's rows by path AND basic block (blocks: the body's block starts, base: the function's address; a row whose block is not known stays alone)"""
    if rows is None:
        return ['  %s: no q branches rows (py tools\\q\\q.py branches %s)' % (COND_HEAD, fn)]
    groups, label, order, n = {}, {}, [], 0
    for r in rows:
        a = at_of(r)
        if last is not None and (a is None or a > last):
            continue
        t = cond_row(r)
        if t is None:
            continue
        n += 1
        if n > cap:
            continue
        key = re.sub(r'\s+\[[^\]]*\]$', '', r.get('when') or '').strip() or 'always'
        gk, lab = key, key if key == 'always' else 'when ' + key
        if PARTIAL.search(key):     # the path does not name every condition: rows of two blocks with this text may sit in two arms
            blk = block_at(blocks, base + a if base is not None and a is not None else None)
            gk = (key, blk if blk is not None else r.get('at'))
            if blk is not None:
                lab = 'when %s, block @%08X' % (key, blk)
        if gk not in groups:
            groups[gk] = []
            label[gk] = lab
            order.append(gk)
        groups[gk].append('%s %s' % (r.get('at') or '', t))
    if not n:
        return []
    out = ['  %s (q branches rows%s: stores, and calls with their constant / global arguments only; `always` = no if around it and no earlier exit; '
           'a path with `(+k outer)` / `(+m earlier exits)` is partial: one line per basic block @X):' % (COND_HEAD, ' of the shown body' if last is not None else '')]
    for k in order:
        out.append('    %s: %s' % (label[k], ' | '.join(groups[k])))
    if n > cap:
        out.append('    (+%d more rows: py tools\\q\\q.py branches %s)' % (n - cap, fn))
    return out


def add_conditions(deep, facts):
    """the deep block text with the writes-by-condition list before each decompiled function's `body:` (or body-omitted) line"""
    import qreadoutline
    lines = deep.split('\n')
    last = {fn: after for _i, fn, after, _ind in qreadoutline.cut_points(lines)}
    blocks = body_blocks(lines)
    out, cur = [], None
    for ln in lines:
        m = HEAD.match(ln)
        if m:
            cur = int(m.group(1), 16)
        if cur is not None and (ln.startswith('  body:') or ln.startswith('  body omitted')):
            fn = 'sub_%08X' % cur
            out += cond_lines(fn, facts.rows(cur), last.get(fn), blocks=blocks.get(cur), base=cur)
            cur = None
        out.append(ln)
    return '\n'.join(out)


# ---------------------------------------------------------------- index + clusters
def members_of(ctx, uid):
    return [r[0] for r in ctx.units.execute('select func from units where unit_id=? order by func', (uid,))]


def gl_text(d):
    """r:G,G w:G (the kinds as suffixes)"""
    def one(m):
        return ' '.join(gname(g) + ''.join(sorted(k for k in ks if k)) for g, ks in sorted(m.items()))
    bits = []
    if d['r']:
        bits.append('r:' + one(d['r']))
    if d['w']:
        bits.append('w:' + one(d['w']))
    return ' '.join(bits)


def clusters(mem, facts):
    """[[addr]] the members joined by member calls and by globals shared by 2..HUB members; with the ties of each cluster"""
    par = {a: a for a in mem}

    def find(a):
        while par[a] != a:
            par[a] = par[par[a]]
            a = par[a]
        return a

    def join(a, b):
        ra, rb = find(a), find(b)
        if ra != rb:
            par[max(ra, rb)] = min(ra, rb)
    pos = {a: i for i, a in enumerate(sorted(mem))}
    users = collections.defaultdict(set)
    callers = collections.defaultdict(set)
    for a in mem:
        d = facts.info(a)
        for b in d['calls']:
            if b in pos and b != a:
                callers[b].add(a)
        for g in set(d['r']) | set(d['w']):
            users[g].add(a)

    def near(a, b):
        return abs(pos[a] - pos[b]) <= WIN
    ncall = collections.Counter()
    for b, cs in callers.items():
        if len(cs) > HELPER:        # a helper many members call (a lock, a copy) ties none of them together
            continue
        for a in cs:
            if near(a, b):
                join(a, b)
    shared = {g: us for g, us in users.items() if 2 <= len(us) <= HUB}
    for g, us in shared.items():
        us = sorted(us)
        for x, y in zip(us, us[1:]):
            if near(x, y):
                join(x, y)
    for b, cs in callers.items():
        for a in cs:
            if find(a) == find(b):
                ncall[find(a)] += 1
    groups = collections.defaultdict(list)
    for a in mem:
        groups[find(a)].append(a)
    ties = {}
    for r, fs in groups.items():
        fset = set(fs)
        gs = sorted((g for g, us in shared.items() if us <= fset), key=lambda g: (-len(shared[g]), g))
        ties[r] = (gs, ncall[r])
    return [sorted(fs) for _r, fs in sorted(groups.items())], {min(fs): ties[r] for r, fs in groups.items()}


def index_row(a, facts, decomped):
    d = facts.info(a)
    rows = facts.rows(a)
    bits = ['sub_%08X' % a, '%dB' % facts.size(a), 'br%s' % (len(rows) if rows is not None else '?')]
    if a in decomped:
        bits.append('= decompiled above')
        return '  ' + ' '.join(bits)
    if d['err']:
        bits.append('(no decomp: %s)' % d['err'][:60])
    cs = sorted(d['calls'], key=lambda b: (-d['calls'][b], b))
    if cs:
        bits.append('c:' + ' '.join('sub_%08X' % b for b in cs[:ROW_CALLEES]) + (' +%d' % (len(cs) - ROW_CALLEES) if len(cs) > ROW_CALLEES else ''))
    g = gl_text(d)
    if g:
        bits.append(g)
    ss = [x.replace('\\', '\\\\').replace('\n', '\\n').replace('\r', '\\r').replace('\t', '\\t') for x in facts.strings(a)]     # one row = one line
    if ss:
        bits.append('s:' + ' '.join('"%s"' % (x[:24] + ('..' if len(x) > 24 else '')) for x in ss[:ROW_STRS]) + (' +%d' % (len(ss) - ROW_STRS) if len(ss) > ROW_STRS else ''))
    return '  ' + ' '.join(bits)


def index_lines(mem, facts, decomped):
    cl, ties = clusters(mem, facts)
    multi = [c for c in cl if len(c) > 1]
    lone = [c[0] for c in cl if len(c) == 1]
    out = ['%s (%d functions; `=` = decompiled above; one row: size, `br` q branches rows, `c:` callees, `r:` / `w:` globals read / written (`>` through the '
           'pointer held there, `[i]` indexed from it), `s:` strings). NAME EVERY CLUSTER: it is a subsystem of the unit:' % (INDEX_HEAD, len(mem))]
    for k, c in enumerate(multi, 1):
        gs, nc = ties[min(c)]
        why = []
        if gs:
            why.append('shared ' + ' '.join(gname(g) for g in gs[:4]) + (' +%d' % (len(gs) - 4) if len(gs) > 4 else ''))
        if nc:
            why.append('%d member calls' % nc)
        out.append(' cluster %d: %d functions sub_%08X..sub_%08X, %d B (%s):' % (k, len(c), c[0], c[-1], sum(facts.size(a) for a in c), '; '.join(why) or 'joined'))
        out += [index_row(a, facts, decomped) for a in c]
    if lone:
        out.append(' alone (no member call and no global shared by 2..%d members ties it to a member within %d places): %d functions:' % (HUB, WIN, len(lone)))
        out += [index_row(a, facts, decomped) for a in lone]
    return out


# ---------------------------------------------------------------- objects
def chase(rows, h, depth=0):
    """the call chain behind ret#h in a function's rows: 'sub_A(sub_B(336))' (None when the call is not a row)"""
    r = next((x for x in rows or [] if x['kind'] == 'call' and at_of(x) == int(h, 16)), None)
    if r is None:
        return None
    m = re.match(r'^(sub_[0-9A-Fa-f]{8})\((.*)\)$', r['text'])
    if not m:
        return r['text'][:40]
    return '%s(%s)' % (m.group(1), value(rows, r3_of(m.group(2)), depth + 1))


def r3_of(args):
    import qlisting
    return next((x.split('=', 1)[1] for x in qlisting.split_args(args) if x.startswith('r3=')), '')


def value(rows, v, depth=0):
    """a stored / passed value in words: a constant as is, ret#H as its call chain, a phi `rN@X{a | b}` as its ret# chains, else clipped"""
    v = (v or '').strip()
    if NUM.match(v):
        return v
    hs = list(dict.fromkeys(re.findall(r'ret#([0-9A-Fa-f]+)\b', v)))
    if hs and depth < 3:
        ch = [chase(rows, h, depth) for h in hs[:2]]
        ch = [c for c in ch if c]
        if ch:
            return ' | '.join(ch)
    return v[:28] + ('..' if len(v) > 28 else '') if v else '..'


def store_vals(g, s, facts):
    """[value] what storer s stores into the global's word (a store of in_r3: the r3 its first callers pass, a constructor's `this` or a setter's argument)"""
    rows = facts.rows(s)
    vals = []
    for r in rows or []:
        if r['kind'] != 'store':
            continue
        m = re.match(r'^\[(0x[0-9A-Fa-f]{8})\] = (.*) \((\w+)\)$', r['text'])
        if not m or int(m.group(1), 16) != g:
            continue
        v = m.group(2).strip()
        if v == 'in_r3':
            made, cl = [], facts.callers(s)
            for c in cl[:2]:
                for cr in facts.rows(c) or []:
                    cm = re.match(r'^sub_%08X\((.*)\)$' % s, cr['text']) if cr['kind'] == 'call' else None
                    if cm:
                        made.append('sub_%08X: %s' % (c, value(facts.rows(c), r3_of(cm.group(1)))))
            cs = facts.info(s)['consts']
            v = 'r3 (callers pass: %s%s)%s' % (', '.join(made) or 'no caller found', '; +%d more callers' % (len(cl) - 2) if len(cl) > 2 else '',
                                              '; consts ' + ' '.join(cs[:4]) if cs else '')
        else:
            v = value(rows, v)
        if v not in vals:
            vals.append(v)
    return vals


def store_text(g, ss, facts, n_all=None):
    """'made by sub_S [= chain], ..; cleared (= 0) by sub_T ..' for the storers ss of global g (n_all: how many there are when ss is a cut of them)"""
    made, clear = [], []
    for s in ss:
        vals = store_vals(g, s, facts)
        nz = [v for v in vals if v != '0']
        if nz or not vals:
            made.append('sub_%08X%s' % (s, ' [= %s]' % ' | '.join(nz[:3]) if nz else ''))
        else:
            clear.append('sub_%08X' % s)
    out = []
    if made:
        out.append('stored by ' + ', '.join(made[:OBJ_STORERS]) + (' +%d more' % (len(made) - OBJ_STORERS) if len(made) > OBJ_STORERS else ''))
    if clear:
        out.append('cleared (= 0) by ' + ' '.join(clear[:4]) + (' +%d' % (len(clear) - 4) if len(clear) > 4 else ''))
    if n_all is not None and n_all > len(ss):
        out.append('%d storers in all, the first %d read (members first)' % (n_all, len(ss)))
    return '; '.join(out)


def object_lines(mem, facts):
    use = collections.defaultdict(lambda: collections.defaultdict(set))       # g -> kind ('r' / 'w' / '>') -> {member}
    for a in mem:
        d = facts.info(a)
        for g, ks in d['r'].items():
            use[g]['>' if '>' in ks else 'r'].add(a)
        for g, ks in d['w'].items():
            use[g]['>' if ks == {'>'} else 'w'].add(a)        # a write only through [[G]+N] writes G's object, not G
    out = []
    for g in sorted(use):
        st = facts.storers(g)
        u = use[g]
        if not (u['w'] or u['>'] or st):
            continue
        sall = sorted(set(st) | {a for a in u['w'] if '' in facts.info(a)['w'].get(g, set())}, key=lambda s: (s not in mem, s))
        ss = sall[:OBJ_SCAN]
        parts = []
        for k, lab in (('r', 'read by'), ('w', 'written by'), ('>', 'through it')):
            if u[k]:
                fs = sorted(u[k])
                parts.append('%s %s' % (lab, ' '.join('sub_%08X' % f for f in fs[:4]) + (' +%d' % (len(fs) - 4) if len(fs) > 4 else '')))
        stx = store_text(g, ss, facts, len(sall)) if ss else 'no direct store found (indexed or set elsewhere)'
        out.append('  %s: %s; %s' % (gname(g), '; '.join(parts), stx))
    if not out:
        return []
    return ['%s (each global the members write or go through, or that a game function stores: who stores it and what; in `sub_A(sub_B(N))` the innermost N is '
            'the size argument when that call allocates). Hang every table / field on the object it belongs to:' % OBJ_HEAD] + out


# ---------------------------------------------------------------- the hook
def extend(ctx, uid, deep, decomped, facts=None):
    """qreadcodefirst.build's hook: the deep block text with the writes-by-condition lists, then the index and the objects blocks appended"""
    facts = facts or Facts(ctx)
    mem = members_of(ctx, uid)
    text = add_conditions(deep, facts).rstrip('\n')
    return text + '\n' + '\n'.join(index_lines(mem, facts, set(decomped)) + object_lines(mem, facts)) + '\n'


# ---------------------------------------------------------------- check
def strip_index(text):
    """the sheet without its index block (the planted twin of the check)"""
    lines, out, skip = text.split('\n'), [], False
    for ln in lines:
        if ln.startswith(INDEX_HEAD):
            skip = True
            continue
        if skip and (ln.startswith(' ') or not ln):
            continue
        skip = False
        out.append(ln)
    return '\n'.join(out)


def strip_blocks(text):
    """the sheet without any block this module adds (a size comparison with a sheet made before them)"""
    out, skip, cond = [], False, False
    for ln in strip_index(text).split('\n'):
        if ln.startswith(OBJ_HEAD + ' ('):
            skip = True
            continue
        if skip and ln.startswith('  '):
            continue
        skip = False
        if ln.startswith('  ' + COND_HEAD):
            cond = True
            continue
        if cond and ln.startswith('    '):
            continue
        cond = False
        out.append(ln)
    return '\n'.join(out)


def missing_members(text, mem):
    """the members whose address is on no line of the sheet's decomp block (a `-- sub_X` head or an index row)"""
    import qreadissued
    block = qreadissued.split_sheet(text)[1] or ''
    on = set()
    for ln in block.split('\n'):
        m = HEAD.match(ln) or re.match(r'^  sub_([0-9A-Fa-f]{8}) \d+B ', ln)
        if m:
            on.add(int(m.group(1), 16))
    return [a for a in mem if a not in on]


def main(argv):
    if '--check' not in argv:
        print(__doc__)
        return 2
    d = argv[argv.index('--check') + 1]
    import qsheet
    ctx = qsheet.Ctx()
    units = [int(x) for x in argv[argv.index('--units') + 1].split(',')] if '--units' in argv else \
        sorted(int(f[:-4]) for f in os.listdir(d) if re.fullmatch(r'\d+\.txt', f))
    bad = 0
    for u in units:
        with open(os.path.join(d, '%d.txt' % u), encoding='utf-8') as fh:
            t = fh.read()
        if '--plant' in argv and argv[argv.index('--plant') + 1] == 'noindex':
            t = strip_index(t)
        miss = missing_members(t, members_of(ctx, u))
        bad += bool(miss)
        print('%s unit %d: %d members, %d on no line%s' % ('ok  ' if not miss else 'FAIL', u, len(members_of(ctx, u)), len(miss),
                                                          (': ' + ' '.join('sub_%08X' % a for a in miss[:8])) if miss else ''))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
