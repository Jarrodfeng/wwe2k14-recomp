#!/usr/bin/env python3
r"""The Android (NDK clang, arm64) syntax check of the game's units from a tree (S101 lane 127's tools\android\wt_syntax_check_game.ps1; S115
ANDROIDLEDGER: rebuilt on tools\compile\game_syntax.py's machinery, docs\research\s115\ANDROIDLEDGER.md).

    py -I tools\android\android_syntax.py --root <tree> [--files main.cpp,renderer_scene\arena_ours.cpp] [--list-only] [--build-dir DIR] [--no-cache]
    py -I tools\android\android_syntax.py --selftest [--build-dir DIR]
    (pwsh -NoProfile -File tools\android\wt_syntax_check_game.ps1 -Worktree <tree> [-Files ...] [-ListOnly] runs the first form.)

Takes no run lock, starts no game, touches no device and builds nothing: it reads `ninja -t commands` of the MAIN checkout's Android game build
(out\android\game-arm64-off, tools\android\env.ps1 $AndroidDirs.Game; --build-dir another configured folder), the admission launcher stripped
(tools\compile\syntax_cfg.py strip_launcher), and parses each unit with the compiler those lines name (the NDK clang++) through game_syntax's own
machinery, so the Android check has what the PC check has and the old script lacked (it ran one `clang -fsyntax-only` at a time, with no store, and
parsed pch_main.h / pch_units.h as text in every unit: 864 s for 101 units in the GUESTFRAME review):
  * the result store (tools\compile\syntax_store.py, the S115 CHECKBUILD key: the flags, the unit, the compiler's id and the bytes of every file the
    unit's last parse read, from clang's own -MD list): a unit none of whose files changed is answered with no parse;
  * the PCHs (tools\compile\syntax_pch.py): src/pch_main.h for the main group (main.cpp, the hook parts, the App's units), src/pch_units.h for every
    other game unit, each built once per flag set and tree with the NDK clang, as the real build does;
  * the parse pool admitted per launch (tools\admit\admit_py.py Gate on the machine-wide ledger, up to 8 at once), under the kinds
    android.syntax.worker / android.syntax.worker.pch / android.syntax.pch_build (game_syntax set_target): the NDK clang's peaks never price a PC parse.
The tree's src comes first on the include path (game_syntax tree_args); a hook part and every main-group unit but main.cpp parse with
-Werror=undefined-inline (game_syntax diag_flags); every other unit WITHOUT the PC check's -w (S115 ANDROIDLEDGER review: the NDK toolchain's own
-Werror=format-security is an error of the real Android build, and -w hides it; the old script never passed -w). A unit with no statement in that build
yet (added after its last configure) borrows main.cpp's flags
(a main-group unit) or src/start_settings.cpp's (any other unit), as game_syntax --changed does; its line says so.
--files default: src/main.cpp and every src unit of the tree's CMakeLists.txt WWE2K14_MAIN_SOURCES and WWE2K14_SOURCES. Exit = the number of units that
FAIL (a unit that cannot be checked counts). --no-cache: no store and no PCH (every unit parsed, the headers as text).
--selftest: this tree's src/start_settings.cpp must pass and a planted unit (written under <this tree>\out\android_syntax) that stops with an #error when
__ANDROID__ and __aarch64__ are defined must FAIL with that error, so the parse is shown to run with the Android arm64 target (A1, A2); a planted
unit calling printf with a non-literal format must FAIL on the build's -Werror=format-security (A3); one unit's store key with the NDK clang differs
from its key with the same flags and the PC clang, so a PC verdict never answers an Android parse nor the reverse (A4); exit 0 only then.
--selftest --plant w: the plain parse keeps the PC's -w (A3 must FAIL). --plant samekey: the "PC" key is taken with the NDK clang's id (A4 must FAIL).
"""
import argparse
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, 'tools', 'compile'))
import game_syntax as gs  # noqa: E402

ANDROID_GAME_BUILD = os.path.join('out', 'android', 'game-arm64-off')   # tools\android\env.ps1 $AndroidDirs.Game
KIND_PREFIX = 'android.'
PLANT_MARK = 'planted: the Android arm64 target is live in this parse'
PLANT_TEXT = ('// planted by tools\\android\\android_syntax.py --selftest: the parse must run with the Android arm64 target\n'
              '#if defined(__ANDROID__) && defined(__aarch64__)\n#error ' + PLANT_MARK + '\n#endif\nint android_syntax_plant = 0;\n')
FMT_TEXT = ('// planted by tools\\android\\android_syntax.py --selftest: the Android build raises -Wformat-security to an error (the NDK toolchain)\n'
            '#include <cstdio>\nvoid android_syntax_fmt(const char* s) { std::printf(s); }\n')


def list_units(root):
    """src/main.cpp + every src unit of WWE2K14_MAIN_SOURCES and WWE2K14_SOURCES in the tree's CMakeLists.txt (the old script's reading)"""
    try:
        with open(os.path.join(root, 'CMakeLists.txt'), encoding='utf-8', errors='replace') as f:
            text = f.read()
    except OSError:
        return []
    out = ['src/main.cpp']
    for m in re.finditer(r'(?s)set\(WWE2K14_(?:MAIN_)?SOURCES(.*?)\n\)', text):
        for u in re.findall(r'(?m)^\s+(src/[\w/.]+\.cpp)', m.group(1)):
            if u not in out:
                out.append(u)
    return out


def norm_unit(f):
    rel = f.strip().replace('\\', '/')
    return rel if rel.startswith('src/') else 'src/' + rel


def compiler_of(lines, main):
    """the compiler main.cpp's line names (the NDK clang++), or None"""
    want = (main.replace('\\', '/') + '/src/main.cpp').lower()
    for ln in lines:
        m = gs.UNIT_RE.search(ln)
        if m and m.group(1).replace('\\', '/').lower() == want:
            return ln.split()[0].strip('"')
    return None


def unit_flags(lines, main, root, u):
    """(flags, note) of unit u in the Android build, or a borrow when the build has no statement for it; RuntimeError when neither exists"""
    m2 = main.replace('\\', '/')
    try:
        return gs.flags_for(lines, m2, u), ''
    except RuntimeError:
        borrow = 'src/main.cpp' if gs.is_main_unit(root, u) else 'src/start_settings.cpp'
        return gs.flags_for(lines, m2, borrow), " (no statement in the Android build yet: %s's flags)" % os.path.basename(borrow)


def pch_refs(root, main, lines, units):
    """the PCH references game_syntax run_changed builds: main.cpp's (and one hook part's) of src/pch_main.h, start_settings.cpp's of src/pch_units.h"""
    if os.environ.get('GAME_SYNTAX_NO_CACHE'):
        return []
    m2, refs = main.replace('\\', '/'), []
    if os.path.isfile(os.path.join(root, 'src', 'pch_main.h')) and any(gs.is_main_unit(root, u) for u in units):
        part = next((u for u in units if u != 'src/main.cpp' and gs.is_main_unit(root, u)), None)
        for who in ['src/main.cpp'] + ([part] if part else []):
            try:
                refs.append(gs.main_pch_ref(root, main, gs.flags_for(lines, m2, who)))
            except RuntimeError:
                pass   # the build has no line for it
    if os.path.isfile(gs._pch.header_path(root)):
        try:
            refs.append(gs._pch.make_ref(root, gs._clean(gs.tree_args(root, main, gs.flags_for(lines, m2, 'src/start_settings.cpp')))))
        except RuntimeError:
            pass
    return refs


def check(root, main, units, build_dir, extra=(), plain_diag=()):
    """parse `units` (repo-relative) of the tree `root` with the Android build's flags; extra = [(label, flags-of-unit, path)] planted jobs.
    plain_diag: a plain unit's diagnostics (none: the build's own flags decide, as the real build; the selftest's --plant w passes ['-w']).
    -> ([(label, rc, text, key, hit)], [(unit, why)] that could not be checked, the compiler)"""
    lines = gs.build_commands(main, build_dir)   # RuntimeError: no ninja / no build.ninja
    clang = compiler_of(lines, main)
    if not clang or 'clang' not in os.path.basename(clang).lower() or not os.path.isfile(clang):
        raise RuntimeError('the Android build has no clang line for src/main.cpp in %s (found %r)' % (os.path.join(main, build_dir), clang))
    gs.set_target(clang, KIND_PREFIX, plain_diag=list(plain_diag))
    gs.set_force(root, [u for u in units if not gs.is_main_unit(root, u)])
    jobs, bad = [], []
    for u in units:
        p = os.path.join(root, u)
        if not os.path.isfile(p):
            bad.append((u, 'missing ' + p))
            continue
        try:
            fl, note = unit_flags(lines, main, root, u)
        except RuntimeError as e:
            bad.append((u, str(e)))
            continue
        jobs.append((u + note, gs.with_pch(root, u, fl), p))
    for label, like, path in extra:
        jobs.append((label, unit_flags(lines, main, root, like)[0], path))
    res = gs.run_jobs(jobs, root, main, pch_refs=pch_refs(root, main, lines, units)) if jobs else []
    return res, bad, clang


def report(res, bad):
    fails = len(bad)
    for u, why in bad:
        print('FAIL %s\nerror: %s' % (u, why))
    for label, rc, text, _key, hit in res:
        print('%s %s%s' % ('ok  ' if rc == 0 else 'FAIL', label, ' (cached)' if hit and rc == 0 else (' (cached failure)' if hit else '')), flush=True)
        if rc:
            fails += 1
            print(text[:2000])
    return fails


def selftest(main, build_dir, plant=''):
    root = REPO
    d = os.path.join(root, 'out', 'android_syntax')
    os.makedirs(d, exist_ok=True)
    planted = os.path.join(d, 'plant_android.cpp')
    fmt = os.path.join(d, 'plant_format_security.cpp')
    for path, text in ((planted, PLANT_TEXT), (fmt, FMT_TEXT)):
        with open(path, 'w', encoding='utf-8') as f:
            f.write(text)
    pc_id = gs.CLANG_ID   # the PC clang's id (game_syntax's module default), read before set_target
    extra = [('planted unit (must FAIL)', 'src/start_settings.cpp', planted), ('planted format-security unit (must FAIL)', 'src/start_settings.cpp', fmt)]
    res, bad, clang = check(root, main, ['src/start_settings.cpp'], build_dir, extra=extra, plain_diag=['-w'] if plant == 'w' else [])
    print('compiler: %s' % clang)
    by = {r[0]: r for r in res}
    ok_unit = not bad and by.get('src/start_settings.cpp', (None, 1))[1] == 0
    pr = by.get('planted unit (must FAIL)')
    ok_plant = pr is not None and pr[1] != 0 and PLANT_MARK in (pr[2] or '')
    fr = by.get('planted format-security unit (must FAIL)')
    ok_fmt = fr is not None and fr[1] != 0 and 'format-security' in (fr[2] or '')
    # A4: the same unit, the same flags, the PC clang's id against the NDK clang's: the store key differs (game_syntax unit_key carries CLANG_ID)
    flags = gs._clean(gs.tree_args(root, main, unit_flags(gs.build_commands(main, build_dir), main, root, 'src/start_settings.cpp')[0]))
    unit = os.path.join(root, 'src', 'start_settings.cpp')
    k_android = gs.unit_key(flags, unit, ())
    ndk_id = gs.CLANG_ID
    gs.CLANG_ID = ndk_id if plant == 'samekey' else pc_id
    k_pc = gs.unit_key(flags, unit, ())
    gs.CLANG_ID = ndk_id
    ok_key = k_android is not None and k_pc is not None and k_android != k_pc
    print('%s A1 src/start_settings.cpp parses with the Android build\'s flags and compiler%s' % ('PASS' if ok_unit else 'FAIL', '' if ok_unit else ': %r %r' % (bad, by.get('src/start_settings.cpp', ('', '', ''))[2][:600])))
    print('%s A2 the planted unit FAILS on its #error: __ANDROID__ and __aarch64__ are defined in the parse%s' % ('PASS' if ok_plant else 'FAIL', '' if ok_plant else ': %r' % ((pr or ('', '', ''))[2][:600],)))
    print('%s A3 the planted printf(s) unit FAILS on the build\'s -Werror=format-security (no -w on a plain unit)%s' % ('PASS' if ok_fmt else 'FAIL', '' if ok_fmt else ': rc %r %r' % ((fr or ('', ''))[1], (fr or ('', '', ''))[2][:600])))
    print('%s A4 the store key of one unit and flag set differs between the NDK clang (%s) and the PC clang (%s)%s' % ('PASS' if ok_key else 'FAIL', ndk_id, pc_id if plant != 'samekey' else ndk_id + ' (planted)', '' if ok_key else ': %s / %s' % (k_android, k_pc)))
    ok = ok_unit and ok_plant and ok_fmt and ok_key
    print('android_syntax selftest: %s%s (store: %d hits, %d parsed)' % ('all PASS' if ok else 'FAIL', ' (planted: %s)' % plant if plant else '', gs.STATS['hit'], gs.STATS['miss']))
    return 0 if ok else 1


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--root', default='', help='the tree whose src is checked (a worktree); its main checkout\'s Android build gives the flags')
    ap.add_argument('--files', default='', help='comma-separated units (src/ may be left out); default: the CMakeLists.txt game lists')
    ap.add_argument('--list-only', action='store_true', help='print the units it would check and stop')
    ap.add_argument('--build-dir', default=ANDROID_GAME_BUILD, help='the configured Android game build (relative to the main checkout, or absolute)')
    ap.add_argument('--no-cache', action='store_true', help='no result store and no PCH: every unit parsed, the headers as text')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--plant', default='', choices=('', 'w', 'samekey'), help='--selftest only: w = a plain unit keeps -w (A3 must FAIL); samekey = the PC key is taken with the NDK id (A4 must FAIL)')
    a = ap.parse_args(argv)
    if a.no_cache:
        os.environ['GAME_SYNTAX_NO_CACHE'] = '1'
    if a.selftest:
        main_dir = gs.main_checkout(REPO)
        if not main_dir:
            print('FAIL: no main checkout (git) for %s' % REPO)
            return 1
        try:
            return selftest(main_dir, a.build_dir, a.plant)
        except RuntimeError as e:
            print('FAIL: %s' % e)
            return 1
    if not a.root:
        print('usage: android_syntax.py --root <tree> [--files ...] | --selftest')
        return 2
    root = os.path.abspath(a.root)
    units = [norm_unit(f) for f in a.files.split(',') if f.strip()] or list_units(root)
    if a.list_only:
        print('\n'.join(units))
        return 0
    main_dir = gs.main_checkout(root)
    if not main_dir:
        print('FAIL: %s is not in a git checkout' % root)
        return 1
    t0 = time.time()
    try:
        res, bad, clang = check(root, main_dir, units, a.build_dir)
    except RuntimeError as e:
        print('FAIL: %s' % e)
        return 1
    fails = report(res, bad)
    print('android_syntax: %d units, %d FAIL, %.0f s (compiler %s; store: %d hits, %d parsed; PCH used by %d parses)' % (
        len(units), fails, time.time() - t0, os.path.basename(clang), gs.STATS['hit'], gs.STATS['miss'], gs.PCH_STATS['used']))
    return min(fails, 255)


if __name__ == '__main__':
    sys.exit(main())
