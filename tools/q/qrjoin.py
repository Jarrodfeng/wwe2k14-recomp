r"""q rjoin (S111 lane RENDERJOIN, RENDER100 step 3): the mechanical join between the game's render code and our renderer.

    py tools\q\q.py rjoin [--callers-of LO-HI|ADDR,..|@FILE] [--from ...] [--depth N=0] [--table|--json] [--gaps] [--limit N|--all]
    py tools\q\q.py rjoin --unit N              the functions of one unit: D3D calls, ours per function
    py tools\q\q.py rjoin --ours [--limit N]    the reverse view: our renderer functions (src\renderer*, src\scene*, src\post*, src\assets) that MIRROR
                                                no game function (cites nothing precise), ranked by size
    (also: --d3d LO-HI  the layer whose calls are counted (default 82CA0000-82D00000); --seam  --gaps also lists seam-only units;
     --root DIR  another checkout / a fixture tree for the pairs side; --prefix P  (--ours) one more src prefix; --rebuild  ignore the cache)

GAME SIDE  qreadfrom.reach_set (the same reach as `q read pick --callers-of LO-HI --depth 0`: the gate functions' units + every unit holding a caller).
           A unit's D3D calls = call sites (index.db call / tail edges) from its functions into the D3D layer, plus one per distinct observed /
           static indirect target; "distinct" = distinct D3D functions called. The kinds (draw / texture / target / resolve / shader / state / ?) come
           from the name of each distinct D3D target (the game's, our db's, or the name of ours that cites it): most layer functions carry no name, so `?`
           is large. A unit that holds a layer function itself is `layer`.
OURS SIDE  q pairs (tools\q\qpairs.py): a citation row whose game address lies in a function. Per function: the best PRECISE relation
           (comment / code / claim / seam-why; MIRRORS > WATCHES > CITES), else SEAM (a topic-level seam row only: counted apart, never a pairing),
           else GAP. A unit's status is the best of its functions'; a unit's `ours` lists the paired functions.
RANK       gaps first, by distinct D3D functions called, D3D calls, unit bytes, whether a stored reading (read.s2.db) names a system (not unknown / other).
CACHE      out\harness\index\rjoin.s1.json, keyed on the stamps of index.db, units.s1.db, seen.s1.db, vcall.s*.db, read.s2.db and the pairs table.
SOUNDNESS  a pair says "our code names this game function in a citation", not that the port is right (that is q codediff); a GAP says no
           citation is attributed to the function, not that nothing in ours does it. The reach is q read pick's (callees only, library cut by fan-in).
"""
import argparse
import bisect
import collections
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

VERSION = 1
D3D_RANGE = (0x82CA0000, 0x82D00000)
PRECISE = ('comment', 'code', 'claim', 'seam-why')
RELRANK = {'MIRRORS': 4, 'WATCHES': 3, 'CITES': 2, 'SEAM': 1, 'GAP': 0}
OURS_PREFIXES = ('src/renderer', 'src/scene', 'src/post', 'src/assets')
KINDS = (('draw', r'draw|prim|vertices|vertex_?buf|index_?buf|indices'), ('texture', r'tex|sampler|fetch'),
         ('target', r'render_?target|surface|depth|\brt\b|rt_|framebuffer'), ('resolve', r'resolve|copy'),
         ('shader', r'shader|microcode|ucode'), ('state', r'state|viewport|scissor|blend|stencil|cull|alpha|rop'))


class RjoinError(Exception):
    pass


def _best(a, b):
    return a if RELRANK[a] >= RELRANK[b] else b


def kind_of_name(name):
    n = (name or '').lower()
    for k, rx in KINDS:
        if re.search(rx, n):
            return k
    return '?'


# ---------------------------------------------------------------------------------------------------------------- the ours side

def pair_rows(con):
    """[(game int, ours, file, rel, src, off)] of the pairs table (kind 'file' rows keep their file-scope name)"""
    out = []
    for r in con.execute('SELECT game, ours, file, rel, src, off FROM pairs'):
        try:
            out.append((int(r['game'], 16), r['ours'], r['file'], r['rel'], r['src'], r['off']))
        except ValueError:
            continue
    return out


def owner_map(ix):
    """-> function lookup f(addr) -> function entry or None (the address lies in [start, start+size) of an index function)"""
    rows = list(ix.execute('select addr,size from funcs order by addr'))
    starts = [a for a, _s in rows]
    sizes = [s or 4 for _a, s in rows]

    def of(a):
        i = bisect.bisect_right(starts, a) - 1
        if i >= 0 and a < starts[i] + max(sizes[i], 4):
            return starts[i]
        return None
    return of, dict(zip(starts, sizes))


def by_func(rows, owner, want):
    """{func: {(ours, file): [best precise rel or SEAM, set of src]}} for the functions in `want`"""
    d = collections.defaultdict(dict)
    for game, ours, file, rel, src, _off in rows:
        f = owner(game)
        if f is None or f not in want:
            continue
        r = rel if src in PRECISE else 'SEAM'
        cur = d[f].get((ours, file))
        if cur is None:
            d[f][(ours, file)] = r
        else:
            d[f][(ours, file)] = _best(cur, r)
    return d


def status_of(pairs):
    """the best status of {(ours, file): rel}: MIRRORS > WATCHES > CITES > SEAM > GAP"""
    s = 'GAP'
    for r in pairs.values():
        s = _best(s, r)
    return s


# ---------------------------------------------------------------------------------------------------------------- the game side

def d3d_calls(ctx, g, d3d):
    """-> ({func: call sites into the layer}, {func: set(distinct layer targets)}): direct call / tail sites + one per indirect target"""
    lo, hi = min(d3d), max(d3d)
    sites = collections.Counter()
    direct = collections.defaultdict(set)
    for s, d in ctx.ix.execute("select src,dst from edges where kind in ('call','tail') and dst>=? and dst<=?", (lo, hi)):
        if d in d3d and s not in d3d:
            sites[s] += 1
            direct[s].add(d)
    dist = collections.defaultdict(set)
    for f, outs in g.out.items():
        if f in d3d:
            continue
        for t in outs:
            if t in d3d:
                dist[f].add(t)
    for f, ts in dist.items():
        sites[f] += len(ts - direct.get(f, set()))
    return sites, dist


def reading_of(ctx):
    """{unit: (system, purpose)}: the BEST stored reading of each unit (qreadbest.py)"""
    import qread
    import qreadbest
    c = qread.open_ro(None)
    if c is None:
        return {}
    try:
        return {u: (b['system'] or '', (b['purpose'] or '').replace('\n', ' ')) for u, b in qreadbest.best_rows(c).items()}
    finally:
        c.close()


def join(gates, entries, depth, d3d, pairs_con, ctx=None, root=None):
    """the whole join -> dict (see main): units ranked, summary"""
    import qreadfrom
    import qsheet
    import qourssheet
    ctx = ctx or qsheet.Ctx()
    fol = qourssheet.follows_index(root) if root else {}      # S111 OURSSHEET: our functions whose stored `follows:` names a game function [L], never a pairing
    ctx, g, ents, res = qreadfrom.reach_set(entries, depth, qreadfrom.LIB_K, 'on', 'all', qreadfrom.SLOT_K, ctx, 'on', gates)
    owner, size = owner_map(ctx.ix)
    sites, dist = d3d_calls(ctx, g, d3d)
    rows = pair_rows(pairs_con)
    want = set()
    for u, _d in res['units']:
        want.update(g.members.get(u, ()))
    pf = by_func(rows, owner, want)
    # names of the layer targets: the game's, our db's, and the name of ours that cites it
    ours_names = collections.defaultdict(list)
    for game, ours, _f, _rel, _src, _o in rows:
        if game in d3d:
            ours_names[game].append(ours)
    tkind = {}

    def target_kind(t):
        if t not in tkind:
            nm = ' '.join([(ctx.label(t) or '')] + ours_names.get(t, []))
            tkind[t] = kind_of_name(nm)
        return tkind[t]
    rd = reading_of(ctx)
    units = []
    for u, d in res['units']:
        mem = sorted(g.members.get(u, ()))
        funcs = []
        calls = 0
        tset = set()
        ours = {}
        ours_l = {}
        for f in mem:
            for fl, nm, _model in fol.get(f, ()):
                ours_l[(nm, fl)] = True
            fp = pf.get(f, {})
            st = status_of(fp)
            c = sites.get(f, 0)
            calls += c
            tset |= dist.get(f, set())
            for k, r in fp.items():
                ours[k] = _best(ours.get(k, 'GAP'), r)
            funcs.append({'f': f, 'size': size.get(f, 0), 'calls': c, 'distinct': len(dist.get(f, ())), 'status': st,
                          'ours_l': ['%s|%s' % (nm, fl) for nm, fl, _m in fol.get(f, ())][:4],
                          'ours': ['%s|%s|%s' % (o, fl, r) for (o, fl), r in sorted(fp.items(), key=lambda kv: -RELRANK[kv[1]])][:6]})
        top = max(funcs, key=lambda x: (x['calls'], x['distinct'], x['size'])) if funcs else None
        if top is not None and top['calls'] == 0:
            top = max(funcs, key=lambda x: x['size'])
        kinds = collections.Counter(target_kind(t) for t in tset)
        sysn, purpose = rd.get(u, ('', ''))
        units.append({
            'unit': u, 'depth': d, 'nfunc': len(mem), 'bytes': sum(x['size'] for x in funcs), 'calls': calls, 'distinct': len(tset),
            'kinds': dict(kinds), 'targets': sorted(tset), 'layer': any(f in d3d for f in mem),
            'top': top['f'] if top else None, 'top_name': (ctx.label(top['f']) or '') if top else '',
            'system': sysn, 'purpose': purpose, 'status': status_of(ours), 'ours_l': ['%s|%s' % k for k in ours_l],
            'ours': [list(k) + [r] for k, r in sorted(ours.items(), key=lambda kv: -RELRANK[kv[1]])],
            'fn_paired': sum(1 for x in funcs if x['status'] in ('MIRRORS', 'WATCHES', 'CITES')),
            'd3d_fn': sum(1 for x in funcs if x['calls']),
            'd3d_fn_paired': sum(1 for x in funcs if x['calls'] and x['status'] in ('MIRRORS', 'WATCHES', 'CITES')),
            'funcs': funcs})
    for x in units:
        x['has_reading'] = bool(x['system'] or x['purpose'])
        x['named_system'] = x['system'] not in ('', 'unknown', 'other')
    units.sort(key=lambda x: (RELRANK[x['status']], -x['distinct'], -x['calls'], -x['bytes'], 0 if x['named_system'] else 1, x['unit']))
    return {'units': units, 'nfuncs_reached': len(res['funcs']), 'gates': len(gates), 'depth': depth}


def summarize(units):
    """summary dict over the non-layer units (layer units are counted apart)"""
    body = [x for x in units if not x['layer']]
    s = {'units': len(units), 'layer': len(units) - len(body), 'body': len(body)}
    s['by_status'] = dict(collections.Counter(x['status'] for x in body))
    s['paired'] = sum(1 for x in body if x['status'] in ('MIRRORS', 'WATCHES', 'CITES'))
    s['gap'] = s['by_status'].get('GAP', 0)
    s['seam_only'] = s['by_status'].get('SEAM', 0)
    s['calls_paired'] = sum(x['calls'] for x in body if x['status'] in ('MIRRORS', 'WATCHES', 'CITES'))
    s['calls_gap'] = sum(x['calls'] for x in body if x['status'] == 'GAP')
    s['d3d_fn'] = sum(x['d3d_fn'] for x in body)
    s['d3d_fn_paired'] = sum(x['d3d_fn_paired'] for x in body)
    sysd = collections.defaultdict(lambda: collections.Counter())
    for x in body:
        sysd[x['system'] or '(no reading)']['paired' if x['status'] in ('MIRRORS', 'WATCHES', 'CITES') else ('seam' if x['status'] == 'SEAM' else 'gap')] += 1
    s['by_system'] = {k: dict(v) for k, v in sorted(sysd.items(), key=lambda kv: -sum(kv[1].values()))}
    return s


# ---------------------------------------------------------------------------------------------------------------- the reverse view

def ours_view(root, pairs_con, prefixes):
    """our functions under `prefixes` that carry no MIRRORS pair: [{file, name, lines, rel}] ranked by size, + per-file totals"""
    import qpairs
    import qsym
    mir = set()
    anyc = {}
    for r in pairs_con.execute("SELECT ours, file, rel, src FROM pairs WHERE kind = 'func'"):
        if r['src'] in PRECISE:
            anyc[(r['ours'], r['file'])] = _best(anyc.get((r['ours'], r['file']), 'GAP'), r['rel'])
            if r['rel'] == 'MIRRORS':
                mir.add((r['ours'], r['file']))
    out = []
    nfiles = 0
    allfn = 0
    for rel in sorted(qpairs._walk(root)):
        if not rel.startswith(prefixes):
            continue
        try:
            s = qsym.Src(root, rel)
            ow = qpairs.Owners(s) if s.text else None
        except (OSError, ValueError):
            continue
        if ow is None:
            continue
        nfiles += 1
        lines = collections.Counter()
        for sp in ow.fn_list:
            if sp['end'] is None:
                continue
            lines[sp['qual'] or sp['name']] += sp['end'] - sp['start'] + 1
        for name, n in lines.items():
            allfn += 1
            if (name, rel) not in mir:
                out.append({'file': rel, 'name': name, 'lines': n, 'rel': anyc.get((name, rel), 'GAP')})
    out.sort(key=lambda x: (-x['lines'], x['file'], x['name']))
    return {'files': nfiles, 'functions': allfn, 'no_mirror': out}


# ---------------------------------------------------------------------------------------------------------------- cache + output

def _stamps(pairs_db):
    import qnames
    import qpairs
    import qread
    import qseen
    import qunits
    import qcodestamp   # S111 TOOLBATCH1 (qcache_lint): the cache is keyed on the code that joins too
    return '|'.join('%s=%s' % (os.path.basename(p), qpairs._stamp(p)) for p in
                    (qnames.INDEX_DB, qunits.UNITS_DB, qseen.SEEN_DB, qseen.vdb_file(), qread.READ_DB, pairs_db,
                     os.path.join(os.path.dirname(pairs_db), 'ours_read.s1.db'))) + '|code=' + qcodestamp.stamp('qrjoin.py', 'qreadfrom.py')


def _cache_get(path, key):
    try:
        with open(path, encoding='utf-8') as f:
            d = json.load(f)
        return d.get(key)
    except (OSError, ValueError):
        return None


def _cache_put(path, key, val):
    try:
        with open(path, encoding='utf-8') as f:
            d = json.load(f)
    except (OSError, ValueError):
        d = {}
    d = {k: v for k, v in list(d.items())[-3:]}
    d[key] = val
    tmp = path + '.tmp'
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(d, f)
    os.replace(tmp, path)


def fmt_ours(x, n=3):
    if not x['ours']:
        return 'GAP' if x['status'] == 'GAP' else x['status']
    mark = {'MIRRORS': 'M', 'WATCHES': 'W', 'CITES': 'C', 'SEAM': 's'}
    prec = [o for o in x['ours'] if o[2] != 'SEAM']
    seam = [o for o in x['ours'] if o[2] == 'SEAM']
    parts = ['%s [%s] %s' % (o[0][:38], mark[o[2]], os.path.basename(o[1])) for o in prec[:n]]
    if len(prec) > n:
        parts.append('+%d more' % (len(prec) - n))
    if seam:
        parts.append('seam-only x%d' % len(seam) if not prec else '(+%d seam)' % len(seam))
    return '; '.join(parts)


def fmt_kinds(k):
    return ' '.join('%s%d' % (a, b) for a, b in sorted(k.items(), key=lambda kv: -kv[1]))


def fmt_ours_l(items, n=3):
    """the `ours [L]` cell: our functions whose stored `follows:` answer names a function of this unit (a model's lead, apart from citation pairs)"""
    if not items:
        return ''
    names = [i.split('|')[0].split('(')[0] for i in items]
    return ' | ours [L] ' + '; '.join(x[:38] for x in names[:n]) + (' +%d more' % (len(names) - n) if len(names) > n else '')


def print_units(units, limit, title):
    print(title)
    print('  %-6s %-10s %-34s %5s %5s %-3s %-22s %s' % ('unit', 'status', 'top function', 'd3d', 'dist', 'fn', 'system', 'ours  (| ours [L] = stored follows: answers, never counted as paired)'))
    for x in units[:limit]:
        nm = ('%08X %s' % (x['top'], x['top_name']))[:34] if x['top'] else ''
        sysn = x['system'] or ('(layer)' if x['layer'] else '-')
        print('  %-6d %-10s %-34s %5d %5d %-3d %-22s %s' % (x['unit'], x['status'] + ('*' if x['layer'] else ''), nm, x['calls'], x['distinct'],
                                                            x['nfunc'], sysn[:22], fmt_ours(x) + fmt_ours_l(x.get('ours_l'))))
        extra = []
        if x['purpose']:
            extra.append('reading: ' + x['purpose'][:110])
        if x['kinds']:
            extra.append('D3D kinds: ' + fmt_kinds(x['kinds']))
        extra.append('%d bytes, d3d fns paired %d of %d' % (x['bytes'], x['d3d_fn_paired'], x['d3d_fn']))
        print('         ' + ' | '.join(extra))
    if len(units) > limit:
        print('  ... %d more (--limit N or --all)' % (len(units) - limit))


def print_summary(s, j):
    print('summary: %d units reached (%d functions, %d gates, depth %d): %d hold a layer function (`*`, apart), %d render-calling units' %
          (s['units'], j['nfuncs_reached'], j['gates'], j['depth'], s['layer'], s['body']))
    st = s['by_status']
    print('  paired %d (MIRRORS %d, WATCHES %d, CITES %d), seam-only %d (topic-level, not a pairing), GAP %d' %
          (s['paired'], st.get('MIRRORS', 0), st.get('WATCHES', 0), st.get('CITES', 0), s['seam_only'], s['gap']))
    print('  D3D call sites: %d in paired units, %d in GAP units; functions calling the layer: %d, of them in a pair: %d' %
          (s['calls_paired'], s['calls_gap'], s['d3d_fn'], s['d3d_fn_paired']))
    print('  by system (stored reading; paired / seam-only / gap):')
    for k, v in s['by_system'].items():
        print('    %-22s %4d / %4d / %4d' % (k[:22], v.get('paired', 0), v.get('seam', 0), v.get('gap', 0)))


def print_unit_funcs(x, ctx_label):
    print('unit %d: %s, %d functions, %d bytes, D3D calls %d (%d distinct)  reading: %s' %
          (x['unit'], x['status'], x['nfunc'], x['bytes'], x['calls'], x['distinct'], (x['system'] + ': ' + x['purpose'])[:140] if x['has_reading'] else '(none)'))
    for f in sorted(x['funcs'], key=lambda y: (-y['calls'], -y['size'])):
        o = '; '.join('%s [%s] %s' % (p.split('|')[0][:36], p.split('|')[2][:1], os.path.basename(p.split('|')[1])) for p in f['ours'][:3])
        print('  %08X %-9s %5d B  d3d %3d (%2d)  %s  %s%s' % (f['f'], f['status'], f['size'], f['calls'], f['distinct'], ctx_label(f['f']), o, fmt_ours_l(f.get('ours_l'))))


def main(argv, out=None):
    ap = argparse.ArgumentParser(prog='q rjoin', add_help=True)
    ap.add_argument('gates', nargs='*', help='@FILE / LO-HI gate list (same as --callers-of)')
    ap.add_argument('--callers-of')
    ap.add_argument('--from', dest='frm')
    ap.add_argument('--depth', type=int, default=0)
    ap.add_argument('--d3d', help='LO-HI of the layer whose calls are counted (default 82CA0000-82D00000)')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--gaps', action='store_true')
    ap.add_argument('--seam', action='store_true')
    ap.add_argument('--unit', type=int)
    ap.add_argument('--targets', action='store_true', help='with --unit: the distinct layer targets (qxdk label, size, calls, thunk flag)')
    ap.add_argument('--ours', action='store_true')
    ap.add_argument('--prefix', action='append', default=[])
    ap.add_argument('--root')
    ap.add_argument('--rebuild', action='store_true')
    ap.add_argument('--limit', type=int, default=30)
    ap.add_argument('--all', action='store_true')
    a = ap.parse_args(argv)
    limit = 10 ** 9 if a.all else a.limit
    import qpairs
    import qreadfrom
    import qxdk
    root = qpairs._root(a.root)
    con, _info = qpairs.update(a.root)
    try:
        pdb = qpairs.db_path(a.root)
        cpath = os.path.join(os.path.dirname(pdb), 'rjoin.s1.json')
        stamps = _stamps(pdb)
        if a.ours:
            prefixes = tuple(OURS_PREFIXES) + tuple(p.replace('\\', '/') for p in a.prefix)
            key = json.dumps(['ours', VERSION, root, stamps, prefixes])
            res = None if a.rebuild else _cache_get(cpath, key)
            if res is None:
                res = ours_view(root, con, prefixes)
                _cache_put(cpath, key, res)
            lst = res['no_mirror']
            if a.json:
                print(json.dumps(res, indent=1))
                return 0
            tot = sum(x['lines'] for x in lst)
            print('rjoin --ours: %d of our %d functions in %d files under %s MIRROR no game function (%d lines); %d cite one without MIRRORS (WATCHES / CITES)' %
                  (len(lst), res['functions'], res['files'], ' '.join(p.replace('src/', 'src\\') + '*' for p in prefixes), tot,
                   sum(1 for x in lst if x['rel'] != 'GAP')))
            byfile = collections.Counter()
            for x in lst:
                byfile[x['file']] += x['lines']
            print('  files by lines of unmirrored code: ' + ', '.join('%s %d' % (f, n) for f, n in byfile.most_common(8)))
            print('  %6s  %-9s %-60s %s' % ('lines', 'relation', 'function', 'file'))
            for x in lst[:limit]:
                print('  %6d  %-9s %-60s %s' % (x['lines'], x['rel'] if x['rel'] != 'GAP' else 'none', x['name'][:60], x['file']))
            if len(lst) > limit:
                print('  ... %d more (--limit N or --all)' % (len(lst) - limit))
            return 0
        gtext = a.callers_of or ' '.join(a.gates) or None
        gates = qreadfrom.parse_entries(gtext) if gtext else []
        entries = qreadfrom.parse_entries(a.frm) if a.frm else []
        if not gates and not entries:
            gates = qreadfrom.functions_in(*D3D_RANGE)
        if a.d3d:
            d3d = set(qreadfrom.parse_entries(a.d3d))
        elif qxdk.lib_set_of(gtext):          # S111 XDKLIB: --callers-of lib:d3d,xg counts those libraries' functions as the layer
            d3d = qxdk.lib_set_of(gtext)
        else:
            d3d = set(qreadfrom.functions_in(*D3D_RANGE))
        key = json.dumps(['join', VERSION, root, stamps, sorted(gates), sorted(entries), a.depth, sorted(d3d)])
        j = None if a.rebuild else _cache_get(cpath, key)
        if j is None:
            j = join(gates, entries, a.depth, d3d, con, root=root)
            _cache_put(cpath, key, j)
        units = j['units']
        s = summarize(units)
        if a.json:
            print(json.dumps({'summary': s, 'units': units}, indent=1))
            return 0
        if a.unit is not None:
            hit = [x for x in units if x['unit'] == a.unit]
            if not hit:
                raise RjoinError('unit %d is not in the reach (%d units)' % (a.unit, len(units)))
            import qsheet
            ctx = qsheet.Ctx()
            if a.targets:       # S111 QMISS7: the unit's distinct layer targets with label, size, thunk flag
                import qrjoin_targets
                lo, hi = min(d3d), max(d3d) + 1
                try:
                    xd = qxdk.open_xdk()
                except Exception:  # noqa: BLE001 - no XDK labels: the rows say so
                    xd = None
                qrjoin_targets.print_rows(hit[0], qrjoin_targets.rows(hit[0], ctx.ix, xd, lo, hi, lambda t: (ctx.label(t) or '')[:50]))
                return 0
            print_unit_funcs(hit[0], lambda f: (ctx.label(f) or '')[:40])
            return 0
        if a.targets:
            raise RjoinError('--targets goes with --unit N')
        if a.gaps:
            sel = [x for x in units if not x['layer'] and (x['status'] == 'GAP' or (a.seam and x['status'] == 'SEAM'))]
            print_units(sel, limit, 'rjoin --gaps: %d units with no citation attributed%s, ranked by distinct D3D functions, D3D calls, reading, bytes' %
                        (len(sel), ' (+ seam-only)' if a.seam else ''))
        else:
            print_units(units, limit, 'rjoin: %d units (gaps first)' % len(units))
        print_summary(s, j)
        return 0
    finally:
        con.close()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
