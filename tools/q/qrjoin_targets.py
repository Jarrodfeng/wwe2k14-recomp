"""q rjoin --unit N --targets (S111 QMISS7, E2SHARED): the distinct layer (D3D-range) functions one unit calls, each with its qxdk label, size, caller count and the thunk flag.

A unit's `targets` (qrjoin.join: every distinct layer function its functions call, direct or observed indirect) was only counted ("D3D calls 40 (12 distinct)"); the
E2SHARED close-out read the targets from index.db edges in a scratch script. One row per target:
    addr  size  XDK label (lib, rule, confidence)  calls-from-this-unit  name  [thunk flag]
The thunk flag is q gapsort's judgement (qgapsort.non_layer_targets, not copied): a short thunk whose every edge leaves the layer window (sub_82CEBA60: a 12-byte tail
call of memset) is `THUNK out of the layer` = not D3D work, though its address-span XDK label says d3d / image.
"""
import collections


def rows(unit, ix, xdk, lo, hi, label):
    """-> [dict(addr, size, lib, rule, conf, sites, name, thunk)] sorted by calls from the unit (desc), then address.
    unit = a qrjoin unit dict ('targets', 'funcs'); ix = the index.db connection; xdk = the xdk.s1.db connection or None; label(addr) -> a name."""
    import qgapsort
    targets = list(unit['targets'])
    members = {f['f'] for f in unit['funcs']}
    sites = collections.Counter()
    if members and targets:
        mq = ','.join(str(int(m)) for m in members)
        tq = ','.join(str(int(t)) for t in targets)
        for _s, d in ix.execute("select src,dst from edges where kind in ('call','tail') and src in (%s) and dst in (%s)" % (mq, tq)):
            sites[d] += 1
    thunks = qgapsort.non_layer_targets(ix, None, targets, lo, hi)
    out = []
    for t in targets:
        r = ix.execute('select size from funcs where addr=?', (t,)).fetchone()
        x = xdk.execute('select lib,rule,conf from xdk_fn where func=?', (t,)).fetchone() if xdk is not None else None
        out.append({'addr': t, 'size': r[0] if r else None, 'lib': x[0] if x else '', 'rule': x[1] if x else '', 'conf': x[2] if x else '', 'sites': sites.get(t, 0),
                    'name': label(t) or '', 'thunk': thunks.get(t, '')})
    out.sort(key=lambda r: (-r['sites'], r['addr']))
    return out


def print_rows(unit, rs, out=print):
    n_thunk = sum(1 for r in rs if r['thunk'])
    out('unit %d: %d distinct layer targets (%d are thunks out of the layer: not D3D work)' % (unit['unit'], len(rs), n_thunk))
    for r in rs:
        lab = '%s (%s, %s)' % (r['lib'], r['rule'], r['conf']) if r['lib'] else 'no XDK label'
        out('  %08X %6s B  %-24s %3d sites  %s%s' % (r['addr'], r['size'] if r['size'] is not None else '?', lab, r['sites'], r['name'][:50],
                                                       '   THUNK: ' + r['thunk'] if r['thunk'] else ''))
