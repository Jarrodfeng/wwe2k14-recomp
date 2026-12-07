#!/usr/bin/env python3
r"""S115 PROVETOOLS: a proof step's kind (BUILD / TEST), the SLOW mark, the hollow-twin pattern, and the step times of saved proof logs.

    py -I tools\handback\prove_times.py --proof LOG [LOG ...]

LOG = a prove run folder (out\prove\<stamp>), its result.json, or a saved prove.py stdout (an agent's task output: only the verdict lines
`PASS  12.3 s  <command>  |  ...` are read). Per LOG: one header line (steps, slow count, total, build / test seconds), then its steps
sorted by time, longest first, each with BUILD / TEST and SLOW. `py -I tools\harness\lane_time.py --proof LOG` prints the same.

Jarrod 2026-12-05: "all these tests theoretically can be very quick, and we should maintain that". prove.py marks every TEST step over
SLOW_SECS on its verdict line and counts them on its last line, so a new slow test is seen the day it lands; a BUILD step is never SLOW.

The rule (decided on the S112 proof census, out\s112\proof_census.txt; 29 proof logs): a step is a BUILD when
  - it is the `compile` shorthand, or runs tools\compile\game_syntax.py
  - its proof line carries the `build:` prefix (prove.py)
  - it runs cmake / ninja / msbuild, a `build*.ps1` / `*build*.ps1` script (build_rig.ps1, build.ps1, fast_build.ps1), or a `build_*.py` script,
    unless the script's name says it is a test: `test_*`, `*selftest*`, `*_lint` (test_runlock_build.ps1, parallel_builds_selftest.ps1,
    build_selftest.ps1 that builds AND runs its checks, build_list_lint.py: S115 PROVETOOLS review). A `build_*_test.ps1` / `build_*_check.ps1`
    only builds the test exe: a BUILD.
Everything else is a TEST (a selftest, a unit exe, a check, compile_shaders.py --check: a check, not a build).

Hollow twins (S112 CROWDCULL-GPU: the landing proof FAILED with every twin "caught" only because the real arm failed too): a log holding
`real arm FAILED` and a `twin N caught` line. compute_unit / crowd_cull_unit / crowd_pose_unit print that form (`<unit>: real arm FAILED`,
`<unit>: twin N caught`); a unit printing its twins another way is not seen (there is no shared twin-line format)."""
import json
import os
import re
import sys

SLOW_SECS = 10.0
BUILD_PREFIX = 'build:'
BUILD_CMD = re.compile(r'''(?ix)(?:^|[\s\\/"'&])(?:
      (?:cmake|ninja|msbuild)(?:\.exe)?(?=$|[\s"'])
    | [\w-]*build[\w-]*\.ps1\b
    | build_[\w-]*\.py\b
    | game_syntax\.py\b
    )''')
TEST_SCRIPT = re.compile(r'''(?i)(?:^|[\s\\/"'&])(?:test_[\w-]*|[\w-]*selftest[\w-]*|[\w-]*_lint)\.(?:ps1|py)\b''')   # a test by its name, `build` in it or not
REAL_ARM_FAILED = re.compile(r'\breal arm\b.*\bFAIL', re.I)
TWIN_CAUGHT = re.compile(r'\btwins?\b.*\bcaught\b')
TWIN_NOT_CAUGHT = re.compile(r'\bnot caught\b', re.I)
VERDICT_LINE = re.compile(r'^(PASS|FAIL(?: \([^)]*\))?|TIMEOUT|NONE|SKIP)  ([\d.]+) s  ((?:(?:BUILD|SLOW|HOLLOW-TWINS)  )*)(.*?)(?:  \|  .*)?$')   # prove.py: marks after the time
PREFIX = re.compile(r'^(?:(?:serial:|expect-fail:|build:|timeout\s+\d+\s*:)\s*)+')


def kind(raw, line=None):
    """'BUILD' or 'TEST'. raw = the proof file's line (its prefixes: `build:` marks a build); line = the command run (the shorthand resolved)."""
    raw = (raw or '').strip()
    head = PREFIX.match(raw)
    if head and BUILD_PREFIX in head.group(0):   # any place among the prefixes, as prove.py's parse_proof reads them (`timeout 60:build: x` too)
        return 'BUILD'
    cmd = (line or PREFIX.sub('', raw)).strip()
    if cmd == 'compile':
        return 'BUILD'
    if TEST_SCRIPT.search(cmd):
        return 'TEST'
    return 'BUILD' if BUILD_CMD.search(cmd) else 'TEST'


def slow(k, secs):
    return k == 'TEST' and secs > SLOW_SECS


def step_name(line):
    """the step's script / exe file name (`host_core_unit.py`), else its first 30 characters: the last line's slow list"""
    m = re.findall(r'[\w.-]+\.(?:py|ps1|exe|cmd|bat)\b', line or '', re.I)
    return m[0] if m else (line or '')[:30]


HOLLOW_NOTE = ('HOLLOW-TWINS: its real arm FAILED and its twins read "caught": the twins were caught by the real arm\'s own failure and prove '
               'nothing (S112 CROWDCULL-GPU); fix the real arm, then read the twins again')


def hollow_twins(lines):
    """True when the output says its real arm FAILED and names a twin as caught: the twins then prove nothing."""
    real_failed = any(REAL_ARM_FAILED.search(x) for x in lines)
    caught = any(TWIN_CAUGHT.search(x) and not TWIN_NOT_CAUGHT.search(x) for x in lines)
    return real_failed and caught


def steps_of(path):
    """-> [(secs, kind, verdict, command)] of one proof log; None when nothing readable is there."""
    if os.path.isdir(path):
        path = os.path.join(path, 'result.json')
    try:
        text = open(path, encoding='utf-8-sig', errors='replace').read()
    except OSError:
        return None
    if path.lower().endswith('.json'):
        try:
            data = json.loads(text)
        except ValueError:
            return None
        return [(float(r.get('secs') or 0), r.get('kind') or kind(r.get('raw')), r.get('verdict', '?'), r.get('raw', '')) for r in data.get('results', [])]
    out = []
    for ln in text.replace('\r\n', '\n').split('\n'):
        m = VERDICT_LINE.match(ln.rstrip())
        if m:
            marks = m.group(3).split()   # a BUILD / SLOW mark is prove's own verdict; a log without marks (before S115) is classed by its command
            k = 'BUILD' if 'BUILD' in marks else ('TEST' if 'SLOW' in marks else kind(m.group(4)))
            out.append((float(m.group(2)), k, m.group(1), m.group(4)))
    return out


def report(path):
    rows = steps_of(path)
    if rows is None:
        return ['== %s: not readable (a prove run folder, its result.json, or a saved prove stdout)' % path], False
    rows.sort(key=lambda r: -r[0])
    nslow = sum(slow(k, s) for s, k, _v, _c in rows)
    b = sum(s for s, k, _v, _c in rows if k == 'BUILD')
    t = sum(s for s, k, _v, _c in rows if k == 'TEST')
    out = ['== %s: %d steps, %d slow (TEST over %d s), total %.1f s (build %.1f s, test %.1f s)' % (path, len(rows), nslow, SLOW_SECS, b + t, b, t)]
    for s, k, v, c in rows:
        out.append('  %7.1f s  %-5s  %-4s  %-8s  %s' % (s, k, 'SLOW' if slow(k, s) else '', v.split(' ')[0], c))
    return out, True


def main(argv):
    try:
        sys.stdout.reconfigure(errors='backslashreplace')
    except (AttributeError, OSError):
        pass
    if not argv or argv[0] != '--proof' or len(argv) < 2:
        print(__doc__)
        return 2
    ok = True
    for p in argv[1:]:
        lines, good = report(p)
        ok &= good
        print('\n'.join(lines))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
