r"""S112 FACTOPEN selftest: q fact never fails because another process rebuilds or holds the library index (fact.db). 0 game runs; everything runs in
TEMP fixture roots (one doc each); the shared out\harness\index is never touched.

  R0 no index on disk: connect() builds one at once (no open rounds are spent on a file that does not exist).
  R1 (deterministic) the copy a build published beside a held fact.db is removed by ANOTHER build's publish (a newer copy) before this process opens it:
     connect() answers from the newer copy. PLANTED TWIN: the S110 connect (opens the published name as returned) fails 'unable to open database file'.
  R2 (deterministic) that copy is promoted over fact.db by ANOTHER reader's qpublish.newest before this process opens it: connect() answers from fact.db.
     PLANTED TWIN: the S110 connect fails the same way.
  R4 (deterministic, review) that copy is promoted over fact.db AFTER the open listed the copies, while an older copy is held beside it: the open re-lists
     and answers from fact.db, never from the older copy (the landed S112 open walked on down its stale list and returned the older index).
  R3 (three processes) one builder rebuilds BUILDS times with a changing doc, holding each index open across the next build (so its publishes go beside a
     held file and readers promote them), while two readers run connect + search until the builder is done (bounded by a round count, a short sleep each
     round; no busy loop, no wall-clock condition): 0 errors in every process and every reader answered. One information line: the same race with the
     S110 connect in the readers (its failures there are timing-dependent; R1 / R2 are the twins that must fail).

    py -I tools\q\qfact_race_selftest.py
"""
import json
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qfact  # noqa: E402
import qpublish  # noqa: E402

FAILS = []
BUILDS = 30           # R3: builder rebuilds
READER_ROUNDS = 3000  # R3: a reader stops at the builder's done file, or after this many rounds
CHILD_TIMEOUT_S = 300


def check(cond, msg, detail=''):
    print(('ok   ' if cond else 'FAIL ') + msg + ('' if cond or not detail else '\n     ' + str(detail)[:1500]))
    if not cond:
        FAILS.append(msg)


def old_connect(rebuild=False):
    """the S110 QREBUILD connect as it stood before S112 FACTOPEN (the planted twin): opens the name newest() / build() returned, as returned"""
    files = qfact.source_files()
    sig = qfact.signature(files)
    cur = qpublish.newest(qfact.INDEX)
    if os.path.exists(cur) and not rebuild:
        try:
            con = qfact._open(cur)
            row = con.execute("SELECT value FROM meta WHERE key = 'signature'").fetchone()
            if row and row[0] == sig:
                return con, {'rebuilt_s': None, 'note': None}
            mine = f'{qfact.INDEX}.{os.getpid()}.tmp'
            if any(t != mine and time.time() - os.path.getmtime(t) < qfact.TMP_YOUNG_S for t in qfact._tmps(qfact.INDEX)):
                return con, {'rebuilt_s': None, 'note': '(stale) another process is rebuilding the library index'}
            con.close()
        except (sqlite3.Error, OSError):
            pass
    took, served = qfact.build(qfact.INDEX, files, sig)
    return qfact._open(served), {'rebuilt_s': took, 'note': None if served == qfact.INDEX else 'beside'}


def fixture(root):
    os.makedirs(os.path.join(root, 'docs', 'formats'), exist_ok=True)
    write_doc(root, 0)
    qfact.use_root(root)


def write_doc(root, i):
    with open(os.path.join(root, 'docs', 'formats', 'zq.md'), 'w', encoding='utf-8') as f:
        f.write(f'# Zq\n\nthe zqwidget format, version {i}' + ' x' * i + '\n')


def signature_of(con):
    return con.execute("SELECT value FROM meta WHERE key = 'signature'").fetchone()[0]


def racing_publish(mode, hold):
    """-> a stand-in for qpublish.publish that, the first time a build's copy goes beside the held fact.db, does what ANOTHER process can do before the
    builder opens that copy: 'newer' = another build publishes a newer copy (publish removes the older one), 'promote' = the holder lets go and
    another reader's newest() renames the copy over fact.db"""
    real = qpublish.publish
    fired = []

    def publish(tmp, path):
        got = real(tmp, path)
        if got != path and not fired:
            fired.append(got)
            if mode == 'newer':
                t2 = f'{path}.{os.getpid() + 1}.tmp'
                shutil.copyfile(got, t2)
                time.sleep(0.05)        # the other build publishes later: its copy gets a later time_ns name (the clock is coarse)
                fired.append(real(t2, path))
            else:
                hold[0].close()
                qpublish.newest(path)
        return got
    return publish, fired


def case_twin(tmp, mode, tag):
    for which, fn in (('S110 connect (planted twin)', old_connect), ('connect', qfact.connect)):
        root = os.path.join(tmp, f'{mode}_{"old" if fn is old_connect else "new"}')
        fixture(root)
        con, _ = qfact.connect()
        con.close()
        hold = [qfact._open(qfact.INDEX)]
        hold[0].execute('SELECT COUNT(*) FROM chunks').fetchone()
        write_doc(root, 7)
        want = qfact.signature(qfact.source_files())
        stand_in, fired = racing_publish(mode, hold)
        saved = qpublish.publish
        qpublish.publish = stand_in
        err, got_sig, hits = None, None, []
        try:
            c2, _ = fn()
            got_sig = signature_of(c2)
            hits = qfact.search(c2, ['version'], 5, None)['hits']
            c2.close()
        except (sqlite3.Error, OSError) as e:
            err = e
        finally:
            qpublish.publish = saved
            try:
                hold[0].close()
            except sqlite3.Error:
                pass
        if fn is old_connect:
            check(err is not None and 'unable to open database file' in str(err) and len(fired) >= 1,
                  f'{tag} PLANTED TWIN: the {which} fails when the published copy is {"replaced by a newer one" if mode == "newer" else "promoted over fact.db"} '
                  f'before it opens it', (err, fired))
        else:
            check(err is None and got_sig == want and len(hits) == 1 and len(fired) >= 1,
                  f'{tag} {which} answers from the {"newer copy" if mode == "newer" else "promoted fact.db"} when the copy it published is '
                  f'{"replaced by another build" if mode == "newer" else "renamed by another reader"} before it opens it', (err, got_sig == want, hits, fired))


def case_r4(tmp):
    """R4 (deterministic, review of S112 FACTOPEN) the copy this build published is promoted over fact.db by another reader AFTER the open listed the copies
    and before it opens it, while an OLDER copy (an earlier build's, held by a third reader) still sits beside it: the open must re-list and answer from
    fact.db (the new data), never walk on down its stale list to the older copy. Before the review fix it returned the older copy's index."""
    root = os.path.join(tmp, 'r4')
    fixture(root)
    con, _ = qfact.connect()
    con.close()
    hold_x = qfact._open(qfact.INDEX)               # reader X holds fact.db: every build goes beside it
    hold_x.execute('SELECT COUNT(*) FROM chunks').fetchone()
    write_doc(root, 1)
    _, older = qfact.build(qfact.INDEX)
    hold_y = qfact._open(older)                     # reader Y holds the older copy, so no publish / newest can remove it
    hold_y.execute('SELECT COUNT(*) FROM chunks').fetchone()
    time.sleep(0.05)
    write_doc(root, 7)
    want = qfact.signature(qfact.source_files())
    real_open = qfact._open
    fired = []

    def racing_open(p):
        if not fired and '.pending-' in p and p != older:
            fired.append(p)                         # between the open's list and its open: X lets go, another reader's newest() promotes this copy
            hold_x.close()
            fired.append(qpublish.newest(qfact.INDEX))
        return real_open(p)
    qfact._open = racing_open
    err, got_sig = None, None
    try:
        c2, _ = qfact.connect()
        got_sig = signature_of(c2)
        c2.close()
    except (sqlite3.Error, OSError) as e:
        err = e
    finally:
        qfact._open = real_open
        for h in (hold_x, hold_y):
            try:
                h.close()
            except sqlite3.Error:
                pass
    check(err is None and got_sig == want and len(fired) == 2 and fired[1] == qfact.INDEX,
          'R4 a copy promoted over fact.db between the open\'s list and its open, an older copy held beside it: the open re-lists and answers from '
          'fact.db, never from the older copy', (err, got_sig == want, fired))


def case_r0(tmp):
    root = os.path.join(tmp, 'r0')
    fixture(root)
    none, why = qfact._open_newest()
    con, info = qfact.connect()
    con.close()
    check(none is None and why == 'no library index on disk' and info['rebuilt_s'] is not None and os.path.exists(qfact.INDEX),
          'R0 no index on disk: the open answers "none" at once (no rounds) and connect builds one', (none, why, info))


def child(cmd, *args):
    return subprocess.Popen([sys.executable, '-I', os.path.abspath(__file__), cmd] + [str(a) for a in args],
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


def collect(p):
    try:
        out, err = p.communicate(timeout=CHILD_TIMEOUT_S)
    except subprocess.TimeoutExpired:
        p.kill()
        out, err = p.communicate()
        return {'errors': ['timed out'], 'stderr': err[-800:]}
    try:
        return json.loads(out.strip().splitlines()[-1])
    except (ValueError, IndexError):
        return {'errors': [f'no result (exit {p.returncode})'], 'stderr': (err or '')[-800:]}


def race(tmp, old):
    root = os.path.join(tmp, 'race_old' if old else 'race_new')
    fixture(root)
    con, _ = qfact.connect()
    con.close()
    done = os.path.join(root, 'builder.done')
    readers = [child('--_reader', root, done, int(old)) for _ in range(2)]
    builder = child('--_builder', root, done, BUILDS)
    b = collect(builder)
    rs = [collect(r) for r in readers]
    return b, rs


def case_r3(tmp):
    b, rs = race(tmp, old=False)
    check(not b.get('errors') and b.get('built') == BUILDS and all(not r.get('errors') and r.get('ok', 0) > 0 for r in rs),
          f'R3 two readers query while a builder rebuilds {BUILDS} times holding each index across the next: 0 errors anywhere, every reader answered '
          f'({[r.get("ok") for r in rs]} answers, {sum(r.get("beside", 0) for r in rs)} from a copy beside the held file)', (b, rs))
    b, rs = race(tmp, old=True)
    n = sum(len(r.get('errors', [])) for r in rs)
    print(f'info R3 with the S110 connect in the readers: {n} failed lookups of {n + sum(r.get("ok", 0) for r in rs)} '
          f'({sorted(set(e for r in rs for e in r.get("errors", [])))[:3]})')


def builder_main(root, done, n):
    qfact.use_root(root)
    errs, held, built = [], None, 0
    for i in range(1, int(n) + 1):
        write_doc(root, i)
        try:
            con, _ = qfact.connect(True)
            con.execute('SELECT COUNT(*) FROM chunks').fetchone()
            built += 1
        except (sqlite3.Error, OSError) as e:
            errs.append(repr(e))
            continue
        if held is not None:
            held.close()
        held = con
        time.sleep(0.02)
    if held is not None:
        held.close()
    with open(done, 'w') as f:
        f.write('done')
    print(json.dumps({'errors': errs, 'built': built}))
    return 0


def reader_main(root, done, old):
    qfact.use_root(root)
    fn = old_connect if old == '1' else qfact.connect
    errs, ok, beside = [], 0, 0
    for _ in range(READER_ROUNDS):
        if os.path.exists(done):
            break
        try:
            con, info = fn()
            qfact.search(con, ['zqwidget'], 3, None)
            con.close()
            ok += 1
            beside += 1 if info.get('note') and 'beside' in info['note'] else 0
        except (sqlite3.Error, OSError) as e:
            errs.append(str(e))
        time.sleep(0.01)
    print(json.dumps({'errors': errs, 'ok': ok, 'beside': beside}))
    return 0


def main():
    if len(sys.argv) > 4 and sys.argv[1] == '--_builder':
        return builder_main(*sys.argv[2:5])
    if len(sys.argv) > 4 and sys.argv[1] == '--_reader':
        return reader_main(*sys.argv[2:5])
    tmp = tempfile.mkdtemp(prefix='qfactrace_')
    saved = (qfact.ROOT, qfact.INDEX)
    try:
        case_r0(tmp)
        case_twin(tmp, 'newer', 'R1')
        case_twin(tmp, 'promote', 'R2')
        case_r4(tmp)
        case_r3(tmp)
    finally:
        qfact.ROOT, qfact.INDEX = saved
        shutil.rmtree(tmp, ignore_errors=True)
    print(f'qfact race selftest: {"FAIL (" + str(len(FAILS)) + ")" if FAILS else "OK"}')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
