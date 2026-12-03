r"""S111 SLICECACHE: the per-function caches shared by every worktree and every q process: `q slice`'s facts (out/harness/index/slice/, ~74,000 files)
and `q decomp`'s text (out/harness/index/decomp/, ~22,000 files). One helper for both (qslice.QSource._compute, qdecomp.decompile).

Why it raised FileNotFoundError (check.py's codediff row, twice in one day): a slice entry is two files, `<key>.json` and `<key>.ins.json`. A reader checked
that both exist, loaded the first and opened the second LATER (Source.ins, for the start function). A writer's eviction listed the folder and removed every
file of the same address whose name was not exactly its own `<key>.json`, so it removed (a) the sibling `<key>.ins.json` a concurrent writer of the SAME key
had just placed, and (b) every entry of another code version (another worktree runs another qslice.py / qdecomp.py: two worktrees took each other's entries
away all day). Temp names were fixed (`<file>.tmp`), so two writers of one key also shared a temp file. qdecomp's cache had the same eviction and temp.

Rules now:
  * a missing / unreadable entry is a MISS: the reader recomputes (qslice.QSource.ins rebuilds the facts when its .ins.json is gone), never raises;
  * writes are atomic and private: a temp name of its own (`<file>.<pid>.<n>.tmp`), os.replace, the temp removed on any failure;
  * eviction (put) removes only entries of the same address and the SAME code stamp whose generated-source hash differs (generated/ is the main
    checkout's for every worktree, qdecomp.GEN: such an entry cannot be read again by anyone running this code), never the sibling of the current key,
    never another code version's entry, and a vanished file is not an error;
  * the folder is listed ONCE per process (the listing memo, kept up to date with what this process writes and removes), not on every miss (S111 review:
    one listing of the slice folder is ~90 ms; a walk that misses a few hundred functions paid it per miss);
  * old code versions do not pile up (maybe_prune, at most once per PRUNE_EVERY_S per folder, PRUNE_BUDGET_S of removals per pass): an entry goes when its
    code stamp is not the stamp of any checkout on disk (`git worktree list`: the main checkout and every worktree, hashed from their files) nor this
    process's own, AND it is untouched for PRUNE_AGE_S; a temp goes when untouched for TMP_AGE_S. git failing -> no prune. A removed entry is only a miss.

    py -I tools\q\qslice_cache_selftest.py
"""
import hashlib
import itertools
import json
import os
import re
import subprocess
import time

_N = itertools.count()
_LIST = {}              # normcased cache folder -> {'<ADDR>.': set(names)}: the one listing of this process (see the module docstring)

NAME_RE = re.compile(r'^[0-9A-F]{8}\.[0-9a-f]{12}\.v\d+\.([0-9a-f]{10})\.(?:(?:ins\.)?json|dec\.bin)$')     # <ADDR>.<sha12>.v<VERSION>.<code10>[.ins].json, and the decoded entry <...>.<code10>.dec.bin (qsrcfast, S112 QOBJFAST)
MARK = '_prune.json'
PRUNE_EVERY_S = 6 * 3600.0
PRUNE_AGE_S = 2 * 86400.0
TMP_AGE_S = 86400.0
PRUNE_BUDGET_S = 2.0    # removals per pass; an unfinished pass re-arms the marker to run again after RETRY_S
RETRY_S = 60.0


def write_json(path, obj):
    """atomic write: a private temp, os.replace, the temp removed when anything fails (-> True when written)"""
    tmp = f'{path}.{os.getpid()}.{next(_N)}.tmp'
    try:
        with open(tmp, 'w', encoding='utf-8') as fh:
            json.dump(obj, fh)
        os.replace(tmp, path)
        return True
    except (OSError, ValueError, TypeError):
        try:
            os.remove(tmp)
        except OSError:
            pass
        return False


def read_json(path):
    """-> the parsed file, or None when it is missing, being replaced or damaged (a cache miss)"""
    try:
        with open(path, encoding='utf-8') as fh:
            return json.load(fh)
    except (OSError, ValueError):
        return None


def _listing(cache_dir):
    """{'<ADDR>.': set(names)} of `cache_dir`, listed once per process"""
    k = os.path.normcase(os.path.abspath(cache_dir))
    m = _LIST.get(k)
    if m is None:
        m = {}
        try:
            names = os.listdir(cache_dir)
        except OSError:
            names = []
        for n in names:
            m.setdefault(n[:9], set()).add(n)
        _LIST[k] = m
    return m


def evict_old(cache_dir, addr, keep_sha, stamp):
    """remove the entries of function `addr` for another generated-source hash under this code `stamp` (`v<VERSION>.<code sha>`); -> files removed.
    Names: `<ADDR>.<sha12>.<stamp>.json` and `<ADDR>.<sha12>.<stamp>.ins.json`. Reads the listing memo (_listing), not the folder."""
    n = 0
    pre, suf = f'{addr:08X}.', f'.{stamp}.'
    names = _listing(cache_dir).get(pre)
    if not names:
        return 0
    for name in sorted(names):
        if suf not in name or name.endswith('.tmp'):
            continue
        if name[len(pre):].split('.', 1)[0] == keep_sha:
            continue
        try:
            os.remove(os.path.join(cache_dir, name))
            n += 1
        except FileNotFoundError:
            pass
        except OSError:
            continue        # held open by a reader this instant: it stays in the memo, a later miss tries again
        names.discard(name)
    return n


def put(cache_dir, addr, sha12, stamp, parts):
    """store one entry: evict_old, then write `parts` = [(path, obj)] in order (each atomic; the first failure stops the rest: the slice entry writes its
    .ins.json first, so its .json, the file a reader looks for, appears only once both are there); -> True when every part was written"""
    try:
        os.makedirs(cache_dir, exist_ok=True)
    except OSError:
        return False
    evict_old(cache_dir, addr, sha12, stamp)
    names = _listing(cache_dir).setdefault(f'{addr:08X}.', set())
    for path, obj in parts:
        if not write_json(path, obj):
            return False
        names.add(os.path.basename(path))
    return True


def code_stamp(root, code_files):
    """the code stamp (10 hex) a checkout at `root` computes from tools/q/<code_files> (qslice.code_sha / qdecomp._code_sha: sha1 over the files in order),
    or None when one is missing"""
    h = hashlib.sha1()
    try:
        for n in code_files:
            with open(os.path.join(root, 'tools', 'q', n), 'rb') as fh:
                h.update(fh.read())
    except OSError:
        return None
    return h.hexdigest()[:10]


def checkouts():
    """[the main checkout and every worktree] of this repo (`git worktree list --porcelain`), or None when git does not answer"""
    try:
        r = subprocess.run(['git', '-C', os.path.dirname(os.path.abspath(__file__)), 'worktree', 'list', '--porcelain'], capture_output=True, text=True,
                           timeout=20, stdin=subprocess.DEVNULL)
    except (OSError, subprocess.SubprocessError):
        return None
    if r.returncode != 0:
        return None
    out = [ln[len('worktree '):].strip() for ln in r.stdout.splitlines() if ln.startswith('worktree ')]
    return out or None


def maybe_prune(cache_dir, code_files, own, roots=None, now=None, budget_s=None):
    """at most once per PRUNE_EVERY_S per folder: remove entries of code stamps no checkout has (and not `own`) untouched for PRUNE_AGE_S, and temps
    untouched for TMP_AGE_S (see the module docstring); -> files removed, or None when this call did not prune (not due / git did not answer)"""
    now = time.time() if now is None else now
    budget_s = PRUNE_BUDGET_S if budget_s is None else budget_s
    mark = os.path.join(cache_dir, MARK)
    try:
        if now - os.path.getmtime(mark) < PRUNE_EVERY_S:
            return None
    except OSError:
        pass
    if not write_json(mark, {'pid': os.getpid(), 'at': time.strftime('%Y-%m-%d %H:%M:%S')}):      # claims this pass (two at once: both remove, harmless)
        return None
    try:
        os.utime(mark, (now, now))
    except OSError:
        pass
    roots = checkouts() if roots is None else roots
    if not roots:
        return None
    live = {own} | {code_stamp(r, code_files) for r in roots}
    live.discard(None)
    memo = _LIST.get(os.path.normcase(os.path.abspath(cache_dir)))
    t0, n, done = time.monotonic(), 0, True
    try:
        it = os.scandir(cache_dir)
    except OSError:
        return 0
    with it:
        for e in it:
            name = e.name
            try:
                age = now - e.stat().st_mtime
            except OSError:
                continue
            if name.endswith('.tmp'):
                if age < TMP_AGE_S:
                    continue
            else:
                m = NAME_RE.match(name)
                if not m or m.group(1) in live or age < PRUNE_AGE_S:
                    continue
            if time.monotonic() - t0 >= budget_s:
                done = False
                break
            try:
                os.remove(e.path)
                n += 1
                if memo is not None and name[:9] in memo:
                    memo[name[:9]].discard(name)
            except OSError:
                pass
    if not done:
        try:
            t = now - PRUNE_EVERY_S + RETRY_S
            os.utime(mark, (t, t))
        except OSError:
            pass
    return n
