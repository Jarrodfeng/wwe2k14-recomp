#!/usr/bin/env python3
"""S103 lane ONF: builds and runs tools\\renderer\\onf_unit.cpp: the decision of the one game build (missing required inputs are counted, never a Walk; READY is the only gate besides
the planned hold), then its four planted twins (each must exit 1), then the lints: scene_frame.h holds the count-only rule and scene_host.cpp the stale-input count-only branch
(S115 STREAMRIGS: their #if !WWE2K14_STREAM() guards and the stream build's InputsMissing rule went with the stream).
  py -I tools\\renderer\\onf_unit.py [--root DIR]
Exit 0 = pass, 1 = fail."""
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
    out = os.path.join(root, 'out', 's103', 'onf')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'onf_unit.exe')
    b = subprocess.run([CLANG, '-std=c++20', '-Wall', '-Wextra', '-pthread', '-o', exe, os.path.join(root, 'tools', 'renderer', 'onf_unit.cpp')], capture_output=True, text=True)
    if b.returncode:
        print('FAIL: did not compile\n' + b.stdout + b.stderr)
        return 1
    r = subprocess.run([exe], capture_output=True, text=True)
    print(r.stdout.strip())
    if r.returncode:
        print('FAIL: the unit test failed')
        return 1
    for plant in (1, 2, 3, 4):
        p = subprocess.run([exe, str(plant)], capture_output=True, text=True)
        if p.returncode == 0:
            print('FAIL: planted twin %d was not caught' % plant)
            return 1
        print('twin %d: caught' % plant)

    def text(rel):
        with open(os.path.join(root, rel), encoding='utf-8', errors='replace') as f:
            return f.read()
    bad = 0
    sf = text('src/renderer_game/scene_frame.h')
    ok = sf.find('else if (true) why = WhyNot::None;') > 0
    print(('ok   ' if ok else 'FAIL ') + 'scene_frame.h: DecideNow holds the count-only rule')
    bad += 0 if ok else 1
    sh = text('src/renderer_host/scene_host.cpp')
    ok = sh.find('NoteOursStale(scene_frame::CensusMissing(stale,') > 0
    print(('ok   ' if ok else 'FAIL ') + 'scene_host.cpp: the stale-input count-only branch')
    bad += 0 if ok else 1
    print('lints: %d failed' % bad)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
