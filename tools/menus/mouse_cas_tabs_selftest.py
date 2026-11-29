r"""S111 CASTABS: builds + runs the host unit of src\mouse_cas_tabs.h (tools\menus\mouse_cas_tabs_unit\mouse_cas_tabs_unit.cpp) over a fake
guest memory (the stubs of tools\menus\mouse_layout_unit), and its two planted twins. No game runs.

    py -I tools\menus\mouse_cas_tabs_selftest.py

1. the unit must PASS; 2. `--twin pixelflag` (the 2D transform's +20 flag 0: the measure does not halve), `--twin record` (the page
draws a record without the tab group) and `--twin order` (the dots laid right to left) must each FAIL with a FAIL line and the summary.
Exit 0 = all held.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
UNIT = os.path.join(HERE, 'mouse_cas_tabs_unit')
STUBS = os.path.join(HERE, 'mouse_layout_unit', 'stubs')


def find_clang():
    for c in (shutil.which('clang++'), r'C:\Program Files\LLVM\bin\clang++.exe', '/usr/bin/clang++'):
        if c and os.path.isfile(c):
            return c
    raise SystemExit('no clang++ found (tools\\env.ps1 puts the project\'s LLVM on PATH)')


def run(exe, *args):
    r = subprocess.run([exe, *args], capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


def main():
    tmp = tempfile.mkdtemp(prefix='mouse_cas_tabs_unit_')
    problems = []
    try:
        exe = os.path.join(tmp, 'mouse_cas_tabs_unit.exe')
        r = subprocess.run([find_clang(), '-std=c++20', '-Wall', '-DNOMINMAX', '-I', STUBS, '-I', os.path.join(REPO, 'src'),
                            os.path.join(UNIT, 'mouse_cas_tabs_unit.cpp'), '-o', exe], capture_output=True, text=True, timeout=300)
        if r.returncode != 0 or not os.path.isfile(exe):
            raise SystemExit('mouse_cas_tabs_unit did not compile: ' + (r.stdout + r.stderr)[-1500:])
        rc, out = run(exe)
        sys.stdout.write(out)
        if rc != 0 or 'PASS mouse_cas_tabs_unit' not in out:
            problems.append('the unit FAILS on the shipped header')
        for twin in ('pixelflag', 'record', 'order'):
            rc, out = run(exe, '--twin', twin)
            failed = [l for l in out.splitlines() if l.startswith('FAIL ')]
            print('twin %s: unit %s (%d failing checks)%s' % (twin, 'FAILS' if rc else 'PASSES', len(failed), ': ' + failed[0] if failed else ''))
            if rc == 0:
                problems.append('twin %s: the unit still PASSES' % twin)
            elif not failed or 'FAIL mouse_cas_tabs_unit' not in out:
                problems.append('twin %s: ended with code %d without a FAIL line and its summary' % (twin, rc))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for p in problems:
        print('PROBLEM: ' + p)
    print('mouse_cas_tabs_selftest: %s' % ('OK' if not problems else '%d problem(s)' % len(problems)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
