r"""S112 FACTINCR: the incremental library-index update gives the rows of a full rebuild.

    py -I tools\q\qfactincr_selftest.py [--keep]

A fixture root is made from real committed docs / db / claims (and the cached stores of the main checkout, when present); a full index is built; then, for each
mutation (note edited / added / removed, a claims store changed, a db file changed, a store json changed, nothing changed, code stamp changed) qfact.connect() runs
and the index it leaves is compared with a full build of the same inputs: the chunks, names, mentions, meta counts and signature, the fts term table (fts5vocab) and
the ranked answer of a few queries (by file / heading / line, not by chunk id). Also checks that the update was incremental (qfact.build not called) except for the
code-stamp case (it must be called).

The review's twins (S112 FACTINCR review; each FAILED on the update as first built):
  (e2) every db name changed: the look-diff rows join those names (qlookdiff.fact_chunks -> qdrops.Join), so their source is re-chunked too
  (h)  an OLDER index is published over fact.db between the fingerprint read and the copy: the update takes its baseline from the copy it edits
  (i)  a db entry whose address is not hex keeps the entries after it (chunks and names)
  (j)  the code stamp names every module index_source / read_chunks import (their chunk code changes the rows)
  (k)  the read store's fingerprint moves with units.s1.db beside it (read_chunks joins it)
  each case: q route (qroute.DOC_CHUNKS_SQL) reads the doc sections in a full rebuild's order; its S111 `order by id` read must differ in some case"""
import ast
import inspect
import json
import os
import shutil
import sqlite3
import sys
import tempfile
import textwrap
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qfact  # noqa: E402

REPO = os.path.abspath(os.path.join(HERE, '..', '..'))
MAIN_INDEX = os.environ.get('FACTINCR_STORES', r'C:\Users\Jarrod\wwe2k14-recomp\out\harness\index')
STORES = ('clocks.s1.json', 'creates.s1.json', 'gates.s1.json', 'gamediff.s1.json')
FAILS = []
QUERIES = (['entrance'], ['particle', 'cap'], ['8230C688'], ['zqincrword'], ['clock', 'latch'], ['claim'])
BY_ID = "select kind, file, heading, line, text from chunks where kind in ('format','system','module') order by id"   # q route's S111 read (the twin)


def doc_order(path, sql):
    c = sqlite3.connect(f'file:{path}?mode=ro', uri=True)
    try:
        return c.execute(sql).fetchall()
    finally:
        c.close()


def check(cond, msg, detail=''):
    print(('ok   ' if cond else 'FAIL ') + msg + ('' if cond or not detail else '\n     ' + str(detail)[:1500]))
    if not cond:
        FAILS.append(msg)


def make_fixture(root):
    for sub in ('docs/formats', 'docs/systems', 'docs/modules', 'db/claims', 'db/fields'):
        if os.path.isdir(os.path.join(REPO, sub)):
            shutil.copytree(os.path.join(REPO, sub), os.path.join(root, sub))
    for f in os.listdir(os.path.join(REPO, 'db')):
        if f.endswith('.json') and os.path.isfile(os.path.join(REPO, 'db', f)):
            shutil.copyfile(os.path.join(REPO, 'db', f), os.path.join(root, 'db', f))
    for f in sorted(os.listdir(REPO)):
        if f.startswith('SESSION') and f.endswith('_SUMMARY.md'):
            shutil.copyfile(os.path.join(REPO, f), os.path.join(root, f))
    os.makedirs(os.path.join(root, 'out', 'harness', 'index'), exist_ok=True)
    for f in STORES:
        p = os.path.join(MAIN_INDEX, f)
        if os.path.isfile(p):
            shutil.copyfile(p, os.path.join(root, 'out', 'harness', 'index', f))


def touch_text(v):
    """the first string in a json value gets a marker (a content change that keeps the structure)"""
    if isinstance(v, str):
        return v + ' zqincrword', True
    if isinstance(v, list):
        for i, x in enumerate(v):
            y, done = touch_text(x)
            if done:
                v[i] = y
                return v, True
    if isinstance(v, dict):
        for k in list(v):
            y, done = touch_text(v[k])
            if done:
                v[k] = y
                return v, True
    return v, False


def edit_json(path, key=None):
    with open(path, encoding='utf-8-sig') as f:
        d = json.load(f)
    if key:    # the first entry's field
        e = d[0] if isinstance(d, list) else d['functions'][0]
        e[key] = str(e.get(key, '')) + ' zqincrword'
    else:
        touch_text(d)
    time.sleep(0.02)
    with open(path, 'w', encoding='utf-8') as f:
        json.dump(d, f)


def first(root, sub, suffix):
    d = os.path.join(root, sub)
    return os.path.join(d, sorted(x for x in os.listdir(d) if x.endswith(suffix) and not x.startswith('_'))[0])


def dump(path):
    c = sqlite3.connect(f'file:{path}?mode=ro', uri=True)
    out = {}
    out['chunks'] = sorted(c.execute('SELECT kind, file, heading, line, text FROM chunks').fetchall())
    out['names'] = sorted(c.execute('SELECT addr, name, confidence, system, file, rank FROM names').fetchall(), key=repr)
    out['mentions'] = sorted(c.execute('SELECT addr, kind, file, heading, line FROM mentions').fetchall())
    out['sources'] = sorted(c.execute('SELECT kind, file, fp FROM sources').fetchall())
    meta = dict(c.execute('SELECT key, value FROM meta').fetchall())
    meta.pop('built', None)
    out['meta'] = meta
    c.execute("CREATE VIRTUAL TABLE temp.v USING fts5vocab('main', 'fts', 'row')")
    out['vocab'] = sorted(c.execute('SELECT term, doc, cnt FROM temp.v').fetchall())
    c.close()
    return out


def answers(path):
    c = sqlite3.connect(f'file:{path}?mode=ro', uri=True)
    c.row_factory = sqlite3.Row
    out = []
    for q in QUERIES:
        r = qfact.search(c, q, 50, None)
        out.append((q, r['n_matches'] if 'n_matches' in r else 0, sorted((h['kind'], h['file'], h['heading'], h['line'], h['score']) for h in r['hits'])))
    c.close()
    return out


def compare(tag, got, want):
    d = dump(got)
    w = dump(want)
    for k in d:
        check(d[k] == w[k], f'{tag}: {k} identical to a full rebuild', f'{len(d[k])} vs {len(w[k])}')
    check(answers(got) == answers(want), f'{tag}: the ranked answers of {len(QUERIES)} queries are identical')


def main():
    keep = '--keep' in sys.argv
    tmp = tempfile.mkdtemp(prefix='factincr_')
    root = os.path.join(tmp, 'root')
    try:
        make_fixture(root)
        qfact.use_root(root)
        t = time.time()
        con, info = qfact.connect(rebuild=True)
        con.close()
        full_s = time.time() - t
        n = sqlite3.connect(qfact.INDEX).execute('SELECT COUNT(*) FROM chunks').fetchone()[0]
        print(f'fixture: {n} chunks, full rebuild {full_s:.2f} s')
        base = os.path.join(tmp, 'base.db')
        shutil.copyfile(qfact.INDEX, base)
        builds = []
        real_build = qfact.build

        def counting_build(*a, **k):
            builds.append(1)
            return real_build(*a, **k)
        qfact.build = counting_build

        sysdoc = first(root, 'docs/systems', '.md')
        fmtdoc = first(root, 'docs/formats', '.md')
        claim = first(root, 'db/claims', '.json')
        dbjson = first(root, 'db', '.json')
        store = next((os.path.join(root, 'out', 'harness', 'index', f) for f in STORES
                      if os.path.isfile(os.path.join(root, 'out', 'harness', 'index', f))), None)

        def a():
            with open(sysdoc, 'a', encoding='utf-8') as f:
                f.write('\n\n## zqincrword edited\n\nthe zqincrword section names 0x8230C688 and a_b\n')

        def b():
            with open(os.path.join(root, 'docs', 'systems', 'zz_new_note.md'), 'w', encoding='utf-8') as f:
                f.write('# Zz new\n\n## zqincrword added\n\nlodged now: sub_8230C688 zqincrword\n')

        def c():
            os.remove(fmtdoc)

        def d_claim():
            edit_json(claim)

        def d_db():
            edit_json(dbjson, 'summary')

        def d_names():
            time.sleep(0.02)
            for f in os.listdir(os.path.join(root, 'db')):
                p = os.path.join(root, 'db', f)
                if not (f.endswith('.json') and os.path.isfile(p)):
                    continue
                with open(p, encoding='utf-8-sig') as fh:
                    try:
                        d = json.load(fh)
                    except ValueError:
                        continue
                ents = d if isinstance(d, list) else (d.get('functions', []) if isinstance(d, dict) else [])
                for e in ents:
                    if isinstance(e, dict) and e.get('name'):
                        e['name'] = str(e['name']) + '_zqname'
                with open(p, 'w', encoding='utf-8') as fh:
                    json.dump(d, fh)

        cases = [('(a) one note edited', a), ('(b) one note added', b), ('(c) one note removed', c), ('(d) a claims store json changed', d_claim),
                 ('(e) a db json changed (names, mentions, chunks)', d_db), ('(e2) every db name changed (the look-diff rows join them)', d_names),
                 ('(f) nothing changed', lambda: None)]
        if store:
            cases.insert(4, (f'(d2) the store {os.path.basename(store)} changed', lambda: edit_json(store)))
        moved = []
        for tag, mutate in cases:
            shutil.copyfile(base, qfact.INDEX)
            for g in qfact._tmps(qfact.INDEX):
                os.remove(g)
            # the base must be what a rebuild of the unmutated inputs made: restore the inputs of the earlier cases first
            # (each case runs on a fresh copy of the fixture's files)
            snap = os.path.join(tmp, 'snap')
            shutil.copytree(root, snap)
            mutate()
            del builds[:]
            t = time.time()
            con, info = qfact.connect()
            con.close()
            inc_s = time.time() - t
            check(not builds, f'{tag}: updated without a full build ({inc_s:.2f} s; full {full_s:.2f} s)')
            ref = os.path.join(tmp, 'ref.db')
            files = qfact.source_files()
            real_build(ref, files, qfact.signature(files))
            compare(tag, qfact.INDEX, ref)
            import qroute
            check(doc_order(qfact.INDEX, qroute.DOC_CHUNKS_SQL) == doc_order(ref, qroute.DOC_CHUNKS_SQL), f"{tag}: q route reads the doc sections in a full rebuild's order")
            moved.append(doc_order(qfact.INDEX, BY_ID) != doc_order(ref, BY_ID))
            os.remove(ref)
            # put the inputs back
            shutil.rmtree(root)
            shutil.move(snap, root)
            os.utime(sysdoc)

        check(any(moved), "the cases move chunk ids: q route's S111 `order by id` read differs from a full rebuild (the order check above can fail)")

        # (h) another process publishes an OLDER build over fact.db after this one read its fingerprints and before it copies the file: the update must
        # take its baseline from the copy it edits, or a source that copy holds stale stays stale under a current signature (no later call re-chunks it)
        import qfactincr
        snap = os.path.join(tmp, 'snap')
        shutil.copytree(root, snap)
        a()
        con, _ = qfact.connect(rebuild=True)    # the note edit, indexed by a newer build
        con.close()
        b()                                     # then another source changes
        real_old = qfactincr.old_fingerprints
        swapped = []

        def late_publish(c):
            got = real_old(c)
            if not swapped:
                swapped.append(1)
                c.close()
                shutil.copyfile(base, qfact.INDEX)    # the older build lands over fact.db
            return got
        qfactincr.old_fingerprints = late_publish
        try:
            del builds[:]
            con, _ = qfact.connect()
            con.close()
        finally:
            qfactincr.old_fingerprints = real_old
        check(swapped and not builds, '(h) an older index published between the fingerprint read and the copy: updated without a full build')
        ref = os.path.join(tmp, 'ref.db')
        files = qfact.source_files()
        real_build(ref, files, qfact.signature(files))
        compare('(h) older index published mid-update', qfact.INDEX, ref)
        os.remove(ref)
        shutil.rmtree(root)
        shutil.move(snap, root)

        # (i) a db entry whose address is not hex (41 of them in today's db, e.g. camera.json 'camera +288 / +292 / +296 / +300') keeps the entries after it
        dbx = os.path.join(root, 'db', 'zz_nonhex.json')
        with open(dbx, 'w', encoding='utf-8') as f:
            json.dump([{'address': '0x82000010', 'name': 'zq_before'}, {'address': 'camera +16', 'name': 'zq_free'},
                       {'address': '0x82000020', 'name': 'zq_after'}], f)
        con, _ = qfact.connect()
        got_chunks = con.execute('SELECT COUNT(*) FROM chunks WHERE file = ?', (os.path.join('db', 'zz_nonhex.json'),)).fetchone()[0]
        got_names = sorted(r[0] for r in con.execute("SELECT name FROM names WHERE file = 'zz_nonhex.json'"))
        con.close()
        os.remove(dbx)
        check(got_chunks == 3 and got_names == ['zq_after', 'zq_before'], '(i) a non-hex db address keeps the entries after it (3 chunks, 2 names)',
              f'{got_chunks} chunks, names {got_names}')

        # (j) the code stamp names every module whose chunk code index_source / read_chunks run
        mods = set()
        for fn in (qfact.index_source, qfact.read_chunks):
            for node in ast.walk(ast.parse(textwrap.dedent(inspect.getsource(fn)))):
                if isinstance(node, ast.Import):
                    mods |= {x.name for x in node.names}
        key_src = inspect.getsource(qfact.code_key)
        missing = sorted(m for m in mods if f"'{m}.py'" not in key_src)
        check(mods and not missing, f'(j) the code stamp names the {len(mods)} chunk modules', f'missing: {missing}')

        # (k) the read store's rows join units.s1.db beside it: its fingerprint moves with that file
        dep = os.path.join(tmp, 'dep')
        os.makedirs(dep)
        rp, up = os.path.join(dep, 'read.s2.db'), os.path.join(dep, 'units.s1.db')
        for p in (rp, up):
            with open(p, 'w') as f:
                f.write('x')
        try:
            f1 = qfact.fingerprint(rp, 'read')
            time.sleep(0.02)
            with open(up, 'w') as f:
                f.write('xy')
            f2 = qfact.fingerprint(rp, 'read')
            ok = f1 is not None and f1 != f2
        except TypeError as e:
            ok, f1, f2 = False, repr(e), None
        check(ok, '(k) the read store fingerprint moves with units.s1.db', f'{f1} -> {f2}')

        # a changed code stamp is a full rebuild
        shutil.copyfile(base, qfact.INDEX)
        k = sqlite3.connect(qfact.INDEX)
        k.execute("UPDATE meta SET value = 'older code' WHERE key = 'codekey'")
        k.execute("UPDATE meta SET value = 'x' WHERE key = 'signature'")
        k.commit()
        k.close()
        del builds[:]
        con, info = qfact.connect()
        con.close()
        check(len(builds) == 1, '(g) a changed code stamp rebuilds in full')
        qfact.build = real_build
    finally:
        if not keep:
            shutil.rmtree(tmp, ignore_errors=True)
    print('FAILED: ' + '; '.join(FAILS) if FAILS else 'qfactincr_selftest: all ok')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
