r"""q gamediff (S111 GAMEDIFF): every place our renderer copies or replaces a game rule, against the game's own code, in ONE ranked table.

    py tools\q\q.py gamediff [--rebuild] [--page P] [--verdict SAME|DIFFERS|CANNOT-COMPARE|MISSING] [--top N] [--json]

THE JOIN is `q ours for` (tools\q\qoursfor.py, its site finders called once over every function of every render100 unit). A PAIR is (a function of
ours, a game function):
  * a site of kind hook / replaces, a `cited` site whose relation is MIRRORS (WATCHES / CITES / a file-scope comment are no copy), or a `follows`
    site (a stored model answer [L], marked src follows[L]); `reads` sites are no pair (a dependency, not a copy) but count as cover for MISSING;
  * every pair `q codediff` judged, every (our function, game function) a `q exprdiff` lane names (ours = the function holding the lane's
    line of ours; game = the function holding its setter / descriptor address).
THE COMPARE (library calls, no subprocess per pair): qcodediff.collect (render-state fields: DIFF / GAME-ONLY = DIFFERS, OK / DEPARTED = SAME,
UNSETTLED / OURS-ONLY = could not compare) and qexprdiff.collect (every shader-constant lane, constants and formulas: DIFF / GAME-ONLY LEAF
= DIFFERS, OK = SAME, UNSETTLED = could not compare; PASS-NEVER is not compared). `constdiff` is exprdiff's engine (qfxjoin).
CLASSES per pair: DIFFERS (any field / lane differs; WHAT = constant | formula | branch | field, with both sides' values),
else SAME (at least one field / lane compared and equal; the count of the unsettled ones is kept), else CANNOT-COMPARE (why: every field
unsettled, or no comparator reads this pair: a pair of two citations has no state fact and no constant lane).
UNREAD (S111 FIELDJOIN, tools\q\qfieldjoin.py): a pair (our function F, game unit U) the field join links (F reads >= 2 of the guest struct fields U reads on one
root, at least half of the smaller side) where U reads fields F and F's callees in its file never read: one row per pair, one lead per field (at most 12 a
pair), ranked like DIFFERS (F's visibility rank, else the unit's page rank; the tools cannot yet say how directly a field feeds a draw constant). The pairs of
every site kind that meet the link rule are the join's own links, so the rows come from the links of the render100 units.
MISSING (Jarrod's addendum): a game unit that does drawing work and has `q ours for unit:N` = 0 sites (a follows-only unit stays MISSING, the row says
so; a device unit whose state our reader reads has a `reads` site, so it is not MISSING): bucket E of `q gapsort` (a real D3D call after the thunk
rule, no citation of ours, not covered by the replay (A), not settled by a note (S); a unit with a `settled=DIFFERS` claim stays E) and the U rules
U1 / U2 (an appender that also calls D3D / a record opcode with no replay row). The row carries the unit's reading, its D3D calls and its page.
FORMAT (S111 FMTDIFF, tools\q\qtargetdiff.py): one row per render-target role from `q targetfmt` (target_format / blend_space / precision, the quantise step of ours in
the detail): DIFFERS when a field is DIFF / GAME-ONLY, else SAME; keyed to the creating game function and the function of ours that makes the target; ranked by the
role's visibility (scene colour, post chain, sweat map first). targetfmt missing or failing = no FORMAT rows and one problem line.
RANK: DIFFERS and MISSING first, by visibility = the OURS100 rank of our function (qoursreach: 1 ring / wrestlers / post ... 9 creation, 10 unreached),
for a rank-10 function and for MISSING the rank of the page's family (PAGE_RANK keywords, the same order), then the number of differing fields
/ lanes. Then CANNOT-COMPARE, then SAME. PAGE = the RENDER100 page whose unit list holds the game function's unit (qourspages.Pager), for a
MISSING unit its group file (gapsort).
LEADS: every DIFFERS group and MISSING unit is one STATUS lead line in out\harness\gamediff_leads.txt: `Lead (not probed): ...`. Nothing is fixed or probed.
OUTPUT: out\harness\gamediff.tsv (one row per pair / unit), the summary by page on stdout. CACHE out\harness\index\gamediff.s1.json keyed on the
code of qgamediff.py and the q modules it imports (qcodeclosure: computed from the imports, so an edit of qanswer.py leaves it valid), our src / db files
(size + mtime) and the stamps of the stores read.
"""
import argparse
import bisect
import collections
import hashlib
import json
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import qcodeclosure  # noqa: E402
import qcodestamp  # noqa: E402,F401  (G.qcodestamp is used by the selftest)
import qshaderdiff  # noqa: E402  (S111 SHADERMAP: the shader-level rows)
import qtargetdiff  # noqa: E402  (S111 FMTDIFF: the render-target FORMAT rows, from q targetfmt)

ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
CLASSES = ('DIFFERS', 'MISSING', 'UNREAD', 'CANNOT-COMPARE', 'SAME')
MAX_UNREAD = 12                         # field leads of one UNREAD pair
MAX_TIES = 3                            # units one function of ours may tie with at the best score and still get UNREAD rows
PRECISE = ('comment', 'code', 'claim', 'seam-why')
CODE_DIFF, CODE_SAME, CODE_UNSET = ('DIFF', 'GAME-ONLY'), ('OK', 'DEPARTED'), ('UNSETTLED', 'OURS-ONLY')
EXPR_DIFF, EXPR_SAME, EXPR_UNSET = ('DIFF', 'GAME-ONLY LEAF'), ('OK',), ('UNSETTLED',)
MISSING_RULES = ('E', 'U1', 'U2')       # gapsort rule codes (E1 draw-path call, U1 / U2 record appenders) = drawing work with no site of ours and no cover
MAX_EXAMPLES = 40
# the OURS100 visibility order (tools\q\ours_rank.toml) applied to a page name, for what has no function of ours
PAGE_RANK = (('ring', 1), ('wrestler', 1), ('char', 1), ('post', 1), ('model', 1), ('frame', 1), ('draw', 1), ('light', 1), ('shader', 1), ('material', 1), ('d3d', 1), ('crowd', 2), ('stage', 3), ('tron', 3),
             ('screen', 3), ('map', 3), ('arena', 4), ('prop', 5), ('particle', 6), ('flash', 6), ('hud', 7), ('menu', 8), ('ui', 8), ('2d', 8),
             ('creat', 9), ('texbuild', 9))
NUM = re.compile(r'^[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?[fu]?$')
ADDR = re.compile(r'([0-9A-Fa-f]{8})')


class GamediffError(Exception):
    pass


def tail(name):
    return re.sub(r'\(.*$', '', name or '').strip()


def hx(a):
    return 'sub_%08X' % a


def page_key(p):
    p = (p or '').strip()
    return re.sub(r'^render100_', '', p) if p else '(no page)'


def page_rank(page):
    low = (page or '').lower()
    for k, r in PAGE_RANK:
        if k in low:
            return r
    return 10


# ---------------------------------------------------------------------------------------------------------------- the pure part

def _num(s):
    s = re.sub(r'^(?:code|mat|ours):', '', (s or '').strip())
    return bool(NUM.match(s))


def expr_what(game, ours):
    """constant when OURS is one number (the game's value is a number too, or a leaf the game feeds that ours replaces by a literal), branch when
    either side is a phi, else formula"""
    if _num(ours) or (_num(game) and 'phi' not in (ours or '')):
        return 'constant'
    if 'phi' in (game or '') or 'phi' in (ours or '') or ' ? ' in (ours or ''):
        return 'branch'
    return 'formula'


def pair_of_expr(r, ctx):
    """(our function, game function) of an exprdiff row"""
    at = (r.get('ours_at') or [''])[0]
    m = re.match(r'^(.*?):(\d+)(?:\s+\((\w[\w:]*)\))?', at)
    name, file = None, ''
    if m:
        file = m.group(1)
        name = ctx['fn_at'](file, int(m.group(2))) or m.group(3)
    if not name:
        name = '(resolver %s)' % r.get('resolver', '-')
    ga = ADDR.search(r.get('game_at') or '')
    game = ctx['fn_of'](int(ga.group(1), 16)) if ga else 0
    return tail(name), game, file


def classify(ctx):
    """ctx: pairs [{ours, file, game(int), rel, src}], code [codediff row], expr [exprdiff row], gaps [gapsort row], fn_of(addr), fn_at(file, line),
    rank_of(name, file) -> (rank, family), page_of(addr) -> page, + the dropped pairs counts. -> rows (dicts), unranked"""
    P = collections.OrderedDict()

    def get(ours, game, file='', rel='', src='', raw=''):
        k = (ours, game)
        p = P.get(k)
        if p is None:
            p = P[k] = {'ours': ours, 'game': game, 'file': file, 'rel': rel, 'src': [], 'code': [], 'expr': [], 'raw': raw or ours}
        if file and not p['file']:
            p['file'] = file
        if rel and not p['rel']:
            p['rel'] = rel
        if src and src not in p['src']:
            p['src'].append(src)
        return p
    for x in ctx['pairs']:
        get(tail(x['ours']), ctx['fn_of'](x['game']), x.get('file', ''), x.get('rel', ''), x.get('src', ''), x['ours'])
    for r in ctx['code']:
        ga = ADDR.search(r['game'])
        at = (r['ours'] or [{}])[0].get('at', '') if r.get('ours') else ''
        get(tail(r['fn']), ctx['fn_of'](int(ga.group(1), 16)) if ga else 0, at.rpartition(':')[0], 'MIRRORS', 'codediff')['code'].append(r)
    for r in ctx['expr']:
        ours, game, file = pair_of_expr(r, ctx)
        get(ours, game, file, 'MIRRORS', 'exprdiff')['expr'].append(r)
    rows = []
    cites = collections.Counter(k[0] for k in P)           # game functions each function of ours is paired with (the pure comparer's DIFFERS needs exactly one)
    for (ours, game), p in P.items():
        diffs, same, unset, departed = [], 0, [], 0
        cc, pure_note = {'cclass': '', 'reason': '', 'pure': None}, ''
        if ctx.get('sharpen') and not p['code'] and not p['expr'] and game:       # DIFFSHAPE: a pair no engine reads: the pure-function comparer, else the class
            cc = ctx['sharpen'](p['raw'], p['file'], game, ','.join(p['src']), cites[ours])
            pr = cc['pure']
            if pr and pr['verdict'] == 'DIFFERS':
                diffs.append({'tool': 'pure', 'what': 'value', 'label': pr['label'], 'game': pr['game_val'], 'ours': pr['ours_val'], 'why': pr['detail'], 'at': p['file']})
            elif pr:
                same, pure_note = same + 1, pr['detail']
        for r in p['code']:
            v = r['verdict']
            gv = '; '.join(str(g['value']) for g in r.get('game_vals', ())) or 'never sets it'
            ov = '; '.join(str(o['value']) for o in r.get('ours', ())) or 'never sets it'
            if v in CODE_DIFF:
                diffs.append({'tool': 'codediff', 'what': 'field', 'label': r['field'], 'game': gv, 'ours': ov, 'why': r['why'],
                              'at': ', '.join(o['at'] for o in r.get('ours', ())[:2])})
            elif v in CODE_SAME:
                same += 1
                departed += v == 'DEPARTED'
            elif v in CODE_UNSET:
                unset.append(r['why'])
        for r in p['expr']:
            v = r['verdict']
            if v in EXPR_DIFF:
                diffs.append({'tool': 'exprdiff', 'what': expr_what(r['game'], r['ours']), 'label': '%s.%s' % (r['name'], r.get('lane') or '-'),
                              'game': r['game'], 'ours': r['ours'], 'why': r['why'], 'at': ', '.join(r.get('ours_at') or []),
                              'effect': r.get('effect', '')})
            elif v in EXPR_SAME:
                same += 1
            elif v in EXPR_UNSET:
                unset.append(r['why'])
        page = ctx['page_of'](game)
        rank, family = ctx['rank_of'](ours, p['file'])
        row = {'verdict': None, 'page': page, 'ours': ours, 'file': p['file'], 'game': hx(game) if game else '-', 'rel': p['rel'],
               'src': ','.join(p['src']), 'family': family, 'ours_rank': rank, 'n_diff': len(diffs), 'n_same': same, 'n_unset': len(unset),
               'tools': sorted({d['tool'] for d in diffs} | ({'codediff'} if p['code'] else set()) | ({'exprdiff'} if p['expr'] else set())),
               'what': '', 'game_val': '', 'ours_val': '', 'detail': '', 'unit': None, 'examples': [], 'cclass': ''}
        if diffs:
            row['verdict'] = 'DIFFERS'
            row['what'] = '/'.join(sorted({d['what'] for d in diffs}, key=('constant', 'formula', 'branch', 'field', 'value').index))
            row['game_val'], row['ours_val'] = diffs[0]['game'], diffs[0]['ours']
            groups = collections.OrderedDict()
            for d in diffs:       # one example per (field, values, why): the same fault in many effects is one lead
                groups.setdefault((d['label'], d['game'], d['ours'], d['why']), []).append(d)
            row['examples'] = [dict(g[0], n=len(g)) for g in list(groups.values())[:MAX_EXAMPLES]]
            row['detail'] = '%d differing of %d compared; first: %s: %s' % (len(diffs), len(diffs) + same, diffs[0]['label'], diffs[0]['why'][:160])
        elif same:
            row['verdict'] = 'SAME'
            row['detail'] = '%d compared equal%s%s' % (same, ' (%d departed at the site)' % departed if departed else '',
                                                       ', %d unsettled' % len(unset) if unset else '') + ('; ' + pure_note if pure_note else '')
        else:
            row['verdict'] = 'CANNOT-COMPARE'
            row['detail'] = ('%d field(s) / lane(s) unsettled: %s' % (len(unset), unset[0][:160])) if unset else \
                'no comparator reads this pair (no render-state fact of this function in codediff, no constant lane in exprdiff)' + \
                ((' [%s] %s' % (cc['cclass'], cc['reason'])) if cc['cclass'] else '')
            row['cclass'] = cc['cclass'] if not unset else 'unsettled lane'
        rows.append(row)
    paired = {r['game'] for r in rows if r['src'] != 'follows[L]'}    # a stored `follows:` answer is a model's lead [L], not a site of ours
    for g in ctx['gaps']:
        rule = g['rule'].split()[0]
        if not rule.startswith(MISSING_RULES) or any(hx(a) in paired for a in g.get('funcs', ())) or g.get('ours_sites', 0):
            continue
        page = page_key(g.get('page')) if g.get('page') not in (None, '(no page)') else ctx['page_of'](g.get('top') or 0)
        rows.append({'verdict': 'MISSING', 'page': page, 'ours': '(none)', 'file': '', 'game': hx(g['top']) if g.get('top') else '-', 'rel': '',
                     'src': 'gapsort ' + g['rule'], 'family': '', 'ours_rank': 10, 'n_diff': g.get('calls', 0), 'n_same': 0, 'n_unset': 0,
                     'tools': ['gapsort'], 'what': 'unit not drawn by ours', 'game_val': (g.get('reading') or '(no stored reading)').replace('\n', ' ')[:200],
                     'ours_val': '(no site of ours)' + ('; only %d stored follows: answer(s) [L]' % g['ours_follows'] if g.get('ours_follows') else ''),
                     'detail': g['evidence'], 'unit': g['unit'], 'examples': []})
    for u in ctx.get('unread', ()):
        ours = tail(u['ours'])
        rank, family = ctx['rank_of'](ours, u['file'])
        ex = [{'what': 'field', 'label': '%s%s' % (u['root'], '+%d' % f['off']), 'game': 'read by ' + ', '.join(hx(a) for a in f['readers'][:3]), 'ours': 'never read', 'n': 1}
              for f in u['fields']]
        rows.append({'verdict': 'UNREAD', 'page': ctx['page_of'](u['game']), 'ours': ours, 'file': u['file'], 'game': hx(u['game']), 'rel': '', 'src': 'fields[L]',
                     'family': family, 'ours_rank': rank, 'n_diff': len(ex), 'n_same': u['shared'], 'n_unset': 0, 'tools': ['fieldjoin'], 'what': 'field',
                     'game_val': '%s (%s)' % (', '.join(e['label'] for e in ex[:6]), u.get('gname') or hx(u['game'])), 'ours_val': 'never read',
                     'detail': '%d field(s) of %s that %s reads, never read by ours (shares %d of %d)' % (len(ex), u['root'], u.get('gname') or hx(u['game']), u['shared'],
                                                                                                         u.get('n_unit', 0)),
                     'unit': u['unit'], 'examples': ex[:MAX_UNREAD], 'gname': u.get('gname', '')})
    rows.extend(qshaderdiff.game_rows(ctx.get('shader', ()), ctx['page_of']))      # S111 SHADERMAP: one row per (our fx.json variant, game shader hash)
    rows.extend(qtargetdiff.game_rows(ctx.get('format', ()), ctx['page_of']))      # S111 FMTDIFF: one FORMAT row per render-target role
    for r in rows:
        r['rank'] = r['ours_rank'] if r['ours_rank'] < 10 else page_rank(r['page'])
        r['n_lead'] = len(r['examples']) if r['verdict'] in ('DIFFERS', 'UNREAD') else int(r['verdict'] == 'MISSING')
    rows.sort(key=lambda r: (CLASSES.index(r['verdict']) if r['verdict'] in ('SAME', 'CANNOT-COMPARE') else 0, r['rank'], -r['n_diff'], r['ours'], r['game']))
    for r in rows:
        r['lead'] = lead_line(r) if r['verdict'] in ('DIFFERS', 'MISSING', 'UNREAD') else ''
    return rows


def unread_lead(r, e):
    return ('Lead (not probed): UNREAD %s vs %s%s [%s, rank %d]: %s is read by the game (%s), never by %s or its callees (shares %d fields; q gamediff).'
            % (r['ours'], r['game'], ' (%s)' % r['gname'] if r.get('gname') else '', r['page'], r['rank'], e['label'], e['game'], r['ours'], r['n_same']))


def lead_line(r):
    if r['verdict'] == 'UNREAD':
        return unread_lead(r, r['examples'][0])
    if r['verdict'] == 'MISSING':
        return ('Lead (not probed): MISSING game unit %s (%s) [%s, rank %d]: %s: %s (%d D3D call(s)); no site of ours; q gamediff.'
                % (r['unit'], r['game'], r['page'], r['rank'], r['src'], r['game_val'], r['n_diff']))
    return ('Lead (not probed): %s vs %s [%s, rank %d]: %s differs, game %s, ours %s (%d of %d compared; q gamediff).'
            % (r['ours'], r['game'], r['page'], r['rank'], r['what'], r['game_val'][:80], r['ours_val'][:80], r['n_diff'], r['n_diff'] + r['n_same']))


def lead_lines(rows):
    """STATUS lead format: one line per DIFFERS group (a pair with several differing fields lists each) and per MISSING unit"""
    out = []
    for r in rows:
        if r['verdict'] == 'MISSING':
            out.append(r['lead'])
        elif r['verdict'] == 'UNREAD':
            out.extend(unread_lead(r, e) for e in r['examples'])
        elif r['verdict'] == 'DIFFERS':
            for e in r['examples'] or [{'what': r['what'], 'label': '-', 'game': r['game_val'], 'ours': r['ours_val'], 'n': 1}]:
                out.append('Lead (not probed): %s vs %s [%s, rank %d]: %s %s differs, game %s, ours %s%s (q gamediff).'
                           % (r['ours'], r['game'], r['page'], r['rank'], e['what'], e['label'], e['game'][:90], e['ours'][:90],
                              ' [x%d]' % e['n'] if e.get('n', 1) > 1 else ''))
    return out


def summary(rows):
    """{page: Counter of class}, ordered by DIFFERS + MISSING then pairs"""
    by = collections.defaultdict(collections.Counter)
    for r in rows:
        by[r['page']][r['verdict']] += 1
    return dict(sorted(by.items(), key=lambda kv: (-(kv[1]['DIFFERS'] + kv[1]['MISSING']), -sum(kv[1].values()), kv[0])))


# ---------------------------------------------------------------------------------------------------------------- the real inputs

def main_root():
    """the main checkout (the captures, the r100 groups and the feed table live there, never copied into a worktree)"""
    try:
        r = subprocess.run(['git', 'rev-parse', '--git-common-dir'], cwd=ROOT, capture_output=True, text=True, timeout=30)
        c = os.path.abspath(os.path.join(ROOT, r.stdout.strip()))
        return os.path.dirname(c) if os.path.basename(c) == '.git' else ROOT
    except (OSError, subprocess.SubprocessError):
        return ROOT


def code_files():
    """the code the result depends on: this module and what it imports, transitively (qcodeclosure, computed), not every q module"""
    return qcodeclosure.closure('qgamediff.py')


def code_stamp():
    return qcodeclosure.stamp('qgamediff.py', extra=('../split/read_unit.py',))


def input_stamp(con_paths):
    h = hashlib.sha1()
    for base in ('src', 'db/claims', 'db/seams', 'db/facts', 'docs/research/s111'):
        top = os.path.join(ROOT, base)
        for dp, dn, fn in os.walk(top):
            dn.sort()
            for f in sorted(fn):
                try:
                    st = os.stat(os.path.join(dp, f))
                except OSError:
                    continue
                h.update(('%s/%s:%d:%d|' % (dp[len(ROOT):], f, st.st_size, st.st_mtime_ns)).encode())
    for p in con_paths:
        try:
            st = os.stat(p)
            h.update(('%s:%d:%d|' % (os.path.basename(p), st.st_size, st.st_mtime_ns)).encode())
        except OSError:
            h.update(os.path.basename(p).encode())
    return h.hexdigest()[:16] + '|code=' + code_stamp()


def cache_path():
    return os.path.join(ROOT, 'out', 'harness', 'index', 'gamediff.s1.json')


def gather(con):
    """-> ctx for classify(), from the real stores; library calls only"""
    import qcodediff
    import qexprdiff
    import qgapsort
    import qnames
    import qourspages
    import qoursdb
    import qourssheet
    ix = qnames.ro(qnames.INDEX_DB)
    funcs = sorted(ix.execute('select addr, size from funcs'))
    starts = [a for a, _s in funcs]
    sizes = [s or 4 for _a, s in funcs]

    def fn_of(a):
        i = bisect.bisect_right(starts, a) - 1
        return starts[i] if 0 <= i and a < starts[i] + max(sizes[i], 4) else a
    pager = qourspages.Pager.real()
    memo = {}

    def page_of(a):
        if not a:
            return '(no page)'
        if a not in memo:
            ps = sorted(pager.count([a])) if pager else []
            memo[a] = page_key(ps[0]) if ps else '(no page)'
        return memo[a]
    with qoursdb.opened(ROOT) as (oc, info):
        qourssheet.fill_rank(oc, info['root'])
        fns = [dict(r) for r in oc.execute('SELECT file, name, start, end, rank, family FROM fn')]
    by_file = collections.defaultdict(list)
    by_name = {}
    for f in fns:
        by_file[f['file']].append(f)
        k = tail(f['name'])
        if k not in by_name or (f['rank'] or 10) < (by_name[k]['rank'] or 10):
            by_name[k] = f
    exact = {(f['file'], tail(f['name'])): f for f in fns}

    def fn_at(file, line):
        best = None
        for f in by_file.get(file, ()):
            if f['start'] <= line <= (f['end'] or f['start']) and (best is None or f['start'] > best['start']):
                best = f
        return best['name'] if best else None

    def rank_of(name, file):
        f = exact.get((file, name)) or by_name.get(name)
        return ((f['rank'] if f['rank'] is not None else 10), f['family'] or '') if f else (10, '')
    # THE JOIN: q ours for (tools\q\qoursfor.py), its site finders called once over every function of every render100 unit
    import qoursfor
    import qunits
    uc = qunits.open_units()
    page_units = set().union(*pager.page_units.values()) if pager and pager.page_units else set()
    members = {f for f, u in uc.execute('select func, unit_id from units') if u in page_units}
    owner = qoursfor.owner_fn()
    sites = []
    if members:
        sites = (qoursfor.pair_sites(ROOT, members, min(members), max(members), owner) + qoursfor.midasm_sites(ROOT, members, owner)
                 + qoursfor.replay_sites(ROOT, members) + qoursfor.follows_sites(ROOT, members))
    pairs = []
    for s in sites:     # a port: a hook, a native replacement, a MIRRORS citation, a stored follows answer [L]; WATCHES / CITES / file scope are no copy
        if s['func'].startswith('(file scope') or s['func'].startswith('replay dispatch'):
            continue
        rel = s['note'].split(',')[0]
        if s['kind'] == 'cited' and rel != 'MIRRORS':
            continue
        pairs.append({'ours': s['func'], 'file': s['file'], 'game': s['game'], 'rel': rel if s['kind'] == 'cited' else s['kind'],
                      'src': 'follows[L]' if s['kind'] == 'follows' else s['kind']})
    code_rows, code_problems, _ci = qcodediff.collect(None, rank=False)
    expr_rows, expr_problems, _k = qexprdiff.collect(con)
    mr = main_root()
    ns = argparse.Namespace(callers_of=None, feed_tsv=os.path.join(mr, 'out', 'feed', 'feed_keyed.tsv'), groups=os.path.join(mr, 'out', 'r100', 'groups'))
    gap = qgapsort.build(ns, qnames.ro(qnames.INDEX_DB))
    reads_fn = qoursfor.feed_reads
    for g in gap['rows']:       # `q ours for unit:N` of every drawing gap unit: the sites of ours that depend on it (a device unit our reader reads is covered)
        if g['rule'].startswith(MISSING_RULES):
            tg = qoursfor.resolve('unit:%d' % g['unit'])
            ss = qoursfor.collect(ROOT, tg, owner, reads_fn, qoursfor.follows_sites, tuple(k for k in qoursfor.KINDS if k != 'fields'))   # a [L] fields link is no cover
            g['ours_sites'] = sum(1 for x in ss if x['kind'] != 'follows')
            g['ours_follows'] = sum(1 for x in ss if x['kind'] == 'follows')
            g['ours_kinds'] = dict(collections.Counter(x['kind'] for x in ss))
    shader_rows, shader_problems = qshaderdiff.collect()
    format_rows, format_problems = qtargetdiff.collect(con)
    return {'pairs': pairs, 'format': format_rows, 'code': code_rows, 'expr': expr_rows, 'gaps': gap['rows'], 'fn_of': fn_of, 'fn_at': fn_at, 'rank_of': rank_of,
            'shader': shader_rows, 'page_of': page_of, 'problems': code_problems + expr_problems + gap['notes'] + shader_problems + format_problems, 'unread': unread_pairs(uc, page_units),
            'sharpen': real_sharpener(con, fns, {a: s for a, s in funcs})}


def real_sharpener(con, fns, size_of):
    """DIFFSHAPE: qgamediff_why.Sharpener over the real stores (the ours fn table, the decomp cache, the index sizes)"""
    import qdecomp
    import qgamediff_why
    memo = {}

    def decomp(a):
        if a not in memo:
            try:
                memo[a] = qdecomp.decompile(con, a)['lines']
            except (qdecomp.DecompError, OSError, ValueError, KeyError, IndexError):
                memo[a] = None
        return memo[a]
    return qgamediff_why.Sharpener(ROOT, fns, decomp, lambda a: (size_of.get(a) or 0) // 4).sharpen


def unread_pairs(uc, page_units):
    """the UNREAD pairs: every (function of ours, render100 unit) the field join links, with the fields the unit reads and ours never does"""
    import qfieldjoin
    j = qfieldjoin.real_join(ROOT)
    cand = collections.defaultdict(list)
    for uid in sorted(page_units):
        ms = j.by_unit.get(uid, [])
        for l in j.links(ms) if ms else ():
            fl = j.unread(l['file'], l['func'], ms)
            if fl:
                cand[(l['file'], l['func'])].append({'ours': l['func'], 'file': l['file'], 'game': l['game'], 'unit': uid, 'root': l['root'], 'shared': len(l['shared']),
                                                     'n_unit': l['n_unit'], 'fields': fl})
    out = []
    for k, cs in sorted(cand.items()):
        # one function of ours follows ONE unit: the best (most shared, then the most covered); a function that ties with more than MAX_TIES units
        # reads a struct every unit reads (a shared global), which says nothing about which unit it replaces: no row
        cs.sort(key=lambda c: (-c['shared'], c['n_unit'], c['unit']))
        ties = [c for c in cs if (c['shared'], c['n_unit']) == (cs[0]['shared'], cs[0]['n_unit'])]
        if len(ties) <= MAX_TIES:
            out.extend(ties)
    return out


def store_paths():
    import qnames
    import qread
    import qunits
    mr = main_root()
    gdir = os.path.join(mr, 'out', 'r100', 'groups')
    return [qnames.INDEX_DB, qunits.UNITS_DB, qread.READ_DB, qshaderdiff.diff_path(), os.path.join(ROOT, 'out', 'harness', 'index', 'pairs.s3.db'),
            os.path.join(ROOT, 'out', 'harness', 'index', 'ours_read.s1.db'), os.path.join(mr, 'out', 'feed', 'feed_keyed.tsv'),
            os.path.join(ROOT, 'out', 'feed', 'feed_keyed.tsv'), os.path.join(ROOT, 'out', 'harness', 'index', 'fields.s2.db')] + \
        [os.path.join(gdir, f) for f in (sorted(os.listdir(gdir)) if os.path.isdir(gdir) else [])]


def stale_line(info):
    """S112 GDREAD: the one line a reader prints when it answered from a cache whose key no longer matches"""
    return '(gamediff cache from %s: stale against the %s; q gamediff --rebuild refreshes it)' % (info.get('cache_time'), info.get('stale'))


def compute(con, rebuild=False, read_only=False):
    """-> (rows, info). A READER never builds when a cache exists (S112 GDREAD: a stale cache is answered as it stands, info['stale'] = 'code' / 'inputs',
    info['cache_time']); only rebuild=True, or no cache at all, runs the full build (minutes). read_only=True: no cache is an error, never a build."""
    path = cache_path()
    d = None
    if not rebuild:
        try:
            with open(path, encoding='utf-8') as f:
                d = json.load(f)
            d['rows'], d['info']
        except (OSError, ValueError, KeyError, TypeError):
            d = None
        if d is not None:
            key = input_stamp(store_paths())
            info = dict(d['info'], cached=True)
            if d.get('key') != key:
                info['stale'] = 'code' if str(d.get('key')).split('|code=')[-1] != key.split('|code=')[-1] else 'inputs'
                info['cache_time'] = time.strftime('%Y-%m-%d %H:%M', time.localtime(os.path.getmtime(path)))
            return d['rows'], info
        if read_only:
            raise GamediffError('no gamediff cache (%s): q gamediff --rebuild builds it (about 30-110 s)' % os.path.relpath(path, ROOT))
        print('(no gamediff cache: building it now, about 30-110 s)', file=sys.stderr)
    shader_notes = qshaderdiff.refresh(qshaderdiff.diff_path())      # S111 review: a stale / missing diff.json is rebuilt BEFORE the key, which stats it
    t0 = time.time()
    ctx = gather(con)
    rows = classify(ctx)
    info = {'seconds': round(time.time() - t0, 1), 'problems': (shader_notes + ctx['problems'])[:10], 'cached': False,
            'inputs': {'pairs': len(ctx['pairs']), 'codediff_rows': len(ctx['code']), 'exprdiff_lanes': len(ctx['expr']), 'gapsort_units': len(ctx['gaps'])}}
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = path + '.tmp'
    key = input_stamp(store_paths())      # the run itself refreshes stores it reads (pairs table, ours store): the key of the state it leaves
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump({'key': key, 'rows': rows, 'info': info}, f)
    os.replace(tmp, path)
    return rows, info


TSV_COLS = ('rank', 'verdict', 'page', 'ours_rank', 'family', 'ours', 'file', 'game', 'unit', 'tools', 'what', 'n_diff', 'n_same', 'n_unset', 'n_lead',
            'game_val', 'ours_val', 'src', 'detail', 'lead', 'cclass')


def write_outputs(rows, out_dir=None):
    out_dir = out_dir or os.path.join(ROOT, 'out', 'harness')
    os.makedirs(out_dir, exist_ok=True)
    tsv = os.path.join(out_dir, 'gamediff.tsv')
    clean = lambda v: re.sub(r'[\t\r\n]+', ' ', str(v if v is not None else ''))
    with open(tsv, 'w', encoding='utf-8', newline='') as f:
        f.write('\t'.join(TSV_COLS) + '\n')
        for r in rows:
            f.write('\t'.join(clean(','.join(r[c]) if c == 'tools' else r.get(c)) for c in TSV_COLS) + '\n')
    leads = os.path.join(out_dir, 'gamediff_leads.txt')
    with open(leads, 'w', encoding='utf-8', newline='') as f:
        f.write('\n'.join(lead_lines(rows)) + '\n')
    return tsv, leads


def print_summary(rows, info, top, out=sys.stdout):
    tot = collections.Counter(r['verdict'] for r in rows)
    pr = '%d rows (%d pairs of ours x game, %d MISSING units): ' % (len(rows), len(rows) - tot['MISSING'], tot['MISSING'])
    print(pr + ', '.join('%s %d' % (c, tot[c]) for c in CLASSES), file=out)
    leads = collections.Counter()
    for r in rows:
        leads[r['page']] += r.get('n_lead', 0)
    print('%-34s %7s %7s %7s %7s %7s %6s' % ('page', 'DIFFERS', 'MISSING', 'UNREAD', 'CANNOT', 'SAME', 'leads'), file=out)
    for p, c in summary(rows).items():
        print('%-34s %7d %7d %7d %7d %7d %6d' % (p[:34], c['DIFFERS'], c['MISSING'], c['UNREAD'], c['CANNOT-COMPARE'], c['SAME'], leads[p]), file=out)
    cls = collections.Counter(r.get('cclass') or '(no class)' for r in rows if r['verdict'] == 'CANNOT-COMPARE')
    if cls:
        print('CANNOT-COMPARE by class: ' + '; '.join('%s %d' % kv for kv in cls.most_common()), file=out)
    lead = [r for r in rows if r['verdict'] in ('DIFFERS', 'MISSING', 'UNREAD')][:top]
    if lead:
        print('top %d DIFFERS / MISSING by visibility:' % len(lead), file=out)
        for r in lead:
            print('  r%-2d %-8s [%s] %s vs %s: %s; game %s, ours %s' % (r['rank'], r['verdict'], r['page'], r['ours'], r['game'], r['what'],
                                                                    r['game_val'][:60], r['ours_val'][:60]), file=out)
    print('%s; inputs %s' % (('cached (the full run took %s s)' % info.get('seconds')) if info.get('cached') else 'full run %s s' % info.get('seconds'),
                             info.get('inputs')), file=out)
    for p in info.get('problems', ()):
        print('PROBLEM/NOTE: ' + str(p)[:200], file=out)


def main(argv, con=None):
    ap = argparse.ArgumentParser(prog='q gamediff', description=__doc__.split('\n')[0])
    ap.add_argument('--rebuild', action='store_true', help='ignore the cache')
    ap.add_argument('--read-only', action='store_true', help='answer from the cache only; no cache is an error (qgamediff_fresh inside a probe)')
    ap.add_argument('--where', help='regex (use (?i)) over a row page / ours / file / game / what: keep the matching rows')
    ap.add_argument('--page')
    ap.add_argument('--verdict', choices=CLASSES)
    ap.add_argument('--top', type=int, default=10)
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    if con is None:
        import q as Q
        con = Q.connect(Q.DB)
    t0 = time.time()
    rows, info = compute(con, a.rebuild, a.read_only)
    tsv, leads = write_outputs(rows)
    rx = re.compile(a.where) if a.where else None
    sel = [r for r in rows if (not a.page or r['page'] == a.page) and (not a.verdict or r['verdict'] == a.verdict)
           and (rx is None or rx.search(' '.join(str(r.get(c) or '') for c in ('page', 'ours', 'file', 'game', 'what'))))]
    if info.get('stale') and not a.json:
        print(stale_line(info))
    if a.json:
        print(json.dumps({'rows': sel, 'info': info}, indent=1))
        return 0
    print_summary(sel if (a.page or a.verdict or rx) else rows, info, a.top, sys.stdout)
    print('wrote %s and %s in %.1f s' % (os.path.relpath(tsv, ROOT), os.path.relpath(leads, ROOT), time.time() - t0))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
