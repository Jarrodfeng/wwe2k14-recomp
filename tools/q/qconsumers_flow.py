r"""q consumers over the flow walk (S111 CONSRB lane B): --from FUNC [--ret | --arg rN], --global ADDR.

    py tools/q/q.py consumers --from sub_X [--ret | --arg rN] [--off N [--span M]] [--json] [--why SITE]
    py tools/q/q.py consumers --global ADDR [--off N] ...
    py tools/q/q.py consumers --class VT [--off N] [--reads | --writes]          (S111 FLOWCLASS: every object of the class: tools\q\qflow_class.py)
    py tools/q/q.py consumers --field OFF [--from FUNC ... | --class VT] [--value]  (the word read at +OFF is the origin; on the flow index)
    knobs: --fan N (default 24) / --wide, --max-facts N (default 200000), --depth K (an optional cap; default none), --no-indirect, --no-cache (no flow
           index: the pass run on demand for each function the walk touches; --global needs the index), --cuts N (functions printed per cut reason)

The walk (tools\q\qflow.py over the flow index tools\q\qflow_db.py; call targets tools\q\qflow_targets.py) runs to its fixed point: no depth, no
function limit. Every load / store through the object is listed per offset (OBJ + N, `seen as +o from ATOM = OBJ+d` when the pointer was not the
object's start), marked [C] (every edge on its path exact, at an exact offset) or [L] (a superset edge: a slot set, an icall narrow / cand set, an observed
caller; or an indexed row: a stride / a loop lattice whose index the walk does not know, S112 FLOWGAPS).
What the walk could not follow is a named cut, printed whole and grouped by reason, then function. The verdict line says NO READER [C] only with 0 hits,
0 cuts and every hop exact or a sound superset; --global adds the escape line (NONE [C], or every row that holds the pointer elsewhere).
Accepted and ignored for one session (S111 CONSRB): --holders N, --slot-sites, --limit N (the walk has no such ration).
"""
import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qconsumers_hold as hold  # noqa: E402  (print_cuts: the QMISS5 print shape)
import qflow  # noqa: E402
import qflow_targets  # noqa: E402

EXIT_BUILDING = 75


class FlowConsumersError(Exception):
    pass


def open_src(con, lazy, need_index):
    """-> (qflow.Src, what it reads). A held build lock: a --from walk runs lazily, a --global one exits 75 (never waits, never starts a second build)"""
    import qflow_db
    if lazy:
        if need_index:
            raise FlowConsumersError('--global needs the flow index (the reverse lookup of a global): drop --no-cache')
        return qflow.Src(index_con=con), 'the pass run on the listing now (--no-cache)'
    c = qflow_db.open_db(wait=False)
    if c is None:
        h = qflow_db.holder()
        if need_index:
            print('flow index is being built by pid %s since %s (~1 min): re-run' % (h or ('?', '?')), file=sys.stderr)
            raise SystemExit(EXIT_BUILDING)
        return qflow.Src(index_con=con), 'the pass run on the listing now (the flow index is being built by pid %s)' % ((h or ('?',))[0],)
    return qflow.Src(con=c, index_con=con), 'the flow index %s' % os.path.basename(qflow_db.db_path())


def name(con, f):
    if f is None:
        return '?'
    r = con.execute('SELECT name FROM funcs WHERE addr = ?', (f,)).fetchone() if con is not None else None
    return r[0] if r and r[0] else 'sub_%08X' % f


def offkey(d):
    return str(d[0]) if not d[1] else '%d+%d*n' % (d[0], d[1])


def result_of(res, con, mode, off=None, span=0, rw=None):
    by = {}
    for h in res.hits.values():
        if not qflow.wanted(h, off, span, rw):
            continue
        by.setdefault(h['d'], []).append(h)
    offsets = {}
    for d in sorted(by, key=lambda d: (d[1] != 0, d[0], d[1])):
        rows = []
        for h in sorted(by[d], key=lambda h: (h['rw'], h['site'])):
            seen = ''
            if h['base'] != (0, 0):
                seen = '%s (seen as %+d from %s = OBJ%s)' % (qflow.dtext(h['d']), h['seen'], h['atom'], qflow.dtext(h['base']))
            rows.append({'off': offkey(d), 'rw': h['rw'], 'func': name(con, h['func']), 'func_addr': h['func'], 'site': h['site'], 'rel': h['site'] - h['func'],
                         'width': h['width'], 'stride': h['stride'], 'mark': h['mark'], 'letter': qflow.hit_letter(h), 'seen_as': seen, 'how': h['how'],
                         'paths': [qflow.path_text(res, h['fid'])]})
        offsets[offkey(d)] = rows
    cut_at = {}
    for c in sorted(res.cuts.values(), key=lambda c: (c['reason'], c['func'] or 0, c['site'] or 0)):
        cut_at.setdefault(c['reason'], []).append({
            'site': '0x%08X' % c['site'] if c['site'] else None, 'func': name(con, c['func']) if c['func'] else '',
            'off': ('+0x%X' % (c['site'] - c['func'])) if c['func'] and c['site'] else '', 'reg': c['atom'] or '', 'detail': c['detail']})
    return {'mode': mode, 'origin': res.origin, 'origin_sites': res.origin_sites, 'offsets': offsets,
            'coverage': {'facts': res.facts, 'functions_scanned': len(res.funcs), 'cut': {k: len(v) for k, v in cut_at.items()}, 'cut_at': cut_at,
                         'hits': sum(len(v) for v in offsets.values()), 'compares': res.cmp, 'stale_not_read': res.stale_skipped, 'null_returns': res.null_returns},
            'verdict': qflow.verdict(res, mode, off, span, rw),
            'escapes': [{'func': name(con, e['func']), 'site': '0x%08X' % e['site'], 'where': e['where'], 'followed': e['followed'], 'detail': e['detail']}
                        for e in sorted(res.escapes.values(), key=lambda e: (e['func'] or 0, e['site'] or 0))],
            'class': {str(d): ['0x%08X' % v for v in sorted(vs)] for d, vs in sorted(res.vts.items())}, 'notes': res.notes}


def print_result(r, out=print, cuts=hold.CUT_FUNCS, seconds=None, src_what=''):
    out('q consumers: %s  [flow walk over %s: %d facts in %d functions%s]' % (
        r['origin'], src_what, r['coverage']['facts'], r['coverage']['functions_scanned'], ', %.1f s' % seconds if seconds is not None else ''))
    if not r['offsets']:
        out('  no load or store through this pointer was found')
    for off, hs in r['offsets'].items():
        rd = [h for h in hs if h['rw'] == 'R']
        wr = [h for h in hs if h['rw'] == 'W']
        us = [h for h in hs if h['rw'] == 'U']
        out('+%s: %d read(s) in %d function(s), %d write(s) in %d function(s)%s' % (off, len(rd), len({h['func_addr'] for h in rd}), len(wr), len({h['func_addr'] for h in wr}),
                                                                         ', %d consumer(s) (--value)' % len(us) if us else ''))
        for h in hs:
            extra = ' stride %d' % h['stride'] if h['stride'] else ''
            out('    %s 0x%08X %s+0x%X w%d%s [%s]%s%s   %s' % (h['rw'], h['site'], h['func'], h['rel'], h['width'], extra, h['letter'],
                                                       ('  ' + h['seen_as']) if h['seen_as'] else '', ('  (%s)' % h['how']) if h['how'] else '', h['paths'][0]))
    for line in r['verdict']:
        out(line)
    c = r['coverage']
    out('coverage: origin %d site(s); %d facts in %d functions; %d compare(s) of the pointer (no value leaves a compare); %d stale register(s) its callee never reads; '
        '%d return(s) on the equal edge of a null compare (0, not the object)' % (r['origin_sites'], c['facts'], c['functions_scanned'], c['compares'], c['stale_not_read'],
                                                                                 c['null_returns']))
    hold.print_cuts(c['cut_at'], out, cuts)
    for n in r['notes'][:8]:
        out('  note: ' + n)


def main(a, con, res):
    """a: the parsed arguments of qconsumers.main; res: name -> address"""
    ign = [f for f, v in (('--holders', a.holders), ('--slot-sites', getattr(a, 'slot_sites', False)), ('--limit', a.limit != getattr(a, 'limit_default', a.limit))) if v]
    t0 = time.time()
    cls_src = None
    if a.glob is not None:
        g = int(a.glob, 16) if not a.glob.lower().startswith('0x') else int(a.glob, 0)
        origins, mode, origin = qflow.origins_global(g), 'global', 'the object whose pointer the word [0x%08X] holds' % g
    elif getattr(a, 'cls', None) is not None or a.field is not None:
        import qflow_class
        cls_src, what = open_src(con, a.no_cache, a.field is None or not a.frm)
        tg = qflow_targets.Targets.open(con, fan=a.fan, wide=a.wide)
        try:
            origins, mode, origin = qflow_class.origins_of(cls_src, tg, getattr(a, 'cls', None), a.field, [res(f) for f in a.frm], a)
        except LookupError as ex:
            raise FlowConsumersError(str(ex))
    else:
        f = res(a.frm[0])
        if a.arg:
            k = int(a.arg[1:]) - 3
            if not 0 <= k <= 7:
                raise FlowConsumersError('%r is not an argument register (r3 ... r10)' % a.arg)
            origins, mode, origin = qflow.origins_arg(f, k), 'arg', 'argument %s of %s' % (a.arg, name(con, f))
        else:
            origins, mode, origin = qflow.origins_ret(f), 'ret', 'the value returned by %s' % name(con, f)
    if cls_src is not None:
        src = cls_src
    else:
        src, what = open_src(con, a.no_cache, mode == 'global')
        tg = qflow_targets.Targets.open(con, fan=a.fan, wide=a.wide)
    rw = 'R' if getattr(a, 'reads', False) else 'W' if getattr(a, 'writes', False) else None
    result = qflow.walk(src, tg, origins, depth=a.depth, max_facts=a.max_facts, no_indirect=a.no_indirect, value=getattr(a, 'value', False))
    if mode == 'global':
        w4 = [x for x in result.origin_loads if x[2] in ('direct', 'phi') and x[3] == 4]
        origin += ': %d loads in %d functions (qflow_db.loads_of_global; + %d wider / loop-advanced), %d writer(s) walked from the stored value' % (
            len(w4), len({x[0] for x in w4}), len(result.origin_loads) - len(w4), len(result.origin_writers))
    result.origin = origin
    r = result_of(result, con, mode, a.off, a.span, rw)
    if a.why:
        for line in qflow.why(result, int(a.why, 16) if not a.why.lower().startswith('0x') else int(a.why, 0)):
            print(line)
        return 0
    if a.json:
        print(json.dumps(r, indent=1))
        return 0
    if ign:
        print('(%s: accepted and ignored: the walk runs to its fixed point; S111 CONSRB)' % ', '.join(ign))
    print_result(r, cuts=a.cuts, seconds=time.time() - t0, src_what=what)
    if a.off is not None and r['coverage']['cut_at']:
        print('  (the cuts are every path the walk cut, for every offset: --off %d filters the hits only)' % a.off)
    return 0
