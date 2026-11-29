r"""q addr ADDR: the VALUE each store site writes (S111 QMISS8, R100_B6: "`q addr` gives store sites without the stored value (needed 4 asm batches)").

`q addr` lists the code that forms a data address (imms rows: `lis+stw` = a store through it). This adds a `value` to every store row: what the instruction
writes, folded by the slicer's facts (qslice.build_facts: qdecomp's interpreter, the same values `q decomp` shows as `[0x836F3940] = 2`): a constant (small
decimal, else hex), or the expression the register holds (`in_r4`, `ret#28`, `[in_r3+8]` ...). A site the facts do not hold a store for says `?`.
Rows beyond the display cap (--limit) get no value (the folding reads each function once; --json and --where lift the cap).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qstackrec  # noqa: E402

STORE_PREFIX = 'lis+st'


def is_store(op):
    return op.startswith(STORE_PREFIX)


def value_at(sl, func, site):
    """-> the stored value as text for the store instruction at `site` in `func`, or '?'"""
    F = sl.facts(func)
    if not F:
        return '?'
    for s in F['stores']:
        if s['o'] == site - func:
            return qstackrec.val_text(s['val'])
    return '?'


def add_values(con, rows, refs, limit):
    """rows: q addr's code_refs dicts ({'func': name, 'site': '0x..', 'op'}), refs: the index rows they were made from (func addr, site addr, op), same order.
    Adds row['value'] to each store row among the first `limit` rows. -> the number of rows given a value"""
    import qslice
    src = qslice.QSource(con)
    sl = qslice.Slicer(src)
    n = 0
    for row, ref in list(zip(rows, refs))[:limit]:
        if is_store(ref['op']):
            row['value'] = value_at(sl, ref['func'], ref['site'])
            n += 1
    return n
