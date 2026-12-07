#!/usr/bin/env python3
"""S115 MATCHSPLIT: builds tools\\scene\\host_split_unit.cpp (src\\renderer_host\\host_split.h: the device's rung, the per-frame decision, the census line, the frame hash) and runs it.
0 game runs, no game, no SDK, no GPU. The stage on the real SceneHost (order, timing, the unordered twin) is tools\\scene\\host_split_rig.py.

  py -I tools\\scene\\host_split_check.py [--root DIR]
Exit 0 = pass, 1 = fail."""
# entry: wwe2k14::scene_host::host_split::Decide (through host_split_unit.cpp)
import argparse
import os
import subprocess
import sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    out = os.path.join(root, 'out', 's115', 'matchsplit')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'host_split_unit.exe')
    flags = ['-std=c++20', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-Wno-missing-field-initializers', '-g', '-O1', '-D_CRT_SECURE_NO_WARNINGS', '-DNOMINMAX', '-fuse-ld=lld']
    b = subprocess.run([CLANG] + flags + [os.path.join(root, 'tools', 'scene', 'host_split_unit.cpp'), '-o', exe], capture_output=True, text=True)
    if b.returncode:
        print('FAIL: did not compile\n' + b.stdout + b.stderr)
        return 1
    r = subprocess.run([exe], capture_output=True, text=True)
    print(r.stdout.strip())
    if r.returncode:
        print('host_split_check: FAIL')
        return 1
    print('host_split_check: PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
