r"""The build share for Python pools (S112 ADMITSTALL; docs\agents\admit.md): how many workers a pool starts, from the memory free WHEN IT STARTS.

    sys.path.append(<repo>/tools/admit); import admit_py
    with admit_py.hold('cc.tool', want) as n:      # n = how many workers this pool may run (an int; n.why says which rule gave it)
        with ThreadPoolExecutor(n) as pool: ...

No queue, no holds, no waiting on other builds (the admission queue it replaces, admit.exe, made pools wait up to 30 min with 0 holders:
docs\research\s112\ADMITSTALL.md). The same rule as tools\admit\Admit.ps1 Request-BuildParallel, answered at once:
  1. env WWE_BUILD_PARALLEL = M (a manual override; nothing sets it automatically): min(want, M);
  2. env WWE_NO_ADMIT=1: want;
  3. an alone run's live pause (tools\runlock.ps1 -Alone): waits until it ends;
  4. else min(want, max(1, floor((free - floor) / each))) in physical memory and in commit, the smaller (`each` = the kind's measured per-worker peak,
     `floor` = what is kept free for everything else: tools\admit\admit.json, or env WWE_ADMIT_CONFIG). `free` is what the PC has free now LESS what
     the compilers already running still have to reach (live_unreached, S112 ADMITGUARD). Never below 1: a pool always makes progress.
One line on stderr says the count and the memory it was read from. timeout_s / interactive are accepted for the callers' signatures and not used.
Known limit: a build that has its answer but has not spawned a compiler yet is invisible to the next ask; a unit whose peak is above its name's kind
(admit.json live_compilers) is counted at that kind's peak until its real use passes it.
Test hooks: env WWE_ADMIT_FAKE_MEM = '<physical GB> <commit GB>' stands in for the memory reading, and then the live scan looks only at the process
names in env WWE_ADMIT_LIVE_NAMES (comma list; none = no scan), never at the PC's real compilers (tools\admit\share_test.py).
Nothing runs at import time (no git call): safe to import from an argparse-default module or a multiprocessing worker.

S115 ADMITDYN (docs\DECISIONS.md 2026-12-06 20:1x): prices are self-measured and admission is per launch where the caller can gate each launch.
    with admit_py.Gate('syntax.worker', want) as gate, ThreadPoolExecutor(gate.width) as ex:
        ... with gate.launch(unit_path, root) as slot: r = run the compiler; slot.peak_gb(r.peak_job_commit / 2**30)
  * Each launch reserves its price in the machine-wide ledger (tools\admit\admit_ledger.py reserve, S115 ADMITLEDGER) and starts when it fits above
    the floor in available physical memory AND commit left, both less what every process's reservations (admitted, started or not) and the compilers
    running outside any reservation still have to reach (admit_launch, the pure rule); else it waits and is re-checked when a reservation of this
    process ends or every poll_s, so a pool grows when memory frees. A launch with no reservation running on the PC always starts (progress).
  * Its price is its unit's own last recorded peak (tools\admit\admit_peaks.py); a never-seen unit is estimated up front from its #include closure
    when the caller passes its compile line (tools\admit\admit_estimate.py, [L fitted], leaning high), else priced at the largest recent peak of its
    kind; a kind that never recorded runs with no other reservation running on the PC until its first launch has measured itself. The peak the caller
    gives the slot is recorded as the unit's new price, with its closure MB (the next fit's point).
  * The live scan prices each running compiler by the unit its command line names (the record), and only a compiler whose unit has no record by its
    name's kind row (admit.json live_compilers). `size` / `hold` (one count per pool) take a kind's recorded peak before its admit.json row.
  * WWE_BUILD_PARALLEL / WWE_NO_ADMIT and the alone pause act as for `hold`.
"""
import contextlib
import json
import math
import os
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.append(HERE)
import admit_estimate as _est   # noqa: E402  (S115 ADMITDYN: the up-front estimate of a never-seen unit)
import admit_peaks as _peaks   # noqa: E402  (S115 ADMITDYN: the self-measured prices)


class Grant(int):
    """The worker count (an int). .why: which rule gave it ('free memory', 'manual WWE_BUILD_PARALLEL', 'WWE_NO_ADMIT=1', 'unread')."""

    def __new__(cls, n, why):
        o = int.__new__(cls, n)
        o.why = why
        return o


def _say(msg):
    try:
        print(msg, file=sys.stderr, flush=True)
    except Exception:
        pass


def share(want, each_phys, each_commit, free_phys, free_commit, floor_phys, floor_commit):
    """The rule, pure: as many of `want` as fit above the floor in physical memory and in commit, at least one."""
    n = int(want)
    if each_phys > 0:
        n = min(n, math.floor((free_phys - floor_phys) / each_phys + 1e-9))
    if each_commit > 0:
        n = min(n, math.floor((free_commit - floor_commit) / each_commit + 1e-9))
    return max(1, n)   # a build always makes progress: never wait for memory


def _live_names(cfg):
    """{process name without .exe, lower case: its kind} of the compilers the live scan prices (admit.json live_compilers; under WWE_ADMIT_FAKE_MEM only
    the names in env WWE_ADMIT_LIVE_NAMES, priced at default_kind)."""
    cfg = cfg if isinstance(cfg, dict) else {}
    if os.environ.get('WWE_ADMIT_FAKE_MEM'):
        dk = str(cfg.get('default_kind', 'cc.tool'))
        return {x.strip().lower(): dk for x in os.environ.get('WWE_ADMIT_LIVE_NAMES', '').split(',') if x.strip()}
    m = cfg.get('live_compilers')
    return {str(k).lower(): str(v) for k, v in m.items()} if isinstance(m, dict) else {}


_SRC_EXT = ('.c', '.cc', '.cpp', '.cxx', '.c++', '.m', '.mm')
_HDR_EXT = ('.h', '.hh', '.hpp', '.hxx', '.h++')
_VALUE_OPTS = {'-o', '-MF', '-MT', '-MQ', '-include', '-imacros', '-include-pch', '-I', '-isystem', '-iquote', '-idirafter', '-x', '-Xclang', '-target'}


def _source_of(cmdline):
    """the source file a compiler's command line names (its last argument with a source extension); S115 ADMITLEDGER: else, for a -x c++-header build
    (a PCH), the header it compiles (its last header argument that is no option's value); else None (a link, no line)"""
    args = [str(a).strip('"') for a in (cmdline or [])]
    for s in reversed(args):
        if s and not s.startswith('-') and s.lower().endswith(_SRC_EXT):
            return s
    if any(a in ('c++-header', 'c-header') for a in args):
        for i in range(len(args) - 1, 0, -1):
            s = args[i]
            if s and not s.startswith('-') and s.lower().endswith(_HDR_EXT) and args[i - 1] not in _VALUE_OPTS:
                return s
    return None


def _scan_compilers(cfg):
    """S115 ADMITDYN: the compilers running on this PC now -> [(source path or None, working set GB, private GB, fallback physical GB, fallback commit
    GB, parent pid)]. One process scan of the names in admit.json live_compilers (under WWE_ADMIT_FAKE_MEM only WWE_ADMIT_LIVE_NAMES); the fallback is the
    name's kind row, the price of a process whose unit has no record. The parent pid (S115 ADMITLEDGER) tells which reservation of
    tools\\admit\\admit_ledger.py a compiler is. Without psutil: []."""
    names = _live_names(cfg)
    if not names:
        return []
    try:
        import psutil
    except ImportError:
        return []
    gb = float(1 << 30)
    out = []
    for p in psutil.process_iter(['name']):   # (names only: the memory and command line of the few that match are read below)
        nm = (p.info.get('name') or '').lower()
        if nm.endswith('.exe'):
            nm = nm[:-4]
        if nm not in names:
            continue
        row = _kind_row(cfg, names[nm]) if isinstance(cfg, dict) else None
        try:
            fp, fc = (float(row.get('reserve_phys_gb', 0.0)), float(row.get('reserve_commit_gb', 0.0))) if row else (0.0, 0.0)
        except (TypeError, ValueError):
            fp, fc = 0.0, 0.0
        try:
            mi = p.memory_info()
        except psutil.NoSuchProcess:
            continue   # it ended: nothing still to come
        except psutil.Error:
            mi = None  # not readable: counted at its whole price
        try:
            src = _source_of(p.cmdline())
        except psutil.Error:
            src = None
        try:
            ppid = p.ppid()
        except psutil.Error:
            ppid = None
        ws = (getattr(mi, 'rss', 0) or 0) / gb if mi is not None else 0.0
        pv = (getattr(mi, 'private', None) or getattr(mi, 'vms', 0) or 0) / gb if mi is not None else 0.0
        out.append((src, ws, pv, fp, fc, ppid))
    return out


def _unreached(procs, book=None):
    """(count, physical GB, commit GB) the scanned compilers still have to reach: each at its unit's last recorded peak (admit_peaks.price_path), else at
    its name's kind row, minus what it uses now (working set / private bytes), floored at 0"""
    book = book or _peaks
    n, up, uc = 0, 0.0, 0.0
    for row in procs:
        src, ws, pv, fp, fc = row[:5]   # (S115 ADMITLEDGER: a scan row also carries its parent pid)
        own = book.price_path(src) if src else None
        ep, ec = (own, own) if own is not None else (fp, fc)
        n += 1
        up += max(0.0, ep - ws)
        uc += max(0.0, ec - pv)
    return n, up, uc


def live_unreached(cfg):
    """S112 ADMITGUARD: the compilers already running on this PC that have not reached their peak yet -> (count, physical GB still to come, commit GB
    still to come). One process scan: no files, no holds, no waits. S115 ADMITDYN: each is priced at the last recorded peak of the unit its command line
    names (admit_peaks), and only one whose unit has no record at its name's kind row; minus what it uses now, floored at 0. Without psutil: (0, 0, 0)."""
    return _unreached(_scan_compilers(cfg))


def free_gb(cfg=None):
    """(available physical GB, commit GB left, live compiles, commit GB they still have to reach) of this PC now, the first two LESS what the live
    compiles still have to reach (live_unreached, S112 ADMITGUARD); None when the memory cannot be read. env WWE_ADMIT_FAKE_MEM stands in for the reading."""
    mem = _read_mem()
    if mem is None:
        return None
    live = live_unreached(cfg)
    return mem[0] - live[1], mem[1] - live[2], live[0], live[2]


def _read_mem():
    """(available physical GB, commit GB left) of this PC now; None when it cannot be read. env WWE_ADMIT_FAKE_MEM stands in (the units)."""
    fake = os.environ.get('WWE_ADMIT_FAKE_MEM')
    if fake:
        if fake.startswith('@'):   # S115 GAMELAUNCH: '@FILE' = the two numbers read from FILE at every reading (a test raises free memory under a running launcher)
            try:
                with open(fake[1:], encoding='utf-8') as f:
                    fake = f.read()
            except OSError:
                return None
        p = fake.split()
        return float(p[0]), float(p[1])
    try:
        import ctypes

        class _MemStatus(ctypes.Structure):
            _fields_ = [('dwLength', ctypes.c_uint32), ('dwMemoryLoad', ctypes.c_uint32), ('ullTotalPhys', ctypes.c_uint64),
                        ('ullAvailPhys', ctypes.c_uint64), ('ullTotalPageFile', ctypes.c_uint64), ('ullAvailPageFile', ctypes.c_uint64),
                        ('ullTotalVirtual', ctypes.c_uint64), ('ullAvailVirtual', ctypes.c_uint64), ('ullAvailExtendedVirtual', ctypes.c_uint64)]

        m = _MemStatus()
        m.dwLength = ctypes.sizeof(_MemStatus)
        if not ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m)):
            return None
        gb = float(1 << 30)
        return m.ullAvailPhys / gb, m.ullAvailPageFile / gb
    except Exception:
        return None


def _cfg():
    try:
        with open(os.environ.get('WWE_ADMIT_CONFIG') or os.path.join(HERE, 'admit.json'), encoding='utf-8') as f:
            c = json.load(f)
        return c if isinstance(c, dict) else None
    except Exception:
        return None


def _kind_row(cfg, kind):
    kinds = cfg.get('kinds') or {}
    row = kinds.get(kind) or kinds.get(str(cfg.get('default_kind', 'cc.tool')))
    return row if isinstance(row, dict) else None


_SAID_CACHE = {}


def _alone_file():
    """S106 C5: the alone run's pause file (tools\\runlock.ps1 -Alone): env WWE_ALONE_FILE (tests), else <main checkout>\\out\\harness\\runlock\\alone.lock (the
    main checkout found through git's common dir, one git call per process). None without git."""
    over = os.environ.get('WWE_ALONE_FILE')
    if over:
        return os.path.abspath(over)
    if 'alone' not in _SAID_CACHE:
        common = ''
        try:
            common = subprocess.run(['git', '-C', HERE, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True,
                                    timeout=20).stdout.strip()
        except (OSError, subprocess.SubprocessError):
            pass
        _SAID_CACHE['alone'] = os.path.join(os.path.dirname(os.path.normpath(common)), *'{0} harness runlock alone.lock'.format('out').split()) if common else None
    return _SAID_CACHE['alone']


def _pause_left():
    """S106 C5: seconds a LIVE alone pause has left (0 = none, expired, or this process's own tree). Liveness is the OS lock on byte 0 (msvcrt, the same
    primitive as tools\\admit\\Admit.ps1's FileStream.Lock), never the record. A live pause with no readable `until` counts as 900 s."""
    path = _alone_file()
    if not path:
        return 0.0
    try:
        import msvcrt
        fd = os.open(path, os.O_RDWR)
    except (ImportError, OSError):
        return 0.0   # no pause file (the usual case), or not Windows
    try:
        os.lseek(fd, 0, 0)
        try:
            msvcrt.locking(fd, msvcrt.LK_NBLCK, 1)
        except OSError:
            pass   # held: a live pause
        else:
            os.lseek(fd, 0, 0)
            msvcrt.locking(fd, msvcrt.LK_UNLCK, 1)
            return 0.0
        os.lseek(fd, 1, 0)
        raw = os.read(fd, 8192)
    except OSError:
        return 0.0
    finally:
        os.close(fd)
    try:
        rec = json.loads(raw.decode('utf-8', 'replace'))
    except ValueError:
        rec = {}
    if not isinstance(rec, dict):
        rec = {}
    if rec.get('token') and rec.get('token') in (os.environ.get('WWE2K14_RUNLOCK_TOKEN'), os.environ.get('WWE_ALONE_TOKEN')):   # S106 C5F note 3
        return 0.0   # the alone run's own tree
    try:
        until = float(rec.get('until', 0))
    except (TypeError, ValueError):
        until = 0.0
    if until > 0:
        return max(0.0, until - time.time())
    return 900.0


def _wait_pause(kind):
    """An alone run measures with nothing else compiling: a pool that starts during its pause waits for the pause to end (one line says so)."""
    said = False
    while True:
        left = _pause_left()
        if left <= 0:
            return
        if not said:
            _say(f"[admit] {kind}: an alone run's pause holds compiles off (about {left:.0f} s left); this pool starts when it ends")
            said = True
        time.sleep(1.0)


def _manual():
    g = os.environ.get('WWE_BUILD_PARALLEL')
    if not g:
        return None
    try:
        n = int(g)
    except ValueError:
        n = 0
    if n >= 1:
        return n
    _say(f"[admit] WWE_BUILD_PARALLEL='{g}' is not a count of 1 or more: ignored")
    return None


def size(kind, want):
    """The pool's worker count now (a Grant): the rules of the module docstring, in order."""
    want = max(1, int(want))
    g = _manual()
    if g is not None:
        return Grant(min(want, g), 'manual WWE_BUILD_PARALLEL')
    if os.environ.get('WWE_NO_ADMIT') == '1':
        return Grant(want, 'WWE_NO_ADMIT=1')
    _wait_pause(kind)
    cfg = _cfg()
    row = _kind_row(cfg, kind) if cfg else None
    mem = free_gb(cfg)
    if row is None or mem is None:
        _say(f'[admit] {want} at once ({kind}: the free memory or tools\\admit\\admit.json could not be read)')
        return Grant(want, 'unread')
    try:
        fp, fc = float(cfg.get('floor_phys_gb', 4.0)), float(cfg.get('floor_commit_gb', 4.0))
        ep, ec = float(row.get('reserve_phys_gb', 0.0)), float(row.get('reserve_commit_gb', 0.0))
    except (TypeError, ValueError):
        _say(f'[admit] {want} at once ({kind}: tools\\admit\\admit.json has a value that is not a number)')
        return Grant(want, 'unread')
    rec, _how = _peaks.price(kind, None)   # S115 ADMITDYN: the kind's own recorded peaks first (the largest of its recent units); the row only for a kind with none
    if rec is not None:
        ep = ec = rec
    n = share(want, ep, ec, mem[0], mem[1], fp, fc)
    live = f" (after {mem[2]} live compiles' {mem[3]:.1f} GB still to come)" if mem[2] else ''
    src = 'recorded' if rec is not None else 'admit.json'
    _say(f'[admit] {n} at once ({kind}: {want} asked; {mem[0]:.1f} GB free, commit left {mem[1]:.1f} GB{live}; {ep:.1f} GB each ({src}) above a {fp:.1f} GB floor; no queue)')
    return Grant(n, 'free memory')


@contextlib.contextmanager
def hold(kind, want, timeout_s=None, interactive=False):
    """The pool's worker count, as a `with` block (the callers' form since lane CQW). Nothing is held: the block's end releases nothing."""
    yield size(kind, want)


def admit_launch(price, free_phys, free_commit, floor_phys, floor_commit):
    """S115 ADMITDYN, the per-launch rule, pure: the launch's price (GB) fits above the floor in physical memory AND in commit (the free figures are
    already less what is still to come)."""
    return free_phys - floor_phys >= price - 1e-9 and free_commit - floor_commit >= price - 1e-9


class Gate:
    """S115 ADMITDYN: per-launch admission for a pool of `want` workers (the module docstring). .width = the pool size to open (want, or min(want,
    WWE_BUILD_PARALLEL)). S115 ADMITLEDGER: each launch is a reservation in the machine-wide ledger (tools\\admit\\admit_ledger.py reserve: the rule,
    the ledger, the record), so another PROCESS's launches that are admitted and not started yet are counted here, and this gate's are counted
    there. read_mem / scan / book / poll_s are the tests' (tools\\admit\\gate_test.py): a fake memory reading, a fake process scan, a record module."""

    def __init__(self, kind, want, read_mem=None, scan=None, book=None, poll_s=1.0, quiet=False):
        self.kind = str(kind)
        want = max(1, int(want))
        m = _manual()
        self.width = min(want, m) if m is not None else want
        self.open = m is not None or os.environ.get('WWE_NO_ADMIT') == '1'
        self.why = 'manual WWE_BUILD_PARALLEL' if m is not None else ('WWE_NO_ADMIT=1' if self.open else 'per launch')
        cfg = _cfg() or {}
        try:
            self.floor = (float(cfg.get('floor_phys_gb', 4.0)), float(cfg.get('floor_commit_gb', 4.0)))
        except (TypeError, ValueError):
            self.floor = (4.0, 4.0)
        self.book = book or _peaks
        self._read_mem, self._scan = read_mem, scan
        self.poll_s, self.quiet = poll_s, quiet
        self._lock = threading.Lock()
        self._running = 0
        self.stats = {'launched': 0, 'waited': 0, 'wait_s': 0.0, 'most': 0, 'recorded': 0}

    def __enter__(self):
        if not self.quiet:
            _say(f'[admit] {self.kind}: up to {self.width} at once, {self.why}: each unit starts when its own last peak fits above the {self.floor[1]:.1f} GB '
                 f'floor in the memory free then, less every reservation on this PC (record {self.book.path()}; no table price)')
        return self

    def __exit__(self, *exc):
        s = self.stats
        if not self.quiet and s['launched']:
            _say(f"[admit] {self.kind}: {s['launched']} launched, at most {s['most']} at once, {s['waited']} waited for memory ({s['wait_s']:.0f} s in all), "
                 f"{s['recorded']} peaks recorded")
        return False

    @contextlib.contextmanager
    def launch(self, unit, root=None, args=None, kind=None, precompiled=True):
        """one launch of `unit` (its path; `root` = the tree it lies in; `args` = its compile line, for the closure estimate; `kind` = its price kind
        when it is not the gate's, e.g. a parse through a PCH; `precompiled` = its forced includes are a PCH, not text): waits until the machine-wide
        ledger admits it, yields its slot, records the slot's peak (and the closure MB) at the end"""
        import admit_ledger   # (here: admit_ledger imports this module)
        kind = str(kind or self.kind)
        t0, waited = time.time(), []

        def on_wait(price, how):
            waited.append(1)
            with self._lock:
                self.stats['waited'] += 1
                first, running = self.stats['waited'] == 1, self._running
            if first and not self.quiet:
                what = f'{price:.2f} GB ({how})' if price is not None else 'no price yet (its kind has no record: it runs with no other reservation running until it has)'
                _say(f'[admit] {kind}: {self.book.unit_key(unit, root)} waits for memory: {what}, {running} of this pool running (said once a pool)')
        with admit_ledger.reserve(kind, unit, root, args=args, precompiled=precompiled, open=self.open, read_mem=self._read_mem, scan=self._scan,
                                  book=self.book, poll_s=self.poll_s, floor=self.floor, on_wait=on_wait) as slot:
            with self._lock:
                self._running += 1
                self.stats['launched'] += 1
                self.stats['most'] = max(self.stats['most'], self._running)
                if waited:
                    self.stats['wait_s'] += time.time() - t0
            try:
                yield slot
            finally:
                with self._lock:
                    self._running -= 1
                    if slot.gb > 0:
                        self.stats['recorded'] += 1
