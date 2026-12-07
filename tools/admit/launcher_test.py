r"""S115 GAMELAUNCH: every compile of the PC game build goes through the machine-wide reservation ledger (CMakeLists.txt sets
CMAKE_C_COMPILER_LAUNCHER / CMAKE_CXX_COMPILER_LAUNCHER to tools\admit\admit_ledger.py run), so tools\build.ps1 runs ninja at the thread count.
    py -I tools\admit\launcher_test.py     -> exit 0 only when every row PASSes AND each planted twin FAILs its row

0 load: fake memory (WWE_ADMIT_FAKE_MEM=@FILE, read again at every check; no process scan), a scratch ledger and price record; the "compiler" is a
short python child that writes the instant it started. Nothing is built: C1 configures this tree configure-only through tools\compile\syntax_cfg.py
(the store game_syntax uses; a few seconds when its key is new) and reads `ninja -t commands` there (a listing: nothing is compiled).
  C1 every compile line of the tree's own configure (the one game build, 'off') starts with the launcher
     `py -I <tree>/tools/admit/admit_ledger.py run --root <tree> --kind K -- <compiler>`: K = cc.generated for the generated code (wwe2k14_recomp.dir),
     cc.game_src for every other unit, C and C++.
  C2 the readers get the compiler's own line: syntax_cfg.commands (game_syntax, cvar_pp, pp_units, syntax_worker read through it) holds no launcher
     word, and game_syntax.flags_for of src/main.cpp holds none either. Twin S1 = the same lines without strip_launcher: flags_for keeps the
     launcher's words and C2 FAILs on it.
  W1 a game compile through the launcher waits while fake free memory is below its price (its unit's record 3.0 GB; 3.0 GB already running;
     7.5 GB free over the 4.0 GB floor) and starts once free memory rises (20 GB) while the other launch still runs. Twin T1 = the same compile
     without the launcher (the build before this lane): it starts at once on the same memory and W1 FAILs on it.
  N1 (S115 ANDROIDLEDGER) a launch with --no-record (a chained sccache: its compile runs outside the job object) runs and records no peak. Twin T3 =
     the same launch without --no-record: its peak is recorded (N1's check would FAIL on it).
  F1 a never-seen unit is priced at least at its kind's admit.json row (cc.game_src) when its kind's only record is a tiny unit (0.1 GB): with
     3.0 GB running and less than the row free above the floor it waits, and starts when the other launch ends. Twin T2 = the ledger's plain
     run() (priced at the kind's largest recent unit, 0.1 GB): it starts at once and F1 FAILs on it.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, 'tools', 'compile'))
import admit_ledger  # noqa: E402
import admit_peaks  # noqa: E402
import syntax_cfg  # noqa: E402
import game_syntax  # noqa: E402
import proc  # noqa: E402

LAUNCH_RE = re.compile(r'^py -I (\S+)/tools/admit/admit_ledger\.py run --root (\S+) --kind (\S+) -- (\S+) ')
STARTED = 'import sys, time; open(sys.argv[1], "w").write(repr(time.time()))'
FAILS = []


def row(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + ('' if ok else f'  -- {detail}'), flush=True)
    if not ok:
        FAILS.append(name)


def configured_rows():
    main = game_syntax.main_checkout(ROOT)
    if not main:
        row('C1 the tree configures (syntax_cfg)', False, 'no main checkout (git)')
        return
    try:
        bdir, src, _key, _fresh, _lines = syntax_cfg.ensure(syntax_cfg.WorkTree(ROOT), main, 'off')
    except (syntax_cfg.Unavailable, syntax_cfg.ConfigureFailed) as e:
        row('C1 the tree configures (syntax_cfg)', False, f'{type(e).__name__}: {e}')
        return
    ninja = game_syntax.find_ninja()
    r = proc.run([ninja, '-C', bdir, '-t', 'commands'], timeout=300)
    raw = [ln for ln in (r.stdout or '').splitlines() if ' -c ' in ln]
    bad, kinds, langs = [], {}, set()
    for ln in raw:
        m = LAUNCH_RE.match(ln)
        want = 'cc.generated' if '/wwe2k14_recomp.dir/' in ln else 'cc.game_src'
        if not m or m.group(3) != want:
            bad.append(ln[:200])
            continue
        kinds[want] = kinds.get(want, 0) + 1
        langs.add(os.path.basename(m.group(4)).lower())
    row('C1 every compile line of the tree\'s own configure carries the launcher, kind cc.generated for the generated code and cc.game_src for the rest '
        '(C and C++)', r.returncode == 0 and len(raw) >= 500 and not bad and len(kinds) == 2 and len(langs) >= 2,
        f'rc {r.returncode}, {len(raw)} lines, {len(bad)} without the launcher or with the wrong kind (first: {bad[:1]}), kinds {kinds}, compilers {sorted(langs)}')
    print(f'  ({len(raw)} compile lines: {kinds}; compilers {sorted(langs)})')

    lines = syntax_cfg.commands(ROOT, main, 'off')
    m2 = main.replace('\\', '/')
    words = ('admit_ledger', '--kind', '--root')
    fl = game_syntax.flags_for(lines, m2, 'src/main.cpp')
    row('C2 the readers see the compiler\'s own line: syntax_cfg.commands holds no launcher word and flags_for(src/main.cpp) holds none',
        len(lines) == len(raw) and not [ln for ln in lines if 'admit_ledger' in ln] and fl and not [t for t in fl if any(w in t for w in words)],
        f'{len(lines)} lines vs {len(raw)}; flags {fl[:6]}')
    twin = syntax_cfg._rewrite(raw, src, main)
    tfl = game_syntax.flags_for(twin, m2, 'src/main.cpp')
    row('S1 the planted twin (the lines without strip_launcher) FAILS C2: flags_for keeps the launcher\'s words',
        any(any(w in t for w in words) for t in tfl), f'flags {tfl[:6]}')


def set_mem(memf, phys, commit):
    tmp = memf + '.tmp'
    with open(tmp, 'w', encoding='utf-8') as f:
        f.write('%s %s' % (phys, commit))
    os.replace(tmp, memf)


class Holder:
    """one running reservation of this process (a launch of another build already compiling), released by .stop()"""

    def __init__(self, unit, price):
        self.ev, self.up = threading.Event(), threading.Event()
        self.th = threading.Thread(target=self._go, args=(unit, price), daemon=True)
        self.th.start()
        self.up.wait(10)

    def _go(self, unit, price):
        with admit_ledger.reserve('cc.game_src', unit, price=price, poll_s=0.05):
            self.up.set()
            self.ev.wait(60)

    def stop(self):
        self.ev.set()
        self.th.join(10)


def compile_cmd(tmp, name, marker):
    return [sys.executable, '-c', STARTED, marker, '-c', os.path.join(tmp, 'src', name), '-o', name + '.obj']


def launcher_cmd(tmp, name, marker):
    return [sys.executable, '-I', os.path.join(HERE, 'admit_ledger.py'), 'run', '--root', tmp, '--kind', 'cc.game_src', '--'] + compile_cmd(tmp, name, marker)


def wait_for(path, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if os.path.exists(path):
            return True
        time.sleep(0.05)
    return os.path.exists(path)


def memory_rows(tmp):
    memf = os.path.join(tmp, 'mem.txt')
    os.environ['WWE_ADMIT_FAKE_MEM'] = '@' + memf
    os.makedirs(os.path.join(tmp, 'src'), exist_ok=True)

    # W1 / T1: the unit's own record prices it at 3.0 GB
    os.environ['WWE_ADMIT_PEAKS'] = os.path.join(tmp, 'peaks_w1.jsonl')
    admit_peaks.record('cc.game_src', 'src/w1.cpp', 3.0)
    set_mem(memf, 7.5, 7.5)
    hold = Holder('src/hold_w1.cpp', 3.0)
    marker = os.path.join(tmp, 'w1.started')
    p = subprocess.Popen(launcher_cmd(tmp, 'w1.cpp', marker), cwd=tmp, env=dict(os.environ), stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    early = wait_for(marker, 3.0)
    set_mem(memf, 20, 20)
    later = wait_for(marker, 15.0)
    held = later and not hold.ev.is_set()   # the start was seen before hold.stop() below: it started while the other launch still ran
    hold.stop()
    out, err = p.communicate(timeout=60)
    row('W1 a game compile through the launcher waits while fake free memory is below its price (3.0 GB unit, 3.0 GB running, 7.5 GB free, 4.0 floor) '
        'and starts once free memory rises (20 GB) while the other launch still runs',
        not early and later and held and p.returncode == 0, f'started early {early}, after the rise {later}, rc {p.returncode} {err[-300:]}')

    set_mem(memf, 7.5, 7.5)
    hold = Holder('src/hold_t1.cpp', 3.0)
    marker = os.path.join(tmp, 't1.started')
    q = subprocess.Popen(compile_cmd(tmp, 'w1.cpp', marker), cwd=tmp, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    early = wait_for(marker, 3.0)
    hold.stop()
    q.communicate(timeout=60)
    row('T1 the planted twin (the same compile without the launcher, the build before this lane) FAILS W1: it starts at once on the same memory', early,
        'it did not start')

    # F1 / T2: the kind's only record is a tiny unit; the unit itself was never seen
    os.environ['WWE_ADMIT_PEAKS'] = os.path.join(tmp, 'peaks_f1.jsonl')
    admit_peaks.record('cc.game_src', 'src/tiny.c', 0.1)
    cfg = json.load(open(os.environ['WWE_ADMIT_CONFIG'], encoding='utf-8'))
    krow = cfg['kinds']['cc.game_src']
    rp = max(float(krow['reserve_phys_gb']), float(krow['reserve_commit_gb']))
    free = 4.0 + 3.0 + rp * 0.8   # above the floor: 3.0 running + 0.8 of the row: the row does not fit, the tiny record does
    set_mem(memf, free, free)
    hold = Holder('src/hold_f1.cpp', 3.0)
    marker = os.path.join(tmp, 'f1.started')
    p = subprocess.Popen(launcher_cmd(tmp, 'f1.cpp', marker), cwd=tmp, env=dict(os.environ), stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    early = wait_for(marker, 3.0)
    hold.stop()
    later = wait_for(marker, 15.0)
    out, err = p.communicate(timeout=60)
    row('F1 a never-seen unit is priced at least at its kind\'s admit.json row (%.1f GB), not at the tiny unit the kind recorded (0.1 GB): it waits '
        'with %.1f GB free and 3.0 GB running, and starts when that launch ends' % (rp, free),
        not early and later and p.returncode == 0, f'started early {early}, after the release {later}, rc {p.returncode} {err[-300:]}')

    hold = Holder('src/hold_t2.cpp', 3.0)
    marker = os.path.join(tmp, 't2.started')
    res = {}
    th = threading.Thread(target=lambda: res.setdefault('r', admit_ledger.run(compile_cmd(tmp, 'f2.cpp', marker), 'cc.game_src', 60, cwd=tmp, root=tmp,
                                                                              poll_s=0.05)), daemon=True)
    th.start()
    early = wait_for(marker, 3.0)
    hold.stop()
    th.join(30)
    row('T2 the planted twin (the ledger\'s plain run(): the kind\'s largest recent unit, 0.1 GB) FAILS F1: it starts at once', early, 'it waited')

    # N1 / T3 (S115 ANDROIDLEDGER): --no-record admits and runs the command and records no peak; the same launch without it records one
    os.environ['WWE_ADMIT_PEAKS'] = os.path.join(tmp, 'peaks_n1.jsonl')
    set_mem(memf, 100, 100)
    marker = os.path.join(tmp, 'n1.started')
    cmd = launcher_cmd(tmp, 'n1.cpp', marker)
    cmd.insert(cmd.index('--'), '--no-record')
    p = subprocess.run(cmd, cwd=tmp, env=dict(os.environ), capture_output=True, text=True, timeout=60)
    got = admit_peaks.price('cc.game_src', 'src/n1.cpp')
    row('N1 a launch with --no-record runs (exit 0) and records no peak for its unit', p.returncode == 0 and os.path.exists(marker) and got[1] != 'own',
        f'rc {p.returncode}, started {os.path.exists(marker)}, price {got} {p.stderr[-300:]}')
    marker = os.path.join(tmp, 't3.started')
    p = subprocess.run(launcher_cmd(tmp, 't3.cpp', marker), cwd=tmp, env=dict(os.environ), capture_output=True, text=True, timeout=60)
    got = admit_peaks.price('cc.game_src', 'src/t3.cpp')
    row('T3 the planted twin (the same launch without --no-record) records its peak, so N1\'s check would FAIL on it', p.returncode == 0 and got[1] == 'own',
        f'rc {p.returncode}, price {got} {p.stderr[-300:]}')


def main():
    keep = {k: os.environ.get(k) for k in ('WWE_BUILD_PARALLEL', 'WWE_NO_ADMIT', 'WWE_ADMIT_FAKE_MEM', 'WWE_ADMIT_LIVE_NAMES', 'WWE_ADMIT_PEAKS',
                                           'WWE_ADMIT_LEDGER', 'WWE_ALONE_FILE', 'WWE_ADMIT_CONFIG')}
    tmp = tempfile.mkdtemp(prefix='launcher_test_')
    try:
        configured_rows()
        for k in ('WWE_BUILD_PARALLEL', 'WWE_NO_ADMIT', 'WWE_ADMIT_LIVE_NAMES'):
            os.environ.pop(k, None)
        os.environ['WWE_ADMIT_LEDGER'] = os.path.join(tmp, 'ledger')
        os.environ['WWE_ALONE_FILE'] = os.path.join(tmp, 'no_pause.lock')
        os.environ['WWE_ADMIT_CONFIG'] = os.path.join(HERE, 'admit.json')   # floor 4.0 / 4.0, the kinds' rows
        memory_rows(tmp)
    finally:
        for k, v in keep.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
        shutil.rmtree(tmp, ignore_errors=True)
    print(f'launcher_test: {"all PASS" if not FAILS else f"{len(FAILS)} FAIL: " + "; ".join(FAILS)}')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
