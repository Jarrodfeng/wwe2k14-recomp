r"""q route (S111 QROUTE; design contract docs\research\s111\SYMROUTE.md): a symptom in plain words -> pages, units, claims and our sites.

    py tools\q\q.py route TEXT... | --words W ... [--json] [--kinds claim,doc,page,unit,ours] [--rebuild]

ONE any-word BM25 search over keyed cards. Every text we hold sits on a key of a join graph we already hold (game address -> unit -> page; our function ->
cited address -> unit): the claim rows and docs sections fact.db indexes, the unit readings, the page prose and our function readings. The hits VOTE for
units (a card gives score / its number of units to each unit: a section citing 40 functions is a hub, not a pointer); the units name the pages
(qclaimview.page_units: the recorded members plus the readings' own `system` field), the claims and our sites. No synonym list, no scene filter, no model.
Every line printed is a LEAD (a ranked text match), never a reading of the game.

Index: out\harness\index\route.s1.db of this checkout (cards + FTS5 porter + the join tables), rebuilt when the signature changes: the stat of the stores
(read.s2.db, ours_read.s1.db, ours.s1.db, units.s1.db), qfact.signature (the claims / docs files) and the stamp of this file.
Plants (env WWE_QROUTE_PLANT, selftest only): no_idf no_split key_shift site_any leak list_sets no_weak.
"""
import argparse
import collections
import json
import os
import re
import sqlite3
import sys
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qfact  # noqa: E402
import qholdout  # noqa: E402
import qpagesize  # noqa: E402
import qpublish  # noqa: E402

PLANT = os.environ.get('WWE_QROUTE_PLANT', '')
VERSION = 1
TOP = 60                    # cards that vote
MAX_WORDS = 48
TOP_UNITS = 8
SITE_UNITS = 3              # the units whose sites are listed
KINDS = ('claim', 'doc', 'page', 'unit', 'ours')
R100 = 'render100_'
TMP_YOUNG_S = 10.0
# the docs sections of fact.db in a FULL build's order (kind in qfact.SOURCES order, file, line), never by chunk id: an incremental update
# (tools\q\qfactincr.py) gives a re-chunked file the next free ids, so `order by id` (the S111 read) put its sections last and the cards' ids and
# tie order depended on the update history (S112 FACTINCR review; qfactincr_selftest checks this order against a full rebuild)
DOC_CHUNKS_SQL = ("select kind, file, heading, line, text from chunks where kind in ('format','system','module') "
                  "order by case kind when 'format' then 0 when 'system' then 1 else 2 end, file, line, id")


class RouteError(Exception):
    pass


def view_key():
    """S111 EXAMDROP: the as-before view of the stores (WWE_READ_EXCLUDE_BATCH: batches left out; WWE_READ_PAGE_MAXID: page rows above this id left out); '' = as stored"""
    b, m = os.environ.get('WWE_READ_EXCLUDE_BATCH', ''), os.environ.get('WWE_READ_PAGE_MAXID', '')
    return '%s|%s' % (b, m) if (b or m) else ''


def index_path():
    ex = view_key()                                            # an as-before view gets its own index file
    return os.path.join(qfact.ROOT, 'out', 'harness', 'index', 'route.s1.db' if not ex else 'route.x%08x.s1.db' % (zlib.crc32(ex.encode()) & 0xffffffff))


# ------------------------------------------------------------------------------------------------------------------ words
RX_TICK = re.compile(r'`[^`]*`')
RX_PATHISH = re.compile(r'[\d_\\/]|\w\.(?:cpp|h|inc|py|md|toml|json|pac|dds|xex|log|zip|dat|txt|csv)\b', re.I)


def words(text, cap=MAX_WORDS):
    """the plain words of a text: lowercase alphabetic tokens of 3+ letters, with backticked spans, paths, addresses and tokens holding a digit or `_` removed
    first (those are leads the other extractors take). Distinct; over `cap`, the `cap` most frequent (ties: first appearance), in order of first appearance.
    Fewer than 3 words: []."""
    seq = []
    for chunk in RX_TICK.sub(' ', text or '').split():
        if RX_PATHISH.search(chunk):
            continue
        seq.extend(w.lower() for w in re.findall(r'[A-Za-z]{3,}', chunk))
    first, cnt = {}, collections.Counter(seq)
    for i, w in enumerate(seq):
        first.setdefault(w, i)
    ws = sorted(first, key=lambda w: first[w])
    if len(ws) > cap:
        keep = set(sorted(ws, key=lambda w: (-cnt[w], first[w]))[:cap])
        ws = [w for w in ws if w in keep]
    return ws if len(ws) >= 3 else []


def _split_names(s):
    s = re.sub(r'([a-z0-9])([A-Z])', r'\1 \2', s)
    return re.sub(r'[_/\\:.\-]+', ' ', s)


def _clip(s, n=110):
    s = re.sub(r'\s+', ' ', s).strip()
    return s if len(s) <= n else s[:n - 3] + '...'


# ------------------------------------------------------------------------------------------------------------------ the index
SQL = """
CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT);
CREATE TABLE card(id INTEGER PRIMARY KEY, kind TEXT, label TEXT, file TEXT, line INTEGER, text TEXT, units TEXT, pages TEXT, ours TEXT, notes TEXT, extra TEXT);
CREATE VIRTUAL TABLE fts USING fts5(text, content='', tokenize='porter unicode61');
CREATE TABLE pgunit(page TEXT, unit INTEGER);
CREATE TABLE stored(page TEXT PRIMARY KEY);
CREATE TABLE usite(unit INTEGER, kind TEXT, place TEXT, detail TEXT);
CREATE TABLE uinfo(unit INTEGER PRIMARY KEY, lo INTEGER, hi INTEGER, purpose TEXT, conf TEXT);
CREATE INDEX pgunit_u ON pgunit(unit);
CREATE INDEX usite_u ON usite(unit);
"""


def _fill(con, cards, page_units, stored, uinfo, usites, sig=''):
    con.executescript(SQL)
    for i, c in enumerate(cards, 1):
        con.execute('INSERT INTO card VALUES (?,?,?,?,?,?,?,?,?,?,?)',
                    (i, c['kind'], c.get('label', ''), c.get('file', ''), c.get('line', 0), c['text'], ' '.join(str(u) for u in c.get('units', ())),
                     '\t'.join(c.get('pages', ())), '\t'.join(c.get('ours', ())), ' '.join(c.get('notes', ())), c.get('extra', '')))
        con.execute('INSERT INTO fts(rowid, text) VALUES (?,?)', (i, c['text']))
    con.executemany('INSERT INTO pgunit VALUES (?,?)', [(p, u) for p, us in page_units.items() for u in sorted(us)])
    con.executemany('INSERT INTO stored VALUES (?)', [(p,) for p in sorted(stored)])
    con.executemany('INSERT INTO usite VALUES (?,?,?,?)', [(u, k, pl, d) for u, rows in sorted(usites.items()) for (k, pl, d) in rows])
    con.executemany('INSERT INTO uinfo VALUES (?,?,?,?,?)',
                    [(u, i.get('lo'), i.get('hi'), i.get('purpose', ''), i.get('conf', '')) for u, i in sorted(uinfo.items())])
    con.execute('INSERT INTO meta VALUES (?,?)', ('signature', sig))
    con.execute('INSERT INTO meta VALUES (?,?)', ('built', time.strftime('%Y-%m-%d %H:%M:%S')))
    con.commit()


def _stores():
    import qnames
    idx = qnames.IDX
    return {n: os.path.join(idx, n) for n in ('read.s2.db', 'ours_read.s1.db', 'ours.s1.db', 'units.s1.db')}


def signature():
    import hashlib
    import qcodestamp
    h = hashlib.sha1((str(VERSION) + qcodestamp.stamp('qroute.py', 'qroutefold.py') + qcodestamp.stamp('qpagesize.py') + view_key()).encode())
    for n, p in sorted(_stores().items()):
        try:
            st = os.stat(p)
            h.update(('%s|%d|%d\n' % (n, st.st_size, st.st_mtime_ns)).encode())
        except OSError:
            h.update(('%s|missing\n' % n).encode())
    h.update(qfact.signature(qfact.source_files()).encode())
    return h.hexdigest()


def _ro(path):
    return sqlite3.connect('file:%s?mode=ro' % path, uri=True)


def _addr_list(text):
    out = []
    for m in re.finditer(r'(?<![0-9A-Za-z])(?:sub_|0x)(8[23][0-9A-Fa-f]{6})(?![0-9A-Za-z])', text or ''):
        a = int(m.group(1), 16)
        if a not in out:
            out.append(a)
    return out


def page_membership(rc, names, lat=None):
    """{page: units} = qclaimview.page_units(rc, page) for every page at once (the recorded members + the readings' own `system` field; page_units reads
    the whole reading table per call, 88 times over is the cost this saves)"""
    import qreadsys
    lat = qreadsys.latest_units(rc) if lat is None else lat
    mem, bel = qreadsys.members(rc), qreadsys.belonging(rc, lat)
    return {sy: set(mem.get(sy, {})) | bel.get(sy, set()) for sy in names}


def collect():
    """the cards and join tables of the real stores -> dict(cards, page_units, stored, uinfo, usites). Missing optional stores give fewer cards, never an error;
    a missing units.s1.db has no keys at all and is an error."""
    import q
    import qclaimview
    import qnames
    import qread
    import qreadsys
    import qunits
    paths = _stores()
    if not os.path.exists(paths['units.s1.db']):
        raise RouteError('units.s1.db is missing: no unit keys (run q units --build)')
    un = qunits.open_units()
    unit_of = qclaimview.unit_index(un)
    uinfo = {}
    for u, lo, hi in un.execute('select unit_id, lo, hi from unit'):
        uinfo[u] = {'lo': lo, 'hi': hi, 'purpose': '', 'conf': ''}
    un.close()
    rows_by_file = {}
    stems = set()
    for r in q.load_claims(raw=True):      # S111 QBLIND: a store builder reads raw (the route index is shared; its signature does not know the switch)
        stems.add(qclaimview._stem(r.get('note')))
    stems = {s for s in stems if len(s) >= 3 and s != '?'}

    def notes_in(text):
        return sorted(set(re.findall(r'[A-Za-z][A-Za-z0-9_]{2,}', text)) & stems)

    stored, page_units, cards = set(), {}, []
    pages_prose, unit_cards = [], []
    rc = qread.open_ro()
    if rc is not None:
        try:
            lat = qreadsys.latest_units(rc)
            pmax = int(os.environ.get('WWE_READ_PAGE_MAXID') or 0)
            for sy, ex in rc.execute('select system, explain from system_read where id in (select max(id) from system_read %s group by system)'
                                     % ('where id <= %d' % pmax if pmax else '')):
                stored.add(sy)
                pages_prose.append((sy, ex or ''))
            page_units.update(page_membership(rc, stored, lat))
            for u, a in lat.items():
                if u in uinfo:
                    uinfo[u]['purpose'] = a['purpose']
                    uinfo[u]['conf'] = a['confidence'] or ''
                txt = ' '.join(x for x in (a['purpose'], a['because'], a['fun']) if x)
                if txt.strip():
                    unit_cards.append({'kind': 'unit', 'label': 'unit %d' % u, 'text': txt, 'units': [u], 'pages': [], 'ours': [], 'notes': notes_in(txt)})
        finally:
            rc.close()
    known = set(uinfo)
    # claim cards: the text of the row's fact.db chunk, keyed by the row's function / address
    usites = collections.defaultdict(list)
    claim_rows = []
    for kind, p in qfact.source_files():
        if kind != 'claim':
            continue
        try:
            with open(p, encoding='utf-8-sig') as f:
                d = json.load(f)
        except (OSError, ValueError):
            continue
        rows = [x for x in (d if isinstance(d, list) else []) if isinstance(x, dict)]
        claim_rows.extend(rows)
        chunks = qfact.claim_chunks(p)
        for r, (heading, line, body) in zip(rows, chunks):
            a = qclaimview.addr_of(r)
            u = unit_of(a) if a is not None else None
            stem = qclaimview._stem(r.get('note'))
            text = '\n'.join(body)
            sy = str(r.get('system') or '')
            ours = str(r.get('ours') or '').strip()
            cards.append({'kind': 'claim', 'label': '%s (%s)' % (heading, stem), 'file': os.path.relpath(p, qfact.ROOT), 'line': line, 'text': text,
                          'units': [u] if u is not None else [], 'pages': [sy] if sy in stored else [],
                          'ours': [ours] if ours else [], 'notes': sorted(set(notes_in(text)) | {stem})})
            if u is not None and ours and u in known:
                usites[u].append(('claim', _clip(ours, 90), 'claim 0x%08X `ours=` (%s)' % (a, stem)))
    # doc cards: the fact.db sections of docs\formats, docs\systems, docs\modules; every address in a section -> its units
    ours_files, cited = {}, set()
    if os.path.exists(paths['ours.s1.db']):
        oc = _ro(paths['ours.s1.db'])
        try:
            for (rel,) in oc.execute('select rel from files'):
                ours_files.setdefault(os.path.basename(rel).lower(), []).append(rel)
            for file, name, cites in oc.execute("select file, name, cites from site where cites is not null and cites != '[]'"):
                try:
                    cl = json.loads(cites)
                except ValueError:
                    continue
                for c in cl:
                    m = re.match(r'0x([0-9A-Fa-f]{8})', str(c))
                    u = unit_of(int(m.group(1), 16)) if m else None
                    if u is not None and u in known and (u, file, name) not in cited:          # one line per function and unit (its first cite)
                        cited.add((u, file, name))
                        usites[u].append(('cite', '%s  %s' % (file.replace('/', '\\'), name), 'cites 0x%s (unit %d)' % (m.group(1).upper(), u)))
        finally:
            oc.close()
    fcon, _info = qfact.connect()
    try:
        for r in fcon.execute(DOC_CHUNKS_SQL):
            text = (r['heading'] or '') + '\n' + (r['text'] or '')
            us = []
            for a in _addr_list(text):
                u = unit_of(a)
                if u is not None and u not in us:
                    us.append(u)
            of = []
            for m in re.finditer(r'(?:src[\\/])?[\w./\\-]*?([\w-]+\.(?:h|cpp|inc))\b', text):
                tail = m.group(1).lower()
                cand = ours_files.get(tail, [])
                full = m.group(0).replace('\\', '/')
                pick = [c for c in cand if c.replace('\\', '/') == full] or (cand if len(cand) == 1 else [])
                for c in pick:
                    c = c.replace('/', '\\')
                    if c not in of:
                        of.append(c)
            cards.append({'kind': 'doc', 'label': '%s:%s %s' % (r['file'], r['line'], _clip(r['heading'] or '', 60)), 'file': r['file'], 'line': r['line'],
                          'text': text, 'units': us, 'pages': [], 'ours': of, 'notes': notes_in(text)})
    finally:
        fcon.close()
    for sy, ex in pages_prose:
        for par in qpagesize.page_cards(ex):          # S111 PAGESIZE: prose only (not the mechanical Corrected / Members blocks), at most CARD_MAX characters a card
            us = [int(x) for x in re.findall(r'\bunit (\d+)', par) if int(x) in known]
            cards.append({'kind': 'page', 'label': 'page %s' % sy, 'file': sy, 'line': 0, 'text': par, 'units': sorted(set(us)), 'pages': [sy], 'ours': [],
                          'notes': notes_in(par)})
    cards.extend(unit_cards)
    import qroutefold                                           # S111 READFOLD: the live [C] claims' words on the unit and page cards, one card per source note
    cards.extend(qroutefold.fold_cards(claim_rows, qclaimview._stem, unit_of, qclaimview.addr_of, qclaimview.live, known, page_units, stored, notes_in))
    # our readings: the newest per function; `follows:` addresses -> units; the reading's `system` when it is a stored page
    if os.path.exists(paths['ours_read.s1.db']):
        rcn = _ro(paths['ours_read.s1.db'])
        try:
            for file, name, decides, system, follows in rcn.execute(
                    'select file, name, decides, system, follows from reading where id in (select max(id) from reading group by file, name) order by id'):
                text = '%s %s %s' % (_split_names(file or ''), _split_names(name or ''), decides or '')
                us = []
                for a in _addr_list(follows or ''):
                    u = unit_of(a)
                    if u is not None and u not in us:
                        us.append(u)
                cards.append({'kind': 'ours', 'label': '%s  %s' % ((file or '').replace('/', '\\'), name), 'file': file or '', 'line': 0, 'text': text,
                              'units': us, 'pages': [system] if system in stored else [], 'ours': [file or ''], 'notes': notes_in(decides or ''),
                              'extra': '%s (system %s)' % (_clip(decides or '', 120), system or '?')})
        finally:
            rcn.close()
    return {'cards': cards, 'page_units': page_units, 'stored': stored, 'uinfo': uinfo, 'usites': dict(usites)}


def _tmps(path):
    import glob
    return glob.glob(glob.escape(path) + '.*.tmp')


def build_index(path=None, sig=None):
    path = path or index_path()
    sig = sig or signature()
    os.makedirs(os.path.dirname(path), exist_ok=True)
    for old in _tmps(path):
        try:
            if time.time() - os.path.getmtime(old) > 120:
                os.remove(old)
        except OSError:
            pass
    tmp = '%s.%d.tmp' % (path, os.getpid())
    if os.path.exists(tmp):
        os.remove(tmp)
    data = collect()
    con = sqlite3.connect(tmp)
    try:
        _fill(con, data['cards'], data['page_units'], data['stored'], data['uinfo'], data['usites'], sig)
    finally:
        con.close()
    try:
        return qpublish.publish(tmp, path)
    finally:
        if os.path.exists(tmp):
            try:
                os.remove(tmp)
            except OSError:
                pass


def ensure_index(rebuild=False):
    """-> the path of the index (rebuilt first when the signature changed). S112 NEWESTOPEN review: the check opens the newest complete copy through
    qpublish.open_ro (a copy another reader renamed or removed in the gap is answered by the next, not by a rebuild), and the caller opens the
    index through open_ro too (Router.cached): the name a check or a publish handed back can be gone by the time it is opened again."""
    path = index_path()
    sig = signature()
    if not rebuild:
        try:
            con = qpublish.open_ro(path)
            if con is not None:
                try:
                    row = con.execute("select value from meta where key = 'signature'").fetchone()
                finally:
                    con.close()
                if row and row[0] == sig:
                    return path
                if any(time.time() - os.path.getmtime(t) < TMP_YOUNG_S for t in _tmps(path)):
                    return path                 # another process is building right now: answer from the old one
        except (sqlite3.Error, OSError):
            pass
    build_index(path, sig)
    return path


# ------------------------------------------------------------------------------------------------------------------ the router
class Router:
    def __init__(self, con):
        self.con = con
        self.n = con.execute('select count(*) from card').fetchone()[0]
        self.pages_of = collections.defaultdict(set)
        for p, u in con.execute('select page, unit from pgunit'):
            self.pages_of[u].add(p)
        self.stored = {p for (p,) in con.execute('select page from stored')}
        self.uinfo = {u: {'lo': lo, 'hi': hi, 'purpose': pu, 'conf': cf} for u, lo, hi, pu, cf in con.execute('select unit, lo, hi, purpose, conf from uinfo')}

    @classmethod
    def cached(cls, rebuild=False):
        """the Router of the stamped index (built on first use), or None when the stores cannot give one: never an error"""
        try:
            con = qpublish.open_ro(ensure_index(rebuild))      # S112 NEWESTOPEN review: the newest complete copy, opened after the check
            return cls(con) if con is not None else None
        except Exception:
            return None

    @classmethod
    def from_cards(cls, cards, page_units, ours_of_unit=None, unit_info=None, stored=None):
        """an in-memory router (selftest, held-out check). cards: dicts (kind, text, units, pages, ours, notes, label); page_units {page: units};
        ours_of_unit {unit: [(kind, place, detail)]}; stored: the pages that have a stored explanation (default: every page of page_units)"""
        con = sqlite3.connect(':memory:')
        _fill(con, cards, page_units, set(page_units) if stored is None else set(stored), unit_info or {}, ours_of_unit or {})
        return cls(con)

    def card(self, i):
        r = self.con.execute('select id, kind, label, file, line, text, units, pages, ours, notes, extra from card where id=?', (i,)).fetchone()
        return {'id': r[0], 'kind': r[1], 'label': r[2], 'file': r[3], 'line': r[4], 'text': r[5], 'units': [int(x) for x in r[6].split()],
                'pages': [x for x in r[7].split('\t') if x], 'ours': [x for x in r[8].split('\t') if x], 'notes': r[9].split(), 'extra': r[10]}

    def route(self, ws, exclude_note=None, kinds=None, top=TOP):
        """-> dict: words (those searched), dropped, got [(card, score)], units [(unit, score)] best first, uwords, pages_r100 / pages_other
        [(page, score, units, words)], page_of_top, weak"""
        con = self.con
        ids_of, kept, dropped = {}, [], []
        for w in ws:
            ids = {r[0] for r in con.execute('select rowid from fts where fts match ?', ('"%s"' % w,))}
            if not ids:
                continue
            if len(ids) * 4 > self.n:               # more than a quarter of the cards: its weight is about 0 (the one stop rule)
                dropped.append(w)
                continue
            ids_of[w] = ids
            kept.append(w)
        res = {'words': kept, 'dropped': dropped, 'got': [], 'units': [], 'uwords': {}, 'pages_r100': [], 'pages_other': [], 'page_of_top': [], 'weak': False}
        if not kept:
            return res
        sql = 'select rowid, -bm25(fts) from fts where fts match ?'
        args = ['" OR "'.join(kept).join(('"', '"'))]
        if kinds:
            sql += ' and rowid in (select id from card where kind in (%s))' % ','.join('?' * len(kinds))
            args += list(kinds)
        if PLANT == 'no_idf':
            rows = con.execute(sql, args).fetchall()
            rows = sorted(((i, float(sum(1 for w in kept if i in ids_of[w]))) for i, _s in rows), key=lambda r: (-r[1], r[0]))[:top * 4]
        else:
            rows = con.execute(sql + ' order by bm25(fts), rowid limit ?', args + [top * 4]).fetchall()
        got = []
        for i, s in rows:
            c = self.card(i)
            if exclude_note and exclude_note in c['notes'] and PLANT != 'leak':
                continue
            if qholdout.any_note(c['notes']):               # the exam's holdout (WWE_QROUTE_EXCLUDE): the same drop for a whole set of notes
                continue
            got.append((c, s))
            if len(got) >= top:
                break
        uscore, pdirect = collections.Counter(), collections.Counter()
        ucards = collections.defaultdict(list)
        pcards = collections.defaultdict(list)
        for c, s in got:
            us, ps = c['units'], c['pages']
            for u in us:
                uscore[u] += s if PLANT == 'no_split' else s / len(us)
                ucards[u].append(c['id'])
            for p in ps:
                pdirect[p] += s / len(ps)
                pcards[p].append(c['id'])
        units = sorted(uscore.items(), key=lambda kv: (-round(kv[1], 9), kv[0]))
        uwords = {u: [w for w in kept if any(i in ids_of[w] for i in ucards[u])] for u, _s in units}
        per = collections.defaultdict(list)
        pu = collections.defaultdict(list)
        for u, s in units:
            for p in self.pages_of.get(u + 1 if PLANT == 'key_shift' else u, ()):
                if PLANT == 'list_sets' or p in self.stored:
                    per[p].append(s)
                    pu[p].append(u)
        pscore = {}
        for p in set(per) | set(pdirect):
            pscore[p] = sum(sorted(per.get(p, []), reverse=True)[:3]) + pdirect.get(p, 0.0)
        pw = {}
        for p in pscore:
            ws_ = set()
            for u in pu.get(p, [])[:3]:
                ws_.update(uwords[u])
            for i in pcards.get(p, []):
                ws_.update(w for w in kept if i in ids_of[w])
            pw[p] = [w for w in kept if w in ws_]
        order = sorted(pscore, key=lambda p: (-round(pscore[p], 9), p))
        rows_p = [(p, pscore[p], len(pu.get(p, [])), pw[p]) for p in order]
        res['pages_r100'] = [r for r in rows_p if r[0].startswith(R100)][:3]
        res['pages_other'] = [r for r in rows_p if not r[0].startswith(R100)][:3]
        res['got'], res['units'], res['uwords'] = got, units, uwords
        if units:
            tu = units[0][0]
            res['page_of_top'] = sorted(p for p in self.pages_of.get(tu + 1 if PLANT == 'key_shift' else tu, ()) if PLANT == 'list_sets' or p in self.stored)
            res['weak'] = len(uwords[tu]) == 1 and PLANT != 'no_weak'
        return res

    def head_functions(self, ws, n):
        """the first function (`sub_XXXXXXXX`) of each of the n best units; [] when n <= 0 or nothing routes"""
        if n <= 0:
            return []
        out = []
        for u, _s in self.route(ws)['units']:
            lo = self.uinfo.get(u, {}).get('lo')
            if lo is not None:
                out.append('sub_%08X' % lo)
            if len(out) >= n:
                break
        return out

    def sites(self, res):
        """-> [(kind, place, detail)] our sites for the top units (cites / claim ours=), the files a top card names, our readings among the top cards"""
        con = self.con
        out = []
        if PLANT == 'site_any':
            us = [u for (u,) in con.execute('select distinct unit from usite order by unit')]
        else:
            us = [u for u, _s in res['units'][:SITE_UNITS]]
        for u in us:
            n = 0
            for kind, place, detail in con.execute('select kind, place, detail from usite where unit=? order by kind, place', (u,)):
                if n >= 4:
                    break
                out.append((kind, place, '%s (unit %d)' % (detail, u) if '(unit' not in detail else detail))
                n += 1
        for c, _s in res['got'][:12]:
            if c['kind'] == 'doc':
                for f in c['ours'][:3]:
                    out.append(('doc', f, 'named by %s (a top card)' % c['label']))
            elif c['kind'] == 'ours':
                out.append(('ours', c['label'], 'our reading: %s' % c['extra']))
        seen, uniq = set(), []
        for t in out:
            if t not in seen:
                seen.add(t)
                uniq.append(t)
        return uniq

    def lines(self, res, claim_lines=None, claim_counts=None):
        w, dr = res['words'], res['dropped']
        ncards = len(res['got'])
        out = ['route: %d words%s; %d cards -> %d units   (every line is a LEAD: a ranked text match, not a reading of the game)' % (
            len(w), ' (dropped as everywhere: %s)' % ', '.join(dr) if dr else '', ncards, len(res['units']))]
        if not res['units']:
            out.append('no card matched: nothing routes')
            return out

        def pg(rows):
            return ' | '.join('%s (%d units; words: %s)' % (p, nu, ', '.join(pw[:3]) or '-') for p, _s, nu, pw in rows) or 'none'
        out.append('pages (render100): ' + pg(res['pages_r100']))
        out.append('pages (other):     ' + pg(res['pages_other']))
        out.append('units:')
        for u, s in res['units'][:TOP_UNITS]:
            inf = self.uinfo.get(u, {})
            pgs = sorted(p for p in self.pages_of.get(u, ()) if p in self.stored)
            cl = (claim_counts or {}).get(u)
            rng = '   0x%08X..0x%08X' % (inf['lo'], inf['hi']) if inf.get('lo') is not None else ''
            out.append('  %-6d score %.1f  words: %s   pages: %s%s%s' % (u, s, ', '.join(res['uwords'][u]), ', '.join(pgs[:3]) or '-',
                                                                      '   claims: %s' % cl if cl else '', rng))
            if inf.get('purpose'):
                out.append('        purpose: %s [%s]' % (_clip(inf['purpose'], 160), inf.get('conf') or '?'))
        out.append('cards (%d):' % min(12, ncards))
        for c, s in res['got'][:12]:
            best, bs = '', -1
            for ln in c['text'].splitlines():
                low = ln.lower()
                k = sum(1 for x in w if x[:5] in low)
                if k > bs:
                    best, bs = ln, k
            out.append('  %6.1f %-5s %s  | %s' % (s, c['kind'], _clip(c['label'], 70), _clip(best)))
        if claim_lines:
            out.extend(claim_lines)
        out.append('our sites:')
        sites = self.sites(res)
        for k, place, detail in sites[:16]:
            out.append('  %-60s %s' % (place, detail))
        if not sites:
            out.append('  none (no top unit is cited by a function of ours, no claim names an ours= file)')
        if res['weak']:
            out.append('WEAK: the top unit is supported by 1 query word')
        return out


# ------------------------------------------------------------------------------------------------------------------ the verb
def claims_for(res, router):
    """-> (counts {unit: 'N (C a L b)'}, block lines) of the lodged claims in the top units, via qclaimview; ([], []) when the maps cannot be read"""
    try:
        import qclaimview
        rows = qclaimview.all_rows()
        unit_of = qclaimview.unit_index()
    except Exception:
        return {}, []
    tops = [u for u, _s in res['units'][:TOP_UNITS]]
    counts = {}
    for u in tops:
        rs = qclaimview.rows_in_units(rows, [u], unit_of)
        if rs:
            m = collections.Counter(str(r.get('mark') or '?') for r in rs)
            counts[u] = '%d (%s)' % (len(rs), ' '.join('%s %d' % kv for kv in sorted(m.items())))
    block = qclaimview.block(qclaimview.rows_in_units(rows, tops, unit_of), 'claims in the top units', 'py tools\\q\\q.py route --words ' + ' '.join(res['words']),
                             cap=12)
    return counts, block


def main(argv):
    ap = argparse.ArgumentParser(prog='q route', description='a symptom in plain words -> pages, units, claims, our sites (leads)')
    ap.add_argument('text', nargs='*', help='the symptom text')
    ap.add_argument('--words', nargs='+', help='the words as they are (what q brief passes)')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--kinds', help='card kinds to search: %s (default all)' % ','.join(KINDS))
    ap.add_argument('--rebuild', action='store_true', help='rebuild the index first')
    a = ap.parse_args(argv)
    if a.words:
        ws = []
        for x in a.words:
            for t in re.findall(r'[A-Za-z]{3,}', x.lower()):
                if t not in ws:
                    ws.append(t)
    else:
        ws = words(' '.join(a.text))
    if len(ws) < 3:
        print('route: fewer than 3 plain words: no route')
        return 0
    kinds = [k for k in (a.kinds or '').split(',') if k] or None
    if kinds and any(k not in KINDS for k in kinds):
        raise RouteError('--kinds: one of %s' % ','.join(KINDS))
    r = Router.cached(a.rebuild)
    if r is None:
        raise RouteError('no route index: a store is missing (units.s1.db, read.s2.db ...); run with --rebuild to see why')
    res = r.route(ws, kinds=kinds)
    if a.json:
        print(json.dumps({'words': res['words'], 'dropped': res['dropped'], 'units': [[u, round(s, 3), res['uwords'][u]] for u, s in res['units'][:TOP_UNITS]],
                          'pages_r100': [[p, round(s, 3), n, w] for p, s, n, w in res['pages_r100']],
                          'pages_other': [[p, round(s, 3), n, w] for p, s, n, w in res['pages_other']],
                          'cards': [[c['kind'], c['label'], round(s, 3)] for c, s in res['got'][:12]], 'sites': r.sites(res), 'weak': res['weak']}, indent=1))
        return 0
    counts, block = claims_for(res, r)
    print('\n'.join(r.lines(res, block, counts)))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
