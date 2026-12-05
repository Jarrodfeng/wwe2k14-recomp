r"""S112 ADMITSTALL: the build share (tools\admit\admit_py.py, tools\admit\Admit.ps1) answers at once where the admission queue stalled.
    py -I tools\admit\share_test.py      -> exit 0 only when every row PASSes AND each planted twin FAILs the stall row

The stall, as S112's history rows show it: commit left about 11 GB with 0 queue holders (the memory was held outside any build), a cc.tool build asking
16 with the queue's minimum of a quarter (4 x 2 GB + the 4 GB floor = 12 GB): it waited until its 30 min cap. The planted twin is the share with the old
minimum put back (below a quarter of the want it answers 0 = wait): it must FAIL the stall row, in Python and in PowerShell.
0 load: fake memory (WWE_ADMIT_FAKE_MEM), a pause file in a scratch folder, trivial children only; about 30 s.
S112 ADMITGUARD (the G rows): three asks a moment apart, each after the one before has started its compiles (idle copies of PING.EXE under a test name,
WWE_ADMIT_LIVE_NAMES), must be sized so the three builds' peaks fit the commit above the floor. Their planted twin is the once-per-build read (the live
scan put back to nothing): it gives every ask the same share and must FAIL the G rows, in Python and in PowerShell.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import admit_py  # noqa: E402

PS1 = os.path.join(HERE, 'Admit.ps1')
CFG = os.path.join(HERE, 'admit.json')
PLANT_PY = ('    return max(1, n)   # a build always makes progress: never wait for memory',
            '    return n if n >= max(1, -(-int(want) // 4)) else 0   # (plant: the old queue minimum, a quarter of the want)')
PLANT_PS = ('  return [int][Math]::Max(1, $n)   # a build always makes progress: never wait for memory',
            '  if ($n -ge [Math]::Max(1, [Math]::Ceiling($Want / 4.0))) { return [int]$n }; return 0   # (plant: the old queue minimum)')
# S112 ADMITGUARD twins: the once-per-build read (the live compilers not counted)
GUARD_PY = ('    live = live_unreached(cfg)', '    live = (0, 0.0, 0.0)   # (plant: the once-per-build read)')
GUARD_PS = ('  $live = Get-AdmitLiveUnreached $Cfg', '  $live = @(0, 0.0, 0.0)   # (plant: the once-per-build read)')
FAKE_CC = 'admitguard_cc'          # the test's compiler name (an idle copy of PING.EXE): the real PC's compilers are never scanned under fake memory
GUARD_MEM = '22 22'                # 22 GB free and commit left, floor 4, cc.tool 2 GB each: room for 9 compiles
GUARD_WANT = 4                     # each of the three asks wants 4: 12 at once would need 24 GB above the floor
GUARD_ROOM = 22.0 - 4.0
GUARD_EXPECT = [4, 4, 1]           # 4 (8 GB), then 4 of the 5 that fit above A's 4 still to come, then the 1 left: 9 x 2 = 18 GB

FAILS = []


def row(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + ('' if ok else f'  -- {detail}'), flush=True)
    if not ok:
        FAILS.append(name)


def clean_env(**over):
    e = dict(os.environ)
    for k in ('WWE_BUILD_PARALLEL', 'WWE_NO_ADMIT', 'WWE_ADMIT_CONFIG', 'WWE2K14_RUNLOCK_TOKEN', 'WWE_ALONE_TOKEN'):
        e.pop(k, None)
    e.update(over)
    return e


def start_cc(exe, k):
    """k idle fake compilers (no window), alive about 60 s unless killed"""
    return [subprocess.Popen([exe, '-n', '60', '127.0.0.1'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                             creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0)) for _ in range(k)]


def stop_cc(procs):
    for p in procs:
        try:
            p.kill()
            p.wait(10)
        except Exception:
            pass


def three_asks(ask, exe):
    """A asks, starts its compiles, B asks, starts its own, C asks: -> ([A, B, C], seconds). Every fake compiler is killed before it returns."""
    procs, got, t0 = [], [], time.time()
    try:
        for _ in range(3):
            n = int(ask())
            got.append(n)
            procs += start_cc(exe, n)
    finally:
        stop_cc(procs)
    return got, time.time() - t0


def guard_rows(got, secs, label):
    """-> True when the three answers fit: their peaks sum to no more than the room above the floor."""
    total = sum(got) * 2.0
    ok = got == GUARD_EXPECT and total <= GUARD_ROOM + 1e-9
    row(f'{label}three asks {secs:.1f} s apart in all, each after the one before started its compiles, are sized to fit: {GUARD_EXPECT} '
        f'({sum(GUARD_EXPECT) * 2:.0f} GB of peaks <= {GUARD_ROOM:.0f} GB above the floor)', ok, f'got {got} = {total:.0f} GB')
    return ok


def stall_rows(share, label):
    """The rule on the S112 numbers (admit.json: cc.tool 2 GB each, syntax.worker 4 GB each, floor 4 GB). -> True when the stall row passed."""
    got = share(16, 2.0, 2.0, 11.0, 11.0, 4.0, 4.0)
    ok = got == 3
    row(f'{label}S1 the S112 stall: cc.tool asks 16 with 11 GB free and 11 GB commit left, 0 holders: 3 at once (the queue waited for 4)', ok, f'got {got}')
    return ok


def main():
    tmp = tempfile.mkdtemp(prefix='admitstall_')
    try:
        no_pause = os.path.join(tmp, 'no_alone.lock')   # never created: no pause
        # ---- the rule, pure
        stall_rows(admit_py.share, '')
        got = admit_py.share(1, 4.0, 4.0, 10.6, 9.6, 4.0, 4.0)
        row('S2 a syntax.worker asks 1 with commit left 9.6 GB: 1', got == 1, f'got {got}')
        got = admit_py.share(16, 2.0, 2.0, 5.0, 5.0, 4.0, 4.0)
        row('S3 not even one compile fits above the floor: 1, never a wait (a build always makes progress)', got == 1, f'got {got}')
        got = admit_py.share(16, 2.0, 2.0, 60.0, 60.0, 4.0, 4.0)
        row('S4 plenty free: the whole want', got == 16, f'got {got}')
        got = admit_py.share(16, 2.0, 2.0, 30.0, 9.0, 4.0, 4.0)
        row('S5 commit shorter than physical: commit decides (floor((9 - 4) / 2) = 2)', got == 2, f'got {got}')

        # ---- Python end to end: three asks at once under the S112 numbers all answer at once (no holder, no senior, no wait)
        for k in ('WWE_BUILD_PARALLEL', 'WWE_NO_ADMIT', 'WWE2K14_RUNLOCK_TOKEN', 'WWE_ALONE_TOKEN'):
            os.environ.pop(k, None)
        os.environ.update(WWE_ADMIT_FAKE_MEM='11 11', WWE_ALONE_FILE=no_pause, WWE_ADMIT_CONFIG=CFG)
        res = {}

        def ask(name, kind, want):
            t0 = time.time()
            with admit_py.hold(kind, want) as n:
                res[name] = (int(n), n.why, time.time() - t0)

        ths = [threading.Thread(target=ask, args=a) for a in (('a', 'cc.tool', 16), ('b', 'cc.tool', 16), ('c', 'syntax.worker', 1))]
        for t in ths:
            t.start()
        for t in ths:
            t.join(30)
        ok = all(k in res for k in 'abc') and res['a'][0] == 3 and res['b'][0] == 3 and res['c'][0] == 1 and max(v[2] for v in res.values()) < 5
        row('P1 three pools at once (cc.tool 16, cc.tool 16, syntax.worker 1) on 11 GB: 3, 3 and 1, each within 5 s', ok, f'{res}')
        row('P2 the answer names its rule (free memory)', all(k in res for k in 'abc') and all(v[1] == 'free memory' for v in res.values()), f'{res}')
        os.environ['WWE_BUILD_PARALLEL'] = '5'
        with admit_py.hold('cc.tool', 16) as n:
            row('P3 WWE_BUILD_PARALLEL=5 (the manual override): 5', int(n) == 5 and n.why == 'manual WWE_BUILD_PARALLEL', f'{int(n)} {n.why}')
        os.environ.pop('WWE_BUILD_PARALLEL', None)
        os.environ['WWE_ADMIT_FAKE_MEM'] = '100 100'
        with admit_py.hold('q.parse_worker', 8) as n:
            row('P4 a kind admit.json does not list takes the default kind (cc.tool): the whole want on 100 GB', int(n) == 8, f'{int(n)}')

        # ---- the alone pause: a pool that starts during a live pause waits for it, then answers
        pause = os.path.join(tmp, 'alone.lock')
        holder = os.path.join(tmp, 'hold_pause.py')
        with open(holder, 'w', encoding='utf-8') as f:
            f.write('import json, msvcrt, os, sys, time\n'
                    'fd = os.open(sys.argv[1], os.O_RDWR | os.O_CREAT)\n'
                    'rec = json.dumps({"pid": os.getpid(), "token": "t", "name": "share_test", "since": time.time(), "until": time.time() + 3})\n'
                    'os.write(fd, b"\\0" + rec.encode())\n'
                    'os.lseek(fd, 0, 0)\n'
                    'msvcrt.locking(fd, msvcrt.LK_NBLCK, 1)\n'
                    'print("locked", flush=True)\n'
                    'time.sleep(4)\n')
        hp = subprocess.Popen([sys.executable, '-I', holder, pause], stdout=subprocess.PIPE, text=True, env=clean_env())
        line = hp.stdout.readline().strip()
        os.environ['WWE_ALONE_FILE'] = pause
        t0 = time.time()
        with admit_py.hold('cc.tool', 4) as n:
            waited = time.time() - t0
        hp.wait(30)
        row('A1 a pool that starts during an alone run\'s live pause (3 s left) waits for it, then answers', line == 'locked' and 2.0 <= waited < 15 and int(n) == 4,
            f'holder said {line!r}, waited {waited:.1f} s, n {int(n)}')
        os.environ['WWE_ALONE_FILE'] = no_pause

        # ---- PowerShell end to end (Admit.ps1 Request-BuildParallel), the same numbers
        def ps(body, mem, **extra):
            r = subprocess.run(['pwsh', '-NoProfile', '-Command', body], capture_output=True, text=True, timeout=120,
                               env=clean_env(WWE_ADMIT_FAKE_MEM=mem, WWE_ALONE_FILE=no_pause, WWE_ADMIT_CONFIG=CFG, **extra))
            lines = [x.strip() for x in r.stdout.splitlines() if x.strip()]
            return r.returncode, (lines[-1] if lines else ''), r.stdout + r.stderr

        t0 = time.time()
        code, last, out = ps(f". '{PS1}'; Request-BuildParallel -Want 16 -Kind cc.tool; Release-BuildParallel", '11 11')
        row('W1 Request-BuildParallel -Want 16 (cc.tool) on 11 GB free / 11 GB commit, 0 holders: 3 at once', code == 0 and last == '3' and time.time() - t0 < 60,
            f'exit {code}, last {last!r}: {out}')
        row('W2 its line says the count and the memory it read, and that there is no queue',
            '[admit] 3 compiles at once (cc.tool: 16 asked; 11.0 GB free, commit left 11.0 GB' in out and 'no queue' in out, out)
        code, last, out = ps(f". '{PS1}'; Request-BuildParallel -Want 1 -Kind syntax.worker", '10 9.6')
        row('W3 a syntax.worker asks 1 with commit left 9.6 GB: 1', code == 0 and last == '1', f'exit {code}, last {last!r}: {out}')
        code, last, out = ps(f". '{PS1}'; Request-BuildParallel -Want 16 -Kind cc.sdk -Min 1", '100 100')
        row('W4 plenty free: the whole want (-Min is accepted and not used)', code == 0 and last == '16', f'exit {code}, last {last!r}: {out}')

        # ---- S112 ADMITGUARD: the compiles already running are counted at the peak they have not reached yet
        cc_dir = os.path.join(tmp, 'cc')
        os.makedirs(cc_dir)
        cc_exe = os.path.join(cc_dir, FAKE_CC + '.exe')
        shutil.copyfile(os.path.join(os.environ.get('SystemRoot', r'C:\Windows'), 'System32', 'PING.EXE'), cc_exe)
        os.environ.update(WWE_ADMIT_FAKE_MEM=GUARD_MEM, WWE_ADMIT_LIVE_NAMES=FAKE_CC)
        got, secs = three_asks(lambda: admit_py.size('cc.tool', GUARD_WANT), cc_exe)
        guard_rows(got, secs, 'G1 (Python) ')
        os.environ.pop('WWE_ADMIT_LIVE_NAMES', None)
        got, secs = three_asks(lambda: admit_py.size('cc.tool', GUARD_WANT), cc_exe)
        row('G2 under fake memory without WWE_ADMIT_LIVE_NAMES nothing is scanned (a test never counts the PC\'s real compiles): 4, 4, 4', got == [4, 4, 4], f'got {got}')

        def ps_ask():
            c, l, o = ps(f". '{PS1}'; Request-BuildParallel -Want {GUARD_WANT} -Kind cc.tool", GUARD_MEM, WWE_ADMIT_LIVE_NAMES=FAKE_CC)
            ps_out.append(o)
            return int(l) if c == 0 and l.isdigit() else -1
        ps_out = []
        got, secs = three_asks(ps_ask, cc_exe)
        guard_rows(got, secs, 'G3 (PowerShell) ')
        row('G4 the [admit] line names the live compiles it counted', any("live compiles'" in o and 'still to come' in o for o in ps_out), ' | '.join(ps_out))
        # the real-PC path (no fake memory): admit.json's live_compilers names a kind per process name
        procs = start_cc(cc_exe, 3)
        try:
            os.environ.pop('WWE_ADMIT_FAKE_MEM', None)
            cfg = admit_py._cfg() or {}
            cfg = dict(cfg, live_compilers={FAKE_CC: 'cc.tool'})
            lu = admit_py.live_unreached(cfg) if hasattr(admit_py, 'live_unreached') else (0, 0.0, 0.0)
        finally:
            stop_cc(procs)
            os.environ['WWE_ADMIT_FAKE_MEM'] = '11 11'
        row('G5 live_unreached (no fake memory) prices the 3 processes live_compilers names at cc.tool: 3 counted, about 6 GB still to come',
            lu[0] == 3 and 5.9 < lu[2] <= 6.0, f'{lu}')
        real = admit_py._cfg() or {}
        row('G6 admit.json live_compilers names clang++ (every build here) and lld-link, each with a kind admit.json has',
            isinstance(real.get('live_compilers'), dict) and {'clang++', 'lld-link'} <= set(real['live_compilers'])
            and all(v in real.get('kinds', {}) for v in real['live_compilers'].values()), f"{real.get('live_compilers')}")

        # ---- the planted twins: the old queue's minimum put back must FAIL the stall row
        twin_py = os.path.join(tmp, 'twin_py')
        os.makedirs(twin_py)
        with open(os.path.join(HERE, 'admit_py.py'), encoding='utf-8') as f:
            src = f.read()
        if PLANT_PY[0] not in src:
            row('T0 the Python plant line is in admit_py.py', False, PLANT_PY[0])
        else:
            with open(os.path.join(twin_py, 'admit_py_twin.py'), 'w', encoding='utf-8') as f:
                f.write(src.replace(PLANT_PY[0], PLANT_PY[1]))
            sys.path.insert(0, twin_py)
            import admit_py_twin  # noqa: E402
            print('-- planted twin (Python): the old minimum; its S1 must FAIL', flush=True)
            before = len(FAILS)
            passed = stall_rows(admit_py_twin.share, 'TWIN ')
            del FAILS[before:]
            row('T1 the Python twin FAILS the stall row (the detector can fail)', not passed)
        with open(PS1, encoding='utf-8') as f:
            psrc = f.read()
        if PLANT_PS[0] not in psrc:
            row('T2 the PowerShell plant line is in Admit.ps1', False, PLANT_PS[0])
        else:
            twin_ps = os.path.join(tmp, 'Admit_twin.ps1')
            with open(twin_ps, 'w', encoding='utf-8') as f:
                f.write(psrc.replace(PLANT_PS[0], PLANT_PS[1]))
            code, last, out = ps(f". '{twin_ps}'; Request-BuildParallel -Want 16 -Kind cc.tool", '11 11')
            print(f'-- planted twin (PowerShell): the old minimum answers {last!r}', flush=True)
            row('T3 the PowerShell twin FAILS the stall row (answers 0 = wait, not 3)', last == '0', f'last {last!r}: {out}')
        # S112 ADMITGUARD twins: the once-per-build read must FAIL the G rows
        if GUARD_PY[0] not in src:
            row('T4 the Python guard plant line is in admit_py.py', False, GUARD_PY[0])
        else:
            with open(os.path.join(twin_py, 'admit_py_guardtwin.py'), 'w', encoding='utf-8') as f:
                f.write(src.replace(GUARD_PY[0], GUARD_PY[1]))
            if twin_py not in sys.path:
                sys.path.insert(0, twin_py)
            import admit_py_guardtwin  # noqa: E402
            os.environ.update(WWE_ADMIT_FAKE_MEM=GUARD_MEM, WWE_ADMIT_LIVE_NAMES=FAKE_CC)
            got, secs = three_asks(lambda: admit_py_guardtwin.size('cc.tool', GUARD_WANT), cc_exe)
            os.environ.pop('WWE_ADMIT_LIVE_NAMES', None)
            print(f'-- planted twin (Python guard): the once-per-build read answers {got}', flush=True)
            before = len(FAILS)
            passed = guard_rows(got, secs, 'TWIN ')
            del FAILS[before:]
            row('T5 the Python guard twin FAILS the G row (the detector can fail)', not passed)
        if GUARD_PS[0] not in psrc:
            row('T6 the PowerShell guard plant line is in Admit.ps1', False, GUARD_PS[0])
        else:
            twin_gps = os.path.join(tmp, 'Admit_guardtwin.ps1')
            with open(twin_gps, 'w', encoding='utf-8') as f:
                f.write(psrc.replace(GUARD_PS[0], GUARD_PS[1]))

            def ps_twin():
                c, l, o = ps(f". '{twin_gps}'; Request-BuildParallel -Want {GUARD_WANT} -Kind cc.tool", GUARD_MEM, WWE_ADMIT_LIVE_NAMES=FAKE_CC)
                return int(l) if c == 0 and l.isdigit() else -1
            got, secs = three_asks(ps_twin, cc_exe)
            print(f'-- planted twin (PowerShell guard): the once-per-build read answers {got}', flush=True)
            before = len(FAILS)
            passed = guard_rows(got, secs, 'TWIN ')
            del FAILS[before:]
            row('T7 the PowerShell guard twin FAILS the G row (the detector can fail)', not passed)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print(f'share_test: {"all PASS" if not FAILS else f"{len(FAILS)} FAIL: " + "; ".join(FAILS)}')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
