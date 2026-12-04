r"""qprio (S112 lane BATCHPRIO): the ONE priority order of a pick's units, so batch 01 of a mapping pass reads the priority spots.

Jarrod, 2026-12-04: "Should absolutely ensure we target priority spots with mapping" (CLAUDE.md "Mapping a system", "Priority spots first").
S112: the music pilot's hand-built unit list (`q read pick --units @FILE`) put the unread periphery first and the core (12818 the scene runner,
12838 the music action, 12536 the music manager, 12532 the scene host) after it, so batch 01 read the periphery. Now the TOOL orders every pick
that writes batch lists (`q read pick --from / --callers-of / --units / --unread / --weak`, with or without --code-first), by four tiers
(Jarrod's order, 2026-12-04 after the first re-gather: "ours first" pulled helpers we hook for OTHER systems (5986, 4610, 1154) ahead of the
music core, so the entries outrank it):

  tier 1  entry     the system's entries (depth 0 of the reach: the --from functions, or a --callers-of gate and its callers; every separate
                    path of a system is its own entry) and its dispatchers: units whose functions call (direct, observed or static indirect
                    edges) or build the class tables of at least FANOUT_MIN other units of the reach (`fan N` in the tag). Needs the reach:
                    --from (or --units ... --from E).
  tier 2  ours      a unit INSIDE the reach (any unit when the pick has no reach) holding a game function OUR code touches: a hook (REX_HOOK*,
                    a config\*.toml [[midasm_hook]]), a replacement (WWE2K14_NATIVE_FN, a `T(op, Call, sub_X)` row of src\nf\replay_native.h)
                    or a guest read whose game WRITER is a member (q feed rows K / G / T). The same three kinds as `q ours for unit:N`
                    (tools\q\qoursfor.py: hook / replaces / reads), indexed ONCE per pick over the whole pairs table, the toml files and
                    the feed cache, never one `q ours for` per unit.
  tier 3  cited     units the recent notes and claims cite: db\claims\*.json rows (superseded rows dropped, qclaimview.live) and the
                    docs\research\s11*\**.md notes (a `sub_X` / `0x82XXXXXX` token). Each (source, unit) weighs 1 / (1 + newest session -
                    its session), doubled when not settled (a claim row marked L / U; a note line carrying [L] / [U] / "not settled").
  tier 4  rest      everything else.
Order: by tier; inside tiers 1, 2 and 4 nearest first (call depth from the entries), then the larger bonus (ours, cite weight), then unit id;
inside tier 3 the larger cite weight first, then depth, then unit id. A pick without a reach (--unread, --weak, --units without --from) knows
no depth: the pick's own position takes its place (--unread: most-called first). The tier is the FIRST tier the unit meets; the tag says
every tier it meets, e.g. `tier 1: entry, ours hook 7, fan 24, cited 2.50 (3 src, 1 open), depth 0`. Each pick writes the tag as a column of
batch.txt / batch_list_NN and prints one `priority:` line with the units per tier. `--order given` keeps the pick's own order (the tag then
says `order given`); nothing else turns it off.

Selftest: py -I tools\q\qprio_selftest.py (planted index; two twins must fail: the old hand order, and ours ranked before the entries)."""
import glob
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

W_OURS = 1000                  # the bonus an ours unit carries inside tier 1 (after depth)
CITE_CAP = 999.0
PLANT = ''                     # selftest only: 'ours_first' = the first build's tier order (ours, then entries), the twin that must fail
FANOUT_MIN = 8                 # a dispatcher reaches at least this many other units of the reach (calls + class tables it builds)
OURS_KINDS = ('hook', 'replaces', 'reads')
NOTE_GLOB = ('docs', 'research', 's11*')
CITE_RX = re.compile(r'\b(?:sub_([0-9A-Fa-f]{8})|0x(82[0-9A-Fa-f]{6}))\b')
OPEN_RX = re.compile(r'\[[LU]\]|not settled|unsettled|unproven', re.I)
SESS_RX = re.compile(r'[\\/]s(\d+)[\\/]')
TIER_NAME = {1: 'entry', 2: 'ours', 3: 'cited', 4: 'rest'}


class PrioError(ValueError):
    pass


def order_mode(rest):
    """'priority' (default) or 'given' (`--order given`); any other value is refused"""
    if '--order' not in rest:
        return 'priority'
    i = rest.index('--order')
    v = rest[i + 1] if i + 1 < len(rest) else ''
    if v not in ('given', 'priority'):
        raise PrioError('--order is `given` (keep the pick\'s own order) or `priority` (the default)')
    return v


# ---------------------------------------------------------------------------------------------------------------- the index (built once per pick)
def ours_units(unit_of, pairs_rows, midasm_addrs, replay_addrs, feed_writers):
    """-> {unit: {kind: count}} for the three ours kinds. pairs_rows [(game hex, text, why)] (q pairs, src in qoursfor.PRECISE);
    midasm_addrs / replay_addrs [int]; feed_writers [int] (game functions that write what a guest read of ours reads)"""
    import qoursfor
    out = {}

    def put(a, kind):
        u = unit_of(a) if a is not None else None
        if u is not None:
            d = out.setdefault(u, {})
            d[kind] = d.get(kind, 0) + 1
    for game, text, why in pairs_rows:
        try:
            a = int(str(game), 16)
        except ValueError:
            continue
        if qoursfor.NATIVE_TEXT.search(text or ''):
            put(a, 'replaces')
        elif qoursfor.HOOK_TEXT.search(text or '') or (why or '').startswith('hook'):
            put(a, 'hook')
    for a in midasm_addrs:
        put(a, 'hook')
    for a in replay_addrs:
        put(a, 'replaces')
    for a in feed_writers:
        put(a, 'reads')
    return out


def sess_of(path):
    m = SESS_RX.search(path.replace('/', '\\') if path else '')
    return int(m.group(1)) if m else 0


def cite_scores(unit_of, claim_rows, notes):
    """-> {unit: [weight, sources, open sources]}. claim_rows [(source, session, open, addr)] (one per live claim row; source = its claims
    file); notes [(path, session, text)]. A (source, unit) pair counts once (open when any of its rows / lines is)."""
    per = {}                                  # (source, unit) -> (sess, open)
    for src, sess, opn, a in claim_rows:
        u = unit_of(a) if a is not None else None
        if u is not None:
            k = (src, u)
            per[k] = (sess, per.get(k, (sess, False))[1] or opn)
    for path, sess, text in notes:
        for ln in text.split('\n'):
            hits = CITE_RX.findall(ln)
            if not hits:
                continue
            opn = bool(OPEN_RX.search(ln))
            for a1, a2 in hits:
                u = unit_of(int(a1 or a2, 16))
                if u is not None:
                    k = (path, u)
                    per[k] = (sess, per.get(k, (sess, False))[1] or opn)
    newest = max((s for s, _o in per.values()), default=0)
    out = {}
    for (_src, u), (sess, opn) in per.items():
        w = (2.0 if opn else 1.0) / (1 + max(0, newest - sess))
        d = out.setdefault(u, [0.0, 0, 0])
        d[0] += w
        d[1] += 1
        d[2] += opn
    return out


class Index:
    """ours {unit: {kind: n}}, cites {unit: [weight, sources, open]} for the units of one pick"""

    def __init__(self, ours=None, cites=None):
        self.ours = ours or {}
        self.cites = cites or {}


def real_sources(root=ROOT):
    """-> (pairs_rows, midasm_addrs, replay_addrs, feed_writers, claim_rows, notes) of the checkout (each read once)"""
    import tomllib
    import qoursfor
    import qpairs
    con, _info = qpairs.update(root)
    try:
        pairs_rows = [(r['game'], r['text'], r['why']) for r in con.execute(
            'SELECT game, text, why FROM pairs WHERE src IN (%s)' % ','.join('?' * len(qoursfor.PRECISE)), qoursfor.PRECISE)]
    finally:
        con.close()
    midasm = []
    for p in sorted(glob.glob(os.path.join(root, 'config', '*.toml'))):
        try:
            with open(p, 'rb') as f:
                d = tomllib.load(f)
        except (OSError, ValueError):
            continue
        midasm += [h['address'] for h in d.get('midasm_hook', []) or [] if isinstance(h.get('address'), int)]
    replay = []
    try:
        with open(os.path.join(root, 'src', 'nf', 'replay_native.h'), encoding='utf-8', errors='replace') as f:
            for ln in f:
                m = qoursfor.T_RE.match(ln)
                if m and m.group(2) == 'Call':
                    replay.append(int(m.group(3)[4:], 16))
    except OSError:
        pass
    feed = list(qoursfor.feed_reads(root))
    import qclaimview
    rows, _n = qclaimview.live(qclaimview.all_rows())
    claims = [(str(r.get('file') or r.get('note') or '?'), qclaimview._sess(r), str(r.get('mark') or '').upper() in ('L', 'U'), qclaimview.addr_of(r))
              for r in rows]
    notes = []
    for p in glob.glob(os.path.join(root, *NOTE_GLOB, '**', '*.md'), recursive=True):
        try:
            with open(p, encoding='utf-8', errors='replace') as f:
                notes.append((os.path.relpath(p, root), sess_of(p), f.read()))
        except OSError:
            pass
    return pairs_rows, midasm, replay, feed, claims, notes


def real_index(units, root=ROOT):
    """the Index of the checkout, kept to `units` (the pick's)"""
    import qclaimview
    unit_of = qclaimview.unit_index()
    want = set(units)
    uo = lambda a: (lambda u: u if u in want else None)(unit_of(a))
    pairs_rows, midasm, replay, feed, claims, notes = real_sources(root)
    return Index(ours_units(uo, pairs_rows, midasm, replay, feed), cite_scores(uo, claims, notes))


# ---------------------------------------------------------------------------------------------------------------- the reach (tier 2 and depth)
def reach_info(g, res):
    """from a qreadfrom reach: {depth: {unit: d}, entry: {unit}, fan: {unit: other reached units its functions call or whose class tables they build}}"""
    depth = {}
    for u, d in res['units']:
        depth.setdefault(u, d)
    fan = {}
    cls = (g.cls or {}) if getattr(g, 'use_cls', False) else {}
    for u in depth:
        t = set()
        for f in g.members.get(u, ()):
            for c in list(g.out.get(f, ())) + list(cls.get(f, ())):
                v = g.uof.get(c)
                if v is not None and v != u and v in depth:
                    t.add(v)
        fan[u] = len(t)
    return {'depth': depth, 'entry': {u for u, d in depth.items() if d == 0}, 'fan': fan}


# ---------------------------------------------------------------------------------------------------------------- the order
def score(u, ix, reach):
    """-> (tier, bonus, cite weight, tag) of one unit"""
    reach = reach or {}
    dep = reach.get('depth')
    ours = ix.ours.get(u, {}) if (not dep or u in dep) else {}         # an ours unit counts only inside the reach
    cite = ix.cites.get(u)
    entry = u in reach.get('entry', ())
    fan = reach.get('fan', {}).get(u)
    disp = not entry and fan is not None and fan >= FANOUT_MIN
    cw = min(CITE_CAP, cite[0]) if cite else 0.0
    if PLANT == 'ours_first':
        tier = 1 if ours else 2 if (entry or disp) else 3 if cite else 4
    else:
        tier = 1 if (entry or disp) else 2 if ours else 3 if cite else 4
    bonus = (W_OURS if ours else 0) + cw
    parts = []
    if entry:
        parts.append('entry')
    elif disp:
        parts.append('dispatcher')
    if ours:
        parts.append('ours ' + ' '.join('%s %d' % (k, ours[k]) for k in OURS_KINDS if ours.get(k)))
    if fan is not None:
        parts.append('fan %d' % fan)
    if cite:
        parts.append('cited %.2f (%d src, %d open)' % (cite[0], cite[1], cite[2]))
    d = reach.get('depth', {}).get(u)
    if d is not None:
        parts.append('depth %d' % d)
    return tier, bonus, cw, 'tier %d: %s' % (tier, ', '.join(parts) if parts else TIER_NAME[4])


def rank(units, ix, reach=None, given=False):
    """units [unit] in the pick's own order -> [(unit, tag)] in priority order (tier; inside it depth, then the bonus, then unit id; tier 3 by
    cite weight first; with no reach the pick's own position stands for the depth). given: the pick's order, tag `order given`"""
    units = list(dict.fromkeys(units))
    if given:
        return [(u, 'order given') for u in units]
    depth = (reach or {}).get('depth')
    rows = []
    for i, u in enumerate(units):
        tier, bonus, cw, tag = score(u, ix, reach)
        near = depth.get(u, math.inf) if depth else i
        rows.append(((tier, -cw, near, u) if tier == 3 else (tier, near, -bonus, u), u, tag, tier))
    rows.sort(key=lambda r: r[0])
    return [(u, tag) for _k, u, tag, _t in rows]


def summary(ranked):
    """the one printed line: units per tier"""
    n = {}
    for _u, tag in ranked:
        m = re.match(r'tier (\d)', tag)
        k = int(m.group(1)) if m else 0
        n[k] = n.get(k, 0) + 1
    if 0 in n:
        return 'priority: --order given: %d units in the pick\'s own order (tools\\q\\qprio.py)' % len(ranked)
    return 'priority: %d units: %s (tools\\q\\qprio.py; tier column in batch.txt / batch_list_NN; --order given keeps the pick\'s order)' % (
        len(ranked), ', '.join('tier %d %s %d' % (k, TIER_NAME[k], n.get(k, 0)) for k in (1, 2, 3, 4)))


def prioritise(units, rest, reach=None, index=None, say=print):
    """the hook every pick calls before it writes: [unit] -> [(unit, tag)]; prints the summary line"""
    given = order_mode(rest) == 'given'
    ix = index if (index is not None or given) else real_index(units)
    out = rank(units, ix or Index(), reach, given)
    if say:
        say(summary(out))
    return out


def for_reach(g, res, rest, index=None, say=print):
    """the --from / --callers-of pick: its reached units -> [(unit, depth, tag)] in priority order"""
    dep = {}
    for u, d in res['units']:
        dep.setdefault(u, d)
    rk = prioritise([u for u, _d in res['units']], rest, None if order_mode(rest) == 'given' else reach_info(g, res), index, say)
    return [(u, dep[u], t) for u, t in rk]


def units_reach(rest):
    """`--units ... --from E[,E] [--depth N] [--k K] [--classes on|off]`: the reach of those entries (for tier 2 and depth), else None"""
    if '--from' not in rest:
        return None
    import qreadfrom

    def opt(flag, default=None):
        return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else default
    _ctx, g, _e, res = qreadfrom.reach_set(qreadfrom.parse_entries(opt('--from', '')), int(opt('--depth', qreadfrom.DEPTH)), int(opt('--k', qreadfrom.LIB_K)),
                                           opt('--classes', 'on'))
    return reach_info(g, res)


if __name__ == '__main__':
    print(__doc__)
