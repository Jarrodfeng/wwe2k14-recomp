r"""qreadpartfit (S112 lane PARTOUTLINE): the part sheets of `q read pick --unread --code-first` (qreadparts.part_text) carry the branch outline of every cut tail.

qreadcodefirst.build already put the `q branches` outline under each cut line (qreadoutline.add_outlines, S112 LISTINGTOPUP); the part sheets that
tools\harness\batch_next.py makes itself (step c) went through qreadparts.part_text and got none. Now part_text hands its deep block to fit():

  1. the outline is added by ONE call into qreadoutline.add_outlines (no second outline implementation); the branch rows are fetched once per part (memo);
  2. the part budget (qreadparts.PART_BYTES of deep text) holds the outline: when the deep text with its outlines is over it, the SHOWN BODY of a cut function
     shrinks (the cut function showing the most body bytes loses body lines from its end; its cut line is rewritten `N+k more body lines (M in all)`, so
     qreadfunc.block_frac and the issued record read the share really shown) and the outline is made again (it then starts at the new last offset);
  3. the outline is never dropped: it is what tells the reader what was cut. A body is not shrunk below MIN_BODY lines; a function shown whole (no cut line)
     is never cut; an asm-only cut (`q.py asm`, no `q branches` rows) is not a qreadoutline cut and is left as it is. When every cut body is at MIN_BODY and the
     text is still over, the sheet goes out over budget with every outline kept (the old rule already let a lone function over the budget be a part by itself).
     A deep text already over the budget BEFORE its outlines (that lone function: a D3D / re-offered block at qreadgpu.FULL_BODY lines) is not shrunk at all: only
     its outline is added (shrinking it to the budget would undo the whole-function rule of qreadparts.real_blocks).
  4. the issued record (qreadissued.record reads the written sheet) and the planned reach (qreadparts.unit_parts info, write's `capped`) take the share shown
     from the rewritten cut line.
Selftest: py -I tools\q\qreadpartfit_selftest.py
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qreadoutline  # noqa: E402

MIN_BODY = 8        # body lines a cut function keeps however tight the budget
COUNTS = re.compile(r'\.\.\. (\d+) more body lines \((\d+) in all\)')


def _nbytes(text):
    return len(text.encode('utf-8'))


def memo_rows(rows_of=None):
    """rows_of(fns) -> {fn: rows}, fetched once (default qreadoutline.fetch_rows); a failure gives {} (each cut function then says it has no rows)"""
    got = {}

    def rows(fns):
        miss = [f for f in fns if f not in got]
        if miss:
            try:
                r = (rows_of or qreadoutline.fetch_rows)(miss) or {}
            except Exception:       # noqa: BLE001 - the outline is an aid; a sheet is never lost for it
                r = {}
            for f in miss:
                got[f] = r.get(f)
        return {f: got[f] for f in fns if got.get(f) is not None}
    return rows


def body_spans(lines):
    """[(index of the first body line, index of the cut line)] of each qreadoutline cut in the deep lines"""
    out = []
    for i, _fn, _last, _ind in qreadoutline.cut_points(lines):
        j = i - 1
        while j >= 0 and lines[j].strip() != 'body:' and not qreadoutline.HEAD.match(lines[j]):
            j -= 1
        if j >= 0 and lines[j].strip() == 'body:':
            out.append((j + 1, i))
    return out


def shrink_one(lines, over, min_body=MIN_BODY):
    """-> the lines with body lines taken from the end of the cut function showing the most body bytes (enough for `over` bytes, keeping min_body), or None"""
    best = None
    for s, c in body_spans(lines):
        if c - s <= min_body:
            continue
        size = sum(_nbytes(x) + 1 for x in lines[s:c])
        if best is None or size > best[0]:
            best = (size, s, c)
    if best is None:
        return None
    _size, s, c = best
    k, freed = 0, 0
    while c - k - s > min_body and freed < over:
        k += 1
        freed += _nbytes(lines[c - k]) + 1
    m = COUNTS.search(lines[c])
    cut = lines[c][:m.start()] + '... %d more body lines (%s in all)' % (int(m.group(1)) + k, m.group(2)) + lines[c][m.end():]
    return lines[:c - k] + [cut] + lines[c + 1:]


def fit(deep, budget, rows_of=None, min_body=MIN_BODY):
    """the deep block text with the branch outline under every cut line, within budget bytes when shrinking the cut bodies can make it so (module doc)"""
    rows = memo_rows(rows_of)
    out = qreadoutline.add_outlines(deep, rows_of=rows)
    if _nbytes(deep) > budget:          # over before its outlines: qreadparts.group's lone function over the budget (a FULL_BODY block cut at 4000 lines) goes out as before
        return out
    lines = deep.split('\n')
    while _nbytes(out) > budget:
        nl = shrink_one(lines, _nbytes(out) - budget, min_body)
        if nl is None:
            break
        lines = nl
        out = qreadoutline.add_outlines('\n'.join(lines), rows_of=rows)
    return out
