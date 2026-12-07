r"""S110 PROVE: selftest of tools\handback\prove.py on fixtures built in temp folders (tiny python scripts as the "commands"), and of PLANTED
TWINS of the tool (the pattern of tools\edit\medit_selftest.py): each rule is first seen to FAIL against a copy of prove.py with one planted fault.

    py -I tools\handback\prove_selftest.py              the shipped tool's checks, every group (~5 s)
    py -I tools\handback\prove_selftest.py --plants     and the planted twins (~30 s; run when prove.py's verdict logic changes)

Exit 0 = every check passes on the shipped tool and (--plants) at least one check fails on every planted twin (a twin seen only through a
crash of the tool is NOT caught). The checks are in named groups (GROUPS); each twin runs only the group(s) its PLANTS row names, the ones
seen to catch it (S112 PLANTCASES: the whole suite per twin took ~6 min); a row naming no group is an error, a twin its groups no longer
catch is NOT CAUGHT. The twins run in child processes (`--suite PATH GROUPS`), 3 at a time. The shorthands are resolved with `--print`: the real
compile and lints never run here. Real short waits only (a 4.5 s sleeper, 1 s stamps); no busy loop. 0 game runs, writes only a temp folder.
S115 FASTTESTS-B (27 s -> ~5 s): the time was the groups' waits run one after another (1 s stamps, the 1.1 s rerun gaps, the mix waiting out its
sleeper to 6.2 s). The groups now run side by side (GROUP_JOBS threads, each its own temp root, the slow ones first); the tree-kill check reads the
sleeper's pid and waits on that process (ended at once by a whole-tree kill) instead of waiting for its marker; the barrier's stamps are 0.2 s
(its check is order only, never overlap); the rerun groups no longer sleep 1.1 s between runs (a run in the same second gets prove.py's own
`<stamp>-2` folder, which sorts after `<stamp>`, so newest_verdicts still reads the runs in order).
"""
import concurrent.futures
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
PROVE = os.path.join(HERE, 'prove.py')

# (name, [(pattern in prove.py (\r?\n for a line break), replacement)], (GROUPS names that catch it)): one planted fault each. A new plant:
# find its group from the check that catches it (the `twin NAME [...] caught by N check(s): CHECK` line; the check sits under the group's def).
PLANTS = [
    ('serial_runs_in_parallel', [(r"        if not c\.serial:", "        if True:")], ('serial',)),
    ('jobs_forced_to_one', [(r"max_workers=max\(1, jobs\)", "max_workers=1")], ('jobs',)),
    ('exit_code_ignored', [(r"c\.verdict = 'PASS' if c\.rc == 0 else 'FAIL'", "c.verdict = 'PASS'")], ('mix',)),
    ('failures_exception_dropped', [(r"if c\.verdict == 'PASS' and any\(r\.search\(c\.summary\) for r in FAIL_COUNTS\):", "if False:")], ('mix',)),
    ('summary_rules_ignored', [(r"for rule in SUMMARY_RULES:", "for rule in ():")], ('mix',)),
    ('no_failure_excerpt', [(r"c\.excerpt = \[x\[:200\] for x in pick if x\.strip\(\)\]\[:12\]", "c.excerpt = []")], ('mix',)),
    ('timeout_not_enforced', [(r"c\.rc = p\.wait\(timeout=c\.timeout\)", "c.rc = p.wait()")], ('mix',)),
    ('kill_not_the_tree', [(r"\['taskkill', '/T', '/F'", "['taskkill', '/F'")], ('mix',)),
    ('timeout_prefix_ignored', [(r"timeout, rest = int\(m\.group\(1\)\), rest\[m\.end\(\):\]", "timeout, rest = DEFAULT_TIMEOUT, rest[m.end():]")], ('mix',)),
    ('compile_shorthand_wrong', [(r"--changed%s --build off'", "--changed%s'")], ('shorthand',)),
    ('compile_shorthand_back_to_both', [(r"--changed%s --build off'", "--changed%s --build both'")], ('shorthand',)),
    ('lints_not_dropped', [(r"if rest == 'lints' or LINTS_RUN\.search\(rest\):", "if False:")], ('shorthand',)),
    ('rerun_runs_everything', [(r"keep = \[c for c in cmds if last\.get\(c\.raw, \('', ''\)\)\[0\] != 'PASS'\]", "keep = list(cmds)")], ('rerun_partial',)),
    ('rerun_without_state_silent', [(r"note = 'prove: --rerun-failed: no earlier run[^\r\n]*", "note = ''")], ('rerun',)),
    ('stop_on_fail_ignored', [(r"if stop_on_fail and c\.verdict != 'PASS':", "if False:")], ('stop_on_fail',)),
    ('skipped_counted_as_passed', [(r"ok = c\.verdict == 'PASS'", "ok = c.verdict in ('PASS', 'SKIP')")], ('stop_on_fail',)),
    ('command_not_cut', [(r"return s if len\(s\) <= n else s\[:n - 3\] \+ '\.\.\.'", "return s")], ('cut',)),
    ('tool_exit_always_zero', [(r"code = 1 if failed else \(3 if none else 0\)", "code = 0")], ('mix',)),
    ('stderr_not_captured', [(r"stderr=subprocess\.STDOUT", "stderr=subprocess.DEVNULL")], ('mix',)),
    ('comment_lines_run', [(r"if not s or s\.startswith\('#'\):", "if not s:")], ('mix',)),
    ('no_log_path_under_a_fail', [(r"print\('    log: ' \+ c\.log\)", "pass")], ('mix',)),
    ('empty_proof_file_accepted', [(r"holds no command: nothing ran'\)\)\r?\n        return 2", "holds no command: nothing ran'))\n        return 0")], ('proof_file',)),
    # S110 PROVE review
    ('serial_not_a_barrier', [(r"    for c in cmds:              # file order", "    for c in sorted(cmds, key=lambda c: c.serial):              # file order")], ('barrier',)),
    ('nothing_checked_reads_pass', [(r"        c\.verdict = 'NONE'", "        pass")], ('none',)),
    ('none_exits_zero', [(r"\(3 if none else 0\)", "0")], ('none',)),
    ('nothing_checked_beats_the_exit_code', [(r"if c\.verdict == 'PASS' and NOTHING_CHECKED\.search", "if NOTHING_CHECKED.search")], ('none',)),
    ('nothing_checked_anywhere_in_a_line', [(r"re\.compile\(r'\^\\s\*NOTHING CHECKED", "re.compile(r'NOTHING CHECKED")], ('none',)),
    ('two_commands_on_a_line_run', [(r"        if rest and two_commands\(rest\):", "        if False:")], ('two_commands',)),
    ('rerun_new_command_not_run', [(r"last\.get\(c\.raw, \('', ''\)\)\[0\] != 'PASS'", "c.raw in last and last[c.raw][0] != 'PASS'")], ('rerun_partial',)),
    ('rerun_newest_run_only', [(r"        if os\.path\.normcase\(data\.get\('proof', ''\)\) == os\.path\.normcase\(proof_abs\):",
                                "        if os.path.normcase(data.get('proof', '')) == os.path.normcase(proof_abs) and not last.clear():")], ('rerun_partial',)),
    ('rerun_not_said_on_the_total', [(r", rerun, total, wall, code\)", ", '', total, wall, code)")], ('rerun_partial',)),
    # S111 PIECELINK review: expect-fail:
    ('expect_fail_prefix_ignored', [(r"expect, rest = True, re\.sub", "expect, rest = False, re.sub")], ('expect_fail',)),
    ('expect_fail_crash_is_caught', [(r"crashed = any\(x\.startswith\('Traceback'\) for x in lines\)", "crashed = False")], ('expect_fail',)),
    ('expect_fail_any_output_is_caught', [(r"caught = not crashed and any\(r\.search\(x\) for x in nonempty for r in FAIL_COUNTS \+ \(CHECK_FAIL,\)\)", "caught = not crashed")], ('expect_fail',)),
    # S115 PROOFPARSE: the env prefix; a proof that never ran ends with a failing verdict line
    ('env_prefix_ignored', [(r"            m = ENV_PREFIX\.match\(rest\)", "            m = None")], ('env',)),
    ('env_not_passed_to_the_command', [(r"    env\.update\(c\.env\)", "    pass")], ('env',)),
    ('refusal_without_verdict', [(r"        print\(refused_verdict\('the proof file was refused: nothing ran'\)\)", "        pass")], ('two_commands',)),
    ('refusal_names_no_env_form', [(r"    out\.append\('prove: one command per line[^\r\n]*\r?\n[^\r\n]*\r?\n", "")], ('two_commands',)),
    ('crash_without_verdict', [(r"    sys\.exit\(run_main\(sys\.argv\[1:\]\)\)", "    sys.exit(main(sys.argv[1:]))")], ('proof_file',)),
]

FIXTURES = {
    'ok.py': "print('step one')\nprint('selftest: OK (3 checks)')\nprint('done')\n",
    'say.py': "import sys\nfor a in sys.argv[2:]:\n    print(a)\nsys.exit(int(sys.argv[1]))\n",
    'boom.py': "print('starting')\nraise RuntimeError('boom')\n",
    'sleeper.py': "import os, time\nopen('sleeper.pid', 'w').write(str(os.getpid()))\ntime.sleep(4.5)\nopen('slept.marker', 'w').write('x')\n",
    'stamp.py': ("import sys, time\nt0 = time.time()\ntime.sleep(float(sys.argv[2]) if len(sys.argv) > 2 else 1.0)\n"
                 "open(sys.argv[1] + '.stamp', 'w').write('%r %r' % (t0, time.time()))\n"),
    'count.py': "import sys\nopen(sys.argv[1] + '.count', 'a').write('x')\nprint('selftest: OK')\n",
    'flaky.py': ("import os, sys\nn = sys.argv[1] + '.flag'\nif not os.path.exists(n):\n    open(n, 'w').write('x')\n    print('FAIL flaky: first time')\n"
                 "    sys.exit(1)\nprint('selftest: OK (flaky, second time)')\n"),
    'mark.py': "import sys\nopen(sys.argv[1] + '.marker', 'w').write('x')\nprint('selftest: OK')\n",
    'envis.py': "import os, sys\nv = os.environ.get(sys.argv[1])\nprint('%s=%r' % (sys.argv[1], v))\nsys.exit(0 if v == sys.argv[2] else 1)\n",
}


class T:
    def __init__(self, prove):
        self.prove, self.res, self.tmp, self.n = prove, [], tempfile.mkdtemp(prefix='prove_t_'), 0
        self.later = []     # checks a group defers to the end of the run (the mix's tree-kill check waits out the sleeper meanwhile)

    def root(self):
        self.n += 1
        r = os.path.join(self.tmp, 'r%d' % self.n)
        os.makedirs(os.path.join(r, 'fx'))
        for name, src in FIXTURES.items():
            with open(os.path.join(r, 'fx', name), 'w', encoding='utf-8', newline='\n') as f:
                f.write(src)
        return r

    def run(self, root, text, *extra, name='proof.txt'):
        pf = os.path.join(root, name)
        with open(pf, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
        r = subprocess.run([sys.executable, '-I', self.prove, pf, '--root', root] + list(extra), capture_output=True, text=True, timeout=300,
                           encoding='utf-8', errors='replace', stdin=subprocess.DEVNULL)
        return r.returncode, r.stdout + r.stderr

    def check(self, name, ok, detail=''):
        self.res.append((name, bool(ok), detail))


def line_of(out, word):
    for ln in out.splitlines():
        if word in ln and re.match(r'(PASS|FAIL|TIMEOUT|SKIP|NONE)', ln):
            return ln
    return ''


def stamp(root, name):
    a, b = open(os.path.join(root, name + '.stamp')).read().split()
    return float(a), float(b)


def overlap(x, y):
    return x[0] < y[1] and y[0] < x[1]


GROUP_JOBS = 5                                                 # groups side by side (each runs prove.py, itself up to 3-4 commands at once)
SLOW_FIRST = ('barrier', 'serial', 'rerun_partial', 'rerun', 'mix', 'jobs')   # started first: their waits overlap the quick groups


def one_group(prove, fn):
    t = T(prove)
    try:
        fn(t)
        for f in t.later:
            f()
    finally:
        shutil.rmtree(t.tmp, ignore_errors=True)
    return t.res


def suite(prove, groups=None):
    """the chosen groups (all when None) side by side, each with its own T and temp root; the results in GROUPS order"""
    picked = [(n, fn) for n, fn in GROUPS if groups is None or n in groups]
    order = sorted(picked, key=lambda g: SLOW_FIRST.index(g[0]) if g[0] in SLOW_FIRST else len(SLOW_FIRST))
    with concurrent.futures.ThreadPoolExecutor(max_workers=GROUP_JOBS) as ex:
        futs = {n: ex.submit(one_group, prove, fn) for n, fn in order}
        return [r for n, _ in picked for r in futs[n].result()]


def g_ps_line(t):
    # --- S112: a line that starts with a RELATIVE exe path runs (PowerShell read `out\tools\x.exe` as a module name: CUTFRONT, LADDERBELT)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import prove as P
    t.check('ps_line: a relative exe path gets the call operator', P.ps_line(r'out\tools\x.exe --plant a') == r'& .\out\tools\x.exe --plant a',
            P.ps_line(r'out\tools\x.exe --plant a'))
    for keep in (r'.\out\tools\x.exe', r'& out\tools\x.exe', r'C:\x\y.exe', r'py -I tools\a.py', r'pwsh -NoProfile -File tools\b.ps1', 'compile'):
        t.check('ps_line keeps %r' % keep, P.ps_line(keep) == keep, P.ps_line(keep))
    # S112 SEATCAP: a build line is a barrier without `serial:` (its test below must not start before the exe exists)
    for b in (r'pwsh -NoProfile -File tools\importer\build_imp_test.ps1', r'pwsh -NoProfile -File tools\owned\fast_build.ps1 x', r'pwsh -File tools\build.ps1 -Run 1'):
        t.check('a build line is a barrier: %r' % b, bool(P.BUILD_LINE.search(b)), b)
    for nb in (r'py -I tools\scene\builder_check.py', r'.\out\tools\rebuild_unit.exe', r'py -I tools\a.py --build off'):
        t.check('not a build line: %r' % nb, not P.BUILD_LINE.search(nb), nb)


def g_mix(t):
    # --- the mix: pass, exit 0 with failures, crash, timeout (own prefix), a comment; verdict lines, logs, exit code
    r = t.root()
    t0 = time.time()
    rc, out = t.run(r, "# a comment line, not a command\n\ntimeout 2: py -I fx\\sleeper.py\npy -I fx\\ok.py\npy -I fx\\say.py 0 \"failures: 2\" bye\npy -I fx\\boom.py\n")
    wall = time.time() - t0
    t.check('the tool exits 1 when anything failed', rc == 1, out)
    t.check('a pass: PASS, seconds, the command, the generic summary line (selftest: OK beats the last line)',
            re.search(r'^PASS  \d+\.\d s  py -I fx\\ok\.py  \|  selftest: OK \(3 checks\)$', line_of(out, 'ok.py'), re.M) is not None, out)
    t.check('exit 0 but "failures: 2": FAIL, said so', re.search(r'^FAIL \(exit 0, but its summary says failures\)  \d+\.\d s  .*say\.py.*\|  failures: 2$', line_of(out, 'say.py')) is not None, out)
    t.check('a crash: FAIL and the Traceback / error lines under it', re.search(r'^FAIL  ', line_of(out, 'boom.py')) is not None and 'Traceback' in out and 'RuntimeError: boom' in out, out)
    t.check('a fail names the full log, which exists and holds the stderr', 'log: ' in out and any(
        os.path.isfile(x.split('log: ', 1)[1]) and 'RuntimeError' in open(x.split('log: ', 1)[1], encoding='utf-8', errors='replace').read()
        for x in out.splitlines() if 'boom' in x and 'log: ' in x), out)
    t.check('a timeout: TIMEOUT, ended at its own 2 s limit (not the 4.5 s sleep)', re.search(r'^TIMEOUT  [\d.]+ s  .*sleeper', line_of(out, 'sleeper.py')) is not None and wall < 4.4, '%.1f s\n%s' % (wall, out))
    t.check('the last line counts and exits', re.search(r'^prove: 1 passed, 3 failed, total [\d.]+ s \(wall [\d.]+ s\) -> exit 1$', out, re.M) is not None, out)
    t.check('the comment is not a command (4 commands)', 'prove: 4 command(s)' in out, out)
    logs = sorted(os.listdir(os.path.join(r, 'out', 'prove', os.listdir(os.path.join(r, 'out', 'prove'))[0])))
    t.check('logs on disk: one NN_slug.txt per command, in file order, and the result file', len(logs) == 5 and logs[0].startswith('01_') and logs[3].startswith('04_') and 'result.json' in logs, str(logs))
    t.check('verdict lines come in the proof file order', [out.find(w) for w in ('sleeper.py', 'ok.py', 'say.py', 'boom.py')] == sorted(out.find(w) for w in ('sleeper.py', 'ok.py', 'say.py', 'boom.py')), out)
    t.later.append(lambda: tree_killed(t, r))


def g_summary(t):
    # --- the other generic summary rules and the exit-code rule
    r = t.root()
    rc, out = t.run(r, "py -I fx\\say.py 0 \"total: 4 PASS, 0 FAIL\" bye\npy -I fx\\say.py 0 \"7 checks, 0 failed\" bye\npy -I fx\\say.py 0 \"PASS: 3 unit-builds\" bye\n"
                       "py -I fx\\say.py 0 \"just the last\" \"line here\"\npy -I fx\\say.py 0 \"total: 3 PASS, 1 FAIL\" bye\npy -I fx\\say.py 0 \"2 checks, 1 failed\"\n"
                       "py -I fx\\say.py 3 \"selftest: OK\"\n", '--jobs', '2')
    t.check('summary rule: total: N PASS, N FAIL', '|  total: 4 PASS, 0 FAIL' in out, out)
    t.check('summary rule: N checks, N failed', '|  7 checks, 0 failed' in out, out)
    t.check('summary rule: PASS: N unit-builds', '|  PASS: 3 unit-builds' in out, out)
    t.check('summary rule: else the last non-empty line', '|  line here' in out, out)
    t.check('exit 0 with "3 PASS, 1 FAIL" / "1 failed" in the summary is FAIL, said so', out.count('FAIL (exit 0, but its summary says failures)') == 2, out)
    t.check('the exit code decides: exit 3 with "selftest: OK" is a FAIL', re.search(r'^FAIL  .*\|  selftest: OK$', line_of(out, 'say.py 3'), re.M) is not None, out)
    t.check('4 passed, 3 failed counted', 'prove: 4 passed, 3 failed' in out, out)


def g_cut(t):
    # --- a long command is cut; all pass -> exit 0
    r = t.root()
    rc, out = t.run(r, "py -I fx\\ok.py " + 'a' * 120 + "\n")
    t.check('a long command is cut to about 70 characters with ...', '...' in line_of(out, 'ok.py') and len(line_of(out, 'ok.py').split('  |  ')[0]) < 100, out)
    t.check('every command passed: exit 0 and "-> exit 0"', rc == 0 and out.rstrip().endswith('-> exit 0'), out)


def g_jobs(t):
    # --- side by side (default 3): two 1 s stamps overlap
    r = t.root()
    t1 = time.time()
    rc, out = t.run(r, "py -I fx\\stamp.py a\npy -I fx\\stamp.py b\n", '--jobs', '2')
    w = time.time() - t1
    t.check('two commands run side by side with --jobs 2 (their 1 s intervals overlap)', rc == 0 and overlap(stamp(r, 'a'), stamp(r, 'b')), out)


def g_serial(t):
    # --- serial: alone, nothing overlaps it
    r = t.root()
    rc, out = t.run(r, "serial: py -I fx\\stamp.py s1\npy -I fx\\stamp.py n1\npy -I fx\\stamp.py n2\nserial: timeout 60: py -I fx\\stamp.py s2\n", '--jobs', '4')
    st = {k: stamp(r, k) for k in ('s1', 's2', 'n1', 'n2')}
    t.check('two serial: commands overlap neither each other nor any other command (prefixes combine)',
            rc == 0 and not any(overlap(st[s], st[o]) for s in ('s1', 's2') for o in ('s1', 's2', 'n1', 'n2') if s != o), out + str(st))
    t.check('the normal ones still run side by side', overlap(st['n1'], st['n2']), str(st))


def g_barrier(t):
    # --- S110 PROVE review: serial: is a BARRIER in file order (a build step, then the test that runs what it built, below it)
    r = t.root()
    rc, out = t.run(r, "py -I fx\\stamp.py p1 0.2\nserial: py -I fx\\stamp.py b1 0.2\npy -I fx\\stamp.py t1 0.2\nserial: py -I fx\\stamp.py b2 0.2\npy -I fx\\stamp.py t2 0.2\n", '--jobs', '4')
    st = {k: stamp(r, k) for k in ('p1', 'b1', 't1', 'b2', 't2')}
    t.check('serial: is a barrier in file order: what is above it has ended before it starts, what is below starts after it ends (a build, then the test of its exe)',
            rc == 0 and st['p1'][1] < st['b1'][0] and st['b1'][1] < st['t1'][0] and st['t1'][1] < st['b2'][0] and st['b2'][1] < st['t2'][0], out + str(st))


def g_none(t):
    # --- S110 PROVE review: a command that checked nothing (exit 0, its own line says NOTHING CHECKED: game_syntax --changed on a diff that
    # reaches no game unit) is NONE: never PASS, said under it, counted on the total line, exit 3 (not 0: not every command passed; not 1: none failed)
    r = t.root()
    rc, out = t.run(r, "py -I fx\\ok.py\npy -I fx\\say.py 0 \"note: x\" \"NOTHING CHECKED: 0 game units touched since abc (exit 0, but this is not a PASS)\"\n")
    t.check('exit 0 with a NOTHING CHECKED line: NONE, never PASS, NOT A PASS said under it', line_of(out, 'NOTHING').startswith('NONE  ') and 'NOT A PASS' in out, out)
    t.check('a NONE is counted on the total line and the tool exits 3', re.search(r'^prove: 1 passed, 0 failed, 1 NONE .*-> exit 3$', out, re.M) is not None and rc == 3, out)
    rc, out = t.run(r, "py -I fx\\say.py 1 \"NOTHING CHECKED: x\"\n")
    t.check('a non-zero exit with a NOTHING CHECKED line is a FAIL (the exit code decides first)', line_of(out, 'say.py').startswith('FAIL  ') and rc == 1, out)
    rc, out = t.run(r, "py -I fx\\say.py 0 \"twin x caught: a check named for NOTHING CHECKED\" \"selftest: OK\"\n")
    t.check('only a line that STARTS with NOTHING CHECKED is the verdict (a selftest naming it in a check is a PASS; first real use, S110)',
            line_of(out, 'say.py').startswith('PASS  ') and rc == 0, out)


def g_two_commands(t):
    # --- S110 PROVE review: `a; b` on one line: PowerShell's exit code is b's alone, a failing `a` would read PASS: the file is refused
    r = t.root()
    rc, out = t.run(r, "py -I fx\\mark.py first\npy -I fx\\say.py 3 a; py -I fx\\say.py 0 b\n")
    t.check('a line with two commands (`a; b`) refuses the whole file: exit 2, the line named, nothing runs',
            rc == 2 and 'line 2' in out and not os.path.exists(os.path.join(r, 'first.marker')), out)
    rc, out = t.run(r, "py -I fx\\say.py 0 \"a; b\" 'c;d' \"selftest: OK\"\n")
    t.check('a ; inside quotes is part of an argument, not a second command', rc == 0, out)
    # S115 PROOFPARSE (V3WLIGHT: its proof never ran): the PowerShell env form is refused naming the supported prefix; the output's last line
    # is a failing verdict in the `prove: N passed, M failed` shape (a detached log's reader must not take it for a pass)
    rc, out = t.run(r, "$env:PROOF_T_MAIN = 'C:\\main'; py -I fx\\envis.py PROOF_T_MAIN C:\\main\n")
    last = out.strip().splitlines()[-1] if out.strip() else ''
    t.check('`$env:X = ...; py ...` is refused (exit 2), naming the line and the supported form `env NAME=VALUE: command`',
            rc == 2 and 'line 1' in out and '$env:PROOF_T_MAIN' in out and 'env NAME=VALUE: command' in out, out)
    t.check('a refused proof file ends with a failing verdict line `prove: 0 passed, 1 failed (...) -> exit 2`',
            re.match(r'prove: 0 passed, 1 failed \(.*\) -> exit 2$', last) is not None, out)


def g_env(t):
    # --- S115 PROOFPARSE: `env NAME=VALUE: command` sets NAME for that one command (a drive path needs no quotes; a value with `: ` is quoted)
    r = t.root()
    rc, out = t.run(r, "env PROOF_T_MAIN=C:\\Users\\x\\repo: py -I fx\\envis.py PROOF_T_MAIN C:\\Users\\x\\repo\n"
                       "py -I fx\\envis.py PROOF_T_MAIN C:\\Users\\x\\repo\n"
                       "serial: env PROOF_T_A=\"a: b\": timeout 60: env PROOF_T_B=2: py -I fx\\envis.py PROOF_T_A \"a: b\"\n")
    t.check('env prefix: the command sees NAME=VALUE (a drive path ends at the `: ` before the command)',
            line_of(out, 'envis.py PROOF_T_MAIN C:\\Users\\x\\repo').startswith('PASS  '), out)
    t.check('env prefix: only THAT command sees it (the line without the prefix does not), counted on the total line',
            re.search(r'^prove: 2 passed, 1 failed', out, re.M) is not None and rc == 1, out)
    t.check('env prefix: a quoted value holding `: `, several env prefixes, combined with serial: / timeout N:',
            line_of(out, 'PROOF_T_A').startswith('PASS  '), out)
    rc, out = t.run(r, "env PROOF_T_MAIN=C:\\m: timeout 60: py -I x.py\n", '--print')
    t.check('--print: the env prefix is shown', out.splitlines() == ['timeout 60: env PROOF_T_MAIN=C:\\m: py -I x.py'], out)


def g_rerun_partial(t):
    # --- S110 PROVE review: --rerun-failed is said to be a rerun on its total line; a command new in the file runs; an earlier PASS stands
    r = t.root()
    proof = "py -I fx\\count.py c\npy -I fx\\flaky.py f\n"
    t.run(r, proof)
    rc, out = t.run(r, proof + "py -I fx\\mark.py added\n", '--rerun-failed')
    t.check('--rerun-failed: a command added to the file since the last run has no verdict yet: it runs too',
            os.path.exists(os.path.join(r, 'added.marker')) and 'prove: 2 command(s)' in out, out)
    t.check('--rerun-failed: the total line says RERUN of 2 of 3, that the other PASS is from an earlier run (its stamp), and that the final proof is a full run',
            rc == 0 and re.search(r'^prove: 2 passed, 0 failed, RERUN of 2 of 3 commands: the other 1 PASS from run\(s\) \d{8}-\d{6}\S*, not this one; '
                                  r'the final proof before a hand-back is a full run, total .*-> exit 0$', out, re.M) is not None, out)
    rc, out = t.run(r, proof + "py -I fx\\mark.py added\n", '--rerun-failed')
    t.check('--rerun-failed after a partial rerun: a command whose PASS is from an earlier run is not run again; nothing to run',
            rc == 0 and 'nothing to run' in out and open(os.path.join(r, 'c.count')).read() == 'x', out)


def g_shorthand(t):
    # --- shorthands resolved without running them (--print), the base line
    r = t.root()
    rc, out = t.run(r, "compile\nlints\nserial: timeout 60: py -I x.py\n", '--print')
    lines = [x for x in out.splitlines() if not x.startswith('prove: dropped')]
    t.check('--print: compile is its command line, `lints` is dropped and named (Jarrod 2026-11-29), prefixes shown, nothing runs',
            rc == 0 and lines == ['py -I tools\\compile\\game_syntax.py --changed --build off', 'serial: timeout 60: py -I x.py']
            and 'prove: dropped `lints`' in out and not os.path.exists(os.path.join(r, 'out')), out)
    rc, out = t.run(r, "base abc1234\npy -I tools\\handback\\check.py --base abc1234\ncompile\n", '--print')
    lines = [x for x in out.splitlines() if not x.startswith('prove: dropped')]
    t.check('--print: a `base REF` line goes to compile --changed; a typed check.py line is dropped too',
            lines == ['py -I tools\\compile\\game_syntax.py --changed abc1234 --build off'] and 'check.py --base abc1234`' in out, out)


def g_expect_fail(t):
    # --- S111 PIECELINK review: expect-fail: a planted fault must be REPORTED (a failing check), whatever the exit code; a clean run or a crash is a FAIL
    r = t.root()
    rc, out = t.run(r, "expect-fail: py -I fx\\say.py 0 \"FAIL  PutGuest kept a copy\" \"FAIL (3 failed)\"\n"
                       "serial: expect-fail: py -I fx\\say.py 1 \"FAIL  a check\" \"FAIL  5 check(s) failed\"\n"
                       "expect-fail: py -I fx\\ok.py\nexpect-fail: py -I fx\\boom.py\n")
    t.check('expect-fail: exit 0 with "FAIL (3 failed)" (a unit whose plant exit 0 = caught) is a PASS, said so',
            re.search(r'^PASS  .*say\.py 0.*\|  planted fault caught \(exit 0\)', line_of(out, 'say.py 0'), re.M) is not None, out)
    t.check('expect-fail: exit 1 with a check\'s FAIL line is a PASS (prefixes combine with serial:)', line_of(out, 'say.py 1').startswith('PASS  '), out)
    t.check('expect-fail: a clean run (no failing check) is a FAIL: the plant was not caught', line_of(out, 'ok.py').startswith('FAIL (expect-fail: the planted fault was NOT caught'), out)
    t.check('expect-fail: a crash (Traceback) is a FAIL, never a caught plant', line_of(out, 'boom.py').startswith('FAIL (expect-fail: it crashed'), out)
    t.check('expect-fail: counted on the total line', re.search(r'^prove: 2 passed, 2 failed, .*-> exit 1$', out, re.M) is not None and rc == 1, out)
    rc, out = t.run(r, "serial: expect-fail: timeout 60: py -I x.py\n", '--print')
    t.check('--print: the expect-fail: prefix is shown', out.splitlines() == ['serial: timeout 60: expect-fail: py -I x.py'], out)


def g_proof_file(t):
    # --- the proof file must hold a command
    rc, out = t.run(t.root(), "# nothing\n\n")
    t.check('a proof file without a command: exit 2', rc == 2, out)
    t.check('a proof file without a command ends with a failing verdict line (S115 PROOFPARSE)', out.strip().splitlines()[-1:] ==
            ['prove: 0 passed, 1 failed (the proof file holds no command: nothing ran) -> exit 2'], out)
    rc, out = t.run(t.root(), "py -I fx\\ok.py\n", '--print', name='x.txt')
    r2 = subprocess.run([sys.executable, '-I', t.prove, os.path.join(t.tmp, 'no_such_file.txt')], capture_output=True, text=True)
    t.check('a missing proof file: exit 2', r2.returncode == 2)
    t.check('a missing proof file ends with a failing verdict line (S115 PROOFPARSE)',
            r2.stdout.strip().splitlines()[-1:] == ['prove: 0 passed, 1 failed (the proof file cannot be read: nothing ran) -> exit 2'], r2.stdout)
    # S115 PROOFPARSE: a crash of prove.py before any verdict (here a malformed --test-secs) still ends with a failing verdict line
    rc, out = t.run(t.root(), "py -I fx\\ok.py\n", '--test-secs', 'malformed')
    t.check('a crash of prove.py ends with a failing verdict line, never a bare Traceback',
            rc == 2 and 'Traceback' in out and re.match(r'prove: 0 passed, 1 failed \(prove\.py crashed', out.strip().splitlines()[-1]) is not None, out)


def g_stop_on_fail(t):
    # --- --stop-on-fail
    r = t.root()
    rc, out = t.run(r, "py -I fx\\boom.py\npy -I fx\\mark.py m\n", '--jobs', '1', '--stop-on-fail')
    t.check('--stop-on-fail: the command after the failure is SKIP and never started; a SKIP is not a pass',
            line_of(out, 'mark.py').startswith('SKIP') and not os.path.exists(os.path.join(r, 'm.marker')) and 'prove: 0 passed, 2 failed' in out, out)
    rc, out = t.run(r, "py -I fx\\boom.py\npy -I fx\\mark.py m\n", '--jobs', '1')
    t.check('the default keeps going past a failure', os.path.exists(os.path.join(r, 'm.marker')) and 'prove: 1 passed, 1 failed' in out, out)


def g_rerun(t):
    # --- --rerun-failed
    r = t.root()
    rc, out = t.run(r, "py -I fx\\count.py c\npy -I fx\\flaky.py f\n", '--rerun-failed')
    t.check('--rerun-failed with no earlier run: says so, runs everything', 'no earlier run' in out and 'running everything' in out and 'prove: 2 command(s)' in out and rc == 1, out)
    rc, out = t.run(r, "py -I fx\\count.py c\npy -I fx\\flaky.py f\n", '--rerun-failed')
    t.check('--rerun-failed: only the command that failed in the newest run runs again, and now passes',
            rc == 0 and 'prove: 1 command(s)' in out and 'flaky' in line_of(out, 'flaky.py') and open(os.path.join(r, 'c.count')).read() == 'x' and 'rerun' in out, out)
    rc, out = t.run(r, "py -I fx\\count.py c\npy -I fx\\flaky.py f\n", '--rerun-failed')
    t.check('--rerun-failed after an all-pass run: nothing to run, exit 0', rc == 0 and 'nothing to run' in out and open(os.path.join(r, 'c.count')).read() == 'x', out)



def ended_within(pid, secs):
    """True when process `pid` has ended (or ends within `secs`): a wait on the process, not a sleep"""
    if os.name != 'nt':
        end = time.time() + secs
        while time.time() < end:
            try:
                os.kill(pid, 0)
            except OSError:
                return True
            time.sleep(0.05)
        return False
    import ctypes
    k = ctypes.windll.kernel32
    k.OpenProcess.restype = ctypes.c_void_p
    k.WaitForSingleObject.argtypes = (ctypes.c_void_p, ctypes.c_uint32)
    k.CloseHandle.argtypes = (ctypes.c_void_p,)
    h = k.OpenProcess(0x00100000 | 0x1000, False, pid)   # SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION
    if not h:
        return True                                     # no such process: it has ended
    try:
        return k.WaitForSingleObject(h, int(secs * 1000)) == 0
    finally:
        k.CloseHandle(h)


def tree_killed(t, root):
    # --- (the mix, after its run) the timed-out command's whole process tree is killed (pwsh -> py -> python): the sleeper's own python (its pid,
    # written as it starts) has ended. S115 FASTTESTS-B: a wait on that process (2 s at most), no longer a sleep past the sleeper's 4.5 s for its marker.
    try:
        pid = int(open(os.path.join(root, 'sleeper.pid')).read())
    except (OSError, ValueError):
        t.check('a timeout kills the whole tree (the sleeper started and wrote its pid)', False, 'no sleeper.pid: the sleeper never started inside its 2 s limit')
        return
    ended = ended_within(pid, 2.0)
    if not ended and os.name == 'nt':
        subprocess.run(['taskkill', '/F', '/PID', str(pid)], capture_output=True)   # a twin left it running: end it here
    t.check('a timeout kills the whole tree (the sleeper\'s python has ended)', ended and not os.path.exists(os.path.join(root, 'slept.marker')), 'pid %d still running' % pid)


# S112 PLANTCASES: the suite in named groups (one per `# ---` block above), in run order. The clean default runs every group; `--plants` runs,
# for each twin, only the group(s) its PLANTS row names (the ones seen to catch it), so the sweep is ~1-2 min, not ~25.
GROUPS = (('ps_line', g_ps_line), ('mix', g_mix), ('summary', g_summary), ('cut', g_cut), ('jobs', g_jobs), ('serial', g_serial),
          ('barrier', g_barrier), ('none', g_none), ('two_commands', g_two_commands), ('env', g_env), ('rerun_partial', g_rerun_partial),
          ('shorthand', g_shorthand), ('expect_fail', g_expect_fail), ('proof_file', g_proof_file), ('stop_on_fail', g_stop_on_fail),
          ('rerun', g_rerun))


def twin(src, plants):
    for pat, rep in plants:
        src, n = re.subn(pat, lambda m: rep, src, count=1)
        if n != 1:
            return None
    return src


def suite_in_child(path, groups):
    r = subprocess.run([sys.executable, '-I', os.path.abspath(__file__), '--suite', path, ','.join(groups)], capture_output=True, text=True, timeout=900,
                       encoding='utf-8', errors='replace')
    res = []
    for x in r.stdout.splitlines():
        try:
            res.append(tuple(json.loads(x)))
        except ValueError:
            pass
    return res if r.returncode == 0 and res else None


def main():
    if len(sys.argv) == 4 and sys.argv[1] == '--suite':
        for row in suite(sys.argv[2], sys.argv[3].split(',')):
            print(json.dumps(list(row)))
        return 0
    src = open(PROVE, encoding='utf-8', newline='').read()
    problems = []
    res = suite(PROVE)
    for name, ok, detail in res:
        print('%s  %s' % ('PASS' if ok else 'FAIL', name))
        if not ok:
            print('      ' + detail.strip().replace('\n', '\n      ')[:700])
            problems.append('shipped tool fails: ' + name)
    # S112 (Jarrod: "Let's go for you recommendation"): the DEFAULT is the shipped tool's checks only (~1 min); the 32-plant twin sweep reran the
    # whole suite per plant (~25 prove runs x 33, hundreds of PowerShell starts: ~25 min) on every run. It runs only with --plants, when prove.py's
    # verdict logic changes. (--shipped kept as an alias of the default.)
    if '--plants' not in sys.argv:
        for p in problems:
            print('PROBLEM: ' + p)
        print('prove_selftest: %s (%d checks; the twin sweep: --plants)' % ('OK' if not problems else '%d problem(s)' % len(problems), len(res)))
        return 1 if problems else 0
    tmp = tempfile.mkdtemp(prefix='prove_twin_')
    shutil.copy(os.path.join(HERE, 'prove_times.py'), tmp)   # S115 PROVETOOLS: each twin copy of prove.py imports it from its own folder
    caught = 0
    try:
        jobs = []
        known = [g for g, _ in GROUPS]
        for name, plants, groups in PLANTS:
            if not groups or any(g not in known for g in groups):
                problems.append('plant %s: names no group, or a group not in GROUPS (%s): every plant lists the group(s) that catch it' % (name, ', '.join(groups) or 'none'))
                continue
            new = twin(src, plants)
            if new is None:
                problems.append('plant %s: a pattern did not match exactly once (prove.py changed under it)' % name)
                continue
            p = os.path.join(tmp, name + '.py')
            with open(p, 'w', encoding='utf-8', newline='') as f:
                f.write(new)
            jobs.append((name, p, groups))
        with concurrent.futures.ThreadPoolExecutor(max_workers=3) as ex:
            results = list(ex.map(lambda j: suite_in_child(j[1], j[2]), jobs))
        for (name, p, groups), rs in zip(jobs, results):
            if rs is None:
                problems.append('plant %s: the selftest child crashed' % name)
                print('twin %-32s CHILD CRASHED' % name)
                continue
            failed = [(n, d) for n, ok, d in rs if not ok]
            if failed:
                caught += 1
            else:
                problems.append('plant %s: NOT CAUGHT by its group(s) %s (every check there still passes)' % (name, ', '.join(groups)))
            print('twin %-36s [%s] %s' % (name, ','.join(groups), ('caught by %d check(s): %s' % (len(failed), failed[0][0])) if failed else 'NOT CAUGHT'))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for p in problems:
        print('PROBLEM: ' + p)
    print('prove_selftest: %s (%d checks, %d/%d twins caught)' % ('OK' if not problems else '%d problem(s)' % len(problems), len(res), caught, len(PLANTS)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
