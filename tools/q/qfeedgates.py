r"""qfeedgates (S111 FEEDGATES, RENDER100 close-out): the FEED BOUNDARY = every game function that WRITES data our renderer READS.

    py -I tools\q\qfeedgates.py [--out DIR] [--no-units]

RENDERGATES started from the draw side (D3D / XG callers, the record layer, the engine render module). This starts from OUR side:
  1. every guest read of ours, from three sources (each row says which one found it):
       qfeed   the rows of `q feed` (tools\q\qfeed.py: the FEED_DIRS files + the top-level files that include them), keyed by qfeedkey.py
       store   the OURS100 store (out\harness\index\ours.s1.db, tools\q\qoursdb.py): every file that holds a function with a guest-read shape
               (fn.guest: the guest memory base / an injected reader / an accessor / the memory view / a guest address in code) or the class
               CONSUMES, and that `q feed` does not scan: the same read scanner runs over it
       text    every other src file whose text names a guest-read primitive (GUEST_SIGNAL: GuestWordReadable, TranslateVirtual, GuestMem,
               ReadWord..., SafeRead32, GuestU32, LoadBE32 ...): the same scanner
  2. for each read the game's WRITERS, the method recorded per row:
       field-K    fields.s2.db: stores at the absolute address (root K)
       flow-W     flow index (qflow_db.py) ev kind W at atom K: a store whose constant base covers the word (an indexed store counts only at its base)
       flow-B     flow index ev kind B: a block copy whose destination is the constant K + delta and covers the word
       field-key  fields.s2.db: stores at +off of the row's struct key (qfeedkey.py: a vtable, a global root, a constructor)
     A read with no writer by these is `writer unknown` and stays in the table (never dropped): an unresolved base, an indexed read, a span (a
     host-copy dereference, a bulk copy, a physical read), a key with no store. `image data` = an absolute word with no store whose image word is
     non-zero (XEX data). `argument` = a hook register / forwarded parameter (the value is the caller's).
  3. FEEDGATES = the union of the known writers (the gate list `q read pick --callers-of @FILE` takes).
Also written: the candidate list (functions that write +OFF on ANY base, for the unknown rows with a constant offset: far too wide to gate, reported
as a size), the per-row table, and the units the gates add beyond RENDERGATES grouped by the RENDER100 page their neighbours sit on.
Rule 1: addresses and our own file:line only.
"""
import argparse
import collections
import os
import re
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qfeed   # noqa: E402
import qfeedkey   # noqa: E402

ROOT = qfeed.ROOT
GUEST_SIGNAL = re.compile(r'\b(?:GuestWordReadable|TranslateVirtual|GuestMem|virtual_membase|ReadGuest\w*|ReadWord\w*|SafeRead32|GuestU32|'
                          r'LoadBE32|LoadBe32|ReadFloatsBE|ReadPhys|PhysRead|read_word|read_bytes|read_mats)\b')
SPAN_KINDS = ('host_ptr', 'copy_deref', 'phys', 'span')
ARG_KINDS = ('reg', 'forward')
RESULTS = ('known', 'image data', 'writer unknown', 'span', 'argument', 'n/a')
FLOW_B_REACH = 0x10000
SRC_SKIP = re.compile(r'(_test\.cpp|_selftest\.\w+|/tests?/)$|_test\.|selftest')


def hx8(a):
    return '%08X' % a


class Resolver:
    """the writers of one read: fields.s2.db (fcon, an open connection) + the flow index (flow, an open connection or None)"""

    def __init__(self, fcon, flow, ix):
        self.fcon, self.flow, self.ix = fcon, flow, ix
        r = fcon.execute("select id from roots where text='K'").fetchone()
        self.kid = r[0] if r else -1
        self.cache = {}

    def abs_writers(self, addr, width):
        """-> {func: set(method)} of the stores covering [addr, addr + width)"""
        key = (addr, width)
        if key in self.cache:
            return self.cache[key]
        out = collections.defaultdict(set)
        for (f,) in self.fcon.execute("select distinct r.func from rows r where r.rw='W' and r.root=? and r.off between ? and ? and r.off + max(r.width, 1) > ?",
                                      (self.kid, addr - 7, addr + max(width, 1) - 1, addr)):
            out[f].add('field-K')
        if self.flow is not None:
            for f, delta, w, stride in self.flow.execute("select func, delta, x1, x2 from ev where kind='W' and atom='K' and delta between ? and ?",
                                                         (addr - 15, addr + max(width, 1) - 1)):
                if delta + max(w, 1) > addr and not (stride and delta != addr):
                    out[f].add('flow-W')
            for f, dd, size in self.flow.execute("select func, x2, x3 from ev where kind='B' and x1='K' and x2 between ? and ?",
                                                 (addr - FLOW_B_REACH, addr + max(width, 1) - 1)):
                if isinstance(size, int) and size > 0 and dd + size > addr:
                    out[f].add('flow-B')
        self.cache[key] = dict(out)
        return self.cache[key]

    def key_writers(self, handles, off):
        return {f: {'field-key'} for f in self.ix.writers(handles, off)}

    def cand(self, off):
        k = ('cand', off)
        if k not in self.cache:
            self.cache[k] = {f for (f,) in self.fcon.execute("select distinct func from rows where off=? and rw='W'", (off,))}
        return self.cache[k]


def width_of(r):
    return int(r['width']) if str(r.get('width', '')).isdigit() else 4


def classify_rows(rows, handles_of, res):
    """annotates every row in place with result / methods / wfuncs / cand (sets); NEVER drops or filters a row.
    -> the rows (the same list). A row's result is one of RESULTS."""
    for r in rows:
        r['wfuncs'], r['methods'], r['cand'] = {}, '', set()
        kind = r['kind']
        if kind in ARG_KINDS:
            r['result'] = 'argument'
            continue
        if kind in SPAN_KINDS:
            r['result'] = 'span'
            continue
        if kind not in ('field', 'check', 'hull'):
            r['result'] = 'n/a'
            continue
        idx = str(r.get('addr', '')).endswith('+idx')
        off = int(r['off']) if str(r.get('off', '')).lstrip('-').isdigit() else None
        w = {}
        if r.get('base') == 'ABS' and off is not None and off >= 0x80000000 and not idx:
            w = res.abs_writers(off, width_of(r))
        elif r.get('key') and off is not None and not idx:
            w = res.key_writers(handles_of.get(r['key'], []), off)
        if w:
            r['wfuncs'] = w
            r['methods'] = ','.join(sorted({m for ms in w.values() for m in ms}))
            r['result'] = 'known'
        elif r.get('base') == 'ABS' and r.get('old_status') == 'image' and not idx:
            r['result'] = 'image data'
        else:
            r['result'] = 'writer unknown'
            if off is not None and not idx and r.get('base') != 'ABS' and kind == 'field':
                r['cand'] = res.cand(off)
    return rows


def gated(r):
    """a row's writers are gates only when the read is a FEED read: a file q feed scans (a feed dir, or a top-level file that includes one) or the OURS100
    store's renderer scope. A `text` row (a file that names a guest-read primitive and is neither) stays in the table with its writers, but its writers
    are NOT gates: determinism.h seeding the RNG, bookmark / runin / seats / mouse tools reading the game are not the renderer's feed (QFEEDREAD:
    the RNG-state word 0x8395C860 pulled in the audio random-number functions, the LCG reset pulled in the match-state reset)."""
    return r.get('source') != 'text'


def boundary(rows):
    """-> (sorted [writer func], {method: n funcs}, {result: n rows}) of classified rows (the writers of gated rows only)"""
    funcs = {}
    for r in rows:
        if not gated(r):
            continue
        for f, ms in r['wfuncs'].items():
            funcs.setdefault(f, set()).update(ms)
    bym = collections.Counter(m for ms in funcs.values() for m in ms)
    return sorted(funcs), dict(bym), dict(collections.Counter(r['result'] for r in rows))


def gate_text(funcs, header):
    lines = ['# ' + h for h in header]
    for i in range(0, len(funcs), 12):
        lines.append(' '.join(hx8(f) for f in funcs[i:i + 12]))
    return '\n'.join(lines) + '\n'


# ---------------------------------------------------------------------------------------------------------------- the sources
# (QFEEDREAD: the reader shapes q feed used to miss - read_word / read_bytes / read_mats, the two-argument u32 / f32, U32(mem, addr) - are in
# qfeed.READERS now, and the guest reads that are a base + length, not a field, are `span` rows of qfeed.py: no run-time patch of qfeed's tables.)
def src_files_with_signal(skip):
    out = []
    src = os.path.join(ROOT, 'src')
    for dp, _dn, fn in os.walk(src):
        for f in fn:
            if not f.endswith(('.h', '.cpp', '.inc')):
                continue
            p = os.path.join(dp, f)
            rel = os.path.relpath(p, ROOT).replace('\\', '/')
            if p in skip or SRC_SKIP.search(rel):
                continue
            try:
                with open(p, encoding='utf-8', errors='replace') as fh:
                    if GUEST_SIGNAL.search(fh.read()):
                        out.append(p)
            except OSError:
                pass
    return sorted(out)


def store_files(con):
    """-> ({rel: n guest functions}, {rel: n CONSUMES functions}) of the OURS100 store"""
    g = {r[0]: r[1] for r in con.execute("select file, count(*) from fn where guest is not null and guest != '' group by file")}
    c = {r[0]: r[1] for r in con.execute("select file, count(*) from fn where class = 'CONSUMES' group by file")}
    return g, c


def store_gaps(con, rows):
    """what `q feed` (the READERS table) misses inside the store's guest-reading functions:
    -> (n guest fns, n with no read row inside, n guest fns in q feed scope, those with no row, Counter of callee names not in READERS)"""
    by_file = collections.defaultdict(list)
    for r in rows:
        if r['kind'] not in ('reg',):
            by_file[r['file']].append(r['line'])
    tot = norow = 0
    callee = collections.Counter()
    store_gaps.examples = {}
    fns = list(con.execute("select file, name, start, end from fn where guest is not null and guest != ''"))
    for f, n, s, e in fns:
        tot += 1
        if not any(s <= ln <= e for ln in by_file.get(f, ())):
            norow += 1
            for (c,) in con.execute('select callee from edge where file=? and name=?', (f, n)):
                b = re.split(r'::|\.|->', c)[-1]
                if b not in qfeed.READERS and re.search(r'(?i)read|load|guest|word|u32|f32|mem', b):
                    callee[b] += 1
                    store_gaps.examples.setdefault(b, '%s %s' % (f, n))
    return tot, norow, callee


# ---------------------------------------------------------------------------------------------------------------- units / pages
def pages_of(con):
    """{unit: page} for the RENDER100 pages (system render100_*: the bare `render100` row is the whole set, not a page)"""
    d = {}
    for s, u in con.execute("select system, unit_id from system_unit where system like 'render100\\_%' escape '\\'"):
        d[u] = s
    return d


def neighbour_page(g, unit, pages):
    """the page most of the unit's direct caller / callee units sit on (ties: the name that sorts first); '' = none of them is on a page"""
    c = collections.Counter()
    for f in g.members.get(unit, ()):
        for o in g.out.get(f, ()):
            u = g.uof.get(o)
            if u is not None and u != unit and u in pages:
                c[pages[u]] += 1
        for o in g.inn.get(f, ()):
            u = g.uof.get(o)
            if u is not None and u != unit and u in pages:
                c[pages[u]] += 1
    if not c:
        return ''
    best = max(c.values())
    return sorted(p for p, n in c.items() if n == best)[0]


def unit_report(feed_gates, render_gates_file, render_seeds_file, say):
    import qread
    import qreadfrom
    import qreadpick
    import qsheet
    ctx = qsheet.Ctx()
    rg = qreadfrom.parse_entries('@' + render_gates_file)
    rs = qreadfrom.parse_entries('@' + render_seeds_file)
    _c, g, _e, rres = qreadfrom.reach_set(rs, 0, qreadfrom.LIB_K, 'off', 'all', qreadfrom.SLOT_K, ctx, 'on', rg, 1)
    _c2, g2, _e2, fres = qreadfrom.reach_set([], 0, qreadfrom.LIB_K, 'off', 'all', qreadfrom.SLOT_K, ctx, 'on', list(feed_gates), 1)
    ru = {u for u, _d in rres['units']}
    fu = {u for u, _d in fres['units']}
    answered, _s = qreadpick.read_state()
    con = qread.open_ro(None)
    pages = pages_of(con)
    con.close()
    added = sorted(fu - ru)
    by_page = collections.Counter()
    unread_by_page = collections.Counter()
    for u in added:
        p = neighbour_page(g2, u, pages) or 'no page (new family)'
        by_page[p] += 1
        if u not in answered:
            unread_by_page[p] += 1
    say('units: RENDERGATES %d, FEEDGATES %d, FEEDGATES beyond RENDERGATES %d (%d unread), FEEDGATES inside RENDERGATES %d'
        % (len(ru), len(fu), len(added), sum(unread_by_page.values()), len(fu & ru)))
    say('added units by the RENDER100 page their call neighbours sit on (units / unread):')
    for p, n in sorted(by_page.items(), key=lambda t: -t[1]):
        say('  %-34s %5d / %5d' % (p, n, unread_by_page[p]))
    return added, by_page


# ---------------------------------------------------------------------------------------------------------------- the run
def run(argv):
    ap = argparse.ArgumentParser(prog='qfeedgates', description='the feed boundary: every game function that writes data our renderer reads')
    ap.add_argument('--out', default=os.path.join(ROOT, 'docs', 'research', 's111'))
    ap.add_argument('--no-units', action='store_true', help='skip the unit / page comparison against RENDERGATES')
    ap.add_argument('--why', nargs='+', default=[], metavar='SUB', help='print the read rows that pulled these gate functions in')
    a = ap.parse_args(argv)
    lines = []

    def say(s=''):
        print(s)
        lines.append(s)
    import qflow_db
    import qoursdb
    W, ix = qfeedkey.load_index()
    if W is None:
        print('qfeedgates: no field index (py tools\\q\\q.py field build)', file=sys.stderr)
        return 2
    flow = qflow_db.open_db()
    if flow is None:
        say('flow index missing or being built: flow-W / flow-B writers NOT searched (field-K / field-key only)')
    scope1 = [os.path.abspath(p) for p in qfeed.scope_files()]
    with qoursdb.opened(ROOT) as (ocon, _info):
        gfiles, cfiles = store_files(ocon)
        s2 = sorted(os.path.join(ROOT, f.replace('/', os.sep)) for f in set(gfiles) | set(cfiles)
                    if os.path.isfile(os.path.join(ROOT, f.replace('/', os.sep))) and f.startswith('src/') and not SRC_SKIP.search(f))
        s2 = [p for p in s2 if p not in set(scope1)]
        s3 = src_files_with_signal(set(scope1) | set(s2))
        allf = sorted(set(scope1) | set(s2) | set(s3))
        orig_scope = qfeed.scope_files
        qfeed.scope_files = lambda: allf
        try:
            rows, files, _p, _W = qfeed.collect(W)
        finally:
            qfeed.scope_files = orig_scope
        for r in rows:
            r['shape_missed'] = r['kind'] != 'span' and r['reader'] not in qfeed.READERS and not r['reader'].startswith('ctx.')
        _reads, handles_of = qfeedkey.key_rows(rows, files, W, ix)
        rel1 = {os.path.relpath(p, ROOT).replace('\\', '/') for p in scope1}
        rel2 = {os.path.relpath(p, ROOT).replace('\\', '/') for p in s2}
        for r in rows:
            r['source'] = 'qfeed' if r['file'] in rel1 else ('store' if r['file'] in rel2 else 'text')
        res = Resolver(W.con, flow, ix)
        classify_rows(rows, handles_of, res)
        import qfeedwalk   # S111 WRITERS166: writers the sound flow walk found for rows no field / flow store covers
        qfeedwalk.apply(rows)
        tot, norow, callee = store_gaps(ocon, rows)
        n_guest_fn = sum(gfiles.values())
        n_cons_fn = sum(cfiles.values())
    funcs, bym, byres = boundary(rows)
    for wa in a.why:   # the rows that pulled a gate function in (every writer of every row, not the six the tsv lists)
        w = int(wa.replace('sub_', '').replace('0x', ''), 16)
        for r in rows:
            if w in r['wfuncs']:
                say('why %08X: %s %s:%d %s %s %s [%s] writers %d' % (w, r['source'], r['file'], r['line'], r['func'], r['reader'], r['addr'], r['methods'], len(r['wfuncs'])))
    say('FEEDGATES (S111): %d guest-read rows, %d writer functions known' % (len(rows), len(funcs)))
    say('sources (rows contributed / of them with a known writer / writer functions only that source found):')
    fset = {s: set() for s in ('qfeed', 'store', 'text')}
    for r in rows:
        fset[r['source']].update(r['wfuncs'])
    for s in ('qfeed', 'store', 'text'):
        rs = [r for r in rows if r['source'] == s]
        other = set().union(*[fset[x] for x in fset if x != s])
        say('  %-6s %5d rows / %5d known / %5d own writers   (files: %d)' % (
            s, len(rs), sum(1 for r in rs if r['result'] == 'known'), len(fset[s] - other), len({r['file'] for r in rs})))
    miss = [r for r in rows if r['shape_missed']]
    mset = set().union(*[set(r['wfuncs']) for r in miss]) if miss else set()
    oset = set().union(*[set(r['wfuncs']) for r in rows if not r['shape_missed']]) if rows else set()
    say('q feed MISSES %d of these rows (a reader name not in qfeed.READERS): %d known, %d writer functions only they find; by source %s'
        % (len(miss), sum(1 for r in miss if r['result'] == 'known'), len(mset - oset), dict(collections.Counter(r['source'] for r in miss))))
    say('span rows (a base and a length, no field; kind span / host_ptr / copy_deref / phys): %d, by reader %s'
        % (sum(1 for r in rows if r['kind'] in SPAN_KINDS), dict(collections.Counter(r['reader'] for r in rows if r['kind'] == 'span'))))
    say('result per row: ' + ', '.join('%s %d' % (k, byres.get(k, 0)) for k in RESULTS))
    say('writer functions by method (a function can have several): ' + ', '.join('%s %d' % kv for kv in sorted(bym.items())))
    cand = set()
    for r in rows:
        cand |= r['cand']
    say('unknown rows with a constant offset only on a local base: %d; functions writing those offsets on ANY base: %d (the wide list, not gated)'
        % (sum(1 for r in rows if r['cand']), len(cand)))
    say('OURS100 store: %d functions with a guest-read shape (%d files), %d CONSUMES functions; %d of the guest functions have NO read row inside'
        ' (a read q feed\'s READERS table cannot see). Callee names inside those, not in READERS: %s'
        % (n_guest_fn, len(gfiles), n_cons_fn, norow, ', '.join('%s x%d (e.g. %s)' % (kv[0], kv[1], store_gaps.examples.get(kv[0], '')) for kv in callee.most_common(14))))
    os.makedirs(a.out, exist_ok=True)
    gp = os.path.join(a.out, 'FEEDGATES_gates.txt')
    hdr = ['FEEDGATES (S111, RENDER100 close-out): the game functions that WRITE data our renderer reads (tools\\q\\qfeedgates.py).',
           'Use: py tools/q/q.py read pick --callers-of @docs/research/s111/FEEDGATES_gates.txt --up 1 --depth 0 --classes off --count',
           '%d writer functions from %d guest-read rows (qfeed %d, store %d; text %d rows listed, not gated); methods: %s' % (
               len(funcs), len(rows), *[sum(1 for r in rows if r['source'] == s) for s in ('qfeed', 'store', 'text')],
               ', '.join('%s %d' % kv for kv in sorted(bym.items())))]
    with open(gp, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write(gate_text(funcs, hdr))
    cp = os.path.join(a.out, 'FEEDGATES_cand.txt')
    with open(cp, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write(gate_text(sorted(cand), ['FEEDGATES wide candidates: functions that write the offset of an unresolved read on ANY base (NOT a gate list: too wide).']))
    tp = os.path.join(a.out, 'FEEDGATES_reads.tsv')
    cols = ['source', 'gated', 'shape_missed', 'file', 'line', 'func', 'reader', 'kind', 'addr', 'family', 'result', 'methods', 'key', 'route', 'reason', 'writers_n', 'writers', 'cand_n']
    with open(tp, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\t'.join(cols) + '\n')
        for r in rows:
            d = dict(r, gated=gated(r), writers_n=len(r['wfuncs']), writers=' '.join(hx8(f) for f in sorted(r['wfuncs'])[:6]), cand_n=len(r['cand']))
            fh.write('\t'.join(str(d.get(c, '')).replace('\t', ' ') for c in cols) + '\n')
    say('wrote %s, %s, %s' % tuple(os.path.relpath(p, ROOT) for p in (gp, cp, tp)))
    if not a.no_units:
        rgp = os.path.join(a.out, 'RENDERGATES_gates.txt')
        rsp = os.path.join(a.out, 'RENDERGATES_seeds.txt')
        unit_report(funcs, rgp, rsp, say)
    return 0


if __name__ == '__main__':
    sys.exit(run(sys.argv[1:]))
