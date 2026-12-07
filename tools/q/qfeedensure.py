r"""qfeedensure (S111 STRUCTWIDE2): out\feed\feed_keyed.tsv is scratch (tools\harness\tidy.py clears out\ at every session end and nothing else rebuilds it), so a reader
of it makes it when it is missing or stale (docs\LESSONS.md: "A tool that reads something under out\ rebuilds it when it is missing or stale").

    path = qfeedensure.ensure(root)       -> the table's path (this checkout's out\feed\feed_keyed.tsv), rebuilt through `q feed` (qfeedkey.py) first when needed

STALE  the table has no stamp file beside it (feed_keyed.tsv.stamp) or the stamp differs from now: the code stamp of the builders (qcodestamp.stamp of qfeed /
       qfeedkey / qfeedconst / qfeedwalk / qfeedseen) joined with a digest of the (path, size, mtime) of every src file the feed reads. A table the stamp vouches for is
       never rebuilt. The rebuild writes to a temp name and replaces the table, then writes the stamp; it prints ONE line on stderr.
A rebuild that cannot run (no field index) leaves the old table alone (or none: the caller falls back to the main checkout's copy) and says so."""
import hashlib
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

BUILDERS = ('qfeed.py', 'qfeedkey.py', 'qfeedconst.py', 'qfeedwalk.py', 'qfeedseen.py')
STAMP_SUFFIX = '.stamp'


def src_digest(root, files=None):
    """a digest of (relative path, size, mtime) of the src files"""
    if files is None:
        import qfieldstructs
        files = qfieldstructs.src_files(root)
    import qcontent     # S115 QTAIL: each file's bytes, not its mtime: equal src = equal stamp in every checkout (a fresh worktree reads main's table)
    h = hashlib.sha1()
    for p in files:
        s = qcontent.stamp(p)
        h.update(('%s|%s\n' % (os.path.relpath(p, root), s)).encode() if s else p.encode())
    return h.hexdigest()[:12]


def current_stamp(root, files=None, builders=BUILDERS):
    import qcodestamp
    return '%s %s' % (qcodestamp.stamp(*builders), src_digest(root, files))


def read_stamp(tsv):
    try:
        with open(tsv + STAMP_SUFFIX, encoding='utf-8') as f:
            return f.read().strip()
    except OSError:
        return None


def is_fresh(tsv, stamp):
    return os.path.exists(tsv) and read_stamp(tsv) == stamp


try:      # S112 QTIMELOG: a rebuild is noted in the call log (tools/q/qcalllog.py)
    from qcalllog import timed as _timed
except ImportError:
    def _timed(_name):
        return lambda f: f


@_timed('feed table')
def build_real(root, tsv):
    """run `q feed` (qfeedkey.py) of this checkout, writing the table to `tsv`; -> (ok, why)"""
    tmp = tsv + '.tmp'
    cmd = [sys.executable, '-I', os.path.join(root, 'tools', 'q', 'qfeedkey.py'), '--tsv', tmp]
    r = subprocess.run(cmd, cwd=root, capture_output=True, text=True, timeout=1500)
    if r.returncode != 0 or not os.path.exists(tmp):
        return False, (r.stderr or r.stdout or 'exit %d' % r.returncode).strip().splitlines()[-1:] or ['failed']
    os.replace(tmp, tsv)
    return True, ''


def ensure(root, tsv=None, builder=None, files=None, builders=BUILDERS, log=None):
    """-> (path, rebuilt seconds or None). `builder(root, tsv) -> (ok, why)` and `files` (the src files digested) are the planted twin's hooks"""
    tsv = tsv or os.path.join(root, 'out', 'feed', 'feed_keyed.tsv')
    log = log or (lambda s: print(s, file=sys.stderr))
    stamp = current_stamp(root, files, builders)
    if is_fresh(tsv, stamp):
        return tsv, None
    why = 'missing' if not os.path.exists(tsv) else 'stale'
    t0 = time.time()
    os.makedirs(os.path.dirname(tsv), exist_ok=True)
    ok, err = (builder or build_real)(root, tsv)
    secs = time.time() - t0
    if not ok:
        log('qfeedensure: the feed table is %s and could not be rebuilt (%s): %s' % (why, ' '.join(err) if isinstance(err, list) else err, tsv))
        return tsv, None
    with open(tsv + STAMP_SUFFIX, 'w', encoding='utf-8') as f:
        f.write(stamp + '\n')
    log('qfeedensure: the feed table was %s: rebuilt through q feed in %.0f s (%s)' % (why, secs, tsv))
    return tsv, secs


def default_feed(root, log=None):
    """the table the field join reads: this checkout's own. S112 QLOOKFAST (2026-12-03): a reader never rebuilds a table that EXISTS (the
    stamp holds a digest of every src file, so after any merge each q look / q ours for paid a 16 s inline rebuild; the S112 store rule: readers
    read, `qrefresh` rebuilds detached): a stale table is used with one warning. Only a MISSING one (out\\ is scratch) is built here; if that
    fails, the main checkout's copy."""
    tsv = os.path.join(root, 'out', 'feed', 'feed_keyed.tsv')
    import qcontent     # S115 QTAIL: a worktree without the table starts from main's table and stamp; ensure() below rebuilds it only when the stamp differs
    seeded = qcontent.seed(root, tsv, extra=(tsv + STAMP_SUFFIX,))
    if os.path.exists(tsv) and not seeded:
        if not is_fresh(tsv, current_stamp(root)):
            (log or (lambda s: print(s, file=sys.stderr)))('qfeedensure: the feed table is stale (src changed since it was built); read as it '
                                                          'stands. Rebuild: py -I tools\\q\\qrefresh.py --only feed (or qfeedensure.py)')
        return tsv
    own, _s = ensure(root)
    if os.path.exists(own):
        return own
    try:
        import qgamediff
        return os.path.join(qgamediff.main_root(), 'out', 'feed', 'feed_keyed.tsv')
    except Exception:     # noqa: BLE001
        return own


def state(root):
    """-> ('fresh' | 'stale' | 'missing', why): qrefresh's check (S112 QLOOKFAST)"""
    tsv = os.path.join(root, 'out', 'feed', 'feed_keyed.tsv')
    if not os.path.exists(tsv):
        return 'missing', 'no out\\feed\\feed_keyed.tsv'
    return ('fresh', 'stamp matches') if is_fresh(tsv, current_stamp(root)) else ('stale', 'a src file or a feed builder changed (the stamp)')


if __name__ == '__main__':      # qrefresh's builder: make this checkout's table fresh
    _root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    _p, _secs = ensure(_root)
    sys.exit(0 if os.path.exists(_p) and is_fresh(_p, current_stamp(_root)) else 1)
