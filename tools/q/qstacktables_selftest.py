"""Self-test of `q stacktables` (S114 PARTGRID): `py -I tools/q/qstacktables_selftest.py [--no-real]`   (0 game runs)

A. Planted listings (our own invented instruction sequences in a TEMP folder, written by decomp_selftest.build_listing; no game code), each run
   through the production path (qdecomp.read_listing -> qstacktables.analyse), each with a twin (the same check against a WRONG expectation
   must FAIL):
     keyed     a loop over 12-byte rows at sp+80 (pointer stepped +12, counter r31 bound 2, word +0 compared): 2 rows, key word +0, index r31,
               a row word loaded from the argument object ([in_r3+400]) after the prologue's savegpr call (which sets no register)
     arms      a value loaded in one arm does not leak into the other (the branch target takes the state saved at the branch)
     indexed   `mulli r10,r4,8` + `add` with sp+40: a table of 8-byte rows picked by r4; `std` of 0 through a stack pointer = two zero words
     shifted   `rlwinm r10,r10,2,0,29` (x4) + `add` with sp+160, the row word stored between the add and the load still counts, one stored
               after the load does not; the index register's value [in_r3+496] is named
     copied    a call with r4 = sp+60 and r5 = 8: one row of 8 bytes; twin: a 4-byte copy is no table
B. The real re-finds on the local tree: sub_82A5A348 (the Create-a-Story participant grid's tables): 11 rows of 212 bytes at sp+304 keyed by
   word +0 (keys 0..7, 9, 10, 11), picked by r31, and the one-row table at sp+80 (the Rumble record); row 0 entry 6's left word is [in_r3+400].
   sub_82A52768 (the casting editor): the six words 44..49 at sp+160 picked by [in_r3+496] (STORYREST's group table).
   A machine without generated/ or the q index SKIPs part B.
Exit 0 = all pass, 1 = a check failed, 2 = a planted twin was NOT caught.
"""
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import decomp_selftest  # noqa: E402
import qdecomp  # noqa: E402
import qstacktables  # noqa: E402
from qslice_selftest import check, twin  # noqa: E402
import qslice_selftest as qs  # noqa: E402


def listing(tmp, base, items):
    text, _labels = decomp_selftest.build_listing(base, items)
    path = os.path.join(tmp, f'f{base:08X}.cpp')
    with open(path, 'w', encoding='utf-8') as f:
        f.write(text)
    insns, _labs, _a, _b = qdecomp.read_listing(path, 1, f'sub_{base:08X}', base)
    return insns


def table_at(r, base):
    return next((t for t in r['tables'] if t['base'] == base), None)


def planted():
    tmp = tempfile.mkdtemp(prefix='qstacktables_selftest_')
    try:
        # ---- keyed: rows {7, 9, [O+400]} and {8, 1, [O+400]} at sp+80, searched by word +0 against r4
        items = ['mflr r12', 'bl 0x82c78dd8', 'stwu r1,-512(r1)', 'mr r30,r3',
                 'li r11,7', 'li r10,9', 'stw r11,80(r1)', 'stw r10,84(r1)', 'lwz r9,400(r30)', 'stw r9,88(r1)',
                 'li r11,8', 'stw r11,92(r1)', 'li r10,1', 'stw r10,96(r1)', 'stw r9,100(r1)',
                 'li r31,0', 'addi r11,r1,80',
                 ('label', 'L'), 'lwz r9,0(r11)', 'cmpw cr6,r9,r4', 'beq cr6,<F>', 'addi r31,r31,1', 'addi r11,r11,12', 'cmplwi cr6,r31,2',
                 'blt cr6,<L>', 'li r3,0', 'blr',
                 ('label', 'F'), 'mulli r10,r31,12', 'addi r11,r1,80', 'add r4,r10,r11', 'li r5,12', 'mr r3,r29', 'bl 0x82c2f7b8', 'blr']
        r = qstacktables.analyse(listing(tmp, 0x82400000, items))
        t = table_at(r, 80) or {}
        check('keyed: one table at sp+80, 2 rows x 12 bytes, key word +0, row index r31',
              len(r['tables']) == 1 and t.get('rows') == 2 and t.get('stride') == 12 and t.get('key_off') == 0 and t.get('index') == 'r31',
              str(r['tables'])[:300])
        check('keyed: rows 7 9 [in_r3+400] / 8 1 [in_r3+400] (the savegpr call keeps r3)',
              t.get('words') == [['7', '9', '[in_r3+400]'], ['8', '1', '[in_r3+400]']], str(t.get('words')))
        check('keyed: the loop counter is not named by its entry value (r31 = 0 only on the first pass)', '(r31 = 0)' not in t.get('how', ''),
              t.get('how', ''))
        twin('keyed: row 1 starts with 7', bool(t) and t['words'][1][0] == '7')
        twin('keyed: three rows', bool(t) and t['rows'] == 3)

        # ---- arms: r30 = [in_r3+404] in the fall-through arm only; the branch target's load is [in_r3+400]
        items = ['mr r30,r3', 'cmpwi cr6,r4,0', 'beq cr6,<B>', 'lwz r30,404(r30)', 'stw r30,200(r1)', 'b <E>',
                 ('label', 'B'), 'lwz r9,400(r30)', 'stw r9,204(r1)', ('label', 'E'), 'blr']
        r = qstacktables.analyse(listing(tmp, 0x82400200, items), 200, 8)
        t = table_at(r, 200) or {}
        check('arms: sp+200 = [in_r3+404], sp+204 = [in_r3+400] (the target takes the state saved at the branch)',
              t.get('words') == [['[in_r3+404]', '[in_r3+400]']], str(t.get('words')))
        twin('arms: sp+204 = [[in_r3+404]+400] (a leaked arm)', bool(t) and t['words'][0][1] == '[[in_r3+404]+400]')

        # ---- indexed: 8-byte rows at sp+40 picked by r4 (mulli + add); std of 0 through r24 = sp+120
        items = ['li r11,5', 'stw r11,40(r1)', 'li r11,6', 'stw r11,44(r1)', 'li r11,7', 'stw r11,48(r1)', 'li r11,8', 'stw r11,52(r1)',
                 'li r31,0', 'addi r24,r1,120', 'std r31,0(r24)',
                 'mulli r10,r4,8', 'addi r11,r1,40', 'add r9,r10,r11', 'lwz r3,0(r9)', 'blr']
        r = qstacktables.analyse(listing(tmp, 0x82400300, items))
        t = table_at(r, 40) or {}
        check('indexed: sp+40, 2 rows x 8 bytes, index r4, rows 5 6 / 7 8',
              t.get('rows') == 2 and t.get('stride') == 8 and t.get('index') == 'r4' and t.get('words') == [['5', '6'], ['7', '8']], str(t)[:300])
        twin('indexed: stride 4', bool(t) and t['stride'] == 4)
        check('indexed: std 0 through sp+120 = two zero words, outside every table', r['loose'] == [120, 124], str(r['loose']))

        # ---- shifted: words at sp+160 picked by [in_r3+496] x 4; 49 is stored after the add but before the load; 50 after the load
        items = ['mr r25,r3', 'lwz r10,496(r25)', 'li r9,45', 'stw r9,160(r1)', 'addi r11,r1,160', 'rlwinm r10,r10,2,0,29', 'add r3,r10,r11',
                 'li r4,49', 'stw r4,164(r1)', 'lwz r23,-4(r3)', 'li r4,50', 'stw r4,168(r1)', 'blr']
        r = qstacktables.analyse(listing(tmp, 0x82400600, items))
        t = table_at(r, 160) or {}
        check('shifted: sp+160, 2 rows x 4 bytes (45, 49), index r10 = [in_r3+496]',
              t.get('rows') == 2 and t.get('stride') == 4 and t.get('words') == [['45'], ['49']] and '[in_r3+496]' in t.get('how', ''),
              str(t)[:300])
        twin('shifted: the word stored after the load is a row', bool(t) and t['rows'] == 3)

        # ---- copied: one 8-byte row at sp+60 passed as r4 with r5 = 8; twin: r5 = 4 is no table
        items = ['li r11,3', 'stw r11,60(r1)', 'li r11,4', 'stw r11,64(r1)', 'addi r4,r1,60', 'li r5,8', 'mr r3,r6', 'bl 0x82c2f7b8', 'blr']
        r = qstacktables.analyse(listing(tmp, 0x82400400, items))
        t = table_at(r, 60) or {}
        check('copied: one row at sp+60 of 8 bytes: 3 4', t.get('rows') == 1 and t.get('words') == [['3', '4']], str(r['tables']))
        items[5] = 'li r5,4'
        r = qstacktables.analyse(listing(tmp, 0x82400500, items))
        check('copied: a 4-byte copy is no table', r['tables'] == [], str(r['tables']))
        twin('copied: the 4-byte copy makes a table', bool(r['tables']))

        # ---- override (S114 PARTGRID review): a default stored first, then the real value, then a third store after the read: the row
        # holds the value the read sees (the last store before it), and the overwritten words are named
        items = ['li r11,-1', 'stw r11,80(r1)', 'stw r11,84(r1)', 'li r11,5', 'stw r11,80(r1)', 'li r10,6', 'stw r10,84(r1)',
                 'addi r4,r1,80', 'li r5,8', 'mr r3,r6', 'bl 0x82c2f7b8', 'li r11,9', 'stw r11,80(r1)', 'blr']
        r = qstacktables.analyse(listing(tmp, 0x82400700, items))
        t = table_at(r, 80) or {}
        check('override: the row is 5 6 (the last stores before the copy), sp+80 / sp+84 named as overwritten',
              t.get('words') == [['5', '6']] and t.get('overwritten') == [80, 84], str(t)[:300])
        twin('override: the row starts with the default -1', bool(t) and t['words'][0][0] == '-1')
        twin('override: the row starts with the store after the read', bool(t) and t['words'][0][0] == '9')

        # ---- iterate (review): a loop that walks the rows and hands each word to a call (no compare: not a key search), its row
        # counter a down-count (addic.) with an INNER +1 counter r31: neither a key nor r31 is claimed
        items = ['li r11,51', 'stw r11,176(r1)', 'li r11,52', 'stw r11,180(r1)', 'li r11,53', 'stw r11,184(r1)', 'li r28,3',
                 'addi r29,r1,176', ('label', 'O'), 'lwz r30,0(r29)', 'li r31,0', ('label', 'I'), 'mr r4,r30', 'bl 0x823be9a0',
                 'addi r31,r31,1', 'cmpwi cr6,r31,4', 'blt cr6,<I>', 'addic. r28,r28,-1', 'addi r29,r29,4', 'bne <O>', 'blr']
        r = qstacktables.analyse(listing(tmp, 0x82400800, items))
        t = table_at(r, 176) or {}
        check('iterate: sp+176, 3 rows 51 52 53, no key, no row counter, the word the loop reads named',
              t.get('words') == [['51'], ['52'], ['53']] and t.get('key_off') is None and t.get('index') is None
              and 'reads word +0' in t.get('how', ''), str(t)[:300])
        twin('iterate: the loaded word is called the key', bool(t) and t.get('key_off') == 0)
        twin('iterate: the inner counter r31 is called the row', bool(t) and t.get('index') == 'r31')

        # ---- rotated (review): `rotlwi r9,r9,2` (x4) on a byte index + `add` with sp+176: an indexed table picked by [in_r3+5]
        items = ['mr r17,r3', 'li r11,51', 'stw r11,176(r1)', 'li r11,52', 'stw r11,180(r1)', 'lbz r9,5(r17)', 'rotlwi r9,r9,2',
                 'addi r10,r1,176', 'add r3,r9,r10', 'lwz r23,-4(r3)', 'blr']
        r = qstacktables.analyse(listing(tmp, 0x82400900, items))
        t = table_at(r, 176) or {}
        check('rotated: sp+176, 2 rows x 4 bytes (51, 52), index r9 = [in_r3+5]',
              t.get('rows') == 2 and t.get('stride') == 4 and t.get('index') == 'r9' and '[in_r3+5]' in t.get('how', ''), str(r['tables'])[:300])
        twin('rotated: no table', not r['tables'])

        # ---- update (review): `stwu r10,4(r11)` through a stack pointer steps it: two words at sp+100 / sp+104, then sp+108 = 7
        items = ['addi r11,r1,96', 'li r10,-1', 'stwu r10,4(r11)', 'stwu r10,4(r11)', 'li r9,7', 'stw r9,4(r11)', 'blr']
        r = qstacktables.analyse(listing(tmp, 0x82400A00, items), 100, 4)
        t = table_at(r, 100) or {}
        check('update: sp+100.. = -1 -1 7 (stwu steps its base)', t.get('words') == [['-1'], ['-1'], ['7']], str(t)[:300])
        twin('update: every store lands on sp+100', bool(t) and t['rows'] == 1)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def real():
    try:
        import q as qmod
        con = qmod.connect(qmod.DB)
    except Exception as ex:  # noqa: BLE001 - no q index here: part B is skipped, said so
        print(f'SKIP B (no q index: {ex})')
        return
    if not os.path.isdir(qdecomp.GEN):
        print('SKIP B (no generated/ tree)')
        return

    def of(name):
        addr = qmod.resolve(con, name)[0]
        f = con.execute('SELECT * FROM funcs WHERE addr = ?', (addr,)).fetchone()
        insns, _l, _a, _b = qdecomp.read_listing(os.path.join(qdecomp.GEN, f['file']), f['line'], f['name'], addr)
        return qstacktables.analyse(insns)
    r = of('sub_82A5A348')
    t = table_at(r, 304) or {}
    one = table_at(r, 80) or {}
    keys = [int(w[0]) for w in t.get('words', [])]
    check('real: sub_82A5A348 = 11 rows x 212 bytes at sp+304, key word +0, picked by r31',
          t.get('rows') == 11 and t.get('stride') == 212 and t.get('key_off') == 0 and t.get('index') == 'r31', str(t)[:300])
    check('real: the keys are 0..7, 9, 10, 11', keys == [0, 1, 2, 3, 4, 5, 6, 7, 9, 10, 11], str(keys))
    twin('real: the keys run 0..10', keys == list(range(11)))
    check('real: the one-row table at sp+80 (212 bytes), its key word 5', one.get('rows') == 1 and one.get('stride') == 212
          and one.get('words', [['?']])[0][0] == '5', str(one)[:200])
    w0 = t.get('words', [[]])[0]
    check('real: row 0 (key 0): header 0 4 3 2 0, entry 0 = 0 0 [in_r3+400] [in_r3+400] 1 1, entry 6 left = [in_r3+400]',
          w0[:5] == ['0', '4', '3', '2', '0'] and w0[5:11] == ['0', '0', '[in_r3+400]', '[in_r3+400]', '1', '1']
          and w0[5 + 6 * 6 + 4] == '[in_r3+400]', str(w0))
    r = of('sub_82A52768')
    t = table_at(r, 160) or {}
    check('real: sub_82A52768 = the words 44..49 at sp+160 picked by [in_r3+496] x 4',
          t.get('words') == [[str(k)] for k in range(44, 50)] and '[in_r3+496]' in t.get('how', ''), str(t)[:300])
    twin('real: sub_82A52768 has 5 rows', bool(t) and t['rows'] == 5)
    r = of('sub_82A89850')
    t = table_at(r, 176) or {}
    check('real: sub_82A89850 = the words 51..56 at sp+176, picked by rotlwi of the byte [ret+5] (STORYREST), no key word',
          t.get('words') == [[str(k)] for k in range(51, 57)] and 'rotlwi' in t.get('how', '') and '+5]' in t.get('how', '')
          and t.get('key_off') is None, str(t)[:300])
    twin('real: sub_82A89850 sp+176 is called a key search', bool(t) and t.get('key_off') == 0)


def main():
    planted()
    if '--no-real' not in sys.argv:
        real()
    nf, nt = len(qs.FAILS), len(qs.TWINS_MISSED)
    print(f'qstacktables_selftest: {nf} failed, {nt} twins not caught')
    return 1 if nf else 2 if nt else 0


if __name__ == '__main__':
    sys.exit(main())
