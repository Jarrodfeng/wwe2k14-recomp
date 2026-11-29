"""q callers FUNC --depth N (S111 QMISS7): the callers of the callers, N levels (default 1 = the plain list).

A function reached only through a chain (a thread entry's helper, a handler's wrapper) took one `q callers` call per level. With --depth N each caller carries its own
callers (direct call / tail edges of the q index, as the first level), a function already printed above is marked `(seen above)` and not expanded again, and each level is
cut at --limit rows with the count of the rest. The first level is exactly the plain `q callers` list (indirect callers, data pointers, observed runs stay at the first
level: they are facts about FUNC itself).
"""


def expand(con, r, a, depth, fname, h):
    """add r['callers'][i]['callers'] (the next levels) to the plain answer r of cmd_callers; -> r"""
    if depth <= 1:
        return r
    seen = {a}

    def walk(f, d):
        rows = con.execute("SELECT src, site, kind FROM edges WHERE dst = ? AND kind IN ('call', 'tail') AND src != ? ORDER BY src, site", (f, f)).fetchall()
        by = {}
        for s, site, kind in rows:
            by.setdefault(s, []).append({'site': h(site), 'kind': kind})
        kids = []
        for s, sites in by.items():
            node = {'func': fname(con, s), 'addr': h(s), 'sites': sites}
            if d < depth:
                if s in seen:
                    node['seen'] = True
                else:
                    seen.add(s)
                    node['callers'] = walk(s, d + 1)
            kids.append(node)
        return kids

    for c in r['callers']:
        seen.add(int(c['addr'], 16))
    for c in r['callers']:
        c['callers'] = walk(int(c['addr'], 16), 2)
    r['depth'] = depth
    return r


def print_kids(kids, indent, limit, out=print):
    for k in kids[:limit]:
        sites = ', '.join(f'{s["site"]} {s["kind"]}' for s in k['sites'][:4]) + (' ...' if len(k['sites']) > 4 else '')
        out(f'{" " * indent}<- {k["func"]:<28} {sites}' + ('  (seen above)' if k.get('seen') else ''))
        if k.get('callers'):
            print_kids(k['callers'], indent + 4, limit, out)
    if len(kids) > limit:
        out(f'{" " * indent}... {len(kids) - limit} more callers at this level (--limit)')
