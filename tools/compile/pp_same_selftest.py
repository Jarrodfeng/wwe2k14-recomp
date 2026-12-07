#!/usr/bin/env python3
r"""Selftest of tools\compile\pp_same.py (S115 STREAMDEL). Real flags (syntax_cfg's configure of this tree), real clang, one small unit, three twins of
HEAD's tree exported by pp_same.export_base into this tree's out\pp_same\selftest\:

  same      the tree unchanged                                                   -> identical (PASS)
  dead      the unit gains an `#if 0` block, a comment and blank lines             -> identical (PASS: none of it reaches the compiler)
  flip      one REXCVAR_DEFINE_BOOL line the preprocessed unit holds (a line the build compiles) has its default flipped true <-> false -> DIFFERS (FAIL)
  extra     the branch side gains a unit the base does not compile                -> only-in-branch (FAIL)

  py -I tools\compile\pp_same_selftest.py
"""
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pp_same as P  # noqa: E402
import syntax_cfg as _cfg  # noqa: E402

UNIT = 'src/start_settings.cpp'


def main():
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    main_dir = P._gs.main_checkout(root)
    rc, sha = P.git(root, 'rev-parse', 'HEAD')
    sha = sha.strip()
    lines = _cfg.commands(root, main_dir, P.BUILD)
    base_lines = _cfg.commands(_cfg.RevTree(root, sha), main_dir, P.BUILD)
    work = os.path.join(root, 'out', 'pp_same', 'selftest')
    base = P.export_base(root, sha, os.path.join(work, 'base'))
    fails = 0
    quiet = []

    def twin(name, edit):
        d = os.path.join(work, name)
        if os.path.isdir(d):
            shutil.rmtree(d)
        shutil.copytree(base, d)
        p = os.path.join(d, UNIT)
        txt = open(p, encoding='utf-8', newline='').read()
        open(p, 'w', encoding='utf-8', newline='').write(edit(txt))
        return d

    def run(name, tree, want_same, br_lines=None):
        nonlocal fails
        quiet.clear()
        same, differ, ob, on, probs = P.compare(base, base_lines, tree, br_lines or lines, main_dir, P.DEFAULT_TARGETS, {UNIT, 'src/pp_same_extra.cpp'}, 6, quiet.append)
        is_same = not (differ or ob or on) and not probs and same == 1
        ok = is_same == want_same and not probs
        print('%s %s: %s (identical %d, differ %d, only-in-branch %d)%s' % ('ok  ' if ok else 'FAIL', name, 'identical' if is_same else 'differs', same, len(differ), len(on),
                                                                          '' if ok else '\n    ' + '\n    '.join(quiet[:12])))
        fails += not ok

    run('same: the tree unchanged', twin('same', lambda t: t), True)
    run('dead: an #if 0 block, a comment and blank lines', twin('dead', lambda t: t + '\n\n#if 0\nint pp_same_dead_line = 1;\n#endif\n// a comment\n\n'), True)
    # flip: the first REXCVAR_DEFINE_BOOL line whose name the preprocessed unit holds (so the line is on the compiled side)
    tw = os.path.abspath(base).replace('\\', '/')
    pre, err = P.preprocess(P.unit_args(P.units_of(base_lines, main_dir, P.DEFAULT_TARGETS)[UNIT], base, main_dir, UNIT), os.path.join(base, UNIT), ((tw, '<ROOT>'),))
    if pre is None:
        print('FAIL flip: the base unit did not preprocess: %s' % err[:300])
        return 1
    txt = open(os.path.join(base, UNIT), encoding='utf-8').read()
    target = None
    for m in re.finditer(r'REXCVAR_DEFINE_BOOL\((\w+),\s*(true|false)\b', txt):
        if re.search(r'\b%s\b' % m.group(1), pre):
            target = m
            break
    if not target:
        print('FAIL flip: no compiled REXCVAR_DEFINE_BOOL line in %s' % UNIT)
        return 1
    flipped = 'false' if target.group(2) == 'true' else 'true'
    run('flip: %s default %s -> %s' % (target.group(1), target.group(2), flipped),
        twin('flip', lambda t: t[:target.start(2)] + flipped + t[target.end(2):]), False)
    extra = [ln for ln in lines if re.search(r' -c \S+/src/start_settings\.cpp\s*$', ln)]
    extra = [extra[0].replace('start_settings.cpp', 'pp_same_extra.cpp')] if extra else []
    run('extra: a unit only the branch compiles', twin('extra', lambda t: t), False, lines + extra)
    # S115 STREAMDEL review: a comparison that covers nothing must never read as "identical" (a --units name no build compiles, a line set with no unit of the targets)
    for name, only, bl, nl in (('a --units name neither build compiles', {UNIT, 'src/pp_same_no_such_unit.cpp'}, base_lines, lines),
                               ('no unit of the targets on either side', None, [], []),
                               ('the real set, no --units', None, base_lines, lines)):
        why = P.coverage_problem(P.units_of(bl, main_dir, P.DEFAULT_TARGETS), P.units_of(nl, main_dir, P.DEFAULT_TARGETS), only)
        want = name != 'the real set, no --units'
        ok = bool(why) == want
        print('%s coverage: %s -> %s' % ('ok  ' if ok else 'FAIL', name, why or 'accepted'))
        fails += not ok
    shutil.rmtree(work, ignore_errors=True)
    print('pp_same_selftest: %s (%d failed)' % ('PASS' if not fails else 'FAIL', fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
