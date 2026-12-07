#!/usr/bin/env python3
r"""S115 PROVETOOLS: selftest of the step times (tools\handback\prove_times.py) and of prove.py's marks, on a fixture proof in a temp folder.

    py -I tools\handback\prove_times_selftest.py

1. The build-vs-test rule scores the S112 proof census (out\s112\proof_census.txt: its steps and max seconds, copied below): the slow TEST
   steps are SLOW, no build step is.
2. prove.py on a fixture proof whose steps REPORT a fixed elapsed time through prove.py's test hook (`--test-secs SUBSTR=N`): no sleep,
   no busy loop. A 25 s test is SLOW on its line, a 3 s test is not, a 60 s `build:` line and a 60 s build_*.py step are BUILD (never SLOW),
   the last line counts `1 slow`; a unit printing `real arm FAILED` with its twins `caught` is HOLLOW-TWINS on its line; result.json carries
   kind / slow.
3. `prove_times.py --proof` on that run's folder, its result.json and its saved stdout: the steps sorted by time, the SLOW mark on the 25 s
   test only; an S112-style stdout (no marks) is classed by its commands.
Last line `prove_times_selftest: OK|FAIL (n checks)`. 0 game runs; writes only a temp folder."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PROVE = os.path.join(HERE, 'prove.py')
TIMES = os.path.join(HERE, 'prove_times.py')
sys.path.insert(0, HERE)
RES = []

# the S112 census rows (command, max s) and whether the rule must mark them SLOW
CENSUS = [
    (r'pwsh -NoProfile -File tools\scene\build_pvr_unit.ps1', 239.6, False),
    (r'pwsh -NoProfile -File tools\android\build_launcher.ps1 -Target android', 210.0, False),
    (r'pwsh -NoProfile -File tools\assets\build_viewer.ps1', 150.7, False),
    (r'py tools\renderer\compile_shaders.py --check', 140.3, True),
    (r'pwsh -NoProfile -File tools\harness\alone_selftest.ps1', 137.7, True),
    (r'py -I tools\renderer\host_core_unit.py', 132.4, True),
    (r'pwsh -NoProfile -File tools\scene\build_rig.ps1', 108.9, False),
    (r'pwsh -NoProfile -File tools\android\build_launcher.ps1 -Target pc', 83.5, False),
    (r'pwsh -NoProfile -File tools\renderer\build.ps1 -NoShaders', 65.4, False),
    (r'py -I tools\scene\pacing_unit_selftest.py', 63.9, True),
    (r'pwsh -NoProfile -File tools\importer\build_test.ps1', 39.1, False),
    (r'pwsh -NoProfile -File tools\exe\tip_exe_selftest.ps1', 24.7, True),
    (r'py -I tools\crowd\crowd_run_markers_check.py', 21.8, True),
    (r'py tools\scene\screen_planes_check.py', 19.2, True),
    (r'py tools\scene\stage_fx_check.py', 18.1, True),
    (r'py -I tools\crowd\crowd_words_check.py', 17.2, True),
    (r'pwsh -NoProfile -File tools\scene\build_l32f_unit.ps1', 17.0, False),
    # S115 FASTTESTS-C: the bcastc rows as they are now (FASTTESTS-B: the quick form 0.6-0.7 s, plant 0.5 s, the --bcastc-full arm 4.8 s; the
    # proof line picks the arm by the diff through tools\renderer\bcastc_changed.py): none is a slow test (S112: 16.3 / 12.3 s, SLOW)
    (r'py -I tools\renderer\bcastc_changed.py --run --validation 1', 0.7, False),
    (r'out\renderer\dev\rplay.exe --bcastc-selftest --bcastc-plant 1', 0.5, False),
    (r'out\renderer\dev\rplay.exe --bcastc-selftest --bcastc-full --validation 1', 4.8, False),
    (r'py -I tools\audio\victory_theme_sites_test.py', 12.0, True),
    (r'pwsh -NoProfile -File tools\scene\build_asset_memo_unit.ps1', 10.7, False),
    (r'py -I tools\admit\share_test.py', 6.7, False),
    (r'compile', 300.0, False),
    (r'py -I tools\compile\game_syntax.py --changed --build off', 300.0, False),
    (r'build: py -I tools\x\make_thing.py', 50.0, False),
    (r'cmake --build out\build\x', 50.0, False),
    (r'py -I tools\scene\builder_check.py', 11.0, True),
    # S115 PROVETOOLS review: a TEST whose script name holds `build` (test_ prefix, selftest, a lint) is a TEST; a build_*_test / _check
    # script that only builds the test exe stays a BUILD; a `build:` prefix written without a space after the prefix before it is a build
    (r'pwsh -NoProfile -File tools\owned\test_runlock_build.ps1', 40.0, True),
    (r'pwsh -NoProfile -File tools\release\parallel_builds_selftest.ps1', 40.0, True),
    (r'pwsh -File tools\audio\build_selftest.ps1', 30.0, True),
    (r'py -I tools\lint\build_list_lint.py', 20.0, True),
    (r'pwsh -NoProfile -File tools\crowd\build_crowd_skip_test.ps1', 12.0, False),
    (r'pwsh -NoProfile -File tools\assets\build_cap_check.ps1', 12.0, False),
    (r'pwsh -NoProfile -File tools\owned\fast_build.ps1', 30.0, False),
    (r'serial:build: py -I tools\x\make_thing.py', 50.0, False),
    (r'timeout 60:build: py -I tools\x\make_thing.py', 50.0, False),
]

FIXTURES = {
    'slowtest.py': "print('selftest: OK (1 check)')\n",
    'quick.py': "print('selftest: OK (2 checks)')\n",
    'make.py': "print('built')\n",
    'build_tool.py': "print('built')\n",
    'hollow.py': ("import sys\nprint('x_unit: real arm FAILED')\nfor i in (1, 2):\n    print('x_unit: twin %d caught' % i)\nprint('FAILED')\nsys.exit(1)\n"),
    'honest.py': ("import sys\nprint('y_unit: real arm passed')\nprint('y_unit: twin 1 NOT CAUGHT')\nprint('FAILED')\nsys.exit(1)\n"),
}
PROOF = 'py -I fx\\slowtest.py\npy -I fx\\quick.py\nbuild: py -I fx\\make.py\npy -I fx\\build_tool.py\npy -I fx\\hollow.py\npy -I fx\\honest.py\n'
HOOK = ['--test-secs', 'slowtest=25', '--test-secs', 'quick=3', '--test-secs', 'make.py=60', '--test-secs', 'build_tool=60']
OLD_STDOUT = ('prove: 3 command(s), up to 3 at once, logs out\\prove\\x\n'
              'PASS  132.4 s  py -I tools\\renderer\\host_core_unit.py  |  selftest: OK\n'
              'PASS  108.9 s  pwsh -NoProfile -File tools\\scene\\build_rig.ps1  |  built\n'
              'PASS  4.0 s  out\\tools\\pvr_unit.exe  |  ALL PASS\n'
              'prove: 3 passed, 0 failed, total 245.3 s (wall 245.3 s) -> exit 0\n')


def check(name, ok, detail=''):
    RES.append((name, bool(ok), detail))


def line_of(out, word):
    for ln in out.splitlines():
        if word in ln and re.match(r'(PASS|FAIL|TIMEOUT|SKIP|NONE)', ln):
            return ln
    return ''


def run(args):
    r = subprocess.run([sys.executable, '-I'] + args, capture_output=True, text=True, timeout=300, encoding='utf-8', errors='replace', stdin=subprocess.DEVNULL)
    return r.returncode, r.stdout + r.stderr


def census():
    try:
        import prove_times as PT
    except ImportError as e:
        check('prove_times imports', False, str(e))
        return
    for cmd, secs, want in CENSUS:
        got = PT.slow(PT.kind(cmd), secs)
        check('census: %s %.0f s is %s' % (cmd[:60], secs, 'SLOW' if want else 'not slow'), got == want, '%s -> %s' % (PT.kind(cmd), got))
    check('hollow: real arm FAILED + twin caught', PT.hollow_twins(['u: real arm FAILED', 'u: twin 1 caught']))
    check('not hollow: real arm passed', not PT.hollow_twins(['u: real arm passed', 'u: twin 1 caught']))
    check('not hollow: the twin NOT CAUGHT', not PT.hollow_twins(['u: real arm FAILED', 'u: twin 1 NOT CAUGHT']))


def prove_run(tmp):
    r = os.path.join(tmp, 'r')
    os.makedirs(os.path.join(r, 'fx'))
    for n, src in FIXTURES.items():
        with open(os.path.join(r, 'fx', n), 'w', encoding='utf-8', newline='\n') as f:
            f.write(src)
    pf = os.path.join(r, 'proof.txt')
    with open(pf, 'w', encoding='utf-8', newline='\n') as f:
        f.write(PROOF)
    rc, out = run([PROVE, pf, '--root', r] + HOOK)
    check('prove takes the test hook (exit 1: the two units fail)', rc == 1, out)
    check('a 25 s test: its time and SLOW on its line', re.match(r'^PASS  25\.0 s  SLOW  py -I fx\\slowtest\.py  \|', line_of(out, 'slowtest')) is not None, out)
    check('a 3 s test: its time, no mark', re.match(r'^PASS  3\.0 s  py -I fx\\quick\.py  \|', line_of(out, 'quick.py')) is not None, out)
    check('a 60 s build: line: BUILD, not SLOW', re.match(r'^PASS  60\.0 s  BUILD  py -I fx\\make\.py  \|', line_of(out, 'make.py')) is not None, out)
    check('a 60 s build_*.py step: BUILD, not SLOW', re.match(r'^PASS  60\.0 s  BUILD  py -I fx\\build_tool\.py  \|', line_of(out, 'build_tool')) is not None, out)
    check('hollow twins flagged on the unit line', 'HOLLOW-TWINS' in line_of(out, 'hollow.py') and 'the twins were caught by the real arm' in out, out)
    check('an honest failing unit is not flagged hollow', 'HOLLOW-TWINS' not in line_of(out, 'honest.py'), out)
    check('the last line counts the slow test', re.search(r'^prove: 4 passed, 2 failed, 1 slow \(TEST over 10 s: slowtest\.py\), total', out, re.M) is not None, out)
    pdir = os.path.join(r, 'out', 'prove')
    runs = os.listdir(pdir) if os.path.isdir(pdir) else []
    rd = os.path.join(r, 'out', 'prove', runs[0]) if runs else r
    try:
        data = json.load(open(os.path.join(rd, 'result.json'), encoding='utf-8'))
        kinds = [(x.get('kind'), x.get('slow')) for x in data['results']]
    except (OSError, ValueError, KeyError) as e:
        kinds = str(e)
    check('result.json: kind and slow per step', kinds == [('TEST', True), ('TEST', False), ('BUILD', False), ('BUILD', False), ('TEST', False), ('TEST', False)], str(kinds))
    so = os.path.join(tmp, 'stdout.txt')
    with open(so, 'w', encoding='utf-8') as f:
        f.write(out)
    return rd, so


def times(rd, so, tmp):
    for label, p in (('the run folder', rd), ('its result.json', os.path.join(rd, 'result.json')), ('its saved stdout', so)):
        rc, out = run([TIMES, '--proof', p])
        rows = [x for x in out.splitlines() if x.startswith('  ')]
        check('--proof %s: exit 0, 6 steps, longest first' % label, rc == 0 and len(rows) == 6 and '60.0 s' in rows[0] and '1.0' not in rows[0], out)
        check('--proof %s: SLOW on the 25 s test only' % label, [('slowtest' in x) for x in rows if 'SLOW' in x] == [True], out)
        check('--proof %s: the header counts 1 slow' % label, re.search(r'6 steps, 1 slow', out) is not None, out)
    old = os.path.join(tmp, 'old.txt')
    with open(old, 'w', encoding='utf-8') as f:
        f.write(OLD_STDOUT)
    rc, out = run([TIMES, '--proof', old])
    rows = [x for x in out.splitlines() if x.startswith('  ')]
    check('--proof an S112 stdout (no marks): host_core_unit SLOW, build_rig BUILD', rc == 0 and len(rows) == 3 and 'SLOW' in rows[0] and 'host_core_unit' in rows[0]
          and 'BUILD' in rows[1] and 'SLOW' not in rows[1], out)


def main():
    tmp = tempfile.mkdtemp(prefix='prove_times_t_')
    try:
        census()
        rd, so = prove_run(tmp)
        times(rd, so, tmp)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    bad = [r for r in RES if not r[1]]
    for name, ok, detail in RES:
        if not ok:
            print('FAIL  %s\n      %s' % (name, detail.strip().replace('\n', '\n      ')[:900]))
    print('prove_times_selftest: %s (%d checks, %d failed)' % ('OK' if not bad else 'FAIL', len(RES), len(bad)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
