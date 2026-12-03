"""Session 29: the start-of-session state check in one command (memory "rebuild state after a rewind").

  py tools/harness/session_start.py

Prints, compactly: the time; git branch, uncommitted files, the last commits and branches not merged into main; the
run lock and any running game; the newest run of each build with its times and what it checked; STATUS.md's title
line and its first "Next" item (Session 86); free disk space. Read-only (git, files, runlock.ps1 status).
"""
import os
import re
import shutil
import subprocess
import sys
import time

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def run(cmd, timeout=30):
    try:
        p = subprocess.run(cmd, cwd=REPO, capture_output=True, text=True, encoding='utf-8', errors='replace',
                           timeout=timeout)
        return p.stdout.rstrip()  # rstrip: git status lines start with a status column
    except (OSError, subprocess.TimeoutExpired) as e:
        return '(%s)' % e


def newest_log(build):
    d = os.path.join(REPO, 'out', 'build', build, 'logs')
    best, num = None, -1
    try:
        for name in os.listdir(d):
            m = re.fullmatch(r'wwe2k14_(\d+)\.log', name)
            if m and int(m.group(1)) > num:
                best, num = os.path.join(d, name), int(m.group(1))
    except OSError:
        pass
    return best, num


def log_times(path):
    stamp = re.compile(r'^\[\d{4}-(\d\d-\d\d \d\d:\d\d:\d\d)')
    first = last = None
    with open(path, 'rb') as f:
        head = f.readline().decode('utf-8', 'replace')
        f.seek(max(0, os.path.getsize(path) - 4096))
        tail = f.read().decode('utf-8', 'replace').splitlines()
    m = stamp.match(head)
    first = m.group(1) if m else '?'
    for line in reversed(tail):
        m = stamp.match(line)
        if m:
            last = m.group(1)
            break
    return first, last or '?'


def main():
    print('== session start check, %s' % time.strftime('%Y-%m-%d %H:%M'))
    alert_f = os.path.join(REPO, 'out', 'harness', 'watchdog', 'ALERT.txt')   # S103: pc_watchdog.py findings (delete the file to clear)
    if os.path.exists(alert_f):
        print('!' * 78)
        print('!! PC WATCHDOG ALERTS (out\\harness\\watchdog\\ALERT.txt; delete it once handled):')
        for l in open(alert_f, encoding='utf-8', errors='replace').read().splitlines()[-12:]:
            print('!!  ' + l[:300])
        print('!' * 78)
    # Session 95 (Jarrod: future sessions must know these): CLAUDE.md rule 7 and its Speed block, every session.
    print('RULES (CLAUDE.md rule 7): game runs at milestones only; builders and reviewers 0 game runs; one check per step,')
    print('  never re-run a pass; 2 logged diagnosis runs per question, then more if they would answer it (logged, never an ask); plan states runs, reports say used vs budget;')
    print('  no soak except the final build, no census unless asked; every background job has a hard timeout + a timed log check;')
    print('  launcher runs --exit --no-save; small changes done directly, not by an agent; never wait idle on a device.')
    print('HEARTBEAT (Jarrod, 2026-11-29): schedule it NOW with CronCreate, cron "17,47 * * * *", recurring, prompt opening')
    print('  "Have we met the goal that Jarrod stated?" (CLAUDE.md "The only reasons to wait on Jarrod"); it is session-only, never carried over.')
    print('  After 3 beats in a row that start nothing, CronDelete it yourself and say so; set it again only when Jarrod says (S113).')
    branch = run(['git', 'branch', '--show-current'])
    dirty = [l for l in run(['git', 'status', '--short']).splitlines() if l.strip()]
    print('git: branch %s, %d uncommitted file(s)%s' % (branch, len(dirty), (': ' + ', '.join(l[3:] for l in dirty[:6])) if dirty else ''))
    for line in run(['git', 'log', '--format=%h %ad %s', '--date=format:%m-%d %H:%M', '-3']).splitlines():
        print('  ' + line[:150])
    unmerged = run(['git', 'branch', '--no-merged', 'main', '--sort=-committerdate',
                    '--format=%(refname:short) (%(committerdate:format:%m-%d %H:%M))']).splitlines()
    if unmerged:
        print('branches not merged into main (newest first): ' + ', '.join(u.strip() for u in unmerged[:5]) +
              (' ... (%d)' % len(unmerged) if len(unmerged) > 5 else ''))
    lock = run(['pwsh', '-NoProfile', '-File', os.path.join(REPO, 'tools', 'runlock.ps1'), 'status'])
    keep = [l.strip() for l in lock.splitlines() if re.match(r'\s*(mode|lock|slot\d|build\d|queue|game processes)', l)]
    print('run lock: ' + ' | '.join(k for k in keep if 'free' not in k or k.startswith(('mode', 'lock'))))
    # 2026-11-20: the machine-wide compile queue (tools\admit; docs\agents\admit.md, admit_wiring.md). One line: installed / missing / stale,
    # its mode (enforce since 2026-11-20 10:4x, Jarrod's decision: askers wait when memory is short; observe = it only records), its last
    # history row. Missing = wired builds run unqueued.
    queue = run([sys.executable, '-I', os.path.join(REPO, 'tools', 'admit', 'status.py')])
    print('compile queue: ' + (queue.splitlines()[0][:300] if queue.strip() else 'tools\\admit\\status.py printed nothing'))
    for build in ('win-amd64-release', 'win-amd64-coverage-off'):
        path, num = newest_log(build)
        if not path:
            continue
        first, last = log_times(path)
        checks = run([sys.executable, os.path.join(REPO, 'tools', 'harness', 'run_verdict.py'), str(num),
                      '--exe-dir', os.path.join(REPO, 'out', 'build', build), '--no-sheet'])
        print('newest run (%s): %03d, %s -> %s; %s' % (build.replace('win-amd64-', ''), num, first, last[6:], checks))
    # Session 86: STATUS.md replaced the PLAYBOOK's START HERE sections; its title line carries the update time.
    try:
        with open(os.path.join(REPO, 'STATUS.md'), encoding='utf-8', errors='replace') as f:
            text = f.read().splitlines()
        print('STATUS: ' + (text[0].lstrip('#').strip() if text else '(empty)'))
        after = text[next((i for i, l in enumerate(text) if l.startswith('## Next')), len(text)) + 1:]
        first = next((l.strip() for l in after if l.strip()[:1] in ('-', '*') or l.strip()[:2] == '1.'), None)
        if first:
            print('  next: ' + first.lstrip('-* ')[:150])
    except OSError:
        print('STATUS: STATUS.md missing')
    free = shutil.disk_usage(REPO).free / 2**30
    print('disk: %.0f GB free on %s' % (free, os.path.splitdrive(REPO)[0] or '/'))
    # 2026-11-09: the disk tidies itself (tools\harness\tidy.py); this only shows a problem it could not fix.
    alert = os.path.join(REPO, 'out', 'tidy', 'alert.txt')
    if os.path.exists(alert):
        with open(alert, encoding='utf-8', errors='replace') as f:
            print('DISK ALERT (tidy): ' + f.read().strip())
    print('MCP: %s' % ('wwe2k14-live in .mcp.json' if os.path.exists(os.path.join(REPO, '.mcp.json')) else 'none'))
    print(library_refresh())     # last: its own output never delays or hides the lines above
    return 0


def library_refresh():
    """S112 QREFRESH: the heavy library stores no reader rebuilds. tools\\q\\qrefresh.py --start (~2 s) counts the stale ones of the MAIN
    checkout (also from a worktree, keyed by main's own code; one run at a time by its lock) and starts the rebuild DETACHED (hard timeouts
    inside). One line; any failure of the refresher is a one-line WARNING, never this script's failure."""
    try:
        p = subprocess.run([sys.executable, '-I', os.path.join(REPO, 'tools', 'q', 'qrefresh.py'), '--start'], cwd=REPO, capture_output=True,
                           text=True, encoding='utf-8', errors='replace', timeout=20)
        out = p.stdout.strip().splitlines()
        if p.returncode == 0 and out:
            return out[-1][:300]
        err = (p.stderr.strip().splitlines() or out or ['no output'])[-1]
        return 'library refresh: WARNING qrefresh --start exit %d: %s' % (p.returncode, err[:250])
    except Exception as e:   # noqa: BLE001 - a timeout, a missing file: one line, the session start goes on
        return 'library refresh: WARNING qrefresh --start did not answer (%s)' % (str(e).splitlines() or [repr(e)])[0][:250]


if __name__ == '__main__':
    sys.exit(main())
