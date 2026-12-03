r"""S112 NEWESTOPEN selftest: qpublish.open_ro opens the newest complete copy of an index file and answers a name that vanishes between the listing
and the open with the next copy. 0 game runs; everything in a TEMP folder.

  1  a reader holds `db` open (so a waiting copy cannot be promoted over it): copies() lists [pending, db]; the pending copy is removed in the gap
     between newest() and the open. PLANTED TWIN: the old way (sqlite3.connect of the name newest() returned, after it vanished) FAILS with
     'unable to open database file'; open_ro answers from the next copy (the old file, whole).
  2  no copy on disk at all -> None (the caller says 'no index'), no wait.
  3  nothing vanishes: open_ro returns the NEWEST copy's data (the pending one), and its handle keeps that file from being removed.
  4  (review) the newest copy is promoted over `db` by ANOTHER reader after open_ro listed the copies and before it opens it, while an OLDER copy is
     held beside it: open_ro re-lists and answers from `db` (the new data), never walks on down its stale list to the older copy (the landed loop did).
  5  (review) q route: Router.cached opens the newest complete route index AFTER ensure_index's check, so a copy another reader promotes in that gap
     is answered (the landed code reopened the name ensure_index returned, the open failed and q route said 'no route index').

      py -I tools\q\qpublish_openro_selftest.py
"""
import os
import shutil
import sqlite3
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qpublish  # noqa: E402

FAILS = []


def check(cond, msg, detail=''):
    print(('ok   ' if cond else 'FAIL ') + msg + ('' if cond or not detail else '\n     ' + str(detail)[:1500]))
    if not cond:
        FAILS.append(msg)


def make(path, tag):
    con = sqlite3.connect(path)
    con.execute('CREATE TABLE meta (key TEXT, value TEXT)')
    con.execute('INSERT INTO meta VALUES (?, ?)', ('tag', tag))
    con.commit()
    con.close()


def tag_of(con):
    return con.execute("SELECT value FROM meta WHERE key = 'tag'").fetchone()[0]


def fixture(tmp, name):
    """db holding 'old' (held open by the returned reader) and a newer pending copy holding 'new'"""
    db = os.path.join(tmp, name)
    make(db, 'old')
    held = sqlite3.connect(f'file:{db}?mode=ro', uri=True)
    held.execute('SELECT count(*) FROM meta').fetchone()
    tmp_new = db + '.1.tmp'
    make(tmp_new, 'new')
    pend = qpublish.publish(tmp_new, db)
    return db, held, pend


def vanishing(victim):
    """a connect that removes `victim` first (another process renamed or removed it after the listing), then opens like sqlite3.connect"""
    state = {'done': False}

    def connect(target, **kw):
        if not state['done'] and victim.replace('\\', '/') in target:
            state['done'] = True
            os.remove(victim)
        return sqlite3.connect(target, **kw)
    return connect, state


def ro(p):
    c = sqlite3.connect('file:%s?mode=ro' % p.replace('\\', '/'), uri=True)
    c.execute('SELECT count(*) FROM sqlite_master').fetchone()
    return c


def case_promoted_after_listing(tmp):
    """4 (review): db 'old' held by reader X; an older pending copy 'mid' held by reader Y; the newest pending copy 'new'. open_ro lists
    [new, mid, db]; between that list and the open of `new`, X lets go and another reader's newest() promotes `new` over db. The open of `new`
    fails (gone); the answer must be db ('new'), not `mid`."""
    db = os.path.join(tmp, 'd.db')
    make(db, 'old')
    hold_x = ro(db)
    t = db + '.1.tmp'
    make(t, 'mid')
    mid = qpublish.publish(t, db)
    hold_y = ro(mid)
    time.sleep(0.05)
    t = db + '.2.tmp'
    make(t, 'new')
    new = qpublish.publish(t, db)
    check(mid != db and new != db and mid != new and os.path.exists(mid) and os.path.exists(new),
          '4 setup: two copies wait beside the held db, the older one held too', (mid, new))
    fired = []

    def racing(target, **kw):
        if not fired and new.replace('\\', '/') in target:
            hold_x.close()
            fired.append(qpublish.newest(db))     # another reader: promotes `new` over db (nobody holds db now)
        return sqlite3.connect(target, **kw)
    con, err = None, None
    try:
        con = qpublish.open_ro(db, connect=racing)
    except sqlite3.Error as e:
        err = e
    got = con and tag_of(con)
    check(err is None and fired == [db] and got == 'new',
          '4 a copy promoted over db between the listing and the open, an older copy held beside it: open_ro answers the new data, never the older copy',
          (err, fired, got))
    for h in (con, hold_x, hold_y):
        if h is not None:
            h.close()


def case_route_gap(tmp):
    """5 (review): q route. route.s1.db (signature SIG) is held by a reader, a newer copy with the same signature waits beside it; ensure_index checks
    that copy; in the gap before Router.cached opens the index, the holder lets go and another reader's newest() promotes the copy over route.s1.db.
    Router.cached must still give a Router (the landed code reopened the gone name and q route answered 'no route index')."""
    import qroute
    rdb = os.path.join(tmp, 'route.s1.db')

    def mkroute(p):
        c = sqlite3.connect(p)
        qroute._fill(c, [], {}, set(), {}, {}, 'SIG')
        c.close()
    mkroute(rdb)
    hold = ro(rdb)
    t = rdb + '.1.tmp'
    mkroute(t)
    pend = qpublish.publish(t, rdb)
    check(pend != rdb and os.path.exists(pend), '5 setup: the newer route index waits beside the held one', pend)
    saved = (qroute.index_path, qroute.signature, qroute.ensure_index)
    real_ensure = qroute.ensure_index
    gap = []

    def ensure_then_promote(rebuild=False):
        r = real_ensure(rebuild)
        hold.close()
        gap.append(qpublish.newest(rdb))          # another reader promotes the copy the check just read
        return r
    qroute.index_path, qroute.signature, qroute.ensure_index = (lambda: rdb), (lambda: 'SIG'), ensure_then_promote
    try:
        r = qroute.Router.cached()
    finally:
        qroute.index_path, qroute.signature, qroute.ensure_index = saved
        hold.close()
    check(r is not None and gap == [rdb], '5 q route: a copy promoted between ensure_index and the open still gives a Router', (r, gap))
    if r is not None:
        r.con.close()


def main():
    tmp = tempfile.mkdtemp(prefix='qopenro_')
    try:
        # 1: the vanishing name
        db, held, pend = fixture(tmp, 'a.db')
        check(pend != db and os.path.exists(pend), '1 setup: the held file refused the publish, the new file waits beside it', pend)
        got = qpublish.newest(db)
        check(got == pend, '1 setup: newest() names the waiting copy', got)
        os.remove(got)                                  # the gap: another process takes the name away
        old_way = None
        try:
            sqlite3.connect('file:%s?mode=ro' % got.replace('\\', '/'), uri=True)
        except sqlite3.OperationalError as e:
            old_way = str(e)
        check(old_way is not None and 'unable to open' in old_way, '1 PLANTED TWIN: the old way (open the name newest() returned) fails', old_way)
        held.close()

        db, held, pend = fixture(tmp, 'b.db')
        connect, state = vanishing(pend)
        con = qpublish.open_ro(db, connect=connect)
        check(state['done'], '1 the newest copy vanished in the gap (planted)')
        check(con is not None and tag_of(con) == 'old', '1 open_ro answers from the next complete copy (the old file, whole)', con and tag_of(con))
        if con is not None:
            con.close()
        held.close()

        # 2: no copy on disk
        check(qpublish.open_ro(os.path.join(tmp, 'none.db')) is None, '2 no copy on disk -> None')

        # 3: nothing vanishes -> the newest data, and the handle holds the file
        db, held, pend = fixture(tmp, 'c.db')
        con = qpublish.open_ro(db)
        check(con is not None and tag_of(con) == 'new', '3 open_ro reads the NEWEST copy', con and tag_of(con))
        removed = qpublish._remove(pend)
        check(not removed and os.path.exists(pend), '3 the open handle keeps the file from being removed under the first query')
        con.close()
        held.close()

        case_promoted_after_listing(tmp)
        case_route_gap(tmp)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print(f'qpublish open_ro selftest: {"FAIL (" + str(len(FAILS)) + ")" if FAILS else "OK"}')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
