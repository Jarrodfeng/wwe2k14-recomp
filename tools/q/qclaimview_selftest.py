"""Selftest of qclaimview (S111 CLAIMSINMAP): a PLANTED claim in a PLANTED unit reaches `q read unit`, `q read system`, `q brief`, `q fn`; a superseded row is hidden;
a page older than a claim says so. 0 game runs; temp stores only.

  py -I tools\\q\\qclaimview_selftest.py            all cases (exit 0 = all pass)
  py -I tools\\q\\qclaimview_selftest.py --plant    the planted twin: superseded rows are NOT hidden -> the hidden-row checks must FAIL (exit 1)
"""
import os
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qbrief  # noqa: E402
import qclaimview as cv  # noqa: E402
import qread  # noqa: E402
import qreadsys  # noqa: E402

fails = []


def ck(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name)
    if not ok:
        fails.append(name)
        if detail:
            print('     ' + str(detail)[:400])


def row(addr, mark, claim, note, date, **kw):
    r = {'address': '0x%08X' % addr, 'function': '0x%08X' % addr, 'offset': '0x0', 'mark': mark, 'claim': claim, 'evidence': 'x',
         'note': 'docs/research/s111/%s.md' % note, 'file': 'claims/s111_%s.json' % note, '_date': date}
    r.update(kw)
    return r


if '--plant' in sys.argv:
    cv.PLANT = 'show_superseded'

OLD = row(0x82000100, 'C', 'old truth: the road is the save-copy', 'OLDNOTE', '2026-11-20 10:00:00')
NEW = row(0x82000100, 'C', 'new truth: the live road overwrites it', 'NEWNOTE', '2026-11-28 21:00:00', supersedes='docs/research/s111/OLDNOTE.md +0x0')
OTHER = row(0x82000200, 'L', 'a lead in unit 8', 'OTHER', '2026-11-27 09:00:00')
OUT = row(0x82100000, 'C', 'a claim far outside', 'FAR', '2026-11-28 22:00:00')
DATA = row(0x836F0000, 'C', 'a data word claim', 'DATAW', '2026-11-28 22:00:00', function=None)
ROWS = [OLD, NEW, OTHER, OUT]

# units: 7 = 0x82000000..0x82000180, 8 = 0x82000180..0x82000300 (lo, hi = first and last function start)
uc = sqlite3.connect(':memory:')
uc.execute('create table unit(unit_id integer primary key, lo integer, hi integer, n_funcs integer)')
uc.executemany('insert into unit values (?,?,?,?)', [(7, 0x82000000, 0x82000140, 5), (8, 0x82000180, 0x82000280, 5)])
unit_of = cv.unit_index(uc)
ck('A1 unit_index: a function start in a unit, one past the end of the last unit and a data address are none',
   unit_of(0x82000100) == 7 and unit_of(0x82000200) == 8 and unit_of(0x82100000) is None and unit_of(0x836F0000) is None)

live, n = cv.live(ROWS)
ck('B1 the superseded row is hidden, the superseding one stays', n == 1 and OLD not in live and NEW in live, '%d struck' % n)
ck('B2 --all shows the superseded row', OLD in cv.live(ROWS, True)[0])
OLD2 = row(0x82000200, 'C', 'old note, another function: still true', 'OLDNOTE', '2026-11-20 10:00:00')   # S111 CLAIMCLASH review: a unit / page / leads block holds many functions
live, n = cv.live([OLD, NEW, OLD2])
ck('B3 a supersedes strikes the named note\'s rows on ITS function only (a correct row of that note on another function of the block stays)',
   n == 1 and OLD not in live and OLD2 in live, '%d struck' % n)

lines = cv.block(rows=[r for r in ROWS if r is not OUT], title='unit 7', more_call='CALL', cap=1)
text = '\n'.join(lines)
ck('C1 block: count line, newest first, "1 more: CALL --all"', 'new truth' in lines[1] and 'more: CALL --all' in text and '1 superseded hidden' in lines[0], text)
ck('C2 block: the superseded text is not printed', 'old truth' not in text, text)
ck('C3 block: a row names its mark, note and date', '[C]' in lines[1] and 'NEWNOTE, 2026-11-28' in lines[1], lines[1])

d = tempfile.mkdtemp(prefix='cv_')
db = os.path.join(d, 'read.s2.db')
c = qread.open_rw(db)
c.execute("insert into system_read(system,explain,model,when_) values ('pg','page text','m','2026-11-25 12:00:00')")
c.commit()
c.close()
qreadsys.record_members('pg', [(7, 'g'), (8, 'g')], db)
c = qread.open_ro(db)
ul = cv.unit_lines(c, 7, ['pg'], ROWS, unit_of)
utext = '\n'.join(ul)
ck('D1 q read unit: the planted claim of the unit is listed', 'new truth' in utext and 'a lead in unit 8' not in utext and 'a claim far outside' not in utext, utext)
ck('D2 q read unit: the superseded row is hidden', 'old truth' not in utext, utext)
ck('D3 q read unit: the page older than the claims says "predates"', 'pg: page text predates 2 claims (newest 2026-11-28 21:00:00)' in utext, utext)
pl = '\n'.join(cv.page_lines(c, 'pg', ROWS, unit_of))
ck('E1 q read system: both member units\' claims, none from outside', 'new truth' in pl and 'a lead in unit 8' in pl and 'far outside' not in pl, pl)
ck('E2 q read system: staleness line counts the live claims newer than the page', 'predates 2 claims' in pl, pl)
c.close()
c = qread.open_rw(db)
c.execute("update system_read set when_='2026-11-29 00:00:00'")
c.commit()
ck('E3 a page newer than every claim says nothing', cv.stale_line('pg', cv.page_when(c, 'pg'), ROWS) == '')
c.close()

L, _unc = qbrief.extract('the desk logo is wrong in sub_82000100, table 0x836F0000')
P = qbrief.plan(L)
cl = [a for t, a in P if t == 'claims']
ck('F1 q brief plan carries a claims call with the function and address leads', len(cl) == 1 and 'sub_82000100' in cl[0] and '0x836f0000' in cl[0], P)
addrs = cv.lead_addrs(cl[0][4:]) if cl else []
bl = '\n'.join(cv.leads_lines(addrs, ROWS + [DATA]))
ck('F2 q brief claims block: the planted claim and the data-address claim, the superseded row hidden', 'new truth' in bl and 'data word' in bl and 'old truth' not in bl, bl)
ck('F3 no lodged claim on the leads says so', 'none lodged' in cv.leads_lines([0x11111111], ROWS)[0])
ck('G1 q fn header: count + newest line', cv.one_liner([NEW, OLD, OTHER][:2]).startswith('claims: 1 lodged (1 superseded hidden); newest: [C] sub_82000100 new truth'), cv.one_liner([NEW, OLD]))

print('qclaimview selftest: %d failed' % len(fails) if fails else 'qclaimview selftest: all passed')
sys.exit(1 if fails else 0)
