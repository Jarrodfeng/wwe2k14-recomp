r"""q gapsort (S111 lane GAPSORT, RENDER100 step "sort the gaps"): put every GAP unit of `q rjoin --gaps` in exactly one bucket, with the rule
and the evidence printed per unit.

    py tools\q\q.py gapsort [--bucket A|B|C|D|E|S|U] [--page P] [--all] [--json] [--md] [--groups DIR] [--feed-tsv FILE] [--callers-of @FILE]

BUCKETS (decided by call edges and tables, in this order; the stored reading is a printed signal, and decides only the U conflict rule)
  B LIBRARY       `q lib` labels the unit third-party (Havok ...), or every function of it carries an XDK library label (qxdk: d3d xg xcomp file
                  image xaudio xapi) - library code is not ours to port.
  A REPLAY        no direct D3D-layer call, and the unit IS or CALLS a function of the render RECORD layer: an rcmd appender / handler (q rcmd
                  opcode rows) or a member of the gate file's record-layer list. Every opcode such a function can emit is an opcode of the
                  game's interpreter sub_82BB53D0, and `q rcmd --gaps` is 0: our replay (src\nf\replay_native.h) runs each through the game's own
                  handler. A unit whose appender / handler opcode has no replay row is U, never A.
  C DATA BUILD    no D3D / record-layer edge, and a function of the unit is a WRITER of a field of the scene feed's table (out\feed\feed_keyed.tsv,
                  `q feed`): our renderer reads that field, so the build is covered by the read.
  D BOOKKEEPING   no edge to the render layer at all (neither a D3D-layer call nor a record-layer edge, static / observed / indirect): it cannot
                  issue a draw / state / pass; or a one-function state getter / setter of at most TINY_BYTES with only state / unnamed D3D targets.
  E DRAW PATH     a direct call into the D3D layer (draw / state / target / resolve / shader / texture / unnamed target) that is not a tiny setter:
                  the unit issues work our renderer must reproduce and no citation of ours names it.
                  NOT COUNTED as a D3D call (S111 E2SHARED): a target in the layer window that is not D3D work. That is a thunk of at most THUNK_BYTES
                  whose every call / tail edge leaves the layer (sub_82CEBA60, the zero-fill memset(r3, 0, r4): 40 of the 43 old E2 units called only it),
                  or a function qxdk labels a CPU library of DROP_LIBS at high / medium (xg: sub_82CFCDD0). The evidence names what was not counted.
  S SETTLED       (S111 GAPCLOSE) a unit the rules put in E, whose function carries a live [C] claim row `settled=COVERED` or `settled=HABIT` (the
                  structured column of tools\handback\claims.py, read by tools\q\qsettled.py): a research note already closed it, the note is
                  named in the evidence with the rule it left. A function with a `settled=DIFFERS` row keeps the unit in E, marked "lead: DIFFERS
                  in NOTE" (our build differs, the note says where). Only E moves; the verdict is never read from prose.
  U UNSURE        the rule cannot decide: an appender that also calls D3D, an appender / handler opcode with no replay row, a unit with no
                  layer edge whose stored reading says draw / post / 2d / frame, a texbuild-family unit (stored system render100_texbuild) with no
                  feed writer: our reading of its output is unproven (the texbuild page itself says "no read sites, no feed bar row").
SOUNDNESS  GAP = no citation of ours is attributed to the function (q rjoin), not that nothing of ours does it. A / B / C / D are claims about
           what the unit can reach; they say nothing about whether the port is right. D "no edge" is about the call graph q read pick walks (static,
           observed and class edges); a unit reached only by the picker's class / neighbour expansion lands there.
INPUTS     q rjoin --json (its cache), q rcmd --json, the gate file's record-layer list, the index graph, q lib, qxdk labels, the feed tsv,
           read.s2.db system_unit (render100_texbuild), the RENDER100 group files (--groups DIR, default out\r100\groups; page = file name).
"""
import argparse
import collections
import contextlib
import csv
import io
import json
import os
import re
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qsettled  # noqa: E402  (facts_of reads qsettled.decide)

DEFAULT_GATES = '@docs/research/s111/RENDERGATES_gates.txt'
XDK_B = ('d3d', 'xg', 'xcomp', 'file', 'image', 'xaudio', 'xapi')
TINY_BYTES = 128
THUNK_BYTES = 16                        # a layer-window target this small whose every edge leaves the layer is a utility thunk, not D3D work
DROP_LIBS = ('xg',)                     # qxdk libraries inside the layer window that are CPU code (XGraphics: tiling / compression), not device work
TEXBUILD_MIN_BYTES = 300
READING_RENDER = ('render:draw', 'render:post', 'render:2d', 'render:frame')
BUCKETS = ('A', 'B', 'C', 'D', 'E', 'S', 'U')
BUCKET_NAMES = {'A': 'COVERED BY REPLAY', 'B': 'LIBRARY', 'C': 'CPU DATA BUILD (read by ours)', 'D': 'ENGINE SETUP / BOOKKEEPING',
                'E': 'REAL DRAW-PATH GAP', 'S': 'SETTLED BY A NOTE', 'U': 'UNSURE'}


class GapsortError(Exception):
    pass


def hx(a):
    return '%08X' % a


def tag_of(purpose):
    m = re.match(r'\s*\[([^\]]*)\]', purpose or '')
    return m.group(1) if m else ''


def fmt_ops(ops):
    ops = sorted(set(ops))
    return 'op ' + ','.join(str(o) for o in ops[:6]) + ('+%d' % (len(ops) - 6) if len(ops) > 6 else '')


# ---------------------------------------------------------------------------------------------------------------- the rules

def classify(f):
    """f = the facts of one unit (see `facts_of`) -> (bucket, rule, evidence). Pure: the selftest plants these dicts. The D3D counts in f are
    the ones left after `strip_targets`; f['dropped'] = [(target, reason)] of the layer-window targets not counted (named in the evidence)."""
    b, rule, ev = _classify(f)
    st, why = f.get('settled') or (None, '')       # qsettled.decide: a live [C] `settled=` row on a function of the unit
    if b == 'E' and st == 'settled':
        return 'S', 'S1 settled by a note', '%s (was %s: %s)' % (why, rule.split()[0], ev)
    if b == 'E' and st == 'lead':
        ev += '; lead: ' + why
    gone = f.get('dropped') or []
    if gone:
        ev += '; %d layer-window target(s) not counted: %s' % (len(gone), ', '.join('sub_%s %s' % (hx(t), r) for t, r in gone[:2]))
    return b, rule, ev


def _classify(f):
    """the bucket rules on the facts (classify adds the not-counted targets to the evidence)"""
    calls = f.get('calls', 0)
    kinds = f.get('kinds') or {}
    self_ops = f.get('self_ops') or {}          # {function: [opcode]} of the unit's own appender / handler functions
    c_ops = f.get('c_ops') or {}                # {gate function: [opcode]} appender / handler functions the unit calls
    rec_self = f.get('rec_self') or []          # functions of the unit that are in the record-layer list
    c_rec = f.get('c_rec') or []                # record-layer functions the unit calls
    bad_ops = sorted(set(f.get('uncovered_ops') or []))
    lib = f.get('lib')
    if lib:
        return 'B', 'B1 third-party library', 'q lib: %s (%s)' % (lib[0], lib[1])
    labs = f.get('xdk_libs') or []
    if labs and all(x in XDK_B for x in labs):
        return 'B', 'B2 XDK library', 'all %d functions labelled: %s' % (len(labs), ','.join(sorted(set(labs))))
    if calls and self_ops:
        return 'U', 'U1 appender that also calls D3D', 'appender %s (%s) and %d direct D3D call(s)' % (
            ','.join(hx(a) for a in sorted(self_ops)[:3]), fmt_ops([o for v in self_ops.values() for o in v]), calls)
    if not calls and (self_ops or rec_self or c_ops or c_rec):
        if bad_ops:
            return 'U', 'U2 record opcode without a replay row', 'opcode(s) %s have no replay row in q rcmd' % ','.join(str(o) for o in bad_ops[:6])
        if self_ops:
            return 'A', 'A1 appender / handler', '%s is the game\'s own %s' % (', '.join(hx(a) for a in sorted(self_ops)[:3]),
                                                                              fmt_ops([o for v in self_ops.values() for o in v]))
        if rec_self:
            return 'A', 'A2 record-layer function', 'in the record-layer list: %s' % ', '.join(hx(a) for a in sorted(rec_self)[:3])
        if c_ops:
            return 'A', 'A3 calls appender / handler', 'calls %s (%s)' % (', '.join(hx(a) for a in sorted(c_ops)[:3]),
                                                                          fmt_ops([o for v in c_ops.values() for o in v]))
        return 'A', 'A4 calls record layer', 'calls %s' % ', '.join(hx(a) for a in sorted(c_rec)[:3])
    if calls:
        big = sorted(k for k in kinds if k not in ('?', 'state'))
        if f.get('nfunc', 0) == 1 and f.get('bytes', 0) <= TINY_BYTES and not big:
            return 'D', 'D2 tiny state function', '1 function of %d bytes, D3D targets %s' % (f.get('bytes', 0), ','.join(sorted(kinds)) or '?')
        return 'E', 'E1 draw-path call' if big else 'E2 D3D call (unnamed target)', '%d D3D call(s), %d distinct, kinds %s%s' % (
            calls, f.get('distinct', 0), ','.join('%s%d' % (k, v) for k, v in sorted(kinds.items())) or '?',
            ('; also calls record layer' if (c_ops or c_rec or rec_self) else ''))
    feed = f.get('feed') or []
    if feed:
        return 'C', 'C1 feed writer', 'writes a field our renderer reads (q feed): %s' % '; '.join(feed[:2])
    tag = f.get('tag', '')
    if tag in READING_RENDER:
        return 'U', 'U3 reading says render, no layer edge', 'stored reading [%s] but no D3D call and no record-layer edge' % tag
    if f.get('texbuild') and (f.get('bytes', 0) >= TEXBUILD_MIN_BYTES or f.get('nfunc', 0) > 1):
        return 'U', 'U4 texbuild, read by ours unproven', 'stored system render100_texbuild, %d bytes, no feed writer row' % f.get('bytes', 0)
    return 'D', 'D1 no edge to the render layer', 'no D3D call, no record-layer edge, %d function(s) %d bytes%s' % (
        f.get('nfunc', 0), f.get('bytes', 0), '; texbuild family (small)' if f.get('texbuild') else '')


# ---------------------------------------------------------------------------------------------------------------- the inputs

def run_json(mod, argv, *extra):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = mod.main(argv, *extra)
    if rc not in (0, None):
        raise GapsortError('%s exited %s' % (mod.__name__, rc))
    txt = buf.getvalue()
    i = txt.find('{')
    if i < 0:
        raise GapsortError('%s printed no JSON' % mod.__name__)
    return json.loads(txt[i:])


def record_layer(gates_text, root):
    """the gate file's non-library addresses (the record layer) -> set of function addresses"""
    if not gates_text.startswith('@'):
        raise GapsortError('--callers-of must be @FILE: the record layer is the file\'s address list')
    p = gates_text[1:]
    if not os.path.isabs(p):
        p = os.path.join(root, p)
    out = set()
    try:
        with open(p, encoding='utf-8') as fh:
            for line in fh:
                if line.lstrip().startswith('#') or line.lstrip().startswith('lib:'):
                    continue
                out.update(int(t, 16) for t in line.split() if re.fullmatch(r'[0-9A-Fa-f]{8}', t))
    except OSError as e:
        raise GapsortError('cannot read the gate file %s: %s' % (p, e))
    return out


def rcmd_tables(res):
    """-> ({function: [op]} appenders, {function: [op]} handlers, {op: uncovered?}) from `q rcmd --json`"""
    app = collections.defaultdict(list)
    hand = collections.defaultdict(list)
    bad = set()
    for o in res['ops']:
        for a in o['appenders']:
            app[int(a['func'].replace('sub_', ''), 16)].append(o['op'])
        if o['handler']:
            hand[int(o['handler'].replace('sub_', ''), 16)].append(o['op'])
        if o.get('gap'):
            bad.add(o['op'])
    return app, hand, bad


def feed_writers(path):
    """{function: 'file:line field'} from the q feed tsv (top_writers), {} when the file is missing"""
    out = {}
    if not path or not os.path.exists(path):
        return out
    with open(path, encoding='utf-8', newline='') as fh:
        rd = csv.DictReader(fh, delimiter='\t')
        for r in rd:
            for m in re.findall(r'(?:sub_|0x)([0-9A-Fa-f]{8})', r.get('top_writers') or ''):
                out.setdefault(int(m, 16), '%s:%s %s' % (r.get('file', ''), r.get('line', ''), r.get('addr', '')))
    return out


def groups_of(path):
    """{unit: page} from out\\r100\\groups\\*.txt ('## unit N, ...' lines; the page is the file name)"""
    out = {}
    if not path or not os.path.isdir(path):
        return out
    for fn in sorted(os.listdir(path)):
        if not fn.endswith('.txt'):
            continue
        page = 'render100_' + fn[:-4]
        with open(os.path.join(path, fn), encoding='utf-8', errors='replace') as fh:
            for line in fh:
                m = re.match(r'## unit (\d+),', line)
                if m:
                    out.setdefault(int(m.group(1)), page)
    return out


def texbuild_units():
    import qread
    p = qread.READ_DB
    if not os.path.exists(p):
        return set()
    c = sqlite3.connect('file:%s?mode=ro' % p.replace('\\', '/'), uri=True)
    try:
        return {r[0] for r in c.execute("select unit_id from system_unit where system = 'render100_texbuild'")}
    finally:
        c.close()


def layer_edges(con, lo, hi):
    """{src: Counter(dst)}: the index.db call / tail sites into the layer window [lo, hi) from outside it (the direct sites qrjoin.d3d_calls counts)"""
    out = collections.defaultdict(collections.Counter)
    for s, d in con.execute("select src,dst from edges where kind in ('call','tail') and dst>=? and dst<?", (lo, hi)):
        if not lo <= s < hi:
            out[s][d] += 1
    return out


def non_layer_targets(con, xdk, targets, lo, hi):
    """{target: reason} for the layer-window targets that are not D3D work: a thunk of at most THUNK_BYTES whose every call / tail edge leaves
    the window (sub_82CEBA60: a tail call of memset sub_82C79530 with fill 0), or a function qxdk labels a library of DROP_LIBS at high / medium
    confidence (xg: sub_82CFCDD0). A thunk INTO the window (sub_82CA87B8 -> sub_82CA76F8) stays a D3D target."""
    out = {}
    for t in sorted(targets):
        r = con.execute('select size from funcs where addr=?', (t,)).fetchone()
        size = r[0] if r else None
        es = [e[0] for e in con.execute("select dst from edges where src=? and kind in ('call','tail')", (t,))]
        if size is not None and size <= THUNK_BYTES and es and not any(lo <= d < hi for d in es):
            out[t] = 'thunk out of the layer to sub_%s' % hx(es[0])
            continue
        if xdk is not None:
            x = xdk.execute('select lib, conf from xdk_fn where func=?', (t,)).fetchone()
            if x and x[0] in DROP_LIBS and x[1] in ('high', 'medium'):
                out[t] = 'XDK library %s (%s)' % (x[0], x[1])
    return out


def strip_targets(calls, distinct, kinds, tsites, drop, kind_of):
    """a unit's D3D counts without the targets in `drop`. tsites = {target: the unit's call sites into it (its direct sites, or 1 for a target
    seen only as an indirect edge, as qrjoin counts)}; kind_of(target) = the kind qrjoin gave it -> (calls, distinct, kinds, [(target, reason)])"""
    gone = [(t, drop[t]) for t in sorted(tsites) if t in drop]
    k2 = dict(kinds)
    for t, _r in gone:
        k = kind_of(t)
        if k2.get(k):
            k2[k] -= 1
            if not k2[k]:
                del k2[k]
    return max(0, calls - sum(tsites[t] for t, _r in gone)), max(0, distinct - len(gone)), k2, gone


def facts_of(x, app, hand, bad_ops, rec, graph, xdk, libcon, feed, texb, qlib, ledges=None, drop=None, kind_of=None, layer=None, settled=None):
    """one rjoin unit dict -> the facts `classify` reads (its D3D counts without the `drop` targets: strip_targets)"""
    fs = [f['f'] for f in x['funcs']]
    own = set(fs)
    outs = set()
    for f in fs:
        outs |= graph.out.get(f, set())
    outs -= own
    self_ops = {}
    for f in fs:
        ops = app.get(f, []) + hand.get(f, [])
        if ops:
            self_ops[f] = ops
    c_ops = {}
    for t in outs:
        ops = app.get(t, []) + hand.get(t, [])
        if ops:
            c_ops[t] = ops
    labs = []
    for f in fs:
        r = xdk.execute('select lib from xdk_fn where func=?', (f,)).fetchone() if xdk is not None else None
        labs.append(r[0] if r else None)
    labs = [l for l in labs] if all(l is not None for l in labs) else []
    lib = qlib.lookup(x['unit'], libcon) if libcon is not None else None
    ops_all = [o for v in list(self_ops.values()) + list(c_ops.values()) for o in v]
    calls, distinct, kinds, gone = x['calls'], x['distinct'], x['kinds'], []
    if drop:
        lo, hi = layer
        tsites = collections.Counter()
        for f in fs:
            direct = (ledges or {}).get(f, {})
            for t, n in direct.items():
                tsites[t] += n
            for t in graph.out.get(f, set()):
                if lo <= t < hi and t not in direct:
                    tsites[t] += 1
        calls, distinct, kinds, gone = strip_targets(calls, distinct, kinds, tsites, drop, kind_of or (lambda _t: '?'))
    return {'unit': x['unit'], 'nfunc': x['nfunc'], 'bytes': x['bytes'], 'calls': calls, 'distinct': distinct, 'kinds': kinds, 'dropped': gone,
            'tag': tag_of(x['purpose']), 'lib': tuple(lib[:2]) if lib else None, 'xdk_libs': labs, 'self_ops': self_ops, 'c_ops': c_ops,
            'rec_self': sorted(own & rec), 'c_rec': sorted(outs & rec), 'uncovered_ops': [o for o in ops_all if o in bad_ops],
            'feed': [feed[f] + ' (sub_%s)' % hx(f) for f in fs if f in feed], 'texbuild': x['unit'] in texb, 'calls_rjoin': x['calls'],
            'settled': qsettled.decide(fs, settled) if settled else None}


def build(a, con):
    """-> {'rows': [row], 'counts': {...}, 'notes': [...]} for the real index"""
    import qlib
    import qpairs
    import qrcmd
    import qreadfrom
    import qrjoin
    import qsheet
    import qxdk
    vmap = qsettled.verdicts()
    root = qpairs._root(None)
    gates = a.callers_of or DEFAULT_GATES
    notes = []
    rj = run_json(qrjoin, ['--callers-of', gates, '--json'])
    if con.row_factory is None:
        con.row_factory = sqlite3.Row         # qrcmd reads its rows by column name (the verb's own connection has it)
    rc = run_json(qrcmd, ['--json'], con)
    app, hand, bad = rcmd_tables(rc)
    rec = record_layer(gates, root)
    gaps = [x for x in rj['units'] if x['status'] == 'GAP' and not x['layer']]
    ctx = qsheet.Ctx()
    graph = qreadfrom.load_graph(ctx)
    xdk = qxdk.open_xdk()
    libcon = qlib.open_lib()
    ftsv = a.feed_tsv or os.path.join(root, 'out', 'feed', 'feed_keyed.tsv')
    feed = feed_writers(ftsv)
    if not feed:
        notes.append('feed rows not read (%s missing or without writers): bucket C cannot fire; run `py tools\\q\\q.py feed` first' % ftsv)
    gdir = a.groups or os.path.join(root, 'out', 'r100', 'groups')
    pages = groups_of(gdir)
    if not pages:
        notes.append('no RENDER100 group files at %s: pages are not known (every unit is "(no page)", texbuild units "render100_texbuild")' % gdir)
    texb = texbuild_units()
    layer = qrjoin.D3D_RANGE
    ledges = layer_edges(con, *layer)
    targets = set()
    for d in ledges.values():
        targets |= set(d)
    for outs in graph.out.values():
        targets |= {t for t in outs if layer[0] <= t < layer[1]}
    drop = non_layer_targets(con, xdk, targets, *layer)
    if drop:
        notes.append('%d layer-window target(s) are not D3D work and are not counted as D3D calls: %s%s' % (
            len(drop), ', '.join('sub_%s (%s)' % (hx(t), r) for t, r in sorted(drop.items())[:4]), ' ...' if len(drop) > 4 else ''))

    def kind_of(t):
        return qrjoin.kind_of_name(ctx.label(t) or '')
    rows = []
    for x in gaps:
        f = facts_of(x, app, hand, bad, rec, graph, xdk, libcon, feed, texb, qlib, ledges, drop, kind_of, layer, vmap)
        b, rule, ev = classify(f)
        page = pages.get(x['unit']) or ('render100_texbuild' if x['unit'] in texb else '(no page)')
        rows.append({'unit': x['unit'], 'bucket': b, 'rule': rule, 'evidence': ev, 'page': page, 'calls': f['calls'], 'bytes': x['bytes'],
                     'nfunc': x['nfunc'], 'funcs': [g['f'] for g in x['funcs']], 'system': x['system'], 'reading': x['purpose'], 'top': x['top'],
                     'calls_rjoin': x['calls'], 'dropped': ['%s %s' % (hx(t), r) for t, r in f['dropped']]})
    return {'rows': rows, 'gaps': len(gaps), 'rjoin_gaps': rj['summary']['gap'], 'notes': notes, 'gates': gates}


# ---------------------------------------------------------------------------------------------------------------- the output

def counts_of(rows):
    c = collections.Counter(r['bucket'] for r in rows)
    byrule = collections.Counter((r['bucket'], r['rule']) for r in rows)
    return c, byrule


def ranked(rows, bucket):
    """rows of a bucket ranked by page, then D3D calls, then bytes"""
    sel = [r for r in rows if r['bucket'] == bucket]
    sel.sort(key=lambda r: (r['page'], -r['calls'], -r['bytes'], r['unit']))
    return sel


def unit_line(r, width=110):
    fa = sorted(r.get('funcs') or [], key=lambda a: (a != r['top'], a))
    top = ('sub_%s%s ' % (','.join(hx(a) for a in fa[:3]), ('+%d' % (len(fa) - 3)) if len(fa) > 3 else '')) if fa else ''
    rd = (r['reading'] or '(no stored reading)').replace('\n', ' ')
    return '  %-6d %-5s %-34s %s | %s | reading: %s' % (r['unit'], r['bucket'], r['rule'][:34], top, r['evidence'], rd[:width])


def print_counts(res, out):
    rows = res['rows']
    c, byrule = counts_of(rows)
    print('gapsort: %d gap units sorted (q rjoin --gaps lists %d): %s' % (len(rows), res['rjoin_gaps'], ' '.join('%s %d' % (b, c.get(b, 0)) for b in BUCKETS)), file=out)
    for b in BUCKETS:
        print('  %s %-30s %4d' % (b, BUCKET_NAMES[b], c.get(b, 0)), file=out)
        for (bb, rule), n in sorted(byrule.items()):
            if bb == b:
                print('        %-44s %4d' % (rule, n), file=out)
    for n in res['notes']:
        print('  note: ' + n, file=out)


def print_bucket(res, b, out, page=None):
    sel = [r for r in ranked(res['rows'], b) if page is None or r['page'] == page]
    cur = None
    print('bucket %s %s: %d units (by RENDER100 page, then D3D calls)' % (b, BUCKET_NAMES[b], len(sel)), file=out)
    for r in sel:
        if r['page'] != cur:
            cur = r['page']
            print(' [%s]' % cur, file=out)
        print(unit_line(r), file=out)


def md_tables(res):
    rows = res['rows']
    c, byrule = counts_of(rows)
    L = ['| bucket | units |', '|---|---|']
    for b in BUCKETS:
        L.append('| %s %s | %d |' % (b, BUCKET_NAMES[b], c.get(b, 0)))
    L.append('| total | %d |' % len(rows))
    L += ['', '| bucket | rule | units |', '|---|---|---|']
    for (b, rule), n in sorted(byrule.items()):
        L.append('| %s | %s | %d |' % (b, rule, n))
    for b in ('E', 'S', 'U'):
        L += ['', '### %s list (%d)' % (b, c.get(b, 0)), '']
        cur = None
        for r in ranked(rows, b):
            if r['page'] != cur:
                cur = r['page']
                L += ['', '**%s**' % cur, '', '| unit | function(s) | rule | evidence | reading |', '|---|---|---|---|---|']
            rd = (r['reading'] or '(none)').replace('|', '/').replace('\n', ' ')[:140]
            L.append('| %d | %s | %s | %s | %s |' % (r['unit'], ','.join('sub_' + hx(a) for a in (r.get('funcs') or [])[:3]), r['rule'], r['evidence'].replace('|', '/'), rd))
    return '\n'.join(L)


def main(argv, con=None, out=None):
    out = out or sys.stdout
    if con is None:
        import qnames
        con = qnames.ro(qnames.INDEX_DB)
    ap = argparse.ArgumentParser(prog='q gapsort', add_help=True)
    ap.add_argument('--bucket', choices=BUCKETS)
    ap.add_argument('--page')
    ap.add_argument('--all', action='store_true', help='every unit of every bucket with its rule and evidence')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--md', action='store_true', help='the markdown tables of docs/research/s111/GAPSORT.md')
    ap.add_argument('--groups')
    ap.add_argument('--feed-tsv')
    ap.add_argument('--callers-of')
    a = ap.parse_args(argv)
    res = build(a, con)
    if a.json:
        print(json.dumps(res, indent=1), file=out)
        return 0
    if a.md:
        print(md_tables(res), file=out)
        return 0
    print_counts(res, out)
    if a.all:
        for b in BUCKETS:
            print_bucket(res, b, out, a.page)
    elif a.bucket:
        print_bucket(res, a.bucket, out, a.page)
    else:
        for b in ('E', 'U'):
            print_bucket(res, b, out, a.page)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
