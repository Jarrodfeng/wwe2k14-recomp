r"""q brief's "where to look" section and the decision rows of its top game functions (S112 levers 1 and 3, 2026-12-03).

Jarrod (2026-12-03): "I think we do the levers you suggested for 3 minutes ... keep it lean".

Lever 3: the pack's per-shape sections (symptom fact, drop sites, look diffs, settings gates, create scales, draw order, clock sites / seams,
claims, settled) each name places: game functions and our code sites. `where(P, res)` merges them into ONE ranked list printed at the top of
the pack: a place named by more sections ranks first, then by how high it sits in each (block 1 of a section counts 1, block 2 1/2 ...).
Lever 1: `top_functions(...)` = the first N game functions of that list that the text did not already name; q brief then runs
`q branches` on them (the [C tool] rows: every call / store / return of the function with its condition), so the probe cites the
conditions instead of re-reading the listing.

Only what the tools printed is read: a game function is a `sub_82xxxxxx` token, `game 0x82.. (in 0x82..)` (the containing function), or a
`fn: 0x82..` line; our site is a drop row's `src/...:LINE  Name`. Nothing is guessed from prose.
"""
import re

SOURCES = ('settled', 'claims', 'symptom fact', 'drop sites', 'look diffs', 'settings gates', 'create scales', 'draw order',
           'clock sites', 'clock seams')
TOP_PLACES = 10                    # places shown in "where to look"
TOP_FUNCS = 3                      # game functions whose q branches rows the pack carries

RE_GAME = re.compile(r'\bgame\s+0x(82[0-9A-Fa-f]{6})(?:\s+\(in\s+0x(82[0-9A-Fa-f]{6})\))?(?:\s+([a-z_][\w]*))?')
RE_SUB = re.compile(r'\bsub_(82[0-9A-Fa-f]{6})\b')
RE_FNLINE = re.compile(r'^\s*fn:\s+(.*)$')
RE_FNADDR = re.compile(r'0x(82[0-9A-Fa-f]{6})(?:\s+=\s+([a-z_]\w*))?')
RE_OURS = re.compile(r'^((?:src|tools)/[\w./-]+\.(?:h|hpp|cpp|inc|py)):(\d+)\s+([\w:~]+)(?:\s+\[([^\]]*)\])?')
PREFER = ('substitute', 'report')  # the rows the chain starts from first: what we draw instead, what we refuse (a counter row comes after)
CHAIN_SITES = 2


def _blocks(text):
    """a section's output -> its blocks (a block starts at a line with no leading space); a header / warning block names nothing and is
    dropped before ranking"""
    out = []
    for ln in text.splitlines():
        if ln and not ln[0].isspace():
            out.append([ln])
        elif out:
            out[-1].append(ln)
    return out


def _places(block):
    """-> [(key, kind, name, where)] in the order the block names them"""
    got = []
    for ln in block:
        m = RE_OURS.match(ln)
        if m:
            got.append(('ours:%s:%s' % (m.group(1), m.group(3)), 'ours', '%s %s' % (m.group(1), m.group(3)), (m.group(2), m.group(4) or '')))
        for g in RE_GAME.finditer(ln):
            f = (g.group(2) or g.group(1)).upper()
            got.append(('sub_' + f, 'game', g.group(3) or '', ''))
        fl = RE_FNLINE.match(ln)
        if fl:
            for a in RE_FNADDR.finditer(fl.group(1)):
                got.append(('sub_' + a.group(1).upper(), 'game', a.group(2) or '', ''))
        for s in RE_SUB.finditer(ln):
            got.append(('sub_' + s.group(1).upper(), 'game', '', ''))
    return got


def is_bug(L):
    """a bug report = one of the pack's symptom cues fired (not drawn, wrong look / size, draw order, timing, only in one mode); a feature request
    fires none. Jarrod 2026-12-03: "For bugs almost certainly our code, for feature additions we'd be looking to the games code". The only-in
    cue (gates) does not count alone: a feature names a match type too ("add X to the ladder match")."""
    return any(L.get(k) for k in ('drops', 'look', 'size', 'order', 'timing'))


def rank_places(P, res, ours_first=True):
    """-> [(key, kind, name, where, sections: {title: (first block, times)}, score)] best first"""
    agg = {}
    for i, (title, _a) in enumerate(P):
        if i not in res or res[i][0] != 0 or not title.startswith(SOURCES):   # an error / "no index yet" line names functions too: exit 0 only
            continue
        named = [p for p in (_places(bl) for bl in _blocks(res[i][1])) if p]   # a warning / header block names nothing and takes no rank
        for b, places in enumerate(named):
            for key, kind, name, where in places:
                e = agg.setdefault(key, {'kind': kind, 'name': '', 'where': where[0] if where else '', 'rows': [], 'secs': {}, 'score': 0.0,
                                         'at': (i, b)})
                if name and not e['name']:
                    e['name'] = name
                if where and where not in e['rows']:
                    e['rows'].append(where)                 # (line, kinds) of each drop row of this function of ours, in rank order
                first, n = e['secs'].get(title, (b, 0))
                if title not in e['secs']:
                    e['score'] += 1.0 / (1 + b)
                e['secs'][title] = (first, n + 1)
    # ties go by where the place was first named: the pack's section order (the plan puts the symptom's shape lookups first), then its block,
    # then its order inside the block (the stable sort keeps first appearance)
    # S112 lever 5 (Jarrod 2026-12-03: "I expect almost all visual errors to be our code"): our sites rank above the game's places
    # a feature request (ours_first False): the game's places first, its code is what a feature follows
    rows = sorted(agg.items(), key=lambda kv: ((kv[1]['kind'] != 'ours') == ours_first, -len(kv[1]['secs']), -kv[1]['score'], kv[1]['at']))
    return [(k, e['kind'], e['name'], e['where'], e['secs'], e['score'], e['rows']) for k, e in rows]


def where_lines(P, res, top=TOP_PLACES, ours_first=True):
    """the "where to look" block (empty list when no section named a place)"""
    rows = rank_places(P, res, ours_first)
    if not rows:
        return []
    out = ['## where to look   (%s; then named by the most sections, then by how high in each; %d of %d places) [S112 levers 3, 5]'
           % ('a bug report: OUR sites first' if ours_first else 'no bug cue (a feature / question): the GAME\'s places first',
              min(top, len(rows)), len(rows))]
    for n, (key, kind, name, where, secs, _s, _rows) in enumerate(rows[:top], 1):
        label = name if kind == 'ours' else ('%s %s' % (key, name)).strip()
        if kind == 'ours' and where:
            label += ' (line %s)' % where
        seen = ', '.join('%s #%d%s' % (t, f + 1, (' x%d' % c) if c > 1 else '') for t, (f, c) in sorted(secs.items(), key=lambda x: x[1][0]))
        out.append('%2d. %-4s %s   <- %s' % (n, kind, label, seen))
    out.append('')
    return out


def top_ours(P, res, n=CHAIN_SITES):
    """S112 levers 5 + 6: the top site of ours -> (path, function, [path:line ...] the chain starts from), or None. Substitute / report rows
    first (what we draw instead, what we refuse), then the rest in rank order."""
    for key, kind, _name, _where, _secs, _s, rows in rank_places(P, res):
        if kind != 'ours' or not rows:
            continue
        _o, path, fn = key.split(':', 2)
        pick = [r for r in rows if any(k in r[1] for k in PREFER)] + [r for r in rows if not any(k in r[1] for k in PREFER)]
        return path, fn, ['%s:%s' % (path, ln) for ln, _k in pick[:n]]
    return None


def top_functions(P, res, skip=(), n=TOP_FUNCS):
    """the first n game functions of the ranking, leaving out the ones in skip (the text named them: they have their decomp)"""
    skip = {s.upper().replace('SUB_', 'sub_') for s in skip}
    return [k for k, kind, *_ in rank_places(P, res) if kind == 'game' and k not in skip][:n]
