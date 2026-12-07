r"""The machine-wide compile reservation ledger (S115 ADMITLEDGER; docs\agents\admit.md): every admitter on this PC reserves each compiler launch here
before the compiler starts, so a launch one process admitted and has not started yet is counted by every other process.

    import admit_ledger
    with admit_ledger.reserve('cc.obj', 'src/x.cpp', root=TREE) as slot:        # waits until admitted; the reservation lives until the block ends
        r = proc.run(cmd, timeout=900)
        slot.peak_gb(r.peak_job_commit / 2**30)                            # a CLEAN run's peak: recorded as the unit's next price (admit_peaks)
    r = admit_ledger.run(cmd, 'cc.obj', 900, cwd=TREE, root=TREE)          # the launcher entry point: reserve + proc.run + record a clean run's peak
    py -I tools\admit\admit_ledger.py run --kind KIND [--root TREE] [--timeout S] -- <compiler command>   # the same as a compiler launcher (exit = the compiler's)
    py -I tools\admit\admit_ledger.py run --kind KIND [--root TREE] --no-record -- sccache <compiler command>   # S115 ANDROIDLEDGER: admitted, no peak recorded

The ledger: one file per reservation, `r-<pid>-<n>.json`, in env WWE_ADMIT_LEDGER, else a `ledger` folder beside the price record
(%LOCALAPPDATA%\wwe2k14-admit\ledger; beside env WWE_ADMIT_PEAKS in the tests): {id, pid, ct (the process's creation time), kind, unit, price,
state 'run' / 'wait', t, beat}. Removed when its block ends, under the lock (every reader opens the files under it, and Windows refuses to delete a
file another process has open). An entry whose process is gone (not running, or a reused pid: another creation time, read through the process list
when the pid's process may not be opened) is ignored and deleted by the next admission, so a killed build holds nothing; an entry of this process
that none of its blocks holds (a delete refused anyway) is deleted by this process's next admission.
The rule, read afresh at every check under the machine-wide lock (byte 0 of ledger\lock, the OS lock: a dead holder releases it):
  * price = the explicit one, else the unit's own last peak, else the up-front estimate from its closure (args given), else its kind's largest recent
    peak (admit_peaks.price); a kind that never recorded has none.
  * a priced launch starts when no reservation on the PC is running (progress: some launch always runs), else when its price fits above the floor
    (admit.json floor_*_gb) in available physical memory AND commit left, both less what is still to come (still_to_come): every running reservation
    at its price (the larger of it and its unit's record) less what its compiler uses now (its compiler = a scanned compiler whose parent is the
    reserving process and whose source is its unit; none seen = its whole price), plus every scanned compiler NO reservation owns (a build that
    bypasses the ledger: a raw cmake --build, the ninja game build, a PowerShell tool build) at its unit's record, else its name's kind row
    (admit_py._unreached). A running reservation with no price, or an unpriced launch waiting, holds it back.
  * an unpriced launch starts only when no reservation runs and no older unpriced launch waits; while it waits it keeps a 'wait' entry (its beat
    refreshed at every check; a beat older than WAIT_STALE_S is ignored), so every process's priced launches drain and it gets its turn; it then
    measures itself and its kind is priced. A wait entry whose kind has been priced since holds nothing back.
  * open=True or env WWE_NO_ADMIT=1: the entry is written (the others count it) and the launch starts at once. The alone run's pause waits first.
The process scan (admit_py._scan_compilers) is shared machine-wide through ledger\scan.cache for SCAN_S seconds: N waiting launchers each re-check
every POLL_S, one scan serves them all. A stale scan errs on the safe side: an admitted launch is in the ledger at its whole price from the moment
it is admitted, whatever the scan saw; it only misses a gate-bypassing compiler that started inside the window (as any reading does).
Test hooks: reserve(read_mem=, scan=, book=, poll_s=, floor=), env WWE_ADMIT_FAKE_MEM (admit_py._read_mem; the shared scan cache is not used
under it), env WWE_ADMIT_LEDGER (tools\admit\ledger_test.py). Nothing runs at import time.
"""
import contextlib
import itertools
import json
import os
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.append(HERE)
import admit_estimate as _est   # noqa: E402
import admit_peaks as _peaks   # noqa: E402
import admit_py as _ap   # noqa: E402

POLL_S = 1.0          # a waiting launch re-checks at least this often (a reservation of this process that ends wakes it at once)
SCAN_S = 1.0          # the shared process scan is reused this long
WAIT_STALE_S = 15.0   # a 'wait' entry whose beat is older holds nothing back (its process is alive but no longer checking)
TIMEOUT_S = 3600      # the launcher's compile timeout (proc.run kills the tree past it)

_TLOCK = threading.Lock()        # this process's turn at the machine lock (one handle per ledger folder)
_FD = {}
_SEQ = itertools.count(1)
_CV = threading.Condition()      # wakes this process's waiters when one of its reservations ends
_ME = {}
_HELD = set()                    # the ids of this process's reservations inside their block (live: an own entry not in it is a leftover, deleted)
_CT_TOL = 10000                  # 1 ms in FILETIME units: a creation time read through the process list (a float of seconds) may differ by rounding


class Slot:
    """one admitted launch: .peak_gb(gb) gives its measured peak commit (a clean run's), recorded as its unit's new price when the block ends;
    .price = the price it was admitted at (None: unpriced)"""

    def __init__(self, kind, unit):
        self.kind, self.unit, self.gb, self.price = kind, unit, 0.0, None

    def peak_gb(self, gb):
        try:
            self.gb = max(self.gb, float(gb or 0.0))
        except (TypeError, ValueError):
            pass


def folder():
    over = os.environ.get('WWE_ADMIT_LEDGER')
    if over:
        return os.path.abspath(over)
    return os.path.join(os.path.dirname(_peaks.path()), 'ledger')


if os.name == 'nt':
    import ctypes
    from ctypes import wintypes
    _k32 = ctypes.WinDLL('kernel32', use_last_error=True)
    _k32.OpenProcess.restype = wintypes.HANDLE
    _k32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    _k32.GetExitCodeProcess.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD)]
    _k32.GetProcessTimes.argtypes = [wintypes.HANDLE] + [ctypes.POINTER(wintypes.FILETIME)] * 4
    _k32.CloseHandle.argtypes = [wintypes.HANDLE]


def _proc_state(pid):
    """-> (alive, creation time or None). A process that cannot be opened for another reason than 'no such process' counts as alive."""
    try:
        pid = int(pid)
    except (TypeError, ValueError):
        return False, None
    if os.name != 'nt':
        try:
            os.kill(pid, 0)
            return True, None
        except ProcessLookupError:
            return False, None
        except OSError:
            return True, None
    h = _k32.OpenProcess(0x1000, False, pid)   # PROCESS_QUERY_LIMITED_INFORMATION
    if not h:
        return (False, None) if ctypes.get_last_error() == 87 else _state_by_list(pid)   # 87 = ERROR_INVALID_PARAMETER: no such process
    try:
        code = wintypes.DWORD()
        if _k32.GetExitCodeProcess(h, ctypes.byref(code)) and code.value != 259:   # 259 = STILL_ACTIVE
            return False, None   # exited (a handle someone still holds keeps its object)
        c, e, k, u = (wintypes.FILETIME() for _ in range(4))
        if _k32.GetProcessTimes(h, ctypes.byref(c), ctypes.byref(e), ctypes.byref(k), ctypes.byref(u)):
            return True, (c.dwHighDateTime << 32) | c.dwLowDateTime
        return True, None
    finally:
        _k32.CloseHandle(h)


def _state_by_list(pid):
    """(alive, creation time or None) of a process this one may not open (S115 ADMITLEDGER review: another user's or a protected one, about half the
    processes of this PC from a normal shell): its creation time from the system's process list (psutil), so a dead reservation whose pid such a
    process took is still told apart. Without psutil, or unreadable: (True, None), kept as alive."""
    try:
        import psutil
    except ImportError:
        return True, None
    try:
        t = psutil.Process(pid).create_time()
    except psutil.NoSuchProcess:
        return False, None
    except (psutil.Error, OSError, ValueError):
        return True, None
    return True, int(round((t + 11644473600.0) * 1e7))   # seconds since 1970 -> FILETIME (100 ns since 1601), GetProcessTimes' unit


def _other_ct(now_ct, ct):
    """True when both creation times are known and differ (beyond the rounding of a process-list reading): the pid belongs to another process"""
    try:
        return now_ct is not None and ct is not None and abs(int(now_ct) - int(ct)) > _CT_TOL
    except (TypeError, ValueError):
        return False


def _ident():
    """(pid, creation time) of this process"""
    pid = os.getpid()
    if _ME.get('pid') != pid:
        _ME.update(pid=pid, me=(pid, _proc_state(pid)[1]))
    return _ME['me']


def _lock_fd(fd):
    if os.name == 'nt':
        import msvcrt
        while True:
            os.lseek(fd, 0, 0)
            try:
                msvcrt.locking(fd, msvcrt.LK_NBLCK, 1)
                return
            except OSError:
                time.sleep(0.005)
    import fcntl
    fcntl.lockf(fd, fcntl.LOCK_EX, 1, 0)


def _unlock_fd(fd):
    if os.name == 'nt':
        import msvcrt
        os.lseek(fd, 0, 0)
        msvcrt.locking(fd, msvcrt.LK_UNLCK, 1)
        return
    import fcntl
    fcntl.lockf(fd, fcntl.LOCK_UN, 1, 0)


@contextlib.contextmanager
def _locked():
    """the machine-wide lock (and this process's turn at it) -> the ledger folder"""
    d = folder()
    with _TLOCK:
        fd = _FD.get(d)
        if fd is None:
            os.makedirs(d, exist_ok=True)
            fd = os.open(os.path.join(d, 'lock'), os.O_RDWR | os.O_CREAT, 0o666)
            _FD[d] = fd
        _lock_fd(fd)
        try:
            yield d
        finally:
            _unlock_fd(fd)


def _write(path, obj):
    tmp = '%s.%d.tmp' % (path, os.getpid())
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(obj, f)
    os.replace(tmp, path)


def _remove(path):
    try:
        os.remove(path)
    except OSError:
        pass


def live(d=None):
    """every reservation whose process is alive (a dead one's file is deleted: it holds nothing). Read under the lock by an admission; without it
    (a report) an entry may come or go while it reads."""
    d = d or folder()
    me = _ident()
    out, states = [], {}
    try:
        names = os.listdir(d)
    except OSError:
        return []
    for n in names:
        if not (n.startswith('r-') and n.endswith('.json')):
            continue
        p = os.path.join(d, n)
        try:
            with open(p, encoding='utf-8') as f:
                e = json.load(f)
        except (OSError, ValueError):
            continue
        if not isinstance(e, dict):
            continue
        pid, ct = e.get('pid'), e.get('ct')
        if (pid, ct) == me:
            if e.get('id') not in _HELD:
                _remove(p)   # this process's own entry that none of its blocks holds: a release whose delete was refused (a reader had it open)
                continue
        else:
            if pid not in states:
                states[pid] = _proc_state(pid)
            alive, now_ct = states[pid]
            if not alive or _other_ct(now_ct, ct):
                _remove(p)   # its process is gone (or the pid was reused): nothing of it is still to come
                continue
        out.append(e)
    return out


def _procs(d, scan, cfg):
    """the scanned compilers: the test's scan, else the machine-wide shared scan (scan.cache, SCAN_S old at most; not under WWE_ADMIT_FAKE_MEM)"""
    if scan is not None:
        try:
            return [tuple(x) for x in scan()]
        except Exception:   # noqa: BLE001  (a failed scan: only the reservations are counted)
            return []
    shared = not os.environ.get('WWE_ADMIT_FAKE_MEM')
    p = os.path.join(d, 'scan.cache')
    if shared:
        try:
            with open(p, encoding='utf-8') as f:
                c = json.load(f)
            if 0.0 <= time.time() - float(c['t']) < SCAN_S:
                return [tuple(x) for x in c['procs']]
        except (OSError, ValueError, KeyError, TypeError):
            pass
    try:
        procs = [tuple(x) for x in _ap._scan_compilers(cfg)]
    except Exception:   # noqa: BLE001
        procs = []
    if shared:
        try:
            _write(p, {'t': time.time(), 'procs': procs})
        except OSError:
            pass
    return procs


def still_to_come(running, procs, book=None):
    """(physical GB, commit GB) the running reservations and the scanned compilers still have to reach (the module docstring's rule). procs:
    admit_py._scan_compilers rows (source, working set GB, private GB, fallback phys, fallback commit[, parent pid]); a row without a parent pid
    (a test's) is matched by its source alone."""
    book = book or _peaks
    up = uc = 0.0
    seen, rest = set(), []
    for p in procs:
        src = p[0]
        ppid = p[5] if len(p) > 5 else None
        s = book.unit_key(src) if src else ''
        hit = None
        for i, e in enumerate(running):
            k = e.get('unit') or ''
            if (ppid is None or e.get('pid') == ppid) and s and k and (s == k or s.endswith('/' + k)):
                hit = i
                break
        if hit is None:
            rest.append(p)
            continue
        seen.add(hit)
        ep = max(float(running[hit].get('price') or 0.0), book.price_path(src) or 0.0)
        up += max(0.0, ep - p[1])
        uc += max(0.0, ep - p[2])
    _n, ru, rc = _ap._unreached(rest, book)
    up, uc = up + ru, uc + rc
    for i, e in enumerate(running):
        if i not in seen:
            pr = float(e.get('price') or 0.0)
            up += pr
            uc += pr
    return up, uc


def _verdict(eid, t, price, entries, procs, read_mem, floor, book):
    """the rule (the module docstring), pure but for the readings it is handed: True = start now. procs is called only when memory decides."""
    now = time.time()
    others = [e for e in entries if e.get('id') != eid]
    running = [e for e in others if e.get('state') == 'run']

    def holds(e):   # an unpriced launch waiting for its turn (fresh, and its kind still unpriced)
        try:
            fresh = now - float(e.get('beat') or 0.0) <= WAIT_STALE_S
        except (TypeError, ValueError):
            fresh = False
        return e.get('state') == 'wait' and fresh and book.price(str(e.get('kind')), e.get('unit') or None)[0] is None
    waiting = [e for e in others if holds(e)]
    if price is None:
        return not running and not any((float(e.get('t') or 0.0), str(e.get('id'))) < (t, eid) for e in waiting)
    if waiting or any(e.get('price') is None for e in running):
        return False
    if not running:
        return True
    mem = read_mem()
    if mem is None:
        return True
    up, uc = still_to_come(running, procs(), book)
    return _ap.admit_launch(price, mem[0] - up, mem[1] - uc, floor[0], floor[1])


@contextlib.contextmanager
def reserve(kind, unit, root=None, price=None, args=None, precompiled=True, open=None, read_mem=None, scan=None, book=None, poll_s=POLL_S,
            floor=None, on_wait=None):
    """Reserve one launch of `unit` (its path; `root` = the tree it lies in, its key is the path under it) of `kind` in the machine-wide ledger:
    waits until the rule admits it, yields its Slot, and at the block's end removes the reservation and records the slot's peak as the unit's new
    price (with its closure MB). price: an explicit GB (none = from the record); args: its compile line (the up-front estimate of a never-seen
    unit, admit_estimate.closure_mb with `precompiled`); open: start at once (default: env WWE_NO_ADMIT=1); on_wait(price, how): called once if
    it has to wait. The rest are test hooks."""
    book = book or _peaks
    kind = str(kind)
    key = book.unit_key(unit, root) if unit else ''
    if open is None:
        open = os.environ.get('WWE_NO_ADMIT') == '1'
    mb = None
    if price is None and args is not None:
        try:
            mb = _est.closure_mb(unit, args, root, precompiled)   # outside the lock: a regex scan, each header read once per process
        except Exception:   # noqa: BLE001  (no closure: the kind's largest recent peak prices it)
            mb = None
    cfg = _ap._cfg() or {}
    if floor is None:
        try:
            floor = (float(cfg.get('floor_phys_gb', 4.0)), float(cfg.get('floor_commit_gb', 4.0)))
        except (TypeError, ValueError):
            floor = (4.0, 4.0)
    read_mem = read_mem or _ap._read_mem
    pid, ct = _ident()
    eid = 'r-%d-%d' % (pid, next(_SEQ))
    rec = {'id': eid, 'pid': pid, 'ct': ct, 'kind': kind, 'unit': key, 'price': None, 'state': 'wait', 't': time.time(), 'beat': time.time()}
    slot = Slot(kind, key)
    path, told = None, False
    _HELD.add(eid)
    try:
        while True:
            if not open:
                _ap._wait_pause(kind)
            with _locked() as d:
                if price is not None:
                    pr, how = float(price), 'given'
                else:
                    pr, how = book.price(kind, key or None, mb)
                go = open or _verdict(eid, rec['t'], pr, live(d), lambda: _procs(d, scan, cfg), read_mem, floor, book)
                path = os.path.join(d, eid + '.json')
                rec.update(price=pr, beat=time.time(), state='run' if go else 'wait')
                if go or pr is None:
                    _write(path, rec)   # running; or an unpriced launch's 'wait' entry (its turn)
                elif os.path.exists(path):
                    _remove(path)       # priced since it began waiting: it waits like any priced launch
            if go:
                break
            if not told:
                told = True
                if on_wait is not None:
                    on_wait(pr, how)
            with _CV:
                _CV.wait(poll_s)
        slot.price = pr
        yield slot
    finally:
        if path:
            try:
                with _locked():
                    _remove(path)   # under the lock every reader takes: no live() of another process has it open, so Windows does not refuse it
            except OSError:
                _remove(path)
        _HELD.discard(eid)          # (a delete refused anyway, e.g. by a scanner: this process's next live() deletes the leftover)
        with _CV:
            _CV.notify_all()
        if slot.gb > 0 and key:
            try:
                book.record(kind, key, slot.gb, mb=mb)
            except (OSError, ValueError):
                pass


def compiled_unit(cmd):
    """the unit a compiler command compiles (its source, or the header of a -x c++-header build), or None (a link, several inputs)"""
    return _ap._source_of(list(cmd)[1:])


def run(cmd, kind, timeout, cwd=None, root=None, unit=None, args=None, precompiled=True, text=True, record=True, **hooks):
    """The launcher entry point (tools\\compile\\obj_store.py's compiles; a CMAKE_CXX_COMPILER_LAUNCHER builds on it): reserve `cmd`'s unit (from the
    command line when not given; `root` = its tree, default cwd), run cmd through tools\\compile\\proc.py run (a job object: its peak commit is read),
    record the peak of a clean run (exit 0, not timed out) as the unit's next price, release. -> proc.Result. A command with no single unit (a link)
    runs unreserved: the scan prices it. hooks: reserve's test hooks."""
    cdir = os.path.join(os.path.dirname(HERE), 'compile')
    if cdir not in sys.path:
        sys.path.append(cdir)
    import proc as _proc
    unit = unit if unit is not None else compiled_unit(cmd)
    if not unit:
        return _proc.run(cmd, timeout=timeout, cwd=cwd, text=text)
    with reserve(kind, unit, root=root or cwd or os.getcwd(), args=args, precompiled=precompiled, **hooks) as slot:
        r = _proc.run(cmd, timeout=timeout, cwd=cwd, text=text)
        # S115 ANDROIDLEDGER: record=False for a command that compiles outside this job object (a chained sccache: its server compiles), whose measured
        # peak would be the client's few MB and would price the unit far too low next time
        if record and r.returncode == 0 and not r.timed_out and r.peak_job_commit:
            slot.peak_gb(r.peak_job_commit / 2**30)
    return r


def first_price(kind, unit, root, book=None, cfg=None):
    """S115 GAMELAUNCH: the price the CLI launcher gives a launch whose unit has no record of its own: the larger of the ledger's own price (its kind's
    recent units) and the kind's measured row in admit.json (reserve_*_gb). The first game build after a re-configure has no record of the kind, or only
    of the tiny units that finished first (an opus C unit, 0.1 GB); without the row every big unit of that build would be priced at it. None = the
    ledger's own rule (the unit has its own record, or the kind has no row)."""
    book = book or _peaks
    if not unit:
        return None
    pr, how = book.price(kind, book.unit_key(unit, root))
    if how == 'own':
        return None
    cfg = _ap._cfg() if cfg is None else cfg
    row = ((cfg or {}).get('kinds') or {}).get(kind)
    try:
        rp = max(float(row.get('reserve_phys_gb', 0.0)), float(row.get('reserve_commit_gb', 0.0))) if isinstance(row, dict) else 0.0
    except (TypeError, ValueError):
        rp = 0.0
    if rp <= 0.0:
        return None
    return max(rp, pr or 0.0)


def _main(argv):
    """run --kind KIND [--root TREE] [--timeout S] [--no-record] -- <compiler command>: exit = the compiler's; its output passed through"""
    if argv[:1] != ['run'] or '--' not in argv:
        print(__doc__)
        return 2
    cut = argv.index('--')
    opts, cmd = argv[1:cut], argv[cut + 1:]
    kind, root, timeout, record = None, None, TIMEOUT_S, True
    i = 0
    while i < len(opts):
        if opts[i] == '--no-record':
            record = False
            i += 1
        elif opts[i] in ('--kind', '--root', '--timeout') and i + 1 < len(opts):
            v = opts[i + 1]
            if opts[i] == '--kind':
                kind = v
            elif opts[i] == '--root':
                root = v
            else:
                timeout = int(v)
            i += 2
        else:
            print('admit_ledger: usage: unknown option %s' % opts[i])
            return 2
    if not kind or not cmd:
        print('admit_ledger: usage: run --kind KIND [--root TREE] -- <compiler command>')
        return 2
    base = root or os.getcwd()
    r = run(cmd, kind, timeout, cwd=os.getcwd(), root=base, text=False, record=record, price=first_price(kind, compiled_unit(cmd), base))
    for stream, data in ((sys.stdout, r.stdout), (sys.stderr, r.stderr)):
        if data:
            stream.flush()
            stream.buffer.write(data)
            stream.flush()
    return r.returncode


if __name__ == '__main__':
    sys.exit(_main(sys.argv[1:]))
