r"""q consumers, the parts that carry a pointer past a function boundary the base walk stops at (S111 QMISS5). Used by qconsumers.Scan.

  * cut sites: every path the walk cuts is kept with its function, offset and the reason in words, and printed grouped by reason, then
    function (`--cuts N` functions per reason, 0 = all; --json `cut_at` holds every site), so a "no reader" answer is [C] for the followed
    paths and names the exact remainder.
  * holders (`--holders N`): the followed pointer is STORED into memory at a fixed location, a global word [G] or the field +K of the object
    a global word points to ([[G]+K]): the readers of that location (the field index's 4-byte reads: root K at the absolute address, or
    root g:G at +K) load the pointer back, and the walk goes on in them (N hops, marked `held`). A store into a field +K of any other
    object is a cut: its readers are every class with a +K (class-blind), which needs the class flow (review S111 QMISS5).
"""

CUT_FUNCS = 8           # functions printed per cut reason (--cuts N; 0 = all)
CUT_SITES = 6           # sites printed per function line


def where(src, key):
    """-> (site address or None, function name, '+0xN' or '') of a cut key (func, rel[, reg]) / (func,) / (n,)"""
    if not key or not isinstance(key[0], int) or key[0] < 0x10000:
        return None, '', ''
    func = key[0]
    rel = key[1] if len(key) > 1 and isinstance(key[1], int) else None
    return (func + rel if rel is not None else None), src.name(func), (f'+0x{rel:X}' if rel is not None else '')


def cut_sites(sc):
    """-> {reason: [{'site', 'func', 'off', 'reg', 'detail'}]}, every cut, address order"""
    out = {}
    for reason, keys in sorted(sc.cuts.items()):
        rows = []
        for key in sorted(keys, key=str):
            site, func, off = where(sc.src, key)
            reg = key[2] if len(key) > 2 and isinstance(key[2], str) else ''
            detail = keys[key] if isinstance(keys, dict) else ''
            rows.append({'site': f'0x{site:08X}' if site is not None else None, 'func': func, 'off': off, 'reg': reg, 'detail': detail})
        out[reason] = rows
    return out


def print_cuts(cuts, out=print, per=CUT_FUNCS):
    """the cut sites grouped by reason, then function: one line per function (its sites, the distinct details), `per` functions per reason
    (0 = all), each reason's line saying how many are shown of how many (review S111 QMISS5: 198 flat lines were not readable)"""
    n = sum(len(v) for v in cuts.values())
    if not n:
        return
    funcs_all = {r['func'] for v in cuts.values() for r in v if r['func']}
    out(f'cut sites ({n} in {len(funcs_all)} functions; each is a path NOT followed, by reason then function'
        + (f'; {per} functions per reason, --cuts 0 = all' if per else '') + '; --json coverage.cut_at = every site):')
    for reason, rows in cuts.items():
        byf = {}
        for r in rows:
            byf.setdefault(r['func'] or '(count)', []).append(r)
        out(f'  {reason}: {len(rows)} site(s) in {len(byf)} function(s)')
        shown = 0
        for i, (f, rs) in enumerate(byf.items()):
            if per and i >= per:
                break
            shown += len(rs)
            sites = ', '.join((r['off'] or '') + (' ' + r['reg'] if r['reg'] else '') for r in rs[:CUT_SITES] if r['off'] or r['reg'])
            more = f' (+{len(rs) - CUT_SITES} more)' if len(rs) > CUT_SITES else ''
            det = list(dict.fromkeys(r['detail'] for r in rs if r['detail']))
            dtext = '; '.join(det[:2]) + (f'; +{len(det) - 2} other(s)' if len(det) > 2 else '')
            out(f'    {f}' + (f' {sites}{more}' if sites else '') + (f'   {dtext}' if dtext else ''))
        if per and len(byf) > per:
            out(f'    (shown {per} of {len(byf)} functions, {shown} of {len(rows)} sites: --cuts 0 for all, or --json)')


def clip(e, n=90):
    t = repr(e)
    return t if len(t) <= n else t[:n - 3] + '...'


def indexed_text(kind, F, e, tracked):
    """`load at +K + a register index` for an indexed address expression: K = the followed pointer's own offset from the origin + the constant
    added to the sum (`base + index + K`); `+? + ...` when the pointer sits deeper in the sum"""
    import qconsumers
    b, k = qconsumers.strip(e)
    if isinstance(b, tuple) and b and b[0] == 'op' and len(b) == 4:
        for x in (b[2], b[3]):
            m = qconsumers.match(F, x, tracked)
            if m is not None and m[0] != '?':
                return f'{kind} at +{m[0] + k} + a register index (the offset unknown)'
    return f'{kind} at +? + a register index (the offset unknown)'


def where_text(af):
    """a store address in words: [0xG] / [[0xG]+K] / +K of another object / the expression"""
    tgt = hold_target(af)
    if tgt is None:
        return clip(af)
    kind, t = tgt
    return f'[0x{t:08X}]' if kind == 'global' else f'[[0x{t[0]:08X}]+{t[1]}]' if kind == 'gfield' else f'+{t} of another object'


# ------------------------------------------------------------------ holders
def global_of(b):
    """the absolute address G when value expression b is the 4-byte word [G] (a `lis; lwz` fold), else None"""
    import qconsumers
    if isinstance(b, tuple) and len(b) > 2 and b[0] == 'ld' and b[1] == 4 and isinstance(b[2], tuple):
        c, k = qconsumers.strip(b[2])
        if c and c[0] == 'c' and isinstance(c[1], int):
            return c[1] + k
    return None


def hold_target(af):
    """-> ('global', ADDR) | ('gfield', (G, K)) = [[G] + K] | ('field', K) | None for the address a pointer is stored at"""
    import qconsumers
    b, o = qconsumers.strip(af)
    if not b or not isinstance(b, tuple):
        return None
    if b[0] == 'c' and isinstance(b[1], int):
        return 'global', b[1] + o
    if b[0] in ('sp',):
        return None
    g = global_of(b)
    if g is not None:
        return 'gfield', (g, o)
    return 'field', o


def gfield_funcs(g, off, limit):
    """-> (functions, total) the field index holds a 4-byte read of +off off the pointer in the global word g (root g:ADDR)"""
    import argparse
    import qfield
    a = argparse.Namespace(root=None, gen=None, image=None, db=None, no_rebuild=True, rebuild=False)
    db = qfield.open_db(a, quiet=True)
    try:
        rows = [r[0] for r in db.execute('select distinct r.func from rows r join roots ro on ro.id = r.root '
                                         'where ro.text = ? and r.off = ? and r.rw = ? and r.width = 4 order by r.func', ('g:%08X' % g, off, 'R'))]
    finally:
        db.close()
    return rows[:limit], len(rows)


def holder_atoms(sc, F, ins, kind, target):
    """the loads in one function that read the holder location ([G] or [[G]+K]): {value expression: None}"""
    import qconsumers
    import qdecomp
    atoms = {}
    for _rel, rec in sorted(ins.items()):
        a = rec.get('a')
        if rec['mn'] not in qdecomp.LOADS or not a or a[0] != 'ld' or a[1] != 4:
            continue
        b, o = qconsumers.strip(a[2])
        if kind == 'global' and b and b[0] == 'c' and isinstance(b[1], int) and b[1] + o == target:
            atoms[a] = None
        elif kind == 'gfield' and o == target[1] and global_of(b) == target[0]:
            atoms[a] = None
    return atoms
