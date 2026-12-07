"""S115 CLOCK: unit for tools/harness/runlock.py exclusive_waiters(), the queue read a tidy pass under its own run-lock hold yields to.
0 game runs; the queue is a TEMP folder (nothing under out\\harness\\runlock is read or written).

  py -I tools\\harness\\runlock_waiters_selftest.py

Planted: live tickets of each mode (exclusive, none = an old copy's = exclusive, shared, build), a ticket whose pid start time is another
process's (a reused pid), a half-written .tmp and an unreadable .json. Only the two live exclusive ones come back, oldest first.
"""
import json
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import runlock  # noqa: E402

FAILS, N = [], 0


def check(name, cond, detail=''):
    global N
    N += 1
    if not cond:
        FAILS.append(name)
    print('%s  %s%s' % ('PASS' if cond else 'FAIL', name, ('  (' + detail + ')') if detail and not cond else ''))


def ticket(q, ticks, pid, name, mode, pid_start):
    """A queue ticket the way tools/runlock.ps1 Enter-RunLock writes one: <19-digit utc ticks>_<pid>.json (mode left out = an old copy's ticket)."""
    rec = {'token': 'tok%d' % ticks, 'pid': pid, 'pid_start': pid_start, 'name': name}
    if mode is not None:
        rec['mode'] = mode
    with open(os.path.join(q, '%019d_%d.json' % (ticks, pid)), 'w', encoding='utf-8') as f:
        json.dump(rec, f)


def main():
    tmp = tempfile.mkdtemp(prefix='runlock_waiters_')
    old = runlock.LOCK_DIR
    try:
        runlock.LOCK_DIR = tmp
        check('no queue folder: no waiters', runlock.exclusive_waiters() == [])
        q = os.path.join(tmp, 'queue')
        os.makedirs(q)
        check('an empty queue: no waiters', runlock.exclusive_waiters() == [])
        me = os.getpid()
        start = runlock._proc_start_ticks(me)
        check('this process reads as running (the liveness the waiters rest on)', start is not None)
        ticket(q, 5, me, 'build_sdk.ps1 x', 'exclusive', start)
        ticket(q, 1, me, 'old copy', None, start)
        ticket(q, 2, me, 'run_list shared', 'shared', start)
        ticket(q, 3, me, 'lane_exe build', 'build', start)
        ticket(q, 4, me, 'reused pid', 'exclusive', (start or 0) + 10 ** 9)   # 100 s off this process's start: another process that had this pid
        with open(os.path.join(q, '%019d_%d.tmp' % (6, me)), 'w') as f:
            f.write('{')
        with open(os.path.join(q, '%019d_%d.json' % (7, me)), 'w') as f:
            f.write('not json')
        got = runlock.exclusive_waiters()
        check('the live exclusive tickets, oldest first (no mode = an old copy = exclusive)', got == ['old copy', 'build_sdk.ps1 x'], str(got))
        check('twin: shared and build tickets, a reused pid and junk files are not waiters',
              not ({'run_list shared', 'lane_exe build', 'reused pid'} & set(got)), str(got))
    finally:
        runlock.LOCK_DIR = old
        shutil.rmtree(tmp, ignore_errors=True)
    print('%d checks, %d failed' % (N, len(FAILS)))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
