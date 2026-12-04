r"""q read pick --weak PAGE_PREFIX --out DIR (S111 lane DEEPEN): the weakest member units of the pages, as sheets in batches (qbatches.py: PER_BATCH sheets, BUDGET bytes).

    py tools/q/q.py read pick --weak render100 --out DIR

Selects every member unit (qclaimview.page_units) of every stored page whose name starts with PAGE_PREFIX (`render100` = render100 and render100_*)
whose BEST reading (qreadbest, through qreadsys.latest_units) is low confidence or says `unknown` (confidence, system or purpose), AND on whose
functions no live [C] claim is lodged (qclaimview.live over qclaimview.all_rows; a function's unit = qclaimview.unit_index). A unit with no stored
reading is not selected (it has no best reading; q read pick --feed / --all take it).
Sheets are the reader sheets of every other pick (qsheet.build, earlier=False: stored readings on top) plus a `decomp:` line after the first line:
the unit's three biggest functions by size, the `q decomp` calls the labeller should run. DIR/<unit>.txt, DIR/batch_list_NN (NN from 01, split by
qbatches.py, same columns as batch.txt). Per-page counts are printed (a unit on several pages counts on each; a sheet is written once).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402

TOP = 3


def is_weak(a):
    """a: a latest_units answer"""
    return a['confidence'] == 'low' or 'unknown' in (a['system'].strip().lower(), a['purpose'].strip().lower())


def claimed_units(rows, unit_of):
    """units holding a live [C] claim on one of their functions"""
    import qclaimview
    out = set()
    for r in qclaimview.live(rows)[0]:
        if str(r.get('mark') or '') == 'C':
            a = qclaimview.addr_of(r)
            u = unit_of(a) if a is not None else None
            if u is not None:
                out.add(u)
    return out


def select(c, prefix, rows, unit_of):
    """-> ({page: [unit]} the selected units per page, [unit] all selected, sorted)"""
    import qclaimview
    import qreadsys
    lat = qreadsys.latest_units(c)
    claimed = claimed_units(rows, unit_of)
    per, allu = {}, set()
    for p in sorted(qreadsys.stored_names(c)):
        if not p.startswith(prefix):
            continue
        us = sorted(u for u in qclaimview.page_units(c, p) if u in lat and is_weak(lat[u]) and u not in claimed)
        if us:
            per[p] = us
            allu.update(us)
    return per, sorted(allu)


def top_funcs(ctx, uid):
    lo, hi = ctx.units.execute('select lo,hi from unit where unit_id=?', (uid,)).fetchone()
    mem = {r[0] for r in ctx.units.execute('select func from units where unit_id=?', (uid,))}
    fs = [(s, a) for a, s in ctx.ix.execute('select addr,size from funcs where addr between ? and ?', (lo, hi)) if a in mem]
    return sorted(fs, key=lambda x: (-x[0], x[1]))[:TOP]


def hint(ctx, uid):
    return 'decomp: ' + '  '.join('q decomp sub_%08X (%d B)' % (a, s) for s, a in top_funcs(ctx, uid))


def write(units, outdir, ctx=None, deep=0, why='weak', code_first=False, tags=None):
    """sheets + batch_list_NN -> number of batches. deep N: the deep-read block of the N biggest functions appended (qreaddeep.py).
    code_first (S112 DEEPSHEET2, needs deep): the sheet kind of qreadcodefirst.py (the decomp first, no stored reading), batches by its own budget"""
    import qsheet
    ctx = ctx or qsheet.Ctx()
    ctx.hooks()
    import qshape
    ctx.shapes = getattr(ctx, 'shapes', None) or qshape.Shaper()      # S111 SHAPECLASS: a shape line per function + the unit's page
    os.makedirs(outdir, exist_ok=True)
    rows = []
    for u in units:
        if code_first and deep:
            import qreadcodefirst
            text = qreadcodefirst.build(ctx, u, deep)[0]
        else:
            text, _fl = qsheet.build(ctx, u, earlier=False)
            ls = text.split('\n')
            ls.insert(1, hint(ctx, u))
            text = '\n'.join(ls)
            if deep:
                import qreaddeep
                text += qreaddeep.deep_block(ctx, u, deep)
        with open(os.path.join(outdir, '%d.txt' % u), 'w', encoding='utf-8') as fh:
            fh.write(text)
        rows.append(('%d.txt\tunit %d\t%d B\t%s%s' % (u, u, len(text.encode('utf-8')), (tags[u] + '\t') if tags and u in tags else '', why), len(text.encode('utf-8'))))   # S112 BATCHPRIO: the tier column (qprio.py)
    if deep:
        import qreadissued                                       # S112 DEEPINFER: the deep sheets issued, one short transaction in the read store
        qreadissued.record(units, outdir)
    import qbatches                                              # S112 BATCHSPLIT: the one splitter (count and bytes)
    return len(qbatches.write_lists(outdir, rows, kind='codefirst' if code_first and deep else None))


def main(rest):
    def opt(flag):
        return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else None
    prefix, outdir = opt('--weak'), opt('--out')
    if not prefix or not outdir:
        raise qread.ReadError('q read pick --weak PAGE_PREFIX --out DIR')
    import qclaimview
    c = qread.open_ro()
    if c is None:
        raise qread.ReadError('q read pick: no read store (nothing stored yet)')
    try:
        per, allu = select(c, prefix, qclaimview.all_rows(), qclaimview.unit_index())
    finally:
        c.close()
    import qreaddeep
    import qprio                                                 # S112 BATCHPRIO: the priority order, its tier in the batch lines
    ranked = qprio.prioritise(allu, rest)
    allu = [u for u, _t in ranked]
    nb = write(allu, outdir, deep=qreaddeep.parse(rest), code_first='--code-first' in rest, tags=dict(ranked))
    for p, us in per.items():
        print('%-40s %d units' % (p, len(us)))
    print('weak: %d units (%d page rows), %d batches (qbatches.PER_BATCH sheets / BUDGET bytes at most) -> %s' % (len(allu), sum(map(len, per.values())), nb, outdir))
    return 0
