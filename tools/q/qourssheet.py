r"""qourssheet (S111 OURS100 lane S OURSSHEET): the diff queue of OUR renderer, the sheets a labeller reads, and what it answers.

    q ours class [NAME|FILE|--stats]            the class + the rule that decided it (qoursclass.py)
    q ours queue [--class C] [--family F] [--kind K] [--limit N | --all] [--bridge] [--json] [--ref REF]
                                                THE DIFF QUEUE: one row per decision site of a DECIDES-* function (and of an uncited site inside a
                                                MIRRORS function), ordered by rank (qoursreach), then NOSOURCE, CITED, DATA, MIRRORS inside a rank, then
                                                the function's site count. Rank 10 (unreached) is printed, never dropped; a test / tool unit under
                                                src\ that the class rules missed is cut from rank 10 only and counted in the footer.
                                                SCOPE: a review work list of OUR renderer's decision sites, not a data queue. It does not cover the game's
                                                render-thread command queue (the records the thread loop replays): that is `q rcmd`.
    q ours sheet NAME|FILE [--max-kb 4] [--out DIR] [--no-bridge] [--ref REF]     one text sheet per function (derived facts of our own code only)
    q ours sheet --queue [--limit N] [--class C] [--family F] [--rank N] [--rank-max M] [--unread] --out DIR  the sheets of the queue's functions in queue
                                                order + batch_list_NN (qbatches.py: PER_BATCH sheets / BUDGET bytes); written as they are made, a progress line every 25 sheets (S111 SHEETFAST: the
                                                bridge's verbs run once per run: qoursbridge.Bridge.prefetch, `q feed --table` from a content-keyed cache)
    q ours sheet --bundle FAMILY                 the stored readings of one family as a text bundle for system-writer (page name ours_<family>)
    q ours verdict FILE NAME LINE --verdict equal|DIFF|HABIT|ours-only --source NOTE     a settle probe's verdict on one site (written by a probe only)
    q read store-ours ANSWERS [--batch B] [--model M]     parse an ours-labeller answer file into the reading store (insert only; [L] at best)

STORES. out\harness\index\ours.s1.db (qoursdb: fn / site / edge; this module fills fn.family and fn.rank from qoursreach, keyed on the file stamps)
is a cache a rebuild may delete; so the readings and verdicts live in their OWN file out\harness\index\ours_read.s1.db (reading, site_verdict:
insert-only, the newest row of a function / site is shown, `q read store` shape). A stored reading is [L]: the model's, never a fact.
WWE_QOURSSHEET_PLANT (no_dropnote, overwrite, no_skip, flip_order) switches one rule off for the selftest's planted twins.
"""
import argparse
import collections
import json
import os
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import qourspages  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
PLANT = os.environ.get('WWE_QOURSSHEET_PLANT', '')
READ_NAME = 'ours_read.s1.db'
TEXT_CAP = 170
SHORT = {'DECIDES-NOSOURCE': 'NOSOURCE', 'DECIDES-CITED': 'CITED', 'DECIDES-DATA': 'DATA', 'MIRRORS': 'MIRRORS'}
CLASS_ORDER = {'DECIDES-NOSOURCE': 0, 'DECIDES-CITED': 1, 'DECIDES-DATA': 2, 'MIRRORS': 3}
ORIGINS = {'LOOK': 'LOOK', 'HABIT': 'HABIT', '360 HABIT': 'HABIT', '360-HABIT': 'HABIT', 'OWN-DESIGN': 'OWN-DESIGN', 'OWN DESIGN': 'OWN-DESIGN',
           'OUR OWN DESIGN': 'OWN-DESIGN', 'UNKNOWN': 'unknown'}
CITATIONS = ('yes', 'no', 'none', 'n/a')
VERDICTS = ('equal', 'DIFF', 'HABIT', 'ours-only')
SYSTEM_RX = re.compile(r'^(?:render100_[a-z0-9_]+|ours-only|unknown)$')
REQUIRED = ('decides', 'origin', 'system', 'follows', 'class-ok')
FIELDS = ('decides', 'kind', 'origin', 'citation', 'system', 'follows', 'class-ok', 'missing', 'confidence')
import qbatches                         # S112 BATCHSPLIT: the one splitter (PER_BATCH sheets / BUDGET bytes a batch_list_NN)
_TOOL_FILE = re.compile(r'(?:^|/)(?:view|viewer|player|tests?|post_proof)/|_(?:test|selftest|unit)\.[A-Za-z]+$|(?:^|/)test_[^/]*$')
_ADDR = re.compile(r'(?:sub_|0x)([0-9A-Fa-f]{8})\b')
_SWITCH = re.compile(r'REXCVAR_GET\w*\s*\(\s*(\w+)|(?:getenv|GetEnv\w*|EnvInt|EnvFlag|EnvBool)\s*\(\s*"(\w+)"')


class SheetError(Exception):
    pass


def tool_file(rel):
    """a test / viewer / player / selftest unit by its path (the R hand-back's note: rank-10 noise under src\\)"""
    return bool(_TOOL_FILE.search(rel.replace('\\', '/')))


def tail_of(name):
    return re.sub(r'\(.*$', '', name).split('::')[-1]


def _clip(s, n=TEXT_CAP):
    s = re.sub(r'\s+', ' ', s).strip()
    return s if len(s) <= n else s[:n - 3] + '...'


# ---------------------------------------------------------------------------------------------------------------- the reading store

READ_SQL = """CREATE TABLE IF NOT EXISTS reading(id INTEGER PRIMARY KEY AUTOINCREMENT, file TEXT, name TEXT, decides TEXT, kind TEXT, origin TEXT,
  citation TEXT, system TEXT, follows TEXT, class_ok TEXT, class_to TEXT, missing TEXT, confidence TEXT, batch TEXT, model TEXT, when_ TEXT);
CREATE TABLE IF NOT EXISTS site_verdict(id INTEGER PRIMARY KEY AUTOINCREMENT, file TEXT, name TEXT, line INT, text TEXT, verdict TEXT, source TEXT, when_ TEXT);
CREATE INDEX IF NOT EXISTS reading_fn ON reading(file, name);
CREATE INDEX IF NOT EXISTS verdict_fn ON site_verdict(file, name);"""


def read_path(root):
    import qoursdb
    return os.path.join(os.path.dirname(qoursdb.db_path(root)), READ_NAME)


def open_read(root, create=False):
    """the reading store of a checkout; None when it does not exist and `create` is off"""
    p = read_path(root)
    if not os.path.exists(p) and not create:
        return None
    os.makedirs(os.path.dirname(p), exist_ok=True)
    c = sqlite3.connect(p, timeout=60)
    c.row_factory = sqlite3.Row
    c.executescript(READ_SQL)
    return c


def latest_readings(rc):
    """{(file, name): reading dict}: the newest stored answer of each function"""
    out = {}
    if rc is not None:
        for r in rc.execute('SELECT * FROM reading ORDER BY id'):
            out[(r['file'], r['name'])] = dict(r)
    return out


def latest_verdicts(rc):
    """{(file, name, text): verdict dict}: the newest probe verdict of each site"""
    out = {}
    if rc is not None:
        for r in rc.execute('SELECT * FROM site_verdict ORDER BY id'):
            out[(r['file'], r['name'], r['text'])] = dict(r)
    return out


def follows_index(root):
    """{game function address (int): [(file, name, model)]} from the newest stored `follows:` of each of our functions (the rjoin `ours [L]` column)"""
    rc = open_read(root)
    out = collections.defaultdict(list)
    try:
        for (f, n), r in latest_readings(rc).items():
            for m in _ADDR.finditer(r['follows'] or ''):
                out[int(m.group(1), 16)].append((f, n, r['model'] or '?'))
    finally:
        if rc is not None:
            rc.close()
    return out


# ---------------------------------------------------------------------------------------------------------------- answers: parse + store

def parse_answers(text, known=None):
    """-> (blocks, skipped [(label, why)]). `known` = a callable (file, name) -> the store's exact (file, name) or None. A block that cannot be read
    is reported with its label and SKIPPED, never guessed."""
    raw, cur = [], None
    for ln in text.splitlines():
        m = re.match(r'^##\s+(.*?)\s*$', ln)
        if m:
            cur = [m.group(1), {}, None]
            raw.append(cur)
            continue
        if cur is None or not ln.strip() or ln.strip().startswith('```'):
            continue
        m = re.match(r'^([A-Za-z][A-Za-z-]*)\s*:\s*(.*)$', ln.strip())
        if m and m.group(1).lower() in FIELDS:
            cur[2] = m.group(1).lower()
            cur[1][cur[2]] = m.group(2).strip()
        elif cur[2]:
            cur[1][cur[2]] += ' ' + ln.strip()
    blocks, skipped = [], []
    for label, f, _last in raw:
        if label.lower() == 'patterns':
            continue
        why = None
        if ' :: ' not in label:
            skipped.append((label, 'the label is not `<file> :: <function>`'))
            continue
        file, name = [x.strip() for x in label.split(' :: ', 1)]
        file = file.replace('\\', '/')
        miss = [k for k in REQUIRED if not f.get(k)]
        origin = ORIGINS.get(re.sub(r'\s+', ' ', f.get('origin', '')).strip().upper().split(' |')[0]) if f.get('origin') else None
        cit = f.get('citation', 'n/a').strip().lower().split(' ')[0] or 'n/a'
        system = f.get('system', '').strip().lower()
        ok, to = None, ''
        if f.get('class-ok'):
            m = re.match(r'^(yes|no)\b\s*(.*)$', f['class-ok'].strip(), re.I)
            if m:
                ok = m.group(1).lower()
                to = m.group(2).strip().upper()
        if miss:
            why = 'missing field%s: %s' % ('s' if len(miss) > 1 else '', ', '.join(miss))
        elif origin is None:
            why = 'origin: %r is not LOOK / HABIT / OWN-DESIGN / unknown' % f['origin']
        elif cit not in CITATIONS:
            why = 'citation: %r is not yes / no / none / n/a' % cit
        elif not SYSTEM_RX.match(system):
            why = 'system: %r is not a render100_* page name, ours-only or unknown' % f['system']
        elif ok is None:
            why = 'class-ok: %r is not `yes` or `no <CLASS>`' % f['class-ok']
        elif ok == 'no':
            import qoursclass
            full = {SHORT[c]: c for c in SHORT}
            to = full.get(to, to)
            if to not in qoursclass.CLASSES:
                why = 'class-ok: `no` must name the class it should be (%s)' % ', '.join(qoursclass.CLASSES)
        if why is None and known is not None:
            key = known(file, name)
            if key is None:
                why = 'no function of that file and name in the store'
            else:
                file, name = key
        if why is not None and PLANT != 'no_skip':
            skipped.append((label, why))
            continue
        blocks.append({'file': file, 'name': name, 'decides': f.get('decides', ''), 'kind': f.get('kind', ''), 'origin': origin or 'unknown', 'citation': cit,
                       'system': system, 'follows': f.get('follows', ''), 'class_ok': ok or '', 'class_to': to if ok == 'no' else '',
                       'missing': f.get('missing', ''), 'confidence': (f.get('confidence', '') or '').lower().split(' ')[0]})
    return blocks, skipped


def store_answers(root, text, batch='', model='', known=None):
    """-> {'stored': n, 'skipped': [(label, why)]}. Insert only: an earlier reading of the same function is kept and shown below the newest."""
    blocks, skipped = parse_answers(text, known)
    rc = open_read(root, create=True)
    try:
        now = time.strftime('%Y-%m-%d %H:%M:%S')
        with rc:
            for b in blocks:
                if PLANT == 'overwrite':
                    rc.execute('DELETE FROM reading WHERE file = ? AND name = ?', (b['file'], b['name']))
                rc.execute('INSERT INTO reading(file, name, decides, kind, origin, citation, system, follows, class_ok, class_to, missing, confidence, batch, model, when_)'
                           ' VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)',
                           (b['file'], b['name'], b['decides'], b['kind'], b['origin'], b['citation'], b['system'], b['follows'], b['class_ok'], b['class_to'],
                            b['missing'], b['confidence'], batch, model, now))
    finally:
        rc.close()
    return {'stored': len(blocks), 'skipped': skipped}


def known_in(con):
    """(file, name) -> the store's exact key: the exact name, else a name whose last part matches when that is one function of the file"""
    names = collections.defaultdict(list)
    for r in con.execute('SELECT file, name FROM fn'):
        names[r['file']].append(r['name'])

    def known(file, name):
        have = names.get(file, [])
        if name in have:
            return file, name
        hit = [n for n in have if re.sub(r'\(.*$', '', n) == re.sub(r'\(.*$', '', name) or tail_of(n) == tail_of(name)]
        return (file, hit[0]) if len(hit) == 1 else None
    return known


def main_store(argv, root=ROOT):
    ap = argparse.ArgumentParser(prog='q read store-ours')
    ap.add_argument('answers')
    ap.add_argument('--batch', default='')
    ap.add_argument('--model', default='')
    ap.add_argument('--root', default=root)
    a = ap.parse_args(argv)
    import qoursdb
    with open(a.answers, encoding='utf-8', errors='replace') as fh:
        text = fh.read()
    import qoursguard
    with qoursdb.opened(a.root) as (con, _info):
        blocks, _sk = parse_answers(text, known_in(con))
        refused, lines = qoursguard.check(blocks)       # S111 OURSGUARD: a templated batch is refused before anything is written
        for ln in lines:
            print(ln)
        if refused:
            return 1
        r = store_answers(a.root, text, a.batch, a.model, known_in(con))
    print('blocks stored %d, skipped %d [L: a stored reading is a model\'s, never a fact]' % (r['stored'], len(r['skipped'])))
    for lb, why in r['skipped']:
        print('  SKIPPED "%s": %s' % (lb, why))
    return 0


# ---------------------------------------------------------------------------------------------------------------- rank (qoursreach) into the store

def reach_rows(root):
    import qoursreach
    try:
        return qoursreach.build(root).rank_rows()
    except qoursreach.AnchorError as e:
        raise SheetError('rank: %s' % e)


def fill_rank(con, root, ranker=None):
    """fn.family / fn.rank from lane R's reach (keyed on the file stamps + the rank code and weights); -> {'filled', 'unmatched'}. A function R does not
    know is family 'unmatched', rank 10: printed, counted, never dropped."""
    import hashlib
    import qcodestamp
    h = hashlib.sha1(repr(sorted((r['rel'], r['stamp']) for r in con.execute('SELECT rel, stamp FROM files'))).encode()).hexdigest()[:12]
    stamp = '%s|%s' % (qcodestamp.stamp('qoursreach.py', 'ours_rank.toml', 'qourssheet.py'), h)
    have = con.execute("SELECT value FROM meta WHERE key = 'rank_stamp'").fetchone()
    todo = con.execute('SELECT COUNT(*) FROM fn WHERE rank IS NULL').fetchone()[0]
    if ranker is None and have and have[0] == stamp and not todo:
        return {'filled': 0, 'unmatched': con.execute("SELECT COUNT(*) FROM fn WHERE family = 'unmatched'").fetchone()[0]}
    rows = (ranker or reach_rows)(root)
    by_start, by_name = {}, {}
    for r in rows:
        k = (r['file'], r['line'])
        fam = ','.join(r['family'])
        if k not in by_start or r['rank'] < by_start[k][1]:
            by_start[k] = (fam, r['rank'])
        k2 = (r['file'], re.sub(r'\(.*$', '', r['function']))
        if k2 not in by_name or r['rank'] < by_name[k2][1]:
            by_name[k2] = (fam, r['rank'])
    upd, miss = [], 0
    for r in con.execute('SELECT file, name, start FROM fn'):
        got = by_start.get((r['file'], r['start'])) or by_name.get((r['file'], re.sub(r'\(.*$', '', r['name'])))
        if got is None:
            got = ('unmatched', 10)
            miss += 1
        upd.append((got[0], got[1], r['file'], r['name']))
    with con:
        con.executemany('UPDATE fn SET family = ?, rank = ? WHERE file = ? AND name = ?', upd)
        con.execute("INSERT OR REPLACE INTO meta VALUES('rank_stamp', ?)", (stamp,))
    return {'filled': len(upd), 'unmatched': miss}


# ---------------------------------------------------------------------------------------------------------------- the queue

def rank_range(rank, rank_max):
    """--rank N = rank N only; --rank-max M = ranks up to M; both = N..M; neither = None (every rank)"""
    if rank is None and rank_max is None:
        return None, None
    return (rank if rank is not None else 0), (rank_max if rank_max is not None else rank)


def queue_rows(con, readings, verdicts, cls=None, family=None, kind=None, rank=None, rank_max=None):
    """-> (rows, info). One row per decision site, in queue order; info counts what the file-class filter cut."""
    import qoursclass
    want_cls = None
    if cls:
        c = cls.upper()
        want_cls = {k for k in CLASS_ORDER if k == c or SHORT[k] == c}
        if not want_cls:
            raise SheetError('--class %s: one of %s' % (cls, ', '.join(SHORT.values())))
    sites_by = collections.defaultdict(list)
    for r in con.execute('SELECT * FROM site ORDER BY file, name, line, kind'):
        sites_by[(r['file'], r['name'])].append(dict(r))
    fns = [dict(r) for r in con.execute("SELECT * FROM fn WHERE class IN ('DECIDES-NOSOURCE', 'DECIDES-CITED', 'DECIDES-DATA', 'MIRRORS')")]
    cut_tool = 0
    cut_read = collections.Counter()          # S111 OURSCLASSFIX: functions whose newest stored reading says class-ok no <not a DECIDES-*>, by that class
    rank_lo, rank_hi = rank_range(rank, rank_max)
    groups = []
    for f in fns:
        key = (f['file'], f['name'])
        ss = [s for s in sites_by.get(key, []) if s['kind'] in qoursclass.SIGNALS or s['kind'] == 'pred']
        if f['class'] == 'MIRRORS':
            ss = [s for s in ss if s['kind'] != 'pred' and not json.loads(s['cites'] or '[]')]
        if not ss:
            continue
        rank = f['rank'] if f['rank'] is not None else 10
        if rank_lo is not None and not rank_lo <= rank <= rank_hi:
            continue
        if rank >= 10 and tool_file(f['file']):
            cut_tool += 1
            continue
        fam = f['family'] or '?'
        if want_cls and f['class'] not in want_cls:
            continue
        if family and family.lower() not in [x.lower() for x in fam.split(',')]:
            continue
        rd = readings.get(key)
        if qoursclass.dropped_by_reading(rd) and PLANT != 'keep_read_no':
            cut_read[rd['class_to']] += 1
            continue
        order = CLASS_ORDER[f['class']]
        if PLANT == 'flip_order' and order < 2:
            order = 1 - order
        groups.append(((rank, order, -len(ss), f['file'], f['start']), f, ss, rd, fam, rank))
    groups.sort(key=lambda g: g[0])
    rows = []
    for _k, f, ss, rd, fam, rank in groups:
        for s in ss:
            if kind and s['kind'] != kind:
                continue
            v = verdicts.get((f['file'], f['name'], s['text']))
            rows.append({'rank': rank, 'family': fam, 'class': SHORT[f['class']], 'kind': s['kind'], 'file': f['file'], 'line': s['line'],
                         'function': f['name'], 'text': s['text'], 'cites': json.loads(s['cites'] or '[]'), 'sites': len(ss),
                         'follows': (rd or {}).get('follows', ''), 'reading_model': (rd or {}).get('model', ''), 'verdict': (v or {}).get('verdict', ''),
                         'bridge': ''})
    return rows, {'cut_tool': cut_tool, 'cut_read': dict(cut_read)}


def add_bridge(rows, bridge=None):
    """the bridge cell of each row (lane B); a bridge that cannot run says so in the cell, never an empty answer"""
    if not rows:
        return
    try:
        if bridge is None:
            import qoursbridge
            bridge = qoursbridge.Bridge()
        sites = [{'file': r['file'], 'function': tail_of(r['function']), 'line': r['line'], 'kind': r['kind'], 'text': r['text']} for r in rows]
        out = bridge.run_sites(sites)
        for r, s in zip(rows, out):
            r['bridge'] = s['bridge']['line']
    except Exception as e:  # a bridge verb's failure is the cell's text
        for r in rows:
            r['bridge'] = 'UNAVAILABLE (bridge: %s)' % str(e)[:80]


def print_queue(rows, info, limit, ref, root):
    shown = rows if limit is None else rows[:limit]
    print('q ours queue: %d decision sites in %d functions%s' % (len(rows), len({(r['file'], r['function']) for r in rows}), (' at ' + ref) if ref else ''))
    print('  rank family       class     kind    site  | function | text | cites | bridge | follows [L] | verdict')
    for r in shown:
        print('  %2d  %-12s %-9s %-7s %s:%d | %s | %s | %s | %s | %s | %s' % (
            r['rank'], r['family'][:12], r['class'], r['kind'], r['file'], r['line'], r['function'], _clip(r['text'], 110),
            ','.join(r['cites'][:2]) or '-', _clip(r['bridge'], 120) if r['bridge'] else '(--bridge)',
            ('[L] ' + _clip(r['follows'], 70)) if r['follows'] else '-', r['verdict'] or '-'))
    if limit is not None and len(rows) > limit:
        print('  ... %d more rows (--limit N or --all); the rest by rank: %s' % (len(rows) - limit, _rank_counts(rows[limit:])))
    print('  (rank 10 = no draw family reaches it: printed, never dropped%s)' % (
        '; %d rank-10 functions in test / viewer / player files cut' % info['cut_tool'] if info.get('cut_tool') else ''))
    if info.get('cut_read'):
        print('  (%d functions left the queue: their newest stored reading says class-ok no -> %s; `q ours class NAME` shows the reading, a newer reading of `yes` / `no DECIDES-*` brings one back)' % (
            sum(info['cut_read'].values()), ', '.join('%s x%d' % kv for kv in sorted(info['cut_read'].items(), key=lambda kv: (-kv[1], kv[0])))))


def _rank_counts(rows):
    c = collections.Counter(r['rank'] for r in rows)
    return ' '.join('rank %d: %d' % (k, c[k]) for k in sorted(c))


def open_store(a, root):
    """the opened store of the checkout / ref with fn.family and fn.rank filled; a context manager yielding (con, info)"""
    import contextlib
    import qoursdb

    @contextlib.contextmanager
    def cm():
        with qoursdb.opened(a.root or root, getattr(a, 'ref', None), getattr(a, 'rebuild', False)) as (con, info):
            fill_rank(con, info['root'], getattr(a, 'ranker', None))
            yield con, info
    return cm()


QUEUE_SCOPE = ('The diff queue of OUR renderer: one row per decision site of our own code (a review work list). It is not the game\'s render-thread command '
               'queue: for that, `q rcmd` (opcode handlers and appenders, plus the thread loop\'s direct callees marked thread-direct).')


def main_queue(argv, root=ROOT, ranker=None, bridge=None, out=None):
    ap = argparse.ArgumentParser(prog='q ours queue', description=QUEUE_SCOPE)
    ap.add_argument('--class', dest='cls')
    ap.add_argument('--family')
    ap.add_argument('--kind')
    ap.add_argument('--limit', type=int, default=40)
    ap.add_argument('--all', action='store_true')
    ap.add_argument('--bridge', action='store_true', help='the bridge cell (lane B) of each printed row: runs the diff verbs once')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--ref')
    ap.add_argument('--root', default=None)
    ap.add_argument('--rebuild', action='store_true')
    a = ap.parse_args(argv)
    a.ranker = ranker
    try:
        with open_store(a, root) as (con, info):
            rc = open_read(info['root'] if not a.ref else (a.root or root))
            try:
                rows, qi = queue_rows(con, latest_readings(rc), latest_verdicts(rc), a.cls, a.family, a.kind)
            finally:
                if rc is not None:
                    rc.close()
    except SheetError as e:
        print('q ours queue: %s' % e, file=sys.stderr)
        return 2
    limit = None if a.all else a.limit
    if a.bridge:
        add_bridge(rows if limit is None else rows[:limit], bridge)
    if a.json:
        print(json.dumps(rows if limit is None else rows[:limit], indent=1))
    else:
        print_queue(rows, qi, limit, a.ref, root)
    return 0


# ---------------------------------------------------------------------------------------------------------------- the sheet

class Ctx:
    """per-run lookups of one store: callers by name tail, callees per function, the source lines of a file"""

    def __init__(self, con, root):
        self.con, self.root = con, root
        self.callers = collections.defaultdict(set)
        self.callees = collections.defaultdict(set)
        for r in con.execute('SELECT file, name, callee FROM edge'):
            self.callers[tail_of(r['callee'])].add((r['file'], r['name']))
            self.callees[(r['file'], r['name'])].add(r['callee'])
        self._lines = {}

    def lines(self, rel):
        if rel not in self._lines:
            try:
                with open(os.path.join(self.root, rel), encoding='utf-8', errors='replace') as fh:
                    self._lines[rel] = fh.read().splitlines()
            except OSError:
                self._lines[rel] = []
        return self._lines[rel]


def comment_above(ctx, f):
    """the first two sentences of the comment block directly above the function (our author's claim)"""
    ls = ctx.lines(f['file'])
    i = f['start'] - 2
    got = []
    while 0 <= i < len(ls):
        t = ls[i].strip()
        if t.startswith('//') or t.startswith('*') or t.startswith('/*') or t.endswith('*/'):
            got.append(re.sub(r'^(?:/\*+|\*+/?|//+/?)\s?', '', t).rstrip('*/ ').strip())
            i -= 1
        else:
            break
    txt = ' '.join(x for x in reversed(got) if x)
    sent = re.split(r'(?<=[.!?])\s+', txt)
    return _clip(' '.join(sent[:2]), 320)


def switches_of(ctx, f):
    body = '\n'.join(ctx.lines(f['file'])[f['start'] - 1:f['end']])
    names = []
    for m in _SWITCH.finditer(body):
        n = m.group(1) or m.group(2)
        kind = 'cvar' if m.group(1) else 'env'
        if (kind, n) not in names:
            names.append((kind, n))
    return names


def _bridge_cells(s, b):
    """the informative bridge cells of one site (a 'no feed row' / 'no cite' cell says nothing)"""
    out = []
    for k in ('feed', 'pairs', 'ostate', 'diff', 'str'):
        v = b.get(k)
        if not v or v == 'no feed row' or v.startswith('no cite within') or v.startswith('no fact at this site'):
            continue
        out.append('%s: %s' % (k, v))
    return ' / '.join(out)


def _site_addr_text(s, cells):
    """the text of one site the sheet shows that can hold a game address: cites, roots, the statement, the bridge cells"""
    return ' '.join([' '.join(json.loads(s['cites'] or '[]')), ' '.join(json.loads(s['roots'] or '[]')), s['text'] or '', cells.get(id(s)) or ''])


def sheet_text(ctx, f, sites, reading=None, bridge=None, max_kb=4, pager=qourspages.OFF, via=None):
    """one sheet of one function -> (text, dropped info dict). `sites` = the site dicts of the store (signal kinds + pred first, assume kinds apart).
    pager: a qourspages.Pager (the `pages:` line), None = its stores are missing, qourspages.OFF (default) = no line; via: f -> {callee: [addresses]}."""
    import qoursclass
    sig = [s for s in sites if s['kind'] in qoursclass.SIGNALS or s['kind'] == 'pred']
    if f['class'] == 'MIRRORS':
        sig = [s for s in sig if s['kind'] != 'pred' and not json.loads(s['cites'] or '[]')]
    other = [s for s in sites if s not in sig and s['kind'] != 'pred']
    cells = {}
    if bridge is not None and sig:
        got = bridge.run_sites([{'file': f['file'], 'function': tail_of(f['name']), 'line': s['line'], 'end_line': s['end'], 'kind': s['kind'], 'text': s['text']}
                                for s in sig])
        cells = {id(s): _bridge_cells(s, g['bridge']) for s, g in zip(sig, got)}
    key = (f['file'], f['name'])
    callers = sorted(x for x in ctx.callers.get(tail_of(f['name']), ()) if x != key)
    head = ['SHEET %s :: %s' % (f['file'], f['name']),
            'where: %s:%d-%d (%d lines)   class: %s (%s)' % (f['file'], f['start'], f['end'], f['lines'], f['class'], f['why']),
            'rank: %s   family: %s   callers: %d   callees: %d' % (f['rank'] if f['rank'] is not None else '?', f['family'] or '?', len(callers), len(ctx.callees.get(key, ()))),
            'comment above (our author\'s claim, not a game fact): %s' % (comment_above(ctx, f) or '(none)')]
    if pager is not qourspages.OFF:       # S111 SHEETPAGES: the RENDER100 pages of the addresses this sheet shows (callees' one level down when it has none)
        direct = qourspages.addrs_in('\n'.join(_site_addr_text(s, cells) for s in sig))
        head.append(qourspages.pages_line(pager, direct, via(f) if (via and not direct and pager is not None) else None))
    sw = switches_of(ctx, f)
    tail = []
    if other:
        tail.append('assume rows (q assume kinds, not look signals): ' + '; '.join('L%d %s %s' % (s['line'], s['kind'], _clip(s['text'], 70)) for s in other[:8]) +
                    (' (+%d more)' % (len(other) - 8) if len(other) > 8 else ''))
    tail.append('switches read: ' + (', '.join('%s %s' % kn for kn in sw) if sw else 'none'))
    if reading:
        tail.append('stored reading [L, %s]: decides: %s | origin: %s | follows: %s' % (reading.get('model') or '?', _clip(reading['decides'], 80), reading['origin'],
                                                                                       _clip(reading['follows'], 80)))
    foot = ('FOOTER: derived from our code only. The sheet cannot see: the game\'s code, why a caller calls this, any run or capture, the diff tools beyond the '
            'cells shown. "no diff tool covers this site" = nobody has diffed that site against the game.')
    lines = []
    for s in sig:
        cit = json.loads(s['cites'] or '[]')
        roots = json.loads(s['roots'] or '[]')
        t = '  %5d %-7s %s' % (s['line'], s['kind'], _clip(s['text']))
        if roots:
            t += ' | roots: ' + ', '.join(roots[:3])
        if cit:
            t += ' | cites: ' + ', '.join(cit[:3])
        if cells.get(id(s)):
            t += ' | ' + _clip(cells[id(s)], 260)
        lines.append(t)
    budget = int(max_kb * 1024) - len('\n'.join(head + tail + [foot])) - 120
    kept, used = [], 0
    for t in lines:
        if used + len(t) + 1 > budget and kept:
            break
        if used + len(t) + 1 > budget and not kept:
            break
        kept.append(t)
        used += len(t) + 1
    drop = len(lines) - len(kept)
    info = {'sites': len(lines), 'kept': len(kept), 'dropped': drop}
    out = head + ['decision sites (%d of %d shown):' % (len(kept), len(lines))] + (kept or ['  (none)']) + tail
    if drop and PLANT != 'no_dropnote':
        out.append('DROPPED %d of %d site lines (lines %s of the file) for the %s KB cap: `q ours sheet %s --max-kb %d` shows them' % (
            drop, len(lines), '%d-%d' % (sig[len(kept)]['line'], sig[-1]['line']) if drop else '', ('%g' % max_kb), f['name'], int(max_kb * 4)))
    out.append(foot)
    return '\n'.join(out) + '\n', info


def queue_functions(con, readings, verdicts, cls=None, family=None, unread=False, limit=None, rank=None, rank_max=None):
    """the functions of the queue in queue order (each once) -> [fn row dicts]"""
    rows, _qi = queue_rows(con, readings, verdicts, cls, family, None, rank, rank_max)
    seen, out = set(), []
    fn = {(r['file'], r['name']): dict(r) for r in con.execute('SELECT * FROM fn')}
    for r in rows:
        k = (r['file'], r['function'])
        if k in seen:
            continue
        seen.add(k)
        if unread and k in readings:
            continue
        out.append(fn[k])
        if limit and len(out) >= limit:
            break
    return out


def safe_name(i, f):
    return '%04d_%s__%s.txt' % (i, re.sub(r'[^A-Za-z0-9_]+', '_', os.path.basename(f['file'])), re.sub(r'[^A-Za-z0-9_]+', '_', tail_of(f['name']))[:60])


def write_batches(out_dir, texts):
    """texts = [(filename, text)] in queue order -> the batch list paths (batch_list_NN, absolute sheet paths, split by qbatches)"""
    os.makedirs(out_dir, exist_ok=True)
    rows = []
    for fname, text in texts:
        p = os.path.abspath(os.path.join(out_dir, fname))
        with open(p, 'w', encoding='utf-8', newline='\n') as fh:
            fh.write(text)
        rows.append((p, len(text.encode('utf-8'))))
    return qbatches.write_lists(out_dir, rows, say=False)


PROGRESS_N = 25


class SheetSink:
    """sheets written as they are made: the folder exists at once, each batch_list_NN is written when the next sheet would not fit (qbatches.Splitter) and the last at close"""

    def __init__(self, out_dir):
        self.dir = out_dir
        os.makedirs(out_dir, exist_ok=True)
        qbatches.clear_lists(out_dir)
        self.paths, self.lists = [], []
        self.split = qbatches.Splitter()

    @property
    def n(self):
        return len(self.paths)

    def add(self, fname, text):
        p = os.path.abspath(os.path.join(self.dir, fname))
        with open(p, 'w', encoding='utf-8', newline='\n') as fh:
            fh.write(text)
        self.paths.append(p)
        self._take(self.split.add((p, len(text.encode('utf-8')))))

    def _take(self, batch):
        if batch:
            self.lists.append(qbatches.write_batch(self.dir, len(self.lists) + 1, batch))

    def close(self):
        self._take(self.split.flush())
        return self.lists


def bundle_text(con, readings, family):
    """the stored readings of one family as one text bundle (what system-writer reads) -> (text, n readings)"""
    fam = family.lower()
    fns = [dict(r) for r in con.execute('SELECT * FROM fn ORDER BY rank, file, start')]
    mine = [f for f in fns if fam in [x.lower() for x in (f['family'] or '').split(',')]]
    have = [f for f in mine if (f['file'], f['name']) in readings]
    out = ['BUNDLE of OUR renderer functions, family %s: %d functions reach it, %d have a stored reading [L: a model\'s reading of our code, never a fact].' % (
        family, len(mine), len(have)),
        'Store the writer\'s answer with `q read store-system` under the system name ours_%s.' % re.sub(r'[^a-z0-9_]+', '_', fam), '']
    for f in have:
        r = readings[(f['file'], f['name'])]
        out.append('== %s :: %s   class %s   rank %s   family %s' % (f['file'], f['name'], f['class'], f['rank'], f['family']))
        for k in ('decides', 'kind', 'origin', 'citation', 'system', 'follows', 'class_ok', 'class_to', 'missing', 'confidence'):
            if r.get(k):
                out.append('   %s: %s' % (k, r[k]))
        out.append('   [reader: %s, batch %s, %s]' % (r.get('model') or '?', r.get('batch') or '?', r.get('when_') or '?'))
    if not have:
        out.append('(no stored readings of this family yet: run the labelling on `q ours sheet --queue --family %s --out DIR`)' % family)
    return '\n'.join(out) + '\n', len(have)


def _via_callees(con, ctx, sites_by):
    """f -> {callee name: [game addresses its own sites cite]}: the callees of f that are functions of ours (same file first), one level down"""
    byname = collections.defaultdict(list)
    for r in con.execute('SELECT file, name FROM fn'):
        byname[tail_of(r['name'])].append((r['file'], r['name']))

    def via(f):
        out = {}
        for c in ctx.callees.get((f['file'], f['name']), ()):
            t = tail_of(c)
            cand = [k for k in byname.get(t, ()) if k != (f['file'], f['name'])]
            cand = [k for k in cand if k[0] == f['file']] or cand
            addrs = []
            for k in cand[:4]:
                for s in sites_by.get(k, ()):
                    addrs.extend(qourspages.addrs_in(' '.join(json.loads(s['cites'] or '[]')) + ' ' + (s['text'] or '')))
            if addrs:
                out[t] = list(dict.fromkeys(addrs))
        return out
    return via


def main_sheet(argv, root=ROOT, ranker=None, bridge=None, pager=qourspages.OFF):
    ap = argparse.ArgumentParser(prog='q ours sheet')
    ap.add_argument('name', nargs='?')
    ap.add_argument('--queue', action='store_true')
    ap.add_argument('--bundle')
    ap.add_argument('--out')
    ap.add_argument('--max-kb', type=float, default=4)
    ap.add_argument('--no-bridge', action='store_true')
    ap.add_argument('--class', dest='cls')
    ap.add_argument('--family')
    ap.add_argument('--unread', action='store_true')
    ap.add_argument('--rank', type=int, help='--queue: only functions of this rank (with --rank-max: from this rank)')
    ap.add_argument('--rank-max', type=int, help='--queue: only functions up to this rank (--rank 1 --rank-max 3 = ranks 1-3)')
    ap.add_argument('--limit', type=int, default=None)
    ap.add_argument('--ref')
    ap.add_argument('--root', default=None)
    ap.add_argument('--rebuild', action='store_true')
    a = ap.parse_args(argv)
    if not (a.name or a.queue or a.bundle):
        ap.error('give NAME|FILE, --queue or --bundle FAMILY')
    a.ranker = ranker
    import qoursclass
    try:
        with open_store(a, root) as (con, info):
            rc = open_read(info['root'] if not a.ref else (a.root or root))
            try:
                readings, verdicts = latest_readings(rc), latest_verdicts(rc)
            finally:
                if rc is not None:
                    rc.close()
            if a.bundle:
                text, n = bundle_text(con, readings, a.bundle)
                sys.stdout.write(text)
                return 0 if n else 1
            if a.queue:
                fns = queue_functions(con, readings, verdicts, a.cls, a.family, a.unread, a.limit, a.rank, a.rank_max)
            else:
                allf = [dict(r) for r in con.execute('SELECT * FROM fn')]
                hit = qoursclass.pick_fns(allf, a.name)
                if not hit:
                    print('q ours sheet: no function of ours named %s' % a.name, file=sys.stderr)
                    return 1
                hit.sort(key=lambda f: (f['file'], f['start']))
                if '/' in a.name or re.search(r'\.\w+$', a.name):       # a file: the functions that decide, not every plumbing helper
                    hit = [f for f in hit if f['class'] in CLASS_ORDER] or hit
                fns = hit if a.limit is None else hit[:a.limit]
            sites_by = collections.defaultdict(list)
            for r in con.execute('SELECT * FROM site ORDER BY file, name, line, kind'):
                sites_by[(r['file'], r['name'])].append(dict(r))
            br = None
            if not a.no_bridge:
                if bridge is None:
                    import qoursbridge
                    bridge = qoursbridge.Bridge()
                br = bridge
            ctx = Ctx(con, info['root'])
            if pager is qourspages.OFF:
                pager = qourspages.Pager.real(PLANT)
            via = _via_callees(con, ctx, sites_by)
            texts, dropped = [], 0
            sink = SheetSink(a.out) if a.out else None             # S111 SHEETFAST: the out folder exists at once, each sheet is written as it is made
            if br is not None and hasattr(br, 'prefetch') and fns:   # the bridge's verbs, once for the whole run
                t0 = time.time()
                br.prefetch(sorted({f['file'] for f in fns}), True)
                if sink:
                    print('q ours sheet: bridge tables ready in %.0f s for %d functions in %d files' % (time.time() - t0, len(fns), len({f['file'] for f in fns})),
                          flush=True)
            t0 = time.time()
            for i, f in enumerate(fns, 1):
                t, inf = sheet_text(ctx, f, sites_by.get((f['file'], f['name'])) or [], readings.get((f['file'], f['name'])), br, a.max_kb, pager, via)
                dropped += 1 if inf['dropped'] else 0
                if sink:
                    sink.add(safe_name(i, f), t)
                    if i % PROGRESS_N == 0:
                        print('q ours sheet: %d / %d sheets (%.0f s)' % (i, len(fns), time.time() - t0), flush=True)
                else:
                    texts.append((safe_name(i, f), t))
    except SheetError as e:
        print('q ours sheet: %s' % e, file=sys.stderr)
        return 2
    if a.out:
        lists = sink.close()
        print('q ours sheet: %d sheets (%d capped, each says what it dropped) -> %s; %d batch list(s) of up to %d: %s' % (
            sink.n, dropped, os.path.abspath(a.out), len(lists), qbatches.PER_BATCH, ' '.join(os.path.abspath(x) for x in lists)))
    else:
        for _n, t in texts[:5 if a.limit is None else None]:
            print(t)
        if a.limit is None and len(texts) > 5:
            print('... %d more sheets (--limit N, or --out DIR for all)' % (len(texts) - 5))
    return 0


# ---------------------------------------------------------------------------------------------------------------- verdict

def main_verdict(argv, root=ROOT):
    ap = argparse.ArgumentParser(prog='q ours verdict')
    ap.add_argument('file')
    ap.add_argument('name')
    ap.add_argument('line', type=int)
    ap.add_argument('--verdict', required=True)
    ap.add_argument('--source', required=True, help='the probe note that settled it')
    ap.add_argument('--root', default=None)
    a = ap.parse_args(argv)
    if a.verdict not in VERDICTS:
        print('q ours verdict: --verdict is one of %s' % ', '.join(VERDICTS), file=sys.stderr)
        return 2
    import qoursdb
    r0 = a.root or root
    with qoursdb.opened(r0) as (con, _info):
        file = a.file.replace('\\', '/')
        known = known_in(con)(file, a.name)
        site = None
        if known:
            site = con.execute('SELECT text FROM site WHERE file = ? AND name = ? AND line = ?', (known[0], known[1], a.line)).fetchone()
        if not known or not site:
            print('q ours verdict: no site at %s :: %s line %d in the store (q ours class %s shows its sites)' % (a.file, a.name, a.line, a.name), file=sys.stderr)
            return 1
        rc = open_read(r0, create=True)
        try:
            with rc:
                rc.execute('INSERT INTO site_verdict(file, name, line, text, verdict, source, when_) VALUES(?,?,?,?,?,?,?)',
                           (known[0], known[1], a.line, site['text'], a.verdict, a.source, time.strftime('%Y-%m-%d %H:%M:%S')))
        finally:
            rc.close()
    print('verdict %s stored for %s :: %s line %d (source: %s)' % (a.verdict, known[0], known[1], a.line, a.source))
    return 0


# ---------------------------------------------------------------------------------------------------------------- dispatch

def run(argv, root=ROOT):
    """q ours class | sheet | queue | verdict"""
    cmd, rest = argv[0], list(argv[1:])
    if cmd == 'class':
        import qoursclass
        if '--root' not in rest and root != ROOT:
            rest += ['--root', root]
        return qoursclass.main(rest)
    if cmd == 'queue':
        return main_queue(rest, root)
    if cmd == 'sheet':
        return main_sheet(rest, root)
    if cmd == 'verdict':
        return main_verdict(rest, root)
    raise SheetError('q ours: class | sheet | queue | verdict')


if __name__ == '__main__':
    try:
        sys.exit(run(sys.argv[1:]))
    except SheetError as e:
        print(e, file=sys.stderr)
        sys.exit(2)
