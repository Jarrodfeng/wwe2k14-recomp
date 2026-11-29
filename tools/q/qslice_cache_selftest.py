r"""Self-test of the shared q caches' race rules (S111 SLICECACHE): `py -I tools\q\qslice_cache_selftest.py`   (0 game runs; TEMP folders only)

A  qslice_cache: a missing entry is a miss; the planted race (the .ins.json removed between the reader's listing and its open) recomputes through
   QSource.ins and does not raise (PLANTED TWIN: the old bare open() of the same path raises FileNotFoundError); write_json leaves no temp on failure;
   evict_old removes older source hashes of this code stamp only (never the current key's sibling, never another code stamp's entry).
B  two PROCESSES (a few dozen entries, ~1 s) write, evict and read the same keys at once: no exception, every read is a hit or a miss, no temp left.
C  qx7.build: the temp is removed when the build raises, the lock is released, a dead pid's temp is swept, and a second caller does not start a build while
   a live process holds the lock (it waits, then returns the fresh table the holder made); a waiter inside a q call stops waiting before q's own watchdog
   (qtimeout.DEADLINE) with an error naming the builder, instead of being killed by it.
A  (S111 review) evict_old reads a listing memo: one folder listing per process, not one per miss; put() evicts an entry this process wrote earlier.
D  (S111 review) maybe_prune: dead code stamps untouched for PRUNE_AGE_S go, live ones (any checkout's, this process's) and young ones stay, old temps go,
   the marker gates the next pass, an over-budget pass re-arms it, git not answering prunes nothing; checkouts() names the main checkout.
"""
import os
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qslice  # noqa: E402
import qslice_cache as C  # noqa: E402

FAILS = []


def check(name, cond, detail=''):
    print(('ok   ' if cond else 'FAIL ') + name + ('' if cond else f'\n     {detail}'))
    if not cond:
        FAILS.append(name)


def part_a(d):
    # a miss is None, not an error
    check('A read_json of a missing file is a miss', C.read_json(os.path.join(d, 'nope.json')) is None)
    bad = os.path.join(d, 'bad.json')
    with open(bad, 'w') as fh:
        fh.write('{ half')
    check('A read_json of a damaged file is a miss', C.read_json(bad) is None)
    # a failed write leaves no temp
    ok = C.write_json(os.path.join(d, 'no_such_dir', 'x.json'), {'a': 1})
    check('A write_json to an impossible path says False and leaves nothing', not ok and not [n for n in os.listdir(d) if n.endswith('.tmp')])
    ok = C.write_json(os.path.join(d, 'x.json'), {'a': 1})
    check('A write_json writes atomically', ok and C.read_json(os.path.join(d, 'x.json')) == {'a': 1} and not [n for n in os.listdir(d) if n.endswith('.tmp')])
    # the planted race through QSource.ins
    ipath = os.path.join(d, '00001000.aaaaaaaaaaaa.v1.cccccccccc.ins.json')
    ins = {'4': {'b': {'r3': ['c', 1]}}}
    C.write_json(ipath, ins)
    listing = os.listdir(d)                      # the reader's listing / exists check ...
    os.remove(ipath)                             # ... then another process's eviction takes the file ...
    calls = []
    F = {'_ins_path': ipath, 'name': 'sub_00001000', '_rebuild': lambda: calls.append(1) or {'ins': {4: {'b': {}}}}}
    qs = qslice.QSource.__new__(qslice.QSource)
    try:
        got = qs.ins(F)                          # ... and the reader opens it: a miss, recomputed
        check('A planted race: the .ins.json gone between listing and open -> recomputed, no raise', calls == [1] and got == {4: {'b': {}}} and ipath.split(os.sep)[-1] in listing)
    except Exception as e:  # noqa: BLE001
        check('A planted race: the .ins.json gone between listing and open -> recomputed, no raise', False, repr(e))
    try:                                         # PLANTED TWIN: the old code
        with open(ipath, encoding='utf-8') as fh:
            fh.read()
        raised = False
    except FileNotFoundError:
        raised = True
    check('A twin: the old bare open() of that path raises FileNotFoundError', raised)
    # a damaged .ins.json is a miss too
    with open(ipath, 'w') as fh:
        fh.write('[[')
    F2 = {'_ins_path': ipath, 'name': 'x', '_rebuild': lambda: {'ins': {1: {'b': {}}}}}
    check('A a damaged .ins.json is recomputed', qs.ins(F2) == {1: {'b': {}}})
    # eviction
    e = os.path.join(d, 'ev')
    os.makedirs(e)
    names = ['00002000.OLD.v1.cur.json', '00002000.OLD.v1.cur.ins.json', '00002000.NEW.v1.cur.json', '00002000.NEW.v1.cur.ins.json',
             '00002000.OLD.v1.other.json', '00002000.OLD.v1.other.ins.json', '00003000.OLD.v1.cur.json', '00002000.OLD.v1.cur.json.9.1.tmp']
    for n in names:
        open(os.path.join(e, n), 'w').close()
    n = C.evict_old(e, 0x2000, 'NEW', 'v1.cur')
    left = sorted(os.listdir(e))
    want = sorted(['00002000.NEW.v1.cur.json', '00002000.NEW.v1.cur.ins.json', '00002000.OLD.v1.other.json', '00002000.OLD.v1.other.ins.json',
                   '00003000.OLD.v1.cur.json', '00002000.OLD.v1.cur.json.9.1.tmp'])
    check('A evict_old: older hash of this stamp only; current key + sibling, other stamps, other functions, temps stay', n == 2 and left == want, left)
    # S111 review: the folder is listed once per process (the listing memo), not on every miss (~90 ms for the shared slice folder)
    m = os.path.join(d, 'memo')
    os.makedirs(m)
    for k in range(5):
        open(os.path.join(m, f'{0x4000 + k:08X}.OLD.v1.cur.json'), 'w').close()
    calls, real = [], os.listdir
    os.listdir = lambda p='.': calls.append(p) or real(p)
    try:
        removed = sum(C.evict_old(m, 0x4000 + k, 'NEW', 'v1.cur') for k in range(5))
    finally:
        os.listdir = real
    check('A evict_old lists the folder once for five misses (the listing memo) and still evicts each', len(calls) == 1 and removed == 5 and not os.listdir(m),
          (calls, removed, os.listdir(m)))
    p = os.path.join(d, 'put')
    try:
        a1 = os.path.join(p, '00005000.aaaaaaaaaaaa.v1.cur.json')
        ok1 = C.put(p, 0x5000, 'aaaaaaaaaaaa', 'v1.cur', [(a1[:-5] + '.ins.json', [1]), (a1, {'x': 1})])
        a2 = os.path.join(p, '00005000.bbbbbbbbbbbb.v1.cur.json')
        ok2 = C.put(p, 0x5000, 'bbbbbbbbbbbb', 'v1.cur', [(a2[:-5] + '.ins.json', [2]), (a2, {'x': 2})])
        left = sorted(os.listdir(p))
        check('A put: the entry this process wrote earlier goes on its newer hash (the memo knows it); the new pair stays',
              ok1 and ok2 and left == sorted([os.path.basename(a2), os.path.basename(a2)[:-5] + '.ins.json']), left)
        a3 = os.path.join(p, '00006000.aaaaaaaaaaaa.v1.cur.json')
        ok3 = C.put(p, 0x6000, 'aaaaaaaaaaaa', 'v1.cur', [(os.path.join(p, 'no_dir', 'x.ins.json'), [1]), (a3, {'x': 3})])
        check('A put: a failed first part stops the rest (no .json without its .ins.json)', not ok3 and not os.path.exists(a3))
    except Exception as e:  # noqa: BLE001
        check('A put', False, repr(e))


def child(d, tag):
    """one stress process: 24 keys, each written (with its ins), evicted-against, read back; an exception is the failure"""
    errs = 0
    for rnd in range(3):
        for k in range(24):
            sha = f'{(rnd + k) % 2:012d}'               # two source hashes: the writers evict each other's older entries
            base = os.path.join(d, f'{0x3000 + k:08X}.{sha}.v1.cur')
            C.evict_old(d, 0x3000 + k, sha, 'v1.cur')
            C.write_json(base + '.ins.json', {'k': k, 'by': tag})
            C.write_json(base + '.json', {'k': k})
            for p in (base + '.json', base + '.ins.json'):
                r = C.read_json(p)
                if r is not None and r.get('k') != k:
                    errs += 1
    return errs


def part_b(d):
    me = [sys.executable, '-I', os.path.abspath(__file__), '--child', d]
    ps = [subprocess.Popen(me + [str(i)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True) for i in (1, 2)]
    outs = [p.communicate(timeout=120) for p in ps]
    check('B two processes on the same keys: both exit 0, no wrong read', all(p.returncode == 0 for p in ps) and all(o[0].strip() == '0' for o in outs), [o[1][-300:] for o in outs])
    check('B no temp file left', not [n for n in os.listdir(d) if n.endswith('.tmp')], os.listdir(d)[:5])


def part_c(d):
    import qpublish
    import qx7
    path = os.path.join(d, 'vcall.sT.db')
    dead = f'{path}.999999.tmp'
    open(dead, 'w').close()
    # pid 999999 is not running on this machine (pids are < 4194304 and this one is unused in practice); sweep removes it
    seen = {}

    def boom(path_, gen, jobs, quiet, files, index_con):
        tmp = f'{path_}.{os.getpid()}.tmp'
        open(tmp, 'w').close()
        seen['dead_swept'] = not os.path.exists(dead)
        raise RuntimeError('planted failure')
    orig = qx7._build
    qx7._build = boom
    try:
        try:
            qx7.build(path)
        except RuntimeError:
            pass
    finally:
        qx7._build = orig
    left = [n for n in os.listdir(d)]
    check('C a failing build removes its temp, releases the lock, and the dead pid\'s temp was swept first', seen.get('dead_swept') and left == [], left)
    # a live holder: the second caller waits and then returns the table the holder made, without building
    lk = qpublish.acquire(path)
    built = []
    orig_b, orig_f = qx7._build, qx7._is_fresh
    qx7._build = lambda *a: built.append(1)
    fresh = []
    qx7._is_fresh = lambda p: bool(fresh)

    def finish():
        time.sleep(1.5)
        fresh.append(1)
        qpublish.release(lk)
    t = threading.Thread(target=finish)
    t.start()
    t0 = time.time()
    try:
        qx7.build(path)
    finally:
        qx7._build, qx7._is_fresh = orig_b, orig_f
        t.join()
    check('C a second caller does not build while a live holder builds (waited, then used its table)', not built and time.time() - t0 >= 1.0, (built, time.time() - t0))
    # a waiter inside a q call: q's watchdog (qtimeout.DEADLINE) fires long before WAIT_BUILD_S; the wait ends before it, with an error naming the builder
    import qtimeout
    lk = qpublish.acquire(path)
    built, fresh = [], []
    qx7._build = lambda *a: built.append(1)
    qx7._is_fresh = lambda p: bool(fresh)
    saved_dl = qtimeout.DEADLINE
    qtimeout.DEADLINE = time.time() + 6.5

    def finish2():
        time.sleep(4.0)
        fresh.append(1)
        qpublish.release(lk)
    t = threading.Thread(target=finish2)
    t.start()
    t0, raised = time.time(), None
    try:
        qx7.build(path)
    except qx7.XError as e:
        raised = str(e)
    finally:
        took = time.time() - t0
        qtimeout.DEADLINE = saved_dl
        qx7._build, qx7._is_fresh = orig_b, orig_f
        t.join()
    check('C a waiter stops before its own q watchdog (an error naming the builder pid), not after the holder or at WAIT_BUILD_S',
          raised is not None and str(os.getpid()) in raised and took < 3.5 and not built, (raised, took, built))


def part_d(d):
    """maybe_prune over planted names and ages (os.utime): no game data, no real cache folder"""
    files = ('a.py', 'b.py')
    roots = []
    for i, body in enumerate((b'live one', b'live two')):
        r = os.path.join(d, f'checkout{i}')
        os.makedirs(os.path.join(r, 'tools', 'q'))
        for n in files:
            with open(os.path.join(r, 'tools', 'q', n), 'wb') as fh:
                fh.write(body + n.encode())
        roots.append(r)
    live = [C.code_stamp(r, files) for r in roots]
    check('D code_stamp: two checkouts with other code give two stamps; a missing file gives None',
          all(live) and live[0] != live[1] and C.code_stamp(os.path.join(d, 'nowhere'), files) is None, live)
    me = os.path.dirname(os.path.dirname(HERE))
    check('D code_stamp of this checkout = the stamp its qslice / qdecomp write into their cache names (the prune knows a live stamp)',
          C.code_stamp(me, qslice.CODE_FILES) == qslice.code_sha()[:10] and C.code_stamp(me, qslice.qdecomp.CODE_FILES) == qslice.qdecomp._code_sha()[:10])
    own, dead = 'abcdef0123', '0000000000'
    cache = os.path.join(d, 'cache')
    os.makedirs(cache)
    now = time.time()
    old, young = now - C.PRUNE_AGE_S - 3600, now - 3600
    plant = {f'00007000.aaaaaaaaaaaa.v1.{dead}.json': old, f'00007000.aaaaaaaaaaaa.v1.{dead}.ins.json': old,       # dead + old: go
             f'00007004.aaaaaaaaaaaa.v1.{dead}.json': young,                                                       # dead + young: stays
             f'00007008.aaaaaaaaaaaa.v1.{live[0]}.json': old, f'0000700C.aaaaaaaaaaaa.v1.{live[1]}.ins.json': old,  # a checkout's: stay
             f'00007010.aaaaaaaaaaaa.v1.{own}.json': old,                                                          # this process's: stays
             '_hashes.json': old, 'notes.txt': old,                                                                # not entries: stay
             f'00007014.aaaaaaaaaaaa.v1.{dead}.json.77.0.tmp': now - C.TMP_AGE_S - 60,                             # old temp: goes
             f'00007018.aaaaaaaaaaaa.v1.{dead}.json.78.0.tmp': now - 60}                                           # young temp: stays
    for n, t in plant.items():
        q = os.path.join(cache, n)
        open(q, 'w').close()
        os.utime(q, (t, t))
    gone = {f'00007000.aaaaaaaaaaaa.v1.{dead}.json', f'00007000.aaaaaaaaaaaa.v1.{dead}.ins.json', f'00007014.aaaaaaaaaaaa.v1.{dead}.json.77.0.tmp'}
    saved = C.checkouts
    C.checkouts = lambda: None
    try:
        r0 = C.maybe_prune(cache, files, own, now=now)
    finally:
        C.checkouts = saved
    check('D git not answering: no prune, nothing removed', r0 is None and set(plant) <= set(os.listdir(cache)), (r0, sorted(os.listdir(cache))))
    os.remove(os.path.join(cache, C.MARK))
    r1 = C.maybe_prune(cache, files, own, roots=roots, now=now, budget_s=0.0)
    mt = os.path.getmtime(os.path.join(cache, C.MARK))
    check('D an over-budget pass removes nothing past its budget and re-arms the marker for RETRY_S',
          r1 == 0 and set(plant) <= set(os.listdir(cache)) and abs(mt - (now - C.PRUNE_EVERY_S + C.RETRY_S)) < 2, (r1, mt - now))
    r2 = C.maybe_prune(cache, files, own, roots=roots, now=now + C.RETRY_S + 1)
    left = set(os.listdir(cache)) - {C.MARK}
    check('D prune: dead + old entries and old temps go; live, own, young, non-entry names stay',
          r2 == 3 and left == set(plant) - gone, (r2, sorted(left ^ (set(plant) - gone))))
    r3 = C.maybe_prune(cache, files, own, roots=roots, now=now + C.RETRY_S + 2)
    check('D the marker gates the next pass', r3 is None, r3)
    co = C.checkouts() or []
    names = [os.path.normcase(os.path.abspath(x)) for x in co]
    check('D checkouts() names this checkout and the main one (a .git folder; git worktree list)',
          os.path.normcase(os.path.dirname(os.path.dirname(HERE))) in names and any(os.path.isdir(os.path.join(x, '.git')) for x in co), names[:3])


def main():
    if len(sys.argv) > 3 and sys.argv[1] == '--child':
        print(child(sys.argv[2], sys.argv[3]))
        return 0
    with tempfile.TemporaryDirectory(prefix='qslice_cache_selftest_') as root:
        for name, fn in (('a', part_a), ('b', part_b), ('c', part_c), ('d', part_d)):
            d = os.path.join(root, name)
            os.makedirs(d)
            fn(d)
    print(f'qslice_cache_selftest: {len(FAILS)} failed')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
