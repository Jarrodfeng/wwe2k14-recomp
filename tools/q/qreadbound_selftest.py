r"""Selftest of S112 TOPUPBOUND (tools\q\qreadbound.py and its hooks in tools\q\qreadtopup.py and tools\q\qreadissued.classify), on a planted read store
(qread.open_rw schema) and a planted unit index (qreadbound.UNIT_OF, a fake index for the decomp blocks); the real index is not opened.

    py -I tools\q\qreadbound_selftest.py

Planted units: 30 owns 0x82000A00, 31 owns 0x82000B00 (deep-read), 32 owns 0x82000C00 (no deep reading), 34 owns 0x82000E00, 36 owns 0x82000F00;
0x82000D00 is in no unit (an orphan).
A. state, by path (qreadtopup.blocking / to_top_up): a reading naming a member of ANOTHER unit as not read (30 -> 31's, 33 -> 32's) is clear; one naming its own
   member (34) or an orphan (35) is open; a flagged reading after a top-up naming only another unit's function (37) is stuck, not open.
B. the sheet (functions, write): unit 36's reading asks for its own sub_82000F00 and 31's sub_82000B00: only its own is given; the other is listed as
   "read in unit 31" after the decomp block, never inside it.
C. coverage (qreadissued.classify): 30 (names only another unit's function) counts deep; 34 (its own) stays notread.
D. elsewhere: 33's name is an outer name (unit 32 has no deep reading); 30's is read in unit 31.
On the code before TOPUPBOUND (no qreadbound hook) A, B and C fail.
"""
import json
import os
import shutil
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qreadbound  # noqa: E402
import qreadtopup  # noqa: E402

BODY = ['    @82000F00  [listing :1]'] + ['      +%X  r3 = u32 [in_r3+%d]' % (4 * i, 16 + 4 * i) for i in range(1, 60)]
OWN = {0x82000A00: 30, 0x82000B00: 31, 0x82000C00: 32, 0x82000E00: 34, 0x82000F00: 36}


class FakeIndex:
    def unit_of(self, a):
        return OWN.get(a)

    def size(self, a):
        return 240

    def biggest(self, uid):
        return None

    def block(self, a):
        return ['  sub_%08X  0x%08X  size 240 (60 insns)' % (a, a), '  body:'] + ['  ' + b for b in BODY]


def put(c, u, purpose, when, because='+C8 store', flag=0, missing=''):
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system) values (?,?,?,?,?,?,?,?,?,?)',
              (u, purpose, 'high', because, missing, flag, 'r100correct_01', 'opus', when, 'render_x'))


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
    d = tempfile.mkdtemp(prefix='bound_st_')
    qreadtopup.CODE = (0x82000000, 0x82FFFFFF)
    qreadbound.UNIT_OF = FakeIndex().unit_of
    try:
        db = os.path.join(d, 'read.db')
        c = qread.open_rw(db)
        t0, t1 = '2026-12-01 10:00:00', '2026-12-01 12:00:00'
        put(c, 30, 'draws the panel through sub_82000B00 (not read).', t0)
        put(c, 31, 'the panel builder.', t0)
        put(c, 32, 'the row getter.', t0, because='reads rows')
        put(c, 33, 'lists the rows; sub_82000C00 (not read).', t0)
        put(c, 34, 'draws the frame; sub_82000E00 (not read).', t0)
        put(c, 35, 'draws the border; sub_82000D00 (not read).', t0)
        put(c, 36, 'draws the tail.', t0, flag=1, missing='what sub_82000B00 returns and the tail of sub_82000F00')
        put(c, 37, 'draws the tab.', t1, flag=1, missing='what sub_82000C00 returns')
        c.executescript(qreadissued.TABLE + qreadtopup.TABLE)
        for u in (30, 31, 34, 37):
            c.execute('insert into deep_issued values (?,?,?,?,?)', (u, 'deep', '2026-12-01 09:00:00', 'x', '["p:c8"]'))
        c.execute('insert into topup_issued values (?,?,?,?)', (37, '2026-12-01 11:00:00', os.path.join(d, 'gone'), json.dumps([])))
        c.commit()
        c.close()
        units = [30, 31, 32, 33, 34, 35, 36, 37]
        c = ro(db)
        try:
            # A. state
            blk = qreadtopup.blocking(c, units, stuck=True)
            got = {u: s for u, (s, _r) in blk.items()}
            check(got == {34: 'open', 35: 'open', 36: 'open', 37: 'stuck'},
                  'A state: naming another unit\'s function as not read (30 -> unit 31, 33 -> unit 32) is clear; its own member (34) or an orphan (35) is open; '
                  'a flagged reading after a top-up naming only another unit\'s function (37) is stuck', got)
            sel = qreadtopup.to_top_up(c, units)
            check([u for u, _r in sel] == [34, 35, 36], 'A to_top_up: exactly 34 35 36', [u for u, _r in sel])
            # B. the sheet
            fx = FakeIndex()
            f36 = qreadtopup.functions(c, 36, dict(sel).get(36, {'missing': '', 'listing_needed': 1, 'unit_id': 36}), fx.unit_of, fx.biggest)
            check(f36 == [(0x82000F00, 'named in missing:')], 'B functions: unit 36 gets only its own sub_82000F00, not unit 31\'s sub_82000B00', f36)
            out = os.path.join(d, 'tu01')
            qreadtopup.write(c, sel, out, index=fx, db=db)
            # C. coverage
            cl = qreadissued.classify(c)
            check(30 in cl['deep'] and 30 not in cl.get('notread', set()) and 34 in cl.get('notread', set()) and 34 not in cl['deep'],
                  'C classify: 30 (names only unit 31\'s function) is deep; 34 (names its own) is notread', {k: sorted(v) for k, v in cl.items()})
            # D. elsewhere
            deep = qreadbound.deep_units(c)
            e33 = qreadbound.elsewhere([0x82000C00], 33, deep)
            e30 = qreadbound.elsewhere([0x82000B00, 0x82000A00, 0x82000D00], 30, deep)
            check(e33 == [(0x82000C00, 32, 'outer')] and e30 == [(0x82000B00, 31, 'read')],
                  'D elsewhere: 33\'s name is outer (unit 32 has no deep reading), 30\'s is read in unit 31; own and orphan names are not elsewhere', (e33, e30))
        finally:
            c.close()
        t36 = open(os.path.join(out, '36.txt'), encoding='utf-8').read() if os.path.isfile(os.path.join(out, '36.txt')) else ''
        rest, block = qreadissued.split_sheet(t36)
        check('sub_82000B00 (read in unit 31' in rest and 'sub_82000B00 (read in' not in block and '-- sub_82000F00' in block and '-- sub_82000B00' not in block,
              'B the sheet of 36: sub_82000F00 in full; sub_82000B00 listed as read in unit 31 after the block, not given', t36[-600:])
    finally:
        qreadbound.UNIT_OF = None
        shutil.rmtree(d, ignore_errors=True)
    print('selftest %s' % ('PASSED' if not fails else 'FAILED: %d' % len(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
