r"""qroads (S111 ROADTAG): which game road a function is on.

    py tools\q\q.py roads sub_X | 0xADDR          the function's roads and why (the scenarios it ran in, the entries that reach it)
    py tools\q\q.py roads --table                 the road table: every entry with its source and mark, every scenario -> road
    py tools\q\q.py roads --road NAME [--count]   the functions of one road (NAME as printed: match, editor:create_arena ...)
    py tools\q\q.py roads --scenarios             the coverage scenarios the table maps, and the ones it leaves unmapped

The gap it closes (docs\research\s111\CLASH_LIVEPAINT.md): the docs said "live paint" for two roads, the match's sub_822A5380 and the editor's edit machine
sub_822A5E08, and no map said which road a function is on, so a claim about one road was read as the other.

A tag is (road, stage) from two sources, both listed in tools\q\roads.toml (the ONE table, each row with its source):
  ran     the coverage scenarios the function ran in (out\harness\coverage\coverage.json, what `q fn` prints as "ran in N of 23 scenarios"), each
          scenario mapped to a (road, stage) by a [[scenario]] row.
  static  every function reachable from a [[entry]] row's function by the index's direct call / tail-call edges. A function with >= hub_callers distinct
          callers is shared plumbing: it is tagged but not walked through. Indirect calls and vtable slots are not edges: a function reached only
          through a vtable has no static road (its entry row, or the scenarios, give it).
A function on both roads has both. One line: `roads: match(load, in_ring; static live_paint) | editor:create_arena(static edit_machine)`.
Used by: q fn / q look (print_fn), q read unit (qreadmembers), the claims block of q brief (qclaimview.line), tools\lint\claim_clash_lint.py (ROAD rule).
Stdlib only; 0 game runs."""
import os
import re
import sys
import tomllib

HERE = os.path.dirname(os.path.abspath(__file__))
TABLE = os.path.join(HERE, 'roads.toml')
HUB_DEFAULT = 40
HELPER_RE = re.compile(r'^__(save|rest)(gpr|fpr|vmx)')


class RoadsError(Exception):
    pass


def load_table(path=TABLE):
    """-> {'hub': int, 'scenarios': {scenario: (road, stage)}, 'entries': [row dicts]}"""
    try:
        with open(path, 'rb') as f:
            d = tomllib.load(f)
    except (OSError, tomllib.TOMLDecodeError) as e:
        raise RoadsError('road table %s: %s' % (path, e))
    ents = []
    for e in d.get('entry', []):
        try:
            ents.append({'func': int(str(e['func']), 16), 'road': e['road'], 'stage': e['stage'], 'mark': e.get('mark', '?'), 'source': e.get('source', '')})
        except (KeyError, ValueError) as ex:
            raise RoadsError('road table %s: bad [[entry]] %r (%s)' % (path, e, ex))
    scen = {s['name']: (s['road'], s['stage']) for s in d.get('scenario', [])}
    return {'hub': int(d.get('hub_callers', HUB_DEFAULT)), 'scenarios': scen, 'entries': ents}


def build(table, edges, cov_functions):
    """-> {addr: {road: {'ran': {stage}, 'static': {stage}, 'via': {(entry addr, stage)}}}}, {hub addr}.   edges: iterable of (src, dst); cov_functions: {addr: [scenario names]}"""
    callees, callers = {}, {}
    for s, d in edges:
        if s == d:
            continue
        callees.setdefault(s, set()).add(d)
        callers.setdefault(d, set()).add(s)
    hubs = {a for a, c in callers.items() if len(c) >= table['hub']}
    out = {}

    def tag(a, road, stage, how, via=None):
        r = out.setdefault(a, {}).setdefault(road, {'ran': set(), 'static': set(), 'via': set()})
        r[how].add(stage)
        if via is not None:
            r['via'].add((via, stage))
    for a, scs in cov_functions.items():
        for sc in scs:
            m = table['scenarios'].get(sc)
            if m:
                tag(a, m[0], m[1], 'ran')
    for e in table['entries']:
        seen = {e['func']}
        todo = [e['func']]
        while todo:
            a = todo.pop()
            tag(a, e['road'], e['stage'], 'static', e['func'])
            if a in hubs and a != e['func']:
                continue                      # shared plumbing: tagged, not walked through
            for b in callees.get(a, ()):
                if b not in seen:
                    seen.add(b)
                    todo.append(b)
    return out, hubs


class Roads:
    def __init__(self, table, edges, cov_functions):
        self.table = table
        self.by_addr, self.hubs = build(table, edges, cov_functions)

    def of(self, a):
        return self.by_addr.get(a, {})

    def names(self, a, static_only=False):
        """the road NAMES of a function (a frozenset). static_only: just the roads an entry reaches it on (claim grade: a structural fact), not the roads
        it was merely seen running on (coverage: an observation, positive only: 'ran only in menus' does not say it never runs in a match)"""
        return frozenset(r for r, v in self.of(a).items() if v['static'] or not static_only)

    def line(self, a):
        return describe(self.of(a), a in self.hubs)

    def short(self, a):
        """'match|editor:create_arena' (road names only; '' when none): the tag next to a claim's function"""
        return '|'.join(sorted(self.of(a)))


def describe(r, hub=False):
    """one line for a function's tags: road(ran stages; static stages not already ran) | road2(...)"""
    if not r:
        return 'roads: none known (no coverage scenario ran it and no road entry reaches it by direct calls)'
    parts = []
    for road in sorted(r):
        ran = sorted(r[road]['ran'])
        st = sorted(r[road]['static'] - r[road]['ran'])
        inner = ', '.join(ran) + ('; ' if ran and st else '') + ('static ' + ', '.join(st) if st else '')
        parts.append('%s(%s)' % (road, inner))
    return 'roads: ' + ' | '.join(parts) + ('  [shared plumbing: many callers, not walked through]' if hub else '')


# ------------------------------------------------------------------ the real index
_REAL = []


def real(con=None):
    """the Roads of the real index + coverage.json (+ the table), built once per process; None when the index is not there"""
    import qblind      # S111 QBLIND: a road is a tag of our table (roads.toml), not a game fact: none under the blind switch
    if qblind.on():
        return None
    if _REAL:
        return _REAL[0]
    try:
        import q
        c = con or q.connect(q.DB)
        table = load_table()
        edges = c.execute('SELECT DISTINCT src, dst FROM edges').fetchall()
        cov = q.load_coverage()
        funcs = {}
        if cov and 'error' not in cov and str(cov.get('format', '')).startswith('wwe2k14-coverage/'):
            for k, v in cov.get('functions', {}).items():
                funcs[int(k, 16)] = v
        _REAL.append(Roads(table, [(r[0], r[1]) for r in edges], funcs))
    except Exception:
        _REAL.append(None)
    return _REAL[0]


def line_of(a):
    """q.print_fn's line; never raises"""
    r = real()
    return r.line(a) if r else ''


def short_of(a):
    r = real()
    return r.short(a) if r else ''


def names_of(a):
    r = real()
    return r.names(a) if r else frozenset()


def unit_line(addrs):
    """`q read unit`: the roads of a unit = the union over its functions, each road with how many of the unit's functions are on it"""
    r = real()
    if not r:
        return ''
    n, cnt = len(addrs), {}
    for a in addrs:
        for road in r.of(a):
            cnt[road] = cnt.get(road, 0) + 1
    if not cnt:
        return '  roads: none known for the %d functions of the unit' % n
    return '  roads: ' + ' | '.join('%s (%d of %d functions)' % (k, v, n) for k, v in sorted(cnt.items()))


# ------------------------------------------------------------------ the verb
def parse_addr(s):
    m = re.fullmatch(r'(?:sub_|0x)([0-9A-Fa-f]{8})', s)
    return int(m.group(1), 16) if m else None


def main(argv, con):
    if not argv or argv[0] in ('-h', '--help'):
        print(__doc__)
        return 0 if argv else 2
    import qblind
    if qblind.on():      # S111 QBLIND: the whole answer is our table
        raise RoadsError(qblind.withheld('road tags (our table tools\\q\\roads.toml, not the game code)'))
    t = load_table()
    if argv[0] == '--table':
        print('road entries (%d); hub = %d distinct callers; table: tools\\q\\roads.toml' % (len(t['entries']), t['hub']))
        for e in t['entries']:
            print('  %-20s %-13s sub_%08X [%s]  %s' % (e['road'], e['stage'], e['func'], e['mark'], e['source']))
        print('scenarios -> roads (%d)' % len(t['scenarios']))
        for k, (road, stage) in t['scenarios'].items():
            print('  %-24s %s(%s)' % (k, road, stage))
        return 0
    r = real(con)
    if r is None:
        raise RoadsError('no index: build it with py tools\\q\\build_index.py')
    if argv[0] == '--scenarios':
        import q
        cov = q.load_coverage() or {}
        names = list(cov.get('scenarios', {}))
        print('coverage scenarios mapped: %d; unmapped: %s' % (sum(1 for n in names if n in t['scenarios']),
                                                               ', '.join(n for n in names if n not in t['scenarios']) or 'none'))
        return 0
    if argv[0] == '--road':
        if len(argv) < 2:
            raise RoadsError('q roads --road NAME [--count]')
        want = argv[1]
        hit = sorted(a for a, rr in r.by_addr.items() if want in rr)
        print('road %s: %d functions' % (want, len(hit)))
        if '--count' not in argv:
            for a in hit[:60]:
                print('  sub_%08X  %s' % (a, describe(r.of(a))[7:]))
            if len(hit) > 60:
                print('  ... %d more (q roads --road %s --count: the count only)' % (len(hit) - 60, want))
        return 0
    a = parse_addr(argv[0])
    if a is None:
        raise RoadsError('q roads sub_X | 0xADDR | --table | --road NAME [--count] | --scenarios')
    print('sub_%08X  %s' % (a, r.line(a)))
    for road, how in sorted(r.of(a).items()):
        if how['ran']:
            print('  %s: ran (coverage scenarios) in stage %s' % (road, ', '.join(sorted(how['ran']))))
        if how['static']:
            print('  %s: reached by direct calls from %s' % (road, ', '.join('sub_%08X (%s)' % v for v in sorted(how['via']))))
    return 0


if __name__ == '__main__':
    sys.path.insert(0, HERE)
    import q
    try:
        sys.exit(main(sys.argv[1:], q.connect(q.DB)))
    except RoadsError as ex:
        print('q: %s' % ex, file=sys.stderr)
        sys.exit(2)
