r"""qmovie_all (S115 QMOVIE2): the all-rows views of `q movie` (the six answers docs\research\s115\TRON_DATA.md had to script around).

    q movie ids [--free|--taken] [--range A..B] [--json]   one row per movie id: FREE / TAKEN, the rule line that decided it and its source, the totals
    q movie arenas [--key K] [--json]                      the `q movie arena` rows of every arena (every bgNN pac + caen0) in one table, totals per key
    (in `q movie files`)  the per-kind summary: count, Bink, alpha, rates other than 29.97, sizes, frames, audio tracks, bytes
    (in `q movie events`) the banks holding a record of each kind, without --bank

Each row keeps the file offset or code address it was read from (`q movie --check`). Readers: qmovie_data; rules: qmovie_rules; views: qmovie.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qmovie_data as D      # noqa: E402
import qmovie_rules as R     # noqa: E402

FREE_RULE_AT = 'titantron_ids.md "Free in every space" (no file, no MVSW / MVSB name, sets 1..3 clear, no LSD 0 / 1 value, no PRO word, not in the event set, ' \
    'not code-named, not a character / slot id) [C]'


def parse_range(s):
    """'A..B' (or 'N') -> (A, B)"""
    a, _, b = s.partition('..')
    lo, hi = int(a), int(b) if b else int(a)
    if lo > hi:
        raise ValueError('range %s: A > B' % s)
    return lo, hi


# ------------------------------------------------------------------------------------------------------------------------------------ ids

def view_ids(which=None, lo=0, hi=999):
    """`q movie id N` over lo..hi: per id the verdict, every space that takes it, the deciding rule line and its source; which = 'free' / 'taken' / None"""
    import qmovie as Q
    rows, per = [], {}
    tot = dict(free=0, taken=0, free_sheet=0, free_zero=0)
    for n in range(lo, hi + 1):
        r = Q.view_id(n, texts=False)
        d = r['decided']
        row = dict(id=n, verdict='FREE' if r['free'] else 'TAKEN', by=r['by'], set0=r['set0'], rule='%s: %s' % (d['what'], d['value']), at=d['at'])
        if r['free']:
            tot['free'] += 1
            tot['free_sheet' if r['set0'] else 'free_zero'] += 1
        else:
            tot['taken'] += 1
            for b in r['by']:
                per[b] = per.get(b, 0) + 1
        if which is None or (which == 'free') == r['free']:
            rows.append(row)
    return dict(range=[lo, hi], which=which or 'all', rows=rows, totals=tot, taken_by=dict(sorted(per.items(), key=lambda kv: -kv[1])), free_rule=FREE_RULE_AT)


def runs(ids):
    """[1, 2, 3, 7] -> '1-3, 7'"""
    out, i = [], 0
    while i < len(ids):
        j = i
        while j + 1 < len(ids) and ids[j + 1] == ids[j] + 1:
            j += 1
        out.append('%d' % ids[i] if i == j else '%d-%d' % (ids[i], ids[j]))
        i = j + 1
    return ', '.join(out)


def print_ids(r):
    t = r['totals']
    print('movie ids %d..%d (%s): %d FREE (%d sheet: nonzero set 0 byte, %d zero byte), %d TAKEN' % (r['range'][0], r['range'][1], r['which'], t['free'], t['free_sheet'],
                                                                                                     t['free_zero'], t['taken']))
    print('  taken by (an id can be taken by several): %s' % ', '.join('%s %d' % kv for kv in r['taken_by'].items()))
    print('  free rule: %s' % r['free_rule'])
    for x in r['rows']:
        print('  %4d %-5s %s  @%s' % (x['id'], x['verdict'], x['rule'], x['at']))
    free = [x['id'] for x in r['rows'] if x['verdict'] == 'FREE']
    if free:
        print('-- FREE ids shown: %s' % runs(free))
    print('-- %d rows shown; totals over %d..%d: %d FREE, %d TAKEN' % (len(r['rows']), r['range'][0], r['range'][1], t['free'], t['taken']))


# ------------------------------------------------------------------------------------------------------------------------------------ arenas

def view_arenas(key=None):
    """every arena's `q movie arena` rows (the slot look gate is not run here: `q movie arena NN` prints it) in one table, with totals per key"""
    import qmovie as Q
    arenas, rows, tot = [], [], {}
    for ar in Q.all_arenas():
        name = 'caen%d' % ar[1] if ar[0] == 'caen' else 'bg%02d' % ar[1]
        try:
            a = Q.view_arena(ar, key, with_gate=False)
        except D.MovieDataError as e:
            arenas.append(dict(arena=name, keys=[], error=str(e)[:120], at=D.rel(D.arena_pac(ar)[0])))
            continue
        present = [x['key'] for x in a['rows'] if x['present']]
        arenas.append(dict(arena=name, id=a['id'], keys=present, at='%s PACH %d' % (a['pac'], D.arena_pac(ar)[1])))
        for x in a['rows']:
            if not x['present']:
                continue
            t = tot.setdefault(x['key'], dict(key=x['key'], arenas=0, meshes=0, alpha_below_255=0, outside=0, samplers={}, blend={}, cull={}, at=R.TABLE_AT))
            t['arenas'] += 1
            bl = x['blend']
            for me in x['meshes']:
                w = me['words']
                t['meshes'] += 1
                t['alpha_below_255'] += 1 if w['alpha_blends'] else 0
                t['outside'] += 1 if me['outside'] else 0
                t['samplers'][me['sampler']] = t['samplers'].get(me['sampler'], 0) + 1
                g = 'group %d z%d' % (bl['group'], bl['zwrite'])
                t['blend'][g] = t['blend'].get(g, 0) + 1
                cw = '0x%X' % w['cull_word'] if w['cull_word'] is not None else '?'
                t['cull'][cw] = t['cull'].get(cw, 0) + 1
                box = (me['uv_min'] + me['uv_max']) if me['uv_min'] else None
                rows.append(dict(arena=name, key=x['key'], channel=x['channel'], frame=x['frame'], mesh=me['mesh'], verts=me['verts'], effect=me['effect'],
                                 sampler=me['sampler'], cull_word=w['cull_word'], technique=w['technique'], alpha=w['alpha'], tokens=bl['tokens'], byte8=bl['byte8'],
                                 group=bl['group'], zwrite=bl['zwrite'], uv=[round(c, 4) for c in box] if box else None, islands=len(me['islands']),
                                 outside=me['outside'], at=x['at']))
    totals = [tot[k] for k in sorted(tot)]
    return dict(arenas=arenas, rows=rows, totals=totals, with_keys=sum(1 for a in arenas if a['keys']), meshes=len(rows), key=key)


def print_arenas(r):
    print('movie arenas: %d arenas read, %d with screen keys, %d screen meshes%s' % (len(r['arenas']), r['with_keys'], r['meshes'],
                                                                                      ' (key %d only)' % r['key'] if r['key'] is not None else ''))
    print('  %-6s %-4s %3s %-8s %-4s %-12s %-18s %-6s %-4s %-7s %-6s %-4s %-6s %s' % ('arena', 'key', 'ch', 'frame', 'mesh', 'effect', 'sampler', 'cull', 'tech',
                                                                                      'alpha', 'slot+8', 'grp', 'zwrite', 'uv box (u0 v0 u1 v1)  @source'))
    for x in r['rows']:
        fr = ('%dx%d' % tuple(x['frame'])) if x['frame'][0] else 'grab'
        al = '%d..%d' % tuple(x['alpha']) if x['alpha'] else '?'
        cw = '0x%X' % x['cull_word'] if x['cull_word'] is not None else '?'
        print('  %-6s %-4d %3d %-8s %-4d %-12s %-18s %-6s %-4s %-7s 0x%02X   %-4d %-6d %s%s  @%s' % (
            x['arena'], x['key'], x['channel'], fr, x['mesh'], x['effect'], x['sampler'][:18], cw, x['technique'], al, x['byte8'], x['group'], x['zwrite'],
            x['uv'], '  ** outside [0, 1]' if x['outside'] else '', x['at']))
    none = [a['arena'] for a in r['arenas'] if not a['keys'] and not a.get('error')]
    bad = ['%s (%s)' % (a['arena'], a['error']) for a in r['arenas'] if a.get('error')]
    if none:
        print('  no screen key: %s' % ' '.join(none))
    if bad:
        print('  unreadable: %s' % '; '.join(bad))
    print('  totals per key (arenas / meshes / vertex alpha below 255 / UV outside [0, 1] / sampler names / blend group + z write / cull word):')
    for t in r['totals']:
        print('    key %d: %3d arenas, %3d meshes, alpha<255 %3d, outside %2d; %s; %s; cull %s  @%s' % (
            t['key'], t['arenas'], t['meshes'], t['alpha_below_255'], t['outside'], ', '.join('%s x%d' % kv for kv in sorted(t['samplers'].items())),
            ', '.join('%s x%d' % kv for kv in sorted(t['blend'].items())), ', '.join('%s x%d' % kv for kv in sorted(t['cull'].items())), t['at']))
    print('  (blend / z write: the slot record byte +8 from the 50001 tokens, qmovie_rules.slot_blend; alpha: S0 vertex byte 24, qmovie_rules.mesh_words)')


# ------------------------------------------------------------------------------------------------------------------------------------ files summary

def files_summary(rows):
    """per kind (evtmov per tag): count, Bink rows, alpha, rates other than 29.97, sizes, frames, tracks, bytes, versions, sources [C: the header words]"""
    per = {}
    for r in rows:
        k = r['kind'] if r['kind'] != 'evtmov' else 'evtmov/' + r['tag']
        per.setdefault(k, []).append(r)
    out = []
    for k in sorted(per):
        rs = per[k]
        bk = [r for r in rs if r.get('version')]

        def count(f):
            c = {}
            for r in bk:
                v = f(r)
                c[v] = c.get(v, 0) + 1
            return dict(sorted(c.items(), key=lambda kv: (-kv[1], kv[0])))
        src = {}
        for r in rs:
            src[r['source']] = src.get(r['source'], 0) + 1
        fr = [r['frames'] for r in bk]
        by = [r.get('bytes', 0) for r in bk]
        out.append(dict(kind=k, count=len(rs), bink=len(bk), alpha=sum(1 for r in bk if r.get('alpha')),
                        rates_other=sorted([r['name'], r['fps']] for r in bk if r.get('fps') and abs(r['fps'] - 29.97) > 0.01),
                        sizes=count(lambda r: '%dx%d' % (r['width'], r['height'])), frames=[min(fr), max(fr)] if fr else None,
                        tracks=count(lambda r: str(r['tracks'])), bytes=[min(by), max(by)] if by else None, versions=count(lambda r: r['version']), sources=src,
                        at='Bink header words of the %d files (the alpha flag = word 9 bit 0x100000; each file\'s offset: q movie files --kind / --tag; first @%s)' % (
                            len(bk), rs[0]['at'])))
    return out


def print_files_summary(kinds):
    print('  per kind: count (Bink) | alpha | rates other than 29.97 | sizes | frames | audio tracks | bytes')
    for k in kinds:
        odd = k['rates_other']
        oddt = ('%d: %s' % (len(odd), ', '.join('%s %.3f' % (n.split('/')[-1], f) for n, f in odd[:6]) + (' +%d' % (len(odd) - 6) if len(odd) > 6 else ''))) if odd else '0'
        print('    %-12s %4d (%d) | alpha %3d | %s | %s | %s | tracks %s | %s B' % (
            k['kind'], k['count'], k['bink'], k['alpha'], oddt, ', '.join('%s x%d' % kv for kv in k['sizes'].items()),
            '%d..%d' % tuple(k['frames']) if k['frames'] else '-', ', '.join('%s x%d' % kv for kv in k['tracks'].items()) or '-',
            '%d..%d' % tuple(k['bytes']) if k['bytes'] else '-'))


# ------------------------------------------------------------------------------------------------------------------------------------ events: banks per kind

def event_banks(tabs):
    """[dict(kind, records, rows [dict(bank, source, records, at)])]: every bank holding a record of each kind (sub_82332588's kind switch) [C data]"""
    per = {}
    for t in tabs:
        for rr in t.get('records', []):
            k = per.setdefault(rr['kind'], {})
            b = k.setdefault((t['bank'], t['source']), dict(bank=t['bank'], source=t['source'], records=0, at=rr['at']))
            b['records'] += 1
    return [dict(kind=k, records=sum(b['records'] for b in v.values()), banks=len(v), rows=sorted(v.values(), key=lambda b: (b['bank'], b['source'])),
                 at='the EV tables\' command blocks (sub_82332870; kinds by sub_82332588)') for k, v in sorted(per.items())]


def print_event_banks(kb):
    print('  banks per record kind:')
    for k in kb:
        print('    kind %3d: %3d records in %d bank(s): %s' % (k['kind'], k['records'], k['banks'], ', '.join(
            '%d%s x%d' % (b['bank'], '' if b['source'] == 'disc' else ' (%s)' % b['source'], b['records']) for b in k['rows'][:40]) + (
            ' +%d more (--json)' % (len(k['rows']) - 40) if len(k['rows']) > 40 else '')))
