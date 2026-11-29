r"""qreadunseen (S112 lane PICKUNSEEN): the functions no reading cites, handed to a CODE reader whole.

    py tools/q/q.py read pick --unseen PAGE_PREFIX [--min-funcs 10] [--decomp 3] [--limit N] --code-first --out DIR [--count]

Why: a role sheet (qreadrole.py) says in its `not seen by any reading` section (qreadrole_extra.unseen_pick) that an uncited function may be the unit's biggest part, but a role
reader reads sheets, not code. A blind audit found the missed biggest parts were the main fault of big-unit readings. This mode gives exactly those functions to a code reader.

For each member unit of the pages (qclaimview.page_units of every stored page whose name starts with PAGE_PREFIX, as --roles selects them) with >= --min-funcs functions: the
functions qreadrole_extra.unseen_pick lists (cited = the union over the unit's readings of qreadrole.reading_cites) go on code-first part sheets (qreadparts.write with first_of:
only those functions, each shown WHOLE like a D3D function, qreadgpu.FULL_BODY; at most --decomp to a sheet and PART_BYTES of decomp text), recorded as issued exactly as
`--unread --code-first` does (deep_issued and deep_issued_func rows), so a reading that cites a function's block counts for that function. A unit with nothing unseen gets no
sheet. Batches by qbatches.CODEFIRST_BUDGET. --count writes and records nothing (the sheets are built in a temporary folder) and prints the same numbers.
--limit N keeps the first N picked units (by unit id).
"""
import collections
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qreadrole  # noqa: E402
import qreadrole_extra  # noqa: E402

MIN_FUNCS = 10
CPT = 3.6           # characters per token (qreadunread.CPT)


def unseen_of(table, rows, issued_u, trivial=(), accessor=()):
    """-> [addr] biggest first: the functions of the unit table [(addr, insns, cls)] that qreadrole_extra.unseen_pick lists as cited by none of the unit's readings `rows`
    (issued_u: the unit's issued sheets, qreadfunc.load(c)[unit])"""
    cites = qreadrole.reading_cites(rows, issued_u)
    return [a for a, _n in qreadrole_extra.unseen_pick(table, set().union(*cites.values()) if cites else set(), trivial, accessor)]


def main(rest):
    import qread

    def opt(flag, default=None):
        return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else default
    prefix, outdir, count = opt('--unseen'), opt('--out'), '--count' in rest
    if not prefix or '--code-first' not in rest or (not outdir and not count):
        raise qread.ReadError('q read pick --unseen PAGE_PREFIX [--min-funcs 10] [--decomp 3] [--units N,N..|@FILE] [--limit N] --code-first --out DIR [--count]')
    import qbatches
    import qclaimview
    import qreadaccessor
    import qreadbest
    import qreadcode
    import qreaddeep
    import qreadfunc
    import qreadparts
    import qreadsys
    import qshape
    import qsheet
    try:
        per_part = qreaddeep.parse(rest) or 3
    except ValueError as e:
        raise qread.ReadError(str(e))
    min_funcs = int(opt('--min-funcs', MIN_FUNCS))
    c = qread.open_ro()
    if c is None:
        raise qread.ReadError('q read: no read store (nothing stored yet)')
    tmp = None
    try:
        members = set()
        for p in qreadsys.stored_names(c):
            if p.startswith(prefix):
                members |= qclaimview.page_units(c, p)
        ctx = qsheet.Ctx()
        ctx.shapes = qshape.Shaper()
        nfuncs = dict(ctx.units.execute('select unit_id, n_funcs from unit'))
        big = sorted(u for u in members if nfuncs.get(u, 0) >= min_funcs)
        if opt('--units'):          # S111: only these units (N,N.. or @FILE of ids), e.g. the units whose role reading is still low
            spec = opt('--units')
            ids = open(spec[1:]).read().replace(',', ' ').split() if spec.startswith('@') else spec.split(',')
            want = {int(x) for x in ids if x.strip()}
            big = [u for u in big if u in want]
        if opt('--limit'):
            big = big[:int(opt('--limit'))]
        per = collections.defaultdict(list)
        for r in qreadbest.rows(c):
            if r['unit_id'] in members:
                per[r['unit_id']].append(r)
        acc = qreadaccessor.AccShaper()
        ix = acc.con()
        iss = qreadfunc.load(c)

        def first_of(u):
            table = qreadfunc.unit_table(acc, ctx.units, ix, u)
            return unseen_of(table, per.get(u, []), iss.get(u, []), qreadcode.TRIVIAL, qreadaccessor.ACC)
        target = outdir
        if count:
            tmp = target = tempfile.mkdtemp(prefix='qunseen')
        r = qreadparts.write(big, target, ctx, acc, c, ctx.units, ix, per_part=per_part, share=0.0, first_of=first_of, record=not count)
        print('%s*: %d member units; %d with >= %d functions%s; %d with functions no reading cites (the other %d get no sheet)'
              % (prefix, len(members), len(big), min_funcs, ' (--limit)' if opt('--limit') else '', r['units'], len(big) - r['units']))
        print('unseen sheets: %d for %d units (%d functions shown whole, at most %d to a sheet), %d batches (qbatches.CODEFIRST_BUDGET %d), %d bytes = ~%d tokens at %.1f chars per token'
              ' (labeller prompt and answers not included)%s' % (r['sheets'], r['units'], r['funcs'], per_part, r['batches'], qbatches.CODEFIRST_BUDGET, r['bytes'], int(r['bytes'] / CPT), CPT,
                                                              '' if count else ' -> ' + outdir))
        if not count:
            print('store each batch\'s answer with: py tools\\q\\q.py read store ANSWER --batch NAME --model M --deep   (a reading counts for a function when its because: cites that function\'s block)')
    finally:
        c.close()
        if tmp:
            shutil.rmtree(tmp, ignore_errors=True)
    return 0
