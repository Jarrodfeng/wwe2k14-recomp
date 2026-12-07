#!/usr/bin/env python3
"""S111 CENSUS check: builds tools\\census\\census_unit.cpp (src\\census.h: the SPEC parser and the path evaluator over a fake guest memory), runs it, then its planted twins
(a wrong offset / a missing dereference / a wrong length / a wrong register in the SPEC: each must exit 1), then the wiring lints (the slow-path call, the arm calls, the cvar).
  py -I tools\\census\\census_check.py [--root DIR]
Exit 0 = pass, 1 = fail. 0 game runs."""
import argparse
import os
import subprocess
import sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'


def text(root, rel):
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'compile'))   # S115 SPLIT-4: a header's text = header + hooks part
    from module_text import module_text
    return module_text(root, rel)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    out = os.path.join(root, 'out', 's111', 'census')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'census_unit.exe')
    flags = ['-std=c++20', '-Wall', '-Wextra', '-Wno-unused-parameter', '-g', '-O1', '-D_CRT_SECURE_NO_WARNINGS', '-fuse-ld=lld']
    b = subprocess.run([CLANG] + flags + [os.path.join(root, 'tools', 'census', 'census_unit.cpp'), '-o', exe], capture_output=True, text=True, cwd=out)
    if b.returncode:
        print('FAIL: did not compile\n' + b.stdout + b.stderr[-4000:])
        return 1
    for ln in b.stderr.splitlines():
        if 'census' in ln and 'warning' in ln:
            print('WARN ' + ln)
    r = subprocess.run([exe], capture_output=True, text=True, cwd=out)
    print(r.stdout.strip())
    if r.returncode:
        print('FAIL: the unit failed\n' + r.stderr)
        return 1
    bad = 0
    for plant in ('wrong_offset', 'wrong_deref', 'wrong_len', 'wrong_register'):
        p = subprocess.run([exe, '--plant', plant], capture_output=True, text=True, cwd=out)
        caught = p.returncode != 0 and any(ln.startswith('FAIL') for ln in p.stdout.splitlines())
        print('twin %-16s %s' % (plant, 'caught' if caught else 'NOT CAUGHT'))
        bad += 0 if caught else 1
    cov, host = text(root, 'src/coverage.h'), text(root, 'src/census_host.h')
    wires = [('cov_hit calls the census before the trace', 'census::OnEntry(func, seen, ctx_ptr, base, epoch)) return nullptr' in cov and cov.find('census::OnEntry(') < cov.find('auto& t = Tr();', cov.find('wwe2k14_cov_hit'))),
             ('Init arms from the cvar and its change callback', 'RegisterChangeCallback("wwe2k14_census"' in cov and 'census::Arm(REXCVAR_GET(wwe2k14_census))' in cov),
             ('coverage.h includes census_host.h', '#include "census_host.h"' in cov),
             ('the cvar is declared (the shard defines it)', 'REXCVAR_DECLARE(std::string, wwe2k14_census)' in cov),
             ('Arm bumps the epoch (armed functions reach the slow path)', 'wwe2k14_cov_epoch, next' in host),
             ('a spent spec hands its call on (the slow path sets the word, census::OnHit)', 'const Entry e = OnHit(*sp, frame, epoch);' in host and 'return e.keep;' in host
              and 'if (e.keep) __atomic_store_n(seen, coverage::kTraced' in host),
             ('Init sees census::Arm declared above it (the coverage build compiles; game_syntax has no coverage variant)',
              'inline void Arm(const std::string& value);' in cov and cov.find('inline void Arm(const std::string& value);') < cov.find('census::Arm(')),
             ('the census reads copy under the fault guard', 'return CopyGuarded(out, base + addr, n);' in host)]
    for what, ok in wires:
        print('wire %-56s %s' % (what, 'ok' if ok else 'MISSING'))
        bad += 0 if ok else 1
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
