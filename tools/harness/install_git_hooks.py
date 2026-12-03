r"""Install our git hooks (tools\harness\git_hooks\*) into the main checkout's .git\hooks (S112, 2026-12-03).

    py -I tools\harness\install_git_hooks.py [--check]

post-merge: rebuild the stale q stores in the background after a merge (qrefresh --start). --check: exit 1 when an installed hook differs
from the committed one (the session-start script can call it). Hooks live in .git\hooks, which git never commits: this script is the source.
"""
import filecmp
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, 'git_hooks')


def hooks_dir():
    r = subprocess.run(['git', 'rev-parse', '--git-common-dir'], cwd=HERE, capture_output=True, text=True)
    common = r.stdout.strip()
    if not os.path.isabs(common):
        common = os.path.join(HERE, common)
    return os.path.join(os.path.abspath(common), 'hooks')


def main(argv):
    dst = hooks_dir()
    bad = []
    for name in sorted(os.listdir(SRC)):
        s, d = os.path.join(SRC, name), os.path.join(dst, name)
        if '--check' in argv:
            if not (os.path.exists(d) and filecmp.cmp(s, d, shallow=False)):
                bad.append(name)
            continue
        os.makedirs(dst, exist_ok=True)
        shutil.copyfile(s, d)
        print('installed %s -> %s' % (name, d))
    if '--check' in argv:
        print('git hooks: %s' % ('ok' if not bad else 'missing or different: ' + ', '.join(bad)))
        return 1 if bad else 0
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
