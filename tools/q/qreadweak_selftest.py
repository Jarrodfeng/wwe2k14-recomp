"""Selftest of qreadweak (S111 lane DEEPEN): q read pick --weak.

    py -I tools/q/qreadweak_selftest.py

Planted page render100_a: unit 1 low, no claim (selected); unit 2 low with a live [C] claim (not); unit 3 high (not); unit 4 high confidence but
system `unknown` (selected); unit 5 low with only an [L] claim (selected); unit 6 low, its [C] claim superseded (selected). Page ui holds low unit 7
(wrong prefix: not). Unit 8 is a member but never read (not). A weaker re-read of unit 3 does not make it weak (best reading wins).
"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qclaimview  # noqa: E402
import qread  # noqa: E402
import qreadweak  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


def add(c, unit, conf, system='render100_a', model='opus-5.5', when='2026-11-28 10:00:00'):
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun) values (?,?,?,?,?,?,?,?,?,?,?)',
              (unit, 'purpose of %d' % unit, conf, 'b', 'm', 0, 'x', model, when, system, ''))


def main():
    tmp = tempfile.mkdtemp(prefix='qreadweak_t')
    db = os.path.join(tmp, 'read.s2.db')
    c = qread.open_rw(db)
    add(c, 1, 'low')
    add(c, 2, 'low')
    add(c, 3, 'high')
    add(c, 3, 'low', when='2026-11-28 11:00:00', model='haiku')
    add(c, 4, 'high', system='unknown')
    add(c, 5, 'low')
    add(c, 6, 'low')
    add(c, 7, 'low', system='ui')
    c.execute("insert into system_read(system,explain,model,when_) values ('render100_a','page a','opus','2026-11-28')")
    c.execute("insert into system_read(system,explain,model,when_) values ('ui','the ui page','opus','2026-11-28')")
    c.execute('create table if not exists system_unit(system text, unit_id integer, via text)')
    c.execute("insert into system_unit(system,unit_id,via) values ('render100_a',8,'depth 1')")
    c.execute("insert into system_unit(system,unit_id,via) values ('render100_a',4,'depth 1')")
    c.commit()
    c.close()
    old = qread.READ_DB
    qread.READ_DB = db
    unit_of = lambda a: a >> 8      # noqa: E731  (function 0x200 -> unit 2)
    rows = [{'mark': 'C', 'function': '0x00000200', 'note': 'docs/research/s111/N1.md', 'claim': 'x'},
            {'mark': 'L', 'function': '0x00000500', 'note': 'docs/research/s111/N1.md', 'claim': 'x'},
            {'mark': 'C', 'function': '0x00000600', 'note': 'docs/research/s111/OLD.md', 'claim': 'x'},
            {'mark': 'L', 'function': '0x00000600', 'note': 'docs/research/s111/NEW.md', 'claim': 'y', 'supersedes': 'OLD +0x0'}]
    try:
        rc = qread.open_ro(db)
        per, allu = qreadweak.select(rc, 'render100', rows, unit_of)
        check(allu == [1, 4, 5, 6], 'selected: low no claim (1), unknown system (4), low with an [L] claim only (5), low whose [C] is superseded (6) (got %s)' % allu)
        check(2 not in allu, 'a low unit with a live [C] claim is not selected')
        check(3 not in allu, 'a high unit is not selected, a weaker re-read does not weaken it')
        check(7 not in allu and 8 not in allu, 'other page prefix and never-read member are not selected')
        check(list(per) == ['render100_a'], 'per-page map holds only the matching page')
        check(qreadweak.select(rc, 'ui', rows, unit_of)[1] == [7], 'prefix ui selects its own weak unit')
        rc.close()
    finally:
        qread.READ_DB = old
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
