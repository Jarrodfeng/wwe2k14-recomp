"""S112 STATEKEYS2: builds + runs the host unit of src/flip_order_core.h (tools/seats/flip_order_unit.cpp) and its planted twins. No game runs.

    py -I tools/seats/flip_order_selftest.py   compiles flip_order_unit.cpp with clang++ against src/flip_order_core.h and runs it (every check must
                                               PASS, no warning), then against COPIES of the header that each carry one planted fault (the export /
                                               purge order reverted, a failed export purged, the stay or lay map wrong) and requires the unit to FAIL on each.

Exit 0 = the unit passes on the shipped header and fails on every planted twin. A plant is a list of (pattern, replacement) pairs, each matching once.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
HEADER = os.path.join(REPO, 'src', 'flip_order_core.h')
NAME = 'flip_order_core.h'

PLANTS = [
    # the order reverted: each leaver purged right after his own export (the first purge then runs before the second export)
    ('purge_before_every_export', [
        (r'if \(!exp\(s\)\) refused\.insert\(s\.seat\);', 'if (!exp(s)) refused.insert(s.seat); else purge(s, Stay(steps, refused, now));'),
        (r'if \(!s\.leave\.empty\(\) && !refused\.count\(s\.seat\)\) purge\(s, stay\);', '(void)stay;'),
    ]),
    ('failed_export_purged', [(r'if \(!exp\(s\)\) refused\.insert\(s\.seat\);', 'exp(s);')]),
    ('prerefused_exported', [(r'if \(s\.leave\.empty\(\) \|\| refused\.count\(s\.seat\)\) continue;', 'if (s.leave.empty()) continue;')]),
    ('stay_keeps_leavers', [(r'if \(!s\.leave\.empty\(\) && !refused\.count\(s\.seat\)\) m\.erase\(s\.seat\);', ';')]),
    ('stay_drops_refused', [(r'if \(!s\.leave\.empty\(\) && !refused\.count\(s\.seat\)\) m\.erase\(s\.seat\);', 'if (!s.leave.empty()) m.erase(s.seat);')]),
    ('after_keeps_leaver', [(r'    if \(!s\.leave\.empty\(\)\) after\.erase\(s\.seat\);(\r?\n)', '')]),
    ('after_unready_seated', [(r'    else after\.erase\(s\.seat\);', '    else after[s.seat] = s.arrive;')]),
    ('after_refused_changed', [(r'    if \(refused\.count\(s\.seat\)\) continue;(\r?\n)', '')]),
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
    exe = os.path.join(inc, 'flip_order_unit.exe')
    r = subprocess.run([find_clang(), '-std=c++20', '-Wall', '-I', inc, os.path.join(HERE, 'flip_order_unit.cpp'), '-o', exe],
                       capture_output=True, text=True, timeout=300)
    if r.returncode != 0 or not os.path.isfile(exe):
        raise RuntimeError('flip_order_unit did not compile (%s): %s' % (tag, (r.stdout + r.stderr)[-800:]))
    return exe, r.stdout + r.stderr


def run(exe):
    r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


def main():
    text = open(HEADER, encoding='utf-8', newline='').read()
    problems = []
    tmp = tempfile.mkdtemp(prefix='flip_order_unit_')
    try:
        exe, warn = build(text, tmp, 'shipped')
        if 'warning' in warn:
            problems.append('the unit compiles with warnings: ' + warn[-300:])
        rc, out = run(exe)
        print(out.strip())
        if rc != 0:
            problems.append('the unit fails on the shipped header')
        for name, pairs in PLANTS:
            new = text
            ok = True
            for pat, rep in pairs:
                new, n = re.subn(pat, rep, new, count=1)
                if n != 1:
                    problems.append('plant %s: its pattern %r is not in the header' % (name, pat))
                    ok = False
            if not ok:
                continue
            pexe, _ = build(new, tmp, name)
            prc, pout = run(pexe)
            if prc == 0:
                problems.append('plant %s: the unit still passes' % name)
            elif 'FAIL ' not in pout:
                problems.append('plant %s: the unit ended with code %d without a FAIL line (a crash, not a caught fault)' % (name, prc))
            else:
                print('plant %s: caught (%s)' % (name, pout.strip().splitlines()[-1] if pout.strip() else 'exit %d' % prc))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for p in problems:
        print('PROBLEM ' + p)
    print('flip_order_selftest: %s (%d plants)' % ('OK' if not problems else '%d problem(s)' % len(problems), len(PLANTS)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
