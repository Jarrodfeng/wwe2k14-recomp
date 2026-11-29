"""Selftest of qreadunits (S111 lane PICKUNITS): q read pick --units / --no-page.

    py -I tools/q/qreadunits_selftest.py

Planted store: unit 10 (system other), unit 20 (a stored page `ui`), unit 30 (a stored page, via a bundle's members), unit 40 empty system.
Unit 50 is never read. The sheet part needs the real index and is skipped without one.
"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qnames  # noqa: E402
import qread  # noqa: E402
import qreadunits  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


def add(c, unit, system):
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun) values (?,?,?,?,?,?,?,?,?,?,?)',
              (unit, 'purpose of %d' % unit, 'high', 'b', 'm', 0, 'x', 'opus-5.5', '2026-11-28 10:00:00', system, ''))


def main():
    tmp = tempfile.mkdtemp(prefix='qreadunits_t')
    db = os.path.join(tmp, 'read.s2.db')
    c = qread.open_rw(db)
    add(c, 10, 'other')
    add(c, 20, 'ui')
    add(c, 30, '')
    add(c, 40, 'unknown')
    c.execute("insert into system_read(system,explain,model,when_) values ('ui','the ui page','opus','2026-11-28')")
    c.execute("insert into system_read(system,explain,model,when_) values ('crowd','the crowd page','opus','2026-11-28')")
    c.execute('create table if not exists system_unit(system text, unit_id integer, via text)')
    c.execute("insert into system_unit(system,unit_id,via) values ('crowd',30,'depth 1')")
    c.commit()
    c.close()
    old = qread.READ_DB
    qread.READ_DB = db
    try:
        rc = qread.open_ro(db)
        sel = qreadunits.select(rc, None, True)
        check([u for u, _w in sel] == [10, 40], '--no-page: only the units whose reading names no page (other, unknown); not ui, not a bundle member, not the unread 50 (got %s)' % sel)
        check([u for u, _w in qreadunits.select(rc, [20, 50], False)] == [20, 50], '--units: exactly the named units, in order')
        check(qreadunits.parse_units('7, 8 9,7') == [7, 8, 9], 'parse_units: comma / space list, duplicates dropped')
        lf = os.path.join(tmp, 'u.txt')
        with open(lf, 'w') as fh:
            fh.write('# units\n10 20 # two\n30\n')
        check(qreadunits.parse_units('@' + lf) == [10, 20, 30], 'parse_units: @FILE with comments')
        try:
            qreadunits.parse_units('1,x')
            check(False, 'parse_units: a bad id is refused')
        except ValueError:
            check(True, 'parse_units: a bad id is refused')
        rc.close()
        if not os.path.exists(qnames.INDEX_DB):
            print('SKIP  sheet part (no index)')
        else:
            import qsheet
            out = os.path.join(tmp, 'sheets')
            ctx = qsheet.Ctx()
            # a real unit id of the index is needed: take the first unit of the units db
            import qunits
            un = qunits.open_units()
            uid = un.execute('select unit_id from unit order by unit_id limit 1').fetchone()[0]
            un.close()
            w = qread.open_rw(db)
            add(w, uid, 'other')
            w.commit()
            w.close()
            res = qreadunits.write([(uid, 'named')], out, ctx)
            txt = open(os.path.join(out, '%d.txt' % uid), encoding='utf-8').read()
            check(res and any(l.startswith('read: purpose of %d' % uid) for l in txt.splitlines()) and os.path.exists(os.path.join(out, 'batch.txt')),
                  'the sheet of a named read unit carries its read: line; batch.txt written')
            lst = os.path.join(out, 'batch_list_01')        # S112 BATCHSPLIT: every pick mode writes the split lists too
            check(os.path.exists(lst) and open(lst, encoding='utf-8').read().startswith('%d.txt\t' % uid), 'batch_list_01 written next to batch.txt (qbatches)')
    finally:
        qread.READ_DB = old
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
