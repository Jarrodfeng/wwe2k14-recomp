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
"""
import contextlib
import json
import math
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))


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


def live_unreached(cfg):
    """S112 ADMITGUARD: the compilers already running on this PC that have not reached their peak yet -> (count, physical GB still to come, commit GB
    still to come). One process scan: no files, no holds, no waits. Each process named in live_compilers is priced at its kind's measured per-process peak
    minus what it uses now (working set / private bytes), floored at 0. Without psutil: (0, 0, 0) (the guard is off; the [admit] line shows no live part)."""
    names = _live_names(cfg)
    if not names:
        return 0, 0.0, 0.0
    try:
        import psutil
    except ImportError:
        return 0, 0.0, 0.0
    gb = float(1 << 30)
    n, up, uc = 0, 0.0, 0.0
    for p in psutil.process_iter(['name']):   # (names only: the memory of the few that match is read below; all of it costs ~0.6 s)
        nm = (p.info.get('name') or '').lower()
        if nm.endswith('.exe'):
            nm = nm[:-4]
        if nm not in names:
            continue
        row = _kind_row(cfg, names[nm]) if isinstance(cfg, dict) else None
        if not row:
            continue
        try:
            ep, ec = float(row.get('reserve_phys_gb', 0.0)), float(row.get('reserve_commit_gb', 0.0))
        except (TypeError, ValueError):
            continue
        try:
            mi = p.memory_info()
        except psutil.NoSuchProcess:
            continue   # it ended: nothing still to come
        except psutil.Error:
            mi = None  # not readable: counted at its whole peak
        ws = (getattr(mi, 'rss', 0) or 0) / gb if mi is not None else 0.0
        pv = (getattr(mi, 'private', None) or getattr(mi, 'vms', 0) or 0) / gb if mi is not None else 0.0
        n += 1
        up += max(0.0, ep - ws)
        uc += max(0.0, ec - pv)
    return n, up, uc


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
    n = share(want, ep, ec, mem[0], mem[1], fp, fc)
    live = f" (after {mem[2]} live compiles' {mem[3]:.1f} GB still to come)" if mem[2] else ''
    _say(f'[admit] {n} at once ({kind}: {want} asked; {mem[0]:.1f} GB free, commit left {mem[1]:.1f} GB{live}; {ep:.1f} GB each above a {fp:.1f} GB floor; no queue)')
    return Grant(n, 'free memory')


@contextlib.contextmanager
def hold(kind, want, timeout_s=None, interactive=False):
    """The pool's worker count, as a `with` block (the callers' form since lane CQW). Nothing is held: the block's end releases nothing."""
    yield size(kind, want)
