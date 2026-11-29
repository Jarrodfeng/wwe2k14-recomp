r"""qreaddeep (S111 lane PRERUN): `q read pick ... --decomp N` = the mechanical reads done before the reader starts.

    py tools/q/q.py read pick --units @FILE --decomp 3 --out DIR        (also with --no-page and --weak PREFIX)

Appends to every sheet a `deep read` block: the unit's top N functions by size (members of the unit), and for each the `q decomp` header
(qdecomp.run with fields=True: name line, db line, fields read / written, calls with names, absolute addresses, constants) and at most
BODY_LINES lines of the body (the same qdecomp.run text), cut with the q convention: the last line says how many lines were left out and the exact
call for the rest. qdecomp's own functions are called in process (no shell-out); a function qdecomp cannot build prints its error in place.
"""
import collections
import os
import sys
import types

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

BODY_LINES = 40


def parse(rest):
    """the N of `--decomp N` in an argument list (0 = not given); a missing / non-numeric / zero N is an error"""
    if '--decomp' not in rest:
        return 0
    i = rest.index('--decomp')
    if i + 1 >= len(rest) or not rest[i + 1].isdigit() or int(rest[i + 1]) < 1:
        raise ValueError('--decomp N: N = how many of the unit\'s biggest functions to pre-run (1 or more)')
    return int(rest[i + 1])


def top_funcs(ctx, uid, n):
    """[(size, addr)] the n biggest member functions of unit uid (size desc, address asc)"""
    lo, hi = ctx.units.execute('select lo,hi from unit where unit_id=?', (uid,)).fetchone()
    mem = {r[0] for r in ctx.units.execute('select func from units where unit_id=?', (uid,))}
    fs = [(s, a) for a, s in ctx.ix.execute('select addr,size from funcs where addr between ? and ?', (lo, hi)) if a in mem]
    return sorted(fs, key=lambda x: (-x[0], x[1]))[:n]


def connect():
    q = __import__('qdecomp')._qmod()
    return q.connect(q.DB)


def func_block(con, addr, body_lines=BODY_LINES, shape=None, omit_body=False):
    """the pre-run of one function: header lines, its shape line (qshape), then <= body_lines body lines, then the cut line.
    omit_body: the unit is all mechanical shapes (qshape): the header and the shape only, the call for the body on the last line"""
    import qdecomp
    ns = types.SimpleNamespace
    try:
        head = qdecomp.run(con, addr, ns(fields=True, callers=0, no_cache=False, json=False, raw_names=False, range=None)).split('\n')
        full = qdecomp.run(con, addr, ns(fields=False, callers=0, no_cache=False, json=False, raw_names=False, range=None)).split('\n')
    except qdecomp.DecompError as e:
        return ['  sub_%08X: no decomp (%s)' % (addr, e)]
    body = full[len(head):]
    while body and not body[0].strip():
        body = body[1:]
    out = ['  ' + h for h in head]
    if shape:
        out.append('  ' + shape)
    if omit_body:
        out.append('  body omitted (shape is mechanical): py tools\\q\\q.py decomp sub_%08X' % addr)
        return out
    out.append('  body:')
    out += ['    ' + b for b in body[:body_lines]]
    if len(body) > body_lines:
        out.append('    ... %d more body lines (%d in all): py tools\\q\\q.py decomp sub_%08X' % (len(body) - body_lines, len(body), addr))
    return out


def deep_block(ctx, uid, n, con=None, body_lines=BODY_LINES):
    """the text appended to unit uid's sheet"""
    con = con or connect()
    import qshape
    sh = getattr(ctx, 'shapes', None) or qshape.Shaper(con)
    shapes = {a: sh.shape(a) for (a,) in ctx.units.execute('select func from units where unit_id=?', (uid,))}
    allmech = bool(shapes) and all(s is not None and s.mech for s in shapes.values())       # every function of the unit is a non-logic shape
    if allmech:
        out = ['', 'deep read: all shapes mechanical: no decomp body needed (%d functions: %s); the header of the %d biggest and the call for any body are below:'
               % (len(shapes), ' '.join('%s %d' % kv for kv in collections.Counter(s.cls for s in shapes.values()).most_common()), n)]
    else:
        out = ['', 'deep read (mechanical pre-run of the %d biggest functions: q decomp header + first %d body lines; the call for the rest is on each cut line):' % (n, body_lines)]
    fs = top_funcs(ctx, uid, n)
    if not fs:
        out.append('  (no member function to decompile)')
    for s, a in fs:
        out.append('-- sub_%08X (%d B)' % (a, s))
        out += func_block(con, a, body_lines, shapes[a].line() if shapes.get(a) else None, allmech)
    return '\n'.join(out) + '\n'
