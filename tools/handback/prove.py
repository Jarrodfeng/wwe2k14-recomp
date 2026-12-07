#!/usr/bin/env python3
r"""S110 PROVE: run a lane's whole proof as ONE call and print one short verdict ("q multi for proof runs").
The idea of tools\q\q.py multi (reads) and tools\edit\medit.py (edits): do not ask the agent to batch, give it a call that IS a batch.

  py -I tools\handback\prove.py PROOFFILE [--jobs N] [--keep-going | --stop-on-fail] [--root DIR] [--print]
  py -I tools\handback\prove.py --rerun-failed PROOFFILE        (only what did not PASS in its newest run of that same file, and what is new in it)

Start it as ONE background call; read the verdict; open a full log only for a FAIL. Between changes run only the one command you are working on.

PROOFFILE (a small text file written with the Write tool: no shell quoting) holds, one per line:
  - ONE command exactly as typed in PowerShell (`py -I tools\seats\bind_selftest.py`; `.\out\build\x.exe --selftest`). A `;` outside quotes
    refuses the file (exit 2): PowerShell's exit code of `a; b` is b's alone, so a failing `a` would read PASS. `a && b` is one command.
    The refusal names the env form below (S115 PROOFPARSE: V3WLIGHT's `$env:RDR_MAIN_CHECKOUT = ...; py ...` line refused its whole proof).
  - S115 PROOFPARSE: the prefix `env NAME=VALUE:` = run THIS command with the environment variable NAME set to VALUE (nothing else sees it;
    repeat the prefix for more variables). VALUE runs to the first `:` followed by a space, so a drive path needs no quotes
    (`env RDR_MAIN_CHECKOUT=C:\Users\me\repo: py -I tools\scene\wrestler_selftest.py`); a value holding `: ` is quoted ("..." or '...').
    It is the one supported way to set a variable for a command (never `$env:NAME = ...; command`).
  - `# comment` and blank lines (ignored)
  - the prefix `serial:` = a BARRIER in file order: every command above it has ended before it starts, it runs alone, the commands below it
    start after it ends (a build step, then below it the test that runs what it built); `timeout N:` = N seconds instead of the default
    1200; `expect-fail:` = the command runs a PLANTED FAULT and must report it (below); `env NAME=VALUE:` (above); the prefixes combine in any order
    (`serial: timeout 60: py -I x.py`, `expect-fail: .\out\tools\cs1b_unit.exe --plant no_guest_cpu`)
  - S115 PROVETOOLS: the prefix `build:` = the line is a BUILD step (never SLOW; a barrier like `serial:`). A command is a build by itself when
    it is `compile` / game_syntax.py, cmake / ninja / msbuild, a .ps1 script whose name holds `build` or a `build_*.py` script, unless the
    script's name says test (`test_*`, `*selftest*`, `*_lint`) (tools\handback\prove_times.py `kind`); everything else is a TEST.
  - the word `compile` = `py -I tools\compile\game_syntax.py --changed --build off` (S111 COMPILEOFF: the stream-free build only)
  - a line `base REF` = pass the REF to `compile --changed`
  - the word `lints`, or a command running tools\handback\check.py, is DROPPED with a printed line (Jarrod, 2026-11-29: the lints run once on
    the merged tip after a batch of merges, never in a lane's proof)
This tool holds NO list of which checks belong to which files: the agent names the commands, the tool only runs them together and reports.

Each command's stdout + stderr is captured to out\prove\<stamp>\NN_<slug>.txt under the root (scratch); nothing is interactive.
Commands between two `serial:` lines run side by side (default 3 at a time: real compiles, not a load test). --stop-on-fail starts
nothing new after the first failure (the rest are SKIP); the default is --keep-going.

PASS / FAIL come from the EXIT CODE. The one exception: an exit 0 whose summary line says a non-zero failure count (`failures: 2`,
`3 FAIL`, `1 failed`, `selftest: FAIL`) is `FAIL (exit 0, but its summary says failures)`. TIMEOUT = killed after its limit.
NONE = exit 0 but its own line STARTS with `NOTHING CHECKED` (game_syntax --changed on a diff that reaches no game unit): not a pass, not a fail.
EXPECT-FAIL (S111 PIECELINK review: a unit whose plant run exits 0 "= caught" while printing `FAIL (3 failed)` read as a FAIL): an
`expect-fail:` command PASSes, whatever its exit code, only when its output names a failing check (a failure count as above, or a line
that starts with FAIL) and holds no Traceback; anything else is `FAIL (expect-fail: ...)` (a twin seen only through a crash is not caught).
A unit with its own --expect-fail switch (it inverts its exit code itself) needs no prefix.
The summary line of a command, by generic rules in this order (the last line of the first rule that matches): `NOTHING CHECKED`,
`selftest: OK|PASS|FAIL`, `failures: N`, `total: N PASS, N FAIL`, `PASS: N unit-builds`, `N checks, N failed`, else the last non-empty line.

Verdict: one line per command `PASS|FAIL|TIMEOUT|SKIP|NONE  12.3 s  [BUILD  |SLOW  ][HOLLOW-TWINS  ]<command, cut>  |  <summary>`: the step's own
wall time; BUILD = a build step; SLOW = a TEST step over 10 s (S115 PROVETOOLS, Jarrod 2026-12-05: "all these tests theoretically can be very
quick, and we should maintain that"); HOLLOW-TWINS = its output says `real arm FAILED` and a twin `caught` (the twins prove nothing: S112
CROWDCULL-GPU), with a line under it. `py -I tools\handback\prove_times.py --proof LOG` lists a saved run's steps sorted by time.
Test hook: `--test-secs SUBSTR=N` (repeatable) reports N seconds for every command whose line holds SUBSTR (prove_times_selftest: no sleeps).
Under a FAIL up to 12 lines that carry the
failure (FAIL / error / PROBLEM / Traceback, and the two lines after the first) and the log path; last line
`prove: N passed, M failed[, K NONE (...)][, S slow (TEST over 10 s: names)][, RERUN of R of C commands: ...], total T s (wall W s) -> exit 0|1|3`. Exit 0 only if every
command passed; 1 = a command did not pass; 3 = none failed but K checked nothing; 2 = the proof file is unusable (S115 PROOFPARSE: then too,
and on any crash of this tool, the last line is `prove: 0 passed, 1 failed (<why>) -> exit 2`, so a detached log never reads as a pass).
tools\handback\land_note.py checks a note's proof with parse_proof + refusal_lines before it commits (one parser).
--rerun-failed: a command's verdict is its newest one over this file's earlier runs; what is not PASS there (or new in the file) runs again, and
the total line says it was a RERUN and which runs the other PASS come from. The final proof before a hand-back is a full run.
The one piece of state: out\prove\<stamp>\result.json of each run, read only by --rerun-failed. 0 game runs."""
import argparse
import concurrent.futures
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prove_times as PT   # noqa: E402  (S115 PROVETOOLS: BUILD / TEST, SLOW, hollow twins)
TEST_SECS = []             # --test-secs: [(substring, seconds)] (the selftest's fixed elapsed times)

DEFAULT_TIMEOUT = 1200
CUT = 70
SHORTHAND_COMPILE = r'py -I tools\compile\game_syntax.py --changed%s --build off'
# The lints (tools\handback\check.py) are NOT a lane's proof (Jarrod, 2026-11-29 18:4x, S111: "Drop them, that's literally half the time"):
# they run once on the merged tip after a batch of merges. A proof line `lints`, or one that runs check.py, is dropped and named.
LINTS_RUN = re.compile(r'(?:^|[\s\\/"\'])check\.py\b')
DROPPED = []
NOTHING_CHECKED = re.compile(r'^\s*NOTHING CHECKED\b')       # the tool's own verdict line STARTS with it (a check that merely names it is not one)
SUMMARY_RULES = (
    NOTHING_CHECKED,
    re.compile(r'selftest:\s*(?:OK|PASS|FAIL)'),
    re.compile(r'\bfailures:\s*\d+'),
    re.compile(r'\btotal:\s*\d+ PASS,\s*\d+ FAIL'),
    re.compile(r'\bPASS:\s*\d+ unit-builds'),
    re.compile(r'\b\d+ checks?, \d+ failed'),
)
FAIL_COUNTS = (
    re.compile(r'\bfailures:\s*([1-9]\d*)'),
    re.compile(r'\b([1-9]\d*) FAIL\b'),
    re.compile(r'\b([1-9]\d*) failed\b'),
    re.compile(r'selftest:\s*(FAIL)'),
)
FAIL_LINE = re.compile(r'\bFAIL|(?i:error)|PROBLEM|Traceback')
CHECK_FAIL = re.compile(r'^\s*FAIL\b')   # expect-fail: a check's own FAIL line ("FAIL  <check>", "FAIL  5 check(s) failed")


class Cmd:
    def __init__(self, raw, line, serial, timeout, lineno, shorthand, expect_fail=False, env=None):
        self.raw, self.line, self.serial, self.timeout, self.lineno, self.shorthand, self.expect_fail = raw, line, serial, timeout, lineno, shorthand, expect_fail
        self.env = dict(env or {})   # S115 PROOFPARSE: the `env NAME=VALUE:` prefixes of this line
        self.verdict, self.secs, self.rc, self.log, self.summary, self.excerpt = 'SKIP', 0.0, None, None, '', []
        self.kind, self.slow, self.hollow = PT.kind(raw, line), False, False


def two_commands(line):
    """a `;` outside quotes: PowerShell's exit code of `a; b` is b's alone (a failing `a` would read PASS)"""
    return ';' in re.sub(r'"(?:[^"`]|`.)*"|\'(?:[^\']|\'\')*\'', '', line)


ENV_PREFIX = re.compile(r'env\s+([A-Za-z_][A-Za-z0-9_]*)=("[^"]*"|\'[^\']*\'|\S*?):\s+')   # S115 PROOFPARSE: `env NAME=VALUE: command`
ENV_FORM = 'env NAME=VALUE: command'


def refusal_lines(bad, text):
    """S115 PROOFPARSE: the lines a refused proof file prints (prove.py's main, and tools\\handback\\land_note.py before it commits)"""
    src = text.splitlines()
    out = ['prove: line %d: two commands on one line (`a; b`: PowerShell\'s exit code is the last one\'s alone, a failing `a` would read PASS): %s'
           % (n, src[n - 1].strip() if 0 < n <= len(src) else '') for n in bad]
    out.append('prove: one command per line (`a && b` is fine); to set an environment variable for ONE command use the prefix `%s` '
               '(e.g. `env RDR_MAIN_CHECKOUT=C:\\path\\to\\main: py -I tools\\x_selftest.py`), never `$env:NAME = ...; command`' % ENV_FORM)
    return out


def refused_verdict(why):
    """S115 PROOFPARSE: the verdict line of a proof that never ran: the `prove: N passed, M failed` shape, so its reader never takes it for a pass"""
    return 'prove: 0 passed, 1 failed (%s) -> exit 2' % why


def parse_proof(text):
    """-> (cmds, base, bad line numbers). A line's prefixes (serial:, timeout N:, expect-fail:, env NAME=VALUE:) in any order, then a command or a shorthand word."""
    cmds, base, rows, bad = [], None, [], []
    for no, ln in enumerate(text.splitlines(), 1):
        s = ln.strip()
        if not s or s.startswith('#'):
            continue
        m = re.match(r'base\s+(\S+)$', s)
        if m:
            base = m.group(1)
            continue
        serial, timeout, expect, rest, env = False, DEFAULT_TIMEOUT, False, s, {}
        while True:
            m = ENV_PREFIX.match(rest)
            if m:
                v = m.group(2)
                env[m.group(1)] = v[1:-1] if len(v) >= 2 and v[0] == v[-1] and v[0] in '"\'' else v
                rest = rest[m.end():]
                continue
            if re.match(r'serial:\s*', rest):
                serial, rest = True, re.sub(r'^serial:\s*', '', rest)
                continue
            if re.match(r'build:\s*', rest):   # S115 PROVETOOLS: a build step (kind from the raw line): a barrier, never SLOW
                serial, rest = True, re.sub(r'^build:\s*', '', rest)
                continue
            if re.match(r'expect-fail:\s*', rest):
                expect, rest = True, re.sub(r'^expect-fail:\s*', '', rest)
                continue
            m = re.match(r'timeout\s+(\d+)\s*:\s*', rest)
            if m:
                timeout, rest = int(m.group(1)), rest[m.end():]
                continue
            break
        if rest and two_commands(rest):
            bad.append(no)
        elif rest:
            rows.append((s, rest, serial, timeout, no, expect, env))
    del DROPPED[:]
    for raw, rest, serial, timeout, no, expect, env in rows:
        if rest == 'lints' or LINTS_RUN.search(rest):  # Jarrod 2026-11-29: the lints run once on the merged tip, never in a lane's proof
            DROPPED.append(raw)
            continue
        short = rest if rest == 'compile' else None
        line = SHORTHAND_COMPILE % (' ' + base if base else '') if rest == 'compile' else rest
        # S112 SEATCAP: a BUILD line is a barrier by itself (the exe line below it ran 0.8 s into a 5.4 s build: "not recognized"); a note that
        # forgets `serial:` on its build step can no longer race its own test
        serial = serial or bool(BUILD_LINE.search(line))
        cmds.append(Cmd(raw, line, serial, timeout, no, short, expect, env))
    return cmds, base, bad


def git_top(path):
    try:
        r = subprocess.run(['git', '-C', path, 'rev-parse', '--show-toplevel'], capture_output=True, text=True, timeout=30)
        if r.returncode == 0 and r.stdout.strip():
            return os.path.normpath(r.stdout.strip())
    except (OSError, subprocess.TimeoutExpired):
        pass
    return None


def powershell():
    return shutil.which('pwsh') or shutil.which('powershell') or 'powershell'


def kill_tree(p):
    if os.name == 'nt':
        subprocess.run(['taskkill', '/T', '/F', '/PID', str(p.pid)], capture_output=True)
    else:
        p.kill()


BUILD_LINE = re.compile(r'(?:^|[\s\\/])[\w-]*build[\w-]*\.ps1\b', re.I)   # tools\x\build_y.ps1 / build.ps1 / fast_build.ps1: a build step = a barrier
_REL_EXE = re.compile(r'^(?![A-Za-z]:|[.&\\/"\'])[\w.-]+[\\/][^\s"\']*\.exe(?=\s|$)', re.I)


def ps_line(line):
    """S112 (CUTFRONT, LADDERBELT: the same false FAIL twice): PowerShell reads a line that starts with a RELATIVE exe path (`out\\tools\\x.exe ...`)
    as a module name ("The module 'out' could not be loaded"); the call operator and `.\\` run it. An absolute path, `.\\x`, `& x` or a plain
    command is left as written."""
    return '& .\\' + line if _REL_EXE.match(line) else line


def run_one(c, idx, outdir, root, shell):
    slug = re.sub(r'[^A-Za-z0-9]+', '_', c.line)[:40].strip('_') or 'cmd'
    c.log = os.path.join(outdir, '%02d_%s.txt' % (idx, slug))
    # S115 PCHOPT: WWE2K14_PROOF_BUILD=1 tells the build scripts that read it (tools\assets\build_viewer.ps1, tools\android\build_launcher.ps1) to compile at -O1;
    # the play and release builds (tools\build.ps1, make_release.ps1, build_all.ps1) never read it and stay at full optimisation.
    env = dict(os.environ, PYTHONIOENCODING='utf-8', PYTHONUTF8='1', WWE2K14_PROOF_BUILD='1')
    env.update(c.env)   # S115 PROOFPARSE: the line's `env NAME=VALUE:` prefixes, this command only
    t0 = time.time()
    with open(c.log, 'wb') as f:
        try:
            p = subprocess.Popen([shell, '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-Command', ps_line(c.line)], cwd=root, stdin=subprocess.DEVNULL,
                                 stdout=f, stderr=subprocess.STDOUT, env=env)
        except OSError as e:
            f.write(('could not start: %r\n' % e).encode())
            c.verdict, c.rc, c.secs = 'FAIL', -1, 0.0
            return
        try:
            c.rc = p.wait(timeout=c.timeout)
            c.verdict = 'PASS' if c.rc == 0 else 'FAIL'
        except subprocess.TimeoutExpired:
            kill_tree(p)
            p.wait()
            c.rc, c.verdict = None, 'TIMEOUT'
    c.secs = next((s for sub, s in TEST_SECS if sub in c.line), time.time() - t0)


def read_log(path):
    try:
        with open(path, 'rb') as f:
            return f.read().decode('utf-8', 'replace').replace('\r\n', '\n').replace('\r', '\n').split('\n')
    except OSError:
        return []


def summarize(c):
    lines = [x.rstrip() for x in read_log(c.log)]
    nonempty = [x for x in lines if x.strip()]
    found = None
    for rule in SUMMARY_RULES:
        hit = [x for x in nonempty if rule.search(x)]
        if hit:
            found = hit[-1]
            break
    if found is None:
        found = nonempty[-1] if nonempty else '(no output)'
    c.summary = found.strip()[:160]
    c.hollow = PT.hollow_twins(nonempty)
    if c.expect_fail and c.verdict != 'TIMEOUT':   # a planted fault: caught = a failing check in its output, never a crash
        crashed = any(x.startswith('Traceback') for x in lines)
        caught = not crashed and any(r.search(x) for x in nonempty for r in FAIL_COUNTS + (CHECK_FAIL,))
        if caught:
            c.verdict, c.summary = 'PASS', ('planted fault caught (exit %s): %s' % (c.rc, c.summary))[:160]
        else:
            c.verdict = 'FAIL (expect-fail: %s)' % ('it crashed: a twin seen only through a crash is not caught' if crashed else 'the planted fault was NOT caught: no failing check in its output')
            c.excerpt = [x[:200] for x in nonempty[-5:]]
        return
    if c.verdict == 'PASS' and NOTHING_CHECKED.search(c.summary):
        c.verdict = 'NONE'
        c.excerpt = ['NOT A PASS: its own line says it checked nothing (drop it from this proof, or name a check that reaches what changed)']
    if c.verdict == 'PASS' and any(r.search(c.summary) for r in FAIL_COUNTS):
        c.verdict = 'FAIL (exit 0, but its summary says failures)'
    if c.verdict.startswith('FAIL') or c.verdict == 'TIMEOUT':
        if c.verdict == 'TIMEOUT':
            c.excerpt = ['(killed after %d s) last output:' % c.timeout] + [x[:200] for x in nonempty[-5:]]
        else:
            idx = [i for i, x in enumerate(lines) if FAIL_LINE.search(x)]
            pick = []
            if idx:
                pick = lines[idx[0]:idx[0] + 3]
                pick += [lines[i] for i in idx[1:] if i > idx[0] + 2]
            else:
                pick = nonempty[-5:]
            c.excerpt = [x[:200] for x in pick if x.strip()][:12]


def run_all(cmds, outdir, root, jobs, stop_on_fail):
    shell = powershell()
    stop = threading.Event()
    idx = {id(c): i + 1 for i, c in enumerate(cmds)}

    def work(c):
        if stop.is_set():
            return
        run_one(c, idx[id(c)], outdir, root, shell)
        if stop_on_fail and c.verdict != 'PASS':
            stop.set()

    def batch(group):
        with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, jobs)) as ex:
            list(ex.map(work, group))
    group = []
    for c in cmds:              # file order; a serial: command is a barrier: what is above it ends first, it runs alone, what is below starts after it
        if not c.serial:
            group.append(c)
            continue
        batch(group)
        group = []
        work(c)
    batch(group)
    for c in cmds:
        if c.log and os.path.exists(c.log):
            summarize(c)


def cut(s, n=CUT):
    return s if len(s) <= n else s[:n - 3] + '...'


def newest_verdicts(proof_dir, proof_abs):
    """{raw line: (verdict, stamp)}: each command's NEWEST verdict over the earlier runs of this proof file (a rerun holds only its part)"""
    last = {}
    if not os.path.isdir(proof_dir):
        return last
    for d in sorted(os.listdir(proof_dir)):
        rp = os.path.join(proof_dir, d, 'result.json')
        try:
            with open(rp, encoding='utf-8') as f:
                data = json.load(f)
        except (OSError, ValueError):
            continue
        if os.path.normcase(data.get('proof', '')) == os.path.normcase(proof_abs):
            for r in data.get('results', []):
                last[r.get('raw')] = (r.get('verdict'), d)
    return last


def main(argv):
    try:
        sys.stdout.reconfigure(errors='backslashreplace')
    except (AttributeError, OSError):
        pass
    ap = argparse.ArgumentParser(prog='prove.py', description='run a lane\'s whole proof as one call')
    ap.add_argument('proof')
    ap.add_argument('--jobs', type=int, default=3)
    g = ap.add_mutually_exclusive_group()
    g.add_argument('--keep-going', action='store_true')
    g.add_argument('--stop-on-fail', action='store_true')
    ap.add_argument('--rerun-failed', action='store_true')
    ap.add_argument('--root', default=None)
    ap.add_argument('--print', dest='dry', action='store_true', help='print the resolved command lines and run nothing')
    ap.add_argument('--test-secs', action='append', default=[], metavar='SUBSTR=N', help='test hook: report N seconds for a command whose line holds SUBSTR')
    a = ap.parse_args(argv)
    TEST_SECS[:] = [(x.rsplit('=', 1)[0], float(x.rsplit('=', 1)[1])) for x in a.test_secs]
    try:
        with open(a.proof, encoding='utf-8-sig') as f:
            text = f.read()
    except OSError as e:
        print('prove: cannot read the proof file: %s' % e)
        print(refused_verdict('the proof file cannot be read: nothing ran'))
        return 2
    cmds, base, bad = parse_proof(text)
    for raw in DROPPED:
        print('prove: dropped `%s`: the lints run once on the merged tip, not in a lane\'s proof (Jarrod, 2026-11-29)' % raw)
    if bad:
        for x in refusal_lines(bad, text):
            print(x)
        print(refused_verdict('the proof file was refused: nothing ran'))
        return 2
    if not cmds:
        print('prove: the proof file holds no command')
        print(refused_verdict('the proof file holds no command: nothing ran'))
        return 2
    root = os.path.abspath(a.root) if a.root else (git_top(os.getcwd()) or os.getcwd())
    proof_abs = os.path.abspath(a.proof)
    if a.dry:
        for c in cmds:
            print('%s%s%s%s%s%s' % ('serial: ' if c.serial else '', 'build: ' if 'build:' in (PT.PREFIX.match(c.raw) or re.match('', '')).group(0) else '', 'timeout %d: ' % c.timeout if c.timeout != DEFAULT_TIMEOUT else '', 'expect-fail: ' if c.expect_fail else '',
                                      ''.join('env %s=%s: ' % kv for kv in sorted(c.env.items())), c.line))
        return 0
    pdir = os.path.join(root, 'out', 'prove')
    note = rerun = ''
    if a.rerun_failed:
        last = newest_verdicts(pdir, proof_abs)
        if not last:
            note = 'prove: --rerun-failed: no earlier run of this proof file under %s: running everything' % pdir
        else:
            keep = [c for c in cmds if last.get(c.raw, ('', ''))[0] != 'PASS']
            stood = sorted({last[c.raw][1] for c in cmds if c not in keep})
            if not keep:
                print('prove: --rerun-failed: every command of the file PASSed in its newest run (%s): nothing to run (the final proof before a hand-back '
                      'is a full run)' % ', '.join(stood))
                return 0
            if len(keep) < len(cmds):
                rerun = (', RERUN of %d of %d commands: the other %d PASS from run(s) %s, not this one; the final proof before a hand-back is a full run'
                         % (len(keep), len(cmds), len(cmds) - len(keep), ', '.join(stood)))
            note = 'prove: --rerun-failed: %d of the file\'s %d command(s) run again (not PASS in their newest run, or new in the file)' % (len(keep), len(cmds))
            cmds = keep
    stamp = time.strftime('%Y%m%d-%H%M%S')
    outdir, n = os.path.join(pdir, stamp), 1
    while True:
        try:
            os.makedirs(outdir)
            break
        except FileExistsError:
            n += 1
            outdir = os.path.join(pdir, '%s-%d' % (stamp, n))
    print('prove: %d command(s), up to %d at once%s, logs %s' % (len(cmds), a.jobs, ', stop on first failure' if a.stop_on_fail else '', os.path.relpath(outdir, root)))
    if note:
        print(note)
    sys.stdout.flush()
    t0 = time.time()
    run_all(cmds, outdir, root, a.jobs, a.stop_on_fail)
    wall = time.time() - t0
    passed = failed = none = 0
    for c in cmds:
        ok = c.verdict == 'PASS'
        passed += ok
        none += c.verdict == 'NONE'
        failed += (not ok and c.verdict != 'NONE')
        shown = cut(c.line)
        if c.verdict == 'SKIP':
            print('SKIP  0.0 s  %s  |  not started (--stop-on-fail)' % shown)
            continue
        c.slow = PT.slow(c.kind, c.secs)
        marks = ('BUILD  ' if c.kind == 'BUILD' else '') + ('SLOW  ' if c.slow else '') + ('HOLLOW-TWINS  ' if c.hollow else '')
        print('%s  %.1f s  %s%s  |  %s' % (c.verdict, c.secs, marks, shown, c.summary))
        if c.hollow:
            print('    ' + PT.HOLLOW_NOTE)
        if not ok:
            for x in c.excerpt:
                print('    ' + x)
            print('    log: ' + c.log)
    total = sum(c.secs for c in cmds)
    with open(os.path.join(outdir, 'result.json'), 'w', encoding='utf-8') as f:
        json.dump({'proof': proof_abs, 'results': [{'raw': c.raw, 'verdict': c.verdict, 'secs': round(c.secs, 1), 'rc': c.rc, 'kind': c.kind, 'slow': c.slow} for c in cmds]}, f, indent=1)
    code = 1 if failed else (3 if none else 0)
    slow = [PT.step_name(c.line) for c in cmds if c.slow]
    print('prove: %d passed, %d failed%s%s%s, total %.1f s (wall %.1f s) -> exit %d' % (
        passed, failed, ', %d NONE (checked nothing: not a pass)' % none if none else '',
        ', %d slow (TEST over %d s: %s)' % (len(slow), PT.SLOW_SECS, ', '.join(slow)) if slow else '', rerun, total, wall, code))
    return code


def run_main(argv):
    """S115 PROOFPARSE: a crash of this tool still ends its output (a detached log) with a failing verdict line"""
    try:
        return main(argv)
    except SystemExit:
        raise
    except BaseException:
        import traceback
        traceback.print_exc(file=sys.stdout)
        print(refused_verdict('prove.py crashed before its verdict: see the Traceback above'))
        sys.stdout.flush()
        return 2


if __name__ == '__main__':
    sys.exit(run_main(sys.argv[1:]))
