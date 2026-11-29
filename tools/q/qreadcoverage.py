r"""qreadcoverage (S111 lane COVREPORT, RENDER100 close-out): which game areas the stored maps (read pages) do NOT cover that real work needed.

  q read coverage [--page TEXT] [--since YYYY-MM-DD] [--top N=30] [--units N=40] [--json]
        the mapping queue: every game function the probes / reviews read raw (the `## What I read` section of docs\research\s1*\*.md, plus the
        addresses of db\claims\*.json: the claim's address and the addresses of its evidence), mapped to its unit, and each unit to the stored pages
        that hold it. Report: units read that sit in NO page (ranked by how many distinct notes needed them, then recency), grouped into areas
        (call-linked unmapped units) with the nearest page by callers and the best stored reading; then per page: units read inside it vs never.
        --page TEXT: a page counts only when its name holds TEXT (`--page render100`: the units that no render100_* page holds). (Not --where: q's own
        global --where REGEX filters the output lines and would swallow it.)
        --since DATE: only notes first committed on or after DATE.
  q read coverage --note PATH
        one note, fast (address -> unit lookups are cached in out\harness\index\coverage.s1.pkl): one line
        `raw reads: N game functions beyond the maps (M in no page: <top units>); pages used: ..`. A measurement, never a gate.

A page = a stored explanation (system_read) with member units: the units recorded by `q read members` / `q read system --from` (system_unit) and, for the
fixed systems, the units whose own reading says so. The catch-alls `other` and `unknown` are not pages. A function address that lies in no index function
(a data address, a global) is not a function read and is not counted. Everything here is a LEAD about where the maps are thin: not a fact about the game.
WWE_COVREPORT_PLANT=shift moves every unit by one (the selftest's planted twin: a mapped unit must then show as unmapped).
"""
import bisect
import collections
import datetime
import glob
import json
import os
import pickle
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))

import qnames  # noqa: E402
import qread  # noqa: E402
import qreadsys  # noqa: E402

NOTE_GLOB = os.path.join('docs', 'research', 's1*', '*.md')
CLAIM_GLOB = os.path.join('db', 'claims', '*.json')
CATCH_ALL = ('other', 'unknown', '')
HUB = 6
_ADDR = re.compile(r'(?:sub_|0x)([0-9A-Fa-f]{8})\b')
_HEAD = re.compile(r'^(#{2,4})\s+What I read\b', re.I)
_ANYHEAD = re.compile(r'^(#{1,6})\s')
CACHE = os.path.join(qnames.IDX, 'coverage.s1.pkl')


# ------------------------------------------------------------------------------------------------------------------ the note
def read_section(text):
    """the text of a note's `## What I read` section (to the next heading of its level or above); '' when there is none"""
    out, level = [], None
    for ln in text.splitlines():
        if level is None:
            m = _HEAD.match(ln)
            if m:
                level = len(m.group(1))
            continue
        m = _ANYHEAD.match(ln)
        if m and len(m.group(1)) <= level:
            break
        out.append(ln)
    return '\n'.join(out)


def addrs_in(text):
    out = []
    for m in _ADDR.finditer(text):
        a = int(m.group(1), 16)
        if a not in out:
            out.append(a)
    return out


def has_section(text):
    return any(_HEAD.match(ln) for ln in text.splitlines())


# ------------------------------------------------------------------------------------------------------------------ address -> unit
class Lookup:
    """unit_of(addr) -> unit id when the address lies inside an index function that has a unit, else None (never a data address)."""

    def __init__(self, starts, sizes, uids, plant=''):
        self.starts, self.sizes, self.uids, self.plant = starts, sizes, uids, plant

    def func_of(self, a):
        i = bisect.bisect_right(self.starts, a) - 1
        if 0 <= i and a < self.starts[i] + max(self.sizes[i], 4):
            return self.starts[i], self.uids[i]
        return None, None

    def unit_of(self, a):
        f, u = self.func_of(a)
        if f is None or u is None or u < 0:
            return None
        return u + 1 if self.plant == 'shift' else u

    @classmethod
    def real(cls, plant=''):
        d = load_cache()
        return cls(d['starts'], d['sizes'], d['uids'], plant)


_CACHE = {}


def load_cache():
    """{starts, sizes, uids, edges, ulo, uhi}: the index functions with their unit, the distinct unit -> unit call edges and each unit's range, cached against the index stamp"""
    if _CACHE:
        return _CACHE
    import qunits
    import qcodestamp
    stamp = qnames.stamp() + '|code=' + qcodestamp.stamp('qreadcoverage.py')
    try:
        with open(CACHE, 'rb') as fh:
            d = pickle.load(fh)
        if d.get('stamp') == stamp:
            _CACHE.update(d)
            return _CACHE
    except Exception:
        pass
    ix = qnames.ro(qnames.INDEX_DB)
    ix.row_factory = None
    un = qunits.open_units()
    rows = sorted(ix.execute('select addr,size from funcs'))
    ids = dict(un.execute('select func,unit_id from units'))
    edges = set()
    for s, t in ix.execute("select src,dst from edges where kind in ('call','tail')"):
        us, ut = ids.get(s), ids.get(t)
        if us is not None and ut is not None and us != ut:
            edges.add((us, ut))
    rng = {u: (lo, hi) for u, lo, hi in un.execute('select unit_id,lo,hi from unit')}
    d = {'stamp': stamp, 'starts': [a for a, _s in rows], 'sizes': [s or 4 for _a, s in rows], 'uids': [ids.get(a, -1) for a, _s in rows],
         'edges': sorted(edges), 'ulo': {u: r[0] for u, r in rng.items()}, 'uhi': {u: r[1] for u, r in rng.items()}}
    ix.close()
    un.close()
    try:
        tmp = CACHE + '.tmp%d' % os.getpid()
        with open(tmp, 'wb') as fh:
            pickle.dump(d, fh, protocol=4)
        os.replace(tmp, CACHE)
    except OSError:
        pass
    _CACHE.update(d)
    return _CACHE


# ------------------------------------------------------------------------------------------------------------------ unit -> pages
def page_map(c, where='', lat=None):
    """({unit: set(page)}, {page: set(units)}): the stored pages (an explanation exists; `other` / `unknown` are not pages) whose name holds WHERE"""
    lat = qreadsys.latest_units(c) if lat is None else lat
    stored = {p for p in qreadsys.stored_names(c) if p not in CATCH_ALL and where in p}
    page_units = {p: set() for p in stored}
    for sy, us in qreadsys.members(c).items():
        if sy in stored:
            page_units[sy].update(us)
    for u, a in lat.items():
        if a['system'] in stored:
            page_units[a['system']].add(u)
    by_unit = {}
    for p, us in page_units.items():
        for u in us:
            by_unit.setdefault(u, set()).add(p)
    return by_unit, page_units


class Maps:
    def __init__(self, lookup, by_unit, page_units, lat=None):
        self.lookup, self.by_unit, self.page_units, self.lat = lookup, by_unit, page_units, lat or {}

    @classmethod
    def real(cls, where='', plant=''):
        c = qread.open_ro()
        if c is None:
            raise qread.ReadError('q read coverage: no read store (nothing stored yet)')
        try:
            lat = qreadsys.latest_units(c)
            by_unit, page_units = page_map(c, where, lat)
        finally:
            c.close()
        return cls(Lookup.real(plant), by_unit, page_units, lat)


# ------------------------------------------------------------------------------------------------------------------ one note
def claim_addrs(claims_dir_files, note_rel):
    """{note rel path (forward slashes): [addresses]} from claims files: each claim's address and the addresses of its evidence text"""
    out = {}
    for f in claims_dir_files:
        try:
            raw = open(f, encoding='utf-8', errors='replace').read()
        except OSError:
            continue
        if '"note"' not in raw:
            continue
        try:
            rows = json.loads(raw)
        except ValueError:
            continue
        for r in rows if isinstance(rows, list) else []:
            if not isinstance(r, dict) or not r.get('note'):
                continue
            n = str(r['note']).replace('\\', '/')
            ev = ' '.join(str(r.get(k) or '') for k in ('address', 'function', 'evidence'))
            out.setdefault(n, []).extend(addrs_in(ev))
    return out


def note_reads(text, extra_addrs, lookup):
    """{function start: unit} of the game functions a note read: the addresses of its What I read section plus EXTRA_ADDRS (its claims' evidence)"""
    out = {}
    for a in list(addrs_in(read_section(text))) + list(extra_addrs):
        f, u = lookup.func_of(a)
        if f is None:
            continue
        uu = lookup.unit_of(a)
        if uu is not None:
            out[f] = uu
    return out


def judge_reads(reads, maps):
    """-> {'n': functions, 'units': {unit: n funcs}, 'unmapped': {unit: n funcs}, 'pages': {page: n funcs}}"""
    units, unm, pages = collections.Counter(), collections.Counter(), collections.Counter()
    for f, u in reads.items():
        units[u] += 1
        ps = maps.by_unit.get(u)
        if not ps:
            unm[u] += 1
        for p in ps or ():
            pages[p] += 1
    return {'n': len(reads), 'units': dict(units), 'unmapped': dict(unm), 'pages': dict(pages)}


def note_line(info, has_sec=True):
    if not has_sec:
        return 'raw reads: no `## What I read` section'
    if not info['n']:
        return 'raw reads: 0 game functions (no function address in What I read / claims)'
    m = sum(info['unmapped'].values())
    top = sorted(info['unmapped'].items(), key=lambda kv: (-kv[1], kv[0]))[:5]
    pg = sorted(info['pages'].items(), key=lambda kv: (-kv[1], kv[0]))[:6]
    return 'raw reads: %d game functions beyond the maps (%d in no page%s); pages used: %s' % (
        info['n'], m, ': ' + ', '.join('unit %d (%d fn)' % (u, n) for u, n in top) if top else '',
        ', '.join('%s (%d fn)' % (p, n) for p, n in pg) if pg else 'none')


def analyse_note(path, maps, root=None):
    """(line, info) of one note file; claims of db\\claims whose `note` is this file are included"""
    root = root or REPO
    text = open(path, encoding='utf-8', errors='replace').read()
    rel = os.path.relpath(os.path.abspath(path), root).replace('\\', '/')
    extra = []
    base = os.path.splitext(os.path.basename(path))[0]
    cands = [f for f in glob.glob(os.path.join(root, 'db', 'claims', '*_%s.json' % base))]
    for n, a in claim_addrs(cands, rel).items():
        if n == rel:
            extra.extend(a)
    info = judge_reads(note_reads(text, extra, maps.lookup), maps)
    return note_line(info, has_section(text) or info['n'] > 0), info


# ------------------------------------------------------------------------------------------------------------------ the aggregate
def note_dates(root):
    """{note rel path: date of the commit that added it (YYYY-MM-DD)}; an uncommitted note is today"""
    out = {}
    try:
        r = subprocess.run(['git', '-C', root, 'log', '--diff-filter=A', '--format=@@%cs', '--name-only', '--', 'docs/research'],
                           capture_output=True, timeout=120)
        cur = ''
        for ln in r.stdout.decode('utf-8', 'replace').splitlines():
            if ln.startswith('@@'):
                cur = ln[2:]
            elif ln.strip():
                out.setdefault(ln.strip(), cur)
    except (OSError, subprocess.SubprocessError):
        pass
    return out


def collect(root, maps, since='', note_files=None):
    """-> list of {'note', 'date', 'reads': {func: unit}} for every note with a What I read section (and its claims)"""
    files = note_files if note_files is not None else sorted(glob.glob(os.path.join(root, NOTE_GLOB)))
    dates = note_dates(root)
    today = datetime.date.today().isoformat()
    claims = claim_addrs(sorted(glob.glob(os.path.join(root, CLAIM_GLOB))), '')
    out = []
    for f in files:
        rel = os.path.relpath(os.path.abspath(f), root).replace('\\', '/')
        date = dates.get(rel, today)
        if since and date < since:
            continue
        text = open(f, encoding='utf-8', errors='replace').read()
        reads = note_reads(text, claims.get(rel, []), maps.lookup)
        if has_section(text) or reads:
            out.append({'note': rel, 'date': date, 'reads': reads})
    return out


class Unionfind:
    def __init__(self, xs):
        self.p = {x: x for x in xs}

    def find(self, x):
        while self.p[x] != x:
            self.p[x] = self.p[self.p[x]]
            x = self.p[x]
        return x

    def union(self, a, b):
        self.p[self.find(a)] = self.find(b)


def aggregate(notes, maps, edges, where=''):
    """the whole report as a dict: units, areas, pages"""
    need = collections.defaultdict(set)      # unit -> notes
    nfn = collections.defaultdict(set)       # unit -> functions
    newest = {}
    pagenotes = collections.defaultdict(lambda: collections.defaultdict(set))   # page -> unit -> notes
    for n in notes:
        for f, u in n['reads'].items():
            nfn[u].add(f)
            if n['date'] >= newest.get(u, ''):
                newest[u] = n['date']
            need[u].add(n['note'])
            for p in maps.by_unit.get(u, ()):
                pagenotes[p][u].add(n['note'])
    unmapped = sorted(u for u in need if u not in maps.by_unit)
    units = sorted(unmapped, key=lambda u: (-len(need[u]), newest.get(u, '') and -int(newest[u].replace('-', '')), u))
    uf = Unionfind(unmapped)
    inset = set(unmapped)
    callers = collections.defaultdict(set)
    for s, t in edges:
        callers[t].add(s)
    for s, t in edges:
        if s in inset and t in inset and len(callers[t]) <= HUB:      # a unit called from > HUB units is a utility, it does not make two callers one area
            uf.union(s, t)
    comps = collections.defaultdict(list)
    for u in unmapped:
        comps[uf.find(u)].append(u)
    areas = []
    for us in comps.values():
        notes_n = set()
        for u in us:
            notes_n |= need[u]
        vote = collections.Counter()
        cu = set()
        for u in us:
            cu |= {x for x in callers.get(u, ()) if x not in us}
        for x in cu:
            for p in maps.by_unit.get(x, ()):
                vote[p] += 1
        best = sorted(us, key=lambda u: (-len(need[u]), u))
        areas.append({'units': best, 'notes': len(notes_n), 'newest': max(newest[u] for u in us), 'funcs': sum(len(nfn[u]) for u in us),
                      'nearest': sorted(vote.items(), key=lambda kv: (-kv[1], kv[0]))[:3], 'callers': len(cu)})
    areas.sort(key=lambda a: (-a['notes'], -int(a['newest'].replace('-', '') or 0), a['units'][0]))
    pages = []
    for p, us in sorted(maps.page_units.items()):
        used = pagenotes.get(p, {})
        nn = set()
        for ns in used.values():
            nn |= ns
        pages.append({'page': p, 'members': len(us), 'read_units': len(used), 'notes': len(nn), 'funcs': sum(len(nfn[u]) for u in used)})
    return {'notes': len(notes), 'units_read': len(need), 'funcs_read': sum(len(v) for v in nfn.values()), 'unmapped_units': len(unmapped),
            'funcs_unmapped': sum(len(nfn[u]) for u in unmapped), 'units': [{'unit': u, 'notes': len(need[u]), 'funcs': len(nfn[u]), 'newest': newest[u],
            'note_list': sorted(need[u])} for u in units], 'areas': areas, 'pages': pages}


def kind_rows(maps, notes, extra=None):
    """S112 READ100: per page (and in all) how many member units are note-read / deep-read / tool-read / func-read / unread (qreadcode.py has the rules).
    extra (S112 FUNCREAD): a list that receives the function-coverage lines (qreadfunc.render: the instruction share)"""
    import qreadcode
    import qreadfunc
    c = qread.open_ro()
    try:
        deep, tool = qreadcode.code_read_sets(c)
        members = set().union(*maps.page_units.values()) if maps.page_units else set()
        notes_u = qreadcode.note_units(notes)
        func, cov = qreadfunc.real_func_set(c, members - notes_u - tool)      # a note-read / tool-read unit needs no coverage
    finally:
        c.close()
    if extra is not None:
        extra.extend(qreadfunc.render(cov, members, {u: qreadcode.kind_of(u, notes_u, deep, tool, func) for u in members}, deep))
    return qreadcode.page_kind_rows(maps.page_units, notes_u, deep, tool, func)


def best_reading(maps, u, width=150):
    a = maps.lat.get(u)
    if not a:
        return 'no stored reading'
    return '%s [%s]' % ((a['purpose'] or '?').replace('\n', ' ')[:width], a['confidence'] or '?')


def render(rep, maps, cache, top=30, nunits=40, where='', since=''):
    o = ['COVERAGE (q read coverage%s%s): %d notes read game code raw; %d functions in %d units; %d units (%d functions) sit in no %s page'
         % (' --page ' + where if where else '', ' --since ' + since if since else '', rep['notes'], rep['funcs_read'], rep['units_read'],
            rep['unmapped_units'], rep['funcs_unmapped'], where or 'stored')]
    o.append('')
    o.append('== top %d unmapped areas (call-linked units no page holds; ranked by distinct notes that needed them, then recency)' % min(top, len(rep['areas'])))
    for i, a in enumerate(rep['areas'][:top], 1):
        near = ', '.join('%s (%d caller units)' % kv for kv in a['nearest']) or 'none (no caller unit sits in a page)'
        o.append('%2d. %d note(s), %d fn, newest %s, %d unit(s): %s' % (i, a['notes'], a['funcs'], a['newest'], len(a['units']),
                 ', '.join(str(u) for u in a['units'][:6]) + (' ..' if len(a['units']) > 6 else '')))
        o.append('      nearest page by callers: %s' % near)
        u = a['units'][0]
        o.append('      unit %d 0x%08X..0x%08X: %s' % (u, cache['ulo'].get(u, 0), cache['uhi'].get(u, 0), best_reading(maps, u)))
    o.append('')
    o.append('== unmapped units, most needed first (%d of %d)' % (min(nunits, len(rep['units'])), len(rep['units'])))
    for r in rep['units'][:nunits]:
        o.append('  unit %-6d %2d note(s) %3d fn  newest %s  %s' % (r['unit'], r['notes'], r['funcs'], r['newest'], r['note_list'][0].split('/')[-1] + (' +%d' % (r['notes'] - 1) if r['notes'] > 1 else '')))
    o.append('')
    o.append('== pages: units read inside the page (well-used) vs never')
    used = sorted((p for p in rep['pages'] if p['read_units']), key=lambda p: (-p['notes'], p['page']))
    never = [p for p in rep['pages'] if not p['read_units']]
    for p in used:
        o.append('  %-34s %4d members, %3d read (%d fn) by %d note(s)' % (p['page'], p['members'], p['read_units'], p['funcs'], p['notes']))
    o.append('  never read inside (%d): %s' % (len(never), ', '.join(p['page'] for p in never) or '-'))
    return '\n'.join(o)


# ------------------------------------------------------------------------------------------------------------------ command line
def main(rest):
    t0 = time.time()

    def opt(flag, default=''):
        return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else default
    plant = os.environ.get('WWE_COVREPORT_PLANT', '')
    root = REPO
    if '--note' in rest:
        path = opt('--note')
        if not path or not os.path.isfile(path):
            raise qread.ReadError('q read coverage --note PATH: not a file: %r' % path)
        maps = Maps.real(opt('--page'), plant)
        line, _info = analyse_note(path, maps, root)
        print(line)
        print('(%.2f s)' % (time.time() - t0))
        return 0
    where, since = opt('--page'), opt('--since')
    maps = Maps.real(where, plant)
    cache = load_cache()
    notes = collect(root, maps, since)
    rep = aggregate(notes, maps, cache['edges'], where)
    fl = []
    krows, ktotal = kind_rows(maps, notes, fl) if where else ([], None)
    if '--json' in rest:
        rep['kinds'] = {'pages': [{'page': p, 'members': n, **k} for p, n, k in krows], 'total': ktotal and {'members': ktotal[0], **ktotal[1]}}
        rep['wall_s'] = round(time.time() - t0, 2)
        print(json.dumps(rep, indent=1))
        return 0
    print(render(rep, maps, cache, int(opt('--top', '30') or 30), int(opt('--units', '40') or 40), where, since))
    if ktotal:
        import qreadcode
        print('\n'.join([''] + qreadcode.render_kinds(krows, ktotal) + qreadcode.render_deep_rule() + fl))
    print('\n(%.1f s wall)' % (time.time() - t0))
    return 0
