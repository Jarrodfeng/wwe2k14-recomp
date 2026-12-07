r"""S115 QTAIL: content stamps for the stores' freshness keys, and a worktree's missing store seeded from the main checkout's copy.

Why: the per-checkout stores under out\harness\index and out\feed (the feed table, ours.s1.db, pairs.s3.db, structs / ours_fields pickles,
oursfor_reads.json, drops.s1.json, fact.db) keyed each input file on its (size, mtime). A fresh worktree has a new mtime on every file, so its
first q calls rebuilt every store: 52 s for the first `find` miss (drops + fact), 91 s for the first `ours for` / `look` (feed, ours, pairs,
structs, ours_fields, oursfor_reads); these were the 50-120 s calls of S112's q tail (docs\research\s115\QTAIL_plan.md).

    stamp(path, st=None)   -> 'size:sha1[:16]' of the file's bytes ('m' + 'size:mtime_ns' for a file over BIG bytes; None when it cannot be read).
                              The sha1 is memoised on (path, size, mtime_ns) in out\harness\index\content.s1.pkl of THIS checkout, so a warm call
                              is a stat and a dict lookup; equal bytes give the same stamp in every checkout. S115 QTAIL2: on a memo miss a
                              tracked file git finds clean (ls-files -s minus diff-files, once per process; ls-files read again after diff-files,
                              a changed index = no git ids this process) is 'size:g' + its blob id[:16],
                              no read: a fresh worktree's first call no longer opens 12k files.
    seed(root, path, extra=())  a store `path` under a WORKTREE `root` that does not exist <- a copy of the main checkout's file at the same relative
                              path (sqlite files through the backup API, so a writer in main never hands over half a page). The store's own
                              freshness check runs after it as before: equal content = fresh; a file the lane changed is rescanned (the per-file
                              stores) or the store rebuilt (the whole-key ones), exactly as a missing store was. -> True when copied.

The memo file is keyed on this module's code (qcodestamp): an edit here starts it empty. Selftest: py -I tools\q\qcontent.py --selftest
"""
import atexit
import hashlib
import os
import pickle
import shutil
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
REPO = os.path.abspath(os.path.join(HERE, '..', '..'))
BIG = 16 << 20          # a bigger file (a built index, generated data) is stamped by size + mtime: hashing it on every change costs more than it saves
MEMO_NAME = 'content.s1.pkl'
_STATE = {'memo': None, 'dirty': False, 'path': None}


def _code():
    import qcodestamp
    return qcodestamp.stamp('qcontent.py')


def memo_path():
    return _STATE['path'] or os.path.join(REPO, 'out', 'harness', 'index', MEMO_NAME)


def _memo():
    if _STATE['memo'] is None:
        m = {}
        try:
            with open(memo_path(), 'rb') as f:
                blob = pickle.load(f)
            if isinstance(blob, dict) and blob.get('code') == _code():
                m = blob['files']
        except Exception:       # noqa: BLE001 - no memo = hash afresh
            m = {}
        _STATE['memo'] = m
        atexit.register(save)
    return _STATE['memo']


def save():
    """write the memo when this process added to it (tmp + replace; a concurrent writer's entries are only recomputed later)"""
    if not _STATE['dirty'] or _STATE['memo'] is None:
        return
    p = memo_path()
    tmp = '%s.%d.tmp' % (p, os.getpid())
    try:
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(tmp, 'wb') as f:
            pickle.dump({'code': _code(), 'files': _STATE['memo']}, f, protocol=pickle.HIGHEST_PROTOCOL)
        os.replace(tmp, p)
        _STATE['dirty'] = False
    except OSError:
        try:
            os.remove(tmp)
        except OSError:
            pass


_GIT = {'map': None, 't0': 0, 'repo': None}    # repo: the selftest's planted checkout (None = REPO)


def _git_clean():
    """S115 QTAIL2: {normcase abspath: 'g' + blob id[:16]} of this checkout's tracked files that git finds unchanged since its index
    (`git ls-files -s` = each entry's blob id, minus `git diff-files` = the entries whose stat no longer matches: modified, touched, deleted).
    One call per process, on the first memo miss only (~0.2 s); {} when git cannot answer or the index changed while it was asked (ls-files
    is read on both sides of diff-files): every file is then hashed, as before.
    A fresh worktree's first call hashed all 12,236 input files (15.7 s, QTAIL review): git already holds their ids."""
    if _GIT['map'] is None:
        import subprocess
        import time
        _GIT['t0'] = time.time_ns()       # a file changed after this instant is never taken from the map (stamp() checks its mtime)
        m = {}
        repo = _GIT['repo'] or REPO
        try:
            kw = dict(capture_output=True, timeout=60)
            ls = subprocess.run(['git', '-C', repo, 'ls-files', '-s', '-v', '-z'], **kw)
            dirty = subprocess.run(['git', '-C', repo, 'diff-files', '--name-only', '-z'], **kw)
            # QTAIL2 review: the index must be the same on both sides of diff-files. A same-size edit staged by another process between the two
            # calls left ls-files' OLD blob paired with diff-files' "clean" for the NEW bytes, memoised on (size, mtime) until the next edit
            again = subprocess.run(['git', '-C', repo, 'ls-files', '-s', '-v', '-z'], **kw)
            if ls.returncode == 0 and dirty.returncode == 0 and again.returncode == 0 and again.stdout == ls.stdout:
                bad = set(dirty.stdout.split(b'\0'))
                for ent in ls.stdout.split(b'\0'):
                    head, _, rel = ent.partition(b'\t')
                    f = head.split(b' ')
                    # `H mode blob stage`: a tag other than H (assume-unchanged / skip-worktree / conflict) or a stage other than 0 is not trusted
                    if len(f) != 4 or f[0] != b'H' or f[3] != b'0' or rel in bad or not rel:
                        continue
                    p = os.path.normcase(os.path.abspath(os.path.join(repo, os.fsdecode(rel))))
                    m[p] = 'g' + f[2][:16].decode('ascii')
        except (OSError, ValueError, subprocess.SubprocessError):
            m = {}
        _GIT['map'] = m
    return _GIT['map']


def stamp(path, st=None):
    try:
        st = st or os.stat(path)
    except OSError:
        return None
    if st.st_size > BIG:
        return 'm%d:%d' % (st.st_size, st.st_mtime_ns)
    key = os.path.normcase(os.path.abspath(path))
    m = _memo()
    got = m.get(key)
    if got and got[0] == st.st_size and got[1] == st.st_mtime_ns:
        return '%d:%s' % (st.st_size, got[2])
    # S115 QTAIL2: a tracked file git finds clean is stamped by its blob id (no open); equal blob = equal bytes on disk in every checkout of this
    # machine (one git config). A modified / untracked file is hashed (a plain sha1: 'g' marks the blob form, so the two never collide)
    sha = _git_clean().get(key)
    if sha is None or st.st_mtime_ns >= _GIT['t0']:
        try:
            with open(path, 'rb') as f:
                sha = hashlib.sha1(f.read()).hexdigest()[:16]
        except OSError:
            return None
    m[key] = (st.st_size, st.st_mtime_ns, sha)
    _STATE['dirty'] = True
    return '%d:%s' % (st.st_size, sha)


def main_checkout(root):
    """the main checkout of the worktree `root`, or None (root is the main checkout, a fixture folder, or git cannot say).
    WWE_QSEED_MAIN=DIR names the checkout to seed from instead (the replay's test of a fresh worktree against stores this code built:
    py -I tools\\q\\slow_replay.py --cold --seed-from DIR); never set in normal use."""
    forced = os.environ.get('WWE_QSEED_MAIN')
    if forced:
        return forced if os.path.normcase(os.path.abspath(forced)) != os.path.normcase(os.path.abspath(root)) else None
    try:
        import qours
        main = qours._main_checkout(os.path.abspath(root))
    except Exception:       # noqa: BLE001 - seeding is an optimisation only
        return None
    if not main or os.path.normcase(os.path.abspath(main)) == os.path.normcase(os.path.abspath(root)):
        return None
    return main


def _copy(src, dst):
    tmp = '%s.seed%d.tmp' % (dst, os.getpid())
    try:
        if dst.endswith('.db'):
            s = sqlite3.connect('file:%s?mode=ro' % src, uri=True, timeout=30)
            d = sqlite3.connect(tmp)
            try:
                s.backup(d)
            finally:
                d.close()
                s.close()
        else:
            shutil.copyfile(src, tmp)
        os.replace(tmp, dst)
        return True
    except (OSError, sqlite3.Error):
        try:
            os.remove(tmp)
        except OSError:
            pass
        return False


def seed(root, path, extra=(), _retry=False):
    if os.path.exists(path):
        return False
    main = main_checkout(root)
    if not main:
        return False
    rel = os.path.relpath(os.path.abspath(path), os.path.abspath(root))
    if rel.startswith('..'):
        return False
    src = os.path.join(main, rel)
    if not os.path.isfile(src):
        return False
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    # S115 QTAIL2: ONE process copies a store; the others wait for it. A fresh worktree's first `q look` starts 9 parts at once and each seeded
    # fact.db (131 MB) itself: its decomp part took 13 s (own CPU 2.5 s) against 3.3 s alone.
    lock = path + '.seedlock'
    try:
        fd = os.open(lock, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
    except FileExistsError:
        if _wait_seed(path, lock) and not _retry:
            return seed(root, path, extra, _retry=True)     # the lock was a dead process's: removed, copy once more
        return False
    except OSError:
        fd = None
    if fd is not None:
        try:
            os.write(fd, str(os.getpid()).encode())     # QTAIL2 review: the holder's pid, so a waiter sees at once a holder that was killed mid-copy
        except OSError:
            pass
    try:
        if os.path.exists(path):        # another process finished its copy between our check and the lock
            return False
        for e in extra:             # the companions first (a stamp file beside a table): the store is never seen without them
            er = os.path.relpath(os.path.abspath(e), os.path.abspath(root))
            if os.path.isfile(os.path.join(main, er)) and not os.path.exists(e):
                _copy(os.path.join(main, er), e)
        return _copy(src, path)
    finally:
        if fd is not None:
            os.close(fd)
            try:
                os.remove(lock)
            except OSError:
                pass


SEED_WAIT = 120     # seconds a process waits for another's copy; a lock older than this, or whose holder pid is gone, is a dead process's and is ignored


def _holder_gone(lock):
    """True when the lock names a pid that no longer runs (a q call killed mid-copy: without this the next call waited SEED_WAIT, past q's own
    120 s watchdog). An empty lock (its holder has not written the pid yet) or an unreadable one is not gone: the age rule decides"""
    try:
        with open(lock) as f:
            pid = int(f.read().strip() or 0)
    except (OSError, ValueError):
        return False
    if pid <= 0:
        return False
    from build_fields import pid_alive
    return not pid_alive(pid)


def _wait_seed(path, lock):
    """another process holds the seed lock: wait until its copy is in place or the lock is gone (-> False), or the lock is stale (removed -> True:
    the caller copies itself)"""
    import time
    while not os.path.exists(path):
        try:
            age = time.time() - os.stat(lock).st_mtime
        except OSError:
            return False                # the holder finished (its copy failed or there was nothing to copy)
        if age > SEED_WAIT or _holder_gone(lock):
            try:
                os.remove(lock)
            except OSError:
                pass
            return True
        time.sleep(0.1)
    return False


def _seed_cases(d):
    """QTAIL review: seed() of a worktree from a planted main checkout (WWE_QSEED_MAIN): a sqlite store comes over readable, a table comes with
    its stamp, a store the worktree has is never overwritten, a path outside the worktree is refused"""
    fails = []
    main, wt = os.path.join(d, 'main'), os.path.join(d, 'wt')
    idx, feed = os.path.join('out', 'harness', 'index'), os.path.join('out', 'feed')
    for p in (os.path.join(main, idx), os.path.join(main, feed), wt):
        os.makedirs(p, exist_ok=True)
    c = sqlite3.connect(os.path.join(main, idx, 's.db'))
    c.execute('CREATE TABLE t(x)')
    c.execute('INSERT INTO t VALUES (7)')
    c.commit()
    c.close()
    tsv = os.path.join(feed, 'feed_keyed.tsv')
    with open(os.path.join(main, tsv), 'w') as f:
        f.write('main table\n')
    with open(os.path.join(main, tsv + '.stamp'), 'w') as f:
        f.write('main stamp\n')
    old = os.environ.get('WWE_QSEED_MAIN')
    os.environ['WWE_QSEED_MAIN'] = main
    try:
        dbw = os.path.join(wt, idx, 's.db')
        if not seed(wt, dbw):
            fails.append('a missing sqlite store was not seeded')
        else:
            c = sqlite3.connect(dbw)
            rows = c.execute('SELECT x FROM t').fetchall()
            c.close()
            if rows != [(7,)]:
                fails.append('the seeded sqlite store lost its rows: %s' % rows)
        tw = os.path.join(wt, tsv)
        if not seed(wt, tw, extra=(tw + '.stamp',)):
            fails.append('a missing table was not seeded')
        for p, want in ((tw, 'main table\n'), (tw + '.stamp', 'main stamp\n')):
            try:
                with open(p) as f:
                    got = f.read()
            except OSError:
                got = None
            if got != want:
                fails.append('seeded %s holds %r, not main\'s %r' % (os.path.basename(p), got, want))
        with open(tw, 'w') as f:
            f.write('the lane\'s own table\n')
        if seed(wt, tw, extra=(tw + '.stamp',)):
            fails.append('a table the worktree has was seeded over')
        with open(tw) as f:
            if f.read() != 'the lane\'s own table\n':
                fails.append('a table the worktree has was overwritten')
        if seed(wt, os.path.join(d, 'outside.db')):
            fails.append('a path outside the worktree was seeded')
        # QTAIL2: a held seed lock = another process is copying: wait for its copy, never copy too; a stale lock (a dead process) is taken over
        import threading
        import time
        tw2 = os.path.join(wt, feed, 'held.tsv')
        with open(os.path.join(main, feed, 'held.tsv'), 'w') as f:
            f.write('main held\n')
        open(tw2 + '.seedlock', 'w').close()

        def other():
            time.sleep(0.3)
            with open(tw2, 'w') as f:
                f.write('the other process\n')
            os.remove(tw2 + '.seedlock')
        th = threading.Thread(target=other)
        th.start()
        got = seed(wt, tw2)
        th.join()
        with open(tw2) as f:
            if got or f.read() != 'the other process\n':
                fails.append('a held seed lock did not make this process wait for the other\'s copy')
        tw3 = os.path.join(wt, feed, 'stale.tsv')
        with open(os.path.join(main, feed, 'stale.tsv'), 'w') as f:
            f.write('main stale\n')
        open(tw3 + '.seedlock', 'w').close()
        os.utime(tw3 + '.seedlock', (time.time() - SEED_WAIT - 5,) * 2)
        if not seed(wt, tw3) or os.path.exists(tw3 + '.seedlock'):
            fails.append('a stale seed lock (a dead process) was not taken over')
        # QTAIL2 review: a lock whose holder pid has exited (killed mid-copy) is taken over at once, not after SEED_WAIT
        import subprocess
        tw4 = os.path.join(wt, feed, 'dead.tsv')
        with open(os.path.join(main, feed, 'dead.tsv'), 'w') as f:
            f.write('main dead\n')
        gone = subprocess.run([sys.executable, '-I', '-c', 'import os; print(os.getpid())'], capture_output=True, text=True).stdout.strip()
        with open(tw4 + '.seedlock', 'w') as f:
            f.write(gone)
        g = globals()
        keep, g['SEED_WAIT'] = g['SEED_WAIT'], 3
        t0 = time.time()
        try:
            ok = seed(wt, tw4)
        finally:
            g['SEED_WAIT'] = keep
        if not ok or time.time() - t0 > 1.5:
            fails.append('a lock whose holder (pid %s) has exited was not taken over at once (%.1f s, copied %s)' % (gone, time.time() - t0, ok))
        if [n for n in os.listdir(os.path.join(wt, idx)) + os.listdir(os.path.join(wt, feed)) if n.endswith('.tmp')]:
            fails.append('a seed left a .tmp file behind')
    finally:
        if old is None:
            os.environ.pop('WWE_QSEED_MAIN', None)
        else:
            os.environ['WWE_QSEED_MAIN'] = old
    return fails


def _git_cases(d):
    """QTAIL2: the git blob stamps. A clean tracked file is stamped by its blob (no read), equal in a second checkout; a file git sees modified
    (same size) is hashed, never given its old blob; a file changed after the map was read is hashed; an untracked file is hashed"""
    import subprocess
    fails = []
    a, b = os.path.join(d, 'gita'), os.path.join(d, 'gitb')
    os.makedirs(a)
    run = lambda *c: subprocess.run(['git', '-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'core.autocrlf=false'] + list(c), capture_output=True, check=True)
    run('-C', a, 'init', '-q')
    for n, t in (('a.txt', 'alpha'), ('b.txt', 'bravo')):
        with open(os.path.join(a, n), 'w', newline='') as f:
            f.write(t)
    run('-C', a, 'add', 'a.txt', 'b.txt')
    run('-C', a, 'commit', '-q', '-m', 'x')
    run('clone', '-q', a, b)
    with open(os.path.join(a, 'b.txt'), 'w', newline='') as f:
        f.write('brav0')                 # same size, new bytes: git diff-files names it
    with open(os.path.join(a, 'u.txt'), 'w', newline='') as f:
        f.write('alpha')                 # untracked, a's bytes

    def at(repo):
        _GIT.update(map=None, repo=repo)
        _STATE.update(memo={})
        return {n: stamp(os.path.join(repo, n)) for n in ('a.txt', 'b.txt', 'u.txt')}
    try:
        sa, sb = at(a), at(b)
        if not (sa['a.txt'] or '').split(':')[-1].startswith('g'):
            fails.append('a clean tracked file was not stamped by its blob: %s' % sa['a.txt'])
        if sa['a.txt'] != sb['a.txt']:
            fails.append('one blob, two checkouts: the stamps differ (%s / %s)' % (sa['a.txt'], sb['a.txt']))
        if sa['b.txt'] == sb['b.txt'] or (sa['b.txt'] or 'g').split(':')[-1].startswith('g'):
            fails.append('a modified file (same size) kept its blob stamp: %s / %s' % (sa['b.txt'], sb['b.txt']))
        if (sa['u.txt'] or 'g').split(':')[-1].startswith('g'):
            fails.append('an untracked file got a blob stamp: %s' % sa['u.txt'])
        at(a)
        p = os.path.join(a, 'a.txt')
        with open(p, 'w', newline='') as f:
            f.write('alphA')            # changed AFTER git was asked (same size): its blob is no longer its bytes
        _STATE['memo'].pop(os.path.normcase(os.path.abspath(p)), None)
        if stamp(p) == sb['a.txt']:
            fails.append('a file changed after the git map was read kept its blob stamp')
        # QTAIL2 review: a same-size edit made BEFORE the map is read and staged by another process between `ls-files` and `diff-files`:
        # ls-files gave the old blob, diff-files finds the file clean against the new index; the old blob must not become the new bytes' stamp
        p = os.path.join(b, 'b.txt')
        with open(p, 'w', newline='') as f:
            f.write('bravX')
        old_ns = os.stat(p).st_mtime_ns - 5 * 10**9
        os.utime(p, ns=(old_ns, old_ns))
        real, staged = subprocess.run, []

        def racing(c, **kw):
            out = real(c, **kw)
            if 'ls-files' in c and not staged:
                staged.append(real(['git', '-C', b, 'add', 'b.txt'], capture_output=True).returncode)
            return out
        subprocess.run = racing
        try:
            got = at(b)['b.txt']
        finally:
            subprocess.run = real
        if staged != [0] or got == sb['b.txt']:
            fails.append('a file staged between ls-files and diff-files kept its old blob stamp: %s (git add %s)' % (got, staged))
    finally:
        _GIT.update(map=None, repo=None)
    return fails


def selftest():
    import tempfile
    fails = []
    d = tempfile.mkdtemp(prefix='qcontent_')
    _STATE.update(memo=None, dirty=False, path=os.path.join(d, 'memo.pkl'))
    try:
        a, b = os.path.join(d, 'a.txt'), os.path.join(d, 'b.txt')
        for p in (a, b):
            with open(p, 'w') as f:
                f.write('same text\n')
        os.utime(b, ns=(1, 1_000_000_000))
        if stamp(a) != stamp(b) or stamp(a) is None:
            fails.append('equal bytes, different mtimes: the stamps differ (%s / %s)' % (stamp(a), stamp(b)))
        with open(b, 'w') as f:
            f.write('same text!\n')
        if stamp(a) == stamp(b):
            fails.append('different bytes: the same stamp')
        # QTAIL review: an edit that keeps the size (the memo holds b's stamp) must still move it: the memo is keyed on the mtime too
        was = stamp(b)
        with open(b, 'w') as f:
            f.write('same text?\n')
        st = os.stat(b)
        os.utime(b, ns=(st.st_atime_ns, st.st_mtime_ns + 2_000_000_000))
        if stamp(b) == was:
            fails.append('a same-size edit with a new mtime kept the old stamp (the memo answered from the old bytes)')
        save()
        _STATE.update(memo=None)
        if os.path.normcase(os.path.abspath(a)) not in _memo():
            fails.append('the memo was not written / read back')
        if seed(d, os.path.join(d, 'none.db')):
            fails.append('a folder that is no worktree was seeded')
        fails += _seed_cases(d)
        fails += _git_cases(d)
    finally:
        _STATE.update(memo=None, dirty=False, path=None)

        def _rw(fn, p, _e):         # git's object files are read-only on Windows
            try:
                os.chmod(p, 0o666)
                fn(p)
            except OSError:
                pass
        shutil.rmtree(d, onerror=_rw)
    for f in fails:
        print('FAIL', f)
    print('qcontent selftest: %s' % ('PASS' if not fails else '%d FAIL' % len(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(selftest() if '--selftest' in sys.argv else 0)
