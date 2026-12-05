r"""Selftest of S112 TOPUPNOTREAD (tools\q\qnotread.py and its hooks in tools\q\qreadtopup.py and tools\q\qreadissued.classify), on a planted read store
(qread.open_rw schema); the real index is not opened (a fake index gives the decomp blocks).

    py -I tools\q\qnotread_selftest.py

A. the shapes the RENDER100 readings use (qnotread.names): a list before `(not read)`, `/` lists, hex-suffix shorthand, bare addresses, range ends, the marker
   inside a parenthesis, `Not read: ...` after it, cluster lists; `not ready`, `does not read` and a sentence naming no function give none.
B. by path (q topup's own calls: to_top_up, functions, write): a reading that says `listing needed: no` and names one `sub_X (not read)` is selected and the sheet
   lists that function marked `named not read`; a clean `listing needed: no` reading is not selected.
C. rounds: once the top-up is out the unit is pending; a later reading that still names only the given function is stuck (never re-issued); one naming a new
   function is open again and its sheet sends only the new one.
D. coverage (qreadissued.classify): a best reading that names a function it did not read is listed `notread`, not `deep`, though it cites the sheet's code.
On the code before TOPUPNOTREAD (no qnotread hook) B, C and D fail.
"""
import os
import shutil
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qnotread  # noqa: E402
import qreadtopup  # noqa: E402

BODY = ['    @82000700  [listing :1]'] + ['      +%X  r3 = u32 [in_r3+%d]' % (4 * i, 16 + 4 * i) for i in range(1, 60)]


class FakeIndex:
    own = {0x82000700: 20, 0x82000800: 20, 0x82000900: 21}

    def unit_of(self, a):
        return self.own.get(a)

    def size(self, a):
        return 240

    def biggest(self, uid):
        return {20: 0x82000900}.get(uid)

    def block(self, a):
        return ['  sub_%08X  0x%08X  size 240 (60 insns)' % (a, a), '  body:'] + ['  ' + b for b in BODY]


def put(db, u, purpose, when, because='b', conf='medium', flag=0, batch='r100correct_01'):
    c = sqlite3.connect(db)
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system) values (?,?,?,?,?,?,?,?,?,?)',
              (u, purpose, conf, because, '', flag, batch, 'opus', when, 'render_x'))
    c.commit()
    c.close()


def ro(db):
    return sqlite3.connect('file:%s?mode=ro' % db.replace('\\', '/'), uri=True)


def main():
    import qread
    import qreadissued
    fails = []

    def check(ok, what, detail=''):
        print('%s  %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else '   <- %s' % (detail,)))
        if not ok:
            fails.append(what)

    def hx(text):
        return ['%08X' % a for a in qnotread.names(text)]
    # A. shapes
    cases = [
        ('cluster 1 sub_8296D730 small helpers; sub_8296D780, sub_8296D808, sub_8296DDF8 (not read) / Cluster 2', ['8296D780', '8296D808', '8296DDF8']),
        ('sub_8231C468 / sub_8231C4D0 (not read); sub_8231C618 reads it', ['8231C468', '8231C4D0']),
        ('sub_826F86D0 tests it; sub_826F88C0, sub_826F8EB0, sub_826F8F10 not read / Cluster 2', ['826F88C0', '826F8EB0', '826F8F10']),
        ('the layout; sub_8284B700, BDC8, BF98 (not read) / Alone', ['8284B700', '8284BDC8', '8284BF98']),
        ('sub_82250688 / 822515B0 / 82251600 are component-by-tag getters (not read beyond their rows).', ['82250688', '822515B0', '82251600']),
        ('stops. || cluster 7 sub_8234FB58..sub_8234FEA8 (not read). || cluster 8', ['8234FB58', '8234FEA8']),
        ('the tick. sub_827D5808 (vt 0x820337C4 slot +4, not read; db name x)', ['827D5808']),
        ('lerps / cluster 7 (sub_82403430..sub_82403AE8, not read beyond rows): moves', ['82403430', '82403AE8']),
        ('calls sub_82271A80. Not read: sub_82270DB8, sub_82270E58.', ['82270DB8', '82270E58']),
        ('cluster 1 sub_8234E478..sub_8234E4F8, cluster 2 sub_8234E958/sub_8234EB60 (not read): walkers', ['8234E478', '8234E4F8', '8234E958', '8234EB60']),
        ('waits while sub_8234E448 says not ready; sub_8234E500 does not read +8; others (not read); the 184 alone functions not read', []),
    ]
    bad = [(t, hx(t), want) for t, want in cases if hx(t) != want]
    check(not bad, 'A shapes: %d stored-reading shapes give exactly their named functions (and none for not ready / does not read / no name)' % len(cases), bad)
    check(qnotread.of_reading({'purpose': 'x', 'because': 'y; sub_82000700 (not read)', 'missing': 'what sub_82000800 does (not read)'}) == [0x82000700, 0x82000800],
          'A of_reading: purpose, because and missing are all read')
    d = tempfile.mkdtemp(prefix='notread_st_')
    qreadtopup.CODE = (0x82000000, 0x82FFFFFF)
    import qreadbound
    qreadbound.UNIT_OF = FakeIndex().unit_of        # S112 TOPUPBOUND: the planted unit membership (the real units.s1.db is not opened)
    try:
        db = os.path.join(d, 'read.db')
        qread.open_rw(db).close()
        put(db, 20, 'draws the panel through sub_82000900; sub_82000700 (not read).', '2026-12-01 10:00:00')
        put(db, 21, 'draws the panel through sub_82000900.', '2026-12-01 10:00:00')
        # B. by path
        c = ro(db)
        try:
            sel = qreadtopup.to_top_up(c, [20, 21])
            fx = FakeIndex()
            f20 = qreadtopup.functions(c, 20, dict(sel)[20], fx.unit_of, fx.biggest) if 20 in dict(sel) else []
            check([u for u, _r in sel] == [20], 'B selected: the `listing needed: no` reading naming sub_82000700 (not read) is open; the clean one is not', [u for u, _r in sel])
            check(f20 == [(0x82000700, 'named not read')], 'B functions: only sub_82000700, marked `named not read` (no cut / biggest fallback for a listing-no reading)', f20)
            out = os.path.join(d, 'tu01')
            res = qreadtopup.write(c, sel, out, index=fx, db=db)
        finally:
            c.close()
        t20 = open(os.path.join(out, '20.txt'), encoding='utf-8').read() if os.path.isfile(os.path.join(out, '20.txt')) else ''
        check([u for u, _b, _f in res] == [20] and 'sub_82000700 (named not read)' in t20 and '+EC  r3' in t20,
              'B the sheet: unit 20 alone, sub_82000700 in full, marked `named not read`', t20[:300])
        # C. rounds
        c = ro(db)
        try:
            b1 = qreadtopup.blocking(c, [20, 21])
            check({u: s for u, (s, _r) in b1.items()} == {20: 'pending'}, 'C the issued top-up holds unit 20 pending', b1)
        finally:
            c.close()
        put(db, 20, 'draws the panel; sub_82000700 (not read).', '2099-01-01 00:00:00', because='+C8 store')
        c = ro(db)
        try:
            b2 = qreadtopup.blocking(c, [20], stuck=True)
            check(b2.get(20, ('',))[0] == 'stuck' and not qreadtopup.to_top_up(c, [20]) and b2[20][1].get('named') == [0x82000700],
                  'C a later reading naming only the given function again is stuck, never re-issued', b2)
        finally:
            c.close()
        put(db, 20, 'draws the panel; sub_82000700 reads +8; sub_82000800 (not read).', '2099-01-02 00:00:00', because='+C8 store', conf='high')
        c = ro(db)
        try:
            sel = qreadtopup.to_top_up(c, [20])
            f3 = qreadtopup.functions(c, 20, dict(sel)[20], FakeIndex().unit_of, FakeIndex().biggest) if sel else []
            check([u for u, _r in sel] == [20] and f3 == [(0x82000800, 'named not read')], 'C a new not-read name opens a new round with only that function', (sel, f3))
            # D. coverage
            cl = qreadissued.classify(c)
            check(20 in cl.get('notread', set()) and 20 not in cl['deep'], 'D classify: the best reading names sub_82000800 (not read): notread, not deep',
                  {k: sorted(v) for k, v in cl.items()})
        finally:
            c.close()
        cw = sqlite3.connect(db)
        cw.executescript(qreadissued.TABLE)       # (the old code issued no top-up: no table yet)
        cw.execute('insert into deep_issued values (?,?,?,?,?)', (21, 'deep', '2026-12-01 09:00:00', 'x', '["p:c8"]'))
        cw.execute('update unit_read set because=?, confidence=? where unit_id=21', ('+C8 store', 'high'))
        cw.commit()
        cw.close()
        c = ro(db)
        try:
            cl = qreadissued.classify(c)
            check(21 in cl['deep'] and 21 not in cl.get('notread', set()), 'D control: a clean reading citing the sheet stays deep', {k: sorted(v) for k, v in cl.items()})
        finally:
            c.close()
    finally:
        qreadbound.UNIT_OF = None
        shutil.rmtree(d, ignore_errors=True)
    print('selftest %s' % ('PASSED' if not fails else 'FAILED: %d' % len(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
