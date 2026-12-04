r"""qreadparts (S112 lane FUNCREAD): a unit is issued as SEVERAL small code-first sheets, a few functions each, until its read share is reached (qreadfunc.py).

    py tools/q/q.py read pick --unread render100 --decomp 3 --code-first --out DIR       (--decomp N = at most N functions on one sheet)

The 6 heaviest render100 units (up to 52 functions) were answered LOW: the decomp of 3 functions does not settle a 52-function unit. The plan of a unit:
  1. the functions that still need a reading = the non-trivial functions (qreadcode.TRIVIAL excluded) that are neither accessors (qreadaccessor.py, read by tool) nor
     already read by a stored reading that cites their block (qreadfunc.funcs_read);
  2. largest first, take functions until the credited instructions (accessors + earlier reads + the new functions at frac = the share of the body the sheet shows)
     reach SHARE (qreadfunc.SHARE, 80 %) of the unit's non-trivial instructions; a function with no decomp cannot be shown and is skipped;
  3. group them, largest first, into parts of at most N functions and PART_BYTES of decomp text. One part = one sheet: DIR/U.txt when the unit has one part, else
     DIR/U_1.txt, U_2.txt ... Each sheet is a code-first sheet (qreadcodefirst.compose: the decomp first, no earlier reading, the facts lines only of ITS functions),
     with up to PART_BODY body lines per function (the cut line says how many more; frac of that function's evidence = the share shown).
  The sheets are recorded as issued per function (qreadissued.record -> deep_issued_func): the labeller must cite, for EACH function, an offset / constant / callee
  of that function's block in `because:` (a function whose block is not cited is not read; the next pick offers it again).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qreadcodefirst  # noqa: E402
import qreadfunc  # noqa: E402
import qreadgpu  # noqa: E402
import qreadissued  # noqa: E402

PART_BODY = 80                  # body lines shown per function on a part sheet (the old deep block: 40)
PART_BYTES = 36_000             # decomp text of one part sheet: ~10k tokens, so a labeller reads every block
PART_QUESTION = (qreadissued.CF_HEAD + ' (unit %d, part %d of %d): the CODE is first and no earlier reading is shown; judge the code, not names. The unit has more functions than '
                 'fit on one sheet: this part holds %d of them. Of EACH function below say what it DOES: the branch / loop / write that matters, with the offset or constant '
                 'that shows it. In because: cite, for EACH function, an offset, constant or callee name from ITS decomp block (a function whose block you do not cite is not '
                 'counted as read; a reading that cites only headers or strings counts for none).')


def needs(table, read, trivial):
    """[(addr, insns)] the functions of a unit table [(addr, insns, cls)] that still need a reading, most UNREAD instructions first; read {addr: frac}; trivial: the trivial
    classes. S111: a function read only in part (an earlier sheet cut its body: frac < 1) still needs one; before, any reading at all took it off the list, so a unit whose big
    functions were each read through a cut body stayed under the share with nothing left to offer (menus 9762, 12299 at 0.62)"""
    import qreadaccessor
    out = [(a, n) for a, n, cls in table if cls not in trivial and cls not in qreadaccessor.ACC and read.get(a, 0.0) < 1.0]
    return sorted(out, key=lambda x: (-x[1] * (1.0 - read.get(x[0], 0.0)), x[0]))


def choose(table, read, trivial, blocks, share=None, first=()):
    """-> [addr] functions to put on sheets, largest first, until the credited share is reached. blocks(addr) -> (lines, frac).
    first (S112 PICKD3D, qreadgpu.py): the unit's D3D-calling functions, put on the sheets BEFORE size order whether or not an earlier reading counted them (only a function
    that is non-trivial, not an accessor and has a block to show); the credit is what the new block adds to the earlier read."""
    import qreadaccessor
    import qreadfunc as F
    share = F.SHARE if share is None else share
    sh = F.share_of(table, read)
    covered = sh['acc'] + sh['cited']
    target = share * sh['total']
    out = []
    insns = {a: (n, cls) for a, n, cls in table}
    for a in first:
        if a in out or a not in insns or insns[a][1] in trivial or insns[a][1] in qreadaccessor.ACC:
            continue
        fr = blocks(a)[1]
        if fr <= 0:
            continue
        out.append(a)
        covered += insns[a][0] * max(0.0, fr - read.get(a, 0.0))
    for a, n in needs(table, read, trivial):
        if covered >= target:
            break
        if a in out:
            continue
        fr = blocks(a)[1]
        gain = fr - read.get(a, 0.0)          # what this block adds to an earlier partial read (the PICKD3D credit rule)
        if gain <= 0:
            continue
        out.append(a)
        covered += n * gain
    return out


def group(addrs, text_bytes, per_part=3, max_bytes=PART_BYTES):
    """[addr] (largest first) -> [[addr]] parts of at most per_part functions and max_bytes of decomp text (a function alone over the budget is a part by itself)"""
    parts, cur, size = [], [], 0
    for a in addrs:
        b = text_bytes(a)
        if cur and (len(cur) >= per_part or size + b > max_bytes):
            parts.append(cur)
            cur, size = [], 0
        cur.append(a)
        size += b
    if cur:
        parts.append(cur)
    return parts


def part_text(uid, k, m, sheet_text, addrs, blocks, sizes, body=PART_BODY):
    """the sheet text of part k of m: addrs (largest first) with their decomp blocks"""
    deep = ['deep read (code-first part %d of %d: %d functions, q decomp header + first %d body lines of each; the call for the rest is on each cut line):' % (k, m, len(addrs), body)]
    for a in addrs:
        deep.append('-- sub_%08X (%d B)' % (a, sizes.get(a, 0)))
        deep += blocks(a)[0]
    question = (qreadcodefirst.QUESTION % uid) if m == 1 else PART_QUESTION % (uid, k, m, len(addrs))
    import qreadpartfit
    deep = qreadpartfit.fit('\n'.join(deep), PART_BYTES)       # S112 PARTOUTLINE: the branch outline under each cut line, inside the part budget (a cut body shrinks first)
    return qreadcodefirst.compose(uid, sheet_text, deep + '\n', set(addrs), only=set(addrs), question=question)


def planned_share(table, read, chosen, blocks):
    """the share the unit reaches when the chosen functions are read through their blocks (accessors and earlier reads counted)"""
    sh = qreadfunc.share_of(table, read)
    n = dict((a, i) for a, i, _c in table)
    return (sh['acc'] + sh['cited'] + sum(n[a] * max(0.0, blocks(a)[1] - read.get(a, 0.0)) for a in chosen)) / float(sh['total']) if sh['total'] else 1.0


def unit_parts(uid, table, read, trivial, blocks, sheet_text, per_part=3, share=None, body=PART_BODY, info=None, gpu=()):
    """-> [(file name, sheet text, [addr])] the sheets of one unit; [] when no function needs a sheet. info (a dict): receives `reach`, the share the plan reaches.
    gpu: the unit's D3D-calling functions (qreadgpu.gpu_funcs), put first"""
    sizes = {a: n * 4 for a, n, _c in table}
    chosen = choose(table, read, trivial, blocks, share, first=gpu)
    parts = group(chosen, lambda a: sum(len(x) + 1 for x in blocks(a)[0]), per_part)
    out = []
    for k, ad in enumerate(parts, 1):
        out.append(('%d.txt' % uid if len(parts) == 1 else '%d_%d.txt' % (uid, k), part_text(uid, k, len(parts), sheet_text, ad, blocks, sizes, body), ad))
    if info is not None:            # S112 PARTOUTLINE: the share each sheet SHOWS (qreadpartfit.fit may shrink a cut body), as the issued record reads it
        shown = {}
        for _n, text, _ad in out:
            deep = qreadissued.split_sheet(text)[1] or ''
            for a, ls in qreadfunc.split_blocks('\n'.join(deep.split('\n')[1:])).items():
                shown[a] = qreadfunc.block_frac(ls)
        info['reach'] = planned_share(table, read, chosen, lambda a: (None, shown[a] if a in shown else blocks(a)[1]))
    return out


def real_blocks(con, shapes, body=PART_BODY, full=None):
    """blocks(addr) -> (lines, frac) from the q decomp (qreaddeep.func_block), memoised. full (S112 PICKD3D): the addresses shown whole (a D3D function, qreadgpu.FULL_BODY lines);
    a function q decomp cannot render gets its q asm listing, and the absolute words it reads are printed from the image (qreadgpu.py)"""
    import qreaddeep
    import qreadgpu
    memo = {}
    full = set() if full is None else full

    def blocks(a):
        if a not in memo:
            s = shapes.shape(a)
            ls = qreaddeep.func_block(con, a, qreadgpu.FULL_BODY if a in full else body, s.line() if s else None)
            ls = qreadgpu.image_values(qreadgpu.asm_fallback(ls, a))
            memo[a] = (ls, qreadfunc.block_frac(ls))
        return memo[a]
    return blocks


def write(units, outdir, ctx, shaper, c, units_con, ix, per_part=3, share=None, body=PART_BODY, first_of=None, record=True, tags=None):
    """sheets + batch_list_NN of the units -> dict(sheets, batches, bytes, units, funcs, capped) ; the sheets are recorded as issued (per unit and per function).
    capped = units whose plan cannot reach the share at this body depth (their big functions are cut: pick again with a larger --body)
    first_of (PICKUNSEEN, qreadunseen.py): first_of(unit) -> [addr] shown whole INSTEAD of the D3D functions; with share=0.0 the sheets hold only those; a unit with none gets no sheet.
    record=False: nothing is recorded as issued (--count)"""
    import qbatches
    import qreaddeep
    import qreadcode
    import qsheet
    ctx.hooks()
    os.makedirs(outdir, exist_ok=True)
    con = qreaddeep.connect()
    full = set()
    blocks = real_blocks(con, shaper, body, full)
    iss, rb = qreadfunc.load(c), qreadfunc.reads_by_unit(c)
    rows, files, nfunc, capped = [], [], 0, 0
    for u in units:
        table = qreadfunc.unit_table(shaper, units_con, ix, u)
        read = qreadfunc.funcs_read(iss.get(u, []), rb.get(u, []))
        gpu = first_of(u) if first_of else qreadgpu.gpu_funcs(ctx, u)
        if first_of and not gpu:
            continue
        text, _fl = qsheet.build(ctx, u, earlier=False)
        info = {}
        full.update(gpu)
        full.update(a for a, f in read.items() if 0.0 < f < 1.0)      # S111: a function an earlier sheet cut is shown whole when offered again (a block at the same depth adds nothing)
        ps = unit_parts(u, table, read, qreadcode.TRIVIAL, blocks, text, per_part, share, body, info, gpu)
        capped += info.get('reach', 1.0) < (qreadfunc.SHARE if share is None else share)
        for k, (name, sheet, ad) in enumerate(ps, 1):
            with open(os.path.join(outdir, name), 'w', encoding='utf-8') as fh:
                fh.write(sheet)
            nb = len(sheet.encode('utf-8'))
            rows.append(('%s\tunit %d\t%d B\t%sunread part %d/%d' % (name, u, nb, (tags[u] + '\t') if tags and u in tags else '', k, len(ps)), nb))   # S112 BATCHPRIO: the tier column (qprio.py)
            files.append((u, name))
            nfunc += len(ad)
    if record:
        qreadissued.record([u for u, _n in files], outdir, files=files)
    nbat = len(qbatches.write_lists(outdir, rows, kind='codefirst'))
    return {'sheets': len(rows), 'batches': nbat, 'bytes': sum(b for _l, b in rows), 'units': len({u for u, _n in files}), 'funcs': nfunc, 'capped': capped}
