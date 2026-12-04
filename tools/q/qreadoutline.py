r"""qreadoutline (S112 lane LISTINGTOPUP, part 2): where a code-first sheet CUTS a function's body, the branch outline of the cut tail goes in its place.

A code-first sheet (qreadcodefirst.build) shows each of the unit's biggest functions as the `q decomp` header and the first qreaddeep.BODY_LINES body lines; the
rest is one cut line `... N more body lines (M in all): py tools\q\q.py decomp sub_X`. In the S112 music pilot the decisive part was in such a tail (unit 12532:
what sub_82ACB340 writes to +52 next), so the reader stored `listing needed: yes` and the reading stayed partial. Now, under every cut line, the sheet carries
the `q branches` rows (tools\q\qbranches.py: every call / vcall / store / return / switch / select row with its condition path, read off the blind listing) whose
instruction offset lies AFTER the last offset the shown body reached: the decision structure of the cut code, not the code.

Size: at most TAIL_ROWS rows a cut function (qbranches.pick_rows: calls / returns / switches first, stores fill the rest, listing order kept); a longer tail ends
with `(+K more rows of the tail: py tools\q\q.py branches sub_X)`. The rows come from the branch store (out\harness\index\branches.s1.json) when it holds the
function, else they are read live (qbranches.build_functions: blind, capped q runs). A function whose rows cannot be read gets one line saying so; the sheet is
never refused for it. The cut line itself stays (qreadfunc.block_frac reads the shown share from it).
Used by qreadcodefirst.build (the sheets of `q read pick --from / --units / --weak --code-first`) and, through qreadpartfit.fit (S112 PARTOUTLINE), by
qreadparts.part_text (the part sheets of `--unread --code-first`, inside the part budget);
selftest: tools\q\qreadtopup_selftest.py, part E.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

TAIL_ROWS = 16
HEAD = re.compile(r'^-- (sub_[0-9A-Fa-f]{8}) \(\d+ B\)')
CUT = re.compile(r'^(\s*)\.\.\. \d+ more body lines \(\d+ in all\): py tools\\q\\q\.py decomp (sub_[0-9A-Fa-f]{8})\s*$')
POS = re.compile(r'^\s*\+([0-9A-Fa-f]+)(?=\s)|//\s*\+([0-9A-Fa-f]+),')
AT = re.compile(r'^\+([0-9A-Fa-f]+)$')
OUTLINE = 'branch outline of the cut tail'


def cut_points(lines):
    """[(line index of the cut line, function, the last body offset shown (-1: none), indent)] of a sheet / deep block's lines"""
    out, fn, last, body = [], None, -1, False
    for i, ln in enumerate(lines):
        m = HEAD.match(ln)
        if m:
            fn, last, body = m.group(1), -1, False
            continue
        if ln.strip() == 'body:':
            body = True
            continue
        c = CUT.match(ln)
        if c and fn:
            out.append((i, c.group(2), last, c.group(1)))
            body = False
            continue
        if body:
            for p in POS.finditer(ln):
                last = max(last, int(p.group(1) or p.group(2), 16))
    return out


def at_of(row):
    m = AT.match((row.get('at') or '').strip())
    return int(m.group(1), 16) if m else None


def tail_rows(rows, after):
    """the rows of a function's listing whose instruction offset lies after `after` (rows without an offset are not placed: left out)"""
    return [r for r in rows if at_of(r) is not None and at_of(r) > after]


def outline_lines(fn, rows, after, indent, cap=TAIL_ROWS):
    import qbranches
    if rows is None:
        return [indent + '%s (q branches %s): no listing rows could be read; the rest of the body: py tools\\q\\q.py decomp %s' % (OUTLINE, fn, fn)]
    tail = tail_rows(rows, after)
    if not tail:
        return [indent + '%s (q branches %s): no call / store / return row after +%X' % (OUTLINE, fn, max(after, 0))]
    shown = qbranches.pick_rows(tail, cap)
    out = [indent + '%s (q branches %s, rows after +%X: each call / store / return / switch with the if-conditions around it):' % (OUTLINE, fn, max(after, 0))]
    out += [indent + '  ' + qbranches.row_line(r) for r in shown]
    if len(tail) > len(shown):
        out.append(indent + '  (+%d more rows of the tail: py tools\\q\\q.py branches %s)' % (len(tail) - len(shown), fn))
    return out


def fetch_rows(fns):
    """{function: rows} from the branch store, the rest read live (blind, capped); a function with no listing is left out"""
    import qbranches
    st = qbranches.load_store() or {'funcs': {}}
    got = {f: st['funcs'][f]['rows'] for f in fns if f in st['funcs']}
    miss = [f for f in fns if f not in got]
    if miss:
        for f, d in qbranches.build_functions(miss, threads=2).items():
            got[f] = d['rows']
    return got


def strip_outlines(text):
    """the text without the outline lines add_outlines put in (a size comparison with a sheet made before them)"""
    out, ind = [], None
    for ln in text.split('\n'):
        if ln.lstrip().startswith(OUTLINE):
            ind = ln[:len(ln) - len(ln.lstrip())] + '  '
            continue
        if ind is not None and ln.startswith(ind):
            continue
        ind = None
        out.append(ln)
    return '\n'.join(out)


def add_outlines(text, rows_of=None, cap=TAIL_ROWS):
    """the sheet / deep block text with the outline lines under every cut line; rows_of(fns) -> {fn: rows} (default fetch_rows)"""
    lines = text.split('\n')
    cuts = cut_points(lines)
    if not cuts:
        return text
    fns = sorted({fn for _i, fn, _a, _ind in cuts})
    try:
        rows = (rows_of or fetch_rows)(fns)
    except Exception:       # noqa: BLE001 - the outline is an aid; a sheet is never lost for it (each cut function then says it has no rows)
        rows = {}
    at = {i: (fn, after, ind) for i, fn, after, ind in cuts}
    out = []
    for i, ln in enumerate(lines):
        out.append(ln)
        if i in at:
            fn, after, ind = at[i]
            out += outline_lines(fn, rows.get(fn), after, ind, cap)
    return '\n'.join(out)
