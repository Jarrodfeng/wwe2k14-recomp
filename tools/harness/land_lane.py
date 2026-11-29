#!/usr/bin/env python3
r"""S111 LANDLANE (docs\research\s111\MAINSLOW.md fix 3): one mechanical landing per hand-back, so the main session spends one call, not six.

  py -I tools\harness\land_lane.py BRANCH --msg "<merge line>" [--note PATH] [--status "<row>"] [--repo DIR]

Run it in the background, one per hand-back, from the checkout that holds the session branch (--repo, default: the git top level of the current folder).
In order:
  1. a file the branch ADDS that already sits UNTRACKED in the checkout (the main's copy of the lane's probe note) is renamed FILE.untracked_bak, so the
     merge cannot stop on "untracked working tree files would be overwritten"; a refused merge puts it back
  2. `git merge --no-ff -m MSG BRANCH` into the CURRENT branch. A conflict (or any refused merge) is aborted: nothing is merged, the conflicting files are printed. exit 2
  3. --note PATH (repo-relative or absolute): tools\handback\lodge_note.py lodges its ```claims rows; what it changed is committed ("<MSG>: lodge claims")
  4. the changed files' own tests, by path, written to out\harness\land\<branch>.log: every changed `X_selftest.py`; for a changed `X.py` the sibling
     `X_selftest.py` when it exists; when the merge touches a .cpp / .h / .inc / .ps1, check.py's `units` row (builds and runs the offline units the diff reaches).
     Each runs `py -I`, 600 s at most. The merge stays whatever they say
  5. ONE tab-separated line appended to out\harness\land\landed.tsv (time, branch, merge head, result, row): the list the heartbeat copies into STATUS; STATUS.md is not touched
  6. q gamediff's cache is refilled, detached, so the first `q answer` after the merge is seconds, not ~25 s (warm())
Exit: 0 merged and every test passed, 1 merged and a test (or the lodge) failed (the failing commands are printed), 2 conflict / merge refused (nothing merged).
Stdlib only; 0 game runs."""
import argparse
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS_REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
T_TEST = 600
SRC_EXT = ('.cpp', '.h', '.inc', '.ps1')


def git(repo, *args, ok=(0,)):
    r = subprocess.run(['git', '-C', repo] + list(args), capture_output=True, text=True, encoding='utf-8', errors='replace')
    if r.returncode not in ok:
        raise RuntimeError('git %s: exit %d: %s' % (' '.join(args[:2]), r.returncode, (r.stderr or r.stdout).strip()[:300]))
    return r.stdout


def lines(s):
    return [x.strip() for x in s.splitlines() if x.strip()]


def move_aside(repo, branch):
    """untracked files of the checkout that the branch adds: renamed FILE.untracked_bak. -> [(from, to)]"""
    added = lines(git(repo, 'diff', '--name-only', '--diff-filter=A', 'HEAD...' + branch))
    moved = []
    for rel in added:
        p = os.path.join(repo, rel)
        if os.path.isfile(p) and not git(repo, 'ls-files', '--', rel).strip():
            bak = p + '.untracked_bak'
            if os.path.exists(bak):
                os.remove(bak)
            os.replace(p, bak)
            moved.append((p, bak))
    return moved


def put_back(moved):
    for p, bak in moved:
        if os.path.exists(bak) and not os.path.exists(p):
            os.replace(bak, p)


def pick_tests(repo, changed):
    """-> [(label, argv)]: the changed files' selftests by path (see the module docstring)"""
    out, seen = [], set()
    for rel in changed:
        if not rel.endswith('.py'):
            continue
        base = rel[:-3]
        cand = rel if base.endswith('_selftest') else base + '_selftest.py'
        if cand not in seen and os.path.isfile(os.path.join(repo, cand)):
            seen.add(cand)
            out.append((cand, [sys.executable, '-I', cand]))
    return out


def run_logged(repo, label, argv, log):
    t = time.time()
    log.write('\n==== %s\n$ %s\n' % (label, ' '.join(argv)))
    log.flush()
    try:
        r = subprocess.run(argv, cwd=repo, capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=T_TEST)
        code, text = r.returncode, (r.stdout or '') + (r.stderr or '')
    except subprocess.TimeoutExpired:
        code, text = 124, 'timed out after %d s' % T_TEST
    log.write(text + '\n==== %s: exit %d (%.0f s)\n' % (label, code, time.time() - t))
    log.flush()
    return code


def main(argv=None):
    ap = argparse.ArgumentParser(description='merge a lane branch, lodge its note, run its tests, append a Landed row')
    ap.add_argument('branch')
    ap.add_argument('--msg', required=True)
    ap.add_argument('--note', default=None)
    ap.add_argument('--status', default=None)
    ap.add_argument('--repo', default=None)
    a = ap.parse_args(argv)
    repo = os.path.abspath(a.repo) if a.repo else git(os.getcwd(), 'rev-parse', '--show-toplevel').strip()
    cur = git(repo, 'rev-parse', '--abbrev-ref', 'HEAD').strip()
    if cur == 'HEAD':
        print('land_lane: the checkout is on a detached HEAD, not a session branch: nothing merged')
        return 2
    outdir = os.path.join(repo, 'out', 'harness', 'land')
    os.makedirs(outdir, exist_ok=True)
    safe = re.sub(r'[^\w.-]+', '_', a.branch)
    logp = os.path.join(outdir, safe + '.log')
    before = git(repo, 'rev-parse', 'HEAD').strip()

    try:
        moved = move_aside(repo, a.branch)
    except RuntimeError as e:
        print('land_lane: cannot read the branch: %s' % e)
        return 2
    for p, bak in moved:
        print('land_lane: untracked %s moved to %s' % (os.path.relpath(p, repo), os.path.basename(bak)))
    m = subprocess.run(['git', '-C', repo, 'merge', '--no-ff', '-m', a.msg, a.branch], capture_output=True, text=True, encoding='utf-8', errors='replace')
    if m.returncode != 0:
        conflicts = lines(git(repo, 'diff', '--name-only', '--diff-filter=U', ok=(0, 1)))
        git(repo, 'merge', '--abort', ok=(0, 1, 128))
        put_back(moved)
        now = git(repo, 'rev-parse', 'HEAD').strip()
        print('land_lane: MERGE REFUSED, nothing merged (head %s%s)' % (now[:9], '' if now == before else ' CHANGED: look'))
        if conflicts:
            print('land_lane: conflict in %d file(s):' % len(conflicts))
            for c in conflicts:
                print('  ' + c)
        else:
            print((m.stdout + m.stderr).strip()[:600])
        return 2
    head = git(repo, 'rev-parse', 'HEAD').strip()
    print('land_lane: merged %s -> %s at %s' % (a.branch, cur, head[:9]))
    fails = []

    if a.note:
        note = a.note if os.path.isabs(a.note) else os.path.join(repo, a.note)
        r = subprocess.run([sys.executable, '-I', os.path.join(TOOLS_REPO, 'tools', 'handback', 'lodge_note.py'), note, '--root', repo],
                           capture_output=True, text=True, encoding='utf-8', errors='replace')
        out = (r.stdout or '') + (r.stderr or '')
        print('land_lane: lodge_note exit %d: %s' % (r.returncode, (lines(out) or [''])[-1][:160]))
        if r.returncode != 0:
            fails.append('lodge_note exit %d' % r.returncode)
        changed_rel = [x[len('changed: '):].strip() for x in out.splitlines() if x.startswith('changed: ')]
        if changed_rel:
            git(repo, 'add', '--', *changed_rel)
            staged = subprocess.run(['git', '-C', repo, 'diff', '--cached', '--quiet', '--'] + changed_rel).returncode != 0
            if staged:              # S111: lodge_note can report a file `changed` that ends byte-identical to the merge (the branch's own lodge): nothing to commit, not a failure
                git(repo, 'commit', '-m', a.msg + ': lodge claims\n\nCo-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>')
            head = git(repo, 'rev-parse', 'HEAD').strip()

    changed = lines(git(repo, 'diff', '--name-only', before, 'HEAD'))
    tests = pick_tests(repo, changed)
    if any(c.endswith(SRC_EXT) for c in changed):
        tests.append(('check.py units', [sys.executable, '-I', os.path.join(TOOLS_REPO, 'tools', 'handback', 'check.py'), '--root', repo, '--base', before, '--only', 'units']))
    with open(logp, 'w', encoding='utf-8') as log:
        log.write('land_lane %s: %d changed files, %d tests\n' % (a.branch, len(changed), len(tests)))
        for label, argv2 in tests:
            code = run_logged(repo, label, argv2, log)
            print('land_lane: %-60s %s' % (label, 'PASS' if code == 0 else 'FAIL exit %d' % code))
            if code != 0:
                fails.append('%s exit %d' % (label, code))
    if not tests:
        print('land_lane: no selftest reaches the changed files (log %s)' % os.path.relpath(logp, repo))

    result = 'PASS (%d tests)' % len(tests) if not fails else 'FAIL: ' + '; '.join(fails)
    row = a.status or a.msg
    with open(os.path.join(outdir, 'landed.tsv'), 'a', encoding='utf-8', newline='\n') as f:
        f.write('\t'.join([time.strftime('%Y-%m-%d %H:%M'), a.branch, head[:9], result, row.replace('\t', ' ').replace('\n', ' ')]) + '\n')
    print('land_lane: %s; row appended to out\\harness\\land\\landed.tsv; log %s' % (result, os.path.relpath(logp, repo)))
    warm(repo)
    return 1 if fails else 0


def warm(repo):
    """6. S111 2026-11-29 (Jarrod's bar: symptom -> cause in seconds): every merge moves the code stamp, so the first `q answer` after it paid ~25 s refilling
    q gamediff's cache. Refill it here, detached (it never holds the landing): `q gamediff`, output to out\\harness\\land\\warm.log."""
    q = os.path.join(repo, 'tools', 'q', 'q.py')
    if not os.path.isfile(q):
        return
    try:
        log = open(os.path.join(repo, 'out', 'harness', 'land', 'warm.log'), 'w', encoding='utf-8')
        flags = getattr(subprocess, 'DETACHED_PROCESS', 0) | getattr(subprocess, 'CREATE_NEW_PROCESS_GROUP', 0)
        subprocess.Popen([sys.executable, '-I', q, 'gamediff', '--where', '^$'], cwd=repo, stdout=log, stderr=subprocess.STDOUT,
                         stdin=subprocess.DEVNULL, creationflags=flags)
        print('land_lane: q gamediff cache refill started in the background (out\\harness\\land\\warm.log)')
    except OSError as e:
        print('land_lane: cache refill not started (%s)' % e)


if __name__ == '__main__':
    sys.exit(main())
