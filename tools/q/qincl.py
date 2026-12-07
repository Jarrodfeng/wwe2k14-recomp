r"""q incl: our include graph, answered in seconds (S115 QINCL; HUBSPLIT / HUBSPLIT2 / LONGPOLE each wrote throwaway graph scripts for these questions).

  py tools\q\q.py incl reach HEADER [--kind game|viewer|host] [--limit N | --all]   the units that reach HEADER, one include chain each, by kind; and its
                                    30-day rebuild count (commits touching it x units reaching it)
  py tools\q\q.py incl hubs [--top N]                   the hub ranking (HUBSPLIT's table): includers, units reached, lines, commits in 30 days,
                                    unit-rebuilds a month split own (its commits x its units) / carried (the commits of what units reach ONLY through it)
  py tools\q\q.py incl whatif EDGE [EDGE ...] [--limit N | --all]   EDGE = -A:B (A stops including B) | +A:B (A includes B): per header whose reach
                                    changes, units before -> after and the rebuilds a month cut; per unit that loses headers, the NAMES it still uses
                                    that only the lost headers declare (tools\q\qincl_names.py). In PowerShell quote '-A:B' or write
                                    --drop A:B / --add A:B (an unquoted -A.h:B is split by PowerShell's parameter parsing)
  py tools\q\q.py incl unit FILE                        a unit's closure: files / headers / bytes, ours vs its forced include (PCH), and
                                    admit_estimate.closure_mb (ADMITDYN's up-front estimate, the same function)
Common: --rev REV (the tree of a commit, read through git: nothing checked out), --root DIR (default: the tree this q lives in), --json,
--churn FILE (a json {path: commits} instead of git log: the selftest's planted churn), --no-cache.
A path may be a repo path, a unique path suffix or a unique file name. Counts and rebuilds are over GAME units (the PC, coverage and Android builds
compile that one list) unless a column says `all`. The graph, units, kinds and churn: tools\q\qincl_graph.py. Selftest: py -I tools\q\qincl_selftest.py.
"""
import json
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qincl_graph as g  # noqa: E402
import qincl_names as nm  # noqa: E402
from qincl_graph import InclError  # noqa: E402,F401

ROOT = os.path.dirname(os.path.dirname(HERE))
EDGE = re.compile(r'^([+-])([^:]+):(.+)$')
USAGE = 'usage: q incl reach HEADER | hubs [--top N] | whatif -A:B|+A:B ... | unit FILE   [--rev REV] [--root DIR] [--json] [--limit N|--all]'


def parse(argv):
    o = {'verb': None, 'args': [], 'rev': None, 'root': ROOT, 'json': False, 'top': 25, 'limit': 40, 'all': False, 'kind': None,
         'churn': None, 'cache': True}
    i = 0
    while i < len(argv):
        a = argv[i]
        val = (lambda: argv[i + 1] if i + 1 < len(argv) else (_ for _ in ()).throw(InclError('%s needs a value' % a)))
        if a in ('-h', '--help'):
            o['verb'] = 'help'
        elif a == '--rev':
            o['rev'] = val(); i += 1
        elif a == '--root':
            o['root'] = os.path.abspath(val()); i += 1
        elif a == '--top':
            o['top'] = int(val()); i += 1
        elif a == '--limit':
            o['limit'] = int(val()); i += 1
        elif a == '--kind':
            o['kind'] = val(); i += 1
            if o['kind'] not in g.KINDS:
                raise InclError('--kind is one of %s' % ', '.join(g.KINDS))
        elif a in ('--drop', '--add'):
            o['args'].append(('-' if a == '--drop' else '+') + val()); i += 1
        elif a == '--churn':
            o['churn'] = val(); i += 1
        elif a == '--all':
            o['all'] = True
        elif a == '--json':
            o['json'] = True
        elif a == '--no-cache':
            o['cache'] = False
        elif a.startswith('--'):
            raise InclError('unknown option %s\n%s' % (a, USAGE))
        elif o['verb'] is None:
            o['verb'] = a
        else:
            o['args'].append(a)
        i += 1
    return o


def load(o):
    ch = None
    if o['churn']:
        with open(o['churn'], encoding='utf-8') as f:
            ch = json.load(f)
    return g.load(o['root'], o['rev'], ch, o['cache'])


def header_of(gr, arg):
    return gr.find(arg)


# ------------------------------------------------------------------------------------------------------------------------------ reach
def do_reach(o, gr, out):
    if len(o['args']) != 1:
        raise InclError('incl reach HEADER')
    h = header_of(gr, o['args'][0])
    m = gr.masks().get(h, 0)
    c = gr.churn.get(h, 0)
    per = {k: (m & gr.kind_mask_cached(k)).bit_count() for k in g.KINDS}
    allu = sum(per.values())
    res = {'header': h, 'tree': gr.label, 'units': per, 'includers': gr.includers(h), 'lines': gr.files[h][1], 'commits30': c,
           'rebuilds30_game': c * per['game'], 'rebuilds30_all': c * allu, 'chains': {}}
    units = sorted((u for u in gr.units_of(m) if o['kind'] in (None, gr.kind[u])), key=lambda u: (g.KINDS.index(gr.kind[u]), u))
    lim = None if o['all'] else o['limit']
    for u in units[:lim]:
        res['chains'][u] = gr.chain(u, h)
    if o['json']:
        out.append(json.dumps(res, indent=1))
        return 0
    out.append('incl reach %s  (%s; every #if taken, the forced PCH header an include)' % (h, gr.label))
    out.append('  units: game %d (the PC, coverage and Android builds each compile them), viewer %d, host %d; direct includers %d; %d lines; %d commits in 30 days'
               % (per['game'], per['viewer'], per['host'], len(res['includers']), res['lines'], c))
    out.append('  rebuilds a month: %d commits x %d game units = %d unit-rebuilds (all kinds: x %d = %d)' % (c, per['game'], c * per['game'], allu, c * allu))
    shown = 0
    for k in g.KINDS:
        ks = [u for u in units if gr.kind[u] == k]
        if not ks:
            continue
        out.append('  %s (%d):' % (k, len(ks)))
        for u in ks:
            if u in res['chains']:
                out.append('    ' + ' > '.join(res['chains'][u]))
                shown += 1
    if shown < len(units):
        out.append('  shown %d of %d units; the rest: q incl reach %s --all%s' % (shown, len(units), o['args'][0], ' --kind ' + o['kind'] if o['kind'] else ''))
    return 0


# ------------------------------------------------------------------------------------------------------------------------------ hubs
def hub_rows(gr):
    car = g.carried(gr, 'game')
    km = gr.kind_mask_cached('game')
    masks = gr.masks()
    incl = {}
    for a, v in gr.adj.items():
        for b in v:
            incl[b] = incl.get(b, 0) + 1
    rows = []
    for h in gr.files:
        if not h.endswith(g.HEADER_EXT):
            continue
        n = (masks.get(h, 0) & km).bit_count()
        if not n:
            continue
        c = gr.churn.get(h, 0)
        cr, by = car.get(h, (0, {}))
        own = c * n
        top = sorted(by.items(), key=lambda kv: (-kv[1] * gr.churn.get(kv[0], 0), kv[0]))
        top = [(x, k, gr.churn.get(x, 0)) for x, k in top if gr.churn.get(x, 0)][:3]
        rows.append({'header': h, 'includers': incl.get(h, 0), 'units': n, 'lines': gr.files[h][1], 'commits30': c, 'rebuilds30': own + cr,
                     'own': own, 'carried': cr, 'top_carried': top})
    rows.sort(key=lambda r: (-r['rebuilds30'], r['header']))
    return rows


def do_hubs(o, gr, out):
    rows = hub_rows(gr)
    top = rows[:o['top']]
    if o['json']:
        out.append(json.dumps(top, indent=1))
        return 0
    out.append('incl hubs  (%s; game units; rebuilds = unit-rebuilds a month: own = its commits x its units, carried = the commits of what a unit reaches'
               ' only through it)' % gr.label)
    out.append('| header | includers | units | lines | commits 30 d | rebuilds / month | own | carried | top carried (units x commits) |')
    out.append('|---|---|---|---|---|---|---|---|---|')
    for r in top:
        out.append('| %s | %d | %d | %d | %d | %d | %d | %d | %s |' % (r['header'], r['includers'], r['units'], r['lines'], r['commits30'], r['rebuilds30'],
                                                                   r['own'], r['carried'], ', '.join('%s (%dx%d)' % (os.path.basename(x), k, c) for x, k, c in r['top_carried'])))
    out.append('shown %d of %d headers game units reach%s' % (len(top), len(rows), '' if len(top) == len(rows) else '; more: q incl hubs --top %d' % len(rows)))
    return 0


# ------------------------------------------------------------------------------------------------------------------------------ whatif
def parse_edges(gr, args):
    edges = []
    for a in args:
        m = EDGE.match(a)
        if not m:
            raise InclError('an edge is -A:B or +A:B (got %s; PowerShell splits an unquoted -A.h:B: quote it or write --drop A:B / --add A:B)' % a)
        edges.append((m.group(1), gr.find(m.group(2)), gr.find(m.group(3))))
    if not edges:
        raise InclError('incl whatif -A:B|+A:B ...')
    return edges


def whatif(gr, edges, limit=40):
    """the whatif result as a dict (the selftest reads it)"""
    after = gr.with_edits(edges)
    mb, ma = gr.masks(), after.masks()
    km = gr.kind_mask_cached('game')
    rows = []
    for f in sorted(set(mb) | set(ma)):
        if not f.endswith(g.HEADER_EXT):
            continue
        b, a = mb.get(f, 0), ma.get(f, 0)
        if b == a:
            continue
        nb, na = (b & km).bit_count(), (a & km).bit_count()
        c = gr.churn.get(f, 0)
        rows.append({'header': f, 'before': nb, 'after': na, 'before_all': b.bit_count(), 'after_all': a.bit_count(), 'commits30': c, 'cut30': (nb - na) * c})
    rows.sort(key=lambda r: (-r['cut30'], -(r['before_all'] - r['after_all']), r['header']))
    losing = set()
    for f in set(mb) | set(ma):
        losing |= set(gr.units_of(mb.get(f, 0) & ~ma.get(f, 0)))
    idx = nm.Index(gr.source)
    units = []
    for u in sorted(losing, key=lambda u: (g.KINDS.index(gr.kind[u]), u)):
        gone, hits = nm.lost(gr, after, u, idx)
        units.append({'unit': u, 'kind': gr.kind[u], 'lost': sorted(gone),
                      'names': [{'name': nm.show(n), 'from': hits[n][0], 'used_in': hits[n][1]} for n in nm.order(hits)]})
    return {'tree': gr.label, 'edges': ['%s%s:%s' % e for e in edges], 'headers': rows, 'cut30': sum(r['cut30'] for r in rows), 'units': units}


def do_whatif(o, gr, out):
    res = whatif(gr, parse_edges(gr, o['args']))
    if o['json']:
        out.append(json.dumps(res, indent=1))
        return 0
    out.append('incl whatif %s  (%s)' % (' '.join(res['edges']), gr.label))
    out.append('  unit-rebuilds a month cut (game units no longer reaching a header x its commits in 30 days): %d' % res['cut30'])
    out.append('| header | game units before | after | all kinds before | after | commits 30 d | rebuilds / month cut |')
    out.append('|---|---|---|---|---|---|---|')
    lim = None if o['all'] else o['limit']
    for r in res['headers'][:lim]:
        out.append('| %s | %d | %d | %d | %d | %d | %d |' % (r['header'], r['before'], r['after'], r['before_all'], r['after_all'], r['commits30'], r['cut30']))
    if lim is not None and len(res['headers']) > lim:
        out.append('shown %d of %d headers; the rest: --all' % (lim, len(res['headers'])))
    using = [u for u in res['units'] if u['names']]
    clean = [u for u in res['units'] if not u['names']]
    out.append('units that stop reaching a header: %d (%s); %d still use a name only those headers declare:' % (
        len(res['units']), ', '.join('%s %d' % (k, sum(1 for u in res['units'] if u['kind'] == k)) for k in g.KINDS), len(using)))
    for u in using[:lim]:
        ns = u['names']
        out.append('  %s (%s, %d headers lost): %s%s' % (u['unit'], u['kind'], len(u['lost']), '; '.join(
            '%s (%s; used in %s)' % (n['name'], ', '.join(os.path.basename(x) for x in n['from']),
                                     ', '.join(os.path.basename(x) for x in n['used_in'][:2]) + (' +%d' % (len(n['used_in']) - 2) if len(n['used_in']) > 2 else ''))
            for n in ns[:8]), ' ... +%d names' % (len(ns) - 8) if len(ns) > 8 else ''))
    if lim is not None and len(using) > lim:
        out.append('  shown %d of %d units; the rest: --all' % (lim, len(using)))
    if clean:
        out.append('units that lose headers and use none of their names: %d: %s' % (len(clean), ', '.join(u['unit'] for u in clean[:lim]) +
                                                                                   (' ...' if lim is not None and len(clean) > lim else '')))
    out.append('(a text scan: a member / local of the same spelling counts as a use; a forward declaration hiding an incomplete use is not seen)')
    return 0


# ------------------------------------------------------------------------------------------------------------------------------ unit
def sdk_include(root):
    """the SDK's include folder: the tree's own thirdparty, else the main checkout's (a worktree has none: build_viewer.ps1 / unit_cc.py do the same)"""
    p = os.path.join(root, 'thirdparty', 'rexglue-sdk', 'include')
    if os.path.isdir(p):
        return p
    try:
        common = g._git(root, 'rev-parse', '--path-format=absolute', '--git-common-dir').decode().strip()
        p = os.path.join(os.path.dirname(common), 'thirdparty', 'rexglue-sdk', 'include')
        return p if os.path.isdir(p) else None
    except InclError:
        return None


def do_unit(o, gr, out):
    if len(o['args']) != 1:
        raise InclError('incl unit FILE')
    u = gr.find(o['args'][0])
    cl = gr.closure(u)
    pch = gr.forced.get(u)
    pc = gr.closure(pch) if pch else set()
    size = lambda fs: sum(gr.files[f][0] for f in fs)  # noqa: E731
    hdr = lambda fs: sum(1 for f in fs if f.endswith(g.HEADER_EXT))  # noqa: E731
    past = cl - pc
    res = {'unit': u, 'kind': gr.kind.get(u, 'not a unit'), 'forced': pch, 'files': len(cl) - 1, 'headers': hdr(cl), 'bytes': size(cl),
           'pch_files': len(pc), 'pch_bytes': size(pc), 'past_pch_headers': hdr(past), 'past_pch_bytes': size(past), 'admit_mb': None}
    absu = gr.source.abspath(u) if gr.source else None
    if absu and os.path.isfile(absu):
        import admit_estimate as ae
        inc = sdk_include(o['root'])
        args = ['-I', os.path.join(o['root'], 'src')] + (['-I', inc] if inc else []) + (['-include', os.path.join(o['root'], *pch.split('/'))] if pch else [])
        res['admit_mb'] = ae.closure_mb(absu, args, o['root'])
        res['admit_mb_text'] = ae.closure_mb(absu, args, o['root'], precompiled=False)
        res['admit_dirs'] = [os.path.join(o['root'], 'src')] + ([inc] if inc else [])
    if o['json']:
        out.append(json.dumps(res, indent=1))
        return 0
    out.append('incl unit %s  (%s; kind %s; forced include %s)' % (u, gr.label, res['kind'], pch or 'none'))
    out.append('  ours (every #if taken): %d files reached, %d headers, %.0f KB' % (res['files'], res['headers'], res['bytes'] / 1024))
    if pch:
        out.append('  the PCH (%s) reaches %d of ours, %.0f KB; past the PCH: %d headers, %.0f KB' % (pch, len(pc), res['pch_bytes'] / 1024, res['past_pch_headers'],
                                                                                                res['past_pch_bytes'] / 1024))
    if res['admit_mb'] is not None:
        out.append('  admit_estimate.closure_mb (ADMITDYN; quoted and <> includes through -I src%s): %.2f MB past the PCH, %.2f MB parsed as text'
                   % (', the SDK include' if len(res['admit_dirs']) > 1 else '', res['admit_mb'], res['admit_mb_text']))
    elif gr.source and gr.source.rev:
        out.append('  admit_estimate.closure_mb: not with --rev (it reads the files on disk)')
    return 0


def main(argv):
    t0 = time.time()
    o = parse(argv)
    if o['verb'] in (None, 'help'):
        print(__doc__)
        return 0 if o['verb'] == 'help' else 2
    fn = {'reach': do_reach, 'hubs': do_hubs, 'whatif': do_whatif, 'unit': do_unit}.get(o['verb'])
    if fn is None:
        raise InclError('unknown incl verb %s\n%s' % (o['verb'], USAGE))
    gr = load(o)
    out = []
    rc = fn(o, gr, out)
    print('\n'.join(out))
    if not o['json']:
        print('(%.1f s)' % (time.time() - t0))
    return rc


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except InclError as e:
        print('q: %s' % e, file=sys.stderr)
        sys.exit(2)
