r"""qoursdb (S111 OURS100 lane C): the store of OUR renderer functions, their decision sites and call edges.

    out\harness\index\ours.s1.db      (of the checkout asked; per file: size + mtime stamp, plus the stamps of a split part's includer chain)
      fn(file, name, start, end, lines, class, why, family, rank, ret, vk, guest, look)    one row per function (overloads merged, lines summed)
      site(file, name, line, end, kind, text, roots, cites, verdict, cstart)               one row per decision site; kind = state | pick | const | order |
                                                                                           sampler | namecmp | pred (inherited) | D1.. E1.. F1.. (q assume)
      edge(file, name, callee, in_cond, line)                                             our call edges by the qpairs_rel._CALLEE text rule
      enum(file, name)                                                                    enum names (the predicate rule's return types)
      files(rel, stamp, deps), meta(key, value)
`family`, `rank` and `verdict` are left NULL here: lane R (reach / rank) and the probes that settle a site write them.

The per-file pass (sites, edges, function facts) runs only for changed files. The class column is cheap and global (it joins the pairs table
of `q pairs`, whose update runs first, and the predicate rule crosses files), so it is recomputed from the stored rows on every open.
Rules: tools\q\qoursclass.py + tools\q\ours_class_rules.toml.   `--ref REF` builds the same store from `git archive REF` in a temp folder.
CLI: py tools\q\qoursdb.py [--root DIR] [--ref REF] [--rebuild]    builds / refreshes and prints the counts.
"""
import argparse
import bisect
import contextlib
import io
import json
import os
import shutil
import sqlite3
import subprocess
import sys
import tarfile
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
for _p in (HERE, os.path.join(HERE, '..', 'split')):
    if _p not in sys.path:
        sys.path.insert(0, _p)

ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
SCHEMA = '1'
PRECISE = ('comment', 'code', 'claim', 'seam-why')
REL_ORDER = {'MIRRORS': 0, 'WATCHES': 1, 'CITES': 2}


class OursDbError(Exception):
    pass


def db_path(root):
    return os.path.join(root, 'out', 'harness', 'index', 'ours.s%s.db' % SCHEMA)


SQL = """CREATE TABLE IF NOT EXISTS meta(key TEXT PRIMARY KEY, value TEXT);
CREATE TABLE IF NOT EXISTS files(rel TEXT PRIMARY KEY, stamp TEXT, deps TEXT);
CREATE TABLE IF NOT EXISTS fn(file TEXT, name TEXT, start INT, end INT, lines INT, class TEXT, why TEXT, family TEXT, rank INT,
                              ret TEXT, vk INT, guest TEXT, look INT, PRIMARY KEY(file, name));
CREATE TABLE IF NOT EXISTS site(file TEXT, name TEXT, line INT, end INT, kind TEXT, text TEXT, roots TEXT, cites TEXT, verdict TEXT, cstart INT);
CREATE TABLE IF NOT EXISTS edge(file TEXT, name TEXT, callee TEXT, in_cond INT, line INT);
CREATE TABLE IF NOT EXISTS enum(file TEXT, name TEXT);
CREATE INDEX IF NOT EXISTS site_fn ON site(file, name);
CREATE INDEX IF NOT EXISTS edge_fn ON edge(file, name);
CREATE INDEX IF NOT EXISTS fn_name ON fn(name);"""


def _code_stamp():
    import qcodestamp
    return '%s code %s' % (SCHEMA, qcodestamp.stamp('qoursdb.py', 'qoursclass.py', 'ours_class_rules.toml', 'qassume_rules.py', 'qsym.py', 'qpairs_rel.py',
                                                   'qpairs.py', '../split/read_unit.py'))


def _read(root, rel):
    try:
        with open(os.path.join(root, rel), 'rb') as f:
            return f.read()
    except OSError:
        return None


def scan_file(root, rel, rules):
    """-> (fns, sites, edges, enums) of one file"""
    import qassume_rules as R
    import qoursclass
    import qsym
    src = qsym.Src(root, rel)
    if not src.text:
        return [], [], [], []
    v = R.View(src)
    facts = qoursclass.fn_facts(v, rules)
    if rel.endswith('.glsl'):
        sites, edges = [], []
    else:
        sites, edges = qoursclass.scan_view(v, rules, facts)
    enums = sorted({sp['name'].split('::')[-1] for sp in src.spans if sp['kind'] == 'enum' and sp['name']})
    return list(facts.values()), sites, edges, enums


def _pairs(root):
    """-> ({file: sorted [(line, game, off)]} precise rows, {(file, name): (best rel, game)})"""
    import qpairs
    pcon, _info = qpairs.update(root)
    by_file, best = {}, {}
    for r in pcon.execute('SELECT file, ours, kind, line, game, off, src, rel FROM pairs'):
        if r['src'] not in PRECISE:
            continue
        by_file.setdefault(r['file'], []).append((r['line'], r['game'], r['off']))
        if r['kind'] == 'func':
            k = (r['file'], r['ours'])
            if k not in best or REL_ORDER.get(r['rel'], 9) < REL_ORDER.get(best[k][0], 9):
                best[k] = (r['rel'], r['game'])
    for v in by_file.values():
        v.sort()
    pcon.close()
    return by_file, best


def refresh(root, force=False, log=None):
    """bring ours.s1.db of `root` up to date; -> (connection, info)"""
    import qoursclass
    import qpairs
    import qsym
    import read_unit
    rules = qoursclass.Rules()
    path = db_path(root)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if force and os.path.exists(path):
        os.remove(path)
    if not force:
        import qcontent     # S115 QTAIL: a worktree without the store starts from main's copy; the per-file stamps rescan only what differs
        qcontent.seed(root, path)
    con = sqlite3.connect(path, timeout=60)
    con.row_factory = sqlite3.Row
    con.executescript(SQL)
    stamp = _code_stamp()
    m = {r['key']: r['value'] for r in con.execute('SELECT key, value FROM meta')}
    if m.get('schema') != stamp:
        con.executescript('DELETE FROM fn; DELETE FROM site; DELETE FROM edge; DELETE FROM enum; DELETE FROM files; DELETE FROM meta;')
    qsym._INCLUDER.clear()
    read_unit._DIR_MARKS.clear()
    now = {rel: st for rel, st in qpairs._walk(root).items() if qoursclass.in_scope(rel, rules)}
    have = {r['rel']: (r['stamp'], r['deps']) for r in con.execute('SELECT rel, stamp, deps FROM files')}
    changed = set()
    for rel, st in now.items():
        old = have.get(rel)
        if old is None or old[0] != st:
            changed.add(rel)
        elif any(qpairs._stamp(os.path.join(root, d)) != s for d, s in json.loads(old[1] or '{}').items()):
            changed.add(rel)
    gone = set(have) - set(now)
    scanned = 0
    with con:
        for rel in sorted(gone | changed):
            for t in ('fn', 'site', 'edge', 'enum'):
                con.execute('DELETE FROM %s WHERE file = ?' % t, (rel,))
            con.execute('DELETE FROM files WHERE rel = ?', (rel,))
        for rel in sorted(changed):
            try:
                fns, sites, edges, enums = scan_file(root, rel, rules)
            except (OSError, ValueError) as e:
                if log:
                    log('ours: %s skipped: %s' % (rel, e))
                continue
            chain = qpairs._chain(root, rel)
            deps = {d: qpairs._stamp(os.path.join(root, d)) for d in chain}
            con.executemany('INSERT OR REPLACE INTO fn(file, name, start, end, lines, ret, vk, guest, look) VALUES(?,?,?,?,?,?,?,?,?)',
                            [(rel, f['name'], f['start'], f['end'], f['lines'], f['ret'], int(f['vk']), f['guest'], int(f['look'])) for f in fns])
            con.executemany('INSERT INTO site(file, name, line, end, kind, text, roots, cites, cstart) VALUES(?,?,?,?,?,?,?,?,?)',
                            [(rel, s['name'], s['line'], s['end'], s['kind'], s['text'], json.dumps(s['roots']), '[]', s['cstart']) for s in sites])
            con.executemany('INSERT INTO edge VALUES(?,?,?,?,?)', [(rel, n, c, ic, ln) for n, c, ic, ln in edges])
            con.executemany('INSERT INTO enum VALUES(?,?)', [(rel, e) for e in enums])
            con.execute('INSERT OR REPLACE INTO files VALUES(?,?,?)', (rel, now[rel], json.dumps(deps)))
            scanned += 1
        con.execute("INSERT OR REPLACE INTO meta VALUES('schema', ?)", (stamp,))
    classify(con, root, rules)
    return con, {'root': root, 'scanned': scanned, 'removed': len(gone), 'files': len(now)}


def classify(con, root, rules):
    """the cites of every site (pairs rows near it) and the class of every function (qoursclass.classify_rows); written back to the store"""
    import qoursclass
    by_file, rel_best = _pairs(root)
    cut = qoursclass.PLANT == 'no_cite'
    sites_by = {}
    upd = []
    con.execute("DELETE FROM site WHERE kind = 'pred'")
    for r in con.execute('SELECT rowid, * FROM site ORDER BY file, name, line'):
        d = dict(r)
        d['roots'] = json.loads(d['roots'] or '[]')
        lst = by_file.get(d['file'], [])
        lo, hi = min(d['cstart'], d['line'] - 3), d['end'] + 3
        i = bisect.bisect_left(lst, (lo, '', ''))
        cites = []
        while not cut and i < len(lst) and lst[i][0] <= hi:
            g = lst[i]
            c = '0x%s%s' % (g[1], '+0x' + g[2] if g[2] else '')
            if c not in cites:
                cites.append(c)
            i += 1
        d['cites'] = cites
        upd.append((json.dumps(cites), d['rowid']))
        sites_by.setdefault((d['file'], d['name']), []).append(d)
    con.executemany('UPDATE site SET cites = ? WHERE rowid = ?', upd)
    cites_by = {k: [i for i, s in enumerate(v) if s['cites'] and s['kind'] in qoursclass.SIGNALS] for k, v in sites_by.items()}
    fns = [dict(r) for r in con.execute('SELECT file, name, lines, ret, vk, guest, look, start FROM fn')]
    edges = [(r['file'], r['name'], r['callee'], r['in_cond']) for r in con.execute('SELECT file, name, callee, in_cond FROM edge WHERE in_cond = 1')]
    enums = {r[0] for r in con.execute('SELECT name FROM enum')}
    res = qoursclass.classify_rows(fns, sites_by, rel_best, cites_by, edges, enums, rules)
    with con:
        con.executemany('UPDATE fn SET class = ?, why = ? WHERE file = ? AND name = ?', [(c, w, f, n) for (f, n), (c, w) in res.items()])
        con.executemany("INSERT INTO site(file, name, line, end, kind, text, roots, cites, cstart) VALUES(?,?,?,?,'pred',?,'[]','[]',?)",
                        [(f['file'], f['name'], f['start'], f['start'], w, f['start']) for f in fns
                         for (c, w) in [res[(f['file'], f['name'])]] if w.startswith('predicate')])


# ---------------------------------------------------------------------------------------------------------------- the tree at a ref

def extract_ref(root, ref, dest, prefixes):
    if ref.startswith('-'):
        raise OursDbError('--ref %r: a REF starting with - would reach git as an option' % ref)

    def git(*args):
        p = subprocess.run(['git', '-C', root] + list(args), capture_output=True, timeout=300)
        if p.returncode:
            raise OursDbError('git %s: %s' % (' '.join(args[:3]), p.stderr.decode('utf-8', 'replace').strip()[:200]))
        return p.stdout
    names = git('ls-tree', '--name-only', ref, 'src/').decode('utf-8', 'replace').split()
    tops = [n for n in names if n.startswith(tuple(prefixes))]
    extra = [d for d in ('db/claims', 'db/seams') if git('ls-tree', '--name-only', ref, d + '/').strip()]
    data = git('archive', '--format=tar', ref, '--', *(tops + extra))
    with tarfile.open(fileobj=io.BytesIO(data)) as tf:
        try:
            tf.extractall(dest, filter='data')
        except TypeError:
            tf.extractall(dest)


@contextlib.contextmanager
def opened(root=None, ref=None, rebuild=False):
    """with opened(root, ref) as (con, info): the store of the working tree, or of `ref` (a temp tree, removed on exit)"""
    import qoursclass
    root = os.path.abspath(root) if root else ROOT
    tmp = None
    try:
        if ref:
            tmp = tempfile.mkdtemp(prefix='qours_')
            extract_ref(root, ref, tmp, qoursclass.Rules().prefixes)
            root = tmp
        con, info = refresh(root, force=rebuild)
        try:
            yield con, info
        finally:
            con.close()
    finally:
        if tmp:
            shutil.rmtree(tmp, ignore_errors=True)


def main(argv=None):
    ap = argparse.ArgumentParser(prog='qoursdb', description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--root', default=None)
    ap.add_argument('--ref', default=None)
    ap.add_argument('--rebuild', action='store_true')
    a = ap.parse_args(sys.argv[1:] if argv is None else argv)
    try:
        with opened(a.root, a.ref, a.rebuild) as (con, info):
            n = lambda t: con.execute('SELECT COUNT(*) FROM %s' % t).fetchone()[0]
            print('ours.s%s.db: %d files (%d scanned, %d removed), %d functions, %d sites, %d edges' % (SCHEMA, info['files'], info['scanned'], info['removed'], n('fn'), n('site'), n('edge')))
    except OursDbError as e:
        print('qoursdb: %s' % e, file=sys.stderr)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main())
