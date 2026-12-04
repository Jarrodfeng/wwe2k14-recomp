r"""q read pick --units / --no-page (S111 lane PICKUNITS): fact sheets for a NAMED set of units that are already read.

    py tools/q/q.py read pick --units @FILE|N,N,.. --out DIR [--n N] [--skip N]
    py tools/q/q.py read pick --no-page --out DIR [--n N] [--skip N] [--slim] [--vote]

--slim     (S111 PAGEVOTE, qreadvote.py) the header, the stored readings, each function's header line and strings, the callers / callees by page.
--vote     a `proposed: PAGE (callers 14/16 on page, ...)` line from the page vote of the unit's caller / callee units.
--units    exactly the named units (ids separated by comma / whitespace; @FILE = such a list, `#` comments), in PRIORITY order (S112 BATCHPRIO,
           qprio.py: entries / dispatchers > ours (in the reach) > cited > the rest; `--from E[,E] [--depth N]` adds the reach's entries, dispatchers and depth;
           `--order given` keeps the order given).
--no-page  every unit with a stored reading whose BEST reading (qreadbest.py, through qreadsys.latest_units) names no page: the page map is
           qreadcoverage.page_map (a stored system page, or a page the readings name / a bundle reached), the same map `q read coverage`
           uses for "sit in no page". A unit whose system is `other`, `unknown` or empty and that no bundle reached is selected.
Sheets are the reader sheets of every other pick (qsheet.build, earlier=False): an already-read unit's sheet carries its stored readings
(qreadbest.sheet_lines). --n caps the batch, --skip starts later (the next batch). Output DIR/<unit>.txt and DIR/batch.txt.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadsys  # noqa: E402


def parse_units(spec):
    """'12,13 14' or '@FILE' -> [unit ids] in order, duplicates dropped"""
    if spec.startswith('@'):
        with open(spec[1:], encoding='utf-8', errors='replace') as fh:
            spec = '\n'.join(l.split('#', 1)[0] for l in fh)
    out = []
    for t in re.split(r'[\s,]+', spec.strip()):
        if not t:
            continue
        if not re.fullmatch(r'\d+', t):
            raise ValueError('--units: not a unit id: %r' % t)
        if int(t) not in out:
            out.append(int(t))
    return out


def select(c, units=None, no_page=False):
    """-> [(unit, why)]: the named units, or every stored-reading unit on no page. c: a read store connection"""
    if units is not None:
        return [(u, 'named') for u in units]
    import qreadcoverage
    lat = qreadsys.latest_units(c)
    by_unit, _pu = qreadcoverage.page_map(c, '', lat)
    return [(u, 'no page (system: %s)' % (a['system'] or 'none')) for u, a in sorted(lat.items()) if u not in by_unit]


def write(sel, outdir, ctx=None, slim=False, vote=False, voter=None, deep=0, code_first=False):
    """sheets + batch.txt for sel [(unit, why)] -> [(unit, bytes)]. slim / vote: qreadvote (callers / callees by page; the `proposed:` line).
    deep N: the deep-read block of the N biggest functions appended (qreaddeep.py)"""
    import qsheet
    ctx = ctx or qsheet.Ctx()
    ctx.hooks()
    import qshape
    ctx.shapes = getattr(ctx, 'shapes', None) or qshape.Shaper()      # S111 SHAPECLASS: a shape line per function + the unit's page
    os.makedirs(outdir, exist_ok=True)
    if slim or vote:
        import qreadvote
        voter = voter or qreadvote.Voter.real()
    res = []
    for u, why in sel:
        if code_first and deep:                                  # S112 DEEPSHEET2: the decomp first, no stored reading (qreadcodefirst.py)
            import qreadcodefirst
            text, fl = qreadcodefirst.build(ctx, u, deep)
            with open(os.path.join(outdir, '%d.txt' % u), 'w', encoding='utf-8') as fh:
                fh.write(text)
            res.append((u, fl['bytes'], why))
            continue
        text, fl = qsheet.build(ctx, u, earlier=False)
        if slim or vote:
            text = qreadvote.slim_text(text, voter.lines(u, vote)) if slim else qreadvote.with_lines(text, voter.lines(u, vote))
            fl['bytes'] = len(text.encode('utf-8'))
        if deep:
            import qreaddeep
            text += qreaddeep.deep_block(ctx, u, deep)
            fl['bytes'] = len(text.encode('utf-8'))
        with open(os.path.join(outdir, '%d.txt' % u), 'w', encoding='utf-8') as fh:
            fh.write(text)
        res.append((u, fl['bytes'], why))
    with open(os.path.join(outdir, 'batch.txt'), 'w', encoding='utf-8') as fh:
        for u, b, why in res:
            fh.write('%d.txt\tunit %d\t%d B\t%s\n' % (u, u, b, why))
    if deep:
        import qreadissued                                       # S112 DEEPINFER: the deep sheets issued, one short transaction in the read store
        qreadissued.record([u for u, _b, _w in res], outdir)
    import qbatches                                              # S112 BATCHSPLIT: batch_list_NN by count and bytes
    qbatches.write_lists(outdir, [('%d.txt\tunit %d\t%d B\t%s' % (u, u, b, why), b) for u, b, why in res], kind='codefirst' if code_first and deep else None)
    return [(u, b) for u, b, _w in res]


def main(rest):
    def opt(flag, default=None):
        return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else default
    spec = opt('--units')
    if ('--units' in rest) == ('--no-page' in rest) or ('--units' in rest and not spec):
        raise qread.ReadError('q read pick: --units @FILE|N,N,.. or --no-page (one of them), with --out DIR')
    c = qread.open_ro()
    if c is None:
        raise qread.ReadError('q read pick: no read store (nothing stored yet)')
    try:
        sel = select(c, parse_units(spec) if spec else None, '--no-page' in rest)
    finally:
        c.close()
    import qprio                                                 # S112 BATCHPRIO: the priority order (before --skip / --n), its tier in the why column
    why_of = dict(sel)
    sel = [(u, '%s\t%s' % (t, why_of[u])) for u, t in qprio.prioritise([u for u, _w in sel], rest, qprio.units_reach(rest) if qprio.order_mode(rest) != 'given' else None)]
    total = len(sel)
    skip, n = int(opt('--skip', 0)), opt('--n')
    sel = sel[skip:skip + int(n)] if n else sel[skip:]
    outdir = opt('--out')
    if not outdir:
        for u, why in sel:
            print('unit %d  %s' % (u, why))
        print('selected: %d of %d units (no --out: nothing written)' % (len(sel), total))
        return 0
    import qreaddeep
    res = write(sel, outdir, slim='--slim' in rest, vote='--vote' in rest, deep=qreaddeep.parse(rest), code_first='--code-first' in rest)
    print('batch: %d units (of %d selected), %d bytes total -> %s' % (len(res), total, sum(b for _u, b in res), outdir))
    return 0
