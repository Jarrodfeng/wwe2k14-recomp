r"""S115 ADMITLEDGER: the machine-wide compile reservation ledger (tools\admit\admit_ledger.py), used by every admitter (admit_py Gate, obj_store).
    py -I tools\admit\ledger_test.py     -> exit 0 only when every row PASSes AND each planted twin FAILs its row

0 load: fake memory (WWE_ADMIT_FAKE_MEM, no process scan), a scratch ledger and price record; the "compilers" are short python children that sleep
(R1's allocates 64 MB); about 10 s.
  X1 two PROCESSES reserve 3.0 GB each at the same instant with fake free memory for one (7.5 GB over the 4 GB floor): they never run at once.
     Twin T1 = the per-process Gate ADMITDYN shipped: each process sees only its own launches (here: each its own ledger folder), so both start at
     once (the S103 11:38 shape) and X1 FAILs on it.
  X2 control: with room for both (10.5 GB) the two do run at once (the test can see an overlap).
  D1 a reservation left by a process that died inside its block (os._exit) holds nothing: the next 3.0 GB launch starts at once and the file is gone.
     Twin T2 = a ledger whose liveness check calls every process alive: the dead entry holds its 3.0 GB forever and D1 FAILs on it.
  D2 an entry with this process's pid but another creation time (a reused pid) is dead too.
  U1 an unpriced launch (its kind never recorded) that waits gets its turn: a priced launch that would fit waits behind it until it has run.
  U2 a stale wait entry (no beat for WAIT_STALE_S) holds nothing back.
  M1 a scanned compiler whose parent is the reservation's process and whose source is its unit is that reservation's (its price less its use);
     the same unit under another parent is a compiler of its own (a gate-bypassing build).
  R1 the launcher entry point run(): a clean run records its own peak and leaves no reservation; the CLI passes a failing run's exit code through
     and records nothing.
  L1 (S115 ADMITLEDGER review) a release whose file another reader holds open at that instant (Windows refuses the delete) leaves no entry that holds
     memory: the next 3.0 GB launch starts at once. Twin = the landed code (the file of a living process stays a 3.0 GB reservation for the
     process's whole life; an unpriced one would hold every priced launch on the PC): L1 FAILs on it.
  D3 (review) an entry whose pid is now a process this one may not open (another user's, a protected one: about half the PC's) with another
     creation time is dead: the launch starts at once. Twin = the landed code (no creation time -> kept as alive, for as long as that process
     lives). Its control: the same pid with its own creation time (read the other way) is still alive and holds its price.
"""
import ctypes
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import admit_ledger  # noqa: E402
import admit_peaks  # noqa: E402

KIND = 'cc.test'
FAILS = []


def row(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + ('' if ok else f'  -- {detail}'), flush=True)
    if not ok:
        FAILS.append(name)


def child(argv):
    """--child NAME AT HOLD PRICE MODE: reserve src/NAME.cpp at the instant AT, hold it HOLD s (MODE die: exit inside the block, no cleanup)"""
    name, at, hold, price, mode = argv[0], float(argv[1]), float(argv[2]), float(argv[3]), argv[4]
    while time.time() < at:
        time.sleep(0.005)
    with admit_ledger.reserve(KIND, 'src/%s.cpp' % name, price=price, poll_s=0.05):
        s = time.time()
        if mode == 'die':
            print(json.dumps({'name': name, 'start': s, 'end': s}), flush=True)
            os._exit(0)
        time.sleep(hold)
        e = time.time()
    print(json.dumps({'name': name, 'start': s, 'end': e}), flush=True)
    return 0


def spawn(name, at, hold, price, mode, env):
    return subprocess.Popen([sys.executable, '-I', os.path.abspath(__file__), '--child', name, str(at), str(hold), str(price), mode], env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


def pair(tmp, mem, own_ledgers):
    """two processes, 3.0 GB each, admitted at the same instant -> (ran both, overlapped, detail)"""
    procs = []
    at = time.time() + 1.0
    for n in ('a', 'b'):
        env = dict(os.environ, WWE_ADMIT_FAKE_MEM=mem)
        if own_ledgers:
            env['WWE_ADMIT_LEDGER'] = os.path.join(tmp, 'own_' + n + '_' + str(at))
        procs.append(spawn(n, at, 0.8, 3.0, 'hold', env))
    got = []
    for p in procs:
        out, err = p.communicate(timeout=60)
        try:
            got.append(json.loads(out.strip().splitlines()[-1]))
        except (ValueError, IndexError):
            got.append({'err': (err or '')[-400:]})
    if len(got) != 2 or any('start' not in g for g in got):
        return False, False, f'{got}'
    a, b = got
    over = a['start'] < b['end'] and b['start'] < a['end']
    return True, over, 'a %.2f-%.2f b %.2f-%.2f' % (a['start'] - at, a['end'] - at, b['start'] - at, b['end'] - at)


def entries():
    d = admit_ledger.folder()
    return sorted(n for n in os.listdir(d) if n.startswith('r-')) if os.path.isdir(d) else []


def started_within(fn, wait_s):
    """run fn() (a reserve block) in a thread -> (started within wait_s, the thread)"""
    ev = threading.Event()

    def go():
        with fn():
            ev.set()
    th = threading.Thread(target=go, daemon=True)
    th.start()
    return ev.wait(wait_s), th


def rm_retry(path):
    """delete a planted entry while a waiting launch polls the ledger: Windows refuses the delete while its live() has the file open (the very race
    L1 is about), so retry for up to 2 s"""
    for _ in range(100):
        try:
            os.remove(path)
            return
        except FileNotFoundError:
            return
        except PermissionError:
            time.sleep(0.02)
    os.remove(path)


def dead_entry(tmp, name):
    """a child that reserves 3.0 GB and dies inside its block: its file stays in the ledger"""
    p = spawn(name, time.time(), 0.0, 3.0, 'die', dict(os.environ))
    p.communicate(timeout=60)
    return p


def rows(tmp):
    os.environ['WWE_ADMIT_FAKE_MEM'] = '7.5 7.5'
    ran, over, det = pair(tmp, '7.5 7.5', False)
    row('X1 two processes reserving 3.0 GB at the same instant with fake free memory for one (7.5 over a 4.0 floor) never run at once', ran and not over, det)
    ran, over, det = pair(tmp, '7.5 7.5', True)
    row('T1 the planted twin (each process sees only its own launches: the per-process Gate) FAILS X1: both start at once', ran and over, det)
    ran, over, det = pair(tmp, '10.5 10.5', False)
    row('X2 control: with room for both (10.5 GB) the two run at once', ran and over, det)

    dead_entry(tmp, 'dead1')
    left = entries()
    ok_s, th = started_within(lambda: admit_ledger.reserve(KIND, 'src/p.cpp', price=3.0, poll_s=0.05), 1.0)
    th.join(5.0)
    row('D1 a reservation of a process that died inside its block holds nothing: the next 3.0 GB launch starts at once and its file is gone',
        len(left) == 1 and ok_s and not entries(), f'left {left} started {ok_s} now {entries()}')

    dead_entry(tmp, 'dead2')
    left = entries()
    real_state = admit_ledger._proc_state
    admit_ledger._ident()
    admit_ledger._proc_state = lambda pid: (True, None)   # the twin: every process alive
    try:
        ok_s, th = started_within(lambda: admit_ledger.reserve(KIND, 'src/p.cpp', price=3.0, poll_s=0.05), 1.0)
    finally:
        admit_ledger._proc_state = real_state
    th.join(5.0)
    row('T2 the planted twin (a liveness check that calls every process alive) FAILS D1: the dead entry holds its 3.0 GB and the launch waits',
        len(left) == 1 and not ok_s, f'left {left} started {ok_s}')

    pid, ct = admit_ledger._ident()
    d = admit_ledger.folder()
    os.makedirs(d, exist_ok=True)
    fake = os.path.join(d, 'r-reused-1.json')
    with open(fake, 'w', encoding='utf-8') as f:
        json.dump({'id': 'r-reused-1', 'pid': pid, 'ct': (ct or 0) + 12345, 'kind': KIND, 'unit': 'src/q.cpp', 'price': 3.0, 'state': 'run',
                   't': time.time(), 'beat': time.time()}, f)
    ok_s, th = started_within(lambda: admit_ledger.reserve(KIND, 'src/p.cpp', price=3.0, poll_s=0.05), 1.0)
    th.join(5.0)
    row('D2 an entry with this pid but another creation time (a reused pid) is dead: the launch starts at once and the entry is gone',
        ok_s and not os.path.exists(fake), f'started {ok_s} entry left {os.path.exists(fake)}')

    os.environ['WWE_ADMIT_FAKE_MEM'] = '30 30'
    order, a_go = [], threading.Event()

    def launch(kind, unit, price, hold_ev=None, hold_s=0.0):
        with admit_ledger.reserve(kind, unit, price=price, poll_s=0.05):
            order.append(unit)
            if hold_ev is not None:
                hold_ev.wait(10)
            time.sleep(hold_s)
    ta = threading.Thread(target=launch, args=(KIND, 'src/u1a.cpp', 1.0, a_go), daemon=True)
    ta.start()
    time.sleep(0.2)
    tb = threading.Thread(target=launch, args=('cc.never_recorded', 'src/u1b.cpp', None, None, 0.3), daemon=True)
    tb.start()
    time.sleep(0.3)
    tc = threading.Thread(target=launch, args=(KIND, 'src/u1c.cpp', 1.0), daemon=True)
    tc.start()
    time.sleep(0.4)
    early = list(order)
    a_go.set()
    for t in (ta, tb, tc):
        t.join(10)
    row('U1 an unpriced launch that waits gets its turn: a priced launch that would fit (30 GB) waits behind it and starts after it',
        early == ['src/u1a.cpp'] and order == ['src/u1a.cpp', 'src/u1b.cpp', 'src/u1c.cpp'], f'before release {early}, order {order}')

    stale = os.path.join(d, 'r-stale-1.json')
    ppid = os.getppid()   # (review: a LIVE process other than this one, so the entry is not this process's own leftover and only its beat is tested)
    with open(stale, 'w', encoding='utf-8') as f:
        json.dump({'id': 'r-stale-1', 'pid': ppid, 'ct': admit_ledger._proc_state(ppid)[1], 'kind': 'cc.never_recorded2', 'unit': 'src/s.cpp',
                   'price': None, 'state': 'wait', 't': time.time() - 100, 'beat': time.time() - admit_ledger.WAIT_STALE_S - 5}, f)
    ok_s, th = started_within(lambda: admit_ledger.reserve(KIND, 'src/p.cpp', price=1.0, poll_s=0.05), 1.0)
    th.join(5.0)
    ok_s = ok_s and os.path.exists(stale)
    rm_retry(stale)
    row('U2 a stale wait entry (no beat for WAIT_STALE_S) holds nothing back', ok_s, 'it waited')

    running = [{'id': 'r-1', 'pid': 111, 'unit': 'src/m.cpp', 'price': 3.0, 'state': 'run'}]
    procs = [('C:/t/src/m.cpp', 1.0, 1.0, 2.0, 2.0, 111), ('C:/t/src/m.cpp', 0.5, 0.5, 2.0, 2.0, 222)]
    got = admit_ledger.still_to_come(running, procs)
    row('M1 its own compiler (parent = the reserving process, source = its unit) counts at its price less its use (2.0); the same unit under another '
        'parent is a compiler of its own at its name row less its use (1.5): 3.5', abs(got[0] - 3.5) < 1e-9 and abs(got[1] - 3.5) < 1e-9, f'{got}')

    os.environ['WWE_ADMIT_FAKE_MEM'] = '7.5 7.5'
    cwd = os.getcwd()
    os.chdir(tmp)
    try:
        r = admit_ledger.run([sys.executable, '-c', 'x = bytearray(64 << 20); import time; time.sleep(0.2)', 'src/r1.cpp'], 'cc.r1', 60)
        rec = admit_peaks._load().get(('cc.r1', 'src/r1.cpp'))
        row('R1 run(): a clean run reserves, records its own peak (>= 64 MB, its job object) as its unit\'s price and leaves no reservation',
            r.returncode == 0 and rec is not None and rec[1] >= 0.0625 and not entries(), f'rc {r.returncode} record {rec} left {entries()}')
        p = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'admit_ledger.py'), 'run', '--kind', 'cc.r2', '--', sys.executable, '-c',
                            'import sys; print("x"); sys.exit(3)', 'src/r2.cpp'], capture_output=True, text=True, timeout=60)
        rec2 = admit_peaks._load().get(('cc.r2', 'src/r2.cpp'))
        row('R1 the CLI launcher passes a failing run\'s exit code (3) and output through and records nothing for it',
            p.returncode == 3 and p.stdout.strip() == 'x' and rec2 is None and not entries(), f'rc {p.returncode} out {p.stdout!r} record {rec2}')
    finally:
        os.chdir(cwd)

    os.environ['WWE_ADMIT_FAKE_MEM'] = '7.5 7.5'
    d = admit_ledger.folder()
    f, mine = None, []
    with admit_ledger.reserve(KIND, 'src/l1.cpp', price=3.0, poll_s=0.05):
        mine = entries()
        if mine:
            f = open(os.path.join(d, mine[0]), encoding='utf-8')   # another process's live() reading it at the instant the block ends
    if f is not None:
        f.close()
    left = entries()
    ok_s, th = started_within(lambda: admit_ledger.reserve(KIND, 'src/p.cpp', price=3.0, poll_s=0.05), 1.0)
    if not ok_s:
        for n in entries():
            rm_retry(os.path.join(d, n))   # (the twin's leaked entry: let its waiting launch end)
    th.join(5.0)
    now = entries()
    row('L1 a release whose file a reader holds open (the delete refused) leaves no entry that holds memory: the next 3.0 GB launch starts at once',
        len(mine) == 1 and ok_s and not now, f'held {mine} left after release {left} started {ok_s} left after {now}')

    if os.name == 'nt':
        ppid = os.getppid()
        real_ct = admit_ledger._proc_state(ppid)[1]
        k32 = admit_ledger._k32
        real_open = k32.OpenProcess

        def denied(access, inherit, pid):   # this process may not open the pid (a service's, an elevated one's)
            if pid == ppid:
                ctypes.set_last_error(5)    # ERROR_ACCESS_DENIED
                return None
            return real_open(access, inherit, pid)

        def plant(eid, ct):
            p = os.path.join(d, eid + '.json')
            with open(p, 'w', encoding='utf-8') as fo:
                json.dump({'id': eid, 'pid': ppid, 'ct': ct, 'kind': KIND, 'unit': 'src/' + eid + '.cpp', 'price': 3.0, 'state': 'run',
                           't': time.time(), 'beat': time.time()}, fo)
            return p
        k32.OpenProcess = denied
        try:
            fake = plant('r-denied-1', (real_ct or 0) - 10**7)   # its creation time 1 s before the process that holds the pid now
            ok_s, th = started_within(lambda: admit_ledger.reserve(KIND, 'src/p.cpp', price=3.0, poll_s=0.05), 1.0)
            gone = not os.path.exists(fake)
            if not gone:
                rm_retry(fake)
            th.join(5.0)
            row('D3 an entry whose pid is now a process this one may not open, with another creation time, is dead: the launch starts at once',
                real_ct is not None and ok_s and gone, f'ct {real_ct} started {ok_s} entry gone {gone}')
            same = plant('r-denied-2', real_ct)
            ok_s, th = started_within(lambda: admit_ledger.reserve(KIND, 'src/p.cpp', price=3.0, poll_s=0.05), 0.5)
            kept = os.path.exists(same)
            if kept:
                rm_retry(same)
            th.join(5.0)
            row('D3 control: the same unopenable pid with its own creation time is alive: its 3.0 GB holds the launch back',
                real_ct is not None and not ok_s and kept, f'ct {real_ct} started {ok_s} entry kept {kept}')
        finally:
            k32.OpenProcess = real_open


def main():
    if sys.argv[1:2] == ['--child']:
        return child(sys.argv[2:])
    keep = {k: os.environ.get(k) for k in ('WWE_BUILD_PARALLEL', 'WWE_NO_ADMIT', 'WWE_ADMIT_FAKE_MEM', 'WWE_ADMIT_LIVE_NAMES', 'WWE_ADMIT_PEAKS',
                                           'WWE_ADMIT_LEDGER', 'WWE_ALONE_FILE', 'WWE_ADMIT_CONFIG')}
    tmp = tempfile.mkdtemp(prefix='ledger_test_')
    try:
        for k in ('WWE_BUILD_PARALLEL', 'WWE_NO_ADMIT', 'WWE_ADMIT_LIVE_NAMES', 'WWE_ADMIT_LEDGER'):
            os.environ.pop(k, None)
        os.environ['WWE_ADMIT_PEAKS'] = os.path.join(tmp, 'peaks.jsonl')   # the ledger: tmp\ledger (beside the record)
        os.environ['WWE_ALONE_FILE'] = os.path.join(tmp, 'no_pause.lock')
        os.environ['WWE_ADMIT_CONFIG'] = os.path.join(HERE, 'admit.json')   # floor 4.0 / 4.0
        rows(tmp)
    finally:
        for k, v in keep.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
        shutil.rmtree(tmp, ignore_errors=True)
    print(f'ledger_test: {"all PASS" if not FAILS else f"{len(FAILS)} FAIL: " + "; ".join(FAILS)}')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
