r"""S115 FASTTESTS-B: does the diff need tools\harness\alone_selftest.ps1's -Full arm? (the way tools\bench\route_changed.py picks routes)

    py -I tools\harness\alone_changed.py [--root DIR] [--base REF]   prints `full: <why>` or `quick: <why>`; exit 0 (2 = bad arguments)
    py -I tools\harness\alone_changed.py --selftest

alone_selftest.ps1 runs this when it is given neither -Full, -Quick nor -Only. The files changed since merge-base(HEAD, BASE) (default `main`):
committed, staged, unstaged and untracked (route_changed.changed_files). The answer is `full` when one of them is ALONE_CODE: the code the live
steps (1-15) exist for (tools\runlock.ps1, tools\harness\runlock_alone.ps1, runlock.py's alone path, the wrappers' pause wait in admit_py.py /
Admit.ps1, and their config tools\admit\admit.json, which the live steps read for real) or the test itself. runlock.py is matched as a whole file (a change elsewhere in it also picks -Full: the safe side). When the diff
cannot be read, the answer is `full` too (fails closed: the long form, never a silent quick one). Read-only; 0 game runs.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
ALONE_CODE = ('tools/runlock.ps1', 'tools/harness/runlock_alone.ps1', 'tools/harness/runlock.py', 'tools/admit/admit_py.py', 'tools/admit/Admit.ps1',
              'tools/harness/alone_selftest.ps1', 'tools/harness/runlock_alone_unit.py', 'tools/harness/alone_changed.py',
              'tools/admit/admit.json')   # (S115 review: the wrappers' config, read for real by the live steps 5-7: alone_selftest clears WWE_ADMIT_CONFIG)


def choose(files):
    """files: repo-relative paths (any separator / case) or None (the diff could not be read) -> ('full' | 'quick', why)"""
    if files is None:
        return 'full', 'the diff could not be read'
    want = {p.lower() for p in ALONE_CODE}
    hit = sorted(f for f in files if f.replace('\\', '/').lower() in want)
    if hit:
        return 'full', 'the diff touches ' + ', '.join(hit)
    return 'quick', '%d changed file(s), none of them the alone code (%s)' % (len(files), ', '.join(os.path.basename(p) for p in ALONE_CODE[:5]))


def changed(root, base):
    sys.path.insert(0, os.path.join(root, 'tools', 'bench'))
    import route_changed
    files, why = route_changed.changed_files(root, base)
    return files, why


def selftest():
    cases = [
        (['tools/runlock.ps1'], 'full'),
        (['tools\\harness\\runlock_alone.ps1'], 'full'),            # a backslash path
        (['TOOLS/admit/admit_py.py', 'docs/x.md'], 'full'),          # case
        (['tools/admit/Admit.ps1'], 'full'),
        (['tools/admit/admit.json'], 'full'),                         # the wrappers' config: the live steps 5-7 read the real one (WWE_ADMIT_CONFIG cleared)
        (['tools/harness/runlock.py'], 'full'),
        (['tools/harness/alone_selftest.ps1'], 'full'),              # the test itself
        (None, 'full'),                                              # the diff cannot be read: fails closed
        (['tools/harness/runlock_alone.ps1.bak'], 'quick'),          # a name that only starts like one
        (['src/main.cpp', 'tools/bench/route_lint.py'], 'quick'),
        ([], 'quick'),
    ]
    bad = 0
    for files, want in cases:
        got, why = choose(files)
        ok = got == want
        bad += 0 if ok else 1
        print('%s  %r -> %s (%s)' % ('PASS' if ok else 'FAIL', files, got, why))
    print('alone_changed selftest: %s (%d cases)' % ('OK' if not bad else '%d FAIL' % bad, len(cases)))
    return 1 if bad else 0


def main(argv=None):
    ap = argparse.ArgumentParser(prog='alone_changed.py')
    ap.add_argument('--root', default=ROOT)
    ap.add_argument('--base', default='main')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    files, why = changed(os.path.abspath(a.root), a.base)
    kind, reason = choose(files)
    print('%s: %s' % (kind, reason if files is not None else '%s (%s)' % (reason, why)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
