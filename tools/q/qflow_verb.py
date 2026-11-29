r"""q flow FUNC [--root ATOM] [--kind R,W,A,T,H,C,U,V,B] [--json] [--lazy]   (S111 CONSRB lane A: the per-function flow summary)

Where does each argument, call result and loaded pointer of ONE function go: the rows of tools\q\qflow_pass.py grouped by the value they are about (atom). From the
flow index when the current file exists (out\harness\index\flow.s*.<stamp>.db, never built by this verb), else the pass run on the listing now (--lazy forces it).
A pointer-like value is `atom + delta`: a0..a7 = r3..r10 at entry, r:SITE = r3 after the call at SITE, l:SITE = the word loaded at SITE, p:LABEL:rN = the phi at a join,
K = an absolute address. Every row is read off the listing by a tool, not decompiled [C tool]; confirm a surprising one with `q asm FUNC --at OFF`.
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qflow_db  # noqa: E402
import qflow_pass  # noqa: E402


class FlowError(Exception):
    pass


CALLKIND = {0: 'bl', 1: 'tail b', 2: 'bctrl', 3: 'tail bctr'}
FLAGS = ((1, 'float'), (2, 'vector'), (4, 'update'), (8, 'indexed'), (16, 'the aligned block that holds it'))


def off(d):
    return '%+d' % d if d else ''


def fmt(r, fa):
    site, kind, atom, delta, x1, x2, x3 = r
    at = '+0x%X' % (site - fa)
    a = atom + off(delta) if atom != 'K' else '[0x%08X]' % (delta & 0xFFFFFFFF)
    if kind in ('R', 'W'):
        fl = ','.join(n for b, n in FLAGS if x3 & b)
        return '%s %s %s%s width %d%s' % (at, 'reads' if kind == 'R' else 'writes', a, '' if not x2 else ' stride %s' % ('?' if x2 < 0 else x2), x1, ' (%s)' % fl if fl else '')
    if kind == 'A':
        stale = ' (stale: not written since an earlier direct call; an argument only if the callee reads it)' if x2 & qflow_pass.CALL_STALE else ''
        return '%s passes %s as arg %d of a %s%s%s' % (at, a, x1, CALLKIND.get(x2 & 3, x2), ' to sub_%08X' % x3 if x3 else '', stale)
    if kind == 'T':
        return '%s returns %s' % (at, a)
    if kind == 'H':
        cell = 'a stack slot s%+d' % x2 if x1 == 's' else 'the global word 0x%08X' % x2 if x1 == 'K' else '[%s%s]' % (x1, off(x2))
        return '%s stores %s into %s%s' % (at, a, cell, '' if not x3 else ' (index stride %s)' % ('?' if x3 < 0 else x3))
    if kind == 'C':
        return '%s phi %s = %s' % (at, x1, a)
    if kind == 'U':
        return '%s consumed by an unmodelled instruction (%s)%s' % (at, x1, off(delta) and ' at %s' % off(delta))
    if kind == 'V':
        return '%s stores the table 0x%08X at [%s]' % (at, x1, a)
    if kind == 'B':
        return '%s block copy FROM %s into %s%s, %s bytes' % (at, a, x1 if x1 == 'K' else x1, off(x2) if x1 != 'K' else ' 0x%08X' % (x2 & 0xFFFFFFFF), '?' if x3 < 0 else x3)
    return '%s %s %s' % (at, kind, a)


def rows_for(con, fa, lazy):
    if not lazy:
        try:
            p = qflow_db.db_path()
            if os.path.exists(p) and not qflow_db.is_stale(p):
                c = qflow_db.open_db(p, wait=False)
                if c is not None:
                    try:
                        return [tuple(r) for r in qflow_db.rows_of(c, fa)], 'the flow index'
                    finally:
                        c.close()
        except Exception:      # noqa: BLE001  (an unreadable index file: run the pass instead)
            pass
    return qflow_db.lazy_rows(con, fa), 'the pass, run on the listing now'


def main(argv, con):
    args, root, kinds, js, lazy = [], None, None, False, False
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == '--root' and i + 1 < len(argv):
            root, i = argv[i + 1], i + 1
        elif a == '--kind' and i + 1 < len(argv):
            kinds, i = set(argv[i + 1].upper().split(',')), i + 1
        elif a == '--json':
            js = True
        elif a == '--lazy':
            lazy = True
        else:
            args.append(a)
        i += 1
    if len(args) != 1:
        raise FlowError('usage: q flow FUNC [--root ATOM] [--kind R,W,A,T,H,C,U,V,B] [--json] [--lazy]')
    m = re.match(r'^(?:sub_)?(?:0x)?([0-9A-Fa-f]{8})$', args[0])
    if not m:
        raise FlowError('FUNC is sub_XXXXXXXX or an address')
    fa = int(m.group(1), 16)
    if not con.execute('SELECT 1 FROM funcs WHERE addr = ? AND has_body = 1', (fa,)).fetchone():
        raise FlowError('sub_%08X is not a function with a body in the code index' % fa)
    rows, src = rows_for(con, fa, lazy)
    if root:
        keep = {r[2] for r in rows if r[2] == root} | {root}
        rows = [r for r in rows if r[2] in keep or r[4] == root]
    if kinds:
        rows = [r for r in rows if r[1] in kinds]
    if js:
        print(json.dumps({'func': fa, 'source': src, 'rows': [list(r) for r in rows]}))
        return 0
    print('sub_%08X: %d rows from %s (flow pass v%d)' % (fa, len(rows), src, qflow_pass.VERSION))
    groups = qflow_pass.atoms_of(rows)
    for atom in sorted(groups, key=lambda a: (not re.match(r'^a\d$', a), a)):
        print('%s:' % ('absolute address' if atom == 'K' else atom))
        for r in groups[atom]:
            print('  ' + fmt(r, fa))
    if not rows:
        print('  (no rows: the function touches no pointer-like value)')
    return 0
