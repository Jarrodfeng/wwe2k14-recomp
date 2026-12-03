r"""S112 FACTINCR: the library index (out\harness\index\fact.db, tools\q\qfact.py) updated INCREMENTALLY: only the sources whose fingerprint changed are re-chunked.

Why: qfact rebuilt the whole index inline whenever any doc / note / db / store file changed (37 inline rebuilds, ~4 minutes, in one session's agents), and notes
change all the time while a probe must find a note lodged minutes ago. The result is IDENTICAL to a full rebuild (tools\q\qfactincr_selftest.py compares the rows).

    fact.db keeps a `sources(kind, file, fp)` table (fp = qfact.fingerprint: size|mtime_ns of the file, then of the files its rows also read (qfact.deps); the
    same thing qfact.signature folds in) and meta `codekey` (qfact.code_key(): VERSION plus the stamp of the code that builds it and of every module whose chunk
    code it runs). On a stale call, qfact.connect asks old_fingerprints(con): the stored table when the stored codekey equals the current one (a code change is
    a full rebuild, never an update), else None. update() then
      1. copies the newest complete fact.db to the usual per-process tmp (the reader-race rule is unchanged: nobody ever writes a file a reader holds) and reads
         its baseline (old_fingerprints) from THAT copy (FACTINCR review: another process can publish an older build over the file between connect's read
         and the copy; a baseline read before the copy then skips the sources the copy holds stale, under a current signature, for good),
      2. in ONE transaction drops the rows of every changed / removed source (chunks, the contentless fts rows, names, mentions) and re-adds the changed / new ones
         through qfact.index_source (the same function the full build runs, so a source gives the same rows either way),
      3. rewrites meta (signature, built, counts) and publishes with qpublish.publish like a full build.
    Chunk ids of an updated index are not those of a full rebuild (new rows take the next free ids); nothing reads an id except the join to fts inside one index.
    Any failure raises and qfact.connect falls back to the full build.
"""
import json
import os
import shutil
import sqlite3
import time

import qpublish


def old_fingerprints(con):
    """{(kind, file): fp} stored in an open index, or None when it cannot be updated (no sources table, or built by other code)"""
    try:
        code = con.execute("SELECT value FROM meta WHERE key = 'codekey'").fetchone()
        import qfact
        if not code or code[0] != qfact.code_key():
            return None
        return {(k, f): fp for k, f, fp in con.execute('SELECT kind, file, fp FROM sources')}
    except sqlite3.Error:
        return None


def _drop(con, kind, rel):
    """remove every row one source produced; fts is contentless, so each row is deleted with the exact values it was inserted with"""
    import qfact
    for cid, heading, text in con.execute('SELECT id, heading, text FROM chunks WHERE kind = ? AND file = ?', (kind, rel)).fetchall():
        con.execute("INSERT INTO fts(fts, rowid, heading, body) VALUES ('delete', ?, ?, ?)",
                    (cid, heading + ' ' + ' '.join(qfact._addr_tokens(heading)), text + ' ' + ' '.join(qfact._addr_tokens(text))))
    con.execute('DELETE FROM chunks WHERE kind = ? AND file = ?', (kind, rel))
    con.execute('DELETE FROM mentions WHERE kind = ? AND file = ?', (kind, rel))
    if kind == 'db':
        con.execute('DELETE FROM names WHERE file = ?', (os.path.basename(rel),))
    con.execute('DELETE FROM sources WHERE kind = ? AND file = ?', (kind, rel))


def _copy(qfact, src, tmp):
    """the first complete copy of the index that still exists (`src`, then qpublish.copies: a name can be promoted or removed by another process
    after connect opened it) -> tmp"""
    for cand in dict.fromkeys([src] + qpublish.copies(qfact.INDEX)):
        try:
            shutil.copyfile(cand, tmp)
            return
        except FileNotFoundError:
            continue
    raise OSError('no complete copy of the library index left to update')


def update(qfact, src, files, sig):
    """-> (seconds, the path to read): the index `src` (or a newer complete copy) brought up to date with `files` and published. Raises when it cannot
    (the caller builds in full)."""
    t0 = time.time()
    path = qfact.INDEX
    os.makedirs(os.path.dirname(path), exist_ok=True)
    for stale in qfact._tmps(path):   # leftovers of crashed or locked builds (as build)
        try:
            if time.time() - os.path.getmtime(stale) > qfact.TMP_OLD_S:
                os.remove(stale)
        except OSError:
            pass
    now = {}
    for kind, p in files:
        fp = qfact.fingerprint(p, kind)
        if fp is not None:
            now[(kind, os.path.relpath(p, qfact.ROOT))] = (p, fp)
    tmp = f'{path}.{os.getpid()}.tmp'
    try:
        if os.path.exists(tmp):
            os.remove(tmp)
        _copy(qfact, src, tmp)
        con = sqlite3.connect(tmp, isolation_level=None)
        try:
            old = old_fingerprints(con)     # the baseline of the file edited here, never one read before the copy
            if old is None:
                raise ValueError('the copied index cannot be updated (no sources table, or built by other code)')
            gone = [k for k in old if k not in now]
            todo = [k for k in now if old.get(k) != now[k][1]]
            con.execute('PRAGMA journal_mode = OFF')     # a private copy: discarded whole on failure
            con.execute('PRAGMA synchronous = OFF')
            con.execute('BEGIN')
            for kind, rel in gone + todo:
                _drop(con, kind, rel)
            row = con.execute('SELECT MAX(id) FROM chunks').fetchone()
            cid = row[0] or 0

            def add(kind, rel, heading, line, body_lines):
                nonlocal cid
                cid += 1
                text = '\n'.join(body_lines)
                con.execute('INSERT INTO chunks VALUES (?,?,?,?,?,?)', (cid, kind, rel, heading, line, text))
                con.execute('INSERT INTO fts(rowid, heading, body) VALUES (?,?,?)',
                            (cid, heading + ' ' + ' '.join(qfact._addr_tokens(heading)), text + ' ' + ' '.join(qfact._addr_tokens(text))))
                return text

            for kind, rel in todo:
                p, fp = now[(kind, rel)]
                qfact.index_source(con, kind, p, add)
                con.execute('INSERT INTO sources VALUES (?,?,?)', (kind, rel, fp))
            have = dict(con.execute('SELECT kind, COUNT(*) FROM chunks GROUP BY kind').fetchall())
            counts = {k: have[k] for k, _, _ in qfact.SOURCES if k in have}    # the full build's order: SOURCES order
            for k, v in (('signature', sig), ('built', time.strftime('%Y-%m-%d %H:%M:%S')), ('counts', json.dumps(counts))):
                con.execute('INSERT OR REPLACE INTO meta VALUES (?,?)', (k, v))
            con.execute('COMMIT')
        finally:
            con.close()
        return time.time() - t0, qpublish.publish(tmp, path)
    finally:
        if os.path.exists(tmp):
            try:
                os.remove(tmp)
            except OSError:
                pass
