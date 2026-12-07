"""Session 102 lanes W1/W2: read the compile flags a configured build folder would use (build.ninja) for one generated guest TU and one of OUR
source TUs, and check them against what the release wants. Read-only, no build, no game.
    py -I tools\\release\\check_build_flags.py BUILD_DIR --guest v3|base --ours v3|base [--profdata PATH|none] [--pgo-ours yes|no]
    py -I tools\\release\\check_build_flags.py --selftest     planted build.ninja texts (no build folder)
Exit 0 = every expectation holds; 1 = one does not (the lines say which). tools\\release\\prove_build_flags.ps1 runs it on real configures, with a
planted mismatch (a base build checked against v3 expectations) that must exit 1.
S115 SPLIT step T: src/main.cpp (and the hook parts) compile in the object library wwe2k14_main, whose flags are wwe2k14's read through generator
expressions (CMakeLists.txt): a second path, so its main.cpp is checked against the `ours` expectations too (a build from before the split: main.cpp
under wwe2k14.dir).
"""
import argparse, re, sys

V3 = ['-mavx2', '-mfma', '-mbmi', '-mbmi2', '-mmovbe', '-mlzcnt', '-mpopcnt', '-ffp-contract=off']
GUEST_TU = r'build CMakeFiles/wwe2k14_recomp\.dir/generated/default/wwe2k14_recomp\.\d+\.cpp\.obj:'
OURS_TU = r'build CMakeFiles/wwe2k14\.dir/src/renderer_scene/[A-Za-z0-9_]+\.cpp\.obj:'
MAIN_TU = r'build CMakeFiles/wwe2k14(?:_main)?\.dir/src/main\.cpp\.obj:'


def flags_of(lines, pat):
    for i, l in enumerate(lines):
        if re.match(pat, l):
            for j in range(i + 1, min(i + 12, len(lines))):
                if lines[j].startswith('  FLAGS = '):
                    return l.split(':')[0], lines[j]
            raise SystemExit(f'FAIL: no FLAGS line under {l[:90]}')
    raise SystemExit(f'FAIL: no build statement matching {pat} (is the folder configured, and does it hold the generated code?)')


def check(lines, guest, ours, profdata='none', pgo_ours='no'):
    """-> the number of failed expectations (each printed)."""
    bad = 0
    # S115 STREAMDEL: one game build (the stream-free one): the cache / DEFINES checks of WWE2K14_KEEP_STREAM (2026-11-18) are gone with the option.
    ours_prof = profdata != 'none' and pgo_ours == 'yes'
    for tag, pat, want_isa, want_prof in (('guest', GUEST_TU, guest, profdata != 'none'),
                                          ('ours', OURS_TU, ours, ours_prof),
                                          ('main group', MAIN_TU, ours, ours_prof)):
        name, fl = flags_of(lines, pat)
        for f in V3:
            has = (' ' + f + ' ') in (fl + ' ')
            if has != (want_isa == 'v3'):
                print(f'FAIL {tag}: {name.split("/")[-1]} {"lacks" if want_isa == "v3" else "has"} {f}')
                bad += 1
        m = re.search(r'-fprofile-instr-use=(\S+)', fl)
        if want_prof:
            want = profdata.replace('\\', '/').lower()
            if not m or m.group(1).replace('\\', '/').lower() != want:
                print(f'FAIL {tag}: wanted -fprofile-instr-use={profdata}, flags have {m.group(1) if m else "none"}')
                bad += 1
        elif m:
            print(f'FAIL {tag}: has -fprofile-instr-use={m.group(1)} but none was wanted')
            bad += 1
        if '-fprofile-instr-generate' in fl:
            print(f'FAIL {tag}: is instrumented (-fprofile-instr-generate) in a use/release build')
            bad += 1
        print(f'{"ok  " if not bad else "    "}{tag}: {name.split("/")[-1]}  isa={want_isa} profile={"yes" if want_prof else "no"}')
    return bad


def selftest():
    """Planted build.ninja texts: each case's verdict must be the wanted one."""
    v3 = ' '.join(V3)

    def ninja(guest_fl, ours_fl, main_fl, main_dir='wwe2k14_main'):
        return [f'build CMakeFiles/wwe2k14_recomp.dir/generated/default/wwe2k14_recomp.0.cpp.obj: CXX x', f'  FLAGS = -O3 {guest_fl}',
                f'build CMakeFiles/wwe2k14.dir/src/renderer_scene/front_end.cpp.obj: CXX x', f'  FLAGS = -O3 {ours_fl}',
                f'build CMakeFiles/{main_dir}.dir/src/main.cpp.obj: CXX x', f'  FLAGS = -O3 {main_fl}']
    prof = '-fprofile-instr-use=C:/p/g.profdata'
    cases = (('v3 + wide profile everywhere', ninja(f'{v3} {prof}', f'{v3} {prof}', f'{v3} {prof}'), ('v3', 'v3', 'C:/p/g.profdata', 'yes'), 0),
             ('main.cpp without the v3 flags (the object library lost the game target\'s options)', ninja(v3, v3, '-msse4.1'), ('v3', 'v3'), 1),
             ('main.cpp without the wide profile', ninja(prof, prof, ''), ('base', 'base', 'C:/p/g.profdata', 'yes'), 1),
             ('a build from before the split (main.cpp under wwe2k14.dir), base flags', ninja('', '', '', 'wwe2k14'), ('base', 'base'), 0))
    fails = 0
    for what, lines, args, want_bad in cases:
        got = check(lines, *args)
        good = (got > 0) == bool(want_bad)
        fails += not good
        print(f'{"ok  " if good else "FAIL"} selftest: {what}: {got} failed expectation(s)')
    print('check_build_flags selftest:', 'PASS' if not fails else f'FAIL ({fails})')
    return 1 if fails else 0


def main():
    if sys.argv[1:] == ['--selftest']:
        return selftest()
    ap = argparse.ArgumentParser()
    ap.add_argument('build_dir')
    ap.add_argument('--guest', choices=['v3', 'base'], required=True)
    ap.add_argument('--ours', choices=['v3', 'base'], required=True)
    ap.add_argument('--profdata', default='none')
    ap.add_argument('--pgo-ours', choices=['yes', 'no'], default='no')
    a = ap.parse_args()
    try:
        lines = open(a.build_dir.rstrip('\\/') + '/build.ninja', encoding='utf-8', errors='replace').read().splitlines()
    except OSError as e:
        print('FAIL: cannot read build.ninja:', e)
        return 1
    bad = check(lines, a.guest, a.ours, a.profdata, a.pgo_ours)
    print('check_build_flags:', 'PASS' if not bad else f'FAIL ({bad})')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
