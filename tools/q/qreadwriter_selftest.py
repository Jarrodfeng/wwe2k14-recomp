"""Selftest of qreadwriter (S111 lane PAGEBUNDLE): `q read system NAME --writer` is the complete page-writer input.

  py -I tools\\q\\qreadwriter_selftest.py            all cases (exit 0 = all pass)
  py -I tools\\q\\qreadwriter_selftest.py --plant    the planted twin with the OLD caps (12 rows, 210-char lines): the completeness checks must FAIL (exit 1)

A planted page of 3 units and 30 claims (one superseded, one 600 characters long), a stored page with 2 open rows (one closed). Temp store only; 0 game runs.
"""
import os
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qclaimview as cv  # noqa: E402
import qread  # noqa: E402
import qreadopen  # noqa: E402
import qreadsys  # noqa: E402
import qreadwriter  # noqa: E402

fails = []


def ck(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name)
    if not ok:
        fails.append(name)
        if detail:
            print('     ' + str(detail)[:300])


if '--plant' in sys.argv:
    qreadwriter.PLANT = 'cap'

LONG = 'LONGCLAIM ' + 'z' * 590        # 600 characters


def row(addr, claim, note, **kw):
    r = {'address': '0x%08X' % addr, 'function': '0x%08X' % addr, 'offset': '0x0', 'mark': 'C', 'claim': claim, 'evidence': 'x',
         'note': 'docs/research/s111/%s.md' % note, 'file': 'claims/s111_%s.json' % note, '_date': '2026-11-28 10:00:00'}
    r.update(kw)
    return r


LO = {7: 0x82000000, 8: 0x82010000, 9: 0x82020000}
ROWS = []
OLD = row(LO[7], 'OLDTRUTH the road is the save-copy', 'OLDN', _date='2026-11-20 10:00:00')
ROWS.append(OLD)
ROWS.append(row(LO[7], 'NEWTRUTH the live road overwrites it', 'NEWN', supersedes='docs/research/s111/OLDN.md +0x0'))
for i in range(1, 19):
    ROWS.append(row(LO[7] + 4 * i, LONG if i == 5 else 'CLAIM7_%02d settled fact of unit seven' % i, 'N7_%d' % i))
for i in range(5):
    ROWS.append(row(LO[8] + 4 * i, 'CLAIM8_%02d settled fact of unit eight' % i, 'N8_%d' % i))
for i in range(5):
    ROWS.append(row(LO[9] + 4 * i, 'CLAIM9_%02d settled fact of unit nine' % i, 'N9_%d' % i))
LIVE_TEXT = [r['claim'].split()[0] for r in ROWS if r is not OLD]

uc = sqlite3.connect(':memory:')
uc.execute('create table unit(unit_id integer primary key, lo integer, hi integer, n_funcs integer)')
uc.executemany('insert into unit values (?,?,?,?)', [(u, lo, lo + 0x100, 30) for u, lo in LO.items()])
unit_of = cv.unit_index(uc)

d = tempfile.mkdtemp(prefix='qrw_')
db = os.path.join(d, 'read.s2.db')
c = qread.open_rw(db)
for u in LO:
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun) values (?,?,?,?,?,?,?,?,?,?,?)',
              (u, 'purpose of unit %d' % u, 'high', 'because %d' % u, 'missing %d' % u, 0, 'b', 'opus-5.5', '2026-11-27 00:00:00', 'pg', 'fun %d' % u))
c.execute("insert into system_read(system,explain,model,when_) values ('pg',?,'m','2026-11-25 12:00:00')",
          ('page text\n\n%s\n- OPENROW_ONE what is the road\n- OPENROW_TWO who calls it' % qreadsys.OPEN_HEAD,))
c.commit()
c.close()
qreadsys.record_members('pg', [(u, 'g') for u in LO], db)
c = qread.open_ro(db)
key2 = [r['key'] for r in qreadopen.collect(c) if 'OPENROW_TWO' in r['text']][0]
c.close()
qreadopen.mark(db, key2, 'answered', note='docs/research/s111/NEWN.md', claim='NEWTRUTH')
c = qread.open_ro(db)
text = qreadwriter.writer_text(c, 'pg', ROWS, unit_of)
c.close()

missing = [t for t in LIVE_TEXT if t not in text]
ck('A1 all 29 live claims appear', not missing and len(LIVE_TEXT) == 29, '%d missing: %s' % (len(missing), missing[:5]))
ck('A2 the 600-character claim is in full', 'z' * 590 in text and ('LONGCLAIM ' + 'z' * 590) in text)
ck('A3 the superseded claim is struck and not listed live', '~~ ' in text and any('OLDTRUTH' in ln and ln.lstrip().startswith('~~') for ln in text.splitlines())
   and not any('OLDTRUTH' in ln and not ln.lstrip().startswith('~~') for ln in text.splitlines()))
ck('A4 header counts: 3 units, 3 readings, 30 claims (29 live, 1 struck), 2 open rows (1 open, 1 closed)',
   'counts: 3 units, 3 readings, 30 claims (29 live, 1 superseded struck), 2 open rows (1 open, 1 closed)' in text, text.splitlines()[1])
ck('A5 each claim shows mark, note and date', '[C]' in text and 'N8_3, 2026-11-28' in text)
ck('A6 grouped by unit, the reading of each unit shown', all(('## unit %d' % u) in text and ('because %d' % u) in text and ('missing %d' % u) in text for u in LO))
ck('A7 the open rows: the open one OPEN, the answered one CLOSED with its note', '- OPEN #' in text and 'OPENROW_ONE' in text and 'CLOSED answered' in text
   and 'answered by: docs/research/s111/NEWN.md / NEWTRUTH' in text)
ck('A8 the stored page is in the input', 'STORED PAGE: pg' in text and 'page text' in text)

# ---- a family with no stored page (the addendum): 3 units whose readings carry family_universe_mode
db2 = os.path.join(d, 'read2.s2.db')
c = qread.open_rw(db2)
for u in (21, 22, 23):
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun) values (?,?,?,?,?,?,?,?,?,?,?)',
              (u, 'purpose of unit %d' % u, 'medium', 'because %d' % u, 'missing %d' % u, 0, 'b', 'opus-5.5', '2026-11-27 00:00:00',
               qread.system_word('new family: universe mode'), 'fun %d' % u))
c.commit()
c.close()
c = qread.open_ro(db2)
ck('B1 system_word gives family_universe_mode', qread.system_word('new family: universe mode') == 'family_universe_mode')
ck('B2 the planted family is carried by 3 units; an unknown name with no readings is carried by none (the command refuses)',
   qreadsys.carried(c, 'family_universe_mode') == {21, 22, 23} and not qreadsys.carried(c, 'family_nothing_here') and qreadsys.stored_page(c, 'family_nothing_here') is None)
uc.executemany('insert into unit values (?,?,?,?)', [(u, 0x83000000 + 0x10000 * u, 0x83000000 + 0x10000 * u + 0x100, 5) for u in (21, 22, 23)])
ft = qreadwriter.writer_text(c, 'family_universe_mode', ROWS, cv.unit_index(uc))
ck('B3 the family bundles: 3 units, 3 readings, "no page yet"', 'counts: 3 units, 3 readings' in ft and 'no page yet' in ft and all('## unit %d' % u in ft for u in (21, 22, 23)), ft[:300])
fl = qreadsys.family_lines(c)
ck('B4 q read systems --families lists it with its unit count', any(x.startswith('family_universe_mode') and ' 3 units' in x and 'no page yet' in x for x in fl), fl)
c.close()

print('qreadwriter selftest: %d failed' % len(fails) if fails else 'qreadwriter selftest: all passed')
sys.exit(1 if fails else 0)
