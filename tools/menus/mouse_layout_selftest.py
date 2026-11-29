r"""S111 YXSLOTS: builds + runs the host unit of src\mouse_layout.h SlotAt / Live (tools\menus\mouse_layout_unit\mouse_layout_unit.cpp)
over a fake guest memory, and its planted twin. No game runs.

    py -I tools\menus\mouse_layout_selftest.py

The production headers are compiled UNCHANGED against tools\menus\mouse_layout_unit\stubs (stand-ins for the ReXGlue headers).
1. the unit must PASS (a six-panel screen where only two panels' slot handlers ran: a point on the four undrawn bars' ghost boxes at
   layout 0,0 gives -1);
2. the twin (`--twin`: the live set is the OLD rule, every panel that exists is live) must FAIL with a FAIL line and its summary;
3. S111 LAYOUTANCHOR: `--old-leafbox` (the anchor checks through the old anchor-4-only LeafBox, kept in the unit) must FAIL every
   check marked "(old wrong)" (9: anchors 0 / 1 / 2 / 3 / 5 / 7 in an anchor-4 group, the anchor-0 and anchor-5 groups, the lent
   size) and pass every check marked "(old right)".
Exit 0 = all three held.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
UNIT = os.path.join(HERE, 'mouse_layout_unit')


def find_clang():
    for c in (shutil.which('clang++'), r'C:\Program Files\LLVM\bin\clang++.exe', '/usr/bin/clang++'):
        if c and os.path.isfile(c):
            return c
    raise SystemExit('no clang++ found (tools\\env.ps1 puts the project\'s LLVM on PATH)')


def run(exe, *args):
    r = subprocess.run([exe, *args], capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


def main():
    tmp = tempfile.mkdtemp(prefix='mouse_layout_unit_')
    problems = []
    try:
        exe = os.path.join(tmp, 'mouse_layout_unit.exe')
        r = subprocess.run([find_clang(), '-std=c++20', '-Wall', '-DNOMINMAX', '-I', os.path.join(UNIT, 'stubs'), '-I', os.path.join(REPO, 'src'),
                            os.path.join(UNIT, 'mouse_layout_unit.cpp'), '-o', exe], capture_output=True, text=True, timeout=300)
        if r.returncode != 0 or not os.path.isfile(exe):
            raise SystemExit('mouse_layout_unit did not compile: ' + (r.stdout + r.stderr)[-1500:])
        rc, out = run(exe)
        sys.stdout.write(out)
        if rc != 0 or 'PASS mouse_layout_unit' not in out:
            problems.append('the unit FAILS on the shipped header')
        rc, out = run(exe, '--twin')
        failed = [l for l in out.splitlines() if l.startswith('FAIL ')]
        print('twin old_rule_all_panels_live: unit %s (%d failing checks)%s' % ('FAILS' if rc else 'PASSES', len(failed),
                                                                                 ': ' + failed[0] if failed else ''))
        if rc == 0:
            problems.append('twin: the unit still PASSES on the old PanelCount rule')
        elif not failed or 'FAIL mouse_layout_unit' not in out:
            problems.append('twin: ended with code %d without a FAIL line and its summary' % rc)
        rc, out = run(exe, '--old-leafbox')
        lines = out.splitlines()
        wrong = [l for l in lines if l.endswith('(old wrong)')]
        right = [l for l in lines if l.endswith('(old right)')]
        wrong_failed = [l for l in wrong if l.startswith('FAIL ')]
        right_ok = [l for l in right if l.startswith('ok  ')]
        print('twin old_leafbox: unit %s; (old wrong) %d of %d FAIL; (old right) %d of %d ok'
              % ('FAILS' if rc else 'PASSES', len(wrong_failed), len(wrong), len(right_ok), len(right)))
        if rc == 0:
            problems.append('twin old_leafbox: the unit still PASSES on the old anchor-4-only LeafBox')
        if len(wrong) != 9 or len(wrong_failed) != len(wrong):
            problems.append('twin old_leafbox: %d of %d "(old wrong)" checks FAIL (9 of 9 required)' % (len(wrong_failed), len(wrong)))
        if not right or len(right_ok) != len(right):
            problems.append('twin old_leafbox: %d of %d "(old right)" checks pass' % (len(right_ok), len(right)))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for p in problems:
        print('PROBLEM: ' + p)
    print('mouse_layout_selftest: %s' % ('OK' if not problems else '%d problem(s)' % len(problems)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
