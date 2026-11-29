r"""q feed --table FILE...: the feed rows of SEVERAL files in ONE run, from a cache keyed on the content of the files (S111 SHEETFAST).

`q feed FILE` builds the whole scene-feed table (every scope file, the field index, the struct keys) and prints one file's rows: ~13-18 s a call, so the
bridge's per-file call made `q ours sheet --queue` run for hours. This module is the bridge's one door to that table:

    q feed --table FILE [FILE ...]      the rows of those files, one line each: `file:line family reader addr result key evidence | writers top_writers`
                                        (the `q feed FILE` line without the observed-writer suffix line); `-- N rows` at the end.

The table is built ONCE per change of its inputs: out\harness\index\oursbridge_feed.s1.json holds the printed lines of EVERY scope file, keyed on
(the code stamp of qfeed.py / qfeedkey.py / qfeedseen.py / this file, the sha1 of each scope file's content, the field index's size + mtime). Any input
changed = the cache is rebuilt in the same one pass; a re-run with nothing changed reads the json only (< 1 s). Rows of a file that is not in the
scope print nothing (the same answer `q feed FILE` gives).
"""
import hashlib
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

SCHEMA = 1
NAME = 'oursbridge_feed.s%d.json' % SCHEMA


def line_of(r):
    """the `q feed FILE` row line (qfeedkey.run) without the observed-writer suffix line"""
    return '%s:%d %-12s %-10s %-22s %-9s %s %s | %s %s' % (
        r['file'], r['line'], r['family'], r['reader'], r['addr'], r['result'], r['key'] or r['route'] or '-', r['evidence'] or r['reason'],
        r['writers_n'] and ('writers %s' % r['writers_n']), r['top_writers']) + ('  [stream_only]' if r.get('stream_only') else '')


def input_stamp(qfeed, files):
    """code stamp + the content sha1 of every scope file + the field index's size / mtime"""
    import qcodestamp
    h = hashlib.sha1()
    h.update(qcodestamp.stamp('qfeed.py', 'qfeedkey.py', 'qfeedseen.py', 'qfeedspan.py', 'qfeedstream.py', 'qoursfeedtab.py').encode())
    import qfeedstream   # the includers decide the stream-only set: a change in any src file's guards changes the answer
    h.update('\n'.join(sorted(qfeedstream.stream_only_files(qfeed.ROOT))).encode())
    for p in files:
        try:
            with open(p, 'rb') as fh:
                h.update(hashlib.sha1(fh.read()).digest())
        except OSError:
            h.update(p.encode())
    try:
        st = os.stat(qfeed.DB)
        h.update(('%d:%d' % (st.st_size, st.st_mtime_ns)).encode())
    except OSError:
        h.update(b'nodb')
    return h.hexdigest()


def cache_path(qfeed):
    return os.path.join(os.path.dirname(qfeed.DB), NAME)


def build(qfeed, qfeedkey, files):
    """-> {rel file: [row lines]} of every scope file; None when the field index is missing"""
    W, ix = qfeedkey.load_index()
    if W is None:
        return None
    rows, sfiles, _p, _W = qfeed.collect(W)
    qfeedkey.key_rows(rows, sfiles, W, ix)
    out = {}
    for r in rows:
        out.setdefault(r['file'].replace('\\', '/'), []).append(line_of(r))
    return out


def table(qfeed=None, qfeedkey=None):
    """-> ({file: [lines]}, 'cache' | 'built'); None when the field index is missing"""
    if qfeed is None:
        import qfeed
    if qfeedkey is None:
        import qfeedkey
    files = qfeed.scope_files()
    key = input_stamp(qfeed, files)
    path = cache_path(qfeed)
    try:
        with open(path, encoding='utf-8') as fh:
            doc = json.load(fh)
        if doc.get('key') == key:
            return doc['files'], 'cache'
    except (OSError, ValueError, KeyError):
        pass
    got = build(qfeed, qfeedkey, files)
    if got is None:
        return None, 'built'
    try:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        tmp = path + '.tmp%d' % os.getpid()
        with open(tmp, 'w', encoding='utf-8', newline='\n') as fh:
            json.dump({'key': key, 'files': got}, fh)
        os.replace(tmp, path)
    except OSError:
        pass
    return got, 'built'


def run(where):
    """`q feed --table FILE...` -> exit code; the line shape of `q feed FILE`, one `-- N rows` total"""
    import qfeed
    import qfeedkey
    got, how = table(qfeed, qfeedkey)
    if got is None:
        print('q feed: no field index (py tools\\q\\q.py field build)', file=sys.stderr)
        return 2
    n = 0
    for w in where:
        fl = w.replace('\\', '/')
        for rel in sorted(got):
            if rel.endswith(fl):
                for ln in got[rel]:
                    print(ln)
                    n += 1
    print('-- %d rows' % n)
    print('(feed table: %s)' % how, file=sys.stderr)
    return 0
