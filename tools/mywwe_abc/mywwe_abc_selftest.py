"""S112 ABCMYWWE: builds + runs the host unit of src/mywwe_abc_core.h (tools/mywwe_abc/mywwe_abc_unit.cpp) and its planted twins. No game runs.

    py -I tools/mywwe_abc/mywwe_abc_selftest.py   compiles mywwe_abc_unit.cpp with clang++ against src/mywwe_abc_core.h (and the shared order in
                                                  src/roster_abc_core.h) and runs it (every check must PASS), then against COPIES of the header that each
                                                  carry one planted fault and requires the unit to FAIL on each, by a printed FAIL line and its summary.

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
HEADER = os.path.join(REPO, 'src', 'mywwe_abc_core.h')
NAME = 'mywwe_abc_core.h'

APPLY = r'for \(size_t i = 0; i < n; \+\+i\) out\[i\] = pairs\[perm\[i\]\];'
PLANTS = [
    # the pair moves whole
    ('category_left_behind', APPLY, 'for (size_t i = 0; i < n; ++i) { out[i].id = pairs[perm[i]].id; out[i].cat = pairs[i].cat; }'),
    ('id_left_behind', APPLY, 'for (size_t i = 0; i < n; ++i) { out[i].id = pairs[i].id; out[i].cat = pairs[perm[i]].cat; }'),
    # the order is applied, and the right way round
    ('order_not_applied', APPLY, 'for (size_t i = 0; i < n; ++i) out[i] = pairs[i];'),
    ('order_applied_inverted', APPLY, 'for (size_t i = 0; i < n; ++i) out[perm[i]] = pairs[i];'),
    # which pairs move: the shared Moves()
    ('any_named_word_moves', r'items\[i\]\.moves = roster_abc::Moves\(pairs\[i\]\.id, items\[i\]\.name\);', 'items[i].moves = !items[i].name.empty();'),
    ('every_pair_moves', r'items\[i\]\.moves = roster_abc::Moves\(pairs\[i\]\.id, items\[i\]\.name\);', 'items[i].moves = true;'),
    # names belong to their own pair
    ('names_shifted', r'items\[i\]\.name = i < names\.size\(\) \? names\[i\] : std::string\(\);',
     'items[i].name = names.size() ? names[(i + 1) % names.size()] : std::string();'),
]


def find_clang():
    for c in (shutil.which('clang++'), r'C:\Program Files\LLVM\bin\clang++.exe', '/usr/bin/clang++'):
        if c and os.path.isfile(c):
            return c
    raise RuntimeError('no clang++ found (tools\\env.ps1 puts the project\'s LLVM on PATH)')


def build(header_text, tmp, tag):
    inc = os.path.join(tmp, tag)
    os.makedirs(inc, exist_ok=True)
    with open(os.path.join(inc, NAME), 'w', encoding='utf-8', newline='') as f:
        f.write(header_text)
    exe = os.path.join(inc, 'mywwe_abc_unit.exe')
    defs = ['-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_CRT_SECURE_NO_WARNINGS', '-D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING']
    # -I inc first (the planted copy wins), then src for roster_abc_core.h / seat_bind_core.h and what they include
    r = subprocess.run([find_clang(), '-std=c++20', '-Wall', '-Wno-unused-command-line-argument'] + defs + ['-I', inc, '-I', os.path.join(REPO, 'src'),
                        '-I', os.path.join(REPO, 'src', 'launcher'), os.path.join(HERE, 'mywwe_abc_unit.cpp'), '-o', exe],
                       capture_output=True, text=True, timeout=300)
    if r.returncode != 0 or not os.path.isfile(exe):
        raise RuntimeError('mywwe_abc_unit did not compile (%s): %s' % (tag, (r.stdout + r.stderr)[-1200:]))
    return exe, (r.stdout + r.stderr)


def run_test(exe):
    try:
        r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
    except subprocess.TimeoutExpired:
        return 1, 'FAIL timeout\n'
    return r.returncode, r.stdout


def main():
    text = open(HEADER, encoding='utf-8', newline='').read()
    problems = []
    tmp = tempfile.mkdtemp(prefix='mywwe_abc_unit_')
    try:
        exe, warn = build(text, tmp, 'shipped')
        if 'warning' in warn:
            problems.append('the unit compiles with warnings: ' + warn[-300:])
        rc, out = run_test(exe)
        sys.stdout.write(out)
        if rc != 0 or 'PASS mywwe_abc_unit' not in out:
            problems.append('the unit FAILS on the shipped header (or ended without its summary line)')
        for name, pat, rep in PLANTS:
            new, n = re.subn(pat, lambda m: rep, text, count=1)
            if n != 1:
                problems.append('plant %s: the pattern matched %d times (the header changed under the plant)' % (name, n))
                continue
            try:
                pexe, _ = build(new, tmp, name)
                prc, pout = run_test(pexe)
            except RuntimeError as e:
                problems.append('plant %s: %s' % (name, e))
                continue
            failed = [l for l in pout.splitlines() if l.startswith('FAIL ')]
            if prc == 0:
                problems.append('plant %s: the unit still PASSES' % name)
            elif not failed or 'FAIL mywwe_abc_unit' not in pout:
                problems.append('plant %s: the unit ended with code %d without a FAIL line and its summary (a crash, not a caught fault)' % (name, prc))
            print('plant %-30s unit %s (%d failing checks)%s' % (name, 'FAILS' if prc else 'PASSES', len(failed), ': ' + failed[0][6:80].strip() if failed else ''))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for p in problems:
        print('PROBLEM: ' + p)
    print('mywwe_abc_selftest: %s (%d plants)' % ('OK' if not problems else '%d problem(s)' % len(problems), len(PLANTS)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
