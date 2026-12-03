r"""QREFRESH selftest (0 game runs; fake stores in a TEMP folder; sleep-based, no busy loop).

  S1 a stale store is rebuilt (its builder ran, the file now holds the new content), a log line says ok
  S2 a fresh store is NOT rebuilt (its builder would leave a marker file; no marker, no log line)
  S3 a lock held by a live run (another process) -> run_stores returns None ("running") and rebuilds nothing;
     S3b the holder killed (a crash) -> the lock is free; S3c a lock file naming a LIVE pid that holds no lock (a reused pid) -> free
  S4 a builder that exceeds its timeout is killed (capped.py) and the log line says KILLED; S4b a builder that exits 1 is FAILED, never ok
  S5 evaluate(): fact-like store is marked stale when an upstream store is stale
  S6 spawn_detached: the caller (a process whose stdout is a pipe, as under session_start) ends at once, the detached child runs on
  S7 qdir_for: a root with its own tools\q keys its stores by that code; a root without one falls back to this checkout's
  S8 the field store's key (qfieldpass --store): a stamped folder stores fresh; another unit list / an unstamped folder / other label code
     read stale; a pass into a folder of other sheet code is refused
Planted twins: --plant bypass (the staleness check ignored: S2's fresh store is rebuilt -> FAIL); --plant nolock (the lock always granted:
S3 rebuilds beside a live run -> FAIL).
"""
import json
import os
import sqlite3
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qrefresh  # noqa: E402

WRITE = "import sys;open(sys.argv[1],'w').write('v2')"
MARK = "import sys;open(sys.argv[1],'w').write('ran')"
SLEEP = "import time;time.sleep(30)"
HOLD = ("import sys,time;sys.path.insert(0,sys.argv[2]);import qrefresh;qrefresh.NO_LOCK=sys.argv[3]=='1';fd,_=qrefresh.acquire(sys.argv[1]);"
        "print('held' if fd is not None else 'refused',flush=True);time.sleep(60)")
SPAWN = ("import sys;sys.path.insert(0,sys.argv[1]);import qrefresh;"
         "qrefresh.spawn_detached([sys.executable,'-I','-c','import sys,time;time.sleep(3);open(sys.argv[1],\"w\").write(\"x\")',sys.argv[2]],sys.argv[3]);"
         "print('spawned',flush=True)")


def run(plant=None):
    qrefresh.BYPASS_CHECK = (plant == 'bypass')
    qrefresh.NO_LOCK = (plant == 'nolock')
    fails = []

    def check(ok, what):
        print(('PASS ' if ok else 'FAIL ') + what)
        if not ok:
            fails.append(what)

    py = sys.executable
    with tempfile.TemporaryDirectory(prefix='qrefresh_') as root:
        def fake_check(name):
            p = os.path.join(root, name + '.store')

            def f(_root):
                if not os.path.exists(p):
                    return 'missing', 'no file'
                return ('fresh', 'v2') if open(p).read() == 'v2' else ('stale', 'v1')
            return f
        sa, sb, sc = (os.path.join(root, n + '.store') for n in 'abc')
        open(sa, 'w').write('v1')
        open(sb, 'w').write('v2')
        mark_b = os.path.join(root, 'ran_b')
        stores = [
            qrefresh.Store('a', 'a.store', fake_check('a'), [py, '-I', '-c', WRITE, sa], 60, '1 s'),
            qrefresh.Store('b', 'b.store', fake_check('b'), [py, '-I', '-c', MARK, mark_b], 60, '1 s'),
        ]
        log, lock = os.path.join(root, 'qrefresh.log'), os.path.join(root, 'qrefresh.lock')
        plan = qrefresh.evaluate(stores, root)
        check([st for _s, st, _w in plan] == (['stale', 'stale'] if plant == 'bypass' else ['stale', 'fresh']), 'S0 plan: a stale, b fresh')
        res = qrefresh.run_stores(stores, root, log, lock)
        text = open(log).read() if os.path.exists(log) else ''
        check(open(sa).read() == 'v2' and ' a  ok' in text, 'S1 the stale store was rebuilt and logged ok')
        check(not os.path.exists(mark_b) and ' b ' not in text and dict(res or []).get('b') == 'fresh', 'S2 the fresh store was NOT rebuilt')
        check(qrefresh.lock_holder(lock) is None, 'S1b the lock is free after a run')

        # S3 a live run (another process) holds the lock
        open(sa, 'w').write('v1')
        holder = subprocess.Popen([py, '-I', '-c', HOLD, lock, HERE, '1' if plant == 'nolock' else '0'], stdout=subprocess.PIPE, text=True)
        got = holder.stdout.readline().strip()
        before = open(log).read()
        res = qrefresh.run_stores(stores, root, log, lock)
        check(got == 'held' and res is None and open(log).read() == before and open(sa).read() == 'v1' and qrefresh.lock_holder(lock) == holder.pid,
              'S3 a live holder (pid %s, %s): "running", nothing rebuilt' % (holder.pid, got))
        holder.kill()           # TerminateProcess: a crash, no cleanup ran
        holder.wait()
        holder.stdout.close()
        free = None
        for _ in range(10):     # the OS drops the lock with the dead process's handles; a few short sleeps at most
            free, _h = qrefresh.acquire(lock)
            if free is not None:
                break
            time.sleep(0.2)
        check(free is not None, 'S3b a killed holder leaves no lock')
        if free is not None:
            qrefresh.release(free)
        sleeper = subprocess.Popen([py, '-I', '-c', 'import time;time.sleep(30)'])
        with open(lock, 'w') as f:
            f.write('%d x\n' % sleeper.pid)       # a live process that is no qrefresh run (a reused pid)
        fd, _h = qrefresh.acquire(lock)
        check(fd is not None, 'S3c a lock file naming a live pid that holds no lock is free')
        if fd is not None:
            qrefresh.release(fd)
        sleeper.kill()
        sleeper.wait()

        # S4 timeout
        open(sc, 'w').write('v1')
        slow = [qrefresh.Store('c', 'c.store', fake_check('c'), [py, '-I', '-c', SLEEP], 2, '30 s')]
        t0 = time.time()
        qrefresh.run_stores(slow, root, log, lock)
        took = time.time() - t0
        last = open(log).read().strip().splitlines()[-1]
        check(took < 15 and ' c  KILLED' in last, 'S4 a builder over its timeout is killed and logged (%.1f s): %s' % (took, last[:80]))

        # S4b a builder that FAILS (exit 1) is logged FAILED, never ok (capped.py exits 0 whenever the command exited by itself)
        open(sc, 'w').write('v1')
        bad = [qrefresh.Store('c', 'c.store', fake_check('c'), [py, '-I', '-c', 'import sys;print("boom");sys.exit(1)'], 60, '1 s')]
        res = qrefresh.run_stores(bad, root, log, lock)
        last = open(log).read().strip().splitlines()[-1]
        check(dict(res or []).get('c', '').startswith('FAILED') and ' c  FAILED rc=1 (boom)' in last, 'S4b a builder that exits 1 is logged FAILED: %s' % last[:100])

        # S5 upstream marks the dependent store
        dep = qrefresh.Store('fact', 'f', lambda r: ('fresh', 'x'), None, 0, '1 s')
        open(sa, 'w').write('v1')
        plan = qrefresh.evaluate([qrefresh.Store('a', 'a.store', fake_check('a'), None, 0, ''), dep], root)
        check(plan[1][1] == 'stale', 'S5 fact is stale while an upstream store is stale')

        # S6 the detached child holds none of the caller's handles
        marker = os.path.join(root, 'detached_ran')
        t0 = time.time()
        r = subprocess.run([py, '-I', '-c', SPAWN, HERE, marker, root], capture_output=True, text=True, timeout=60)
        took = time.time() - t0
        for _ in range(20):
            if os.path.exists(marker):
                break
            time.sleep(0.5)
        check(r.stdout.strip() == 'spawned' and took < 2.5 and os.path.exists(marker),
              'S6 the caller ends in %.1f s (the child sleeps 3 s) and the detached child ran' % took)

        # S7 which code keys a root
        own = os.path.join(root, 'tools', 'q')
        check(qrefresh.qdir_for(root) == qrefresh.HERE, 'S7a a root without tools\\q: this checkout\'s code')
        os.makedirs(own)
        open(os.path.join(own, 'qcodestamp.py'), 'w').write('')
        check(qrefresh.qdir_for(root) == own, 'S7b a root with tools\\q: its own code')

        # S8 the field store's key
        s8(root, check)
    print('qrefresh selftest: %s' % ('FAILED %d' % len(fails) if fails else 'all passed'))
    return 1 if fails else 0


def s8(root, check):
    import qfieldpass
    idx = os.path.join(root, 'index')
    os.makedirs(idx)
    con = sqlite3.connect(os.path.join(idx, 'units.s1.db'))
    con.execute('create table units (unit_id integer, func text)')
    con.executemany('insert into units values (?, ?)', [(7, 'sub_82000010'), (7, 'sub_82000020'), (8, 'sub_82000030')])
    con.commit()
    con.close()
    out = os.path.join(root, 'fp')
    os.makedirs(out)
    sheet = {'objects': [{'obj': 'in_r3', 'fields': [{'off': 4, 'uses': [{'cat': 'store', 'fn': 'sub_82000010', 'at': 16}]}]}], 'tables': [], 'switches': []}
    keep = qfieldpass.ROOT
    qfieldpass.ROOT = root
    try:
        check(qfieldpass.mark_folder(out, 'render100') is None, 'S8a a new folder takes the sheet stamp')
        json.dump(sheet, open(os.path.join(out, 'fieldsheet_unit7.json'), 'w'))
        qfieldpass.store(out, 'fx', idx)
        path = os.path.join(root, 'db', 'fields', 'fx.json')
        fam = qrefresh.store_family(path)
        now = lambda rx: qfieldpass.input_key(qfieldpass_units, idx)   # noqa: E731
        qfieldpass_units = [7]
        st = qrefresh.fields_verdict(fam, qfieldpass.code_stamp(), now)
        check(st[0] == 'fresh' and fam.get('units') == 1, 'S8b a stamped folder stores fresh: %s' % (st,))
        qfieldpass_units = [7, 8]
        st = qrefresh.fields_verdict(fam, qfieldpass.code_stamp(), now)
        check(st[0] == 'stale' and 'units' in st[1], 'S8c another unit list reads stale: %s' % (st[1],))
        qfieldpass_units = [7]
        sheet_now = qfieldpass.code_stamp().partition('.')[0]
        st = qrefresh.fields_verdict(fam, sheet_now + '.000000000000', now)
        check(st[0] == 'stale' and 'label code' in st[1], 'S8d other label code reads stale (--store again): %s' % (st[1],))
        check(qrefresh.fields_verdict({'name': 'fx'}, qfieldpass.code_stamp(), now)[0] == 'stale', 'S8e an unstamped store reads stale')
        os.remove(os.path.join(out, qfieldpass.STAMP_FILE))
        qfieldpass.store(out, 'fx', idx)
        st = qrefresh.fields_verdict(qrefresh.store_family(path), qfieldpass.code_stamp(), now)
        check(st[0] == 'stale' and 'sheet code' in st[1], 'S8f a store from an unstamped folder reads stale: %s' % (st[1],))
        json.dump({'sheet_stamp': 'feedfacecafe', 'systems': 'render100'}, open(os.path.join(out, qfieldpass.STAMP_FILE), 'w'))
        check(bool(qfieldpass.mark_folder(out, 'render100')), 'S8g a pass into a folder of other sheet code is refused')
        check(qfieldpass.adopt(out, 'render100') == 2, 'S8h --adopt leaves a stamped folder alone')
        os.remove(os.path.join(out, qfieldpass.STAMP_FILE))
        qfieldpass.adopt(out, 'render100')
        qfieldpass.store(out, 'fx', idx)
        check(qrefresh.fields_verdict(qrefresh.store_family(path), qfieldpass.code_stamp(), now)[0] == 'fresh',
              'S8i an unstamped folder adopted, then stored: fresh')
    finally:
        qfieldpass.ROOT = keep


if __name__ == '__main__':
    sys.exit(run(sys.argv[sys.argv.index('--plant') + 1] if '--plant' in sys.argv else None))
