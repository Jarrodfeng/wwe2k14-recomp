r"""S111 STRUCTCUT: the `tip` row of check.py: does this branch's HEAD still merge with the main checkout's current HEAD? `git merge-tree --write-tree --name-only
HEAD MAINHEAD` (no working tree touched, a few seconds): a conflict is a FAIL naming each conflicted path. The main checkout is found as game_syntax's default base finds
it (git --git-common-dir); in the main checkout itself the row is a SKIP. Only the COMMITTED HEAD is merged (commit before the check).

  py -I tools\handback\check_tip.py [--root DIR]     prints the verdict
  py -I tools\handback\check_tip.py --selftest        planted twins in a temp repo: a conflicting edit FAILs, a clean branch PASSes, the main checkout SKIPs

judge() returns (verdict, reason, details); check.py wraps it in a Result. 0 game runs."""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

ADVICE = "merge the main checkout's HEAD into your branch and resolve before the hand-back"


def _git(root, *args, timeout=120):
    r = subprocess.run(['git', '-C', root] + list(args), capture_output=True, timeout=timeout)
    return r.returncode, r.stdout.decode('utf-8', 'replace'), r.stderr.decode('utf-8', 'replace')


def main_checkout(root):
    """The main checkout's top level (the parent of the common git dir), or None when git cannot say."""
    rc, out, _e = _git(root, 'rev-parse', '--git-common-dir')
    if rc:
        return None
    common = os.path.normpath(os.path.join(root, out.strip()))
    return os.path.dirname(common)


def judge(root):
    """(verdict, reason, details): PASS / FAIL / SKIP / BLOCKED."""
    root = os.path.normpath(os.path.abspath(root))
    main = main_checkout(root)
    if not main:
        return 'BLOCKED', 'git could not name the main checkout', []
    rc, top, _e = _git(root, 'rev-parse', '--show-toplevel')
    if rc == 0 and os.path.normcase(os.path.normpath(top.strip())) == os.path.normcase(os.path.normpath(main)):
        return 'SKIP', 'this is the main checkout: nothing to merge into', []
    rc, mh, err = _git(main, 'rev-parse', '--verify', 'HEAD^{commit}')
    if rc:
        return 'BLOCKED', "the main checkout's HEAD could not be read: %s" % err.strip()[:200], []
    mh = mh.strip()
    rc, out, err = _git(root, 'merge-tree', '--write-tree', '--name-only', 'HEAD', mh)
    if rc == 0:
        return 'PASS', "HEAD merges cleanly with the main checkout's HEAD %s" % mh[:9], []
    if rc == 1:
        lines = out.splitlines()
        paths = []
        for ln in lines[1:]:   # line 0 = the (conflicted) tree; then the conflicted paths; a blank line; the messages
            if not ln.strip():
                break
            paths.append(ln.strip())
        paths = sorted(set(paths))
        shown = ', '.join(paths[:6]) + (' ...' if len(paths) > 6 else '')
        return 'FAIL', '%d conflicted path(s) against the main checkout\'s HEAD %s: %s: %s' % (len(paths), mh[:9], shown, ADVICE), \
            ['conflict: %s' % p for p in paths] + [ADVICE]
    return 'BLOCKED', 'git merge-tree failed (exit %d): %s' % (rc, (err or out).strip()[:200]), []


# ----------------------------------------------------------------------------------------------------------------------------- selftest

def _run(cwd, *args):
    r = subprocess.run(['git', '-C', cwd, '-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'core.autocrlf=false'] + list(args), capture_output=True)
    if r.returncode:
        raise RuntimeError('git %s: %s' % (' '.join(args), r.stderr.decode('utf-8', 'replace')))


def _write(path, text):
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)


def selftest():
    fails = []

    def check(ok, what):
        print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
        if not ok:
            fails.append(what)

    tmp = tempfile.mkdtemp(prefix='tip_selftest_')
    try:
        main = os.path.join(tmp, 'main')
        os.makedirs(main)
        _run(main, 'init', '-q', '-b', 'trunk')
        _write(os.path.join(main, 'a.txt'), 'one\ntwo\nthree\n')
        _write(os.path.join(main, 'b.txt'), 'x\n')
        _run(main, 'add', '.')
        _run(main, 'commit', '-q', '-m', 'base')
        for name, edit_branch in (('conflict', 'BRANCH\ntwo\nthree\n'), ('clean', None)):
            wt = os.path.join(tmp, 'wt_' + name)
            _run(main, 'worktree', 'add', '-q', '-b', 'br_' + name, wt)
            if edit_branch is not None:
                _write(os.path.join(wt, 'a.txt'), edit_branch)
            else:
                _write(os.path.join(wt, 'c.txt'), 'new file\n')
            _run(wt, 'add', '.')
            _run(wt, 'commit', '-q', '-m', 'branch work')
        _write(os.path.join(main, 'a.txt'), 'MAIN\ntwo\nthree\n')   # main moves on: touches the same first line
        _run(main, 'commit', '-q', '-am', 'main moves')
        v, why, det = judge(os.path.join(tmp, 'wt_conflict'))
        check(v == 'FAIL' and 'a.txt' in why and ADVICE in why and 'b.txt' not in why, 'planted conflicting edit: FAIL naming a.txt and the advice (%s: %s)' % (v, why[:120]))
        v, why, det = judge(os.path.join(tmp, 'wt_clean'))
        check(v == 'PASS', 'planted clean branch (main moved, no overlap): PASS (%s: %s)' % (v, why[:120]))
        v, why, det = judge(main)
        check(v == 'SKIP', 'the main checkout itself: SKIP (%s)' % v)
    finally:
        def _onerr(fn, p, _e):
            os.chmod(p, 0o700)
            fn(p)
        shutil.rmtree(tmp, onerror=_onerr)
    print('tip selftest: %s' % ('FAIL (%d)' % len(fails) if fails else 'ok'))
    return 1 if fails else 0


def main_():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default='.')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args()
    if a.selftest:
        return selftest()
    v, why, det = judge(a.root)
    print('%s %s' % (v, why))
    return 1 if v == 'FAIL' else (2 if v == 'BLOCKED' else 0)


if __name__ == '__main__':
    sys.exit(main_())
