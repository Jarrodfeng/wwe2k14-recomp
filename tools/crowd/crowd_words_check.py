#!/usr/bin/env python3
"""S112 CROWDCULL-REC check (offline, 0 game runs): the crowd latch's words and member set, and scene record version 3.

  py -I tools\\crowd\\crowd_words_check.py [--root DIR]

Builds tools\\crowd\\crowd_words_test.cpp against the tree's own record_io.cpp, live_scene.cpp, live_sinks.cpp and crowd_contrib.cpp and runs it:
the CPU list built from the words (src\\scene_live\\crowd_words.h, the rule rows_crowd_words.h crowd_words::ForEachDrawn) must equal the pre-S112 latch's
MemberConstants list member for member on a forged crowd with every flag combination; record version 3 (sections 42-44) must round-trip through
SerializeRecord / ParseRecord into the same objects as ExpandCrowdRuns; bad words are refused. Then the planted twin (--plant flip: one flag bit flipped
in the words) must FAIL. A check that reads nothing proves nothing: the PASS count and the twin are counted."""
import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'


def fail(msg):
    print('FAIL: ' + msg)
    return 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.path.normpath(os.path.join(HERE, '..', '..')))
    root = os.path.abspath(ap.parse_args().root)
    if not os.path.isfile(CLANG):
        return fail('%s not found' % CLANG)
    out_dir = os.path.join(root, 'out', 'crowdcull_rec')
    os.makedirs(out_dir, exist_ok=True)
    exe = os.path.join(out_dir, 'crowd_words_test.exe')
    srcs = [os.path.join(root, 'tools', 'crowd', 'crowd_words_test.cpp')] + [os.path.join(root, 'src', *p.split('/')) for p in (
        'renderer_scene/live_scene.cpp', 'renderer_scene/record_io.cpp', 'renderer_scene/live_sinks.cpp', 'scene_live/crowd_contrib.cpp')]
    sys.path.insert(0, os.path.join(HERE, '..', 'compile'))
    import unit_cache   # S115 FASTTESTS-A: compiled only when a source, a header it reads, the flags or clang changed
    b = unit_cache.build(exe, srcs, ['-std=c++20', '-O2', '-Wall', '-Wextra', '-Werror', '-D_CRT_SECURE_NO_WARNINGS', '-DNOMINMAX'], clang=CLANG)
    if not b.ok or not os.path.isfile(exe):
        return fail('crowd_words_test did not compile\n' + b.log)
    r = subprocess.run([exe], capture_output=True, text=True, timeout=300)
    text = r.stdout
    print(text.rstrip())
    passes = len(re.findall(r'^PASS ', text, re.M))
    fails = len(re.findall(r'^FAIL ', text, re.M))
    if r.returncode != 0 or fails or 'all checks passed' not in text:
        return fail('crowd_words_test exit %d, %d FAIL lines' % (r.returncode, fails))
    if passes < 20 or 'PASS planted twin: a flipped flag bit' not in text:
        return fail('expected >= 20 PASS lines and the in-process twin, got %d' % passes)
    p = subprocess.run([exe, '--plant', 'flip'], capture_output=True, text=True, timeout=300)
    if p.returncode == 0 or not re.search(r'^FAIL the CPU list from the words equals the old MemberConstants list', p.stdout, re.M):
        print(p.stdout.rstrip())
        return fail('the planted twin (--plant flip) was NOT caught')
    print('PASS: planted twin flip is caught: ' + [l for l in p.stdout.splitlines() if l.startswith('FAIL ')][0][:160])
    print('PASS: crowd_words_test: %d checks, the planted twin caught, exit 0' % passes)
    return 0


if __name__ == '__main__':
    sys.exit(main())
