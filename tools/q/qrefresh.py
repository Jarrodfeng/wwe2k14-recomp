r"""QREFRESH (S112): keep the heavy library stores fresh WITHOUT any reader rebuilding them in front of a probe.

  py -I tools\q\qrefresh.py --plan [--root DIR] [--only A,B]   each store: fresh / stale / missing, why (the tool's OWN key), and its rebuild time
  py -I tools\q\qrefresh.py --run  [--root DIR] [--only A,B] [--force] [--quiet]
                                                               rebuild the stale and missing ones (--force: the --only ones even when fresh),
                                                               ONE at a time, each under tools\harness\capped.py
  py -I tools\q\qrefresh.py --start                            session_start: count the stale stores, start `--run` DETACHED, print one line
  py -I tools\q\qrefresh.py --selftest [--plant bypass|nolock]

Stores (build order = dependency order; fact.db reads the others' files, so it is last):
  branches  out\harness\index\branches.s1.json   qbranches.py --pass render100 --jobs 2   (~2 min)    key: qbranches.store_warning
  gates     out\harness\index\gates.s1.json      qgates.py --build                        (~4 s)       key: qgates VERSION + index_sig
  rangemem  out\harness\index\rangemem.s1.db     qrangeidx.py --build                     (~15 s)      key: index.db codegen / image + qrangeidx closure
  drops     out\harness\index\drops.s1.json      qdrops.py --rebuild                      (~9 s)       key: qdrops.signature(source_files)
  creates   out\harness\index\creates.s1.json    q.py createscale --build                 (~1 s warm)  key: qcreatescale.store_state (code stamp, index.db
            codegen / image meta, the ours loader files the rows read)
  clocks    out\harness\index\clocks.s1.json     qclocks.py --rebuild                     (~6 s)       key: qclocks.store_state (code stamp, root, a stat of
            the scanned sources, db\seams, db names and the join's units / read stores)
  gamediff  out\harness\index\gamediff.s1.json   qgamediff.py --rebuild                   (30-110 s)   key: qgamediff.input_stamp(store_paths)
  fact      out\harness\index\fact.db            q.py fact --rebuild refresh              (seconds)    key: qfact.signature(source_files) vs meta
  fields    db\fields\s112_render100.json        qfieldpass.py (two steps, ~20 min)       LISTED ONLY, never run here.
            key: the store's `family` head (qfieldpass --store): code_stamp (sheet code . label code, qfieldpass.code_stamp) and input_key
            (qfieldpass.input_key of the units it covers) against the same two computed now. Rebuild it by hand:
              py -I tools\q\qfieldpass.py --out <a FRESH folder> --jobs 2      (the sheets; a folder built by other sheet code is refused)
              py -I tools\q\qfieldpass.py --out <that folder> --store s112_render100
            A label-code-only change (qfieldpass / qfieldrules) needs only the --store step from the folder the sheets are in.

Which checkout: `--root` (default the MAIN checkout, also from a worktree: git's common dir) names the stores AND the code that keys and builds
them: the checks import the store tools from <root>\tools\q (qcodestamp hashes the files beside it), the builders run there (cwd = root) and the
detached run is <root>'s own qrefresh.py. A worktree's own, diverging copy of a store tool therefore never keys main's stores (it would call a
store main's code just built "stale" at every start). A root without tools\q (a fixture) falls back to this checkout's tools\q.
fact.db's check stubs the side effects of qfact.source_files (qdrops.ensure, the branches, creates and clocks warnings) so a plan never rebuilds anything.

--run: ONE refresh at a time on a root. out\harness\qrefresh.lock is held with an OS byte-range lock (msvcrt.locking) for the run's life: a
second run prints "running (pid N)" and exits 0; the OS drops the lock when the holder exits or is killed, so a crash leaves nothing to take
over and a reused pid in the file means nothing (the pid there is for the message only). Every builder runs under capped.py with a hard
timeout (the tree is killed) and a memory cap; capped exits 0 whenever the command ended by itself, so the result is read from capped's own
`capped: <why> rc=N` line. One line per store goes to out\harness\qrefresh.log:
  START -> END  store  result  (seconds)  [reason]
A store is checked again just before its turn (an upstream rebuild may have changed it). Load: qbranches --jobs 2 is the most any job uses.
A store rebuilt by hand outside qrefresh is not under the lock: rebuild by hand with `--run --only NAME --force` to share it.
No run lock (tools\runlock.ps1) is needed: no game, no build. 0 game runs.
"""
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..'))
CAPPED = os.path.join(REPO, 'tools', 'harness', 'capped.py')
CAP_GB = 8
BYPASS_CHECK = False       # selftest plant: the staleness check ignored -> every store is rebuilt
NO_LOCK = False            # selftest plant: the lock always granted -> a second run rebuilds beside a live one
LOCK_AT = 1 << 20          # the locked byte: past the pid text, so a reader of the pid never touches the locked range
FIELDS_STORE = 's112_render100'


class Store:
    def __init__(self, name, rel, check, cmd, timeout, est, listed_only=False):
        self.name, self.rel, self.check, self.cmd, self.timeout, self.est, self.listed_only = name, rel, check, cmd, timeout, est, listed_only


def qdir_for(root):
    """the tools\\q whose code keys and builds root's stores: root's own when it has one, else this checkout's"""
    d = os.path.join(root, 'tools', 'q')
    return d if os.path.isfile(os.path.join(d, 'qcodestamp.py')) else HERE


def _q(root):
    d = qdir_for(root)
    if d not in sys.path:
        sys.path.insert(0, d)


def _json(path):
    import json
    with open(path, encoding='utf-8') as f:
        return json.load(f)


# ---------------------------------------------------------------- the checks: each returns (state, why); state in fresh / stale / missing / unknown
def check_branches(root):
    _q(root)
    import qbranches
    qbranches.ROOT = root
    p = qbranches.store_path()
    if not os.path.exists(p):
        return 'missing', 'no %s' % qbranches.STORE_NAME
    w = qbranches.store_warning(p)
    return ('stale', 'built by older code (qbranches.store_warning: version / code stamp differ)') if w else ('fresh', 'version and code stamp match')


def check_gates(root):
    _q(root)
    import qgates
    qgates.use_root(root)
    p = qgates.index_path()
    if not os.path.exists(p):
        return 'missing', 'no gates.s1.json'
    try:
        d = _json(p)
        if d.get('version') != qgates.VERSION:
            return 'stale', 'version %s, qgates writes %s' % (d.get('version'), qgates.VERSION)
        if d.get('sig') != qgates.index_sig(qgates.connect()):
            return 'stale', 'older than the code index / qgates code / words page (qgates.index_sig)'
    except qgates.GatesError as e:
        return 'unknown', str(e)
    except (OSError, ValueError) as e:
        return 'stale', 'unreadable (%s)' % e
    return 'fresh', 'sig matches the code index'


def check_rangemem(root):
    _q(root)
    import sqlite3
    import qrangeidx
    ip = os.path.join(qrangeidx.idx_dir(), 'index.db')
    if not os.path.exists(ip):
        return 'unknown', 'no code index (index.db)'
    con = sqlite3.connect('file:%s?mode=ro' % ip, uri=True)
    try:
        return qrangeidx.state(con)
    finally:
        con.close()


def check_drops(root):
    _q(root)
    import qdrops
    qdrops.use_root(root)
    p = qdrops.index_path()
    if not os.path.exists(p):
        return 'missing', 'no drops.s1.json'
    try:
        d = _json(p)
    except (OSError, ValueError) as e:
        return 'stale', 'unreadable (%s)' % e
    return ('fresh', 'source signature matches') if d.get('sig') == qdrops.signature(qdrops.source_files(root)) else ('stale', 'a scanned src file (or qdrops.py) changed (qdrops.signature)')


def check_gamediff(root):
    _q(root)
    import qgamediff
    qgamediff.ROOT = root
    p = qgamediff.cache_path()
    if not os.path.exists(p):
        return 'missing', 'no gamediff.s1.json'
    try:
        d = _json(p)
        key = qgamediff.input_stamp(qgamediff.store_paths())
    except (OSError, ValueError) as e:
        return 'stale', 'unreadable (%s)' % e
    if d.get('key') == key:
        return 'fresh', 'input stamp and code stamp match'
    code = str(d.get('key')).split('|code=')[-1] != key.split('|code=')[-1]
    return 'stale', 'the %s changed (qgamediff.input_stamp)' % ('code' if code else 'inputs')


def check_creates(root):
    _q(root)
    import qcreatescale
    return qcreatescale.store_state(os.path.join(root, 'out', 'harness', 'index', 'creates.s1.json'), root)


def check_clocks(root):
    _q(root)
    import qclocks
    qclocks.use_root(root)
    return qclocks.store_state(os.path.join(root, 'out', 'harness', 'index', 'clocks.s1.json'), root)


def check_fact(root):
    _q(root)
    import qdrops
    import qbranches
    import qcreatescale
    import qclocks
    import qfact
    qfact.use_root(root)
    qbranches.ROOT = root
    keep = qdrops.ensure, qbranches.store_warning, qcreatescale.store_warning, qclocks.store_warning
    qdrops.ensure = lambda force=False: (None, None)      # source_files() would rebuild drops / print a warning: a plan changes nothing
    qbranches.store_warning = lambda path: None
    qcreatescale.store_warning = lambda path, root=None: None
    qclocks.store_warning = lambda path=None, root=None: None   # S112 SHAPE-TIMING review: its own check is the clocks row
    try:
        sig = qfact.signature(qfact.source_files())
    finally:
        qdrops.ensure, qbranches.store_warning, qcreatescale.store_warning, qclocks.store_warning = keep
    con = qfact._open_newest()[0]
    if con is None:
        return 'missing', 'no readable fact.db'
    try:
        row = con.execute("SELECT value FROM meta WHERE key = 'signature'").fetchone()
    finally:
        con.close()
    return ('fresh', 'signature matches') if row and row[0] == sig else ('stale', 'a doc / db / store file or qfact code changed (qfact.signature)')


def check_feed(root):
    _q(root)
    import qfeedensure
    return qfeedensure.state(root)


def check_oursfields(root):
    _q(root)
    import qfieldjoin
    return qfieldjoin.ours_fields_state(root)


def store_family(path):
    """the `family` dict at the head of a field store (json.dump keeps key order: qfieldpass.store writes it first), without loading the MBs"""
    import json
    with open(path, encoding='utf-8') as f:
        head = f.read(4096)
    i = head.find('"family": ')
    if i < 0:
        return None
    try:
        return json.JSONDecoder().raw_decode(head[i + len('"family": '):])[0]
    except ValueError:
        return None


def fields_verdict(fam, code_now, input_now):
    """fam = the store's family head; code_now = qfieldpass.code_stamp() ('SHEET.LABEL'); input_now(systems) = qfieldpass.input_key now"""
    if not isinstance(fam, dict) or not fam.get('code_stamp'):
        return 'stale', 'the store records no code stamp (built before S112 QREFRESH review): rebuild it'
    sheet, _, label = str(fam['code_stamp']).partition('.')
    now_sheet, _, now_label = code_now.partition('.')
    if sheet != now_sheet:
        return 'stale', 'the sheet code changed (qfieldsheet / qlisting / qdecomp closure; or an unstamped --out folder): a fresh --out pass, then --store'
    if label != now_label:
        return 'stale', 'the label code changed (qfieldpass / qfieldrules): --store again from the same --out folder'
    if fam.get('input_key') != input_now(fam.get('systems') or 'render100'):
        return 'stale', 'its units changed (read.s2.db system_unit / units.s1.db functions: qfieldpass.input_key)'
    return 'fresh', 'code stamp and input key match'


def check_fields(root):
    _q(root)
    import qfieldpass
    p = os.path.join(root, 'db', 'fields', FIELDS_STORE + '.json')
    if not os.path.exists(p):
        return 'missing', 'no %s.json' % FIELDS_STORE
    try:
        fam = store_family(p)
    except OSError as e:
        return 'stale', 'unreadable (%s)' % e
    index = os.path.join(root, 'out', 'harness', 'index')
    return fields_verdict(fam, qfieldpass.code_stamp(), lambda rx: qfieldpass.input_key(qfieldpass.units(rx, index), index))


def check_camcuts(root):
    _q(root)
    import qcamcuts
    qcamcuts.use_root(root)
    return qcamcuts.store_state(os.path.join(root, 'out', 'harness', 'index', 'camcuts.s1.json'), root)


def real_stores(root):
    py = sys.executable
    t = lambda n: os.path.join('tools', 'q', n)     # noqa: E731
    return [
        Store('branches', 'out/harness/index/branches.s1.json', check_branches, [py, '-I', t('qbranches.py'), '--pass', 'render100', '--jobs', '2'], 900, '~2 min'),
        Store('gates', 'out/harness/index/gates.s1.json', check_gates, [py, '-I', t('qgates.py'), '--build'], 300, '~4 s'),
        # S115 QTAIL2: q range --loads / --stores / --calls reads it instead of every function's listing (whole image: 210 s -> 0.6 s)
        Store('rangemem', 'out/harness/index/rangemem.s1.db', check_rangemem, [py, '-I', t('qrangeidx.py'), '--build'], 600, '~15 s'),
        Store('drops', 'out/harness/index/drops.s1.json', check_drops, [py, '-I', t('qdrops.py'), '--rebuild'], 300, '~9 s'),
        Store('creates', 'out/harness/index/creates.s1.json', check_creates, [py, '-I', t('q.py'), 'createscale', '--build'], 300, '~1 s warm'),
        Store('clocks', 'out/harness/index/clocks.s1.json', check_clocks, [py, '-I', t('qclocks.py'), '--rebuild', '--limit', '0'], 300, '~6 s'),
        Store('gamediff', 'out/harness/index/gamediff.s1.json', check_gamediff, [py, '-I', t('qgamediff.py'), '--rebuild'], 900, '30-110 s'),
        Store('fact', 'out/harness/index/fact.db', check_fact, [py, '-I', t('q.py'), 'fact', '--rebuild', 'refresh'], 600, 'seconds'),
        # S112 QLOOKFAST: the keyed feed table (q ours for / the field join read it; readers no longer rebuild it inline)
        Store('feed', 'out/feed/feed_keyed.tsv', check_feed, [py, '-I', t('qfeedensure.py')], 900, '~15 s'),
        # S112 QLOOKFAST: q ours for / q look's whole-codebase scan (structs + our fields), keyed caches warmed here so a probe never pays ~35 s
        Store('oursfields', 'out/harness/index/ours_fields.s1.pkl', check_oursfields, [py, '-I', t('qfieldjoin.py')], 900, '~35 s'),
        # S112 CAMIDX: the camera-cut index (q camcuts reads it; built from the player's pacs)
        Store('camcuts', 'out/harness/index/camcuts.s1.json', check_camcuts, [py, '-I', t('qcamcuts.py'), '--rebuild'], 900, '~2-5 min'),
        Store('fields', 'db/fields/%s.json' % FIELDS_STORE, check_fields, None, 0,
              '~20 min, listed only: py -I tools\\q\\qfieldpass.py --out <FRESH folder> --jobs 2, then --out <that folder> --store %s' % FIELDS_STORE, True),
    ]


def evaluate(stores, root):
    out = []
    upstream = False
    for s in stores:
        try:
            st, why = ('stale', 'check bypassed (plant)') if BYPASS_CHECK and not s.listed_only else s.check(root)
        except Exception as e:   # noqa: BLE001 - one broken check never hides the others
            st, why = 'unknown', 'check failed: %r' % e
        if s.name == 'fact' and st == 'fresh' and upstream:
            st, why = 'stale', 'its inputs are about to be rebuilt (branches / gates / drops / creates / clocks / gamediff)'
        if not s.listed_only and st in ('stale', 'missing'):
            upstream = True
        out.append((s, st, why))
    return out


# ---------------------------------------------------------------- the lock: an OS byte-range lock held for the run's life
def acquire(lock):
    """-> (fd, None) when this process now holds the lock, else (None, the holder's pid or None). Never waits. The OS releases it when
    the fd is closed or the process ends in any way (a crash, a kill), so there is no stale lock to take over."""
    import msvcrt
    os.makedirs(os.path.dirname(lock), exist_ok=True)
    fd = os.open(lock, os.O_RDWR | os.O_CREAT)          # never truncates: the holder's pid stays readable until we hold the lock
    try:
        os.lseek(fd, LOCK_AT, 0)
        if not NO_LOCK:
            msvcrt.locking(fd, msvcrt.LK_NBLCK, 1)       # one try, no retry loop (LK_LOCK would retry for 10 s)
    except OSError:
        os.close(fd)
        return None, read_pid(lock)
    os.ftruncate(fd, 0)
    os.lseek(fd, 0, 0)
    os.write(fd, ('%d %s\n' % (os.getpid(), time.strftime('%Y-%m-%d %H:%M:%S'))).encode())
    return fd, None


def release(fd):
    import msvcrt
    try:
        os.lseek(fd, LOCK_AT, 0)
        if not NO_LOCK:
            msvcrt.locking(fd, msvcrt.LK_UNLCK, 1)
    except OSError:
        pass
    os.close(fd)


def read_pid(lock):
    try:
        with open(lock, encoding='utf-8') as f:
            return int(f.read(64).split()[0])
    except (OSError, ValueError, IndexError):
        return None


def lock_holder(lock):
    """-> True-ish (the holder's pid, or -1 when it wrote none yet) while a run holds the lock, else None"""
    if not os.path.exists(lock):
        return None
    fd, pid = acquire(lock)
    if fd is not None:
        release(fd)
        return None
    return pid or -1


# ---------------------------------------------------------------- the run
CAPPED_RE = re.compile(r'^capped: (.*?) rc=(\S+) after', re.M)


def result_of(r, timeout):
    """capped.py's own line says how the builder ended (capped exits 0 when the command ended by itself, whatever its exit code)"""
    got = CAPPED_RE.findall(r.stdout or '')
    err = (r.stderr or '').strip().splitlines()
    lines = [ln for ln in (r.stdout or '').strip().splitlines() if not ln.startswith('capped: ')] + err
    tail = (lines or [''])[-1][:160]
    if not got:
        return 'FAILED (capped printed no result; rc=%d: %s)' % (r.returncode, tail)
    why, rc = got[-1]
    if 'time cap' in why:
        return 'KILLED (timeout %d s)' % timeout
    if 'memory cap' in why:
        return 'KILLED (memory cap %d GB)' % CAP_GB
    if why == 'exited' and rc == '0':
        return 'ok'
    return 'FAILED rc=%s (%s)' % (rc, tail)


def run_stores(stores, root, log, lock, cap_gb=CAP_GB, force=False):
    """-> list of (name, result), or None when another run holds the lock. Rebuilds the stale / missing ones (force: all of `stores`),
    one at a time, each under capped.py."""
    fd, holder = acquire(lock)
    if fd is None:
        print('qrefresh: running (pid %s holds %s)' % (holder, lock))
        return None
    results = []
    try:
        for s in stores:
            if s.listed_only:
                continue
            try:      # checked again at its own turn
                st, why = ('stale', 'check bypassed (plant)') if BYPASS_CHECK else ('stale', 'forced (--force)') if force else s.check(root)
            except Exception as e:   # noqa: BLE001 - one broken check never stops the stores after it
                st, why = 'unknown', 'check failed: %r' % e
            if st == 'fresh':
                results.append((s.name, 'fresh'))
                continue
            if st == 'unknown':
                results.append((s.name, 'skipped (%s)' % why))
                continue
            t0 = time.time()
            r = subprocess.run([sys.executable, '-I', CAPPED, str(cap_gb), str(s.timeout), root, '--'] + list(s.cmd), cwd=root,
                               capture_output=True, text=True, encoding='utf-8', errors='replace')
            res = result_of(r, s.timeout)
            line = '%s -> %s  %s  %s  (%.0f s)  [%s: %s]\n' % (time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(t0)), time.strftime('%H:%M:%S'), s.name, res, time.time() - t0, st, why)
            os.makedirs(os.path.dirname(log), exist_ok=True)
            with open(log, 'a', encoding='utf-8') as f:
                f.write(line)
            results.append((s.name, res))
    finally:
        release(fd)
    return results


def main_checkout():
    """the stores live in the main checkout's out\\ (a worktree has none, the q tools fall back there): git's common dir, else this checkout"""
    try:
        r = subprocess.run(['git', 'rev-parse', '--git-common-dir'], cwd=REPO, capture_output=True, text=True, timeout=30)
        c = os.path.abspath(os.path.join(REPO, r.stdout.strip()))
        return os.path.dirname(c) if os.path.basename(c) == '.git' else REPO
    except (OSError, subprocess.SubprocessError):
        return REPO


def default_paths(root):
    h = os.path.join(root, 'out', 'harness')
    return os.path.join(h, 'qrefresh.log'), os.path.join(h, 'qrefresh.lock')


def pick(stores, only):
    if not only:
        return stores
    want = [n.strip() for n in only.split(',') if n.strip()]
    bad = [n for n in want if n not in {s.name for s in stores}]
    if bad:
        raise SystemExit('qrefresh: --only names no store: %s (stores: %s)' % (', '.join(bad), ', '.join(s.name for s in stores)))
    return [s for s in stores if s.name in want]


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(prog='qrefresh', description=__doc__.split('\n')[0])
    ap.add_argument('--plan', action='store_true')
    ap.add_argument('--run', action='store_true')
    ap.add_argument('--start', action='store_true')
    ap.add_argument('--quiet', action='store_true')
    ap.add_argument('--only', help='comma list of store names (plan / run)')
    ap.add_argument('--force', action='store_true', help='with --run --only: rebuild those even when fresh')
    ap.add_argument('--root', help='the checkout whose stores are kept, by its own code (default: the MAIN checkout, also from a worktree)')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--plant')
    a = ap.parse_args(argv)
    if a.selftest:
        if HERE not in sys.path:
            sys.path.insert(0, HERE)
        import qrefresh_selftest
        return qrefresh_selftest.run(a.plant)
    root = os.path.abspath(a.root or main_checkout())
    if a.force and not a.only:
        ap.error('--force needs --only (name the stores to rebuild)')
    log, lock = default_paths(root)
    if a.plan:
        for s, st, why in evaluate(pick(real_stores(root), a.only), root):
            print('%-9s %-8s %-40s rebuild %s  [%s]' % (s.name, st.upper(), s.rel, s.est, why))
        return 0
    if a.run:
        res = run_stores(pick(real_stores(root), a.only), root, log, lock, force=a.force)
        if res is not None and not a.quiet:
            for n, r in res:
                print('%-9s %s' % (n, r))
        return 0
    if a.start:
        return start(root, log, lock)
    ap.print_help()
    return 2


def spawn_detached(cmd, cwd):
    """a process that outlives the caller and holds none of its handles (the std handles are NUL; close_fds keeps the caller's pipe out of
    it, so session_start's capture ends when --start does, not when the rebuild does)"""
    flags = 0x00000008 | 0x00000200 | 0x08000000      # DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP | CREATE_NO_WINDOW
    return subprocess.Popen(cmd, cwd=cwd, creationflags=flags, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                            close_fds=True)


def start(root, log, lock):
    """session_start: one line; the rebuild itself is a detached `--run` of ROOT's own qrefresh.py (its own lock, its own capped builders)."""
    h = lock_holder(lock)
    if h:
        print('library refresh: already running (pid %d, out\\harness\\qrefresh.log)' % h)
        return 0
    plan = evaluate(real_stores(root), root)
    bad = [s.name for s, st, _ in plan if not s.listed_only and st in ('stale', 'missing')]
    listed = [s.name for s, st, _ in plan if s.listed_only and st in ('stale', 'missing')]
    note = ('; %s stale, rebuilt by hand only (qrefresh --plan)' % ', '.join(listed)) if listed else ''
    if not bad:
        print('library stores fresh' + note)
        return 0
    script = os.path.join(root, 'tools', 'q', 'qrefresh.py')
    script = script if os.path.isfile(script) else os.path.abspath(__file__)
    spawn_detached([sys.executable, '-I', script, '--run', '--quiet', '--root', root], root)
    print('library refresh: %d stale (%s), rebuilding in the background (out\\harness\\qrefresh.log)%s' % (len(bad), ', '.join(bad), note))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
