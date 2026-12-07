# Selftest for game_syntax --changed's pure parts (S103 GSB review fixes). py -I tools\compile\game_syntax_selftest.py   (GS_DIR=<folder holding game_syntax.py + proc.py> tests another copy)
# Scratch git repos in a temp folder, no compile, no game:
#   1 default_base in a builder worktree after `git merge <session branch>` = the merge-base (the builder's own edits are in the changed set), never HEAD^1 (what the session brought in)
#   2 default_base on the main checkout: last-pass sha (an ancestor) wins; a non-ancestor / missing one falls back to HEAD^1 (a non-merge HEAD is still diffed against its parent)
#   3 a failed git diff gives None (the caller FAILs), not an empty changed set
#   4 a renamed header is split into delete + add (--no-renames); a deleted header still maps to its includers; src/pch_main.h reaches src/main.cpp
import os, subprocess, sys, tempfile, shutil
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, os.environ.get('GS_DIR', str(HERE)))
import game_syntax as gs

FAILS = []
ENV = dict(os.environ, GIT_AUTHOR_NAME='t', GIT_AUTHOR_EMAIL='t@t', GIT_COMMITTER_NAME='t', GIT_COMMITTER_EMAIL='t@t')


def ok(cond, text):
    print(('ok    ' if cond else 'FAIL  ') + text, flush=True)
    if not cond:
        FAILS.append(text)


def git(root, *a):
    r = subprocess.run(['git', '-C', str(root)] + list(a), env=ENV, capture_output=True, text=True)
    if r.returncode:
        raise RuntimeError(r.stderr)
    return r.stdout.strip()


def put(root, rel, text):
    p = Path(root) / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text)


def main():
    tmp = Path(tempfile.mkdtemp(prefix='gs_selftest_'))
    try:
        M = tmp / 'main'
        M.mkdir()
        git(M, 'init', '-q', '-b', 'main')
        put(M, 'src/a.h', '// a\n')
        put(M, 'src/a.cpp', '#include "a.h"\n#include "gone.h"\n')
        put(M, 'src/gone.h', '// gone\n')
        put(M, 'src/main.cpp', 'int main(){}\n')
        put(M, 'src/pch_main.h', '#pragma once\n')
        git(M, 'add', '-A'); git(M, 'commit', '-qm', 'c1')
        c1 = git(M, 'rev-parse', 'HEAD')
        W = tmp / 'wt'
        git(M, 'worktree', 'add', '-q', '-b', 'b', str(W))
        put(W, 'src/a.h', '// builder edit\n')
        git(W, 'commit', '-qam', 'builder')
        put(M, 'src/main.cpp', 'int main(){return 1;}\n')
        git(M, 'commit', '-qam', 'c3 on main')
        git(W, 'merge', '-q', '--no-edit', 'main')
        # 1
        base = gs.default_base(str(W), str(M))
        c3 = git(M, 'rev-parse', 'HEAD')
        ok(base == c3 and base != git(W, 'rev-parse', 'HEAD^1'), '1 builder worktree after the session merge: base is the merge-base (the session tip), not HEAD^1 (got %s)' % base)
        ch = gs.changed_files(str(W), base)
        ok(ch == ['src/a.h'], '1 the changed set is exactly the builder\'s own edit, not what the session brought in (%s)' % ch)
        # 2
        ok(gs.default_base(str(M), str(M)) == 'HEAD^1', '2 main checkout, no last-pass file: HEAD^1')
        lp = Path(gs.last_pass_file(str(M), str(M)))
        lp.parent.mkdir(parents=True, exist_ok=True)
        lp.write_text(c1 + '\n')
        ok(gs.default_base(str(M), str(M)) == c1, '2 main checkout, last-pass sha is an ancestor of HEAD: it is the base')
        lp.write_text(git(W, 'rev-parse', 'HEAD') + '\n')
        ok(gs.default_base(str(M), str(M)) == 'HEAD^1', '2 main checkout, last-pass sha not an ancestor: HEAD^1')
        lp.write_text('deadbeef\n')
        ok(gs.default_base(str(M), str(M)) == 'HEAD^1', '2 main checkout, junk last-pass sha: HEAD^1')
        # 3
        ok(gs.changed_files(str(M), 'no_such_ref_xyz') is None, '3 a failed git diff returns None, not an empty list')
        # 4
        git(M, 'mv', 'src/a.h', 'src/b.h')
        git(M, 'rm', '-q', 'src/gone.h')
        ch = gs.changed_files(str(M), 'HEAD')
        ok(ch is not None and 'src/a.h' in ch and 'src/b.h' in ch, '4 a rename is a delete plus an add (%s)' % ch)
        ok('src/a.cpp' in gs.units_for_changed(str(M), ['src/gone.h']), '4 a deleted header still reaches the unit that includes it')
        ok('src/main.cpp' in gs.units_for_changed(str(M), ['src/pch_main.h']), '4 src/pch_main.h reaches src/main.cpp')
        ok('src/a.cpp' in gs.units_for_changed(str(M), ['src/a.h']), '4 a changed (renamed-away) header reaches its includer')
        # 5 S111 GSCOV: the cov build is added by main.cpp in the unit set (or a header reaching it), never otherwise; a missing coverage-off configure is BLOCKED naming configure.ps1
        ok(gs.with_auto_cov(['off'], ['src/main.cpp', 'src/a.cpp']) == ['off', 'cov'], '5 main.cpp in the unit set adds cov')
        ok(gs.with_auto_cov(['off'], ['src/a.cpp']) == ['off'], '5 no main.cpp: no cov')
        ok(gs.with_auto_cov(['off'], ['src/main.cpp'], auto=False) == ['off'], '5 --no-auto-cov: no cov')
        ok(gs.with_auto_cov(['cov'], ['src/main.cpp']) == ['cov'], '5 cov asked for: not doubled')
        ok('src/main.cpp' in gs.units_for_changed(str(M), ['src/pch_main.h']), '5 a header main.cpp includes reaches main.cpp (so it picks cov)')
        put(M, 'src/shard.cpp', '#if defined(WWE2K14_COVERAGE)\nint x;\n#endif\n')
        put(M, 'src/viaheader.h', '#if WWE2K14_COVERAGE\n#endif\n')
        put(M, 'src/viaheader.cpp', '#include "viaheader.h"\n')
        cu = gs.cov_units(str(M), ['src/shard.cpp', 'src/viaheader.cpp', 'src/a.cpp', 'src/main.cpp'])
        ok(cu == ['src/main.cpp', 'src/shard.cpp', 'src/viaheader.cpp'], '5 cov_units: own text, an included header\'s text, main.cpp; not a plain unit (%s)' % cu)
        ok(gs.with_auto_cov(['off'], ['src/shard.cpp'], True, cu) == ['off', 'cov'], '5 a changed WWE2K14_COVERAGE shard adds cov')
        try:
            gs.cov_lines(str(M))
            ok(False, '5 no coverage-off configure must be BLOCKED')
        except gs.Blocked as e:
            ok('BLOCKED' in str(e) and 'tools\\coverage\\configure.ps1' in str(e), '5 missing coverage-off configure: BLOCKED naming tools\\coverage\\configure.ps1')
        # 6 S115 SPLIT: a hook part listed in set(WWE2K14_MAIN_SOURCES ...) is a main-group unit: pch_main.h first, no plain-unit force-include, reached by pch_main.h
        put(M, 'CMakeLists.txt', 'set(WWE2K14_SOURCES\n    src/a.cpp\n)\nset(WWE2K14_MAIN_SOURCES\n    src/main.cpp\n    # src/commented.hooks.cpp\n    src/x.hooks.cpp\n)\n')
        put(M, 'src/x.hooks.cpp', '#include "a.h"\n')
        ok(gs.main_group(str(M)) == {'src/main.cpp', 'src/x.hooks.cpp'}, '6 main_group: main.cpp + the listed part, not a commented one (%s)' % sorted(gs.main_group(str(M))))
        ok(gs.with_pch(str(M), 'src/x.hooks.cpp', [])[-1].endswith('src/pch_main.h') and gs.with_pch(str(M), 'src/a.cpp', []) == [], '6 with_pch: the part gets pch_main.h, a plain unit does not')
        fu = gs.force_units(str(M), ['src/a.cpp', 'src/x.hooks.cpp', 'src/main.cpp'])
        ok(sorted(os.path.basename(x) for x in fu) == ['a.cpp'], '6 force_units: the part takes no pch_units.h force-include (%s)' % sorted(fu))
        uc = gs.units_for_changed(str(M), ['src/pch_main.h'])
        ok('src/x.hooks.cpp' in uc and 'src/a.cpp' not in uc, '6 src/pch_main.h reaches the part, not a plain unit (%s)' % uc)
        # 7 S115 SPLIT-4: a hook part that calls an inline function its closure only declares FAILS (the link would miss the symbol); the same text as a plain
        # unit passes (-w); the part with the defining header included passes
        os.environ['GAME_SYNTAX_NO_CACHE'] = '1'
        try:
            decl = 'namespace n { inline int F(int); }\nint G(int x) { return n::F(x); }\n'
            put(M, 'src/y.hooks.cpp', decl)
            put(M, 'src/y.cpp', decl)
            put(M, 'src/z.hooks.cpp', decl + 'namespace n { inline int F(int x) { return x + 1; } }\n')
            r1 = gs.syntax_run(['-std=c++20'], str(M / 'src/y.hooks.cpp'), (), None)
            r2 = gs.syntax_run(['-std=c++20'], str(M / 'src/y.cpp'), (), None)
            r3 = gs.syntax_run(['-std=c++20'], str(M / 'src/z.hooks.cpp'), (), None)
            ok(r1[0] != 0 and 'undefined-inline' in r1[1], '7 a part calling a declared-only inline FAILS (rc %s)' % r1[0])
            ok(r2[0] == 0, '7 the same text as a plain unit passes (-w) (rc %s: %s)' % (r2[0], r2[1][:200]))
            ok(r3[0] == 0, '7 the part with the inline defined passes (rc %s: %s)' % (r3[0], r3[1][:200]))
            # S115 LONGPOLE review: ANY unit of the main group but main.cpp includes only what its body names (src/kernel_vdswap.cpp, src/frame_stats.cpp:
            # neither a hook part nor an App unit): the same text listed in set(WWE2K14_MAIN_SOURCES ...) FAILS; main.cpp and an unlisted unit stay -w
            cm6 = (M / 'CMakeLists.txt').read_text()
            put(M, 'CMakeLists.txt', cm6.replace('    src/x.hooks.cpp\n', '    src/x.hooks.cpp\n    src/k.cpp  # a main-group unit\n'))
            put(M, 'src/k.cpp', decl)
            r4 = gs.syntax_run(['-std=c++20'], str(M / 'src/k.cpp'), (), None)
            ok(r4[0] != 0 and 'undefined-inline' in r4[1], '7 a main-group unit (not a part, not an App unit) calling a declared-only inline FAILS (rc %s)' % r4[0])
            ok(not gs.is_part(str(M / 'src/main.cpp')) and not gs.is_part(str(M / 'src/y.cpp')) and gs.is_part(str(M / 'src/k.cpp')),
               '7 is_part: a listed main-group unit yes; main.cpp and an unlisted unit no')
            put(M, 'CMakeLists.txt', cm6)
        finally:
            os.environ.pop('GAME_SYNTAX_NO_CACHE', None)
        # (S115 SPLIT-4 review) the store key: a -w verdict of the same text never answers for a part. S115 CHECKBUILD: the unit key carries PART_DIAG for a part only
        k1 = gs.unit_key(['-std=c++20'], str(M / 'src/y.hooks.cpp'), ())
        k2 = gs.unit_key(['-std=c++20'], str(M / 'src/y.cpp'), ())
        saved_diag = list(gs.PART_DIAG)
        gs.PART_DIAG[:] = ['-Werror=planted-other']
        try:
            k1b = gs.unit_key(['-std=c++20'], str(M / 'src/y.hooks.cpp'), ())
            k2b = gs.unit_key(['-std=c++20'], str(M / 'src/y.cpp'), ())
        finally:
            gs.PART_DIAG[:] = saved_diag
        ok(k1 and k2 and k1 != k2 and k1 != k1b and k2 == k2b, '7 a part\'s store key carries its diagnostics (PART_DIAG), a plain unit\'s does not (%s / %s)' % (k1, k2))
        # 8 S115 SPLIT-4 review: main's coverage build, configured before a hook part existed, has no line for it: the part takes main.cpp's coverage
        # flags (as the off build's borrow does) instead of being skipped; a plain unit it does not compile, and any unit of the off build, still raise
        cov = ['clang++ -DWWE2K14_COVERAGE=1 -DWWE2K14_VERSION=x -O2 -c C:/m/src/main.cpp']
        try:
            fl, borrowed = gs.unit_build_flags(cov, 'C:/m', 'src/x.hooks.cpp', 'cov', str(M))
            ok(borrowed and '-DWWE2K14_COVERAGE=1' in fl, '8 a part the coverage build lacks borrows main.cpp\'s coverage flags (%s)' % fl)
        except (AttributeError, RuntimeError) as e:
            ok(False, '8 a part the coverage build lacks borrows main.cpp\'s coverage flags (%s)' % e)
        for u, b in (('src/a.cpp', 'cov'), ('src/x.hooks.cpp', 'off')):
            try:
                gs.unit_build_flags(cov, 'C:/m', u, b, str(M))
                ok(False, '8 %s [%s]: no borrow (it must raise)' % (u, b))
            except RuntimeError:
                ok(True, '8 %s [%s]: no borrow' % (u, b))
            except AttributeError as e:
                ok(False, '8 %s [%s]: %s' % (u, b, e))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print('FAIL: %d' % len(FAILS) if FAILS else 'PASS: game_syntax selftest')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
