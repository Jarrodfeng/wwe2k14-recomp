"""S112 REFLEAK: builds + runs the host unit of src/seat_refs_core.h (tools/seats/seat_refs_unit.cpp) and its planted twins. No game runs.

    py -I tools/seats/seat_refs_selftest.py   compiles seat_refs_unit.cpp with clang++ against src/seat_refs_core.h and runs it (every check must
                                              PASS, no warning), then against COPIES of the header that each carry one planted fault and requires
                                              the unit to FAIL on each.

Exit 0 = the unit passes on the shipped header and fails on every planted twin.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
HEADER = os.path.join(REPO, 'src', 'seat_refs_core.h')
NAME = 'seat_refs_core.h'

PLANTS = [
    ('rivals_not_cleared', r'for \(size_t off : \{kAllyOff, kRivalOff\}\)', 'for (size_t off : {kAllyOff})'),
    ('counters_word_lost', r'st::PutBe32\(e \+ 344, 0x3C000000u\);', ''),
    ('friends_half_reset', r'k < kFriendStride / 2', 'k < kFriendStride / 4'),
]


def find_clang():
    for c in (shutil.which('clang++'), r'C:\Program Files\LLVM\bin\clang++.exe', '/usr/bin/clang++'):
        if c and os.path.isfile(c):
            return c
    raise RuntimeError('no clang++ found (tools\\env.ps1 puts the project\'s LLVM on PATH)')


def build(text, tmp, tag):
    inc = os.path.join(tmp, tag)
    os.makedirs(inc, exist_ok=True)
    with open(os.path.join(inc, NAME), 'w', encoding='utf-8', newline='') as f:
        f.write(text)
    exe = os.path.join(inc, 'seat_refs_unit.exe')
    r = subprocess.run([find_clang(), '-std=c++20', '-Wall', '-I', inc, '-I', os.path.join(REPO, 'src'), os.path.join(HERE, 'seat_refs_unit.cpp'), '-o', exe],
                       capture_output=True, text=True, timeout=300)
    if r.returncode != 0 or not os.path.isfile(exe):
        raise RuntimeError('seat_refs_unit did not compile (%s): %s' % (tag, (r.stdout + r.stderr)[-800:]))
    return exe, r.stdout + r.stderr


def run(exe):
    r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


def main():
    text = open(HEADER, encoding='utf-8', newline='').read()
    problems = []
    tmp = tempfile.mkdtemp(prefix='seat_refs_unit_')
    try:
        exe, warn = build(text, tmp, 'shipped')
        if 'warning' in warn:
            problems.append('the unit compiles with warnings: ' + warn[-300:])
        rc, out = run(exe)
        print(out.strip())
        if rc != 0:
            problems.append('the unit fails on the shipped header')
        for name, pat, rep in PLANTS:
            new, n = re.subn(pat, rep, text, count=1)
            if n != 1:
                problems.append('plant %s: its pattern is not in the header' % name)
                continue
            pexe, _ = build(new, tmp, name)
            prc, pout = run(pexe)
            if prc == 0:
                problems.append('plant %s: the unit still passes' % name)
            else:
                print('plant %s: caught (%s)' % (name, pout.strip().splitlines()[-1] if pout.strip() else 'exit %d' % prc))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for p in problems:
        print('PROBLEM ' + p)
    print('seat_refs_selftest: %s' % ('OK' if not problems else '%d problem(s)' % len(problems)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
