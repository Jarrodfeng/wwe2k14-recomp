#!/usr/bin/env python3
r"""pp_same: is the game build's PREPROCESSED text the same on a base commit and on this tree? (S115 STREAMDEL, docs\research\s115\STREAMDEL.md)

  py -I tools\compile\pp_same.py --base REF [--root DIR] [--units src/a.cpp,src/b.cpp | --units @FILE] [--targets wwe2k14,wwe2k14_launcher] [--diff N]

For every unit of OURS (a source under src\ of one of --targets, default the game exe and the launcher) that the game build compiles, `clang -E -P` with
that build's OWN flags runs on both trees and the outputs are compared:
  * the flags: tools\compile\syntax_cfg.py's configure-only run of EACH tree (the base through syntax_cfg.RevTree, so a CMake change is seen; the build
    is syntax_cfg's `off` build, the one game build). Never the play folder out\build.
  * the base tree: `git archive REF src third_party` into <root>\out\pp_same\<sha12>\tree (once per sha); the branch tree is --root (default: this tree).
    The include roots are pointed at each tree by game_syntax.tree_args (its own root and src first, the main checkout's root as the fallback).
  * force-includes stay (`-include src\pch_units.h` read from the tree), and a unit built with the precompiled header (main.cpp: cmake_pch.hxx)
    gets src\pch_main.h as TEXT (`-include`), the rule game_syntax.with_pch uses.
  * the text is normalised: each tree's root and the main checkout's root become <ROOT> / <MAIN> (a __FILE__ names the tree), and whitespace-only lines
    are dropped (a directive line the resolver deleted leaves a blank line fewer; blank lines carry no meaning).
  * __LINE__ is pinned to 0 on BOTH sides (-D__LINE__=0): a deleted directive line moves every later line number, and a line number reaches only the
    log macros' source location (REXLOG_* -> spdlog::source_loc) and asserts. Everything else the preprocessor makes must be identical.
  * the unit SETS are compared too: a unit only one side compiles is a difference.
Exit 0 = every unit identical; 1 = a difference (the first --diff N lines of each differing unit's unified diff are printed); 2 = could not run, or the
comparison would cover nothing it was asked to (a --units name neither side compiles, no unit of the targets at all).
Last line: `pp_same: N units identical, M differ, K only in base, J only in branch (base SHA12, T s)`.
Selftest: tools\compile\pp_same_selftest.py (a flipped stream-free-side line FAILS; a dead branch / comment edit PASSES).
"""
import argparse
import difflib
import hashlib
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
import time
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import proc as _proc  # noqa: E402
import syntax_cfg as _cfg  # noqa: E402
import game_syntax as _gs  # noqa: E402
sys.path.append(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'admit'))
import admit_py as _admit  # noqa: E402

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
T_PP = 600
BUILD = 'off'
DEFAULT_TARGETS = ('wwe2k14', 'wwe2k14_launcher')


def git(root, *args, text=True):
    r = subprocess.run(['git', '-C', root] + list(args), capture_output=True, text=text)
    return r.returncode, r.stdout


def units_of(lines, main_dir, targets):
    """{rel src path: command line} of the -c lines whose object is in CMakeFiles/<target>.dir/ and whose source is under main's src/."""
    m_src = main_dir.replace('\\', '/').rstrip('/').lower() + '/src/'
    out = {}
    for ln in lines:
        m = re.search(r' -c (\S+)\s*$', ln)
        t = re.search(r' -o CMakeFiles[\\/]([^\\/ ]+)\.dir[\\/]', ln)
        if not m or not t or t.group(1) not in targets:
            continue
        p = m.group(1).replace('\\', '/')
        if not p.lower().startswith(m_src):
            continue
        out['src/' + p[len(m_src):]] = ln
    return out


def unit_args(line, tree, main_dir, unit):
    """The clang flags of one compile line for -E, pointed at `tree`: object / dep / pch parts dropped, force-includes of main's src re-pointed at the tree."""
    toks = line.replace('\\"', '"').split()[1:]
    m = main_dir.replace('\\', '/').rstrip('/')
    tw = os.path.abspath(tree).replace('\\', '/')
    out, i, pch = [], 0, False
    while i < len(toks):
        t = toks[i]
        if t in ('-MT', '-MF', '-o'):
            i += 2
            continue
        if t == '-c':
            i += 2
            continue
        if t in ('-MD', '-MMD', '-Winvalid-pch'):
            i += 1
            continue
        if t == '-Xclang' and i + 1 < len(toks) and toks[i + 1] in ('-include-pch', '-include'):
            pch = True
            i += 4
            continue
        if t == '-include' and i + 1 < len(toks):
            f = toks[i + 1].replace('\\', '/')
            if f.lower().startswith(m.lower() + '/src/'):
                f = tw + f[len(m):]
            out += ['-include', f]
            i += 2
            continue
        out.append(t)
        i += 1
    out = _gs.tree_args(tree, m, out)
    if pch:
        out += ['-include', tw + '/src/pch_main.h']   # game_syntax.with_pch's rule: the PCH's header as text
    return out


def normalise(text, roots):
    for path, ph in roots:
        for v in sorted({path, path.replace('/', '\\'), path.replace('\\', '/'), path.replace('/', '\\').replace('\\', '\\\\')}, key=len, reverse=True):
            text = re.sub(re.escape(v), ph, text, flags=re.I)
    return '\n'.join(ln.rstrip() for ln in text.splitlines() if ln.strip()) + '\n'


def preprocess(args, src_path, roots):
    r = _proc.run([CLANG] + args + ['-E', '-P', '-w', '-D__LINE__=0', '-o', '-', src_path], timeout=T_PP)
    if r.returncode:
        return None, (r.stderr or '')[-1500:]
    return normalise(r.stdout or '', roots), ''


def export_base(root, sha, dest):
    """git archive SHA src third_party -> dest (once: a .done marker)."""
    done = os.path.join(dest, '.done')
    if os.path.isfile(done):
        return dest
    if os.path.isdir(dest):
        shutil.rmtree(dest)
    os.makedirs(dest)
    paths = [p for p in ('src', 'third_party') if git(root, 'cat-file', '-e', '%s:%s' % (sha, p))[0] == 0]
    r = subprocess.run(['git', '-C', root, 'archive', '--format=tar', sha] + paths, capture_output=True)
    if r.returncode:
        raise RuntimeError('git archive %s failed: %s' % (sha, r.stderr[:300]))
    with tarfile.open(fileobj=io.BytesIO(r.stdout)) as tf:
        tf.extractall(dest, filter='data')
    open(done, 'w').write(sha)
    return dest


def coverage_problem(bu, nu, only):
    """Why this comparison would cover nothing it was asked to (a message), or None. S115 STREAMDEL review: `--units` with a name neither side compiles
    used to drop it silently, and a line set holding no unit of the targets compared 0 units: both printed `0 differ` and exited 0."""
    if only:
        missing = sorted(set(only) - set(bu) - set(nu))
        if missing:
            return '--units names %d unit(s) neither build compiles: %s' % (len(missing), ', '.join(missing[:8]))
    if not (set(bu) | set(nu)):
        return 'no unit of the targets on either side (the compile lines name none under the main checkout\'s src/)'
    return None


def compare(base_tree, base_lines, br_tree, br_lines, main_dir, targets, only=None, diff_n=40, say=print):
    """(identical, differ, only_base, only_branch, problems). Each side's units from its own lines; `only` limits the set."""
    main = main_dir.replace('\\', '/').rstrip('/')
    bu, nu = units_of(base_lines, main_dir, targets), units_of(br_lines, main_dir, targets)
    if only:
        bu = {k: v for k, v in bu.items() if k in only}
        nu = {k: v for k, v in nu.items() if k in only}
    only_b, only_n = sorted(set(bu) - set(nu)), sorted(set(nu) - set(bu))
    common = sorted(set(bu) & set(nu))
    jobs = []
    for u in common:
        for side, tree, line in (('base', base_tree, bu[u]), ('branch', br_tree, nu[u])):
            tw = os.path.abspath(tree).replace('\\', '/')
            jobs.append((u, side, unit_args(line, tree, main_dir, u), os.path.join(tree, u), ((tw, '<ROOT>'), (main, '<MAIN>'))))
    with _admit.hold('syntax.worker', 6) as nw, ThreadPoolExecutor(max_workers=max(1, nw)) as ex:
        res = list(ex.map(lambda j: (j[0], j[1]) + preprocess(j[2], j[3], j[4]), jobs))
    got = {(u, s): (t, e) for u, s, t, e in res}
    same, differ, problems = 0, [], []
    for u in common:
        (bt, be), (nt, ne) = got[(u, 'base')], got[(u, 'branch')]
        if bt is None or nt is None:
            problems.append('%s: clang -E failed on the %s side:\n%s' % (u, 'base' if bt is None else 'branch', be or ne))
            continue
        if hashlib.sha256(bt.encode()).digest() == hashlib.sha256(nt.encode()).digest():
            same += 1
            continue
        differ.append(u)
        d = list(difflib.unified_diff(bt.splitlines(), nt.splitlines(), 'base/' + u, 'branch/' + u, n=1, lineterm=''))
        say('DIFF %s (%d diff lines)' % (u, len(d)))
        for ln in d[:diff_n]:
            say('    ' + ln[:300])
    for u in only_b:
        say('ONLY-IN-BASE %s' % u)
    for u in only_n:
        say('ONLY-IN-BRANCH %s' % u)
    for p in problems:
        say('ERROR ' + p)
    return same, differ, only_b, only_n, problems


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--base', required=True)
    ap.add_argument('--root', default='.')
    ap.add_argument('--units', default='', help='a,b,c or @FILE (one per line): compare only these')
    ap.add_argument('--targets', default=','.join(DEFAULT_TARGETS))
    ap.add_argument('--diff', type=int, default=40, help='diff lines shown per differing unit')
    a = ap.parse_args(argv)
    t0 = time.time()
    root = os.path.abspath(a.root)
    main_dir = _gs.main_checkout(root)
    if not main_dir or not os.path.isfile(CLANG):
        print('pp_same: cannot run (no main checkout or no clang)')
        return 2
    rc, sha = git(root, 'rev-parse', '--verify', a.base + '^{commit}')
    if rc:
        print('pp_same: cannot resolve the base %r' % a.base)
        return 2
    sha = sha.strip()
    only = None
    if a.units:
        spec = open(a.units[1:], encoding='utf-8').read().split() if a.units.startswith('@') else a.units.split(',')
        only = {s.strip().replace('\\', '/') for s in spec if s.strip()}
    targets = tuple(t.strip() for t in a.targets.split(',') if t.strip())
    try:
        br_lines = _cfg.commands(root, main_dir, BUILD)
        base_lines = _cfg.commands(_cfg.RevTree(root, sha), main_dir, BUILD)
        base_tree = export_base(root, sha, os.path.join(root, 'out', 'pp_same', sha[:12], 'tree'))
    except (_cfg.Unavailable, _cfg.ConfigureFailed, RuntimeError) as e:
        print('pp_same: cannot run: %s' % e)
        return 2
    why = coverage_problem(units_of(base_lines, main_dir, targets), units_of(br_lines, main_dir, targets), only)
    if why:
        print('pp_same: cannot run: %s' % why)
        return 2
    same, differ, ob, on, probs = compare(base_tree, base_lines, root, br_lines, main_dir, targets, only, a.diff)
    print('pp_same: %d units identical, %d differ, %d only in base, %d only in branch%s (base %s, %.0f s)' % (
        same, len(differ), len(ob), len(on), (', %d could not be preprocessed' % len(probs)) if probs else '', sha[:12], time.time() - t0))
    if probs:
        return 2
    return 0 if not (differ or ob or on) else 1


if __name__ == '__main__':
    sys.exit(main())
