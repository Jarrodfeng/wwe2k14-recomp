#!/usr/bin/env python3
"""S112 CUTGLITCH check: builds tools\\scene\\camera_cut_unit.cpp (the camera cut hold's rule, src\\camera_cut_hold_core.h; 0 game runs, no game,
no SDK), runs it, then its planted twins (each must exit 1 and fail its NAMED check), then the wiring needles (the hook on Camera01's step, its
cvar, its include in the app, the recording carries the setting).
  py -I tools\\scene\\camera_cut_check.py [--root DIR]
Exit 0 = pass, 1 = fail."""
import argparse
import os
import subprocess
import sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
PLANTS = {'hold_even': 'cut.even_never_changed', 'no_gate_scaled': 'gate.scaled', 'no_window': 'cut.no_overshoot'}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    out = os.path.join(root, 'out', 's112', 'cutglitch')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'camera_cut_unit.exe')
    srcs = [os.path.join(root, 'tools', 'scene', 'camera_cut_unit.cpp')]
    flags = ['-std=c++20', '-Wall', '-Wextra', '-Wno-unused-parameter', '-g', '-O1', '-D_CRT_SECURE_NO_WARNINGS', '-fuse-ld=lld']
    b = subprocess.run([CLANG] + flags + srcs + ['-o', exe], capture_output=True, text=True, cwd=out)
    if b.returncode:
        print('FAIL: did not compile\n' + b.stdout + b.stderr)
        return 1
    r = subprocess.run([exe], capture_output=True, text=True, cwd=out)
    print(r.stdout.strip())
    if r.returncode:
        print('FAIL: the unit test failed')
        return 1
    bad = 0
    for plant, name in PLANTS.items():
        p = subprocess.run([exe, '--plant', plant], capture_output=True, text=True, cwd=out)
        failed = [ln for ln in p.stdout.splitlines() if ln.startswith('FAIL')]
        ok = p.returncode != 0 and any(ln.startswith('FAIL ' + name) for ln in failed)
        print('twin %-15s %s (%s)' % (plant, 'caught' if ok else 'NOT CAUGHT', name))
        bad += 0 if ok else 1

    def text(rel):
        import sys
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'compile'))   # S115 SPLIT-4: a header's text = header + hooks part
        from module_text import module_text
        return module_text(root, rel)
    need = [
        ('src/camera_cut_hold.h', 'REX_HOOK_RAW(sub_825B69E0)', 'the hook on Camera01\'s motion step'),
        ('src/camera_cut_hold.h', 'cc::HoldOdd(t, slot.pose_t, prev, now, read ? ahead.ev : nullptr)', 'the hook runs the unit-tested rule after the original'),
        ('src/camera_cut_hold.h', 'cc::t_ahead.player = cam + 1488;', 'the hook arms the read of the evens on the eye channel player'),
        ('src/camera_cut_hold.h', 'std::fabs(cc::F32(base, cam + 1544) - t) < 1.0e-3f', 'the census counts odd updates whose eye player stands at the camera time (not clamped)'),
        ('src/camera_cut_ahead.h', 'a.have = true;  // read (all four evens equal)', 'a constant eye track counts as read (its evens are its constant)'),
        ('src/camera_cut_hold.h', 'cc::GameShowsEvenFramesOnly(lever, gw, hz)', 'the hook runs the unit-tested gate'),
        ('src/motion_fix.h', 'wwe2k14::camera_cut::SampleAhead<__imp__sub_823D91C8, true>(ctx, base);', 'the byte-key sampler reads the evens first'),
        ('src/motion_fix.h', 'wwe2k14::camera_cut::SampleAhead<__imp__sub_823D9608, false>(ctx, base);', 'the 16-bit-key sampler reads the evens first'),
        ('CMakeLists.txt', 'src/camera_cut_hold.hooks.cpp', 'the hook is compiled into the app (S115 S3: its part is a unit of the game)'),
        ('src/cvars/cvars_1.cpp', 'REXCVAR_DEFINE_BOOL(wwe2k14_fix_camera_cut, true', 'the switch, default on'),
        ('src/replay_carried.h', '"wwe2k14_fix_camera_cut"', 'a recording carries the switch (it changes what the game computes from its camera)'),
    ]
    for rel, needle, what in need:
        if needle not in text(rel):
            print('FAIL: wiring: %s (%s)' % (what, rel))
            bad += 1
    if bad:
        print('FAIL: camera_cut_check (%d)' % bad)
        return 1
    print('PASS: camera_cut_check')
    return 0


if __name__ == '__main__':
    sys.exit(main())
