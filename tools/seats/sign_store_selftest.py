"""S112 SIGNKEYS: builds + runs the host unit of src/sign_store_core.h (tools/seats/sign_store_unit.cpp) and its planted twins. No game runs.

    py -I tools/seats/sign_store_selftest.py   compiles sign_store_unit.cpp with clang++ against src/sign_store_core.h and runs it (every check must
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
HEADER = os.path.join(REPO, 'src', 'sign_store_core.h')
NAME = 'sign_store_core.h'

PLANTS = [
    ('four_reads_first_buffer', r'w\.four \? \(w\.n < kPictures \? w\.bufs\[w\.n\] : 0u\) : w\.bufs\[0\]', 'w.bufs[0]'),
    ('lay_while_waiting', r'return state_after == kStateNext \|\| state_after == kStateReadEnd \|\| state_after == kStateReadEndSingle;', 'return true;'),
    ('four_needs_no_copy', r'if \(w\.n == kAllFour\) p\.act', 'if (w.n == kAllFour && w.copy == 0) p.act'),
    ('copy_not_marked',r'else p\.act = Act::Mark;', 'else p.act = Act::None;'),
    ('merge_drops_old', r'Pictures out = old;', 'Pictures out{};'),
    ('merge_not_his', r', out\.have\[k\] = true', ''),
    # (review) the landed rule: nothing stored = keep the file's block (another man's sign on a page seat, any gap seat's on block 335)
    ('stored_any_slot', r' \|\| !p\.have\[n\]', ''),
    ('adopt_replaces', r'  if \(p\.have\[n\]\) return why = "slot already his", false;\n', ''),
    ('adopt_any_owner', r'if \(h\.owner_is_him && !h\.gap_seat', 'if (!h.gap_seat'),
    ('adopt_gap_seat', r'h\.owner_is_him && !h\.gap_seat && !h\.block_written', 'h.owner_is_him && !h.block_written'),
    ('adopt_after_write', r'h\.owner_is_him && !h\.gap_seat && !h\.block_written', 'h.owner_is_him && !h.gap_seat'),
    ('damaged_written_ok', r'if \(w\.empty\(\) \|\| w\[0\] != "written"\) return false;', 'if (w.empty() || w[0] != "written") continue;'),
    ('any_key', r'user_data_root\.empty\(\) \|\| !seat_card::ValidKey\(key\)', 'user_data_root.empty()'),
    ('magic_unchecked', r' \|\| std::memcmp\(bytes\.data\(\), kMagic, 8\) != 0', ''),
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
    exe = os.path.join(inc, 'sign_store_unit.exe')
    r = subprocess.run([find_clang(), '-std=c++20', '-Wall', '-I', inc, '-I', os.path.join(REPO, 'src'), os.path.join(HERE, 'sign_store_unit.cpp'), '-o', exe],
                       capture_output=True, text=True, timeout=300)
    if r.returncode != 0 or not os.path.isfile(exe):
        raise RuntimeError('sign_store_unit did not compile (%s): %s' % (tag, (r.stdout + r.stderr)[-800:]))
    return exe, r.stdout + r.stderr


def run(exe):
    r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


def main():
    text = open(HEADER, encoding='utf-8', newline='').read()
    problems = []
    tmp = tempfile.mkdtemp(prefix='sign_store_unit_')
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
    print('sign_store_selftest: %s' % ('OK' if not problems else '%d problem(s)' % len(problems)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
