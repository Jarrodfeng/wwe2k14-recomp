"""Self-test of `q cmpchain` (S111 STRXREF): `py -I tools/q/qcmpchain_selftest.py [--no-real]`   (0 game runs)

A. Planted factories (our own invented listings in a TEMP folder, run through qdecomp.read_listing -> qcmpchain.analyse), each with a twin (a WRONG
   expectation must FAIL):
     factory   `bl strcmp ; cmpwi r3,0 ; bne` x3 and a fourth compare of the first name written as `beq` into the first match block: the four rows, the
               allocation sizes, the constructors and their constant args (r5, a stack struct with its known word), the repeat marked DEAD (the first
               match path returns), 3 distinct names, 2 distinct constructors
     flows-on  the same factory where the first match path flows on to the next compare: the repeat is NOT dead (marked `repeat`)
     guard     a first compare whose match path only calls a helper and flows on: a guard row; the later compares' strings resolve only because the
               flow passes through the guard (the one-pass flow leaves their string unknown)
     twin      two compares are no factory (analyse -> None, q tables gives no hint)
     review    (S111 STRXREF review) a first match path that loops and leaves into the next compare: live; one that joins the last compare's
               returning tail: DEAD; a 130-instruction path that flows on: live; a stack word stored in a loop with another value: unknown;
               a stack word handed to a call: unknown after it
B. The real cases on the local tree: sub_82B12E48 (11 MatchUp names, one constructor), sub_82B131F0 (23 compares, 22 names, ExhibitionStatsTop's second
   compare dead, 20 constructors), sub_82B13710 (a guard + 14 shop names, 7 constructor functions, 13 constructor + args pairs). A machine without
   generated/ or the q index SKIPs part B.
Exit 0 = all pass, 1 = a check failed, 2 = a planted twin was NOT caught.
"""
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qcmpchain  # noqa: E402
import qdecomp  # noqa: E402
import qtables  # noqa: E402
from qslice_selftest import check, twin  # noqa: E402
import qslice_selftest as qs  # noqa: E402
from qtables_selftest import FakeImg, listing  # noqa: E402

STRCMP, ALLOC = 0x82C34B88, 0x82250050


def cmp_block(addr_lo, cond_target, op='bne'):
    """one compare of the string at 0x82000000 + addr_lo"""
    return ['lis r11,-32256', 'mr r3,r30', f'addi r4,r11,{addr_lo}', f'bl 0x{STRCMP:08x}', 'cmpwi cr6,r3,0', f'{op} cr6,<{cond_target}>']


def factory(first_flows_on=False, guard=False, first_end=None, prologue=None):
    """first_end: the first match path's last lines instead of `b <X>` / `b <NB>`; prologue: lines instead of the stack word store"""
    items = ['mr r30,r4'] + (prologue if prologue is not None else ['li r28,7', 'stw r28,80(r1)'])
    if guard:
        items += cmp_block(0x180, 'X') + ['mr r3,r30', 'bl 0x82300a00']          # the guard: matches, calls a helper, flows on
    items += cmp_block(0x100, 'NB') + [('label', 'MA'), 'li r3,16', f'bl 0x{ALLOC:08x}', 'mr r4,r30', 'li r5,1', 'addi r6,r1,80', 'bl 0x82300800']
    items += first_end if first_end is not None else ['b <NB>' if first_flows_on else 'b <X>']
    items += [('label', 'NB')] + cmp_block(0x110, 'NC') + ['li r3,32', f'bl 0x{ALLOC:08x}', 'mr r4,r30', 'li r5,2', 'bl 0x82300800', 'b <X>']
    items += [('label', 'NC')] + cmp_block(0x120, 'ND') + ['li r3,16', f'bl 0x{ALLOC:08x}', 'mr r4,r30', 'li r5,3', 'bl 0x82300900', 'b <X>']
    items += [('label', 'ND')] + cmp_block(0x100, 'MA', 'beq') + [('label', 'T'), 'b <X>', ('label', 'X'), 'li r3,0', 'blr']
    return items


def put_strings(img):
    for off, s in ((0x100, b'Alpha'), (0x110, b'Beta'), (0x120, b'Gamma'), (0x180, b'Shop')):
        img.data[off:off + len(s) + 1] = s + b'\0'


def planted():
    tmp = tempfile.mkdtemp(prefix='qcmpchain_selftest_')
    try:
        img = FakeImg()
        put_strings(img)
        insns, _labs, L, _p = listing(tmp, 0x82300000, factory())
        res = qcmpchain.analyse(insns, img)
        rows = res['rows'] if res else []
        sm = qcmpchain.summary(res) if res else {}
        check('factory: 4 compares of sub_82C34B88, alloc sub_82250050', res and res['compare'] == STRCMP and res['alloc'] == ALLOC and len(rows) == 4, str(res)[:200])
        check('factory: strings Alpha / Beta / Gamma / Alpha', [r['text'] for r in rows] == ['Alpha', 'Beta', 'Gamma', 'Alpha'], str([r['text'] for r in rows]))
        check('factory: sizes 16 / 32 / 16 / 16, constructors 800 / 800 / 900 / 800',
              [(r['size'], r['ctor']) for r in rows] == [(16, 0x82300800), (32, 0x82300800), (16, 0x82300900), (16, 0x82300800)], str([(r['size'], r['ctor']) for r in rows]))
        check('factory: constant args r5 = 1 / 2 / 3', [r['args']['r5'] for r in rows[:3]] == [1, 2, 3], str([r['args'] for r in rows]))
        check('factory: row 1 passes the stack struct at sp+80 with word 0 = 7 (the prologue store), the rest unknown',
              rows[0]['args']['r6'] == {'stack': 80, 'words': [7, None, None, None]}, str(rows[0]['args']))
        check('factory: row 4 (beq into row 1\'s match block) is DEAD, a repeat of #1 (its path returns)', rows[3]['dead'] and 'DEAD: repeat of #1' in rows[3]['note'] and
              not any(r['dead'] for r in rows[:3]), str([(r['dead'], r['note']) for r in rows]))
        check('factory: 3 distinct names, 1 dead, 2 distinct constructors', sm['distinct_names'] == 3 and sm['dead'] == 1 and sm['distinct_ctors'] == 2, str(sm))
        twin('factory: the repeat is live', rows[3]['dead'] is False)
        twin('factory: 4 distinct names', sm['distinct_names'] == 4)
        twin('factory: row 2 builds the 16-byte size', rows[1]['size'] == 16)
        hint = qcmpchain.hint(insns, img)
        check('hint: q tables is pointed at cmpchain for the factory', bool(hint) and 'q cmpchain sub_82300000' in hint, str(hint))

        insns, _labs, L, _p = listing(tmp, 0x82301000, factory(first_flows_on=True))
        res = qcmpchain.analyse(insns, img)
        r4 = res['rows'][3]
        check('flows-on: the repeat is not dead, marked `repeat of #1`', not r4['dead'] and 'repeat of #1' in r4['note'] and 'DEAD' not in r4['note'], str((r4['dead'], r4['note'])))
        twin('flows-on: the repeat is dead', r4['dead'])

        insns, _labs, L, _p = listing(tmp, 0x82302000, factory(guard=True))
        res = qcmpchain.analyse(insns, img)
        rows = res['rows']
        check('guard: row 1 is a guard (Shop), rows 2..5 resolve to Alpha / Beta / Gamma / Alpha',
              rows[0]['kind'] == 'guard' and rows[0]['text'] == 'Shop' and [r['text'] for r in rows[1:]] == ['Alpha', 'Beta', 'Gamma', 'Alpha'],
              str([(r['kind'], r['text']) for r in rows]))
        one = qcmpchain._analyse(insns, img, 4, set())
        twin('guard: the one-pass flow (no guard through-edge) already resolves row 2', one['rows'][1]['text'] == 'Alpha')

        # S111 STRXREF review: the end of a match path is a reachability question, not one fall-through walk
        insns, _labs, L, _p = listing(tmp, 0x82304000, factory(first_end=[('label', 'LP'), 'addi r29,r29,-1', 'cmpwi cr6,r29,0', 'beq cr6,<NB>', 'b <LP>']))
        r4 = qcmpchain.analyse(insns, img)['rows'][3]
        check('loop: the first match path loops and leaves the loop into the next compare: the repeat is live (`repeat of #1`)',
              not r4['dead'] and 'repeat of #1' in r4['note'], str((r4['dead'], r4['note'])))
        twin('loop: the repeat is dead', r4['dead'])
        insns, _labs, L, _p = listing(tmp, 0x82305000, factory(first_end=['b <T>']))
        r4 = qcmpchain.analyse(insns, img)['rows'][3]
        check('shared tail: the first match path joins the last compare\'s no-match tail, which returns: the repeat is DEAD',
              r4['dead'] and 'DEAD: repeat of #1' in r4['note'], str((r4['dead'], r4['note'])))
        twin('shared tail: the repeat is live', not r4['dead'])
        long_end = [f'stw r29,{100 + 4 * i}(r1)' for i in range(130)] + ['b <NB>']
        insns, _labs, L, _p = listing(tmp, 0x82306000, factory(first_end=long_end))
        r4 = qcmpchain.analyse(insns, img)['rows'][3]
        check('long path: a 130-instruction match path that flows on: the repeat is live', not r4['dead'], str((r4['dead'], r4['note'])))
        twin('long path: the repeat is dead', r4['dead'])
        loop_pro = ['li r28,7', ('label', 'L0'), 'stw r28,80(r1)', 'li r28,9', 'addi r27,r27,-1', 'cmpwi cr6,r27,0', 'bne cr6,<L0>']
        insns, _labs, L, _p = listing(tmp, 0x82307000, factory(prologue=loop_pro))
        w0 = qcmpchain.analyse(insns, img)['rows'][0]['args']['r6']['words'][0]
        check('back edge: the stack word is 7 on the first iteration and 9 after: unknown at the compares', w0 is None, str(w0))
        twin('back edge: the stack word is 7', w0 == 7)
        call_pro = ['li r28,7', 'stw r28,80(r1)', 'addi r3,r1,80', 'bl 0x82300b00']
        insns, _labs, L, _p = listing(tmp, 0x82308000, factory(prologue=call_pro))
        w0 = qcmpchain.analyse(insns, img)['rows'][0]['args']['r6']['words'][0]
        check('callee: a call handed &sp+80 may write it: the word is unknown after it', w0 is None, str(w0))
        twin('callee: the word is still 7', w0 == 7)

        small = ['mr r30,r4'] + cmp_block(0x100, 'N1') + ['b <X>', ('label', 'N1')] + cmp_block(0x110, 'X') + ['b <X>', ('label', 'X'), 'blr']
        insns, _labs, L, _p = listing(tmp, 0x82303000, small)
        check('two compares are no factory (None, no hint)', qcmpchain.analyse(insns, img) is None and qcmpchain.hint(insns, img) is None, '')
        twin('two compares are a factory', qcmpchain.analyse(insns, img) is not None)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def real():
    try:
        import q as qmod
        con = qmod.connect(qmod.DB)
    except Exception as ex:  # noqa: BLE001
        print(f'SKIP B (no q index: {ex})')
        return
    if not os.path.isdir(qdecomp.GEN):
        print('SKIP B (no generated/ tree)')
        return

    def of(name):
        addr = qmod.resolve(con, name)[0]
        f = con.execute('SELECT * FROM funcs WHERE addr = ?', (addr,)).fetchone()
        insns, _l, _a, _b = qdecomp.read_listing(os.path.join(qdecomp.GEN, f['file']), f['line'], f['name'], addr)
        r = qcmpchain.analyse(insns, qtables.image())
        return r, qcmpchain.summary(r)
    r, s = of('sub_82B12E48')
    check('real: sub_82B12E48 = 11 MatchUp names (not 12), one constructor sub_82B0B6A8, 356 bytes',
          s['distinct_names'] == 11 and s['compares'] == 11 and s['distinct_ctors'] == 1 and {x['size'] for x in r['rows']} == {356}, str(s))
    twin('real: sub_82B12E48 has 12 names', s['distinct_names'] == 12)
    w = {x['text']: x['args']['r5']['words'] for x in r['rows']}
    check('real: sub_82B12E48 rewrites words 1 / 2 of its sp+80 struct per row: MatchUp {?,1,0,?}, MatchUp_RR {?,1,1,?} (words 0 / 3: global or default)',
          w.get('MatchUp') == [None, 1, 0, None] and w.get('MatchUp_RR') == [None, 1, 1, None]
          and sum(1 for t, v in w.items() if v[2] == 1) == 5 and all('_RR' in t for t, v in w.items() if v[2] == 1), str(w))
    twin('real: MatchUp_RR passes word 2 = 0', w.get('MatchUp_RR', [0, 0, 0, 0])[2] == 0)
    r, s = of('sub_82B131F0')
    dead = [x for x in r['rows'] if x['dead']]
    check('real: sub_82B131F0 = 23 compares, 22 names, 20 constructors, ExhibitionStatsTop\'s second compare (+0x454) dead',
          s['compares'] == 23 and s['distinct_names'] == 22 and s['distinct_ctors'] == 20 and len(dead) == 1 and dead[0]['text'] == 'ExhibitionStatsTop'
          and dead[0]['at'] == 0x82B131F0 + 0x454, str(s))
    twin('real: sub_82B131F0 has 21 constructors', s['distinct_ctors'] == 21)
    r, s = of('sub_82B13710')
    check('real: sub_82B13710 = 1 guard + 14 shop names, sub_82B36560 builds 8 of them (kinds 1..7, 4 twice)',
          s['guards'] == 1 and s['distinct_names'] == 14 and sorted(x['args']['r5'] for x in r['rows'] if x['ctor'] == 0x82B36560) == [1, 2, 3, 4, 4, 5, 6, 7], str(s))
    twin('real: sub_82B13710 has 15 shop names', s['distinct_names'] == 15)


def main():
    planted()
    if '--no-real' not in sys.argv:
        real()
    nf, nt = len(qs.FAILS), len(qs.TWINS_MISSED)
    print(f'qcmpchain_selftest: {nf} failed, {nt} twins not caught')
    return 1 if nf else 2 if nt else 0


if __name__ == '__main__':
    sys.exit(main())
