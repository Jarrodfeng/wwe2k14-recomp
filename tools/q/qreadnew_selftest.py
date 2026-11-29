"""Selftest of qreadnew + qreaddeep (S111 lane PRERUN): NEW SINCE / SKELETON / page-build, and the --decomp deep-read block.

  py -I tools\\q\\qreadnew_selftest.py

Planted page `pg` (stored 2026-11-25 12:00:00) of 2 units, 3 prose paragraphs. Claims: an OLD one (before the page) must not be in NEW SINCE; a newer one that
supersedes and says "not" about paragraph 1 is contradicts-page; a newer one sharing words with paragraph 2 is extends-page; a newer one about nothing is
new. Temp store only; 0 game runs.
"""
import os
import sqlite3
import sys
import tempfile
import types

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qclaimview as cv  # noqa: E402
import qread  # noqa: E402
import qreaddeep  # noqa: E402
import qreadnew  # noqa: E402
import qreadsys  # noqa: E402
import qreadwriter  # noqa: E402

fails = []


def ck(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name)
    if not ok:
        fails.append(name)
        if detail:
            print('     ' + str(detail)[:400])


def row(addr, claim, note, date, **kw):
    r = {'address': '0x%08X' % addr, 'function': '0x%08X' % addr, 'offset': '0x0', 'mark': 'C', 'claim': claim, 'evidence': 'x',
         'note': 'docs/research/s111/%s.md' % note, 'file': 'claims/s111_%s.json' % note, '_date': date}
    r.update(kw)
    return r


LO = {7: 0x82000000, 8: 0x82010000}
PAGE = ('The shadow pass copies the scratch texture into the save buffer before the swap (unit 7).\n\n'
        'The bloom filter reads the blurred downsample texture and blends it additively (unit 8).\n\n'
        'Nothing else is known about the vignette stage.')
ROWS = [row(LO[7], 'OLDCLAIM the shadow pass copies scratch texture into save buffer', 'OLD1', '2026-11-20 10:00:00'),
        row(LO[7], 'CONTRA the shadow pass does not copy the scratch texture into the save buffer, it draws into it', 'NEW1', '2026-11-27 10:00:00',
            supersedes='docs/research/s111/OLD1.md +0x0'),
        row(LO[8], 'EXTEND the bloom filter downsample texture is half the width', 'NEW2', '2026-11-27 11:00:00'),
        row(LO[8] + 8, 'FRESH xylophone calibration table lives in a mystery pool', 'NEW3', '2026-11-27 12:00:00')]

uc = sqlite3.connect(':memory:')
uc.execute('create table unit(unit_id integer primary key, lo integer, hi integer, n_funcs integer)')
uc.executemany('insert into unit values (?,?,?,?)', [(u, lo, lo + 0x100, 30) for u, lo in LO.items()])
unit_of = cv.unit_index(uc)

d = tempfile.mkdtemp(prefix='qrn_')
db = os.path.join(d, 'read.s2.db')
c = qread.open_rw(db)
for u in LO:
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun) values (?,?,?,?,?,?,?,?,?,?,?)',
              (u, 'purpose of unit %d' % u, 'high', 'b', 'm', 0, 'b', 'opus-5.5', '2026-11-24 00:00:00', 'pg', ''))
c.execute("insert into system_read(system,explain,model,when_) values ('pg',?,'m','2026-11-25 12:00:00')", (PAGE + '\n\n%s\n- OPENROW_ONE what is it' % qreadsys.OPEN_HEAD,))
c.commit()
c.close()
qreadsys.record_members('pg', [(u, 'g') for u in LO], db)
c = qread.open_ro(db)
text = qreadwriter.writer_text(c, 'pg', ROWS, unit_of)
ck('A1 NEW SINCE section and SKELETON section are in the --writer text', '== NEW SINCE THIS PAGE' in text and '== SKELETON' in text)
ns = text.split('== NEW SINCE THIS PAGE')[1].split('== SKELETON')[0]
ck('A2 an older claim is not in NEW SINCE', 'OLDCLAIM' not in ns)
ck('A3 the newer superseding claim with a cue word is contradicts-page', any('<contradicts-page' in ln and 'CONTRA' in ln for ln in ns.splitlines()), ns)
ck('A4 the newer claim sharing words with a paragraph is extends-page', any('<extends-page' in ln and 'EXTEND' in ln for ln in ns.splitlines()), ns)
ck('A5 the newer unrelated claim is new', any(ln.strip().startswith('<new>') and 'FRESH' in ln for ln in ns.splitlines()), ns)
ck('A6 header counts 1 new, 1 extends-page, 1 contradicts-page and says lead not verdict', '1 new, 1 extends-page, 1 contradicts-page' in ns and 'lead' in ns)
sk = text.split('== SKELETON')[1].split('## unit')[0]
ck('A7 skeleton: units in order with purpose and [C] count', sk.index('unit 7') < sk.index('unit 8') and 'purpose of unit 7  [C] 1' in sk and 'purpose of unit 8  [C] 2' in sk, sk)

lat, members, inpage, dl = qreadnew.load(c, 'pg', ROWS, unit_of)
mk = qreadnew.marked(dl)
ck('B1 paragraph 1 and 2 are marked, paragraph 3 is not', sorted(mk) == [0, 1], sorted(mk))
inp = qreadnew.delta_input('pg', dl)
ck('B2 the delta input holds the marked paragraphs and no unmarked one, and is far smaller than the writer text',
   'shadow pass copies' in inp and 'bloom filter reads' in inp and 'vignette' not in inp and len(inp) < len(text), (len(inp), len(text)))
ans = 'P1: The shadow pass draws into the scratch texture; it never copies it (unit 7).\nNEW: A new paragraph about the xylophone table.\n'
page, warn = qreadnew.assemble('pg', c, dl, inpage, members, unit_of, lat, ans)
ck('B3 merged page: P1 rewritten, P2 kept verbatim with a warning, P3 verbatim, NEW added, corrected + members + facts + open built',
   'it never copies it' in page and 'bloom filter reads the blurred' in page and 'vignette stage' in page and 'xylophone table' in page.split('Corrected since')[0]
   and 'Corrected since the last page:' in page and 'Members:' in page and 'facts:' in page and 'OPENROW_ONE' in page and len(warn) == 1 and 'P2' in warn[0], (warn, page))
ck('B4 the old copy-claim paragraph text is gone', 'copies the scratch texture into the save buffer before' not in page)
c.close()

# store the merged page, then the page-build of it: the stored explain re-parses (blocks stripped), and with nothing newer it is unchanged
qread.READ_DB, old = db, qread.READ_DB
try:
    r = qreadsys.store_system(page, 'page-build', db)
    ck('C1 the merged page parses and stores (facts stored)', r['parsed'] == ['pg'] and r['facts'] >= 1 and not r['skipped'], r)
    c = qread.open_ro(db)
    _l, _m, _i, d2 = qreadnew.load(c, 'pg', ROWS, unit_of)
    ck('C2 stored explain re-splits to 4 prose paragraphs (corrected / members blocks cut off)', len(d2['paras']) == 4, d2['paras'])
    ck('C3 nothing newer than the new page: no items (page-build prints unchanged)', not d2['items'] or all(i['date'] > d2['when'] for i in d2['items']))
    ck('C4 no item is older than the page', all(i['date'] > d2['when'] for i in d2['items']))
    c.close()
finally:
    qread.READ_DB = old

# ---- qreaddeep: the deep-read block carries the decomp header, 40 body lines at most and the cut line
class FakeDecomp:
    class DecompError(Exception):
        pass

    @staticmethod
    def _qmod():
        return types.SimpleNamespace(DB=':memory:', connect=lambda db: None)

    @staticmethod
    def decompile(con, addr, use_cache=True):          # qshape's shaper calls this; the fake has no body, so the shape is None
        raise FakeDecomp.DecompError('no body in the fake')

    @staticmethod
    def run(con, addr, a):
        head = ['sub_%08X  0x%08X  size 400' % (addr, addr), 'fields read:    [in_r3+8] u32', 'calls:          sub_82000010', 'constants:      0x1']
        return '\n'.join(head if a.fields else head + [''] + ['  body line %d' % i for i in range(100)])


sys.modules['qdecomp'] = FakeDecomp
fb = qreaddeep.func_block(None, 0x82000100)
ck('D1 deep block: the header, 40 body lines, then the cut line with the exact call',
   any('fields read:' in x for x in fb) and sum(1 for x in fb if x.strip().startswith('body line ')) == 40 and 'body line 40' not in '\n'.join(fb)
   and fb[-1].strip().startswith('... 60 more body lines (100 in all): py tools\\q\\q.py decomp sub_82000100'), fb[-3:])
ctx = types.SimpleNamespace(units=sqlite3.connect(':memory:'), ix=sqlite3.connect(':memory:'))
ctx.units.execute('create table unit(unit_id integer, lo integer, hi integer)')
ctx.units.execute('create table units(unit_id integer, func integer)')
ctx.ix.execute('create table funcs(addr integer, size integer)')
ctx.units.execute('insert into unit values (5, 100, 400)')
for a, s in ((100, 10), (200, 90), (300, 50), (350, 70)):
    ctx.ix.execute('insert into funcs values (?,?)', (a, s))
    ctx.units.execute('insert into units values (5,?)', (a,))
ck('D2 top N by size', qreaddeep.top_funcs(ctx, 5, 3) == [(90, 200), (70, 350), (50, 300)])
blk = qreaddeep.deep_block(ctx, 5, 2, con=object())
ck('D3 deep_block holds the two biggest functions only', blk.count('-- sub_') == 2 and 'sub_000000C8' in blk and 'sub_0000015E' in blk and 'sub_0000012C' not in blk, blk[:300])
ck('D4 --decomp parse', qreaddeep.parse(['--decomp', '3']) == 3 and qreaddeep.parse([]) == 0)

# ---- PAGEBUILD2: readings the text does not mention are counted, contradicting ones listed, big deltas split
RD = [(7, 'shadow pass scratch texture is copied into the save buffer, then swapped; a long long purpose ' + 'x' * 200),
      (8, 'quasar zebra calibration ' + 'y' * 50)]
c = qread.open_rw(db)
c.execute("insert into system_read(system,explain,model,when_) values ('pg',?,'m','2026-11-25 12:00:00')", (PAGE + '\n\n%s\n- OPENROW_ONE what is it' % qreadsys.OPEN_HEAD,))
for u, pu in RD:
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun) values (?,?,?,?,?,?,?,?,?,?,?)',
              (u, pu, 'high', 'b', 'm', 0, 'b', 'opus-5.5', '2026-11-27 13:00:00', 'pg', ''))
c.commit()
c.close()
c = qread.open_ro(db)
_l, _m, _i, dg = qreadnew.load(c, 'pg', ROWS, unit_of)
pg = qreadnew.delta_input('pg', dg)
ck('E1 a reading the text does not mention is counted, not listed', 'quasar' not in pg and '1 new readings of units the page text does not mention' in pg, pg[-600:])
ck('E2 a reading that touches a paragraph is listed as one line cut to 120 characters',
   any('<' in ln and 'unit 7 reading (high): shadow pass' in ln and ln.endswith('...') and len(ln.split('): ', 1)[1]) == 120 for ln in pg.splitlines()), pg)
ck('E3 the claim on a paragraph-free unit is counted per unit, the touching ones stay in full', 'FRESH' not in pg and '1 new claims on units the paragraphs do not touch' in pg
   and 'unit 8: 1' in pg and 'CONTRA' in pg and 'EXTEND' in pg, pg)
parts = qreadnew.delta_parts('pg', dg)
ck('E4 under the size target: one file', len(parts) == 1 and parts[0][0] == '')
parts = qreadnew.delta_parts('pg', dg, limit=200)
ck('E5 over the size target: one section per marked paragraph, the counted rest only in the first',
   [s for s, _t in parts] == ['.p1', '.p2'] and 'COUNTED, NOT LISTED' in parts[0][1] and 'COUNTED, NOT LISTED' not in parts[1][1]
   and 'bloom filter reads' in parts[1][1] and 'shadow pass copies' not in parts[1][1], [s for s, _t in parts])
c.close()

# ---- PAGEBUILD3: one primary paragraph (+ also), listed once, shared units whose system is another page are counted
LO2 = {9: 0x83000000, 10: 0x83010000}
PAGE2 = ('The vertex buffer ring wraps at the write cursor after the flush barrier completes (unit 9).\n\n'
         'The vertex buffer ring write cursor is reset by the flush barrier before the swap (units 9, 10).\n\n'
         'Nothing is known about the scissor stage (unit 9).')
ROWS2 = [row(LO2[9], 'TWOP the vertex buffer ring write cursor wraps after the flush barrier', 'N9', '2026-11-27 10:00:00'),
         row(LO2[10], 'SHARED the vertex buffer ring write cursor flush barrier is shared with the menu list', 'N10', '2026-11-27 10:00:00')]
uc2 = sqlite3.connect(':memory:')
uc2.execute('create table unit(unit_id integer primary key, lo integer, hi integer, n_funcs integer)')
uc2.executemany('insert into unit values (?,?,?,?)', [(u, lo, lo + 0x100, 30) for u, lo in LO2.items()])
unit_of2 = cv.unit_index(uc2)
c = qread.open_rw(db)
for u, sy in ((9, 'pq'), (10, 'menus')):
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun) values (?,?,?,?,?,?,?,?,?,?,?)',
              (u, 'purpose of unit %d' % u, 'high', 'b', 'm', 0, 'b', 'opus-5.5', '2026-11-24 00:00:00', sy, ''))
c.execute("insert into system_read(system,explain,model,when_) values ('pq',?,'m','2026-11-25 12:00:00')", (PAGE2,))
c.commit()
c.close()
qreadsys.record_members('pq', [(9, 'g'), (10, 'g')], db)
c = qread.open_ro(db)
_l, _m, _i, dq = qreadnew.load(c, 'pq', ROWS2, unit_of2)
two = [i for i in dq['items'] if 'TWOP' in i['text']][0]
ck('F1 a claim touching two paragraphs has ONE primary (the higher overlap, P1) and "also P2" only for a close second', two['prim'] == 0 and two['also'] == [1], (two['prim'], two['also']))
ck('F2 the claim is listed once with its mark, not once per paragraph', qreadnew.delta_input('pq', dq).count('TWOP') == 1 and '<extends-page P1 also P2>' in qreadnew.delta_input('pq', dq))
sp = qreadnew.delta_parts('pq', dq, limit=100)
ck('F3 split into sections: the claim is in full in its primary section, the other section says "see item N"',
   len(sp) == 2 and sum(t.count('TWOP') for _s, t in sp) == 1 and 'see item 1 (listed under P1)' in sp[1][1] and 'TWOP' in sp[0][1], [t[:900] for _s, t in sp])
pq = qreadnew.delta_input('pq', dq)
ck('F4 a shared unit whose best-reading system is another page is counted, not listed',
   'SHARED' not in pq and '1 claims / readings about units this page shares with menus: see menus' in pq, pq)
c.close()

print('qreadnew selftest: %d failed' % len(fails) if fails else 'qreadnew selftest: all passed')
sys.exit(1 if fails else 0)
