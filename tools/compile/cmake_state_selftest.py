#!/usr/bin/env python3
"""cmake_state selftest (S111 NEEDSMAIN, docs/research/s111/NEEDSMAIN.md): game_syntax's cmake_state compares the CMake inputs' CONTENT, never their line endings.

  py -I tools\\compile\\cmake_state_selftest.py [--mutant]      --mutant = the same rows against the OLD byte compare (row A must then be caught)

The false stop it reproduces: core.autocrlf=true writes a worktree's checkout with CRLF, while main's generated/rexglue.cmake holds LF: the same committed blob, different bytes,
and every landing whose unit set held src/main.cpp (the cov build runs cmake_state unconditionally) exited 4 NEEDS-MAIN.
Rows (scratch folders under the system temp, no git, no cmake, < 1 s):
  A  every real input in the tree = main's with CRLF line ends: no reason (the old byte compare gave one per file)
  B  generated/rexglue.cmake with one added line (CRLF in the tree): the reason names it (a real CMake input change is still caught)
  C  CMakeLists.txt with one changed define, same line ends: the reason names it
  D  a real input missing from the tree but present in main: the reason names it
Exit 0 = every row as expected (with --mutant: the old compare is caught on row A), 1 = a row wrong."""
import argparse
import os
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game_syntax as gs   # noqa: E402
import syntax_cfg as cfg   # noqa: E402

BODY = b'# planted CMake input\nset(X 1)\nif(X)\n    message(STATUS "x")\nendif()\n'


def _fill(d, crlf):
    for f in cfg.REAL_INPUTS:
        p = os.path.join(d, f)
        os.makedirs(os.path.dirname(p) or d, exist_ok=True)
        open(p, 'wb').write(BODY.replace(b'\n', b'\r\n') if crlf else BODY)


def rows(scratch):
    res = {}
    main, tree = os.path.join(scratch, 'main'), os.path.join(scratch, 'tree')
    _fill(main, False)
    _fill(tree, True)
    raw = [f for f in cfg.REAL_INPUTS if open(os.path.join(main, f), 'rb').read() != open(os.path.join(tree, f), 'rb').read()]
    why = gs.cmake_state(tree, main, [])
    res['A CRLF-only difference gives no reason'] = ([] if len(raw) == len(cfg.REAL_INPUTS) else ['fixture: only %d of %d files differ in bytes' % (len(raw), len(cfg.REAL_INPUTS))]) + \
        (['reasons given: %s' % '; '.join(why[:3])] if why else [])
    rel = 'generated/rexglue.cmake'
    open(os.path.join(tree, rel), 'wb').write((BODY + b'set(Y 2)\n').replace(b'\n', b'\r\n'))
    why = gs.cmake_state(tree, main, [])
    res['B an added line in rexglue.cmake is caught'] = [] if any(rel in w for w in why) else ['no reason names %s: %s' % (rel, why)]
    open(os.path.join(tree, rel), 'wb').write(BODY.replace(b'\n', b'\r\n'))
    rel = 'CMakeLists.txt'
    open(os.path.join(tree, rel), 'wb').write(BODY.replace(b'set(X 1)', b'set(X 0)').replace(b'\n', b'\r\n'))
    why = gs.cmake_state(tree, main, [])
    res['C a changed define in CMakeLists.txt is caught'] = [] if any(w.startswith(rel + ' ') for w in why) else ['no reason names %s: %s' % (rel, why)]
    open(os.path.join(tree, rel), 'wb').write(BODY.replace(b'\n', b'\r\n'))
    rel = 'VERSION'
    os.remove(os.path.join(tree, rel))
    why = gs.cmake_state(tree, main, [])
    res['D a real input missing from the tree is caught'] = [] if any(w.startswith(rel + ' ') for w in why) else ['no reason names %s: %s' % (rel, why)]
    return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--mutant', action='store_true', help='the old byte compare: row A must fail')
    a = ap.parse_args()
    if a.mutant:
        gs._content = gs._read
    scratch = tempfile.mkdtemp(prefix='cmake_state_selftest_')
    try:
        res = rows(scratch)
    finally:
        shutil.rmtree(scratch, ignore_errors=True)
    for name, p in res.items():
        print('%s  %s%s' % ('ok  ' if not p else 'FAIL', name, (': ' + '; '.join(p)) if p else ''))
    if a.mutant:
        caught = bool(res['A CRLF-only difference gives no reason'])
        others = [n for n, p in res.items() if p and not n.startswith('A ')]
        print('MUTANT %s: the old byte compare %s on row A%s' % ('CAUGHT' if caught and not others else 'NOT CAUGHT', 'fails' if caught else 'passes',
                                                                   ('; other rows failed: %s' % ', '.join(others)) if others else ''))
        return 0 if caught and not others else 1
    bad = [n for n, p in res.items() if p]
    print('%s: %d of %d rows as expected' % ('PASS' if not bad else 'FAIL', len(res) - len(bad), len(res)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
