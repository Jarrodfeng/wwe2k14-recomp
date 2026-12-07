r"""S115 TREEOBJS proof: the rdr viewer built in this tree, then in a FRESH tree (a copy of this tree's src\, tools\ and CMakeLists.txt with no out\
folder, beside the landing worktrees in <main>\out\wt\), whose every unit must come from the object store (tools\compile\obj_store.py).

    py -I tools\compile\obj_store_tree_proof.py        (prove.py runs it as a build step; two viewer builds, no game, no run lock)

Each build's own summary line (tools\assets\viewer_ninja.ps1: "viewer: N of M unit(s) compiled ... in S s ...; K of them served from the object store")
is printed. PASS = the fresh tree rebuilt every unit (N = M) and every one was served (K = N); the first build only fills the store (or is served
too, when another tree built the same text before).
"""
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
RX = re.compile(r'viewer: (\d+) of (\d+) unit\(s\) compiled.*? in ([\d.,]+) s .*?; (\d+) of them served from the object store')


def main_checkout(root):
    """The checkout that holds thirdparty\\ (a worktree has none: the one three folders up, as build_viewer.ps1 finds it)."""
    if os.path.isfile(os.path.join(root, 'thirdparty', 'rexglue-sdk-src', 'thirdparty', 'stb', 'stb_image.h')):
        return root
    return os.path.normpath(os.path.join(root, '..', '..', '..'))


def build(tree):
    t0 = time.time()
    p = subprocess.run(['pwsh', '-NoProfile', '-File', os.path.join(tree, 'tools', 'assets', 'build_viewer.ps1'), '-Backend', 'rdr'],
                       capture_output=True, text=True, timeout=1700)
    out = p.stdout + p.stderr
    return p.returncode, RX.search(out), time.time() - t0, out


def main():
    rc, m, wall, out = build(ROOT)
    print('this tree (%s): exit %d, %.1f s wall: %s' % (ROOT, rc, wall, m.group(0) if m else '(no summary line)'))
    if rc or not m:
        print(out[-3000:])
        print('obj_store tree proof: FAIL (the first build)')
        return 1
    fresh = os.path.join(main_checkout(ROOT), 'out', 'wt', 'objproof_%d' % os.getpid())
    try:
        os.makedirs(fresh)
        for d in ('src', 'tools'):
            shutil.copytree(os.path.join(ROOT, d), os.path.join(fresh, d), ignore=shutil.ignore_patterns('__pycache__'))
        shutil.copy2(os.path.join(ROOT, 'CMakeLists.txt'), fresh)
        rc2, m2, wall2, out2 = build(fresh)
        print('fresh tree (%s): exit %d, %.1f s wall: %s' % (fresh, rc2, wall2, m2.group(0) if m2 else '(no summary line)'))
        ok = rc2 == 0 and m2 and int(m2.group(1)) == int(m2.group(2)) and int(m2.group(4)) == int(m2.group(1))
        if not ok:
            print(out2[-3000:])
        print('served %s of %s units in the fresh tree; its ninja step %s s against %s s in this tree'
              % (m2.group(4) if m2 else '?', m2.group(2) if m2 else '?', m2.group(3) if m2 else '?', m.group(3)))
    finally:
        shutil.rmtree(fresh, ignore_errors=True)
    print('obj_store tree proof: %s' % ('PASS' if ok else 'FAIL'))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
