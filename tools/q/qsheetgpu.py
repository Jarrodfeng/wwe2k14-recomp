r"""q sheet, the `gpu:` facts (S111 RENDER100 step 2, lane SHEETGPU). A sheet's `out outside N:` line names only the callees that have a name, and
most of the D3D / XGraphics layer is unnamed (measured 2026-11-28: of 442 sheets of units that call the layer directly, 105 named a layer callee),
so a labeller could not see the calls that make a unit render code. This module lists, per function, each D3D-layer callee by address and db /
game name with its number of call sites, and the unit totals for the header. A function or unit without such a call gets nothing (the sheet is unchanged).
The same three edge sources as the reach walk (qreadfrom.reach_set): direct call / tail edges (index.db), OBSERVED indirect targets (seen.s1.db,
`obs`) and STATIC indirect targets (vcall icall_target, `ind`); without the indirect ones most reached units show no layer call at all."""
import collections

# RENDER100: the D3D / XG layer = functions starting in [LO, HI) (the range qread pick --callers-of 82CA0000-82D00000 walks); one constant, the unit tests move it
D3D_LO, D3D_HI = 0x82CA0000, 0x82D00000
CAP = 8


def is_gpu_callee(a, d3d=None):
    """the ONE membership test of a D3D / XG layer callee. Today the address range. XDKLIB (the lib labels of this region: D3D / XG / xcompress / IO)
    switches this to the d3d + xg labels of lib.s1.db when they exist (lib.s1.db holds none yet: Bink / Havok / Lua / Wwise / zlib only, 2026-11-28)."""
    dlo, dhi = d3d or (D3D_LO, D3D_HI)
    return dlo <= a < dhi or (d3d is None and a in _record_layer())


_RECORD = None


def _record_layer():
    """S111 RENDERGATES: the game's render RECORD layer (the functions that queue draws / state for the render thread: the command-list
    recorders, the thread-block state wrappers, the state-recorder vtable's words, the render_cmd_* / render_record_* functions) counts
    as a GPU callee too: most render units reach the GPU only through it (the gather's 453 sheets: 18 showed a D3D-direct line). One
    source: every 8-hex word of docs\\research\\s111\\RENDERGATES_gates.txt (its `lib:` line is not a word). Empty when the file is absent."""
    global _RECORD
    if _RECORD is None:
        import os
        import re
        p = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'docs', 'research', 's111', 'RENDERGATES_gates.txt')
        try:
            with open(p, encoding='utf-8') as fh:
                body = re.sub(r'#[^\n]*', '', fh.read())
            _RECORD = frozenset(int(w, 16) for w in re.findall(r'\b[0-9A-Fa-f]{8}\b', body))
        except OSError:
            _RECORD = frozenset()
    return _RECORD
TAGS = {'d': '', 'o': ' obs', 'i': ' ind'}      # how the call is known: direct edge, observed indirect, static indirect


class PerFunc(dict):
    """{src func: Counter} plus .drop {target: reason}: the layer-window targets that are not D3D work (qgapsort.non_layer_targets). The counters
    keep them (so a sheet can name them) but every count and `real` view leaves them out."""
    drop = {}


def xdk_for(c):
    """the qxdk labels non_layer_targets also reads (the xg library); None when they cannot be opened (the thunk rule alone then applies)"""
    try:
        import qxdk
        return qxdk.open_xdk()
    except Exception:
        return None


def calls(c, lo, hi, d3d=None, xdk=None):
    """-> PerFunc {src func: Counter {(callee, how): call sites}} for calls from funcs in [lo, hi] into the D3D range; how = d direct / tail, o observed
    indirect, i static indirect. Targets in the layer window that are not D3D work (a memset thunk, an xg library function: the ONE judgement
    q gapsort makes, qgapsort.non_layer_targets, reused) stay in the counters and are listed in .drop; line / header / real_calls leave them out."""
    out = PerFunc()
    def add(s, d, how, n):
        if is_gpu_callee(d, d3d):
            out.setdefault(s, collections.Counter())[(d, how)] += n
    for s, d, n in c.ix.execute("select src,dst,count(distinct site) from edges where src between ? and ? and kind in ('call','tail') group by src,dst", (lo, hi)):
        add(s, d, 'd', n)
    for s, d, n in c.seen.execute('select func,target,count(distinct site) from seen where func between ? and ? group by func,target', (lo, hi)):
        add(s, d, 'o', n)
    for s, d, n in c.vc.execute('select i.func,t.target,count(distinct i.site) from icall_target t join icall i on i.site=t.site '
                                'where i.func between ? and ? group by i.func,t.target', (lo, hi)):
        add(s, d, 'i', n)
    dlo, dhi = d3d or (D3D_LO, D3D_HI)
    ts = {a for cnt in out.values() for a, _h in cnt if dlo <= a < dhi}
    if ts:
        import qgapsort
        out.drop = qgapsort.non_layer_targets(c.ix, xdk, ts, dlo, dhi)
    return out


def drop_text(c, drop, a):
    """`82CEBA60 (memset thunk, not D3D)`: the thunk's destination name when the db has one, else the reason as q gapsort words it"""
    r = drop[a]
    import re
    m = re.match(r'thunk out of the layer to sub_([0-9A-Fa-f]{8})', r)
    if m:
        nm = c.label(int(m.group(1), 16))
        nm = re.sub(r'[\(\[].*$', '', nm) if nm else ''
        what = ('%s thunk' % nm) if nm else r
    else:
        what = r
    return '%08X (%s, not D3D)' % (a, what)


def real_calls(per_func):
    """{func: Counter} with the dropped targets removed (a function left with none is not in it)"""
    out = {}
    for s, cnt in per_func.items():
        k = collections.Counter({key: n for key, n in cnt.items() if key[0] not in per_func.drop})
        if k:
            out[s] = k
    return out


def line(c, cnt, drop=None):
    """the ` gpu:` line of one function: callees sorted by sites (direct first), then address; at most CAP, then +N more. `drop` = PerFunc.drop:
    those targets are not counted and are named `ADDR (what, not D3D)` after the real ones"""
    drop = drop or {}
    real = collections.Counter({k: n for k, n in cnt.items() if k[0] not in drop})
    items = sorted(real.items(), key=lambda kv: (-kv[1], kv[0][1] != 'd', kv[0]))
    parts = []
    for (a, how), n in items[:CAP]:
        nm = c.label(a)
        parts.append('%08X%s x%d%s' % (a, (' ' + nm) if nm else '', n, TAGS[how]))
    gone = sorted({a for a, _h in cnt if a in drop})
    for a in gone:
        parts.append('%s x%d' % (drop_text(c, drop, a), sum(n for (x, _h), n in cnt.items() if x == a)))
    return ' gpu: %d D3D funcs, %d call sites%s%s' % (len(set(a for a, _ in real)), sum(real.values()), (': ' + '; '.join(parts)) if parts else '',
                                                     (' +%d more' % (len(items) - CAP)) if len(items) > CAP else '')

def header(per_func, c=None):
    """the unit header line, or None when no function of the unit calls the layer. Dropped targets (PerFunc.drop) are not counted; a unit whose
    only layer-window calls are dropped ones says `gpu: 0 D3D calls` and names them (no GPU evidence)"""
    drop = getattr(per_func, 'drop', {})
    n = collections.Counter()
    dist = set()
    nfun = 0
    gone = set()
    for v in per_func.values():
        hit = False
        for (a, how), k in v.items():
            if a in drop:
                gone.add(a)
                continue
            n[how] += k
            dist.add(a)
            hit = True
        nfun += hit
    if not n and not gone:
        return None
    s = 'gpu: %d D3D calls (%d direct, %d observed indirect, %d static indirect) from %d funcs, %d distinct D3D funcs called' % (
        sum(n.values()), n['d'], n['o'], n['i'], nfun, len(dist))
    if gone:
        s += '; not D3D: ' + ', '.join(drop_text(c, drop, a) if c else '%08X (%s, not D3D)' % (a, drop[a]) for a in sorted(gone))
    return s