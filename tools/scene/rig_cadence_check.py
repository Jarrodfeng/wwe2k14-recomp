#!/usr/bin/env python3
"""S112 FRONTROW check: builds tools\\scene\\rig_cadence_unit.cpp (the light rig's 30 fps cadence rule, src\\rig_cadence.h; 0 game runs, no game,
no SDK), runs it, then its planted twins (each must exit 1 and fail its NAMED check), then the wiring needles (the two hooks, the cvar, the app include,
the recording carries the setting).
  py -I tools\\scene\\rig_cadence_check.py [--root DIR]
Exit 0 = pass, 1 = fail."""
import argparse
import os
import subprocess
import sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
PLANTS = {'start_forces': 'time.no_drift', 'no_double': 'rows.even_times'}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    out = os.path.join(root, 'out', 's112', 'frontrow')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'rig_cadence_unit.exe')
    srcs = [os.path.join(root, 'tools', 'scene', 'rig_cadence_unit.cpp')]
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
        print('twin %-12s %s (%s)' % (plant, 'caught' if ok else 'NOT CAUGHT', name))
        bad += 0 if ok else 1

    def text(rel):
        import sys
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'compile'))   # S115 SPLIT-4: a header's text = header + hooks part
        from module_text import module_text
        return module_text(root, rel)
    need = [
        ('src/rig_cadence_glue.h', 'REX_HOOK_RAW(sub_82417720)', 'the hook on the light-set task'),
        ('src/rig_cadence_glue.h', 'REX_HOOK_RAW(sub_823E3F08)', 'the hook on the shared player advance'),
        ('src/rig_cadence_glue.h', 'rc::RunNow(rc::g_phase[obj])', 'the task hook runs the unit-tested cadence'),
        ('src/rig_cadence_glue.h', 'rc::Doubling doubling;', 'the doubling flag is scoped to the one task call'),
        ('src/rig_cadence_glue.h', 'rc::AdvanceStep(ctx.f1.f64)', 'the advance hook runs the unit-tested step'),
        ('src/cvars/cvars_1.cpp', 'REXCVAR_DEFINE_BOOL(wwe2k14_fix_rig_cadence, true', 'the switch, default on'),
        ('CMakeLists.txt', 'src/rig_cadence_glue.hooks.cpp', 'the hooks are compiled into the app (S115 S3: its part is a unit of the game)'),
        ('src/replay_carried.h', '"wwe2k14_fix_rig_cadence"', 'a recording carries the switch'),
    ]
    for rel, needle, what in need:
        if needle not in text(rel):
            print('FAIL: wiring: %s (%s)' % (what, rel))
            bad += 1
    if bad:
        print('FAIL: rig_cadence_check (%d)' % bad)
        return 1
    print('PASS: rig_cadence_check')
    return 0


if __name__ == '__main__':
    sys.exit(main())
