r"""qfeedwalk (S111 WRITERS166): the sound flow walk for the read sites of ours that a run reached and that have NO known game writer.

    py -I tools\q\qfeedwalk.py [--out DIR] [--limit N]        regenerate WRITERS166.md + WRITERS166_writers.tsv (about 5 minutes: ~90 `q consumers` calls)
    (the writers file is read by `q feed` and by qfeedgates.py through apply(); selftest: py -I tools\q\qfeedwalk_selftest.py)

Input: the reached sites of `q feed` (feedseen db: a run reached the site) that are neither static-known (a K / G / T / named writer, image data) nor
observed-known (qfeedseen.named_sites). For each field row of those sites the ORIGIN of its base is decided, then the writers are asked of the flow walk
(tools\q\qconsumers.py, the sound walk over the flow index):
  root G:A[;B]   the object whose pointer the global word A holds      q consumers --global A
  step >D        the pointer loaded from +D of the object: the loaders of +D (reads the walk found) name the functions, then q consumers --field D --from F...
  root K         an absolute address (the field / flow index stores: qfeedgates.Resolver.abs_writers)
The origin comes from (1) the row's own key (qfeedkey: route global / chain / K) and (2) the curated table docs\research\s111\WRITERS166_origins.tsv: one
line per (file, line, addr) where the SOURCE names the origin (`mem.u32(kGlobal)`, a field of that object, a bounded index): root, the byte ranges the read can
touch (acc), a note. Every origin in that table is a claim read off our source, never guessed; a row it does not name and the key cannot root is a CUT with
its kind (helper parameter, member, list element, mid-asm register, thread-local block ...), never dropped.
Result per row: C = a writer at an exact offset on an all-exact path; L = writers found only through a superset (a slot set, an indexed lattice, a chain
through loaders the walk found: the walk is NOT PROVEN while it has cuts, and the row says how many); unknown = the origin is known but the walk found no
writer (its cuts named) or the lattice writers are too wide to be a gate (> WIDE functions); cut = no origin. A row with writers is written to the writers file
(method `flow-walk`); apply() makes those rows `known` in `q feed` / FEEDGATES.
MAY BE INCOMPLETE: a flow-walk writer is a lead read off the listing by a tool [C tool] / [L]; a write through a cut is not seen.
Rule 1: addresses and our own file:function only.
"""
import argparse
import collections
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qfeed   # noqa: E402

ROOT = qfeed.ROOT
OUT = os.path.join(ROOT, 'docs', 'research', 's111')
ORIGINS = os.path.join(OUT, 'WRITERS166_origins.tsv')
WRITERS = os.path.join(OUT, 'WRITERS166_writers.tsv')
GATE_MAX = 24       # more writer functions than this for one read: found, not a gate (state `wide`)
WIDE = 8           # a lattice-only writer set above this many functions is not a gate
LOADERS_MAX = 40    # a chain step with more loader functions is a cut
STEPS_MAX = 12      # a chain step over more than this many slots is a cut
INF = 1 << 40
WCOLS = ['file', 'line', 'addr', 'result', 'cert', 'method', 'writers_n', 'writers']


def hx8(a):
    return '%08X' % a


# ------------------------------------------------------------------------------------------------------------ the writers file (q feed / qfeedgates)
def load_writers(path=None):
    """-> {(file, line, addr): {func: cert}} of the writers file; {} when it is missing"""
    path = path or WRITERS
    out = {}
    if not os.path.exists(path):
        return out
    with open(path, encoding='utf-8') as fh:
        for i, ln in enumerate(fh):
            p = ln.rstrip('\n').split('\t')
            if i == 0 or len(p) < len(WCOLS):
                continue
            try:
                ws = {int(x, 16): p[4] for x in p[7].split()}
                out[(p[0], int(p[1]), p[2])] = ws
            except ValueError:
                continue
    return out


def apply(rows, table=None, unknown=('unknown', 'writer unknown')):
    """makes the unknown rows the flow walk found writers for `known` (method flow-walk), in place. -> n rows changed.
    rows are qfeedkey rows (result / writers_n / top_writers) or qfeedgates rows (also wfuncs / methods)."""
    table = load_writers() if table is None else table
    n = 0
    for r in rows:
        if r.get('result') not in unknown:
            continue
        ws = table.get((r['file'], r['line'], r['addr']))
        if not ws:
            continue
        r['result'] = 'known'
        r['writers_n'] = str(len(ws))
        r['top_writers'] = '; '.join('sub_%08X [flow-walk %s]' % (f, ws[f]) for f in sorted(ws)[:3])
        if 'wfuncs' in r:
            r['wfuncs'] = {f: {'flow-walk'} for f in ws}
            r['methods'] = 'flow-walk'
        r['reason'] = ''
        n += 1
    return n


# ------------------------------------------------------------------------------------------------------------ ranges and specs
def parse_num(s):
    s = s.strip()
    return INF if s == 'inf' else int(s, 0)


def parse_ranges(spec):
    """'0-80,104196-104204' -> [(lo, hi)] (hi exclusive; hi may be `inf`)"""
    out = []
    for part in spec.split(','):
        part = part.strip()
        if part:
            a, _, b = part.partition('-')
            out.append((parse_num(a), parse_num(b)))
    return out


def parse_step(spec):
    """'608' | '104672+28*6' (a + s * n for n < count) -> [offsets]"""
    m = re.fullmatch(r'(\d+)\+(\d+)\*(\d+)', spec.strip())
    if m:
        a, s, c = (int(x) for x in m.groups())
        return [a + s * i for i in range(c)]
    return [int(spec, 0)]


def parse_root(spec):
    """'G:836F4DC0>608>16' | 'G:A;B' | 'K' -> (kind, [words], [steps]) where steps are lists of offsets"""
    parts = spec.split('>')
    head = parts[0]
    if head == 'K':
        return 'K', [], []
    kind, _, w = head.partition(':')
    return kind, [int(x, 16) for x in w.split(';')], [parse_step(s) for s in parts[1:]]


def overlaps(lo, hi, ranges):
    return any(lo < b and a < hi for a, b in ranges)


def lattice_hits(a, s, width, ranges):
    """does the access a + s*n (n >= 0, width bytes) overlap a range?"""
    for lo, hi in ranges:
        n = 0 if lo <= a else -(-(lo - a - width + 1) // s) if s else 0
        n = max(n, 0)
        if a + s * n < hi and a + s * n + width > lo:
            return True
    return False


class Walk:
    """one `q consumers --json` answer reduced to what the resolver asks: exact / lattice accesses, the cut kinds"""
    LAT = re.compile(r'(-?\d+)\+(\d+)\*n$')

    def __init__(self, d):
        self.ok = d is not None
        self.exact, self.lat = [], []
        self.cuts = collections.Counter()
        self.verdict = ''
        if not d:
            return
        for k, es in d.get('offsets', {}).items():
            m = self.LAT.match(k)
            if re.fullmatch(r'-?\d+', k):
                off, a, s = int(k), None, None
            elif m:
                off, a, s = None, int(m.group(1)), int(m.group(2))
            else:
                off, a, s = None, 0, 1        # `+?`: an indexed address with an unknown offset reaches anything
            for e in es:
                rec = (e.get('rw'), e.get('func_addr'), e.get('letter'), e.get('mark'), max(int(e.get('width') or 1), 1))
                if off is not None:
                    self.exact.append((off,) + rec)
                else:
                    self.lat.append((a, s) + rec)
        for k, n in (d.get('coverage', {}).get('cut') or {}).items():
            self.cuts[norm_cut(k)] += n
        v = d.get('verdict') or []
        self.verdict = v[0].get('verdict', '') if v and isinstance(v[0], dict) else (v[0] if v else '')

    def writes(self, ranges):
        """-> {func: (cert, how)} of the writes overlapping the ranges; how = exact | lattice"""
        out = {}
        for off, rw, f, letter, mark, w in self.exact:
            if rw == 'W' and overlaps(off, off + w, ranges):
                c = 'C' if letter == 'C' and mark == 'exact' else 'L'
                if f not in out or (out[f][1] == 'lattice') or (c == 'C' and out[f][0] == 'L'):
                    out[f] = (c, 'exact')
        for a, s, rw, f, letter, mark, w in self.lat:
            if rw == 'W' and f not in out and lattice_hits(a, s, w, ranges):
                out[f] = ('L', 'lattice')
        return out

    def loaders(self, d):
        """-> {func} of the exact reads of +d (pointer loads the walk saw)"""
        return {f for off, rw, f, _l, _m, w in self.exact if rw == 'R' and off == d and w == 4}


def norm_cut(k):
    k = re.sub(r'sub_[0-9A-Fa-f]{8}', 'F', k)
    k = re.sub(r'\br\d+(, r\d+)*\b', 'rN', k)
    return k


class Runner:
    """q consumers --json through a subprocess, cached; the selftest replaces it"""

    def __init__(self):
        self.cache = {}
        self.calls = 0

    def __call__(self, args):
        key = tuple(args)
        if key not in self.cache:
            self.calls += 1
            try:
                p = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'q.py'), 'consumers'] + list(args) + ['--json'], capture_output=True,
                                   text=True, encoding='utf-8', errors='replace', timeout=600, cwd=ROOT)
                d = json.loads(p.stdout) if p.stdout.strip().startswith('{') else None
            except (subprocess.SubprocessError, ValueError, OSError):
                d = None
            self.cache[key] = Walk(d)
        return self.cache[key]


# ------------------------------------------------------------------------------------------------------------ the origin of a row
def cut_kind(r):
    """the cut kind of a row with no origin (a name for the reason, grouped in the summary)"""
    base, reason, kind = r.get('base', ''), r.get('reason', '') or '', r['kind']
    if kind in ('forward', 'reg'):
        return 'forwarded address (decided by the caller, not a field)'
    if kind in ('hull', 'span', 'host_ptr', 'copy_deref', 'phys'):
        return 'bulk span (base + length: a hull / block copy / host pointer / physical read), not a field'
    if 'compound / increment' in reason:
        return 'walking pointer (assigned by compound / increment)'
    if base in ('r13', 'tls', 'blk', 'tb', 'pcr') or 'r13' in reason:
        return 'thread-local / PCR block (r13: the origin is the thread set-up, not a game struct)'
    if 'ctx.rN outside a REX_HOOK' in reason:
        return 'mid-asm hook register (no function entry: the object is whatever the hooked code held)'
    if 'hook argument' in reason:
        return 'hook argument with no single type or global (argflow)'
    if 'parameter of a helper' in reason:
        return 'helper parameter (our callers not followed)'
    if 'no assignment of the local' in reason:
        return 'member / capture / loop state (no assignment found)'
    if 'which has no global root' in reason or 'no root p(' in reason:
        return 'pointer chain from an unrooted base'
    if 'assigned from' in reason:
        return 'local assigned from a computed expression / list element'
    if 'pointer chain deeper' in reason:
        return 'pointer chain deeper than the index models'
    if 'no variable base' in reason or 'sum of two variable bases' in reason or 'member / compound' in reason:
        return 'address expression not parsed to one base'
    return 'other: ' + (reason[:50] or 'no reason')


def load_origins(path=None):
    """-> {(file, line, addr): (root, acc, note)} of the curated table"""
    path = path or ORIGINS
    out = {}
    if not os.path.exists(path):
        return out
    with open(path, encoding='utf-8') as fh:
        for ln in fh:
            if ln.startswith('#') or not ln.strip():
                continue
            p = ln.rstrip('\n').split('\t')
            if len(p) < 4 or p[0] == 'file':
                continue
            out[(p[0], int(p[1]), p[2])] = (p[3], p[4] if len(p) > 4 else '', p[5] if len(p) > 5 else '')
    return out


def row_width(r):
    return int(r['width']) if str(r.get('width', '')).isdigit() else 4


def default_acc(r):
    off = int(r['off']) if str(r.get('off', '')).lstrip('-').isdigit() else 0
    if str(r.get('addr', '')).endswith('+idx'):
        return [(off, INF)]
    return [(off, off + row_width(r))]


def origin_of(r, origins):
    """-> (root spec | None, ranges, note | cut kind)"""
    k = (r['file'], r['line'], r['addr'])
    if k in origins:
        root, acc, note = origins[k]
        return root, (parse_ranges(acc) if acc else default_acc(r)), note
    if r['kind'] not in ('field', 'check'):
        return None, [], cut_kind(r)
    if r.get('route') == 'K':
        return 'K', None, 'absolute address'
    key = r.get('key', '')
    m = re.fullmatch(r'g:([0-9A-F]{8})', key)
    if r.get('route') == 'global' and m:
        return 'G:' + m.group(1), default_acc(r), 'the key of the row (qfeedkey: one global)'
    m = re.fullmatch(r'p\(g:([0-9A-F]{8}),(\d+)\)', key)
    if r.get('route') == 'chain' and m:
        return 'G:%s>%s' % (m.group(1), m.group(2)), default_acc(r), 'the key of the row (qfeedkey: a pointer field of one global)'
    return None, [], cut_kind(r)


# ------------------------------------------------------------------------------------------------------------ the walk of one row
class Result:
    def __init__(self):
        self.writers, self.cert, self.cuts, self.note, self.state = {}, '', [], '', 'cut'
        self.ncut = 0
        self.gate = {}


def top_cuts(w, n=3):
    return [k for k, _c in w.cuts.most_common(n)]


def resolve_row(r, origins, run, abs_writers=None):
    """-> Result: state in C / L / unknown / cut"""
    res = Result()
    root, ranges, note = origin_of(r, origins)
    res.note = note
    if root is None:
        res.state, res.cuts = 'cut', [note]
        return res
    kind, words, steps = parse_root(root)
    if kind == 'K':
        if r.get('route') == 'K' and ranges is None:
            ranges = default_acc(r)
        ranges = ranges or []
        ws = {}
        for lo, hi in parse_ranges_abs(root, ranges):
            if abs_writers is not None:
                for f, ms in abs_writers(lo, min(hi - lo, 1 << 16)).items():
                    ws[f] = ('C', 'exact')
        res.writers = ws
        res.state = 'C' if ws else 'unknown'
        res.cuts = [] if ws else ['absolute address: no store in the field / flow index']
        res.gate = {f: 'C' for f in ws}
        res.cert = 'C' if ws else ''
        return res
    walks = [run(['--global', '0x%08X' % a]) for a in words]
    if not all(w.ok for w in walks):
        res.state, res.cuts = 'cut', ['q consumers failed (no flow index or the walk errored)']
        return res
    chained = False
    for step in steps:
        chained = True
        nxt = []
        if len(step) > STEPS_MAX:
            res.state, res.cuts = 'cut', ['chain step over %d slots (an indexed pointer array wider than %d)' % (len(step), STEPS_MAX)]
            return res
        for w in walks:
            for d in step:
                fs = w.loaders(d)
                if not fs:
                    continue
                if len(fs) > LOADERS_MAX:
                    res.cuts.append('chain step +%d: %d loader functions (more than %d)' % (d, len(fs), LOADERS_MAX))
                    continue
                args = ['--field', str(d)] + [x for f in sorted(fs) for x in ('--from', 'sub_%08X' % f)]
                nxt.append(run(args))
        walks =[w for w in nxt if w.ok]
        if not walks:
            res.state = 'unknown'
            res.cuts = res.cuts or ['chain step: no function the walk saw loading the pointer at that offset']
            return res
    allw = {}
    for w in walks:
        for f, (c, how) in w.writes(ranges).items():
            if f not in allw or (c == 'C' and allw[f][0] != 'C'):
                allw[f] = (c, how)
    res.ncut = sum(sum(w.cuts.values()) for w in walks)
    res.writers = allw
    exact = {f: v for f, v in allw.items() if v[1] == 'exact'}
    lat = {f: v for f, v in allw.items() if v[1] == 'lattice'}
    gate = dict(exact)
    if len(lat) <= WIDE:
        gate.update(lat)
    res.gate = {f: ('L' if chained else v[0]) for f, v in gate.items()}
    if len(gate) > GATE_MAX:   # writers found, but a set this wide is no gate (an unbounded index reaches every writer of the object)
        res.state, res.gate = 'wide', {}
        res.cuts = ['writers found but too wide to gate: %d functions (more than %d)' % (len(gate), GATE_MAX)]
        return res
    if gate:
        res.cert = 'C' if any(v == 'C' for v in res.gate.values()) else 'L'   # C = at least one writer at an exact offset on an all-exact path
        res.state = res.cert
    else:
        res.state = 'unknown'
        res.cuts = ['indexed lattice writers: %d functions, wider than %d (not a gate)' % (len(lat), WIDE)] if lat else \
                   (['NOT PROVEN: %d cut(s) in the walk; no write found' % res.ncut] + top_cuts(walks[0]) if walks else [])
    return res


def parse_ranges_abs(root, ranges):
    return list(ranges)


# ------------------------------------------------------------------------------------------------------------ the run
def unknown_sites():
    """-> (rows of the unknown reached sites, {(file, line)}, rows, W, ix): the same test as qfeedseen.seen_summary (reached, no static / observed writer)"""
    import qfeedkey
    import qfeedseen
    W, ix = qfeedkey.load_index()
    seen = qfeedseen.open_db([])
    rows, files, _p, _W = qfeed.collect(W)
    qfeedkey.key_rows(rows, files, W, ix)
    reached = qfeedseen.sites(seen)
    named = qfeedseen.named_sites(seen)
    st = {}
    for r in rows:
        if r['kind'] == 'reg':
            continue
        k = (r['file'], r['line'])
        st[k] = st.get(k, False) or r.get('result') in ('known', 'image')
    so = {(r['file'], r['line']) for r in rows if r.get('stream_only')}
    # S111 scope (Jarrod): the game's code is the truth, so EVERY site with no known writer in the stream-free build, reached or not; `reached` is a column
    un = {k for k in st if not st[k] and k not in named and k not in so}
    out = [r for r in rows if (r['file'], r['line']) in un and r['kind'] != 'reg']
    for r in out:
        r['reached'] = (r['file'], r['line']) in reached
    return out, un, rows, W, ix


def run_all(limit=0, runner=None, origins=None):
    import qfeedgates
    import qflow_db
    urows, un, _rows, W, ix = unknown_sites()
    origins = load_origins() if origins is None else origins
    run = runner or Runner()
    flow = qflow_db.open_db()
    res = qfeedgates.Resolver(W.con, flow, ix)

    def absw(lo, width):
        return res.abs_writers(lo, width)
    out = []
    for r in (urows[:limit] if limit else urows):
        out.append((r, resolve_row(r, origins, run, absw)))
    return out, un, run


def write_writers(results, path=None):
    path = path or WRITERS
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\t'.join(WCOLS) + '\n')
        for r, x in results:
            if x.gate:
                fh.write('\t'.join([r['file'], str(r['line']), r['addr'], x.state, x.cert, 'flow-walk', str(len(x.gate)),
                                    ' '.join(hx8(f) for f in sorted(x.gate))]) + '\n')


def base_kind(r, x):
    if r['kind'] in ('forward', 'hull'):
        return 'span'
    root = x.note if x.state == 'cut' else ''
    if 'hook' in root or 'helper parameter' in root:
        return 'arg'
    if r.get('route') in ('global', 'chain', 'K'):
        return 'global'
    return 'local base'


def site_state(states):
    if all(s in ('C', 'L') for s in states):
        return 'C' if all(s == 'C' for s in states) else 'L'
    if any(s in ('C', 'L') for s in states):
        return 'partial'
    if any(s == 'wide' for s in states):
        return 'wide'
    return 'unknown' if any(s == 'unknown' for s in states) else 'cut'


def write_md(results, un, run, path):
    by_site = collections.OrderedDict()
    for r, x in results:
        by_site.setdefault((r['file'], r['line']), []).append((r, x))
    fam_site = collections.defaultdict(collections.Counter)
    reasons = collections.Counter()
    L = []
    L.append('# WRITERS166 (S111): the sound flow walk over every read site with no known writer (stream-free build); `reached` is a column')
    L.append('')
    L.append('Built by `py -I tools\\q\\qfeedwalk.py` (selftest `py -I tools\\q\\qfeedwalk_selftest.py`; curated origins `WRITERS166_origins.tsv`; writers `WRITERS166_writers.tsv`, read by `q feed` / `qfeedgates.py` through `qfeedwalk.apply`). 0 game runs.')
    L.append('Sites = every site of the stream-free build with no static writer (K / G / T / named / image) and no observed writer, reached by a coverage run or not (the game code is the truth); %d sites, %d field / span rows. Result: **C** = a writer at an exact offset on an all-exact path; **L** = writers found through a superset (slot set, indexed lattice, a chain through loaders the walk saw); **unknown** = origin known, no usable writer (cuts named); **cut** = no origin (the cut kind). A walk with cuts is NOT PROVEN: a write through a cut is not seen.' % (len(by_site), len(results)))
    L.append('')
    L.append('Finding (fixed, S111 CONSTNS): qfeedkey used to key a constant by its bare name (`mgr::kMgrGlobal` -> the first `kMgrGlobal` it loaded = weapon_rows.h 0x837635B4), so the crowd manager reads of ReadSnapshot were keyed to the wrong global; constants are now keyed by their scope (qfeedconst.py): the crowd manager is crowd_mgr_reader.h `mgr::kMgrGlobal` = 0x836F4DC0, a conflicting bare name is unresolved.')
    L.append('')
    states = {}
    for k, rs in by_site.items():
        st = site_state([x.state for _r, x in rs])
        states[k] = st
        fam_site[rs[0][0]['family']][st] += 1
        for _r, x in rs:
            if x.state in ('unknown', 'cut', 'wide'):
                reasons[(x.cuts[0] if x.cuts else x.note)[:110]] += 1
    for scope in ('all sites (reached or not, stream-free)', 'sites a coverage run reached'):
        fs = collections.defaultdict(collections.Counter)
        for k, rs in by_site.items():
            if scope.startswith('all') or rs[0][0].get('reached'):
                fs[rs[0][0]['family']][states[k]] += 1
        L.append('## Summary by family: %s (a site with rows of several results is `partial`)' % scope)
        L.append('')
        L.append('| family | sites | C | L | partial | wide | unknown | cut |')
        L.append('|---|---|---|---|---|---|---|---|')
        tot = collections.Counter()
        for f, c in sorted(fs.items(), key=lambda kv: -sum(kv[1].values())):
            L.append('| %s | %d | %d | %d | %d | %d | %d | %d |' % (f, sum(c.values()), c['C'], c['L'], c['partial'], c['wide'], c['unknown'], c['cut']))
            tot.update(c)
        L.append('| **all** | %d | %d | %d | %d | %d | %d | %d |' % (sum(tot.values()), tot['C'], tot['L'], tot['partial'], tot['wide'], tot['unknown'], tot['cut']))
        L.append('')
        if scope.startswith('all'):
            tot_all = tot
    rc = collections.Counter(x.state for _r, x in results)
    L.append('')
    L.append('Rows: C %d, L %d, wide %d (writers found, over %d functions: not a gate), unknown %d, cut %d (of %d). Rows made `known` by the writers file (gate functions): %d rows, %d distinct writer functions.'
             % (rc['C'], rc['L'], rc['wide'], GATE_MAX, rc['unknown'], rc['cut'], len(results), sum(1 for _r, x in results if x.gate),
                len({f for _r, x in results for f in x.gate})))
    L.append('')
    L.append('## Top reasons a row stays unknown / cut (rows)')
    L.append('')
    for k, n in reasons.most_common(20):
        L.append('- %d x %s' % (n, k))
    L.append('')
    L.append('## Per site')
    L.append('')
    L.append('| site (file:function) | guest address | base | family | reached | result | writers / why |')
    L.append('|---|---|---|---|---|---|---|')
    for (f, ln), rs in by_site.items():
        for r, x in rs:
            ws = ' '.join('%08X%s' % (a, '' if x.gate[a] == 'C' else '[L]') for a in sorted(x.gate)[:4]) + (' (+%d)' % (len(x.gate) - 4) if len(x.gate) > 4 else '')
            why = ws if x.gate else ('; '.join(c[:90] for c in x.cuts[:2]) or x.note[:90])
            L.append('| %s:%s %s | `%s` | %s | %s | %s | %s | %s |' % (f.replace('src/', ''), ln, r['func'], r['addr'], base_kind(r, x), r['family'],
                                                                 'yes' if r.get('reached') else 'no', x.state, why.replace('|', '/')))
    with open(path, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(L) + '\n')
    return tot_all, rc, reasons


def main(argv):
    ap = argparse.ArgumentParser(prog='qfeedwalk')
    ap.add_argument('--out', default=OUT)
    ap.add_argument('--limit', type=int, default=0)
    a = ap.parse_args(argv)
    results, un, run = run_all(a.limit)
    os.makedirs(a.out, exist_ok=True)
    write_writers(results, os.path.join(a.out, 'WRITERS166_writers.tsv'))
    tot, rc, reasons = write_md(results, un, run, os.path.join(a.out, 'WRITERS166.md'))
    print('sites %d (%d rows); sites C %d, L %d, partial %d, wide %d, unknown %d, cut %d; rows C %d, L %d, wide %d, unknown %d, cut %d; %d q consumers calls'
          % (len(un), len(results), tot['C'], tot['L'], tot['partial'], tot['wide'], tot['unknown'], tot['cut'], rc['C'], rc['L'], rc['wide'], rc['unknown'], rc['cut'], run.calls))
    for k, n in reasons.most_common(6):
        print('  %d x %s' % (n, k))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
