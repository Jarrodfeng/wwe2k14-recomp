r"""S115 PROVETOOLS: the routes a diff touches, for tools\bench\route_lint.py's default mode (`--changed [BASE]`; `--all` = every route).

route_lint over all ~336 routes took up to 147 s in S112 proofs to check the one route a lane changed. The changed set is:
  - every route file (.txt under tools\input_scripts) changed since the merge base of HEAD and BASE (default `main`): committed, staged,
    unstaged, and untracked (`git diff --name-only <merge-base>` + `git ls-files --others --exclude-standard`), that still exists;
  - every route that INCLUDES one of them, transitively (`include FILE` is resolved as the game and tools\run\route_header.py
    `_resolve_include` do: beside the script, then nav\, then tools\input_scripts\, walking up); an include naming a file the diff deleted or
    renamed is matched by its name, whether it now resolves to nothing or falls through to another file of that name, so the route that still
    names it is linted (and route_lint reports what is wrong with it);
  - EVERY route when the diff touches the lint's own code (LINT_CODE: route_lint.py and the modules it reads routes with), which can change
    every route's verdict (S115 PROVETOOLS review).
A route the diff does not touch is not linted in this mode, by design: a change outside the routes and the lint (a cvar renamed in src\,
states.toml) is what `route_lint.py --all` is for; run_list.ps1 / scene.py still lint the one route they launch, whatever this mode picks.
Read-only; stdlib + route_header; 0 game runs."""
import os
import re
import subprocess
import sys
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'run'))
import route_header  # noqa: E402

INCLUDE = re.compile(r'^\s*include\s+(.+?)\s*$')
INPUT_DIR = ('tools', 'input_scripts')
# the lint's own code (repo-relative, / separators): a change to one can change every route's verdict, so the changed mode lints every route
LINT_CODE = ('tools/bench/route_lint.py', 'tools/bench/route_changed.py', 'tools/run/route_header.py', 'tools/bench/answer_box_lint.py',
             'tools/bench/save_facts.py', 'tools/bench/dlc_precondition.py')


def _git(root, *args):
    try:
        r = subprocess.run(['git', '-C', root] + list(args), capture_output=True, text=True, timeout=120, encoding='utf-8', errors='replace')
    except (OSError, subprocess.TimeoutExpired) as e:
        return 1, '', str(e)
    return r.returncode, r.stdout, r.stderr.strip()


def changed_files(root, base='main'):
    """(repo-relative paths with / separators changed since merge-base(HEAD, base), None) or (None, why)."""
    rc, mb, err = _git(root, 'merge-base', 'HEAD', base)
    if rc or not mb.strip():
        return None, 'no merge base of HEAD and %s (%s)' % (base, err or 'git said nothing')
    rc, diff, err = _git(root, 'diff', '--name-only', '--no-renames', mb.strip())
    if rc:
        return None, 'git diff failed: %s' % err
    rc, new, err = _git(root, 'ls-files', '--others', '--exclude-standard')
    if rc:
        return None, 'git ls-files failed: %s' % err
    return sorted({x.strip().replace('\\', '/') for x in (diff + '\n' + new).splitlines() if x.strip()}), None


def _key(p):
    return os.path.normcase(os.path.abspath(str(p)))


def _stem(name):
    n = os.path.basename(name.strip().replace('\\', '/')).lower()
    return n[:-4] if n.endswith('.txt') else n


def includes_of(path, input_root):
    """[(the name as written, resolved key or None)] of the file's `include` lines"""
    out = []
    try:
        lines = open(path, encoding='utf-8', errors='replace').read().splitlines()
    except OSError:
        return out
    for ln in lines:
        m = INCLUDE.match(ln)
        if m:
            t = route_header._resolve_include(m.group(1), Path(path).parent, Path(input_root))
            out.append((m.group(1), _key(t) if t else None))
    return out


def select(root, changed, all_routes):
    """the routes (in all_routes order) that changed, or include a changed file, transitively"""
    input_root = os.path.join(root, *INPUT_DIR)
    prefix = '/'.join(INPUT_DIR) + '/'
    hit, gone = set(), set()
    for rel in changed:
        if rel.startswith(prefix) and rel.lower().endswith('.txt'):
            p = os.path.join(root, *rel.split('/'))
            (hit if os.path.isfile(p) else gone).add(_key(p) if os.path.isfile(p) else _stem(rel))
    keys = {_key(p): p for p in all_routes}
    deps = {k: includes_of(p, input_root) for k, p in keys.items()}
    sel = {k for k in hit if k in keys}
    grew = True
    while grew:
        grew = False
        for k, inc in deps.items():
            if k not in sel and any((t is not None and (t in sel or t in hit)) or _stem(n) in gone for n, t in inc):
                sel.add(k)
                grew = True
    return [p for p in all_routes if _key(p) in sel]


def changed_routes(root, base, all_routes):
    """(routes to lint, None), (every route, why: the lint's own code changed) or (None, why the diff could not be read)"""
    changed, why = changed_files(root, base)
    if changed is None:
        return None, why
    own = [x for x in changed if x in LINT_CODE]
    if own:
        return list(all_routes), 'the lint\'s own code changed (%s): every route' % ', '.join(own)
    return select(root, changed, all_routes), None
