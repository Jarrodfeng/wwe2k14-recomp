"""q fact: one search over the project's knowledge library (Session 98, "lodge what you learn").

    py tools\\q\\q.py fact WORDS... [--json] [--limit N] [--kind format|system|module|db|session] [--rebuild]

Searches, in one ranked list:
  docs\\formats\\*.md      file formats / tables / record kinds        (weight 1.0)
  docs\\systems\\*.md      system pages                                 (weight 1.0)
  docs\\modules\\*.md      module summaries                             (weight 0.85)
  db\\*.json              function db: name, summary, evidence         (weight 0.7)
  db\\claims\\*.json       the probe notes' lodged claims (S111 LODGE): one section per row: address, mark, claim, evidence, note (weight 0.7)
  SESSION*_SUMMARY.md    session running logs                         (weight 0.35, lowest rank)
Each hit: file + heading + line, the matching lines of that section (short), and every guest address in the section
expanded to its db name / confidence / file.

WORDS: all must match (a section that has every word); when nothing matches, any word (marked "partial").
Words of 4+ letters match as prefixes (particle -> particles); short ones also match a trailing s (cap -> caps);
an address (0x8230C688, sub_8230C688, 8230C688) matches every spelling of it; a_b matches the phrase "a b".

The index is our own text only (docs and db, no game data): out\\harness\\index\\fact.db, rebuilt automatically
when any source file changes (size / mtime), ~1-2 s; a query on a fresh index takes well under 1 s.
`documented_in(addr)` (used by `q fn` / `q db`) lists the format / system / module sections that name an address.
"""
import argparse
import glob
import hashlib
import json
import os
import re
import sqlite3
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qpublish  # noqa: E402  (S110 QREBUILD: publish beside a held fact.db; read the newest complete copy)
import qholdout  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
INDEX = os.path.join(ROOT, 'out', 'harness', 'index', 'fact.db')
VERSION = 12   # S112 FACTINCR: the sources table + codekey meta (the incremental update, tools/q/qfactincr.py); S111 LODGE: kind 'claim' (db/claims/*.json); S112: kinds 'field' (db/fields/*.json), 'read' (read.s2.db), 'drop' (drops.s1.json, tools/q/qdrops.py), 'diff' (gamediff.s1.json, tools/q/qlookdiff.py), 'gate' (gates.s1.json, tools/q/qgates.py), 'branch' (branches.s1.json, tools/q/qbranches.py), 'create' (creates.s1.json, tools/q/qcreatescale.py) and 'clock' (clocks.s1.json, tools/q/qclocks.py)


def use_root(root):
    """S108 FD: answer for another checkout (q find --root: a fixture tree); its own index under <root>/out/harness/index/fact.db"""
    global ROOT, INDEX
    ROOT = os.path.abspath(root)
    INDEX = os.path.join(ROOT, 'out', 'harness', 'index', 'fact.db')
    import qdrops
    qdrops.use_root(root)

# kind, glob (relative to ROOT), weight
SOURCES = (
    ('format', os.path.join('docs', 'formats', '*.md'), 1.0),
    ('system', os.path.join('docs', 'systems', '*.md'), 1.0),
    ('module', os.path.join('docs', 'modules', '*.md'), 0.85),
    ('db', os.path.join('db', '*.json'), 0.7),
    ('claim', os.path.join('db', 'claims', '*.json'), 0.7),   # S111 LODGE: one chunk per lodged claim row (claim_chunks)
    ('seam', os.path.join('db', 'seams', '*.json'), 0.9),     # S111 SEAM: one chunk per seam entry (tools/q/qseam.py fact_chunk)
    ('field', os.path.join('db', 'fields', '*.json'), 0.8),   # S112: one chunk per labelled field of a field sheet (tools/q/qfieldrules.py --store)
    ('read', os.path.join('out', 'harness', 'index', 'read.s2.db'), 0.6),   # S112: the model readings (q read): each unit's best reading, function names, facts
    ('drop', os.path.join('out', 'harness', 'index', 'drops.s1.json'), 0.9),   # S112 DROPS: one chunk per place our renderer refuses / drops / leaves unread what the game asked to draw (tools/q/qdrops.py; rebuilt by source_files)
    ('diff', os.path.join('out', 'harness', 'index', 'gamediff.s1.json'), 0.9),   # S112 SHAPE-LOOK: one chunk per q gamediff lead row (DIFFERS / UNREAD / MISSING: where our draw departs from the game's); the cache as it stands, never rebuilt here (tools/q/qlookdiff.py)
    ('gate', os.path.join('out', 'harness', 'index', 'gates.s1.json'), 0.9),   # S112 SHAPE-ONLYIN: one chunk per game branch on the match settings G (tools/q/qgates.py; built only by qgates.py --build)
    ('branch', os.path.join('out', 'harness', 'index', 'branches.s1.json'), 0.9),   # S112 BRANCHES: one chunk per function, its effects with their condition paths [C tool] (tools/q/qbranches.py; built only by `qbranches.py --pass render100`)
    ('create', os.path.join('out', 'harness', 'index', 'creates.s1.json'), 0.9),   # S112 SHAPE-CREATE: one chunk per model create, its create-record scale against ours (tools/q/qcreatescale.py; built only by `q createscale --build`)
    ('clock', os.path.join('out', 'harness', 'index', 'clocks.s1.json'), 0.9),   # S112 SHAPE-TIMING: one chunk per place our scene code picks a record value's period (latch r - 1 / own latch r) or keeps a private clock (tools/q/qclocks.py; built only by `q clocks` / qrefresh)
    ('session', 'SESSION*_SUMMARY.md', 0.35),
)
WEIGHT = {k: w for k, _, w in SOURCES}
DOC_KINDS = ('format', 'system', 'module')

ADDR_RE = re.compile(r'(?<![0-9A-Za-z])(?:sub_|0x)?(8[23][0-9A-Fa-f]{6})(?![0-9A-Za-z])')
HEAD_RE = re.compile(r'^(#{1,6})\s+(.*?)\s*#*\s*$')
STOP = {'the', 'a', 'an', 'of', 'and', 'in', 'is', 'to', 'how', 'what', 'does', 'where', 'which', 'for', 'on', 'by',
        'it', 'its', 'with', 'from', 'at', 'as', 'or', 'be', 'do', 'why', 'when', 'who'}
MAX_CHUNK_LINES = 40


def _addr_tokens(text):
    """'addr8230c688' tokens for every guest address in the text (all spellings map to one token)."""
    return sorted({'addr' + m.group(1).lower() for m in ADDR_RE.finditer(text)})


def _addrs(text):
    out = []
    for m in ADDR_RE.finditer(text):
        a = int(m.group(1), 16)
        if a not in out:
            out.append(a)
    return out


# ---------------------------------------------------------------- sources -> chunks

def source_files():
    files = []
    for kind, pat, _ in SOURCES:
        if kind == 'branch':    # S112 BRANCHES: never built here (a ~2 min pass; q fact runs in the 15 s pack hook): the store there is, a stale / missing one said in one line
            import qbranches
            w = qbranches.store_warning(os.path.join(ROOT, pat))
            if w:
                print(f'q fact: WARNING {w}', file=sys.stderr)
        if kind == 'create':    # S112 SHAPE-CREATE review: never built here either (q createscale --build / qrefresh): the store there is, a stale / missing one said in one line
            import qcreatescale
            w = qcreatescale.store_warning(os.path.join(ROOT, pat), ROOT)
            if w:
                print(f'q fact: WARNING {w}', file=sys.stderr)
        if kind == 'drop':      # S112 FACTINCR: the store rule (as clocks): an existing drops store is read as it stands (one stale line; qrefresh rebuilds it detached); only a MISSING one is built here
            import qdrops
            try:
                qdrops.use_root(ROOT)
                sp = qdrops.index_path()
                if not os.path.exists(sp):
                    qdrops.ensure()
                else:
                    with open(sp, encoding='utf-8') as f:
                        stale = json.load(f).get('sig') != qdrops.signature(qdrops.source_files())
                    if stale:
                        print('q fact: WARNING drop rows read from a stale drops.s1.json: a scanned source changed (py tools\\q\\q.py drops --rebuild, or qrefresh)', file=sys.stderr)
            except Exception as e:   # noqa: BLE001 - the library still answers without the drop sites
                print(f'q fact: WARNING drop-site index not made ({e!r})', file=sys.stderr)
        if kind == 'clock':     # S112 SHAPE-TIMING review: never built here (q clocks --rebuild / qrefresh): the store there is, a stale / missing one said in one line
            import qclocks
            try:
                qclocks.use_root(ROOT)
                w = qclocks.store_warning(os.path.join(ROOT, pat), ROOT)
            except Exception as e:   # noqa: BLE001 - a reader never fails on the check
                w = f'clock-site store not checked ({e!r})'
            if w:
                print(f'q fact: WARNING {w}', file=sys.stderr)
        for p in sorted(glob.glob(os.path.join(ROOT, pat))):
            if os.path.isfile(p) and not os.path.basename(p).startswith('_template'):
                files.append((kind, p))
    return files


def code_key():
    """the code half of the signature: a change here rebuilds the whole index, never an incremental update (S112 FACTINCR)"""
    import qcodestamp   # S111 TOOLBATCH1 (qcache_lint): keyed on the code that builds fact.db too
    # S112 FACTINCR review: and on every module whose chunk code index_source / read_chunks run (an unchanged source keeps its rows across updates, so
    # a change in that code must rebuild; qfactincr_selftest case j checks this list against their imports)
    return str(VERSION) + qcodestamp.stamp('qfact.py', 'qfactkey.py', 'qlookdiff.py', 'qfactincr.py', 'qseam.py', 'qdrops.py', 'qbranches.py',
                                           'qgates.py', 'qcreatescale.py', 'qclocks.py', 'qreadbest.py')


def deps(kind, p):
    """S112 FACTINCR review: the other files a source's rows are read from, folded into its fingerprint so a change there re-chunks it: read_chunks
    joins units.s1.db beside the read store; the look-diff rows (qlookdiff.fact_chunks) join qdrops.Join's game names (units.s1.db, read.s2.db of
    qdrops.idx_dir, db\\*.json). Not folded: a claims row's note title (claim_chunks reads the note's `# ` line); a retitled note shows in its
    claim rows when its claims file is lodged again or the index is rebuilt in full."""
    if kind == 'read':
        return [os.path.join(os.path.dirname(p), 'units.s1.db')]
    if kind == 'diff':
        import qdrops
        d = qdrops.idx_dir()
        return [os.path.join(d, 'units.s1.db'), os.path.join(d, 'read.s2.db')] + sorted(glob.glob(os.path.join(qdrops.ROOT, 'db', '*.json')))
    return []


def fingerprint(p, kind=None):
    """a source file's size and mtime, then those of its deps (None: unreadable); the per-source key of the incremental update, and what
    signature() folds in"""
    import qcontent     # S115 QTAIL: the bytes, not the mtime (a fresh worktree has a new mtime on every doc; a file over qcontent.BIG keeps size + mtime)
    fp = qcontent.stamp(p)
    if fp is None:
        return None
    for q in deps(kind, p):
        s = qcontent.stamp(q)
        fp += f';{s}' if s else ';-'
    return fp


def signature(files):
    h = hashlib.sha1(code_key().encode())
    for kind, p in files:
        fp = fingerprint(p, kind)
        if fp is None:
            continue
        h.update(f'{kind}|{os.path.relpath(p, ROOT)}|{fp}\n'.encode('utf-8', 'replace'))
    return h.hexdigest()


def md_chunks(lines, session=False):
    """[(heading_path, start_line, [lines])] by heading; long sections split at blank lines (<= ~40 lines). In a session
    summary every top-level bullet is its own chunk (a running-log entry)."""
    chunks = []
    title = ''
    heads = {}
    cur_head = ''
    buf, start = [], 1

    def flush():
        nonlocal buf
        if any(x.strip() for x in buf):
            chunks.append((cur_head, start, buf))
        buf = []

    for i, line in enumerate(lines, 1):
        m = HEAD_RE.match(line)
        if m:
            flush()
            lvl, text = len(m.group(1)), m.group(2)
            if lvl == 1 and not title:
                title = text
            heads = {k: v for k, v in heads.items() if k < lvl}
            heads[lvl] = text
            path = [heads[k] for k in sorted(heads) if not (k == 1 and heads[k] == title)]
            cur_head = (title + (' > ' if path else '') + ' > '.join(path)) if title else ' > '.join(path)
            buf, start = [line], i
            continue
        if session and re.match(r'^[-*] ', line):
            flush()
            buf, start = [line], i
            continue
        if not buf:
            start = i
        buf.append(line)
        if not session and len(buf) >= MAX_CHUNK_LINES and not line.strip():
            flush()
            start = i + 1
    flush()
    return chunks


def db_chunks(path):
    """[(heading, line, [lines], entry)] per db entry; line = the entry's "address" line in the file."""
    try:
        with open(path, encoding='utf-8-sig') as f:   # (a BOM must not break json.loads)
            raw = f.read()
        d = json.loads(raw)
    except (OSError, ValueError) as e:
        print(f'q fact: WARNING cannot parse {os.path.relpath(path, ROOT)} ({e}): left out of the index', file=sys.stderr)
        return []
    lines_of = {}
    for i, line in enumerate(raw.splitlines(), 1):
        m = re.search(r'"address"\s*:\s*"([^"]+)"', line)
        if m:
            lines_of.setdefault(m.group(1), i)
    ents = d if isinstance(d, list) else (d.get('functions', []) if isinstance(d, dict) else [])
    out = []
    for e in ents:
        if not isinstance(e, dict) or 'address' not in e:
            continue
        a = str(e.get('address'))
        body = [f'{a} {e.get("name", "")}  [{e.get("system", "")}, {e.get("confidence", "")}]',
                str(e.get('summary', ''))]
        body += [f'- {x}' for x in e.get('evidence', []) if isinstance(x, str)]
        if e.get('source'):
            body.append(f'source: {e["source"]}')
        out.append((f'{a} {e.get("name", "")}', lines_of.get(a, 0), body, e))
    return out


def _note_title(rel, cache={}):
    """The first `# ` heading of a note (repo-relative path), '' when it cannot be read: a claim's section carries its note's subject."""
    if rel not in cache:
        cache[rel] = ''
        try:
            with open(os.path.join(ROOT, *str(rel).replace('\\', '/').split('/')), encoding='utf-8', errors='replace') as f:
                for line in f:
                    if line.startswith('# '):
                        cache[rel] = line[2:].strip()
                        break
        except OSError:
            pass
    return cache[rel]


def claim_chunks(path):
    """S111 LODGE: [(heading, line, [lines])] per row of a db/claims file (tools/handback/lodge_note.py); line = the row's "address" line.
    The note line carries the note's title, so a search for the note's subject ("entrance black start") finds its claims (in the body, not the
    heading: a heading match weighs 4x and would put every claim of a note above the docs on that subject)."""
    try:
        with open(path, encoding='utf-8-sig') as f:
            raw = f.read()
        d = json.loads(raw)
    except (OSError, ValueError) as e:
        print(f'q fact: WARNING cannot parse {os.path.relpath(path, ROOT)} ({e}): left out of the index', file=sys.stderr)
        return []
    addr_lines = [i for i, line in enumerate(raw.splitlines(), 1) if re.match(r'\s*"address"\s*:', line)]
    out = []
    for k, r in enumerate(x for x in (d if isinstance(d, list) else []) if isinstance(x, dict)):
        a = str(r.get('address', ''))
        inside = f' (in {r["function"]} +{r.get("offset")})' if r.get('function') and r.get('function') != a else ''
        title = _note_title(r.get('note', ''))
        body = [f'{a}{inside} [{r.get("mark", "")}] {r.get("claim", "")}', f'evidence: {r.get("evidence", "")}',
                f'note: {r.get("note", "")}' + (f' ({title})' if title else '')]
        body += [f'{x}: {r[x]}' for x in ('seam', 'ours', 'verdict', 'system') if r.get(x)]
        out.append((f'{a} claim [{r.get("mark", "")}]', addr_lines[k] if k < len(addr_lines) else 0, body))
    return out


def read_chunks(path):
    """S112: [(heading, line, [lines])] from the model readings store (read.s2.db, `q read`): one chunk per unit with its BEST reading
    (tools/q/qreadbest.py, the rule q read uses) and the unit's functions (so an address search finds it), one per stored function name,
    one per stored fact. Before S112 the RENDER100 purpose layer was searchable only through q read, never through q fact."""
    import qreadbest
    try:
        c = sqlite3.connect(f'file:{path}?mode=ro', uri=True)
        c.row_factory = sqlite3.Row
        best = qreadbest.best_rows(c)
    except (sqlite3.Error, OSError) as e:
        print(f'q fact: WARNING cannot read {path} ({e}): left out of the index', file=sys.stderr)
        return []
    funcs = {}
    try:
        u = sqlite3.connect('file:%s?mode=ro' % os.path.join(os.path.dirname(path), 'units.s1.db'), uri=True)
        for f, uid in u.execute('select func, unit_id from units'):
            funcs.setdefault(uid, []).append(f)
        u.close()
    except sqlite3.Error:
        pass
    out = []
    for uid, r in sorted(best.items()):
        fs = sorted(funcs.get(uid, []))
        body = [f'unit {uid} [{r.get("system") or "?"}, {r.get("confidence") or "?"}, {r.get("model") or "?"}] {r.get("purpose") or ""}']
        if r.get('because'):
            body.append(f'because: {r["because"]}')
        if r.get('missing'):
            body.append(f'missing: {r["missing"]}')
        if fs:
            body.append('functions: ' + ' '.join('0x%08X' % f for f in fs[:24]) + (f' (+{len(fs) - 24} more)' if len(fs) > 24 else ''))
        out.append((f'unit {uid} reading', 0, body))
    try:
        for row in c.execute('select func, name, evidence, confidence, unit_id, verdict, v_note from name_read'):
            if row['verdict'] == 'refuted':
                continue
            body = [f'0x{row["func"]:08X} {row["name"]} [read {row["confidence"] or "?"}{", " + row["verdict"] if row["verdict"] else ""}] unit {row["unit_id"]}',
                    f'evidence: {row["evidence"] or ""}'] + ([f'verdict: {row["v_note"]}'] if row['v_note'] else [])
            out.append((f'0x{row["func"]:08X} {row["name"]} (read name)', 0, body))
        for row in c.execute('select text, unit_id, confidence, system from fact_read'):
            fs = sorted(funcs.get(row['unit_id'], []))
            body = [f'unit {row["unit_id"]} [{row["system"] or "?"}, {row["confidence"] or "?"}] {row["text"]}']
            if fs:
                body.append('functions: ' + ' '.join('0x%08X' % f for f in fs[:12]) + (f' (+{len(fs) - 12} more)' if len(fs) > 12 else ''))
            out.append((f'unit {row["unit_id"]} fact (read)', 0, body))
    except sqlite3.Error:
        pass
    c.close()
    return out


def field_chunks(path):
    """S112: [(heading, line, [lines])] per labelled field of db/fields/<family>.json (tools/q/qfieldrules.py --store): the object, the offset,
    the label and who gave it (`rule:<name>` or `reader`), then every function that uses the field with the use (so an address search finds it)."""
    try:
        with open(path, encoding='utf-8-sig') as f:
            d = json.load(f)
    except (OSError, ValueError) as e:
        print(f'q fact: WARNING cannot parse {os.path.relpath(path, ROOT)} ({e}): left out of the index', file=sys.stderr)
        return []
    fam = d.get('family', {}).get('name', os.path.splitext(os.path.basename(path))[0]) if isinstance(d, dict) else '?'
    out = []
    for k, r in enumerate(d.get('fields', []) if isinstance(d, dict) else []):
        if not isinstance(r, dict):
            continue
        obj, off = r.get('obj', '?'), r.get('off', '?')
        body = [f'{obj} +{off} [{r.get("by", "?")}, label L] {r.get("label", "")}']   # S112 rule: a label is an interpretation [L]; the uses are [C tool]
        uses = r.get('uses', [])
        body += [f'- [C tool] {u.get("fn", "?")}+{str(u.get("at", "?")).lstrip("+")} {u.get("cat", "")}: {u.get("text", "")}'
                 + (f' when {u["when"]}' if u.get('when') else '') for u in uses[:12]]
        if len(uses) > 12:
            body.append(f'- (+{len(uses) - 12} more uses)')
        body.append(f'family: {fam}')
        out.append((f'{obj} +{off} field [{r.get("by", "?")}]', k + 1, body))
    for t in (d.get('tables', []) if isinstance(d, dict) else []):     # mechanical: a code-pointer table and where each row's slots land
        if not isinstance(t, dict):
            continue
        for row in t.get('rows', []):
            slots = '; '.join('slot %s -> %s' % (s.get('slot'), ', '.join('%s %s' % (x.get('vt'), x.get('fn')) for x in s.get('resolved', [])) or '?')
                              for s in row.get('slots', []))
            body = [f'[C tool] table {t.get("addr")} row {row.get("i")}: words {" ".join(map(str, row.get("words", [])))} -> {row.get("fn")}'
                    + (f'; {slots}' if slots else ''), f'read by: {", ".join(map(str, t.get("read_by", [])))}', f'family: {fam}']
            out.append((f'table {t.get("addr")} row {row.get("i")} [sheet]', 0, body))
    for s in (d.get('switches', []) if isinstance(d, dict) else []):
        if isinstance(s, dict):
            cases = ', '.join('%s -> %s' % kv for kv in list((s.get('cases') or {}).items())[:16])
            out.append((f'switch {s.get("fn")}+{s.get("at")} on {s.get("field")} [sheet]', 0,
                        [f'{s.get("fn")}+{s.get("at")} switches on {s.get("field")}: {cases}', f'family: {fam}']))
    return out


CONF_RANK = {'high': 3, 'medium': 2, 'low': 1, 'unknown': 0}


def index_source(con, kind, p, add):
    """S112 FACTINCR: the chunks (and the names / mentions rows) of ONE source file, through add(kind, rel, heading, line, body_lines) -> text; the full build and
    the incremental update (qfactincr.py) both go through here, so a source gives the same rows either way."""
    rel = os.path.relpath(p, ROOT)
    if kind == 'seam':
        import qseam
        heading, body = qseam.fact_chunk(p)
        if body:
            add(kind, rel, heading, 1, body)
        return
    if kind == 'db':
        for heading, line, body, e in db_chunks(p):
            add(kind, rel, heading, line, body)
            try:
                a = int(str(e['address']), 16)
            except ValueError:   # a free-text address ('camera +288 / +292'): this entry has no names row, the entries after it still do
                continue
            con.execute('INSERT INTO names VALUES (?,?,?,?,?,?)',
                        (a, e.get('name'), e.get('confidence'), e.get('system'), os.path.basename(p),
                         CONF_RANK.get(e.get('confidence'), 0) + (0 if os.path.basename(p) == 'bulk_sonnet.json' else 10)))
        return
    if kind == 'claim':
        for heading, line, body in claim_chunks(p):
            add(kind, rel, heading, line, body)
        return
    if kind == 'field':
        for heading, line, body in field_chunks(p):
            add(kind, rel, heading, line, body)
        return
    if kind == 'read':
        for heading, line, body in read_chunks(p):
            add(kind, rel, heading, line, body)
        return
    if kind == 'drop':
        import qdrops
        for heading, line, body in qdrops.fact_chunks(p):
            add(kind, rel, heading, line, body)
        return
    if kind == 'branch':
        import qbranches
        for heading, line, body in qbranches.fact_chunks(p):
            add(kind, rel, heading, line, body)
        return
    if kind == 'diff':
        import qlookdiff
        for heading, line, body in qlookdiff.fact_chunks(p):
            add(kind, rel, heading, line, body)
        return
    if kind == 'gate':
        import qgates
        for heading, line, body in qgates.fact_chunks(p):
            add(kind, rel, heading, line, body)
        return
    if kind == 'create':
        import qcreatescale
        for heading, line, body in qcreatescale.fact_chunks(p):
            add(kind, rel, heading, line, body)
        return
    if kind == 'clock':
        import qclocks
        for heading, line, body in qclocks.fact_chunks(p):
            add(kind, rel, heading, line, body)
        return
    try:
        with open(p, encoding='utf-8', errors='replace') as f:
            lines = f.read().splitlines()
    except OSError:
        return
    for heading, line, body in md_chunks(lines, session=(kind == 'session')):
        text = add(kind, rel, heading, line, body)
        if kind in DOC_KINDS:
            seen = set()
            for k, bl in enumerate(body):
                for a in _addrs(bl):
                    if a not in seen:
                        seen.add(a)
                        con.execute('INSERT INTO mentions VALUES (?,?,?,?,?)', (a, kind, rel, heading, line + k))


def _fill(con, files, sig):
    con.executescript('''
        CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT);
        CREATE TABLE sources(kind TEXT, file TEXT, fp TEXT, PRIMARY KEY(kind, file));
        CREATE TABLE chunks(id INTEGER PRIMARY KEY, kind TEXT, file TEXT, heading TEXT, line INTEGER, text TEXT);
        CREATE VIRTUAL TABLE fts USING fts5(heading, body, content='', tokenize='unicode61');
        CREATE TABLE names(addr INTEGER, name TEXT, confidence TEXT, system TEXT, file TEXT, rank INTEGER);
        CREATE TABLE mentions(addr INTEGER, kind TEXT, file TEXT, heading TEXT, line INTEGER);
        CREATE INDEX names_addr ON names(addr);
        CREATE INDEX mentions_addr ON mentions(addr);
    ''')
    cid = 0
    n_by_kind = {}

    def add(kind, rel, heading, line, body_lines):
        nonlocal cid
        cid += 1
        text = '\n'.join(body_lines)
        con.execute('INSERT INTO chunks VALUES (?,?,?,?,?,?)', (cid, kind, rel, heading, line, text))
        con.execute('INSERT INTO fts(rowid, heading, body) VALUES (?,?,?)',
                    (cid, heading + ' ' + ' '.join(_addr_tokens(heading)), text + ' ' + ' '.join(_addr_tokens(text))))
        n_by_kind[kind] = n_by_kind.get(kind, 0) + 1
        return text

    for kind, p in files:
        fp = fingerprint(p, kind)   # FACTINCR review: stat BEFORE the read, so a write during the read is a change at the next call (not a new fp beside the old rows)
        index_source(con, kind, p, add)
        con.execute('INSERT OR REPLACE INTO sources VALUES (?,?,?)', (kind, os.path.relpath(p, ROOT), fp))
    con.execute('INSERT INTO meta VALUES (?,?)', ('codekey', code_key()))
    con.execute('INSERT INTO meta VALUES (?,?)', ('signature', sig))
    con.execute('INSERT INTO meta VALUES (?,?)', ('built', time.strftime('%Y-%m-%d %H:%M:%S')))
    con.execute('INSERT INTO meta VALUES (?,?)', ('counts', json.dumps(n_by_kind)))
    con.commit()


TMP_YOUNG_S = 10.0     # another process's build younger than this: answer from the old index instead of building too
TMP_OLD_S = 120.0      # leftover tmp files older than this are removed


def _tmps(path):
    return glob.glob(glob.escape(path) + '.*.tmp')


try:      # S112 QTIMELOG: a rebuild is noted in the call log (tools/q/qcalllog.py)
    from qcalllog import timed as _timed
except ImportError:
    def _timed(_name):
        return lambda f: f


@_timed('fact library index')
def build(path=INDEX, files=None, sig=None):
    """Build into a per-process tmp and put it in place. -> (seconds, the path to read). S110 QREBUILD: when another process holds `path` open
    (Windows refuses the replace), the new file waits beside it as `<path>.pending-*` (qpublish.publish) and connect() reads it from there until it can
    replace `path`: one rebuild, never one per call."""
    t0 = time.time()
    files = files if files is not None else source_files()
    sig = sig or signature(files)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    for old in _tmps(path):   # leftovers of crashed or locked builds
        try:
            if time.time() - os.path.getmtime(old) > TMP_OLD_S:
                os.remove(old)
        except OSError:
            pass
    tmp = f'{path}.{os.getpid()}.tmp'
    keep = False
    try:
        if os.path.exists(tmp):
            os.remove(tmp)
        con = sqlite3.connect(tmp)
        try:
            _fill(con, files, sig)
        finally:
            con.close()
        return time.time() - t0, qpublish.publish(tmp, path)
    finally:
        if not keep and os.path.exists(tmp):
            try:
                os.remove(tmp)
            except OSError:
                pass


def _open(path):
    con = sqlite3.connect(f'file:{path}?mode=ro', uri=True)
    con.row_factory = sqlite3.Row
    return con


OPEN_ROUNDS = 5     # S112 FACTOPEN: rounds over the complete copies on disk before a reader gives up (a short sleep between rounds, never a spin)


def _open_newest(first=None):
    """S112 FACTOPEN: -> (con, the path opened) on a complete library index that exists, or (None, why) when none could be opened.
    The name qpublish.newest or build's publish hands back can be renamed over fact.db (another reader's newest promotes it) or removed (another
    build's publish, or a fact.db written after it) before this process opens it; sqlite's mode=ro open of the gone name raised 'unable to open
    database file' and q fact failed while other lanes rebuilt. Every name qpublish.copies lists holds a whole index (fact.db is only ever replaced
    whole; a pending copy is a finished build), so the next one is a good answer. Once open, the handle (Windows: no FILE_SHARE_DELETE) keeps the
    file from being renamed or removed under the first query. Each round re-lists the disk; no copy on disk at all -> (None, ...) at once (no index yet).
    A name that is gone when its open fails means the list is stale (it may have been promoted over fact.db, which is now newer than the rest of the
    list): the round ends and the disk is listed again, newest first, rather than walking on to an older copy (S112 FACTOPEN review)."""
    why = 'no library index on disk'
    for k in range(OPEN_ROUNDS):
        names = list(dict.fromkeys(([first] if first and k == 0 else []) + qpublish.copies(INDEX)))
        if not any(os.path.exists(p) for p in names):
            return None, why
        for p in names:
            con = None
            try:
                con = _open(p)
                con.execute("SELECT value FROM meta WHERE key = 'signature'").fetchone()
                return con, p
            except sqlite3.Error as e:
                why = f'{os.path.basename(p)}: {e}'
                if con is not None:
                    con.close()
                if not os.path.exists(p):
                    break
        if k + 1 < OPEN_ROUNDS:
            time.sleep(0.05 * (k + 1))
    return None, why


def _rebuilding_now():
    """another process's build tmp younger than TMP_YOUNG_S (a tmp that vanishes while it is looked at is a build that just ended: not counted)"""
    mine = f'{INDEX}.{os.getpid()}.tmp'
    for t in _tmps(INDEX):
        try:
            if t != mine and time.time() - os.path.getmtime(t) < TMP_YOUNG_S:
                return True
        except OSError:
            continue
    return False


def connect(rebuild=False):
    """The index, rebuilt first when a source changed. -> (con, {'rebuilt_s': seconds or None, 'note': str or None}). S110 QREBUILD: the index read is
    the newest complete one (qpublish.newest: a copy a build left beside a held fact.db counts), so a held file costs one rebuild, never one per call.
    S112 FACTOPEN: every open goes through _open_newest, so a copy renamed or removed by a concurrent build or reader is never the reader's failure."""
    if not rebuild:
        import qcontent     # S115 QTAIL: a worktree without the index starts from main's copy: the incremental update below re-chunks only what differs
        qcontent.seed(ROOT, INDEX)
    files = source_files()
    sig = signature(files)
    con, opened = (None, None) if rebuild else _open_newest()
    incr = None
    if con is not None:
        try:
            row = con.execute("SELECT value FROM meta WHERE key = 'signature'").fetchone()
            if row and row[0] == sig:
                return con, {'rebuilt_s': None, 'note': None}
            # another process is rebuilding right now: answer from the old index rather than build in parallel
            if _rebuilding_now():
                return con, {'rebuilt_s': None, 'note': '(stale) another process is rebuilding the library index'}
            import qfactincr   # S112 FACTINCR: the same code, only the changed sources re-chunked
            incr = qfactincr.old_fingerprints(con)
        except (sqlite3.Error, OSError):
            pass
        con.close()
    took = served = None
    if incr is not None:
        try:
            import qfactincr
            took, served = qfactincr.update(sys.modules[__name__], opened, files, sig)
        except (sqlite3.Error, OSError, ValueError) as e:   # the full build below is always the answer when an update cannot be made
            print(f'q fact: incremental update failed ({e!r}); rebuilding in full', file=sys.stderr)
            took = served = None
    if served is None:
        took, served = build(INDEX, files, sig)
    con, opened = _open_newest(served)
    if con is None:
        raise sqlite3.OperationalError(f'the library index was rebuilt but no complete copy could be opened ({opened})')
    note = None if opened == INDEX else '(fact.db is held open by another process: the new index waits beside it and is read from there)'
    return con, {'rebuilt_s': took, 'note': note}


# ---------------------------------------------------------------- query

def query_terms(words):
    """WORDS -> ([fts term], [plain lowercase term for highlighting])."""
    terms, plain = [], []
    for w in words:
        for tok in re.findall(r'[\w+.-]+', w):   # \w: non-ASCII words too
            tok = tok.strip('+.-')
            if not tok:
                continue
            m = ADDR_RE.fullmatch(tok) or re.fullmatch(r'(?:sub_|0x)?(8[23][0-9A-Fa-f]{6})', tok)
            if m:
                terms.append('addr' + m.group(1).lower())
                plain.append(m.group(1).lower())
                continue
            low = tok.lower()
            if low in STOP:
                continue
            parts = [x for x in re.split(r'[_.-]', low) if x]   # a_b, a.b, a-b = the phrase "a b"
            if len(parts) > 1:
                terms.append('"' + ' '.join(parts) + '"')
                plain.append(' '.join(parts))
                continue
            if low.isalpha() and len(low) >= 4:
                terms.append(f'{low}*')
            elif low.isalpha():
                terms.append(f'({low} OR {low}s)')
            else:
                terms.append(f'"{low}"')
            plain.append(low)
    return terms, plain


def search(con, words, limit=8, kind=None):
    terms, plain = query_terms(words)
    if not terms:
        return {'query': ' '.join(words), 'hits': [], 'mode': 'none'}
    mode = 'all'
    rows = _run(con, ' AND '.join(terms), kind)
    if not rows and len(terms) > 1:
        mode = 'any (partial: no section has every word)'
        rows = _run(con, ' OR '.join(terms), kind)
    scored = []
    phrase = ' '.join(plain) if len(plain) > 1 or (plain and ' ' in plain[0]) else None
    for r in rows:
        s = -r['score'] * WEIGHT.get(r['kind'], 0.5)
        low = (r['heading'] + '\n' + r['text']).lower()
        if mode != 'all':   # partial: how many words the section has counts first
            s *= 1 + sum(1 for p in set(plain) if p in low)
        if r['kind'] not in ('db', 'claim', 'field', 'read', 'drop', 'diff', 'branch'):   # (db entries, claim rows, field labels, readings, drop sites, look-diff rows and branch rows are short: bm25 already favours them)
            if phrase and re.search(re.escape(phrase).replace(r'\ ', r'[\s_-]+'), low):
                s *= 2.0        # the words side by side ("cap swap", "soft-particle"): the section is about that
            last = r['heading'].rsplit(' > ', 1)[-1]
            if all(_matches(last, [p]) for p in plain):
                s *= 1.5        # every word in the section's own heading
        scored.append((s, r))
    scored.sort(key=lambda x: -x[0])
    hits = []
    for s, r in scored[:limit]:
        hits.append(_hit(con, r, s, plain))
    return {'query': ' '.join(words), 'mode': mode, 'n_matches': len(rows), 'hits': hits}


def _run(con, match, kind):
    sql = ('SELECT c.id, c.kind, c.file, c.heading, c.line, c.text, bm25(fts, 4.0, 1.0) AS score FROM fts '
           'JOIN chunks c ON c.id = fts.rowid WHERE fts MATCH ?')
    params = [match]
    if kind:
        sql += ' AND c.kind = ?'
        params.append(kind)
    sql += ' ORDER BY score'      # S111 SILENTCUT: no row cap here (a LIMIT 400 made n_matches a floor); the shown K of N line says the cut
    try:
        rows = con.execute(sql, params).fetchall()
    except sqlite3.OperationalError as e:
        raise ValueError(f'bad query {match!r}: {e}')
    return [r for r in rows if not qholdout.chunk_excluded(r['file'], r['text'])] if qholdout.stems() else rows    # S111 EXAMHOLDOUT


def _matches(line, plain):
    low = line.lower()
    n = 0
    for p in plain:
        if re.fullmatch(r'8[23][0-9a-f]{6}', p):
            n += p in low
        elif ' ' in p:   # a phrase: its words joined by space, _, - or .
            n += re.search(re.escape(p).replace(r'\ ', r'[\s_.-]+'), low) is not None
        elif len(p) >= 4:
            n += p in low
        else:
            n += re.search(r'(?<![a-z0-9])' + re.escape(p) + r's?(?![a-z0-9])', low) is not None
    return n


def _hit(con, r, score, plain, max_lines=4, width=200):
    lines = r['text'].splitlines()
    body = lines[1:] if lines and HEAD_RE.match(lines[0]) else lines
    ranked = sorted(((_matches(x, plain), i) for i, x in enumerate(body) if x.strip()), key=lambda t: (-t[0], t[1]))
    if r['kind'] in ('db', 'claim', 'field', 'drop', 'diff', 'branch'):   # a db entry: always its name line and summary, then the matching evidence lines (a claim: claim + evidence; a field: label + first use; a drop site: where + condition; a look diff: the pair + the game unit; a branch chunk: heading + first rows)
        pick = sorted({0, 1} | {i for n, i in ranked[:max_lines] if n > 0 and i > 1})[:max_lines + 1]
        pick = [i for i in pick if i < len(body)]
    else:
        pick = sorted(i for n, i in ranked[:max_lines] if n > 0) or [i for _, i in sorted(ranked, key=lambda t: t[1])[:2]]
    off = 1 if lines and HEAD_RE.match(lines[0]) else 0
    shown = []
    for i in pick:
        t = body[i].strip()
        shown.append({'line': r['line'] + i + off, 'text': t if len(t) <= width else t[:width - 3] + '...'})
    funcs = []
    for a in _addrs(r['text'])[:12]:
        n = con.execute('SELECT name, confidence, system, file FROM names WHERE addr = ? ORDER BY rank DESC LIMIT 1',
                        (a,)).fetchone()
        funcs.append({'addr': f'0x{a:08X}', 'name': n['name'] if n else None,
                      'confidence': n['confidence'] if n else None, 'file': n['file'] if n else None})
    return {'kind': r['kind'], 'file': r['file'], 'heading': r['heading'], 'line': r['line'],
            'score': round(score, 3), 'lines': shown, 'functions': funcs}


def documented_in(addr, kinds=('format', 'system', 'module')):
    """[{kind, file, heading, line}] of the doc sections that name `addr` (format pages first). Never raises: the
    caller (q fn / q db) still answers when the library index cannot be built. S111 QBLIND: [] under the blind switch (q fn / q db / q obj's pages)."""
    import qblind
    if qblind.on():
        return []
    try:
        con, _ = connect()
        rows = con.execute('SELECT kind, file, heading, MIN(line) AS line FROM mentions WHERE addr = ? '
                           'GROUP BY kind, file, heading ORDER BY CASE kind WHEN \'format\' THEN 0 WHEN \'system\' '
                           'THEN 1 ELSE 2 END, file, line', (addr,)).fetchall()
        con.close()
        return [dict(r) for r in rows if r['kind'] in kinds]
    except Exception as e:   # noqa: BLE001 - a library problem must not break q fn
        return [{'kind': 'error', 'file': '', 'heading': f'library index unavailable: {e!r}', 'line': 0}]


def print_result(r, info):
    if info.get('rebuilt_s') is not None:
        print(f'(library index rebuilt in {info["rebuilt_s"]:.1f} s)')
    if info.get('note'):
        print(info['note'])
    if not r['hits']:
        print(f'no match for: {r["query"]}')
        return
    if r['mode'] != 'all':
        print(f'match: {r["mode"]}')
    for k, x in enumerate(r['hits'], 1):
        print(f'{k}. {x["file"]}:{x["line"]}  [{x["kind"]}]  {x["heading"]}')
        for ln in x['lines']:
            print(f'     {ln["line"]:>5}: {ln["text"]}')
        if x['functions']:
            parts = []
            for f in x['functions'][:8]:
                parts.append(f'{f["addr"]} = {f["name"]} ({f["confidence"]}, {f["file"]})' if f['name']
                             else f'{f["addr"]} (no db entry)')
            print('     fn: ' + '; '.join(parts) + (' ...' if len(x['functions']) > 8 else ''))


def main(argv=None):
    ap = argparse.ArgumentParser(prog='q fact', description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('words', nargs='+')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--limit', type=int, default=8)
    ap.add_argument('--kind', choices=[k for k, _, _ in SOURCES])
    ap.add_argument('--rebuild', action='store_true', help='rebuild the library index first')
    args = ap.parse_args(argv)
    import qblind      # S111 QBLIND review: the whole answer is our library (docs, db, claims): q fact (and so q look's fact part) prints none of it under the switch
    if qblind.on():
        line = qblind.withheld('the library hits (our docs, db and claims)')
        print(json.dumps({'hits': [], 'withheld': line}) if args.json else line)
        return 0
    try:
        con, info = connect(args.rebuild)
        r = search(con, args.words, args.limit, args.kind)
    except (ValueError, sqlite3.Error, OSError) as e:
        if args.json:
            print(json.dumps({'error': str(e)}))
        else:
            print(f'q fact: {e}', file=sys.stderr)
        return 2
    if args.json:
        r['index'] = INDEX
        r['rebuilt_s'] = info['rebuilt_s']
        r['index_note'] = info['note']
        print(json.dumps(r, indent=1))
    else:
        print_result(r, info)
        if args.kind and not r['hits'] and not con.execute('SELECT 1 FROM chunks WHERE kind = ? LIMIT 1', (args.kind,)).fetchone():
            # S112 SHAPE-LOOK review: "no match" from an index that holds no chunk of the kind is not an answer (a worktree has no out\ caches)
            pat = next(p for k, p, _w in SOURCES if k == args.kind)
            print(f'(the index holds no {args.kind} chunk: its source {os.path.join(ROOT, pat)} matched no file or no row; nothing was searched)')
        if len(r['hits']) < r.get('n_matches', 0):
            import qtotals      # S111 SILENTCUT: a list cut at --limit says how many of how many, and the call for the rest
            print(qtotals.cut_line(len(r['hits']), r['n_matches'], ['fact'] + list(sys.argv[1:] if argv is None else argv)))
    return 0


if __name__ == '__main__':
    for _s in (sys.stdout, sys.stderr):
        try:
            _s.reconfigure(errors='replace')
        except (AttributeError, ValueError):
            pass
    sys.exit(main())
