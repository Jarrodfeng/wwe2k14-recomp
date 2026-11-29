r"""q ours class (S111 OURS100 lane C): the CLASS of each of OUR renderer functions, and the decision SITES inside it.

    py tools\q\qoursclass.py NAME|FILE        the class + the rule that decided it, then the sites (NAME = a function, qualified or its last part; FILE = a path)
    py tools\q\qoursclass.py --stats          the section-4 table of docs\research\s111\OURS100.md: functions and lines per class
    py tools\q\qoursclass.py --stats --json   the same as JSON
    (all: --root DIR = another checkout / a fixture tree, --ref REF = the tree as it was at that git ref (built in a temp folder),
          --rebuild = drop the store, --all = no row cap)

The unit is the DECISION SITE (a statement), not the function. Class of a function, one of, in this order (rules: tools\q\ours_class_rules.toml):
  TOOL              a viewer / capture player / test (path), or `main`
  SHADER            a .glsl stage
  MIRRORS / WATCHES the best PRECISE relation of `q pairs` (comment / code / claim / seam-why) is MIRRORS / WATCHES (qpairs_rel decides it)
  PLUMB             <= 3 lines
  DECIDES-*         a look signal (a site of kind state / pick / const / order / sampler / namecmp):
                      -DATA     some site's statement reads game data (a guest read, a record word)
                      -CITED    else a site has a game address in its comment block / within 3 lines (a pairs row there), or the function
                                itself carries a CITES row of q pairs
                      -NOSOURCE else: nothing ties it to the game = the diff target
  CONSUMES          no signal, reads the live game (qpairs_rel.GUEST shapes)
  PLUMB             the rest (why says: Vulkan / look word only / no signal)
Two rules the by-hand run showed are needed: the PREDICATE rule (a bool / enum helper called inside a condition of a DECIDES function
inherits its class; one level, the callee found by name: in the same file, else the same folder, only when exactly one) and the PLUMBING GUARD on
`sampler` (in src/renderer/ with a Vulkan token in the function, mip / filter / Sampler words count only with a literal or a compare).
Assume's D / E / F rows (qassume_rules) are stored as sites too; they never decide the class.
S111 OURSCLASSFIX: [[guard]] rows of the rules file cut a signal statement that labelled readings showed is bookkeeping (a memcmp of captured records, a
std::sort of event keys, a log line naming a variant ...): stored as a `guarded` site, never a signal. A bool helper that reads a DEBUG env switch (a
`switch` site) does not inherit the predicate rule. `q ours class NAME` also prints the newest stored reading (class-ok) and whether it keeps the function
out of `q ours queue` (qourssheet: a reading `class-ok: no <class that is not DECIDES-*>` drops it, counted on the queue's footer).

Selftest only: WWE_QOURSCLASS_PLANT=no_cite | no_root | no_predicate | no_guard switches one rule off (the planted twin the selftest must see fail).
"""
import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

PLANT = os.environ.get('WWE_QOURSCLASS_PLANT', '')
RULES_FILE = os.path.join(HERE, 'ours_class_rules.toml')
SIGNALS = ('state', 'pick', 'const', 'order', 'sampler', 'namecmp')
DECIDES = ('DECIDES-NOSOURCE', 'DECIDES-CITED', 'DECIDES-DATA')
CLASSES = ('TOOL', 'SHADER', 'MIRRORS', 'WATCHES', 'CONSUMES') + DECIDES + ('PLUMB',)
TEXT_CAP = 170


class OursClassError(Exception):
    pass


# ---------------------------------------------------------------------------------------------------------------- the rules

class Rules:
    def __init__(self, path=None):
        import tomllib
        with open(path or RULES_FILE, 'rb') as f:
            d = tomllib.load(f)
        self.prefixes = tuple(d['scope']['prefixes'])
        self.tool_path = re.compile(d['tool']['path'])
        self.tool_name = re.compile(d['tool']['name'])
        self.vulkan = re.compile(d['vulkan']['token'])
        self.lookword = re.compile(d['lookword']['name'], re.I)
        self.guard_dirs = tuple(d['sampler_guard']['dirs'])
        self.lit_or_cmp = re.compile(d['sampler_guard']['literal_or_compare'])
        import qpairs_rel
        self.roots = [re.compile(x) for x in d['roots']['rx']] + [rx for rx, _why in qpairs_rel.GUEST]
        self.signal = {k: [re.compile(x) for x in d['signal'][k]['rx']] for k in SIGNALS}
        # S111 OURSCLASSFIX: [[guard]] rows (a statement a signal kind must NOT count, optionally only under some dirs) and the [switch] words
        self.guards = [(g['kind'], re.compile(g['rx']), tuple(g.get('dirs') or ('',))) for g in d.get('guard', [])]
        self.switch = [re.compile(x) for x in d['switch']['rx']]
        self.cond = re.compile(d['predicate']['cond'])
        self.not_calls = set(d['edge']['not_calls'])
        self.guest = qpairs_rel.GUEST
        self.callee = qpairs_rel._CALLEE


def in_scope(rel, rules):
    return rel.startswith(rules.prefixes)


def is_tool(rel, name, rules):
    tail = re.sub(r'\(.*$', '', name).split('::')[-1]
    return bool(rules.tool_path.search(rel)) or bool(rules.tool_name.search(tail))


# ---------------------------------------------------------------------------------------------------------------- one file: sites and edges

def _paren_end(t, i):
    """index of the `)` closing the `(` at t[i] (or len(t))"""
    d = 0
    for k in range(i, len(t)):
        if t[k] == '(':
            d += 1
        elif t[k] == ')':
            d -= 1
            if d == 0:
                return k
    return len(t)


def cond_ranges(t):
    return [(m.end() - 1, _paren_end(t, m.end() - 1)) for m in re.finditer(r'\b(?:if|while|switch)\s*\(', t)]


def in_condition(t, ranges, pos):
    """True when the call at t[pos:] sits inside an if / while / switch condition, or right after `!`, `&&`, `||`, `?`"""
    if any(a < pos < b for a, b in ranges):
        return True
    pre = t[:pos].rstrip()
    pre = re.sub(r'(?:\w+(?:::|\.|->))*$', '', pre).rstrip()
    return pre.endswith(('!', '&&', '||', '?'))


def comment_start(v, a):
    """first line of the comment-only lines directly above line a (at most 12), else a"""
    k = a
    while k > 1 and a - k < 12 and v.r(k - 1).lstrip().startswith(('//', '/*', '*')) and v.c(k - 1).strip() == '':
        k -= 1
    return k


def _clip(s):
    s = re.sub(r'\s+', ' ', s).strip()
    return s if len(s) <= TEXT_CAP else s[:TEXT_CAP - 3] + '...'


def fn_facts(v, rules):
    """{qual: {start, end, lines, ret, vk, guest, look}} of the functions of one View (overloads merged: lines summed)"""
    src = v.src
    spans = [sp for sp in src.spans if sp['kind'] == 'func' and sp['end'] is not None]
    out = {}
    for sp in spans:
        q = sp['qual'] or sp['name']
        body = '\n'.join(v.c(k) for k in range(sp['start'], min(sp['end'], v.n()) + 1))
        f = out.get(q)
        if f is None:
            head = ' '.join(v.c(k).strip() for k in range(sp['start'], (sp['open'] or sp['start']) + 1))
            tail = re.sub(r'\(.*$', '', q).split('::')[-1]
            i = head.find(tail + '(') if tail else -1
            if i < 0 and tail:
                m = re.search(r'\b' + re.escape(tail) + r'\s*\(', head)
                i = m.start() if m else -1
            ret = re.sub(r'(?:\w+::)+$', '', head[:i].strip()).strip() if i > 0 else ''
            f = out[q] = {'start': sp['start'], 'end': sp['end'], 'lines': 0, 'ret': ret, 'body': '', 'name': q}
        f['start'] = min(f['start'], sp['start'])
        f['end'] = max(f['end'], sp['end'])
        f['lines'] += sp['end'] - sp['start'] + 1
        f['body'] += body + '\n'
    for q, f in out.items():
        b = f.pop('body')
        f['vk'] = bool(rules.vulkan.search(b))
        g = ''
        for rx, why in rules.guest:
            if rx.search(b):
                g = why
                break
        f['guest'] = g
        tail = re.sub(r'\(.*$', '', q).split('::')[-1]
        f['look'] = bool(rules.lookword.search(tail))
    return out


def scan_view(v, rules, facts):
    """-> (sites, edges) of one View. site = dict(name, line, end, kind, text, roots, cstart); edge = (name, callee, in_cond, line)"""
    import qassume_rules as R
    src = v.src
    sites, edges = [], []
    guard_file = v.rel.startswith(rules.guard_dirs) and PLANT != 'no_guard'
    seen_edge = set()
    for a, b, t in v.stmts():
        f = src.func_at(a)
        if f is None:
            continue
        name = f['qual'] or f['name']
        raw = None
        if a <= (f['open'] or f['start']):          # the function's own head: only what follows its first `{` is body
            if '{' not in t:
                continue
            t = t.split('{', 1)[1]
            raw = v.rawcode(a, b)
            raw = raw.split('{', 1)[1] if '{' in raw else ''
            if not t.strip():
                continue
        if raw is None:
            raw = v.rawcode(a, b)
        vk = facts.get(name, {}).get('vk', False)
        roots = []
        if PLANT != 'no_root':
            roots = [m.group(0).strip() for rx in rules.roots for m in [rx.search(t)] if m]
        for kind in SIGNALS:
            text = raw if kind == 'namecmp' else t
            if not any(rx.search(text) for rx in rules.signal[kind]):
                continue
            if kind == 'sampler' and guard_file and vk and not rules.lit_or_cmp.search(t):
                continue
            if PLANT != 'no_unless' and any(gk == kind and v.rel.startswith(gd) and rx.search(raw) for gk, rx, gd in rules.guards):
                sites.append({'name': name, 'line': a, 'end': b, 'kind': 'guarded', 'text': _clip(raw), 'roots': [], 'cstart': a})     # kept for `q ours class`, never a signal
                continue
            sites.append({'name': name, 'line': a, 'end': b, 'kind': kind, 'text': _clip(raw), 'roots': roots, 'cstart': comment_start(v, a)})
        if any(rx.search(raw) for rx in rules.switch):      # a debug / test switch: stored as a site that never decides (kind `switch`), the predicate rule reads it
            sites.append({'name': name, 'line': a, 'end': b, 'kind': 'switch', 'text': _clip(raw), 'roots': [], 'cstart': a})
        crs = cond_ranges(t)
        for m in rules.callee.finditer(t):
            tail = m.group(2)
            if tail in rules.not_calls:
                continue
            callee = m.group(1) + tail
            ic = 1 if in_condition(t, crs, m.start()) else 0
            key = (name, callee, ic)
            if key in seen_edge:
                continue
            seen_edge.add(key)
            edges.append((name, callee, ic, a))
    try:
        hits = R.scan(v, set(), 'DEF')
    except Exception:
        hits = []
    for h in hits:
        name = v.func_name(h['line'])
        if not name:
            continue
        sites.append({'name': name, 'line': h['line'], 'end': h['end'], 'kind': h['sub'], 'text': _clip(h['text']), 'roots': [], 'cstart': h['line']})
    return sites, edges


# ---------------------------------------------------------------------------------------------------------------- the class of each function

def predicate_ret(ret, enums):
    if '&' in ret or '*' in ret:
        return False
    toks = re.findall(r'[A-Za-z_]\w*', ret)
    toks = [t for t in toks if t not in ('static', 'inline', 'constexpr', 'const', 'extern', 'virtual', 'explicit', 'friend', 'consteval')]
    return bool(toks) and (toks[-1] == 'bool' or toks[-1] in enums)


def classify_rows(fns, sites_by, rel_best, cites_by, edges, enums, rules):
    """fns = [dict(file, name, lines, ret, vk, guest, look)]; sites_by = {(file, name): [site dict]}; rel_best = {(file, name): (rel, game)};
    cites_by = {(file, name): [site indexes cited]}; edges = [(file, name, callee, in_cond)].  -> {(file, name): (class, why)}"""
    out = {}
    for f in fns:
        key = (f['file'], f['name'])
        rel = f['file']
        sites = [s for s in sites_by.get(key, []) if s['kind'] in SIGNALS]
        if rel.endswith('.glsl'):
            out[key] = ('SHADER', 'extension .glsl')
        elif is_tool(rel, f['name'], rules):
            out[key] = ('TOOL', 'path / name: viewer, player, test or main')
        elif rel_best.get(key, ('', ''))[0] == 'MIRRORS':
            out[key] = ('MIRRORS', 'pairs: MIRRORS sub_%s' % rel_best[key][1])
        elif rel_best.get(key, ('', ''))[0] == 'WATCHES':
            out[key] = ('WATCHES', 'pairs: WATCHES sub_%s' % rel_best[key][1])
        elif f['lines'] <= 3:
            out[key] = ('PLUMB', '<= 3 lines')
        elif sites:
            kinds = {}
            for s in sites:
                kinds[s['kind']] = kinds.get(s['kind'], 0) + 1
            sig = ', '.join('%s x%d' % kv for kv in sorted(kinds.items(), key=lambda kv: -kv[1]))
            if any(s['roots'] for s in sites):
                r = next(s['roots'][0] for s in sites if s['roots'])
                out[key] = ('DECIDES-DATA', 'signals %s; an operand is game data (%s)' % (sig, r))
            elif cites_by.get(key):
                out[key] = ('DECIDES-CITED', 'signals %s; a game address at the site(s) of %s' % (sig, ', '.join(sorted({sites_by[key][i]['kind'] for i in cites_by[key]}))))
            elif rel_best.get(key, ('', ''))[0] == 'CITES' and PLANT != 'no_cite':
                out[key] = ('DECIDES-CITED', 'signals %s; the function cites sub_%s (a CITES row of q pairs), no site is tied to it' % (sig, rel_best[key][1]))
            else:
                out[key] = ('DECIDES-NOSOURCE', 'signals %s; no game address, no data root' % sig)
        elif f['guest']:
            out[key] = ('CONSUMES', 'reads the live game (%s), no look signal' % f['guest'])
        elif f['vk']:
            out[key] = ('PLUMB', 'Vulkan tokens, no look signal')
        elif f['look']:
            out[key] = ('PLUMB', 'look word only: a name that sounds like a look, no signal')
        else:
            out[key] = ('PLUMB', 'no look signal')
    # the predicate rule
    if PLANT != 'no_predicate':
        by_tail = {}
        for f in fns:
            by_tail.setdefault(re.sub(r'\(.*$', '', f['name']).split('::')[-1], []).append(f)
        rank = {c: i for i, c in enumerate(DECIDES)}
        inherit = {}
        for file, name, callee, ic in edges:
            if not ic or out.get((file, name), ('', ''))[0] not in DECIDES:
                continue
            cands = by_tail.get(callee.split('::')[-1], [])
            near = [c for c in cands if c['file'] == file] or [c for c in cands if os.path.dirname(c['file']) == os.path.dirname(file)]
            if len(near) != 1:
                continue
            cands = near
            c = cands[0]
            ck = (c['file'], c['name'])
            if out[ck][0] != 'PLUMB' or not predicate_ret(c['ret'], enums) or ck == (file, name):
                continue
            if PLANT != 'no_switch' and any(s['kind'] == 'switch' for s in sites_by.get(ck, [])):
                continue                                    # a bool helper that reads a debug / test switch is not a look decision
            cls = out[(file, name)][0]
            if ck not in inherit or rank[cls] < rank[inherit[ck][0]]:
                inherit[ck] = (cls, 'predicate: %s %s is called inside a condition of %s' % (c['ret'].split()[-1] if c['ret'] else '?', c['name'], name))
        for ck, v in inherit.items():
            out[ck] = v
    return out


def dropped_by_reading(rd):
    """S111 OURSCLASSFIX: True when the newest stored reading of a function says `class-ok: no <CLASS>` with a class that is not a DECIDES-*
    (PLUMB / WATCHES / TOOL ...: a labeller read the whole function and it is no look decision). `no DECIDES-DATA` etc. stays a diff target."""
    return bool(rd) and rd.get('class_ok') == 'no' and bool(rd.get('class_to')) and rd['class_to'] not in DECIDES


# ---------------------------------------------------------------------------------------------------------------- the section-4 table

STAT_ROWS = (
    ('PLUMB (no signal)', lambda c, w: c == 'PLUMB' and w == 'no look signal'),
    ('PLUMB (<= 3 lines)', lambda c, w: c == 'PLUMB' and w == '<= 3 lines'),
    ('TOOL', lambda c, w: c == 'TOOL'),
    ('DECIDES-NOSOURCE', lambda c, w: c == 'DECIDES-NOSOURCE' and not w.startswith('predicate')),
    ('MIRRORS', lambda c, w: c == 'MIRRORS'),
    ('CONSUMES', lambda c, w: c == 'CONSUMES'),
    ('look word only (name sounds like a look, no signal)', lambda c, w: c == 'PLUMB' and w.startswith('look word only')),
    ('WATCHES', lambda c, w: c == 'WATCHES'),
    ('SHADER', lambda c, w: c == 'SHADER'),
    ('PLUMB (Vulkan)', lambda c, w: c == 'PLUMB' and w.startswith('Vulkan')),
    ('DECIDES-CITED', lambda c, w: c == 'DECIDES-CITED' and not w.startswith('predicate')),
    ('DECIDES-DATA (a guest read / record word)', lambda c, w: c == 'DECIDES-DATA' and not w.startswith('predicate')),
    ('inherited by the predicate rule (any DECIDES-*)', lambda c, w: c in DECIDES and w.startswith('predicate')),
)

# the by-hand counts of OURS100 section 4 ([L]: the probe's own regexes, without the two extra rules), printed beside ours
BY_HAND = {
    'PLUMB (no signal)': (3718, 42254), 'PLUMB (<= 3 lines)': (2503, 2976), 'TOOL': (1231, 21232), 'DECIDES-NOSOURCE': (796, 27140),
    'MIRRORS': (396, 17759), 'CONSUMES': (280, 7142), 'look word only (name sounds like a look, no signal)': (253, 6422), 'WATCHES': (219, 5256),
    'SHADER': (137, 2655), 'PLUMB (Vulkan)': (102, 2771), 'DECIDES-CITED': (28, 2514), 'DECIDES-DATA (a guest read / record word)': (27, 2311),
}


def stats(rows):
    """rows = [{class, why, lines, file, name}] -> dict for printing"""
    tab = []
    for label, test in STAT_ROWS:
        sel = [r for r in rows if test(r['class'], r['why'])]
        tab.append({'label': label, 'functions': len(sel), 'lines': sum(r['lines'] for r in sel), 'by_hand': BY_HAND.get(label)})
    covered = sum(t['functions'] for t in tab)
    return {'functions': len(rows), 'lines': sum(r['lines'] for r in rows), 'rows': tab, 'uncounted': len(rows) - covered}


def print_stats(st, sites_n, ref, root):
    print('q ours class --stats: %d functions, %d lines in %s%s   (store rows: %d sites)' % (st['functions'], st['lines'], root, ' at ' + ref if ref else '', sites_n))
    print('  %-52s %9s %9s    %s' % ('class', 'functions', 'lines', 'OURS100 s.4 by hand [L]: functions / lines'))
    for t in st['rows']:
        bh = '%d / %d' % t['by_hand'] if t['by_hand'] else ''
        print('  %-52s %9d %9d    %s' % (t['label'], t['functions'], t['lines'], bh))
    if st['uncounted']:
        print('  (not in a row above: %d)' % st['uncounted'])


# ---------------------------------------------------------------------------------------------------------------- CLI

def main(argv=None):
    ap = argparse.ArgumentParser(prog='qoursclass', description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('name', nargs='?', help='a function (qualified or its last part) or a file path')
    ap.add_argument('--stats', action='store_true')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--root', default=None)
    ap.add_argument('--ref', default=None, help='the tree at this git ref (built in a temp folder, removed after)')
    ap.add_argument('--rebuild', action='store_true')
    ap.add_argument('--all', action='store_true')
    a = ap.parse_args(sys.argv[1:] if argv is None else argv)
    if not a.name and not a.stats:
        ap.print_usage(sys.stderr)
        return 2
    import qoursdb
    try:
        with qoursdb.opened(a.root, a.ref, a.rebuild) as (con, info):
            fns = [dict(r) for r in con.execute('SELECT * FROM fn')]
            if a.stats:
                st = stats(fns)
                n = con.execute('SELECT COUNT(*) FROM site').fetchone()[0]
                if a.json:
                    print(json.dumps(st, indent=1))
                else:
                    print_stats(st, n, a.ref, info['root'])
                return 0
            return show(con, fns, a.name, a.json, a.all, info['root'] if not a.ref else (a.root or qoursdb.ROOT))
    except (OursClassError, qoursdb.OursDbError) as e:
        print('q ours class: %s' % e, file=sys.stderr)
        return 2


def pick_fns(fns, name):
    if '/' in name or re.search(r'\.(?:h|hpp|cpp|inc|glsl|cc|inl|c)$', name):
        rel = name.replace('\\', '/')
        return [f for f in fns if f['file'] == rel]
    want = [w for w in name.split('::') if w]
    out = []
    for f in fns:
        qs = [x for x in re.sub(r'\(.*$', '', f['name']).split('::') if x]
        if qs and len(qs) >= len(want) and qs[-len(want):] == want:
            out.append(f)
    return out


def stored_readings(root):
    """{(file, name): the newest stored reading} of a checkout ({} when it has none)"""
    import qourssheet
    rc = qourssheet.open_read(root)
    try:
        return qourssheet.latest_readings(rc)
    finally:
        if rc is not None:
            rc.close()


def reading_line(rd):
    return 'class-ok %s%s%s  (%s, %s, %s)%s' % (rd['class_ok'] or '?', ' -> ' + rd['class_to'] if rd.get('class_to') else '', '  [out of `q ours queue`]' if dropped_by_reading(rd) else '',
                                               rd.get('batch') or '?', rd.get('model') or '?', rd.get('when_') or '?', ('; ' + _clip(rd['missing'])) if rd.get('class_ok') == 'no' and rd.get('missing') else '')


def show(con, fns, name, as_json, show_all, root=None):
    hit = pick_fns(fns, name)
    if not hit:
        print('q ours class: no function of ours named %s (scope: %s)' % (name, ', '.join(Rules().prefixes)), file=sys.stderr)
        return 1
    docs = []
    readings = stored_readings(root) if root else {}
    for f in sorted(hit, key=lambda f: (f['file'], f['start'])):
        sites = [dict(r) for r in con.execute('SELECT * FROM site WHERE file = ? AND name = ? ORDER BY line, kind', (f['file'], f['name']))]
        rd = readings.get((f['file'], f['name']))
        docs.append({'file': f['file'], 'name': f['name'], 'start': f['start'], 'end': f['end'], 'lines': f['lines'], 'class': f['class'], 'why': f['why'], 'sites': sites,
                     'reading': {k: rd.get(k) for k in ('class_ok', 'class_to', 'batch', 'model', 'when_', 'missing')} if rd else None, 'in_queue': not dropped_by_reading(rd)})
    if as_json:
        print(json.dumps(docs, indent=1))
        return 0
    cap = None if show_all else 60
    for d in docs[:cap or None]:
        print('%s  %s:%d-%d (%d lines)  %s' % (d['name'], d['file'], d['start'], d['end'], d['lines'], d['class']))
        print('  why: %s' % d['why'])
        if d['reading']:
            print('  stored reading: %s' % reading_line(d['reading']))
        for s in d['sites'][:cap or None]:
            cit = json.loads(s['cites'] or '[]')
            print('  %5d %-8s %s%s%s' % (s['line'], s['kind'], s['text'], ('   | cites ' + ', '.join(cit)) if cit else '', ('   | roots ' + ', '.join(json.loads(s['roots'] or '[]'))) if s['roots'] and s['roots'] != '[]' else ''))
        if cap and len(d['sites']) > cap:
            print('  ... %d more sites of %d (--all)' % (len(d['sites']) - cap, len(d['sites'])))
    if cap and len(docs) > cap:
        print('... %d more functions of %d (--all)' % (len(docs) - cap, len(docs)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
