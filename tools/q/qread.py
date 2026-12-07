r"""q read (S110 lane READSTORE): what a model reader settled about a cluster of game functions goes into the shared index.

    py tools/q/q.py read pick --feed [--n 30] [--out DIR]     units to read next for the scene feed (sheets + batch.txt into DIR)
    py tools/q/q.py read pick --from ENTRY[,ENTRY..] [--depth 3] [--k 25] [--out DIR] [--count] [--with-read] [--recall DB.json] [--classes on|off] [--match W1,W2]
                                                               every unit a SYSTEM reaches from its entry functions (callees only, + slots of tables a reached function builds (--classes), direct + observed + static
                                                               indirect, library cut by fan-in K): sheets + batch.txt in reach order (tools/q/qreadfrom.py)
    py tools/q/q.py read pick --callers-of GATE[,GATE..] [--depth D=1] [--out DIR] [--count [--bytes]]   the gate + every function that CALLS it as seeds, then the callee walk (union with --from); sheets say `reached: caller of sub_GATE`
                                                               GATE / ENTRY also: LO-HI (every function starting in the range), @FILE (a list); --range LO-HI = --callers-of LO-HI; --count builds no sheet (--bytes adds the sheet-bytes line)
    py tools/q/q.py read pick --all [--n N] [--out DIR] [--group NAME] [--count]   every unread unit of >= 3 functions, by group (tools/q/qreadpick.py)
    py tools/q/q.py read store ANSWER_FILE [--batch NAME] [--model NAME] [--deep]     (--deep: the sheets carried the code, qreadcode.py) parse a sheet-reader answer into read.s1.db
    py tools/q/q.py read show [UNIT|ADDR]                      the stored answers of a unit (newest first); no argument: every unit read
    py tools/q/q.py read verify unit UNIT|func ADDR --verdict V --source PATH --note T | --stats   (tools/q/qreadverify.py: the verdict is stored ON the reading)
    py tools/q/q.py read claims --build | --stats | UNIT|ADDR | --promote [--out TSV]   the mechanical claim check (tools/q/qreadclaim.py)
    py tools/q/q.py read stats                               totals (and units per system)
    py tools/q/q.py read pick --reread [--n N] --out DIR       sheets of units answered but with no `system` yet (to be re-asked)
    py tools/q/q.py read pick --units @FILE|N,N.. | --no-page [--n N] [--skip N] --out DIR   sheets (with their stored readings) of named units / units whose best reading names no page
    py tools/q/q.py read system NAME [--out FILE]              the bundle a system-writer reads: every stored reading of that system
    py tools/q/q.py read system NAME --from ENTRY[,..] [--depth D] [--k K] [--classes on|off] [--max N] [--skip N]   the readings of the REACH SET (any [a-z0-9_]+ NAME)
    py tools/q/q.py read systems                               systems, unit counts, written explanation stored?, stale?
    py tools/q/q.py read page-build NAME --out FILE | --apply ANSWER [--model M]   S111 PRERUN: delta input for a page rewrite ("unchanged" if nothing is new) / merge the answer and store (qreadnew.py)
    py tools/q/q.py read pick --unread PAGE_PREFIX [--decomp N=3] --out DIR | read tool-read PAGE_PREFIX [--dry]   S112 READ100: the units no code reading covers (qreadunread.py)
    py tools/q/q.py read pick --roles PAGE_PREFIX [--min-funcs 10] [--min-reads 2] --out DIR [--count]   S112 UNITROLE: one ROLE sheet per big member unit (its stored readings + facts, no code); answers: read store ANSWER --batch N --model M --role (qreadrole.py)
    py tools/q/q.py read pick --units|--no-page|--weak ... --decomp N   sheets carry the q decomp header + 40 body lines of the N biggest functions (qreaddeep.py)
    py tools/q/q.py read store-system ANSWER_FILE [--model NAME]   parse a system-writer's answer (tools/q/qreadsys.py)
    py tools/q/q.py read open [--page RX] [--kind K] [--all] [--json] | done N --note T --claim C | unreachable N --why T | reopen N   the open lists of every page (tools/q/qreadopen.py)
    py tools/q/q.py read curiosities [SYSTEM] [--limit N] [--low]   the one-line curiosities (fun facts) stored per system (tools/q/qcurios.py)
    py tools/q/q.py read coverage [--page TEXT] [--since DATE] [--top N] [--json] | --note PATH   game code the probes read raw that no stored page holds (tools/q/qreadcoverage.py)

Table file: out/harness/index/read.s2.db (not rebuilt from anything: it IS the store; delete it to forget; made from read.s1.db on first use).
  unit_read(id, unit_id, purpose, confidence, because, missing, listing_needed, batch, model, when_, system, fun, verdict, v_note, v_source, v_when)
                                                                              one row per answer; the answer is never overwritten, a probe's verdict is stored on it
  name_read(id, func, name, evidence, confidence, unit_id, batch, model, verdict, v_note, v_source, v_when)   reader-proposed names (only those a probe judged are kept; S111 FOLD)
  pattern_read(id, text, batch, model)
  system_read(id, system, explain, model, when_)                              a system-writer's explanation of one system
  fact_read(id, text, unit_id, confidence, system, source, when_)             one-line curiosities; source = reader | writer

SOUNDNESS: a reader-proposed name is a CANDIDATE with its evidence, never the game's own ([g]) or our database's, never an anchor
for `q cover`, never written into db/*.json: a person or a probe confirms it.
Input format: the `Answer format` block of .claude/agents/sheet-reader.md. A block that cannot be parsed is reported with its
label and SKIPPED, never guessed.
"""
import collections
import os
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qnames  # noqa: E402
import qreadbest  # noqa: E402
import qunits  # noqa: E402

READ_DB = os.path.join(qnames.IDX, 'read.s2.db')
SYSTEMS = ('pose', 'model', 'material', 'arena', 'crowd', 'light', 'particle', 'camera', 'screens', 'liquids', 'ui', 'audio',
           'menus', 'creation', 'match', 'ai', 'engine', 'other', 'unknown')
CANDIDATE = ('reader-proposed names are candidates with evidence, not facts: never [g], never our db, never a `q cover` anchor, '
             'never in db/*.json until a person or a probe confirms them.')
# Functions that only copy or fill memory write the bytes of every read site and say nothing about the scene.
# tools/q/qcopier.py supersedes this list when it exists.
COPIER_WORDS = ('memset', 'memcpy', 'memmove')
CONFS = ('high', 'medium', 'low')


class ReadError(Exception):
    pass


# ---------------------------------------------------------------- parser
def conf_of(s):
    """'high' | 'medium' | 'low' | None. `high-ish (medium)` -> medium (a parenthesised word wins), else the first word."""
    s = (s or '').lower()
    m = re.search(r'\((high|medium|low)\)', s) or re.search(r'\b(high|medium|low)\b', s)
    return m.group(1) if m else None


def system_word(rest):
    """the `system:` value of an answer line: its first word `[a-z][a-z0-9_]*`, kept when it is one of SYSTEMS or a page name (it has `_` or a
    digit). S111 READBEST: the old whitelist `[a-z]+ in SYSTEMS` cut `render100_draw_record` to `render` and stored '' (`q read show`: 'not stated')
    for every reading made for a RENDER100 / create_* page."""
    low = (rest or '').strip().lower()
    nf = re.match(r'new family\s*:\s*(.+)', low)
    if nf:
        # S111: "new family: universe mode" -> family_universe_mode (a page a system-writer can make); a catch-all
        # ("unidentified / unclassified / unknown ...") is not a family: no system, so the unit stays page-less and visible
        words = re.findall(r'[a-z0-9]+', re.split(r'[(;,.]', nf.group(1))[0])[:4]
        if not words or words[0] in ('unidentified', 'unclassified', 'unknown', 'none', 'misc'):
            return ''
        return 'family_' + '_'.join(words)
    w = re.match(r'[a-z][a-z0-9_]*', low)
    t = w.group(0) if w else ''
    return t if t in SYSTEMS or ('_' in t or re.search(r'\d', t)) else ''


def clean(line):
    s = line.strip()
    s = re.sub(r'^[-*•]\s+', '', s)
    s = s.replace('**', '').replace('`', '')
    return s.strip()


KEY = re.compile(r'^(unit|purpose|system|fun|missing|listing needed|names|wrong)\s*:\s*(.*)$', re.I)
WRONG = re.compile(r'^(?:sub_|0x)?([0-9A-Fa-f]{8})\s+(\S+)\s*\|\s*(.+)$')   # wrong: sub_ADDR existing_name | why it does not fit
ENTRY = re.compile(r'^(?:sub_|0x)?([0-9A-Fa-f]{8})\s*(?:->|=>|→)\s*(\S+)\s*(.*)$')
NONE = re.compile(r'^\(?\s*none\b', re.I)


def parse_entry(text):
    """-> (func, name, evidence, conf) or None"""
    m = ENTRY.match(text)
    if not m:
        return None
    name = m.group(2).strip().strip('.,;')
    if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]*', name):
        return None
    parts = [p.strip() for p in m.group(3).split('|')]
    parts = [p for p in parts if p]
    conf = conf_of(parts[-1]) if parts else None
    if conf is None:
        return None
    ev = parts[:-1]
    if ev and ev[0].lower().startswith('evidence:'):
        ev[0] = ev[0][9:].strip()
    return int(m.group(1), 16), name, ' | '.join(ev), conf


def parse_answer(text):
    """-> (blocks, patterns, skipped). blocks: dicts with label, unit_id, purpose, confidence, because, missing, listing, names, bad_names.
    skipped: [(label, reason)]."""
    raw, cur, pat = [], None, None
    for line in text.splitlines():
        h = re.match(r'^\s*#{2,3}\s*(.*?)\s*$', line)
        if h:
            if h.group(1).strip().lower() == 'patterns':
                cur, pat = None, []
                continue
            cur = {'label': h.group(1).strip(), 'lines': []}
            raw.append(cur)
            pat = None
            continue
        if pat is not None:
            s = clean(line)
            if s and not NONE.match(s):
                pat.append(s)
        elif cur is not None:
            cur['lines'].append(line)
    blocks, skipped = [], []
    for b in raw:
        d = {'label': b['label'], 'unit_id': None, 'purpose': None, 'confidence': None, 'because': '', 'missing': '',
             'listing': None, 'names': [], 'bad_names': [], 'system': '', 'fun': '', 'wrong': []}
        in_names = False
        for line in b['lines']:
            s = clean(line)
            if not s:
                continue
            k = KEY.match(s)
            if k:
                key, rest = k.group(1).lower(), k.group(2).strip()
                in_names = False
                if key == 'unit':
                    m = re.match(r'(\d+)\b', rest)
                    d['unit_id'] = int(m.group(1)) if m else d['unit_id']
                elif key == 'purpose':
                    m = re.match(r'^(.*?)\s*\|\s*confidence\s*:\s*(.*?)\s*(?:\|\s*because\s*:\s*(.*))?$', rest, re.I)
                    if m:
                        d['purpose'], d['confidence'], d['because'] = m.group(1).strip(), conf_of(m.group(2)), (m.group(3) or '').strip()
                elif key == 'system':       # a name of SYSTEMS, or a stored page name (render100_draw_record: has `_` or a digit); else '' (never guessed)
                    d['system'] = system_word(rest)
                    d['system_raw'] = rest      # the whole value: qreadguard.py counts `new family: X`, which system_word stores as ''
                elif key == 'fun':
                    d['fun'] = '' if re.fullmatch(r'"?none"?\.?', rest.strip(), re.I) else rest.strip().strip('"').strip()
                elif key == 'wrong':
                    w = WRONG.match(rest)
                    if w:
                        d['wrong'].append((int(w.group(1), 16), w.group(2), w.group(3).strip()))
                elif key == 'missing':
                    d['missing'] = rest
                elif key == 'listing needed':
                    d['listing'] = rest.lower().startswith('yes')
                elif key == 'names':
                    if not rest:
                        in_names = True
                    elif not NONE.match(rest):
                        e = parse_entry(rest)
                        (d['names'].append(e) if e else d['bad_names'].append(rest))
                continue
            if in_names and not NONE.match(s):
                e = parse_entry(s)
                (d['names'].append(e) if e else d['bad_names'].append(s))
        if d['unit_id'] is None and d['purpose'] is None:
            skipped.append((d['label'], 'no unit / purpose line (a back-reference such as "same unit as X, answered above"?)'))
        elif d['unit_id'] is None:
            skipped.append((d['label'], 'no unit: line'))
        elif d['purpose'] is None:
            skipped.append((d['label'], 'no parsable purpose line'))
        elif d['confidence'] is None:
            skipped.append((d['label'], 'no confidence high|medium|low'))
        else:
            blocks.append(d)
    return blocks, pat or [], skipped


# ---------------------------------------------------------------- store
VERDICT_COLS = ('verdict', 'v_note', 'v_source', 'v_when')      # a probe's verdict on THIS reading (S111 FOLD: no separate verdict table)
SCHEMA = ('create table if not exists unit_read(id integer primary key autoincrement, unit_id integer, purpose text, confidence text, because text,'
          ' missing text, listing_needed integer, batch text, model text, when_ text, system text default \'\', fun text default \'\','
          ' verdict text, v_note text, v_source text, v_when text);'
          'create table if not exists system_read(id integer primary key autoincrement, system text, explain text, model text, when_ text);'
          'create table if not exists fact_read(id integer primary key autoincrement, text text, unit_id integer, confidence text, system text,'
          ' source text, when_ text);'
          'create table if not exists name_read(id integer primary key autoincrement, func integer, name text, evidence text, confidence text,'
          ' unit_id integer, batch text, model text, verdict text, v_note text, v_source text, v_when text);'
          'create table if not exists pattern_read(id integer primary key autoincrement, text text, batch text, model text);'
          'create table if not exists wrong_read(id integer primary key autoincrement, func integer, name text, why text, unit_id integer,'
          ' batch text, model text);'
          'create table if not exists system_unit(system text, unit_id integer, via text, when_ text, primary key(system, unit_id));'
          'create index if not exists unit_read_u on unit_read(unit_id);'
          'create index if not exists name_read_f on name_read(func);')


def migrate(path):
    """read.s2.db does not exist but its sibling read.s1.db does: build s2 from it (system and fun empty). Once."""
    old = os.path.join(os.path.dirname(path), 'read.s1.db')
    if os.path.basename(path) != 'read.s2.db' or os.path.exists(path) or not os.path.exists(old):
        return
    c = sqlite3.connect(path)
    c.executescript(SCHEMA)
    c.execute('attach database ? as old', (old,))
    c.execute("insert into unit_read(id,unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun) "
              "select id,unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,'','' from old.unit_read")
    c.execute('insert into name_read(id,func,name,evidence,confidence,unit_id,batch,model) select id,func,name,evidence,confidence,unit_id,batch,model from old.name_read')
    c.execute('insert into pattern_read select * from old.pattern_read')
    c.commit()
    c.execute('detach database old')
    c.close()


def open_rw(path=None):
    path = path or READ_DB
    os.makedirs(os.path.dirname(path), exist_ok=True)
    migrate(path)
    c = sqlite3.connect(path)
    c.executescript(SCHEMA)
    add_verdict_cols(c)
    return c


def add_verdict_cols(c):
    """a store made before S111 FOLD has no verdict columns on its readings: add them (the old verify_read table is moved by qreadfold.py)"""
    for t in ('unit_read', 'name_read'):
        have = {r[1] for r in c.execute('pragma table_info(%s)' % t)}
        for col in VERDICT_COLS:
            if col not in have:
                try:
                    c.execute('alter table %s add column %s text' % (t, col))
                except sqlite3.OperationalError:
                    pass                    # another writer added it just now
    if 'deep' not in {r[1] for r in c.execute('pragma table_info(unit_read)')}:      # S112 READ100: 1 = the reading was made from a sheet that carried the code (qreaddeep.py)
        try:
            c.execute('alter table unit_read add column deep integer')
        except sqlite3.OperationalError:
            pass
    c.commit()


def open_ro(path=None):
    """read-only connection, or None when nothing has been stored yet"""
    path = path or READ_DB
    migrate(path)
    if not os.path.exists(path):
        return None
    c = sqlite3.connect('file:%s?mode=ro' % path.replace('\\', '/'), uri=True)
    try:
        c.execute('select 1 from unit_read limit 1')
    except sqlite3.Error:
        c.close()
        return None
    return c


def store(text, batch='', model='', path=None, deep=False):
    """-> dict(parsed, skipped [(label, why)], names, bad_names, listing [unit ids], patterns)"""
    blocks, pats, skipped = parse_answer(text)
    c = open_rw(path)
    now = time.strftime('%Y-%m-%d %H:%M:%S')
    nn = nb = 0
    listing = []
    weaker = []
    for d in blocks:
        wk = qreadbest.weaker_than_best(c, d['unit_id'], d['confidence'])       # S111 READBEST: a block that only weakens the unit's map
        if wk:
            weaker.append((d['unit_id'], d['confidence'], wk['confidence'], wk['batch'] or '?'))
        c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun,deep) values (?,?,?,?,?,?,?,?,?,?,?,?)',
                  (d['unit_id'], d['purpose'], d['confidence'], d['because'], d['missing'], 1 if d['listing'] else 0, batch, model, now,
                   d['system'], d['fun'], 1 if deep else 0))
        if d['fun']:
            c.execute('insert into fact_read(text,unit_id,confidence,system,source,when_) values (?,?,?,?,?,?)',
                      (d['fun'], d['unit_id'], d['confidence'], d['system'] or 'other', 'reader', now))
        for f, n, ev, cf in d['names']:
            c.execute('insert into name_read(func,name,evidence,confidence,unit_id,batch,model) values (?,?,?,?,?,?,?)', (f, n, ev, cf, d['unit_id'], batch, model))
            nn += 1
        nb += len(d['bad_names'])
        for f, n, why in d['wrong']:
            c.execute('insert into wrong_read(func,name,why,unit_id,batch,model) values (?,?,?,?,?,?)', (f, n, why, d['unit_id'], batch, model))
        if d['listing']:
            listing.append(d['unit_id'])
    for p in pats:
        c.execute('insert into pattern_read(text,batch,model) values (?,?,?)', (p, batch, model))
    c.commit()
    if qreadbest.is_role({'batch': batch}):         # S112 AUDITFEED: a role reading answers the audit notes it was read against
        import qreadaudit
        qreadaudit.ensure(c)
        qreadaudit.sweep(c)
    c.close()
    return {'parsed': len(blocks), 'skipped': skipped, 'names': nn, 'bad_names': nb, 'listing': listing, 'patterns': len(pats), 'weaker': weaker}


def unit_answer(uid, path=None):
    """the BEST stored answer of a unit as a dict, or None (S111 READBEST: qreadbest.py, not the newest)"""
    c = open_ro(path)
    if c is None:
        return None
    try:
        r = qreadbest.best_row(c, uid)
    finally:
        c.close()
    return {k: r[k] for k in ('purpose', 'confidence', 'model', 'batch')} if r else None


def read_line(uid, path=None):
    a = unit_answer(uid, path)
    if not a:
        return None
    return 'read: %s (%s, %s, %s)' % (a['purpose'], a['confidence'], a['model'] or '?', a['batch'] or '?')


def proposed_names(lo, hi, path=None):
    """{func: (name, confidence)} newest proposal per function between lo and hi"""
    c = open_ro(path)
    if c is None:
        return {}
    try:
        out = {}
        for f, n, cf in c.execute('select func,name,confidence from name_read where func between ? and ? order by id', (lo, hi)):
            out[f] = (n, cf)
        return out
    finally:
        c.close()


# ---------------------------------------------------------------- pick
def is_copier(label):
    s = (label or '').lower()
    return any(w in s for w in COPIER_WORDS)


def pick_feed(n, outdir, ctx=None, feed=None, units=None, path=None):
    """-> [(unit_id, sites, [(func, name_or_None, sites)], bytes)] ranked; writes sheets + batch.txt when outdir"""
    import qfeedseen
    import qsheet
    fc = feed or qfeedseen.open_db()
    uc = units or qunits.open_units()
    ctx = ctx or qsheet.Ctx()
    answered = set()
    rc = open_ro(path)
    if rc is not None:
        answered = {r[0] for r in rc.execute('select distinct unit_id from unit_read')}
        rc.close()
    big = {r[0] for r in uc.execute('select unit_id from unit where n_funcs>=3')}
    uof = dict(uc.execute('select func,unit_id from units'))
    per = collections.defaultdict(lambda: collections.defaultdict(set))     # unit -> func -> {(file,line)}
    for f, fl, ln in fc.execute('select func,file,line from writers where func<>0'):
        u = uof.get(f)
        if u is None or u not in big or u in answered or is_copier(ctx.label(f)):
            continue
        per[u][f].add((fl, ln))
    rank = []
    for u, fs in per.items():
        sites = set()
        for v in fs.values():
            sites |= v
        rank.append((u, len(sites), sorted(((f, ctx.label(f), len(v)) for f, v in fs.items()), key=lambda x: (-x[2], x[0]))))
    rank.sort(key=lambda r: (-r[1], r[0]))
    rank = rank[:n]
    res = []
    if outdir:
        os.makedirs(outdir, exist_ok=True)
    if outdir:
        ctx.hooks()
    for u, sites, fs in rank:
        nbytes = 0
        if outdir:
            text, fl = qsheet.build(ctx, u, earlier=False)       # a reader's sheet: no earlier reading (S111 FOLD)
            nbytes = fl['bytes']
            with open(os.path.join(outdir, '%d.txt' % u), 'w', encoding='utf-8') as fh:
                fh.write(text)
        res.append((u, sites, fs, nbytes))
    if outdir:
        with open(os.path.join(outdir, 'batch.txt'), 'w', encoding='utf-8') as fh:
            for u, sites, fs, b in res:
                top = ' '.join('%s(%d)' % (nm or 'sub_%08X' % f, k) for f, nm, k in fs[:4])
                fh.write('%d.txt\tunit %d\t%d read sites\t%d B\t%s\n' % (u, u, sites, b, top))
        import qbatches                                          # S112 BATCHSPLIT: batch_list_NN by count and bytes
        qbatches.write_lists(outdir, [('%d.txt\tunit %d\t%d read sites\t%d B\t%s' % (u, u, sites, b, ' '.join('%s(%d)' % (nm or 'sub_%08X' % f, k) for f, nm, k in fs[:4])), b)
                                      for u, sites, fs, b in res])
    return res


# ---------------------------------------------------------------- show / stats
def resolve_unit(arg):
    uc = qunits.open_units()
    if re.fullmatch(r'\d{1,6}', arg):
        return int(arg)
    a = qnames.parse_addr(arg)
    if a is None:
        raise ReadError('q read show takes a unit id (decimal) or a function address, not %r' % arg)
    r = uc.execute('select unit_id from units where func=?', (a,)).fetchone()
    if not r:
        o = qnames.owner(qnames.ro(qnames.INDEX_DB), a)
        r = uc.execute('select unit_id from units where func=?', (o,)).fetchone() if o else None
    if not r:
        raise ReadError('%s is not inside a unit' % arg)
    return r[0]


def show(arg, path=None, out=print):
    c = open_ro(path)
    if c is None:
        out('nothing stored yet (%s)' % (path or READ_DB))
        return
    if not arg:
        for u, b in sorted(qreadbest.best_rows(c).items()):
            out('unit %d  %d answer(s)  best: %s  %s' % (u, b['n'], b['confidence'], (b['purpose'] or '')[:100]))
        return
    uid = int(arg) if isinstance(arg, int) else resolve_unit(arg)
    ranked_rows = qreadbest.ranked(qreadbest.rows(c, uid))         # best first (qreadbest.py), not newest first
    rows = [(r['id'], r['purpose'], r['confidence'], r['because'], r['missing'], r['listing_needed'], r['batch'], r['model'], r['when_'], r['system'], r['fun'])
            for r in ranked_rows]
    import qtriage          # S115 TRIAGE: the labels the relevance triage gave the unit (unrelated = never read deep for that system)
    if not rows:
        out('unit %d: no stored answer' % uid)
        for x in qtriage.show_lines(uid, c):
            out(x)
        return
    for k, (i, p, cf, bc, ms, ln, b, m, w, sy, fu) in enumerate(rows):
        out('unit %d  %s  model %s  batch %s%s' % (uid, w, m or '?', b or '?', '  [BEST: the reading maps use]' if k == 0 and len(rows) > 1 else ''))
        out('  trust: %s' % qreadbest.trust(ranked_rows[k]))
        out('  purpose: %s (%s)' % (p, cf))
        out('  system: %s   fun: %s' % (sy or '(not stated)', fu or '(none)'))
        out('  because: %s' % bc)
        out('  missing: %s   listing needed: %s' % (ms, 'yes' if ln else 'no'))
        if k == 0:
            import qsettled      # S111 GAPCLOSE: a live [C] claim on a function of the unit denies the reading
            for x in qsettled.reading_flags(uid, p):
                out(x)
    for x in qtriage.show_lines(uid, c):
        out(x)
    for f, n, ev, cf, m, b in c.execute('select func,name,evidence,confidence,model,batch from name_read where unit_id=? order by id desc', (uid,)):
        out('  name sub_%08X -> %s [r:%s] | %s | %s %s' % (f, n, cf, ev, m or '?', b or '?'))
    import qreadverify      # VERIFYMARK: what a probe confirmed or refuted
    for x in qreadverify.show_lines(uid, path):
        out(x)
    if path is None:        # S111 OURSFOR: the sites of OUR code that depend on this unit (the real store only: a fixture store has no game index)
        import qoursfor
        for x in qoursfor.show_lines('unit:%d' % uid):
            out(x)
    out(CANDIDATE)


def stats(path=None, units=None, out=print):
    c = open_ro(path)
    uc = units or qunits.open_units()
    big = {r[0] for r in uc.execute('select unit_id from unit where n_funcs>=3')}
    if c is None:
        out('nothing stored yet')
        return
    best = qreadbest.best_rows(c)
    latest = {u: (b['confidence'], b['listing_needed']) for u, b in best.items()}
    mine = {u: v for u, v in latest.items() if u in big}
    by = collections.Counter(v[0] for v in mine.values())
    out('units read: %d of %d with >= 3 functions (%d answered in all, %d answers stored); by confidence: %s' %
        (len(mine), len(big), len(latest), c.execute('select count(*) from unit_read').fetchone()[0],
         ' '.join('%s %d' % (k, by.get(k, 0)) for k in CONFS)))
    bys = collections.Counter(best[u]['system'] or '(no system yet)' for u in mine)
    out('units per system (best answer, units with >= 3 functions): %s' %
        (' '.join('%s %d' % (k, bys[k]) for k in list(SYSTEMS) + sorted(k for k in bys if k not in SYSTEMS and k != '(no system yet)') + ['(no system yet)'] if bys.get(k)) or 'none'))
    nb = collections.Counter(r[0] for r in c.execute('select confidence from name_read'))
    out('names proposed: %d (%s)' % (sum(nb.values()), ' '.join('%s %d' % (k, nb.get(k, 0)) for k in CONFS)))
    out('needing the listing: %d of %d answered units (%.0f%%)' % (sum(v[1] for v in latest.values()), len(latest),
                                                                  100.0 * sum(v[1] for v in latest.values()) / max(1, len(latest))))
    pats = collections.Counter()
    first = {}
    for (t,) in c.execute('select text from pattern_read order by id'):
        k = re.sub(r'\s+', ' ', t.lower()).strip()
        pats[k] += 1
        first.setdefault(k, t)
    out('patterns (deduped by text, %d): ' % len(pats))
    for k, n in pats.most_common():
        out('  x%d %s' % (n, first[k]))
    out(CANDIDATE)


def main(argv):
    if not argv:
        print(__doc__)
        return 2
    cmd, rest = argv[0], argv[1:]

    def opt(flag, default=None):
        return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else default
    if cmd == 'pick' and '--roles' in rest:      # S112 UNITROLE: one role sheet per big member unit, built from its stored readings (qreadrole.py)
        import qreadrole
        return qreadrole.main(rest)
    if cmd == 'audit-notes':     # S112 AUDITFEED: the PARTLY / WRONG grades of the blind audits, fed back to the next role sheet (qreadaudit.py)
        import qreadaudit
        return qreadaudit.main(rest)
    if cmd == 'store-ours':      # S111 OURSSHEET: an ours-labeller answer into the reading store of OUR functions (qourssheet.py)
        import qourssheet
        return qourssheet.main_store(rest)
    if cmd == 'issued':      # S112 DEEPINFER: back-fill the deep sheets a pick wrote earlier (qreadissued.py)
        import qreadissued
        return qreadissued.main(rest)
    if cmd == 'open':        # S111 R100OPEN: the open lists of every stored system page, numbered, folded, kinded, with a status store
        import qreadopen
        return qreadopen.main(rest)
    if cmd == 'curiosities':
        import qcurios
        return qcurios.main(rest)
    if cmd == 'coverage':               # S111 COVREPORT: the game functions probes read raw that no stored page holds (tools/q/qreadcoverage.py)
        import qreadcoverage
        return qreadcoverage.main(rest)
    if cmd in ('members', 'unit'):      # S111 PAGEUNITS: a page's member units and the reverse lookup
        import qreadmembers
        return qreadmembers.main(cmd, rest)
    if cmd in ('system', 'systems', 'store-system') or (cmd == 'pick' and '--reread' in rest):
        import qreadsys
        return qreadsys.main(cmd, rest)
    if cmd == 'page-build':      # S111 PRERUN: the page built mechanically from what is new since the stored page (qreadnew.py)
        import qreadnew
        return qreadnew.main(rest)
    if cmd == 'pick' and '--unseen' in rest:       # S112 PICKUNSEEN: the functions no reading cites, whole, on code-first sheets (qreadunseen.py)
        import qreadunseen
        return qreadunseen.main(rest)
    if (cmd == 'pick' and '--unread' in rest) or cmd == 'tool-read':       # S112 READ100: the member units no code reading covers (qreadunread.py)
        import qreadunread
        return qreadunread.main(cmd, rest)
    if cmd == 'pick' and '--weak' in rest:       # S111 DEEPEN: the weakest member units of a page prefix, sheets in batches of 20 (qreadweak.py)
        import qreadweak
        return qreadweak.main(rest)
    if cmd == 'pick' and ('--units' in rest or '--no-page' in rest):       # S111 PICKUNITS: sheets of named / on-no-page units that are already read
        import qreadunits
        try:
            return qreadunits.main(rest)
        except ValueError as e:
            raise ReadError(str(e))
    if cmd == 'pick' and ('--from' in rest or '--callers-of' in rest):
        import qreadfrom
        try:
            return qreadfrom.main(rest)
        except ValueError as e:
            raise ReadError(str(e))
    if cmd == 'pick' and '--all' in rest:
        import qreadpick
        try:
            return qreadpick.main(rest)
        except ValueError as e:
            raise ReadError(str(e))
    if cmd == 'pick':
        if '--feed' not in rest:
            raise ReadError('q read pick needs --feed, --all or --reread')
        res = pick_feed(int(opt('--n', 30)), opt('--out'))
        for u, sites, fs, b in res:
            print('unit %d  %d read sites  %d B  %s' % (u, sites, b, ' '.join('%s(%d)' % (nm or 'sub_%08X' % f, k) for f, nm, k in fs[:4])))
        print('batch: %d units, %d bytes total%s' % (len(res), sum(r[3] for r in res), ' -> ' + opt('--out') if opt('--out') else ''))
        return 0
    if cmd == 'store':
        pos = [x for i, x in enumerate(rest) if not x.startswith('--') and (i == 0 or not rest[i - 1].startswith('--'))]
        if not pos:
            raise ReadError('q read store ANSWER_FILE [--batch NAME] [--model NAME]')
        with open(pos[0], encoding='utf-8', errors='replace') as fh:
            text = fh.read()
        import qreadguard      # S111 READGUARD: a batch whose `system:` choices look decided by a rule is refused, nothing stored
        import qreadshader     # S112 SHADERREAD2: the shader store has its own guard (pages the sheet reaches, template skeleton), not the CPU-unit render rule
        blks = parse_answer(text)[0]
        if qreadshader.is_shader_db(opt('--db')):
            refused, glines = qreadshader.check(text, blks)
        else:
            refused, glines = qreadguard.check(blks, qreadguard.sheet_systems(), qreadguard.gpu_evidence([b['unit_id'] for b in blks if (b.get('system') or '').startswith('render100_')]))
        print('\n'.join(glines))
        if refused:
            return 1
        sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'shaders', 'shadermap'))
        import listing_lint      # S111 SHADERSHEETS review: rule 1, an answer that quotes a shader instruction is not the labeller's own words
        quoted = listing_lint.quoted_instructions(text) if qreadshader.is_shader_db(opt('--db')) else []     # the shader store only (a code reader's PPC `add r3, r4, r5` is not this)
        if quoted:
            print('REFUSED (rule 1): %d answer line(s) quote a shader instruction (lines %s): say what the shader does in your own words, by constant / '
                  'sampler names and register numbers only; nothing stored' % (len(quoted), ' '.join(map(str, quoted[:12]))))
            return 1
        import qreadrole       # S112 UNITROLE: --role stores the answer of a role sheet under the batch role_NAME (the unit's purpose, qreadbest.purpose_rule)
        if ('--role' in rest or '--deep' in rest):      # S112 PILOTGATE: batch 02+ of a folder whose pilot has no passing verdict is not stored (tools\harness\pilot_gate.py)
            sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'harness'))
            import pilot_gate
            why = pilot_gate.store_refusal(opt('--batch', ''))
            if why:
                print(why)
                return 1
        r = store(text, qreadrole.role_batch(opt('--batch', '')) if '--role' in rest else opt('--batch', ''), opt('--model', ''), opt('--db'), deep='--deep' in rest)      # S111 SHADERMAP: --db PATH = another store (out\harness\index\shader_read.s1.db); S112 READ100: --deep = every sheet of this answer carried the code (pick --decomp N / --unread)
        wk = r['weaker']
        print('blocks parsed %d, skipped %d; names stored %d (%d name lines unparsed); patterns %d%s' %
              (r['parsed'], len(r['skipped']), r['names'], r['bad_names'], r['patterns'],
               '; WARNING %d block(s) LOWER than the unit\'s best reading (maps keep the best, these only add rows): %s' %
               (len(wk), ' '.join('unit %d %s<%s(%s)' % x for x in wk[:12]) + (' ...' if len(wk) > 12 else '')) if wk else ''))
        for lb, why in r['skipped']:
            print('  SKIPPED "%s": %s' % (lb, why))
        print('listing needed: yes for %d unit(s)%s' % (len(r['listing']), ': ' + ' '.join(map(str, r['listing'])) if r['listing'] else ''))
        return 0
    if cmd == 'check':      # S112 READCHECK: the numbers a reading states looked up in its unit's [C tool] facts (qreadcheck.py)
        import qreadcheck
        try:
            return qreadcheck.main(rest)
        except qreadcheck.CheckError as e:
            raise ReadError(str(e))
    if cmd == 'claims':
        import qreadclaim      # VERIFYMECH: the claims of every reading checked against the index (claim_read)
        return qreadclaim.main(rest)
    if cmd == 'verify':
        import qreadverify
        return qreadverify.main(rest)
    if cmd == 'show':
        import qblind
        if qblind.on():     # S112 SHEETFIX: the whole answer is stored readings
            print(qblind.withheld('the stored readings of q read show'))
            return 0
        show(rest[0] if rest else None)
        return 0
    if cmd == 'stats':
        stats()
        return 0
    raise ReadError('q read: pick | store | verify | claims | show | stats | system | systems | store-system | members | unit | open | coverage | curiosities')


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except (ReadError, qnames.NamesError) as e:
        print('q: %s' % e, file=sys.stderr)
        sys.exit(2)
