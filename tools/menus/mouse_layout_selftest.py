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
4. S114 SELECT2: `--old-slotbox` (the slot step's checks through S111 MOUSEGRID's name-bar-only SlotBox, kept in the unit) must FAIL
   every check marked "(old slotbox wrong)" (3: the plate, the controller icon, the COM's plate after P1 is done) and pass every
   check marked "(old slotbox right)".
5. S114 SLOTRACE: `--live-slotbox` (the hit test on the live hide flags, the SELECT2 SlotAt kept in the unit as LiveSlotAt) must
   FAIL every check marked "(live read wrong)" (2: a click on participant 1 inside its hide window finds it, and is not the seated
   slot's grace A) and pass every check marked "(live read right)".
6. S114 SEATCLICK: `--fresh-zero` (the live set zeroed for the first frame after a stall, the SLOTRACE rule kept in the unit as
   FreshZeroLive) must FAIL every check marked "(fresh zero wrong)" (3: after a stall a click on the seated slot's plate is its
   A, on the other plate a walk back, on no slot the grace) and pass every check marked "(fresh zero right)".
Exit 0 = all six held.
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
        rc, out = run(exe, '--old-slotbox')
        lines = out.splitlines()
        wrong = [l for l in lines if l.endswith('(old slotbox wrong)')]
        right = [l for l in lines if l.endswith('(old slotbox right)')]
        wrong_failed = [l for l in wrong if l.startswith('FAIL ')]
        right_ok = [l for l in right if l.startswith('ok  ')]
        print('twin old_slotbox: unit %s; (old slotbox wrong) %d of %d FAIL; (old slotbox right) %d of %d ok'
              % ('FAILS' if rc else 'PASSES', len(wrong_failed), len(wrong), len(right_ok), len(right)))
        if rc == 0:
            problems.append('twin old_slotbox: the unit still PASSES on the name-bar-only SlotBox')
        if len(wrong) != 3 or len(wrong_failed) != len(wrong):
            problems.append('twin old_slotbox: %d of %d "(old slotbox wrong)" checks FAIL (3 of 3 required)' % (len(wrong_failed), len(wrong)))
        if not right or len(right_ok) != len(right):
            problems.append('twin old_slotbox: %d of %d "(old slotbox right)" checks pass' % (len(right_ok), len(right)))
        rc, out = run(exe, '--live-slotbox')
        lines = out.splitlines()
        wrong = [l for l in lines if l.endswith('(live read wrong)')]
        right = [l for l in lines if l.endswith('(live read right)')]
        wrong_failed = [l for l in wrong if l.startswith('FAIL ')]
        right_ok = [l for l in right if l.startswith('ok  ')]
        print('twin live_slotbox: unit %s; (live read wrong) %d of %d FAIL; (live read right) %d of %d ok'
              % ('FAILS' if rc else 'PASSES', len(wrong_failed), len(wrong), len(right_ok), len(right)))
        if rc == 0:
            problems.append('twin live_slotbox: the unit still PASSES on the live-flag hit test')
        if len(wrong) != 2 or len(wrong_failed) != len(wrong):
            problems.append('twin live_slotbox: %d of %d "(live read wrong)" checks FAIL (2 of 2 required)' % (len(wrong_failed), len(wrong)))
        if not right or len(right_ok) != len(right):
            problems.append('twin live_slotbox: %d of %d "(live read right)" checks pass' % (len(right_ok), len(right)))
        rc, out = run(exe, '--fresh-zero')
        lines = out.splitlines()
        wrong = [l for l in lines if l.endswith('(fresh zero wrong)')]
        right = [l for l in lines if l.endswith('(fresh zero right)')]
        wrong_failed = [l for l in wrong if l.startswith('FAIL ')]
        right_ok = [l for l in right if l.startswith('ok  ')]
        print('twin fresh_zero: unit %s; (fresh zero wrong) %d of %d FAIL; (fresh zero right) %d of %d ok'
              % ('FAILS' if rc else 'PASSES', len(wrong_failed), len(wrong), len(right_ok), len(right)))
        if rc == 0:
            problems.append('twin fresh_zero: the unit still PASSES on the live set zeroed after a stall')
        if len(wrong) != 3 or len(wrong_failed) != len(wrong):
            problems.append('twin fresh_zero: %d of %d "(fresh zero wrong)" checks FAIL (3 of 3 required)' % (len(wrong_failed), len(wrong)))
        if not right or len(right_ok) != len(right):
            problems.append('twin fresh_zero: %d of %d "(fresh zero right)" checks pass' % (len(right_ok), len(right)))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for p in problems:
        print('PROBLEM: ' + p)
    print('mouse_layout_selftest: %s' % ('OK' if not problems else '%d problem(s)' % len(problems)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
