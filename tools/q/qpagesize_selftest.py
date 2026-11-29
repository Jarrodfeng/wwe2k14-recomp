"""Selftest of qpagesize (S111 lane PAGESIZE): the size limit of `q read page-build --apply` and the length cap of a page card in the q route index.

  py -I tools\\q\\qpagesize_selftest.py

Temp store only; 0 game runs. Planted: a page whose answer adds NEW: paragraphs past the limit is refused ("condense: page over the limit") and nothing is
stored; a page of 300 member lines + 40 corrected lines is capped; a 6000-character paragraph citing five units becomes cards of at most CARD_MAX characters
whose units together equal the paragraph's, and the mechanical Members / Corrected blocks of an old page are no cards.
"""
import os
import re
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qclaimview as cv  # noqa: E402
import qpagesize as ps  # noqa: E402
import qread  # noqa: E402
import qreadnew  # noqa: E402
import qreadsys  # noqa: E402

fails = []


def ck(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name)
    if not ok:
        fails.append(name)
        if detail:
            print('     ' + str(detail)[:400])


# ---- the limit
five = ['A paragraph of plain words about the shadow pass number %d.' % i for i in range(ps.MAX_PARAS)]
ck('L1 MAX_PARAS paragraphs pass', ps.over_limit(five) == '')
ck('L2 one more paragraph is over the limit', ps.over_limit(five + ['one more paragraph']).startswith('condense: page over the limit'))
ck('L3 two paragraphs over the byte limit are refused', ps.over_limit(['x' * (ps.MAX_PROSE_BYTES // 2 + 10)] * 2).startswith('condense: page over the limit'))

# ---- --apply through the real merge (a planted page of 2 units, 3 paragraphs)
LO = {7: 0x82000000, 8: 0x82010000}
PAGE = ('The shadow pass copies the scratch texture into the save buffer before the swap (unit 7).\n\n'
        'The bloom filter reads the blurred downsample texture and blends it additively (unit 8).\n\n'
        'Nothing else is known about the vignette stage.')
row = {'address': '0x%08X' % (LO[7] + 8), 'function': '0x%08X' % (LO[7] + 8), 'offset': '0x0', 'mark': 'C', 'evidence': 'x', '_date': '2026-11-27 10:00:00',
       'claim': 'the shadow pass does not copy the scratch texture, it draws into it', 'note': 'docs/research/s111/N1.md', 'file': 'claims/s111_N1.json',
       'supersedes': 'docs/research/s111/OLD1.md +0x0'}
uc = sqlite3.connect(':memory:')
uc.execute('create table unit(unit_id integer primary key, lo integer, hi integer, n_funcs integer)')
uc.executemany('insert into unit values (?,?,?,?)', [(u, lo, lo + 0x100, 30) for u, lo in LO.items()])
unit_of = cv.unit_index(uc)
d = tempfile.mkdtemp(prefix='qps_')
db = os.path.join(d, 'read.s2.db')
c = qread.open_rw(db)
for u in LO:
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun) values (?,?,?,?,?,?,?,?,?,?,?)',
              (u, 'purpose of unit %d' % u, 'high', 'b', 'm', 0, 'b', 'opus-5.5', '2026-11-24 00:00:00', 'pg', ''))
c.execute("insert into system_read(system,explain,model,when_) values ('pg',?,'m','2026-11-25 12:00:00')", (PAGE,))
c.commit()
c.close()
qreadsys.record_members('pg', [(u, 'g') for u in LO], db)
c = qread.open_ro(db)
lat, members, inpage, dl = qreadnew.load(c, 'pg', [row], unit_of)
ok_ans = 'P1: The shadow pass draws into the scratch texture (unit 7).\n' + ''.join('NEW: Extra paragraph number %d about the xylophone table.\n' % i for i in range(4))
page, _w = qreadnew.assemble('pg', c, dl, inpage, members, unit_of, lat, ok_ans)
ck('A1 7 paragraphs: the merged page is built', 'Extra paragraph number 3' in page)
many = 'P1: The shadow pass draws into the scratch texture (unit 7).\n' + ''.join('NEW: Extra paragraph number %d about the xylophone table.\n' % i for i in range(8))
try:
    qreadnew.assemble('pg', c, dl, inpage, members, unit_of, lat, many)
    ck('A2 11 paragraphs: refused', False)
except ps.OverLimit as e:
    ck('A2 11 paragraphs: refused with "condense: page over the limit"', 'condense: page over the limit' in str(e), e)
c.close()

# ---- the mechanical blocks are capped
corr = ['- unit %d: [C] claim number %d ' % (i, i) + 'word ' * 200 for i in range(40)]
cc = ps.capped_corrected(corr, 'pg')
ck('M1 Corrected: MAX_CORR lines of at most MAX_LINE characters + one count line', len(cc) == ps.MAX_CORR + 1 and all(len(x) <= ps.MAX_LINE for x in cc[:-1])
   and cc[-1].startswith('(+32 more'), cc[-1])
mrows = [(u, '- unit %d: purpose [C] %d' % (u, u % 5), u % 5) for u in range(300)]
mm = ps.capped_members(mrows, 'pg')
ck('M2 Members: MAX_MEM lines (the most [C] first) + one count line', len(mm) == ps.MAX_MEM + 1 and all(x.endswith('[C] 4') for x in mm[:-1]) and mm[-1].startswith('(+288 more units'), mm)

# ---- the route index card
big = ' '.join('Sentence %d says the paint stage reads the ring texture (unit %d).' % (i, 3 + i % 5) for i in range(90))
old_page = ('Short opening paragraph about the paint stage of the ring (unit 2).\n\n%s\n\n%s\n%s\n\n%s\n%s\n\n%s\n- one open row'
            % (big, ps.CORR_HEAD, '\n'.join(corr), ps.MEM_HEAD, '\n'.join('- unit %d: purpose [C] 1' % u for u in range(300)), ps.OPEN_HEAD))
cards = ps.page_cards(old_page)
ck('R1 every card is at most CARD_MAX characters', cards and all(len(x) <= ps.CARD_MAX for x in cards), max(len(x) for x in cards))
ck('R2 the Corrected / Members blocks are no cards', not any(('claim number' in x or 'purpose [C]' in x) for x in cards))
units = lambda t: set(int(x) for x in re.findall(r'\bunit (\d+)', t))  # noqa: E731
ck('R3 the units of the cards together are the units of the paragraphs (votes keep their keys)', set().union(*[units(x) for x in cards]) == units(big) | {2},
   (sorted(set().union(*[units(x) for x in cards])), sorted(units(big))))
ck('R4 a short paragraph stays one card, unchanged', cards[0].startswith('Short opening paragraph') and len(cards[0]) < 100)
ck('R5 a 6000+ character paragraph is split into several cards', len([x for x in cards if 'Sentence' in x]) >= 5, len(cards))

# ---- store_system (a full rewrite) has the same limit
db2 = os.path.join(tempfile.mkdtemp(), 'read.db')
fat = '## system: pg\nexplain: ' + '\n\n'.join('Paragraph %d of plain words about the shadow pass.' % i for i in range(ps.MAX_PARAS + 1)) + '\nfacts:\nnone\n'
try:
    qreadsys.store_system(fat, 'm', db2)
    ck('S1 store_system refuses a page over the limit', False)
except qread.ReadError as e:
    ck('S1 store_system refuses a page over the limit', 'condense: page over the limit' in str(e), e)
ok_page = '## system: pg\nexplain: ' + '\n\n'.join('Paragraph %d of plain words about the shadow pass.' % i for i in range(ps.MAX_PARAS)) + '\nfacts:\nnone\n'
ck('S2 store_system stores a page at the limit', qreadsys.store_system(ok_page, 'm', db2)['parsed'] == ['pg'])

print('qpagesize selftest: %s' % ('FAIL %d' % len(fails) if fails else 'ok'))
sys.exit(1 if fails else 0)
