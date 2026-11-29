r"""qflow_pass_selftest (S111 CONSRB lane A): planted listings through qflow_pass.summary, each event kind with its twin (the case that must NOT write the row),
then the planted-mnemonic check (a pass that moves a pointer without an event must make the units fail), then with --real the agreement unit against qdecomp
on a fixed sample of functions and the pin of CONSRB section 3 case 3 (851 loads of [0x839294BC] in 497 functions) against the flow index.

    py -I tools\q\qflow_pass_selftest.py [--real] [--sample N] [--db FILE]
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qflow_pass as fp  # noqa: E402

BASE = 0x82000000
HELP = {0x83000010: '__savegprlr_27', 0x83000020: '__restgprlr_27'}
COPY = {0x83000030: (4, 3, 5)}
FAILS = []


def asm(lines, base=BASE):
    """['lwz r4,16(r3)', 'L1:', 'beq cr6,@L1', ...] -> insns [[addr, mn, ops, None]]"""
    labels, n = {}, 0
    for ln in lines:
        if ln.endswith(':'):
            labels[ln[:-1]] = base + 4 * n
        else:
            n += 1
    out, a = [], base
    for ln in lines:
        if ln.endswith(':'):
            continue
        mn, _, ops = ln.partition(' ')
        ops = re.sub(r'@(\w+)', lambda m: '0x%08x' % labels[m.group(1)], ops)
        out.append([a, mn, ops.strip(), None])
        a += 4
    return out


def run(lines, tables=(), helpers=HELP, copiers=COPY, passcls=None):
    insns = asm(lines)
    if passcls is None:
        return fp.summary(BASE, insns, helpers, set(tables), copiers)
    return passcls(BASE, insns, helpers, set(tables), copiers).run()


def site(i):
    return BASE + 4 * i


def has(rows, kind, atom, delta=None, x1=None, x2=None, x3=None, at=None):
    for r in rows:
        if r[1] == kind and r[2] == atom and (delta is None or r[3] == delta) and (x1 is None or r[4] == x1) and (x2 is None or r[5] == x2) \
                and (x3 is None or r[6] == x3) and (at is None or r[0] == at):
            return True
    return False


QUIET = [False]


def check(name, cond, rows=None):
    if not cond:
        FAILS.append(name)
        if QUIET[0]:
            return
        print('FAIL', name)
        if rows is not None:
            for r in rows:
                print('    ', r)


def units(passcls=None, quiet=False):
    """-> the list of failed unit names"""
    FAILS.clear()
    QUIET[0] = quiet
    G = 0x83930000
    R = lambda lines, **k: run(lines, passcls=passcls, **k)

    # R / W
    r = R(['lwz r4,16(r3)', 'stw r4,20(r3)', 'blr'])
    check('R at a0+16', has(r, 'R', 'a0', 16, 4, 0, 0), r)
    check('W at a0+20', has(r, 'W', 'a0', 20, 4, 0, 0), r)
    r = R(['stwu r1,-96(r1)', 'stw r3,16(r1)', 'lwz r4,16(r1)', 'li r5,16', 'lwz r6,0(r5)', 'blr'])
    check('twin: stack slot and a small constant base write no R / W row', not any(x[1] in 'RW' for x in r), r)
    r = R(['lis r11,-31853', 'lwz r3,-27428(r11)', 'lfs f0,-27424(r11)', 'blr'])
    check('R at a constant (K) base, 4 bytes, and the float load flagged', has(r, 'R', 'K', G - 27428, 4, 0, 0) and has(r, 'R', 'K', G - 27424, 4, 0, 1), r)
    r = R(['rlwinm r5,r4,2,0,29', 'lwzx r6,r3,r5', 'blr'])
    check('indexed R: base a0, stride 4 on a1 (the shift is modelled), flags idx', has(r, 'R', 'a0', 0, 4, 4, 8), r)
    r = R(['lwzu r5,8(r3)', 'lwz r6,0(r3)', 'blr'])
    check('update form: R a0+8 flagged, r3 then holds a0+8', has(r, 'R', 'a0', 8, 4, 0, 4) and has(r, 'R', 'a0', 8, 4, 0, 0), r)

    r = R(['stwu r5,8(r3)', 'lwz r6,0(r3)', 'blr'])
    check('store update form: W a0+8 flagged, r3 then holds a0+8', has(r, 'W', 'a0', 8, 4, 0, 4) and has(r, 'R', 'a0', 8, 4, 0, 0), r)
    r = R(['stwux r5,r3,r4', 'lwz r6,0(r3)', 'blr'])
    check('stwux: the base moves to a0 + a1 (an index form: R on a0 with stride 1, not a plain a0)', has(r, 'R', 'a0', 0, 4, 1, 0) and not has(r, 'R', 'a0', 0, 4, 0, 0), r)
    r = R(['b @T', 'L:', 'lwz r6,0(r3)', 'addi r3,r3,4', 'T:', 'cmpwi cr6,r3,0', 'bne cr6,@L', 'blr'])
    check('a rotated loop (the jump from before the head enters at the test): the head state meets that entry (phi with the a0 copy)',
          has(r, 'R', 'p:%X:r3' % site(1), 0) and has(r, 'C', 'a0', 0, 'p:%X:r3' % site(1)), r)
    r = R(['b @T', 'L:', 'lwz r6,0(r4)', 'T:', 'cmpwi cr6,r3,0', 'bne cr6,@L', 'blr'])
    check('twin: a register the rotated loop never writes keeps its value', has(r, 'R', 'a1', 0), r)

    # A (arguments), T (returns), kills
    r = R(['addi r3,r3,20', 'li r4,5', 'bl 0x83000100', 'mr r5,r3', 'blr'])
    check('A: this+20 passed on (arg 0, bl, target)', has(r, 'A', 'a0', 20, 0, 0, 0x83000100, site(2)), r)
    check('twin: a constant argument is no A row', not has(r, 'A', 'K'), r)
    check('T: the call result is returned', has(r, 'T', 'r:%X' % site(2), 0), r)
    r = R(['bl 0x83000100', 'mr r4,r5', 'bl 0x83000104', 'blr'])
    check('after a direct call a register the caller reads again is its old value (mr r4,r5: a plain A row of a2), one it leaves alone is only a flagged stale row',
          has(r, 'A', 'a2', 0, 1, fp.CALL_BL, 0x83000104, site(2)) and not has(r, 'A', 'a1', at=site(2))
          and all(x[5] & fp.CALL_STALE for x in r if x[0] == site(2) and x[1] == 'A' and x[4] >= 2), r)
    # FLOWPASS review: this image's LTCG callers read volatile registers a direct callee keeps (sub_83334AF0 reads r6 = its r3 after bl 0x83333F08)
    r = R(['mr r6,r3', 'bl 0x83000100', 'std r8,0(r6)', 'lwz r9,4(r6)', 'blr'])
    check('a volatile register read after a DIRECT call is the value the callee kept (W / R on a0, not on x:dead)',
          has(r, 'W', 'a0', 0, 8, at=site(2)) and has(r, 'R', 'a0', 4, at=site(3)) and not any(x[2] == 'x:dead' for x in r), r)
    r = R(['bl 0x83000100', 'mr r3,r4', 'bl 0x83000104', 'blr'])
    check('mr of a kept register after a direct call is a real argument (sub_83318600: mr r3,r4 after bl 0x83318200)', has(r, 'A', 'a1', 0, 0, fp.CALL_BL, 0x83000104, site(2)), r)
    r = R(['bl 0x83000100', 'bl 0x83000104', 'blr'])
    check('a register left alone over a direct call reaches the next call as a FLAGGED stale argument (sub_82C5AEF8: r4 into bl 0x82C5ACB8)',
          has(r, 'A', 'a1', 0, 1, fp.CALL_BL | fp.CALL_STALE, 0x83000104, site(1)) and not has(r, 'A', 'a1', 0, 1, fp.CALL_BL, 0x83000104, site(1)), r)
    r = R(['mtctr r12', 'bctrl', 'mr r5,r4', 'bl 0x83000100', 'blr'])
    check('indirect call kills r4 too and is an A row of kind 2', has(r, 'A', 'a0', 0, 0, 2, 0, site(1)) and not has(r, 'A', 'a1', at=site(3)), r)
    r = R(['bl 0x83000010', 'lwz r4,4(r3)', 'bl 0x83000100', 'lwz r5,4(r3)', 'blr'])
    check('a save helper keeps r3; a real call replaces it', has(r, 'R', 'a0', 4, at=site(1)) and has(r, 'R', 'r:%X' % site(2), 4, at=site(3)), r)
    r = R(['mr r30,r3', 'bl 0x83000020', 'lwz r4,4(r30)', 'blr'])
    check('a restore helper gives r30 its ENTRY value back', has(r, 'R', 'e30', 4), r)
    r = R(['addi r3,r3,4', 'b 0x83000200'])
    check('tail call: A kind 1 with the target', has(r, 'A', 'a0', 4, 0, 1, 0x83000200), r)
    r = R(['cmpwi cr6,r4,0', 'beq cr6,@L', 'addi r3,r3,4', 'L:', 'blr'])
    check('twin: an internal branch is no tail call', not any(x[1] == 'A' for x in r), r)
    r = R(['addi r3,r3,4', 'mtctr r11', 'bctr'])
    check('tail bctr (no cases): A kind 3', has(r, 'A', 'a0', 4, 0, 3, 0), r)
    r = R(['addi r3,r3,12', 'blr'])
    check('T: return a0 + 12', has(r, 'T', 'a0', 12), r)
    r = R(['mr r3,r3', 'li r3,0', 'blr'])
    check('twin: a returned constant is no T row', not any(x[1] == 'T' for x in r), r)

    # H (stored pointers), V (vptr stores), B (block copies)
    r = R(['stw r4,8(r3)', 'blr'])
    check('H: a1 stored into [a0 + 8]', has(r, 'H', 'a1', 0, 'a0', 8, 0), r)
    r = R(['li r4,7', 'stw r4,8(r3)', 'blr'])
    check('twin: a stored constant is no H row', not any(x[1] == 'H' for x in r), r)
    r = R(['lis r11,-31853', 'stw r3,-27428(r11)', 'blr'])
    check('H into a global word: base K', has(r, 'H', 'a0', 0, 'K', G - 27428), r)
    tbl = 0x82010000
    r = R(['lis r11,0x8201', 'addi r11,r11,0', 'stw r11,0(r3)', 'blr'], tables=[tbl])
    check('V: a table start stored at a0 + 0', has(r, 'V', 'a0', 0, tbl), r)
    r = R(['lis r11,0x8202', 'stw r11,0(r3)', 'blr'], tables=[tbl])
    check('twin: a constant that is no table start is no V row', not any(x[1] == 'V' for x in r), r)
    r = R(['addi r3,r3,8', 'li r5,16', 'bl 0x83000030', 'blr'])
    check('B: memcpy copies FROM a1 into a0 + 8, 16 bytes', has(r, 'B', 'a1', 0, 'a0', 8, 16), r)
    r = R(['addi r3,r3,8', 'li r5,16', 'bl 0x83000100', 'blr'])
    check('twin: another callee is no block copy', not any(x[1] == 'B' for x in r), r)

    # joins: phi atom + copy rows; the old drop rule loses the use after the join
    j = ['cmpwi cr6,r6,0', 'beq cr6,@L1', 'mr r5,r3', 'b @J', 'L1:', 'mr r5,r4', 'J:', 'lwz r7,4(r5)', 'blr']
    r = R(j)
    pj = 'p:%X:r5' % site(5)
    check('C: both incoming values copied into the phi atom', has(r, 'C', 'a0', 0, pj) and has(r, 'C', 'a1', 0, pj), r)
    check('the use after the join is on the phi atom', has(r, 'R', pj, 4), r)
    j2 = ['cmpwi cr6,r6,0', 'beq cr6,@L1', 'mr r5,r3', 'b @J', 'L1:', 'mr r5,r3', 'J:', 'lwz r7,4(r5)', 'blr']
    r = R(j2)
    check('twin: both paths agree: no phi, no C row, the use is on a0', has(r, 'R', 'a0', 4) and not any(x[1] == 'C' for x in r), r)
    j3 = ['cmpwi cr6,r6,0', 'beq cr6,@L1', 'mr r5,r3', 'b @J', 'L1:', 'mr r5,r4', 'J:', 'blr']
    r = R(j3)
    check('twin: a phi nobody reads writes no C row (lazy)', not any(x[1] == 'C' for x in r), r)
    r = R(['mr r5,r3', 'lwz r6,0(r5)', 'mr r5,r4', 'lwz r7,0(r5)', 'blr'])
    check('a register reused for a second value is a different atom', has(r, 'R', 'a0', 0, at=site(1)) and has(r, 'R', 'a1', 0, at=site(3)), r)
    r = R(['cmpwi cr6,r6,0', 'beq cr6,@L1', 'li r5,0', 'b @J', 'L1:', 'mr r5,r4', 'J:', 'lwz r7,4(r5)', 'blr'])
    check('a join of a null and a pointer keeps the pointer (C from a1, no row for the 0)', has(r, 'C', 'a1', 0, pj) and not has(r, 'C', 'K'), r)
    r = R(['cmpwi cr6,r6,0', 'beq cr6,@L1', 'lis r5,0x8201', 'b @J', 'L1:', 'lis r5,0x8202', 'J:', 'lwz r7,4(r5)', 'blr'])
    check('a join of two image addresses: C rows with atom K (the loads of a global through a phi stay visible)',
          has(r, 'C', 'K', 0x82010000, pj) and has(r, 'C', 'K', 0x82020000, pj), r)

    # stack slots: a spill, a call, the reload
    r = R(['stwu r1,-96(r1)', 'stw r3,80(r1)', 'bl 0x83000100', 'lwz r5,80(r1)', 'lwz r6,4(r5)', 'blr'])
    check('spill / call / reload: the reload is a0 again', has(r, 'R', 'a0', 4, at=site(4)), r)
    r = R(['stwu r1,-96(r1)', 'stw r3,80(r1)', 'stw r4,80(r1)', 'lwz r5,80(r1)', 'lwz r6,4(r5)', 'blr'])
    check('twin: the slot written twice reloads the LAST value (a1)', has(r, 'R', 'a1', 4, at=site(4)) and not has(r, 'R', 'a0', 4), r)
    r = R(['stwu r1,-96(r1)', 'stw r3,80(r1)', 'stb r4,81(r1)', 'lwz r5,80(r1)', 'lwz r6,4(r5)', 'blr'])
    check('twin: a byte store over the slot kills it (the reload is no a0)', not has(r, 'R', 'a0', 4), r)
    r = R(['stwu r1,-96(r1)', 'stw r3,80(r1)', 'lfd f0,80(r1)', 'blr'])
    check('a float load of a slot that holds a tracked pointer is a U row', has(r, 'U', 'a0', 0, 'other') or has(r, 'U', 'a0', 0, 'float'), r)
    r = R(['stwu r1,-96(r1)', 'cmpwi cr6,r4,0', 'beq cr6,@L', 'stw r3,80(r1)', 'L:', 'lwz r5,80(r1)', 'lwz r6,4(r5)', 'blr'])
    check('a slot written on one path only: the reload is a phi (C from a0)', has(r, 'C', 'a0', 0, 'p:%X:s-16' % site(4)), r)

    # loops
    r = R(['L:', 'lwz r5,0(r3)', 'addi r3,r3,4', 'cmpwi cr6,r5,0', 'bne cr6,@L', 'blr'])
    pl = 'p:%X:r3' % site(0)
    check('loop p += 4: the read is on the phi atom, with C rows: the entry value and the back edge (phi + 4)',
          has(r, 'R', pl, 0) and has(r, 'C', 'a0', 0, pl) and has(r, 'C', pl, 4, pl), r)
    r = R(['addi r3,r3,4', 'lwz r5,0(r3)', 'blr'])
    check('twin: no loop: the same code is a plain a0 + 4', has(r, 'R', 'a0', 4) and not any(x[1] == 'C' for x in r), r)
    r = R(['L:', 'lwz r6,4(r4)', 'addi r3,r3,4', 'cmpwi cr6,r3,0', 'bne cr6,@L', 'blr'])
    check('twin: a register the loop never writes keeps its value (a1)', has(r, 'R', 'a1', 4), r)
    r = R(['stwu r1,-96(r1)', 'L:', 'lwz r5,80(r1)', 'lwz r6,4(r5)', 'stw r3,80(r1)', 'cmpwi cr6,r4,0', 'bne cr6,@L', 'blr'])
    check('a slot read in a loop BEFORE its write (written by the previous iteration): a phi with the back-edge copy',
          has(r, 'R', 'p:%X:s-16' % site(1), 4) and has(r, 'C', 'a0', 0, 'p:%X:s-16' % site(1)), r)
    r = R(['stwu r1,-96(r1)', 'O:', 'addi r7,r7,1', 'I:', 'lwz r5,80(r1)', 'lwz r6,4(r5)', 'cmpwi cr6,r6,0', 'bne cr6,@I', 'stw r3,80(r1)',
           'cmpwi cr6,r4,0', 'bne cr6,@O', 'blr'])
    check('a slot read in an INNER loop and written after it in the outer loop: the outer back edge reaches the read (C from a0)',
          has(r, 'R', 'p:%X:s-16' % site(2), 4) and has(r, 'C', 'a0', 0, 'p:%X:s-16' % site(2)), r)

    # stack address escape
    r = R(['stwu r1,-96(r1)', 'stw r4,20(r1)', 'addi r3,r1,16', 'bl 0x83000100', 'blr'])
    check('an escaped stack address: A on s (delta -80) and H of the value stored above it', has(r, 'A', 's', -80, 0, 0) and has(r, 'H', 'a1', 0, 's', -76), r)
    r = R(['stwu r1,-96(r1)', 'stw r4,20(r1)', 'bl 0x83000100', 'blr'])
    check('twin: no stack address passed: no H row', not any(x[1] == 'H' for x in r), r)
    r = R(['stwu r1,-96(r1)', 'mr r31,r4', 'addi r3,r1,16', 'bl 0x83000100', 'stw r31,20(r1)', 'stw r31,8(r1)', 'bl 0x83000104', 'blr'])
    check('a store into an ESCAPED slot after the escape is an H row (the first callee may keep the address); a slot below the escaped one is not',
          has(r, 'H', 'a1', 0, 's', -76, at=site(4)) and not has(r, 'H', 'a1', 0, 's', -88), r)
    r = R(['stwu r1,-96(r1)', 'cmpwi cr6,r5,0', 'beq cr6,@L1', 'addi r31,r1,16', 'b @J', 'L1:', 'mr r31,r30', 'J:', 'stw r4,20(r1)', 'mr r3,r31',
           'bl 0x83000100', 'blr'])
    check('a stack address that reaches a call through a PHI escapes too (C row from s: H of the values stored above it)',
          has(r, 'C', 's', -80) and has(r, 'H', 'a1', 0, 's', -76), r)

    # U rows: nothing consumed silently
    r = R(['and r4,r3,r5', 'blr'])
    check('U: an unmodelled instruction (and) on a tracked value', has(r, 'U', 'a0', 0, 'logic'), r)
    r = R(['rlwinm r4,r3,2,0,29', 'blr'])
    check('twin: a modelled shift (rlwinm sh,0,31-sh) is no U row', not any(x[1] == 'U' for x in r), r)
    r = R(['cmpwi cr6,r3,0', 'blr'])
    check('U: a compare is a cmp row', has(r, 'U', 'a0', 0, 'cmp'), r)
    r = R(['stdx r3,r4,r5', 'blr'])
    check('U: a pointer stored by an indexed store is idxstore', has(r, 'U', 'a0', 0, 'idxstore'), r)
    r = R(['std r3,0(r4)', 'blr'])
    check('U: an 8-byte store of a pointer is store8', has(r, 'U', 'a0', 0, 'store8'), r)
    r = R(['addi r4,r3,8', 'clrlwi r4,r4,16', 'lwz r5,0(r4)', 'blr'])
    check('U: clrlwi of pointer + 8 (QMISS7 narrow(): opaque, not a pass-through)', has(r, 'U', 'a0', 8, 'scale') and not has(r, 'R', 'a0'), r)
    r = R(['lis r4,0x8201', 'clrlwi r4,r4,16', 'lwz r5,0(r4)', 'blr'])
    check('twin: clrlwi of a constant is computed (0), so no K row', not any(x[1] == 'R' for x in r), r)
    r = R(['add r4,r3,r5', 'lwz r6,0(r4)', 'blr'])
    check('an index form: R on a0 with unknown-stride index a2 (stride 1), and on a2 symmetrically', has(r, 'R', 'a0', 0, 4, 1) and has(r, 'R', 'a2', 0, 4, 1), r)
    r = R(['add r4,r3,r5', 'mr r3,r4', 'bl 0x83000100', 'blr'])
    check('an index form passed on is a U scale row (never an A with a wrong offset)', has(r, 'U', 'a0', 0, 'scale') and not has(r, 'A', 'a0'), r)
    r = R(['ori r4,r3,1', 'blr'])
    check('U: ori on a pointer is logic', has(r, 'U', 'a0', 0, 'logic'), r)
    r = R(['rotlwi r4,r3,0', 'lwz r5,8(r4)', 'blr'])
    check('rotlwi rD,rA,0 is a 32-bit move (4,425 pointer-like sites in the image): R at a0+8', has(r, 'R', 'a0', 8) and not has(r, 'U', 'a0'), r)
    r = R(['rotlwi r4,r3,8', 'lwz r5,8(r4)', 'blr'])
    check('twin: rotlwi by a nonzero count is no move (U scale)', has(r, 'U', 'a0', 0, 'scale') and not has(r, 'R', 'a0'), r)
    r = R(['lvsl v6,r0,r3', 'lvsr v7,r4,r5', 'blr'])
    check('lvsl / lvsr read no memory (a permute control from the address): no R row, a U vector row on the address',
          not any(x[1] == 'R' for x in r) and has(r, 'U', 'a0', 0, 'vector') and has(r, 'U', 'a1', 0, 'vector'), r)
    r = R(['lvx v6,r0,r3', 'blr'])
    check('twin: lvx is a read (R vector row at a0)', has(r, 'R', 'a0', 0, 16, 0, fp.F_IDX | fp.F_VEC), r)
    r = R(['dcbzl r0,r3', 'dcbz r4,r5', 'blr'])
    check('dcbzl zeroes the 128-byte block that holds a0 (the generated code: ea & ~127, 128 bytes), dcbz the 32-byte one at a1 + a2',
          has(r, 'W', 'a0', 0, 128, 0, fp.F_IDX | fp.F_BLOCK) and has(r, 'W', 'a1', 0, 32, 1, fp.F_IDX | fp.F_BLOCK), r)
    r = R(['mtlr r0', 'mflr r0', 'blr'])
    check('mtlr / mflr write no row', all(x[1] == 'T' for x in r), r)
    return list(FAILS)


def lookup_units():
    """qflow_db.loads_of_global on a planted index: a load through a phi of a phi that carries the global's page; the direct-only lookup misses it"""
    import sqlite3
    import qflow_db
    lines = ['cmpwi cr6,r4,0', 'beq cr6,@L1', 'lis r11,-31853', 'b @J', 'L1:', 'mr r11,r30', 'J:', 'cmpwi cr6,r5,0', 'beq cr6,@J2', 'mr r11,r29', 'J2:',
             'lwz r3,-27428(r11)', 'lwz r6,-27432(r11)', 'ld r7,-27432(r11)', 'blr']
    g = 0x83930000 - 27428
    c = sqlite3.connect(':memory:')
    c.execute('CREATE TABLE ev(func INTEGER, site INTEGER, kind TEXT, atom TEXT, delta INTEGER, x1, x2, x3)')
    c.executemany('INSERT INTO ev VALUES (?,?,?,?,?,?,?,?)', [(BASE,) + r for r in run(lines)])
    rows = qflow_db.loads_of_global(c, g)
    phi = [r for r in rows if r[2] == 'phi']
    fails = []
    if not (len(phi) == 2 and {(r[1], r[3]) for r in phi} == {(site(8), 4), (site(10), 8)}):
        fails.append('loads_of_global: the load through a phi of a phi that carries K (+ the 8-byte one that covers it), not the neighbour word: %s' % rows)
    if c.execute("SELECT COUNT(*) FROM ev WHERE kind = 'R' AND atom = 'K' AND delta = ?", (g,)).fetchone()[0]:
        fails.append('twin: the direct-only lookup must find nothing here (else the unit proves nothing)')
    one = c.execute("SELECT COUNT(*) FROM ev e JOIN ev c ON c.func = e.func AND c.kind = 'C' AND c.x1 = e.atom AND c.atom = 'K' WHERE e.kind = 'R'").fetchone()[0]
    if one:
        fails.append('twin: a one-level phi join must miss the phi of a phi (else the closure is untested)')
    for f in fails:
        print('FAIL', f)
    return fails


# ------------------------------------------------------------------ the planted mnemonic: a pass that moves a pointer without an event
def planted_passes():
    """-> {name: Pass subclass}: each moves a pointer through one mnemonic without writing its event (the unit suite must fail on each)"""
    class AddiDropsDelta(fp.Pass):         # addi forgets its displacement: a0 + 20 is a0
        def arith(self, site, mn, p):
            if mn == 'addi' and len(p) == 3 and p[1] != 'r0':
                self.cur.d[p[0]] = self.cur.raw(p[1])
                return
            return fp.Pass.arith(self, site, mn, p)

    class AndIsMove(fp.Pass):              # `and` is a silent move (no U row)
        def arith(self, site, mn, p):
            if mn == 'and' and len(p) == 3:
                self.cur.d[p[0]] = self.cur.raw(p[1])
                return
            return fp.Pass.arith(self, site, mn, p)

    class JoinDrops(fp.Pass):              # the old rule: a join where the paths disagree forgets the register
        def merge(self, lst, a, extras=(), loopregs=(), loop=False):
            out = fp.Pass.merge(self, lst, a, extras, loopregs, loop)
            if len(lst) > 1 and not loop:
                for k, v in list(out.d.items()):
                    if v.__class__ is fp.P:
                        out.d[k] = fp.DEAD
            return out

    class SlotsForgotten(fp.Pass):         # a stack store writes no slot
        def slot_write(self, k, w, raw):
            return fp.Pass.slot_write(self, k, w, None)

    class StoreNoH(fp.Pass):               # a pointer stored with stw writes no H row
        def store_value(self, site, name, f, bs, idx):
            return None
    class MrLosesValue(fp.Pass):           # `mr` loses the value without an event (a fresh atom, no U row)
        def arith(self, site, mn, p):
            if mn == 'mr' and len(p) == 2:
                self.cur.d[p[0]] = fp.atomf('u:%X' % site)
                return
            return fp.Pass.arith(self, site, mn, p)
    class DirectCallKills(fp.Pass):        # a direct call kills like an indirect one (the register an LTCG callee keeps is lost)
        def call_kill(self, site, direct=True):
            return fp.Pass.call_kill(self, site, False)
    return {'addi drops its displacement': AddiDropsDelta, 'and is a silent move': AndIsMove, 'a join drops the register': JoinDrops,
            'a stack store writes no slot': SlotsForgotten, 'stw of a pointer writes no H row': StoreNoH, 'mr loses the value': MrLosesValue,
            'a direct call kills the kept registers': DirectCallKills}


def planted_check():
    bad = []
    for name, cls in planted_passes().items():
        fails = units(cls, True)
        if not fails:
            bad.append(name)
            print('FAIL planted pass "%s": the unit suite did not notice it' % name)
        else:
            print('planted pass "%s": caught by %d unit(s): %s' % (name, len(fails), '; '.join(fails[:2])))
    return bad


# ------------------------------------------------------------------ real: the agreement against qdecomp, the pin
def main(argv):
    real = '--real' in argv
    n_sample = int(argv[argv.index('--sample') + 1]) if '--sample' in argv else 300
    fails = units()
    fails += lookup_units()
    print('units: %d failed' % len(fails))
    bad = planted_check()
    rc = 1 if (fails or bad) else 0
    if real:
        import io
        import qflow_agree
        import qx7
        db = argv[argv.index('--db') + 1] if '--db' in argv else None
        rc |= qflow_agree.run(n_sample, db)
        # the twin: a pass that moves a pointer without an event must make the agreement fail
        con = qx7._index_con()
        funcs = qflow_agree.sample(con, 40)
        orig = fp.summary
        try:
            for name in ('addi drops its displacement', 'mr loses the value'):
                cls = planted_passes()[name]
                fp.summary = lambda fa, insns, h, t, c, cls=cls: cls(fa, insns, h, t, c).run()
                _s, badrows = qflow_agree.compare(con, 0, 0, io.StringIO(), funcs=funcs)
                nbad = sum(len(v) for v in badrows.values())
                print('agreement twin "%s": %d disagreements on %d functions' % (name, nbad, len(funcs)))
                if not nbad:
                    print('FAIL: the agreement unit did not notice the planted pass')
                    rc = 1
        finally:
            fp.summary = orig
    print('qflow_pass_selftest: %s' % ('OK' if not rc else 'FAILED'))
    return rc


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
