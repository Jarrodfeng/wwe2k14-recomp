r"""qreadunread (S112 lane READ100): the member units of a page prefix that no code reading covers, settled mechanically or handed to a deep sheet.

    py tools/q/q.py read pick --unread PAGE_PREFIX [--decomp N=3] --out DIR [--store-tool] [--skip-units N,N..]
    py tools/q/q.py read tool-read PAGE_PREFIX [--dry]

--unread  selects the member units (qclaimview.page_units of every stored page whose name starts with PAGE_PREFIX, as --weak does) that are not note-read,
          deep-read or tool-read (qreadcode.py has the three rules). Of those, a unit whose every function has a trivial shape (qreadcode.TRIVIAL) gets NO sheet: its
          tool reading is stored by `tool-read` (or by --store-tool here). The others get a deep sheet (qreadweak.write: the reader sheet, stored readings on top, and
          the q decomp block of the N biggest functions, qreaddeep.py), ordered by how many OTHER units call into them (distinct caller units from the unit call
          edges of qreadcoverage.load_cache, most first; ties by unit id), batches by qbatches.py (DIR/batch_list_NN). The labeller's answers are stored with
          `q read store ANSWER --batch NAME --model M --deep`: that flag is what makes the reading count as deep-read.
--code-first (S112 FUNCREAD) issues each unit as small sheets per function, not one sheet of its N biggest: qreadparts.py (functions needing a reading, largest first, until
          the read share qreadfunc.SHARE is reached; at most N functions and PART_BYTES to a sheet; --body L = body lines shown per function, default 80). A unit whose
          every function is trivial or an accessor (qreadaccessor.py) gets a tool reading, no sheet; a unit counts as func-read once its read functions hold the share.
tool-read stores the tool readings of the all-trivial unread units (idempotent: a unit's earlier unit_tool rows are replaced); --dry prints the counts only.
Both print the counts note-read / deep-read / tool-read / unread, so the number stays honest.
"""
import collections
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadcode  # noqa: E402

CPT = 3.6           # characters per token (tools\harness\token_audit.py CPT: transcripts store no per-result token count)


def callers_count(edges):
    """{unit: number of distinct OTHER units that call it} from the (src, dst) unit edges"""
    seen = collections.defaultdict(set)
    for s, t in edges:
        if s != t:
            seen[t].add(s)
    return {u: len(v) for u, v in seen.items()}


def order_units(units, edges):
    """most called first, ties by unit id"""
    cc = callers_count(edges)
    return sorted(units, key=lambda u: (-cc.get(u, 0), u))


def split_unread(unread, shaper, units_con):
    """-> ({unit: shapes} all-trivial units, [unit] the rest in the given order)"""
    triv, rest = {}, []
    for u in unread:
        sh = qreadcode.unit_shapes(shaper, units_con, u)
        if qreadcode.is_trivial(sh):
            triv[u] = sh
        else:
            rest.append(u)
    return triv, rest


def analyse(c, prefix, notes_u, shaper, units_con, edges, ix=None):
    """-> dict(members, notes_u, deep, tool, func, cov, counts, unread, trivial {unit: shapes}, rest [unit ordered]).
    ix (S112 FUNCREAD): the decomp index connection; given, the units read by function coverage (qreadfunc.py) are `func`, not unread (shaper: qreadaccessor.AccShaper)"""
    import qclaimview
    import qreadsys
    members = set()
    for p in qreadsys.stored_names(c):
        if p.startswith(prefix):
            members |= qclaimview.page_units(c, p)
    deep_u, tool_u = qreadcode.code_read_sets(c)
    func_u, cov = set(), {}
    if ix is not None:
        import qreadfunc
        func_u, cov = qreadfunc.func_read_set(c, members - notes_u - tool_u, shaper, units_con, ix)       # a note-read / tool-read unit needs no coverage (and its functions no decomp)
    counts = qreadcode.kind_counts(members, notes_u, deep_u, tool_u, func_u)
    unread = sorted(u for u in members if qreadcode.kind_of(u, notes_u, deep_u, tool_u, func_u) == 'unread')
    triv, rest = split_unread(order_units(unread, edges), shaper, units_con)
    return {'members': members, 'deep': deep_u, 'tool': tool_u, 'func': func_u, 'cov': cov, 'counts': counts, 'unread': unread, 'trivial': triv, 'rest': rest}


def real_inputs():
    """(note-read units, unit call edges, units connection) from the real index"""
    import qreadcoverage
    import qunits
    maps = qreadcoverage.Maps.real('')
    notes = qreadcoverage.collect(qreadcoverage.REPO, maps)
    return qreadcode.note_units(notes), qreadcoverage.load_cache()['edges'], qunits.open_units()


def tool_readings(c, trivial, ctx):
    import qshape
    sh = ctx.shapes if getattr(ctx, 'shapes', None) else qshape.Shaper()
    out = {}
    for u, shapes in trivial.items():
        names = {a: (ctx.label(a) or '').replace('|', '/') for a in sorted(shapes)[:3]}
        out[u] = qreadcode.tool_reading(shapes, sh.pages(c, u), {a: n for a, n in names.items() if n})
    return out


def folder_bytes(outdir, units):
    return sum(os.path.getsize(os.path.join(outdir, '%d.txt' % u)) for u in units)


def main(cmd, rest):
    def opt(flag, default=None):
        return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else default
    prefix = opt('--unread') if cmd == 'pick' else (rest[0] if rest and not rest[0].startswith('--') else None)
    outdir = opt('--out')
    if not prefix or (cmd == 'pick' and not outdir):
        raise qread.ReadError('q read pick --unread PAGE_PREFIX [--decomp N=3] --out DIR [--store-tool]  |  q read tool-read PAGE_PREFIX [--dry]')
    import qreaddeep
    import qsheet
    import qshape
    try:
        deep_n = qreaddeep.parse(rest) or 3
    except ValueError as e:
        raise qread.ReadError(str(e))
    c = qread.open_ro()
    if c is None:
        raise qread.ReadError('q read: no read store (nothing stored yet)')
    notes_u, edges, units_con = real_inputs()
    import qreadaccessor
    import qreadfunc
    import qreadparts
    ctx = qsheet.Ctx()
    ctx.shapes = qshape.Shaper()
    acc = qreadaccessor.AccShaper()                         # S112 FUNCREAD: the shapes that settle a unit by tool include the accessor shapes
    try:
        a = analyse(c, prefix, notes_u, acc, units_con, edges, acc.con())
        k = a['counts']
        print('%s*: %d member units: note-read %d, deep-read %d, tool-read %d, func-read %d, unread %d' % (prefix, len(a['members']), k['note'], k['deep'], k['tool'], k['func'], k['unread']))
        print('unread %d: %d all-trivial or accessor (tool reading, no sheet), %d need a sheet' % (len(a['unread']), len(a['trivial']), len(a['rest'])))
        if cmd == 'tool-read' or '--store-tool' in rest:
            rs = tool_readings(c, a['trivial'], ctx)
            if '--dry' in rest:
                print('dry: %d tool readings would be stored (model %s, batch %s); nothing stored' % (len(rs), qreadcode.TOOL_MODEL, qreadcode.TOOL_BATCH))
            else:
                n = qreadcode.store_tool(rs)
                print('stored %d tool readings (model %s, batch %s, confidence medium)' % (n, qreadcode.TOOL_MODEL, qreadcode.TOOL_BATCH))
        tags = None
        skip = {int(x) for x in (opt('--skip-units') or '').split(',') if x.strip()}
        if cmd == 'pick' and skip:                         # S112 LISTINGTOPUP: units waiting for their top-up (batch_next passes them; tools\q\qreadtopup.py)
            held = [u for u in a['rest'] if u in skip]
            a['rest'] = [u for u in a['rest'] if u not in skip]
            print('skip: %d unread units left out (--skip-units: their top-up sheet, the full listing, is open or out)' % len(held))
        if cmd == 'pick':                                  # S112 BATCHPRIO: the priority order, its tier in the batch lines (qprio.py)
            import qprio
            ranked = qprio.prioritise(a['rest'], rest)
            a['rest'], tags = [u for u, _t in ranked], dict(ranked)
        if cmd == 'pick' and '--code-first' in rest:       # S112 FUNCREAD: several small sheets per unit until its read share is reached (qreadparts.py)
            import qreadparts
            r = qreadparts.write(a['rest'], outdir, ctx, acc, c, units_con, acc.con(), per_part=deep_n, body=int(opt('--body', qreadparts.PART_BODY)), tags=tags)
            print('sheets: %d for %d units (%d functions, at most %d to a sheet; share %s, %s body lines a function), %d batches (qbatches.CODEFIRST_BUDGET), %d bytes = ~%d tokens at %.1f chars per token'
                  ' (labeller prompt and answers not included) -> %s' % (r['sheets'], r['units'], r['funcs'], deep_n, qreadfunc.SHARE, opt('--body', qreadparts.PART_BODY),
                                                                          r['batches'], r['bytes'], int(r['bytes'] / CPT), CPT, outdir))
            print('%d units cannot reach the share at this body depth (their biggest functions are cut): pick again with a larger --body once the rest is read' % r['capped'])
        elif cmd == 'pick':
            import qreadweak
            nb = qreadweak.write(a['rest'], outdir, ctx, deep=deep_n, why='unread', code_first=False, tags=tags)
            total = folder_bytes(outdir, a['rest'])
            print('sheets: %d (deep block of the %d biggest functions), %d batches (qbatches.PER_BATCH / BUDGET), %d bytes = ~%d tokens at %.1f chars per token (labeller prompt and answers not included) -> %s'
                  % (len(a['rest']), deep_n, nb, total, int(total / CPT), CPT, outdir))
            print('store each batch\'s answer with: py tools\\q\\q.py read store ANSWER --batch NAME --model M   (a reading counts as deep-read when its because: cites the decomp block of this sheet; the sheets are recorded as issued)')
    finally:
        c.close()
    return 0
