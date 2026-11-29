r"""q gfield g:ADDR OFF [--writes | --reads] [--limit N] [--no-callers] [--no-cache] (S111 QMISS7): the writers and readers of [[ADDR] + OFF], the field OFF of the
object the global word ADDR points to, found by FOLLOWING THE LOAD: r = [ADDR] (`lis; lwz r,lo(r11)`, or the result of a getter that returns it), then +OFF.

Why a verb of its own (R100_B3: the command-list manager's +136 / +140): `q field OFF --global ADDR` asks the field index, which roots a pointer loaded from a
global by the CLASS it types (or `u`), so a global whose object the index cannot type (or types as a shared base) answers `0 accesses`; `q struct g:ADDR` joins
every instance of the class the global is typed with, so unrelated classes mix into one row. This verb never types the object: an access counts when its address is
exactly (the value loaded from the word ADDR) + OFF, the loaded value being a `lwz` of the constant address ADDR in the same function, or the return value of a getter
(a function whose every return is that load; found among the loaders of ADDR, its callers read too). Same facts as q slice / q struct (qslice.Slicer.lin over the
cached per-function facts), so it is the code's own addresses, not a model.

Looks at: the functions that build the address ADDR as a constant (the loaders: q index imms) and the callers of its getters. The object handed on
to a callee as an argument is followed ONE level (as q struct's callees; a callee with more than 64 callers is a library routine, not read inside; rows say `via sub_CALLER`).
Not followed: a method that gets the object another way (a thread's argument, a vtable call's `this`, a pointer copied through memory): the render thread's
sub_82BB5CC0 writes +136 of the manager through its thread argument, so q gfield shows the +140 writer but not that one (q struct of the class, or q field 136 --type, finds it).
Slow part: the loaders' facts, ~0.3-5 s for a hub global (a few hundred loaders); the facts are cached after the first call.

    py tools/q/q.py gfield g:0x8392D9B8 136 --writes
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

LIMIT = 40
ARG_ADDR = re.compile(r'^(?:g:)?(?:0x)?([0-9A-Fa-f]{8})$')


class GFieldError(Exception):
    pass


def const_of(sl, F, e):
    """the constant an address expression is, or None"""
    c, terms = sl.lin(F, e, None)
    return (c & 0xFFFFFFFF) if not terms else None


def gload_off(sl, a, F, e, bind, getters):
    """the offset c when the expression e is [[a]] + c: one atom of coefficient 1, a `lwz` of the constant address a (or the return of a getter), and nothing else.
    -> c, or None"""
    c, terms = sl.lin(F, e, bind)
    if len(terms) != 1 or terms[0][0] != 1 or terms[0][3] != 'atom':
        return None
    PF, _pbind, atom = terms[0][2]
    if atom[0] == 'ld':
        if len(atom) > 2 and const_of(sl, PF, atom[2]) == a:
            return c
        return None
    if atom[0] == 'ret':
        call = PF['calls'].get(atom[1])
        if call and call['k'] in ('C', 'TAIL') and call.get('t') in getters:
            return c
    return None


def find_getters(sl, src, a, loaders):
    """the loaders whose every return value is [a] itself (offset 0)"""
    out = set()
    for f in sorted(loaders):
        fr = src.func(f)
        if fr is None:
            continue
        T = sl.facts(f)
        if T is None:
            continue
        rv = [r['r3'] for r in T['rets'] if r['r3'][0] != 'undef']
        if rv and all(gload_off(sl, a, T, e, None, ()) == 0 for e in rv):
            out.add(f)
    return out


def scan_function(sl, src, T, a, off, getters, qstruct, bind=None):
    """[(site, 'R' | 'W', width, value text)] of one function's accesses to [[a]] + off; bind = the call that hands the object in (as qstruct.Scan binds a callee)"""
    out = []
    import qdecomp
    ins = src.ins(T)
    for rel, rec in sorted(ins.items()):
        if rec['mn'] not in qdecomp.LOADS:
            continue
        af = qstruct.load_addr(rec)
        if af is None or qdecomp.is_stack(af):
            continue
        if gload_off(sl, a, T, af, bind, getters) == off:
            out.append((T['addr'] + rel, 'R', qdecomp.LOADS[rec['mn']][0], None))
    for s in T['stores']:
        if s['stk'] is not None:
            continue
        if gload_off(sl, a, T, s['af'], bind, getters) == off:
            out.append((T['addr'] + s['o'], 'W', s['w'], qstruct.value_text(s['val'], s['w'])))
    return out


ARG_R = [f'r{i}' for i in range(3, 11)]
LIB_CALLERS = 64         # a callee with more direct callers is a library routine: not read inside (as q struct)
MAX_CALLEES = 240


def handed_on(sl, a, T, getters):
    """[(callee, bind)] the direct calls of T that get [[a]] + 0 (the object itself) in an argument register"""
    out = []
    for rel, call in sorted(T['calls'].items()):
        if call['k'] not in ('C', 'TAIL') or not call.get('t'):
            continue
        for reg in ARG_R:
            v = call['regs'].get(reg)
            if v is None or v[0] in ('c', 'undef'):
                continue
            if gload_off(sl, a, T, v, None, getters) == 0:
                out.append((call['t'], (T, call['regs'], None)))
                break
    return out


def gfield(src, a, off, want_callers=True):
    """-> (rows [(func, site, rw, width, value, via)], getters set, functions read); via = the function that handed the object in, or None"""
    import qslice
    import qstruct
    sl = qslice.Slicer(src)
    loaders = set(src.g_loaders(a))
    getters = find_getters(sl, src, a, loaders)
    cands = set(loaders)
    if want_callers:
        for g in getters:
            cands |= {s for s, _site, _k in src.callers(g)}
    rows, seen, todo = [], set(), []
    n = 0
    for f in sorted(cands):
        T = sl.facts(f)
        if T is None:
            continue
        n += 1
        for site, rw, w, v in scan_function(sl, src, T, a, off, getters, qstruct):
            seen.add((f, site, rw))
            rows.append((f, site, rw, w, v, None))
        todo += [(c, b) for c, b in handed_on(sl, a, T, getters) if c not in cands]
    done, ncallee = set(), 0
    for callee, bind in todo:        # the callees the object is passed to (one level, as q struct): its `this` is [[a]]
        if (callee, bind[0]['addr']) in done or ncallee >= MAX_CALLEES:
            continue
        done.add((callee, bind[0]['addr']))
        if len(src.callers(callee)) > LIB_CALLERS:
            continue
        U = sl.facts(callee)
        if U is None:
            continue
        ncallee += 1
        n += 1
        for site, rw, w, v in scan_function(sl, src, U, a, off, getters, qstruct, bind):
            if (callee, site, rw) not in seen:
                seen.add((callee, site, rw))
                rows.append((callee, site, rw, w, v, bind[0]['addr']))
    rows.sort(key=lambda r: (r[0], r[1]))
    return rows, getters, n


def render(rows, getters, nfuncs, a, off, which, limit, name_of, out=None):
    out = out or sys.stdout
    shown_rows = [r for r in rows if which == 'both' or r[2] == which]
    nfun = len({r[0] for r in shown_rows})
    print(f'q gfield g:0x{a:08X} +{off}: [[0x{a:08X}] + {off}], {nfuncs} functions read ({len(getters)} getter(s): '
          + (', '.join(f'sub_{g:08X}' for g in sorted(getters)) or 'none') + ')', file=out)
    cur, cnt = None, 0
    for f, site, rw, w, v, via in shown_rows:
        if limit and cnt >= limit:
            break
        if f != cur:
            cur = f
            print(f'sub_{f:08X} ({name_of(f)})', file=out)
        print(f'  0x{site:08X}  {rw} w{w} +{off}' + (f'  = {v}' if v is not None else '') + (f'  via sub_{via:08X}' if via else ''), file=out)
        cnt += 1
    print(f'-- {len(shown_rows)} accesses in {nfun} functions', file=out)
    if limit and len(shown_rows) > limit:
        print(f'-- showing {limit} of {len(shown_rows)} accesses (cut at --limit): the rest: q gfield g:0x{a:08X} {off} --limit 0', file=out)


def main(argv, con):
    import argparse
    import qslice
    ap = argparse.ArgumentParser(prog='q gfield', description='the writers and readers of [[ADDR] + OFF]: follow the global word\'s load, then +OFF')
    ap.add_argument('addr', help='g:ADDR | 0xADDR: the global word')
    ap.add_argument('off', help='the field offset (decimal or 0x)')
    g = ap.add_mutually_exclusive_group()
    g.add_argument('--writes', action='store_true')
    g.add_argument('--reads', action='store_true')
    ap.add_argument('--limit', type=int, default=LIMIT, help='accesses printed (0 = all; default %d)' % LIMIT)
    ap.add_argument('--no-callers', action='store_true', help='do not read the callers of the getters')
    ap.add_argument('--no-cache', action='store_true')
    a = ap.parse_args(argv)
    m = ARG_ADDR.match(a.addr)
    if not m:
        raise GFieldError(f'{a.addr!r} is not a global word address (g:0x8392D9B8)')
    try:
        off = int(a.off.lstrip('+'), 0)
    except ValueError:
        raise GFieldError(f'{a.off!r} is not an offset')
    addr = int(m.group(1), 16)
    src = qslice.QSource(con, use_cache=not a.no_cache)
    rows, getters, n = gfield(src, addr, off, not a.no_callers)
    which = 'W' if a.writes else 'R' if a.reads else 'both'
    render(rows, getters, n, addr, off, which, a.limit, lambda f: (src.func(f) or {}).get('name') or f'sub_{f:08X}')
    return 0
