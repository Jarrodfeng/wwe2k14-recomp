"""Self-test of the counter-chain switch decode (S112 QSWITCH, tools/q/qswitch.py): `py -I tools/q/qswitch_selftest.py [--no-real] [--plant offbyone]`
(0 game runs)

A. Planted listings (our own invented instruction sequences in a TEMP folder, written by decomp_selftest.build_listing; no game code), each run through
   the production path (qdecomp.read_listing -> qdecomp.Func + analyse -> qswitch.for_func; the decomp text by qdecomp.render_func, the q branches
   rows by qbranches.parse of that text), each with its twin (the same check against a WRONG expectation must FAIL):
     oracle    the sub_82252EB8 shape: `cmplwi 8; bgt D; mr; mtctr; cmpwi 0; bdzf x7; bne`: 0 = the fall-through, 1..7 = the bdzf targets, 8 = the bne
               target, default D; the decomp prints `if (in_r4 != 1) {`, `if (in_r4 == 2) goto`, a `; [case] in_r4 == 3` note; the q branches row in
               case 3 has `(in_r4 == 3)` in its when, the default's row none
     bias      `addi -1; cmplwi 3; bgt; mtctr; cmpwi 0; bdzf x2; bne` on [r3+24]: the values read as [in_r3+24] 1..4
     bdz       `mtctr; bdz; bdz; b D` (no CR test): 1 / 2 -> the targets, 0 and other -> D
     mixed     a `cmpwi cr6,r3,5` + `beq` inside the chain: 5 -> its target
     loop      `mtctr; L: ...; bdnz L` is a counted loop, no switch
     guards    (review) `cmplwi; bgtlr` (values 0..M, the rest return, no `other` row), `cmplwi; lwz; bgt` (an instruction between), and the
               two that are NOT a guard: a later compare of the same field before the bgt, a `mr` onto the compared register before the bgt
     backward  (review) a case target before the chain is a case; a call between the cr6 compare and the chain leaves no switch
   The planted twin of the decoder: the counter started one off (qswitch.PLANT_START = 1) must NOT give the oracle table.
B. The settled oracles on the local tree (docs/research/s112/R100U4.md, R100EXAM1.md): sub_82252EB8 modes 0 start .. 8 looping query; sub_83361998
   the post machine [in_r3+124] 1..4 and the run machine [in_r3+100] 0..3; the decomp and q branches fold for both. A machine without generated/ or
   the q index SKIPs part B.
--plant offbyone runs everything with the counter started one off: the checks must FAIL (exit 1).
Exit 0 = all pass, 1 = a check failed, 2 = a planted twin was NOT caught.
"""
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import decomp_selftest  # noqa: E402
import qbranches  # noqa: E402
import qdecomp  # noqa: E402
import qswitch  # noqa: E402
from qslice_selftest import check, twin  # noqa: E402
import qslice_selftest as qs  # noqa: E402

ORACLE1 = {0: 0x82252F10, 1: 0x82252F2C, 2: 0x82252F44, 3: 0x82252F7C, 4: 0x82252F98, 5: 0x82252F5C, 6: 0x82252FB4, 7: 0x82252FF4, 8: 0x82252FD4}   # R100U4 mode map
ORACLE2 = {1: 0x83361A80, 2: 0x83361ABC, 3: 0x83361AFC, 4: 0x83361B1C}          # R100EXAM1: the post machine on +124
ORACLE3 = {0: 0x83361B68, 1: 0x83361B9C, 2: 0x83361C50, 3: 0x83361CC8}          # R100EXAM1: the run machine on +100


class Img:
    base, data = qdecomp.IMAGE_BASE, None

    def word(self, a):
        return None


def func(tmp, base, items):
    text, labels = decomp_selftest.build_listing(base, items)
    path = os.path.join(tmp, f'f{base:08X}.cpp')
    with open(path, 'w', encoding='utf-8') as f:
        f.write(text)
    insns, labs, first, _b = qdecomp.read_listing(path, 1, f'sub_{base:08X}', base)
    fn = qdecomp.Func(f'sub_{base:08X}', base, insns, labs, lambda a: None, Img())
    qdecomp.analyse(fn)
    return fn, labels, first


def src_table(fn, sw):
    """{case value as the decomp names it (counter + off): target}, the name"""
    nm = qswitch.name_of(fn, sw) or ('?', 0)
    return {('other' if v is None else v + nm[1]): t for v, t in qswitch.table(sw).items()}, nm[0]


def counters(fn):
    return [s for s in qswitch.for_func(fn)['switches'] if s['kind'] == 'counter']


def render(fn, first):
    lines, _s = qdecomp.render_func(fn, None, fn.name, first)
    return lines


def rows_of(fn, lines):
    hdr = f'{fn.name}  0x{fn.addr:08X}  size {4 * len(fn.insns)} ({len(fn.insns)} insns)  listing x.cpp:1'
    return qbranches.parse('\n'.join([hdr, ''] + lines))[0]


def when_at(rows, off, kind=None):
    for r in rows:
        if r['at'] == '+%X' % off and (kind is None or r['kind'] == kind):
            return r['when'] or ''
    return None


def planted():
    tmp = tempfile.mkdtemp(prefix='qswitch_selftest_')
    try:
        # ---- the oracle shape (sub_82252EB8): mode 0 falls through, 1..7 bdzf, 8 bne
        B = 0x82300000
        items = ['cmplwi cr6,r4,8', 'bgt cr6,<X>', 'mr r11,r4', 'mtctr r11', 'cmpwi cr6,r11,0'] + \
                ['bdzf 4*cr6+eq,<C%d>' % k for k in range(1, 8)] + ['bne cr6,<C8>']
        for k in range(9):
            items += [('label', 'C%d' % k), 'li r3,%d' % k, 'stw r3,0(r5)', 'blr']
        items += [('label', 'X'), 'li r3,-1', 'blr']
        fn, L, first = func(tmp, B, items)
        cs = counters(fn)
        want = {k: L['C%d' % k] for k in range(9)}
        tab, nm = src_table(fn, cs[0]) if cs else ({}, None)
        check('oracle shape: one counter switch on in_r4, 0 -> fall-through C0, 1..7 -> the bdzf targets, 8 -> the bne target, default X',
              len(cs) == 1 and tab == want and nm == 'in_r4' and cs[0]['default'] == L['X'] and cs[0]['bound'] == 8, f'{tab} {nm}')
        twin('oracle shape: mode 8 goes to C7', tab.get(8) == L['C7'])
        saved = qswitch.PLANT_START
        qswitch.PLANT_START = saved + 1
        try:
            fn2, _L, _f = func(tmp, B, items)
            c2 = counters(fn2)
            twin('the counter started one off still gives the oracle table', bool(c2) and src_table(fn2, c2[0])[0] == want)
        finally:
            qswitch.PLANT_START = saved
        lines = render(fn, first)
        txt = '\n'.join(lines)
        check('decomp: the first bdzf reads `if (in_r4 != 1) {`, the second `if (in_r4 == 2) goto`', 'if (in_r4 != 1) {' in txt and
              'if (in_r4 == 2) goto @%08X' % L['C2'] in txt and 'bdzf' not in txt, txt[:600])
        check('decomp: the block of case 3 carries `; [case] in_r4 == 3`', '; [case] in_r4 == 3  (counter switch +14)' in txt, txt[-900:])
        rows = rows_of(fn, lines)
        w3, wx = when_at(rows, L['C3'] - B + 4, 'store'), when_at(rows, L['X'] - B + 4, 'return')
        check('q branches: the store in case 3 is `when (in_r4 == 3)`, the default\'s return has no case', (w3 or '').startswith('(in_r4 == 3)')
              and wx is not None and '[case]' not in wx and 'in_r4 ==' not in wx, f'{w3!r} {wx!r}')
        twin('q branches: the store in case 3 reads in_r4 == 4', 'in_r4 == 4' in (w3 or ''))

        # ---- a bias: addi -1 in front, values 1..4 of [in_r3+24]
        B = 0x82300200
        items = ['lwz r11,24(r3)', 'addi r11,r11,-1', 'cmplwi cr6,r11,3', 'bgt cr6,<D>', 'mtctr r11', 'cmpwi cr6,r11,0',
                 'bdzf 4*cr6+eq,<B>', 'bdzf 4*cr6+eq,<C>', 'bne cr6,<E>', ('label', 'A'), 'li r3,1', 'blr', ('label', 'B'), 'li r3,2', 'blr',
                 ('label', 'C'), 'li r3,3', 'blr', ('label', 'E'), 'li r3,4', 'blr', ('label', 'D'), 'li r3,0', 'blr']
        fn, L, first = func(tmp, B, items)
        cs = counters(fn)
        tab, nm = src_table(fn, cs[0]) if cs else ({}, None)
        check('bias: [in_r3+24] 1 -> A (fall-through), 2 -> B, 3 -> C, 4 -> E (bne)', tab == {1: L['A'], 2: L['B'], 3: L['C'], 4: L['E']}
              and nm == '[in_r3+24]', f'{tab} {nm}')
        twin('bias: the values start at 0', 0 in tab)
        txt = '\n'.join(render(fn, first))
        check('bias decomp: `if ([in_r3+24] != 2) {` and `; [case] [in_r3+24] == 4`', 'if ([in_r3+24] != 2) {' in txt and
              '; [case] [in_r3+24] == 4' in txt, txt[:700])

        # ---- bdz with no CR test
        B = 0x82300400
        items = ['mtctr r3', 'bdz <A>', 'bdz <B>', 'b <D>', ('label', 'A'), 'li r3,1', 'blr', ('label', 'B'), 'li r3,2', 'blr', ('label', 'D'), 'li r3,0', 'blr']
        fn, L, first = func(tmp, B, items)
        cs = counters(fn)
        tab, nm = src_table(fn, cs[0]) if cs else ({}, None)
        check('bdz: 1 -> A, 2 -> B, 0 and other -> D', tab == {0: L['D'], 1: L['A'], 2: L['B'], 'other': L['D']} and nm == 'in_r3', f'{tab} {nm}')
        twin('bdz: 0 -> A', tab.get(0) == L['A'])

        # ---- a compare branch inside the chain
        B = 0x82300600
        items = ['mtctr r3', 'cmpwi cr6,r3,5', 'beq cr6,<F>', 'bdz <A>', 'bdz <B>', 'b <D>', ('label', 'A'), 'li r3,1', 'blr', ('label', 'B'), 'li r3,2', 'blr',
                 ('label', 'F'), 'li r3,5', 'blr', ('label', 'D'), 'li r3,0', 'blr']
        fn, L, first = func(tmp, B, items)
        cs = counters(fn)
        tab, nm = src_table(fn, cs[0]) if cs else ({}, None)
        check('mixed: 5 -> F (beq), 1 -> A, 2 -> B, 0 / other -> D', tab == {0: L['D'], 1: L['A'], 2: L['B'], 5: L['F'], 'other': L['D']}, f'{tab}')
        twin('mixed: 5 -> D', tab.get(5) == L['D'])

        # ---- a counted loop is no switch
        B = 0x82300800
        items = ['li r0,0', 'mtctr r5', ('label', 'L'), 'stw r0,0(r3)', 'addi r3,r3,4', 'bdnz <L>', 'blr']
        fn, L, first = func(tmp, B, items)
        check('loop: `mtctr; L: ...; bdnz L` is no switch', counters(fn) == [], str(counters(fn))[:200])

        # ---- review (S112 QSWITCH): the guard the chain sits behind, in the shapes the game uses besides `cmplwi; bgt` side by side
        def guarded(B, front, tail=()):
            items = front + ['cmpwi cr6,r11,0', 'bdzf 4*cr6+eq,<B>', 'bdzf 4*cr6+eq,<C>', 'bne cr6,<E>', ('label', 'A'), 'li r3,1', 'blr',
                             ('label', 'B'), 'li r3,2', 'blr', ('label', 'C'), 'li r3,3', 'blr', ('label', 'E'), 'li r3,4', 'blr', ('label', 'D'), 'li r3,0',
                             'blr'] + list(tail)
            fn, L, first = func(tmp, B, items)
            cs = counters(fn)
            return fn, L, first, cs, (src_table(fn, cs[0])[0] if cs else {})
        want = lambda L: {0: L['A'], 1: L['B'], 2: L['C'], 3: L['E']}   # noqa: E731
        # a conditional return as the guard (sub_8226A630, sub_8283A990: `cmplwi cr6,r11,5; bgtlr cr6; mtctr r11`): values 0..3, the rest return
        fn, L, first, cs, tab = guarded(0x82300A00, ['lwz r11,8(r3)', 'cmplwi cr6,r11,3', 'bgtlr cr6', 'mtctr r11'])
        check('bgtlr guard: bound 3, values 0..3, no `other` row, the default returns', tab == want(L) and cs[0]['bound'] == 3 and
              cs[0]['default'] is None and cs[0]['default_ret'], f'{tab} {cs and (cs[0]["bound"], cs[0]["default"])}')
        twin('bgtlr guard: an `other` row (every unlisted value -> the bne target)', 'other' in tab)
        out = []
        qswitch.print_counter(fn.name, fn.addr, [dict(cs[0], name='x', off=0, at=0, effects={}, default_effect='')], out.append)
        check('bgtlr guard: q switch prints `else returns`', 'else returns' in out[0], out[0])
        # an instruction between the bound compare and its bgt (sub_8273D0C0 +5C: `cmplwi cr6,r11,4; lwz r3,..; bgt cr6,D`)
        fn, L, first, cs, tab = guarded(0x82300C00, ['lwz r11,8(r3)', 'cmplwi cr6,r11,3', 'lwz r3,0(r5)', 'bgt cr6,<D>', 'mtctr r11'])
        check('guard with an instruction between the compare and the bgt: bound 3, default D', tab == want(L) and cs[0]['bound'] == 3 and
              cs[0]['default'] == L['D'], f'{tab} {cs and (cs[0]["bound"], cs[0]["default"])}')
        twin('guard with an instruction between: an `other` row', 'other' in tab)
        # the bgt reads a LATER compare of the same field: no bound (planted twin of the reach above)
        fn, L, first, cs, tab = guarded(0x82300E00, ['lwz r11,8(r3)', 'cmplwi cr6,r11,3', 'cmpwi cr6,r5,0', 'bgt cr6,<D>', 'mtctr r11'])
        check('a bgt after a later compare of the field is no guard: values 0..3 + other', bool(cs) and cs[0]['bound'] is None and 'other' in tab, f'{tab}')
        fn, L, first, cs, tab = guarded(0x82301600, ['lwz r11,8(r3)', 'cmplwi cr6,r11,3', 'fcmpu cr6,f1,f2', 'bgt cr6,<D>', 'mtctr r11'])
        check('a bgt after a float compare of the field (fcmpu cr6) is no guard', bool(cs) and cs[0]['bound'] is None, f'{tab}')
        B = 0x82301800
        items = ['mtctr r11', 'cmpwi cr6,r11,0', 'fcmpu cr6,f1,f2', 'bdzf 4*cr6+eq,<B>', 'bdzf 4*cr6+eq,<C>', 'bne cr6,<E>', ('label', 'A'), 'li r3,1',
                 'blr', ('label', 'B'), 'li r3,2', 'blr', ('label', 'C'), 'li r3,3', 'blr', ('label', 'E'), 'li r3,4', 'blr']
        fn, L, first = func(tmp, B, items)
        check('an fcmpu cr6 between the switch compare and the bdzf: cr6 is not the switch value, no switch', counters(fn) == [], str(counters(fn))[:200])
        # `mr r11,r4` between the compare and the bgt: the compare read the OLD r11, so no bound
        fn, L, first, cs, tab = guarded(0x82301000, ['lwz r11,8(r3)', 'cmplwi cr6,r11,3', 'mr r11,r4', 'bgt cr6,<D>', 'mtctr r11'])
        check('a compare of the register before `mr r11,r4` is no guard of the new r11', bool(cs) and cs[0]['bound'] is None, f'{tab}')
        twin('the compare before the mr taken as the bound', bool(cs) and cs[0]['bound'] == 3)
        # a case target BEFORE the chain (sub_82450B08 +2DC: bdzf to the shared exit above it) is still a switch
        B = 0x82301200
        items = [('label', 'P'), 'li r3,9', 'blr', 'lwz r11,8(r3)', 'cmplwi cr6,r11,3', 'bgt cr6,<P>', 'mtctr r11', 'cmpwi cr6,r11,0',
                 'bdzf 4*cr6+eq,<B>', 'bdzf 4*cr6+eq,<P>', 'bne cr6,<E>', ('label', 'A'), 'li r3,1', 'blr', ('label', 'B'), 'li r3,2', 'blr',
                 ('label', 'E'), 'li r3,4', 'blr']
        fn, L, first = func(tmp, B, items)
        cs = counters(fn)
        tab = src_table(fn, cs[0])[0] if cs else {}
        check('a case target before the chain: 0 -> A, 1 -> B, 2 -> P (backward), 3 -> E', tab == {0: L['A'], 1: L['B'], 2: L['P'], 3: L['E']}, f'{tab}')
        # a call between the compare and the chain clobbers cr6: the bdzf cannot be read, no switch
        B = 0x82301400
        items = ['lwz r31,8(r3)', 'cmpwi cr6,r31,0', 'bl 0x82000000', 'mtctr r31', 'bdzf 4*cr6+eq,<B>', 'bdzf 4*cr6+eq,<C>', 'bne cr6,<E>',
                 ('label', 'A'), 'li r3,1', 'blr', ('label', 'B'), 'li r3,2', 'blr', ('label', 'C'), 'li r3,3', 'blr', ('label', 'E'), 'li r3,4', 'blr']
        fn, L, first = func(tmp, B, items)
        check('a call between the cr6 compare and the chain: no switch read off the clobbered cr6', counters(fn) == [], str(counters(fn))[:200])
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
        fn = qswitch.func_of(con, addr)
        r = qdecomp.decompile(con, addr, use_cache=False)
        hdr = f'{name}  0x{addr:08X}  size {r["size"]} ({r["insns"]} insns)  listing {r["listing"]}'
        rows = qbranches.parse('\n'.join([hdr, ''] + r['lines']))[0]
        return fn, [src_table(fn, s) for s in counters(fn)], '\n'.join(r['lines']), rows
    fn, tabs, txt, rows = of('sub_82252EB8')
    check('real: sub_82252EB8 = one counter switch on in_r4, modes 0 start .. 8 looping query (R100U4 mode map)', tabs == [(ORACLE1, 'in_r4')], str(tabs)[:400])
    twin('real: sub_82252EB8 mode 5 -> +C4', bool(tabs) and tabs[0][0].get(5) == 0x82252F7C)
    w74, wC8 = when_at(rows, 0x74, 'call'), when_at(rows, 0xC8, 'call')
    check('real: q branches sub_82252EB8 +74 when (in_r4 == 1), +C8 when (in_r4 == 3); the decomp has no bdzf left',
          (w74 or '').startswith('(in_r4 == 1)') and (wC8 or '').startswith('(in_r4 == 3)') and 'bdzf' not in txt, f'{w74!r} {wC8!r}')
    fn, tabs, txt, rows = of('sub_83361998')
    check('real: sub_83361998 = the post machine [in_r3+124] 1..4 and the run machine [in_r3+100] 0..3 (R100EXAM1)',
          tabs == [(ORACLE2, '[in_r3+124]'), (ORACLE3, '[in_r3+100]')], str(tabs)[:400])
    twin('real: sub_83361998 post machine starts at 0', bool(tabs) and 0 in tabs[0][0])
    w114, w1A0 = when_at(rows, 0x114, 'store'), when_at(rows, 0x1A0, 'store')
    check('real: q branches sub_83361998 +114 `[in_r3+124] = 2` when ([in_r3+124] == 1), +1A0 `= 0` when ([in_r3+124] == 4)',
          (w114 or '').startswith('([in_r3+124] == 1)') and (w1A0 or '').startswith('([in_r3+124] == 4)'), f'{w114!r} {w1A0!r}')


def main():
    if '--plant' in sys.argv and sys.argv[sys.argv.index('--plant') + 1:][:1] == ['offbyone']:
        qswitch.PLANT_START = 1
        print('planted: the counter starts one off (the checks must FAIL)')
    planted()
    if '--no-real' not in sys.argv:
        real()
    nf, nt = len(qs.FAILS), len(qs.TWINS_MISSED)
    print(f'qswitch_selftest: {nf} failed, {nt} twins not caught')
    return 1 if nf else 2 if nt else 0


if __name__ == '__main__':
    sys.exit(main())
