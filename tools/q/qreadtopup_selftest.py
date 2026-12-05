r"""Selftest of the S112 LISTINGTOPUP lane (tools\q\qreadtopup.py, tools\q\qreadoutline.py, tools\harness\batch_topup.py and the gate hooks in
tools\harness\pilot_gate.py / batch_next.py), on a planted read store (qread.open_rw schema) and planted folders; the real index is not opened.

    py -I tools\q\qreadtopup_selftest.py

A. state: a reading with `listing needed: yes` is open; a top-up issued after it is pending; a reading stored after the top-up is clear (even if it still says yes);
   a NEW flagged reading after that is open again; `tool` readings do not count.
B. selection: the top-up lists exactly the open units; the functions are the ones `missing:` names, plus the cut ones when none named is the unit's own.
C. the sheet: a code-first sheet with the full body (no cut line), the earlier reading after the CF_FACTS line; the issue recorded (deep_issued, topup_issued).
D. gates through the real hooks: pilot_gate.verdict_from_grades and final_audit refuse while a unit is open / pending and pass once its top-up reading is stored;
   batch_next.next_run picks a tuNN top-up folder (q topup driven through qreadtopup.write), prints it with --deep and withholds the pilot's audit prompt until it is read.
E. the branch outline (qreadoutline): the rows after the last shown offset go under the cut line, capped, with the `more rows` call; no cut, no change.
Planted twins (each run of the suite with a qreadtopup.PLANT must FAIL, else the selftest fails): skip_topup (no unit is flagged: no top-up, no gate),
drop_unit (a flagged unit missing from the top-up list) and counts_as_read (S112 PARTOUTLINE: the old rule, a reading after a top-up counts as read even if
it still says yes; the new rule: open when it names a function no top-up gave, else stuck, listed apart, refused by final-audit, never re-issued).
"""
import json
import os
import shutil
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'harness'))
import qreadtopup  # noqa: E402

BODY = ['    @82000000  [listing :1]'] + ['      +%X  r3 = u32 [in_r3+%d]' % (4 * i, 16 + 4 * i) for i in range(1, 60)]


class FakeIndex:
    """unit 10 owns 0x82000100 / 0x82000200; 0x82FFFF00 belongs to unit 99"""
    own = {0x82000100: 10, 0x82000200: 10, 0x82000300: 11, 0x82000400: 12, 0x82000500: 13, 0x82FFFF00: 99}

    def unit_of(self, a):
        return self.own.get(a)

    def size(self, a):
        return 240

    def biggest(self, uid):
        return {11: 0x82000300, 12: 0x82000400, 13: 0x82000500}.get(uid)

    def block(self, a):
        return ['  sub_%08X  0x%08X  size 240 (60 insns)' % (a, a), '  body:'] + ['  ' + b for b in BODY]


def planted(d):
    import qread
    db = os.path.join(d, 'read.db')
    c = qread.open_rw(db)

    def put(u, flag, when, batch='cf01_01', missing='', model='opus', system='music_x'):
        c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system) values (?,?,?,?,?,?,?,?,?,?)',
                  (u, 'does a thing', 'medium', 'b', missing, 1 if flag else 0, batch, model, when, system))
    put(10, True, '2026-12-01 10:00:00', missing='the cut tail of sub_82000100 and what sub_82FFFF00 returns')
    put(11, True, '2026-12-01 10:00:00', missing='the cut loop body')
    put(12, False, '2026-12-01 10:00:00')
    put(12, False, '2026-12-01 11:00:00', model='tool')
    put(13, True, '2026-12-01 10:00:00', missing='what sub_82FFFF00 returns', batch='cf01_02')
    put(14, False, '2026-12-01 10:00:00', batch='cf01_02')
    c.execute('insert into system_read(system, explain, model, when_) values (?,?,?,?)', ('music_x', 'x', 'opus', '2026-12-01 09:00:00'))
    c.executescript('create table if not exists deep_issued_func(unit_id integer, func integer, issued_at text, outdir text, tokens text, frac real);')
    c.execute('insert into deep_issued_func values (11, ?, ?, ?, ?, ?)', (0x82000300, '2026-12-01 09:00:00', 'x', '[]', 0.4))
    c.commit()
    c.close()
    return db


def store_topup_reading(db, u, flag, when):
    c = sqlite3.connect(db)
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system) values (?,?,?,?,?,?,?,?,?,?)',
              (u, 'does a thing, read whole', 'high', '+C8 store', '', 1 if flag else 0, 'tu02_01', 'opus', when, 'music_x'))
    c.commit()
    c.close()


def ro(db):
    return sqlite3.connect('file:%s?mode=ro' % db.replace('\\', '/'), uri=True)


def suite(plant=None):
    """-> [failed check names] of the whole suite with qreadtopup.PLANT = plant"""
    import batch_next
    import batch_tool
    import pilot_gate
    import qreadissued
    import qreadoutline
    qreadtopup.PLANT = plant
    qreadtopup.CODE = (0x82000000, 0x82FFFFFF)      # the planted code range of named(): the real index is not opened
    import qreadbound
    qreadbound.UNIT_OF = FakeIndex().unit_of        # S112 TOPUPBOUND: the planted unit membership (the real units.s1.db is not opened)
    fails = []

    def check(ok, what, detail=''):
        if plant is None:
            print('%s  %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else '   <- %s' % (detail,)))
        if not ok:
            fails.append(what)
    d = tempfile.mkdtemp(prefix='topup_st_')
    try:
        db = planted(d)
        # A. state
        st = qreadtopup.unit_state
        r1 = [{'listing_needed': 1, 'when_': '2026-12-01 10:00:00'}]
        r2 = r1 + [{'listing_needed': 1, 'when_': '2026-12-01 12:00:00'}]
        r3 = r2 + [{'listing_needed': 1, 'when_': '2026-12-01 14:00:00'}]
        check(st(r1, []) == 'open' and st(r1, ['2026-12-01 11:00:00']) == 'pending' and st(r2, ['2026-12-01 11:00:00']) == 'stuck' and st(r3, ['2026-12-01 11:00:00']) == 'stuck'
              and st([{'listing_needed': 0, 'when_': 'x'}], []) == 'clear',
              'A state: open / pending / still yes after a top-up naming nothing new = stuck / listing no = clear')
        # S112 PARTOUTLINE (music 1276, 12818): a flagged reading after a top-up that names a function no top-up gave is OPEN (a new top-up), else stuck
        gv = [('2026-12-01 11:00:00', {0x82000100})]
        rn = r1 + [{'listing_needed': 1, 'when_': '2026-12-01 12:00:00', 'missing': 'sub_82000100 tail and the callback 0x82000999'}]
        ro_ = r1 + [{'listing_needed': 1, 'when_': '2026-12-01 12:00:00', 'missing': 'still the body of sub_82000100'}]
        check(st(rn, ['2026-12-01 11:00:00'], given=gv) == 'open' and st(ro_, ['2026-12-01 11:00:00'], given=gv) == 'stuck'
              and st(rn, ['2026-12-01 11:00:00'], given=gv + [('2026-12-01 11:30:00', {0x82000999})]) == 'stuck',
              'A state: a flagged reading after a top-up naming a function no top-up gave (0x82000999) is open; naming only given ones is stuck')
        rg = r1 + [{'listing_needed': 1, 'when_': '2026-12-01 12:00:00', 'missing': 'what the global 0x8395C874 holds (its writer)'}]
        check(st(rg, ['2026-12-01 11:00:00'], given=gv) == 'stuck'
              and qreadtopup.named('the global 0x8395C874, sub_8395C874 and the callback 0x82000999') == [0x8395C874, 0x82000999],
              'A named: a bare 0x address outside the code range (a global: 150 of 151 in the stored flagged readings) is not a function, no new top-up for it; sub_X always counts')
        check(st(r1, ['2026-12-01 10:00:00']) == 'pending' and st(r2, ['2026-12-01 10:00:00']) == 'stuck' and st(r1, ['2026-12-01 11:00:00'], live=[]) == 'open',
              'A state, ties and lost sheets: a top-up issued in the same second as the flagged reading is pending, then answered by the next reading; '
              'a pending top-up whose sheet is gone is open again (issued anew, never pending forever)')
        dr = planted(os.path.join(d, 'role'))
        cc = sqlite3.connect(dr)
        cc.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system) values (?,?,?,?,?,?,?,?,?,?)',
                   (10, 'its role', 'high', 'role', '', 0, 'role_rl02_01', 'opus', '2026-12-01 12:00:00', 'music_x'))
        cc.commit()
        cc.close()
        c = ro(dr)
        try:
            check(sorted(qreadtopup.blocking(c, [10])) == [10], 'A a ROLE reading after the flagged one does not clear it (a role sheet never asks for the listing)', qreadtopup.blocking(c, [10]))
        finally:
            c.close()
        c = ro(db)
        try:
            blk = qreadtopup.blocking(c, [10, 11, 12, 13, 14])
            check(sorted(blk) == [10, 11, 13] and all(s == 'open' for s, _r in blk.values()), 'A blocking: the flagged units 10 11 13 are open; 12 (tool reading after) and 14 are clear', blk)
            # B. selection
            sel = qreadtopup.to_top_up(c, [10, 11, 12, 13, 14])
            check([u for u, _r in sel] == [10, 11, 13], 'B the top-up lists exactly the flagged units (10 11 13)', [u for u, _r in sel])
            fx = FakeIndex()
            f10 = qreadtopup.functions(c, 10, dict(sel)[10] if 10 in dict(sel) else {'missing': ''}, fx.unit_of, fx.biggest)
            f11 = qreadtopup.functions(c, 11, dict(sel).get(11, {'missing': '', 'when_': '2026-12-01 10:00:00'}), fx.unit_of, fx.biggest)
            f13 = qreadtopup.functions(c, 13, dict(sel).get(13, {'missing': 'what sub_82FFFF00 returns', 'when_': '2026-12-01 10:00:00'}), fx.unit_of, fx.biggest)
            check([a for a, _w in f10] == [0x82000100] and [a for a, _w in f11] == [0x82000300] and [a for a, _w in f13] == [0x82000500],
                  'B functions: the named ones of the unit\'s own (unit 99\'s sub_82FFFF00 is not given: TOPUPBOUND); none named: the cut one; only a foreign one named: '
                  'the biggest (no cut recorded)', (f10, f11, f13))
            # C. the sheet
            out = os.path.join(d, 'tu_manual')
            res = qreadtopup.write(c, sel, out, index=fx, db=db)
        finally:
            c.close()
        texts = {u: open(os.path.join(out, '%d.txt' % u), encoding='utf-8').read() for u, _b, _f in res} if os.path.isdir(out) else {}
        t10 = texts.get(10, '')
        rest, block = qreadissued.split_sheet(t10)
        check(t10.startswith(qreadissued.CF_HEAD) and 'more body lines' not in t10 and '+EC  r3' in block and 'the cut tail of sub_82000100' in rest and 'the cut tail' not in block
              and os.path.isfile(os.path.join(out, 'batch_list_01')), 'C sheet: code-first, the full body in the block (no cut), the earlier reading after CF_FACTS, a batch list', t10[:300])
        c = ro(db)
        try:
            check(sorted(qreadtopup.blocking(c, [10, 11, 13])) == [10, 11, 13] and all(s == 'pending' for s, _r in qreadtopup.blocking(c, [10, 11, 13]).values())
                  and c.execute('select count(*) from deep_issued where unit_id=10').fetchone()[0] == 1,
                  'C issue recorded: deep_issued for the deep rule; the units are pending until read', qreadtopup.blocking(c, [10, 11, 13]))
            gt = qreadtopup.gate_text(qreadtopup.blocking(c, [10, 11, 13]), 'x') or ''
            check(out in gt and 'topup --units' not in gt, 'C the gate names the issued sheets\' folder for pending units (no `q topup` command: it writes only open ones)', gt)
            if os.path.isfile(os.path.join(out, '13.txt')):        # (a planted twin may have written no sheet for 13)
                os.remove(os.path.join(out, '13.txt'))
            b2 = qreadtopup.blocking(c, [10, 11, 13])
            check(b2.get(13, ('',))[0] == 'open' and b2.get(10, ('',))[0] == 'pending', 'C a pending top-up whose sheet was deleted is open again (a new top-up is picked)', b2)
        finally:
            c.close()
        # D. gates: pilot-verdict / final-audit
        pil = os.path.join(d, 'pil')
        os.makedirs(pil)
        with open(pilot_gate.fname('cf01', 'pilot_blind', pil), 'w') as fh:
            json.dump({'folder': 'cf01', 'kind': 'cf', 'batch': 'cf01_01', 'batches': ['cf01_01'], 'units': [10, 12]}, fh)
        gp = os.path.join(d, 'grades.json')
        with open(gp, 'w') as fh:
            json.dump([{'unit': 10, 'grade': 'RIGHT'}, {'unit': 12, 'grade': 'RIGHT'}], fh)
        msgs = []
        code = pilot_gate.verdict_from_grades('cf01', gp, pil, out=msgs.append, audit_db=db)
        check(code == 2 and 'REFUSED' in '\n'.join(msgs) and '10' in '\n'.join(msgs) and not os.path.exists(pilot_gate.fname('cf01', 'pilot', pil)),
              'D pilot-verdict REFUSED while a pilot unit (10, cf01_01) waits for its top-up; no verdict recorded', msgs)
        msgs = []
        code = pilot_gate.final_audit('music_x', pilot_dir=pil, db=db, out=msgs.append)
        check(code == 2 and 'REFUSED' in '\n'.join(msgs), 'D final-audit REFUSED while member units wait for their top-up', msgs)
        db3 = planted(os.path.join(d, 'nopage'))
        cc = sqlite3.connect(db3)
        cc.execute('delete from system_read')
        cc.commit()
        cc.close()
        msgs = []
        code = pilot_gate.final_audit('music_x', pilot_dir=os.path.join(d, 'pil3'), db=db3, out=msgs.append)
        check(code == 2 and 'REFUSED' in '\n'.join(msgs) and not os.path.exists(os.path.join(d, 'pil3')),
              'D final-audit REFUSED for a page with no stored text too (members = the readings\' own system:), nothing written', msgs)
        for u in (10, 11, 13):
            store_topup_reading(db, u, u == 13, '2099-01-01 00:00:00')      # 13 still says yes: read at full listing, not topped up again
        msgs = []
        code = pilot_gate.verdict_from_grades('cf01', gp, pil, out=msgs.append, audit_db=db)
        check(code == 0 and 'PASS' in '\n'.join(msgs), 'D pilot-verdict counts the grades once the top-up readings are stored', msgs)
        c = ro(db)
        try:
            check(qreadtopup.blocking(c, [10, 11, 13]) == {}, 'D a top-up reading that still says yes naming nothing new does not hold the pilot gates', qreadtopup.blocking(c, [10, 11, 13]))
            bs = qreadtopup.blocking(c, [10, 11, 13], stuck=True)
            check(list(bs) == [13] and bs[13][0] == 'stuck' and not qreadtopup.to_top_up(c, [10, 11, 13]),
                  'D stuck: 13 (still yes after its top-up, nothing new named) is listed stuck and never re-issued', bs)
        finally:
            c.close()
        msgs = []
        code = pilot_gate.final_audit('music_x', pilot_dir=os.path.join(d, 'pil5'), db=db, out=msgs.append)
        check(code == 2 and 'stuck' in '\n'.join(msgs) and '13 [' in '\n'.join(msgs), 'D final-audit REFUSED while unit 13 is stuck, naming it', msgs)
        cc = sqlite3.connect(db)
        cc.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system) values (?,?,?,?,?,?,?,?,?,?)',
                   (13, 'x', 'high', 'b', 'what the callback 0x82000600 does with it', 1, 'tu03_01', 'opus', '2099-01-02 00:00:00', 'music_x'))
        cc.commit()
        cc.close()
        c = ro(db)
        try:
            sel = qreadtopup.to_top_up(c, [13])
            f13b = qreadtopup.functions(c, 13, dict(sel)[13], FakeIndex().unit_of, FakeIndex().biggest) if sel else []
            check([u for u, _r in sel] == [13] and 0x82000600 in [a for a, _w in f13b], 'D progress: a new flag naming a function no top-up gave (0x82000600) opens a new top-up with it', (sel, f13b))
        finally:
            c.close()
        cc = sqlite3.connect(db)
        cc.executescript(qreadtopup.TABLE)        # (a planted twin may have issued no top-up yet)
        cc.execute('insert into topup_issued values (?,?,?,?)', (13, '2099-01-02 01:00:00', os.path.join(d, 'tu03'), json.dumps(['sub_82FFFF00', 'sub_82000600'])))
        cc.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system) values (?,?,?,?,?,?,?,?,?,?)',
                   (13, 'x', 'high', 'b', 'sub_82000600 again', 1, 'tu03_01', 'opus', '2099-01-03 00:00:00', 'music_x'))
        cc.commit()
        cc.close()
        c = ro(db)
        try:
            b3 = qreadtopup.blocking(c, [13], stuck=True)
            check(b3.get(13, ('',))[0] == 'stuck' and not qreadtopup.to_top_up(c, [13]), 'D no loop: naming only functions given in full makes it stuck, not a third top-up', b3)
        finally:
            c.close()
        # D. batch_next: the top-up folder and the pilot hold
        db2 = planted(os.path.join(d, 'n'))
        root, gate, pil2 = os.path.join(d, 'root'), os.path.join(d, 'gate'), os.path.join(d, 'pil2')
        for nn, us in ((1, (10, 11, 12)), (2, (13, 14)), (3, (15,)), (4, (16,))):
            os.makedirs(os.path.join(root, 'cf01'), exist_ok=True)
            for u in us:
                with open(os.path.join(root, 'cf01', '%d.txt' % u), 'w') as fh:
                    fh.write('code-first sheet (unit %d): q\n' % u)
            with open(os.path.join(root, 'cf01', 'batch_list_%02d' % nn), 'w') as fh:
                fh.write(''.join('%d.txt\tunit %d\t10 B\tx\n' % (u, u) for u in us))
        os.makedirs(gate)
        for b in ('cf01_01', 'cf01_02'):
            with open(batch_tool.verdict_path(b, gate), 'w') as fh:
                fh.write('GO\n')
        calls = []

        def fake(args):
            calls.append(list(args))
            if args[:2] == ['read', 'tool-read']:
                return 0, 'pg*: 5 member units: note-read 1, deep-read 1, tool-read 0, func-read 1, unread 0\nunread 0: 0 all-trivial or accessor (tool reading, no sheet), 0 need a sheet'
            if args[:1] == ['topup']:
                units = [int(x) for x in args[args.index('--units') + 1].split(',')]
                cc = ro(args[args.index('--db') + 1])
                try:
                    r = qreadtopup.write(cc, qreadtopup.to_top_up(cc, units), args[args.index('--out') + 1], index=FakeIndex(), db=args[args.index('--db') + 1])
                finally:
                    cc.close()
                return 0, 'sheets: %d top-up sheets' % len(r)
            return 0, 'role sheets: 0, 0 batches'

        def run_next():
            buf = []
            batch_next.next_run('pg', root, db=db2, gate_dir=gate, run=fake, with_agent=False, out=buf.append, pilot_dir=pil2, stp='T1')
            return '\n'.join(buf)
        t1 = run_next()
        tc = [a for a in calls if a[:1] == ['topup']]
        check(len(tc) == 1 and tc[0][tc[0].index('--units') + 1] == '10,11,13' and 'as batch tu02_01' in t1 and '--deep' in t1.split('as batch tu02_01')[1][:400],
              'D next: picks tu02 with exactly the flagged units of the stored batches (10,11,13) and hands it out with --deep', (tc, t1))
        check('blind audit is withheld until the top-up is read' in t1 and 'step 1 (blind)' not in t1, 'D next: the pilot audit prompt is withheld while the pilot\'s top-up is out', t1)
        t2 = run_next()
        check(len([a for a in calls if a[:1] == ['topup']]) == 1, 'D next: a second call picks no second top-up (pending)', calls)
        for u in (10, 11, 13):
            store_topup_reading(db2, u, False, '2099-01-01 00:00:00')
        t3 = run_next()
        check('step 1 (blind)' in t3 and 'withheld until the top-up' not in t3, 'D next: once the top-up is stored the pilot audit prompt is printed', t3)
        # D. the cut-depth re-pick (step c) leaves out the units waiting for their full listing: a code-first re-read stored before the top-up's would answer it unread
        db4, root4 = planted(os.path.join(d, 'c4')), os.path.join(d, 'root4')
        os.makedirs(os.path.join(root4, 'cf01'))
        for nn, us in ((1, (10, 11, 12)), (2, (13, 14))):
            for u in us:
                with open(os.path.join(root4, 'cf01', '%d.txt' % u), 'w') as fh:
                    fh.write('code-first sheet (unit %d): q\n' % u)
            with open(os.path.join(root4, 'cf01', 'batch_list_%02d' % nn), 'w') as fh:
                fh.write(''.join('%d.txt\tunit %d\t10 B\tx\n' % (u, u) for u in us))
        calls4 = []

        def fake4(args):
            calls4.append(list(args))
            if args[:2] == ['read', 'tool-read']:
                return 0, 'pg*: 5 member units: note-read 0, deep-read 0, tool-read 0, func-read 0, unread 4\nunread 4: 0 all-trivial or accessor (tool reading, no sheet), 4 need a sheet'
            return fake(args)
        batch_next.next_run('pg', root4, db=db4, gate_dir=gate, run=fake4, with_agent=False, out=lambda s: None, pilot_dir=os.path.join(d, 'pil4'), stp='T1')
        pk = [a for a in calls4 if a[:3] == ['read', 'pick', '--unread']]
        check(len(pk) == 1 and '--skip-units' in pk[0] and pk[0][pk[0].index('--skip-units') + 1] == '10,11,13',
              'D next: the code-first re-pick skips the units whose top-up is open / pending (10,11,13)', pk)
        # E. the branch outline
        sheet = '\n'.join(['-- sub_82000100 (240 B)', '  sub_82000100 header', '  body:', '    @82000100', '      +10  r3 = 1', '    if (r3 != 0) {   // +14, skips to @82000120',
                           '    ... 20 more body lines (24 in all): py tools\\q\\q.py decomp sub_82000100', '-- sub_82000200 (40 B)', '  body:', '      +4  return'])
        rows = {'sub_82000100': [{'at': '+8', 'kind': 'call', 'text': 'sub_1()', 'when': ''}] + [{'at': '+%X' % (0x18 + 4 * i), 'kind': 'store' if i % 2 else 'call',
                                                                                                 'text': 'x%d' % i, 'when': 'c%d' % i} for i in range(30)]}
        o = qreadoutline.add_outlines(sheet, rows_of=lambda fs: rows, cap=6)
        ol = o.split('\n')
        i = ol.index('    ... 20 more body lines (24 in all): py tools\\q\\q.py decomp sub_82000100')
        check(ol[i + 1].startswith('    branch outline of the cut tail (q branches sub_82000100, rows after +14') and ol[i + 2].strip().startswith('+18 call x0 when c0')
              and 'sub_1()' not in o and '(+24 more rows of the tail: py tools\\q\\q.py branches sub_82000100)' in o and ol[-1] == '      +4  return'
              and qreadoutline.add_outlines('no cut here', rows_of=lambda fs: rows) == 'no cut here' and qreadoutline.strip_outlines(o) == sheet,
              'E outline: the tail rows (after +14) under the cut line, calls first, capped with the more-rows call; a sheet without a cut is unchanged', o)
        check('no listing rows could be read' in qreadoutline.add_outlines(sheet, rows_of=lambda fs: {}), 'E outline: a function with no rows says so (the sheet is kept)')
    finally:
        qreadtopup.PLANT = None
        qreadbound.UNIT_OF = None
        shutil.rmtree(d, ignore_errors=True)
    return fails


def main():
    fails = suite()
    bad = list(fails)
    for plant, must in (('skip_topup', 'D pilot-verdict REFUSED'), ('drop_unit', 'B the top-up lists exactly'), ('counts_as_read', 'A state: a flagged reading after a top-up')):
        pf = suite(plant)
        caught = any(f.startswith(must) for f in pf)
        print('%s  planted twin %s: caught by %d check(s) (%s)' % ('ok  ' if caught else 'FAIL', plant, len(pf), '; '.join(f[:50] for f in pf[:3])))
        if not caught:
            bad.append('twin ' + plant)
    print('selftest %s' % ('PASSED' if not bad else 'FAILED: %d' % len(bad)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
