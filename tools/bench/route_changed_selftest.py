#!/usr/bin/env python3
r"""S115 PROVETOOLS: selftest of route_lint's changed mode (tools\bench\route_changed.py + route_lint.main) in a scratch git repository
made in a temp folder (NOT this repository).

    py -I tools\bench\route_changed_selftest.py

Fixture routes (each bad one sets a --wwe2k14_ flag no code defines = a route_lint ERROR): a_changed_bad (changed), b_untouched_bad
(untouched), c_user_bad (untouched, includes nav\snippet, which changed), e_good. Checks:
  - `--changed main` and the default (no argument) lint a and c (the planted bad changed route FAILS, exit 1) and NOT b;
  - `--all` lints b too;
  - an untracked new bad route is linted; a route including a DELETED snippet is linted (matched by the include's name);
  - nothing changed: `NOTHING CHECKED ...` and exit 0 (prove.py reads it as NONE, not a pass); an unknown BASE: exit 2, said so;
  - (review) a route whose include falls through to another file of the same name once its own is deleted is linted; a change to the
    lint's own code (tools\bench\route_lint.py here) lints every route and names the file.
Last line `route_changed_selftest: OK|FAIL (n checks)`. 0 game runs."""
import contextlib
import io
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
RES = []
ROUTES = {
    'a_changed_bad.txt': '# harness: flags --wwe2k14_no_such_switch_a=1\nwait_frames 1\n',
    'b_untouched_bad.txt': '# harness: flags --wwe2k14_no_such_switch_b=1\nwait_frames 1\n',
    'c_user_bad.txt': '# harness: flags --wwe2k14_no_such_switch_c=1\ninclude snippet\nwait_frames 1\n',
    'e_good.txt': 'wait_frames 1\n',
    'nav/snippet.txt': 'wait_frames 2\n',
    # S115 PROVETOOLS review: g includes `shadow`, found beside it in scenes\; when that one is deleted the include falls through to nav\shadow
    'scenes/g_shadow_bad.txt': '# harness: flags --wwe2k14_no_such_switch_g=1\ninclude shadow\nwait_frames 1\n',
    'scenes/shadow.txt': 'wait_frames 5\n',
    'nav/shadow.txt': 'wait_frames 6\n',
}


def check(name, ok, detail=''):
    RES.append((name, bool(ok), detail))


def git(root, *args):
    return subprocess.run(['git', '-C', root, '-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'commit.gpgsign=false'] + list(args),
                          capture_output=True, text=True, timeout=60)


def write(root, rel, text, mode='w'):
    p = os.path.join(root, 'tools', 'input_scripts', *rel.split('/'))
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, mode, encoding='utf-8', newline='\n') as f:
        f.write(text)


def lint(RL, root, argv):
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf):
            rc = RL.main(argv, root=root)
    except Exception as e:   # the old route_lint.main takes no arguments: a check that fails, not a crash of the selftest
        return None, '%s: %s\n%s' % (type(e).__name__, e, buf.getvalue())
    return rc, buf.getvalue()


def main():
    import route_lint as RL
    tmp = tempfile.mkdtemp(prefix='route_changed_t_')
    try:
        root = os.path.join(tmp, 'repo')
        os.makedirs(root)
        git(root, 'init', '-q', '-b', 'main')
        for rel, text in ROUTES.items():
            write(root, rel, text)
        git(root, 'add', '.')
        git(root, 'commit', '-q', '-m', 'fixture')
        git(root, 'checkout', '-q', '-b', 'lane')
        write(root, 'a_changed_bad.txt', 'wait_frames 3\n', 'a')
        write(root, 'nav/snippet.txt', 'wait_frames 4\n', 'a')
        for argv, label in ((['--changed', 'main'], '--changed main'), ([], 'the default (no argument)')):
            rc, out = lint(RL, root, argv)
            check('%s: the changed bad route FAILS (exit 1)' % label, rc == 1 and 'no_such_switch_a' in out, out)
            check('%s: the route including a changed snippet is linted' % label, 'no_such_switch_c' in out, out)
            check('%s: the untouched bad route is NOT linted' % label, 'no_such_switch_b' not in out, out)
            check('%s: says which routes it lints' % label, 'a_changed_bad' in out and 'c_user_bad' in out and '--all' in out, out)
        rc, out = lint(RL, root, ['--all'])
        check('--all: the untouched bad route IS linted', rc == 1 and 'no_such_switch_b' in out and 'no_such_switch_a' in out, out)
        write(root, 'f_new_bad.txt', '# harness: flags --wwe2k14_no_such_switch_f=1\nwait_frames 1\n')
        rc, out = lint(RL, root, [])
        check('an untracked new bad route is linted', rc == 1 and 'no_such_switch_f' in out, out)
        git(root, 'add', '.')
        git(root, 'commit', '-q', '-m', 'lane work')
        git(root, 'checkout', '-q', 'main')
        rc, out = lint(RL, root, [])
        check('nothing changed: NOTHING CHECKED, exit 0', rc == 0 and out.lstrip().startswith('NOTHING CHECKED'), out)
        git(root, 'checkout', '-q', 'lane')
        rc, out = lint(RL, root, ['--changed', 'lane'])
        check('the lane against itself: NOTHING CHECKED (committed work is compared with the merge base)', rc == 0 and 'NOTHING CHECKED' in out, out)
        os.remove(os.path.join(root, 'tools', 'input_scripts', 'nav', 'snippet.txt'))
        rc, out = lint(RL, root, ['--changed', 'lane'])
        check('a route including a deleted snippet is linted (by its include name)', rc == 1 and 'no_such_switch_c' in out and 'no_such_switch_b' not in out, out)
        os.remove(os.path.join(root, 'tools', 'input_scripts', 'scenes', 'shadow.txt'))
        rc, out = lint(RL, root, ['--changed', 'lane'])
        check('a route whose include falls through to another file of that name once its own is deleted is linted', rc == 1 and 'no_such_switch_g' in out, out)
        git(root, 'checkout', '-q', '--', '.')
        os.makedirs(os.path.join(root, 'tools', 'bench'), exist_ok=True)
        with open(os.path.join(root, 'tools', 'bench', 'route_lint.py'), 'w', encoding='utf-8') as f:
            f.write('# a change to the lint itself\n')
        rc, out = lint(RL, root, ['--changed', 'lane'])
        check('the lint\'s own code changed: every route is linted, and it says why', rc == 1 and 'no_such_switch_b' in out and 'no_such_switch_g' in out
              and 'route_lint.py' in out, out)
        os.remove(os.path.join(root, 'tools', 'bench', 'route_lint.py'))
        rc, out = lint(RL, root, ['--changed', 'no_such_branch'])
        check('an unknown BASE: exit 2, said so', rc == 2 and 'no_such_branch' in out, out)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    bad = [r for r in RES if not r[1]]
    for name, ok, detail in bad:
        print('FAIL  %s\n      %s' % (name, detail.strip().replace('\n', '\n      ')[:900]))
    print('route_changed_selftest: %s (%d checks, %d failed)' % ('OK' if not bad else 'FAIL', len(RES), len(bad)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
