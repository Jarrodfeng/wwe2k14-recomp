"""Self-test of `q rcmd` (qrcmd.py, S111 RCMDTABLE): `py -I tools/q/qrcmd_selftest.py [--no-real]`   (0 game runs)

A. Planted listings (invented instruction sequences in a TEMP folder, written by decomp_selftest.build_listing; no game code), each through the production
   functions (qdecomp.read_listing -> qrcmd.dispatch_cases / walk_case / scan_appender / loop_ops), each with its twin (the wrong expectation must FAIL):
     interpreter  a 4-way `bctr` switch: case 0 `r3 = record; bl H` -> handler H; case 1 inline (device getter, reads +16 / +20, writes *[+20]);
                  case 2 inline passing &record+16; case 3 = the epilogue (no case)
     appenders    the caller's buffer moved to r31 behind a register save helper (op 7, 32 B), a list slot (`rlwinm ..,4,0,27` + `add`; op 3,
                  16 B), a `stwx` slot with a variable size (op 21); NOT appenders: the 68-byte descriptor writer, an entry register reloaded first
     replay loop  `cmpwi rX,105` / `cmpwi rX,104` + `beq`: the loop's own opcodes
     ours         the replay_native.h row parser and the GAP rule (missing row, wrong handler, Exit for a recorded opcode, Exit for a loop opcode)
B. The real table on the local tree (a machine without generated/ or the q index SKIPs): op 15 = sub_82BB41E8 recorded by sub_82BB10C0 (32 B),
   op 3 recorded by sub_82C28798, op 19 by sub_82C1B350 (variable), 85 opcodes with an appender, the 15 cased opcodes with none, 0 GAP.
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
import qrcmd  # noqa: E402

FAILS, TWINS_MISSED = [], []

GETTER = qrcmd.GETTER
HELPER = 0x82C78DFC
NO_APPENDER = [1, 7, 11, 50, 51, 54, 55, 56, 57, 61, 62, 63, 66, 67, 70]


def check(name, cond, detail=''):
    if not cond:
        FAILS.append(f'{name}: {detail}')
        print(f'FAIL {name} {detail}')
    else:
        print(f'ok   {name}')


def twin(name, cond):
    """a planted wrong expectation: cond is the check run against it; it must be False"""
    if cond:
        TWINS_MISSED.append(name)
        print(f'TWIN NOT CAUGHT {name}')
    else:
        print(f'ok   twin {name} (the wrong expectation fails)')


def listing(tmp, base, items, name=None):
    text, labels = decomp_selftest.build_listing(base, items, name)
    path = os.path.join(tmp, f'f{base:08X}.cpp')
    with open(path, 'w', encoding='utf-8') as f:
        f.write(text)
    insns, _labs, _a, _b = qdecomp.read_listing(path, 1, name or f'sub_{base:08X}', base)
    return insns, labels


def planted_interpreter(tmp):
    D = 0x82300000
    decomp_selftest.CASES['bctr '] = ['A', 'B', 'C', 'E']
    try:
        items = ['mflr r12', 'mr r30,r3', 'mr r31,r4', 'lwz r11,0(r4)', 'lwz r11,0(r11)', 'cmplwi cr6,r11,3', 'bgt cr6,<E>',
                 'lis r12,-32208', 'rlwinm r0,r11,2,0,29', 'addi r12,r12,256', 'lwzx r0,r12,r0', 'mtctr r0', 'bctr ',
                 ('label', 'A'), 'lwz r3,0(r31)', 'bl 0x82310000', 'b <E>',
                 ('label', 'B'), 'lis r11,-31853', 'lwz r31,0(r31)', 'lwz r3,-26008(r11)', f'bl 0x{GETTER:08x}', 'lwz r4,16(r31)', 'lwz r31,20(r31)',
                 'bl 0x82310100', 'stw r3,0(r31)', 'b <E>',
                 ('label', 'C'), 'lwz r11,0(r31)', 'addi r4,r11,16', 'bl 0x82310200', 'b <E>',
                 ('label', 'E'), 'addi r1,r1,112', 'blr']
        insns, L = listing(tmp, D, items)
    finally:
        decomp_selftest.CASES.pop('bctr ', None)
    cases, bound, holder, epi = qrcmd.dispatch_cases(insns)
    check('interpreter: 4 cases, bound 3, holder r31, epilogue = E', cases == [L['A'], L['B'], L['C'], L['E']] and bound == 3 and holder == 'r31'
          and epi == L['E'], f'{[hex(c) for c in cases]} {bound} {holder} {epi}')
    a = qrcmd.walk_case(insns, L['A'], holder, epi)
    check('case 0: r3 = record; bl 0x82310000 -> one call, r3 is the record, no record word read', a['calls'] == [0x82310000] and a['r3_record']
          and not a['reads'], str(a))
    twin('case 0 calls 0x82310100', a['calls'] == [0x82310100])
    b = qrcmd.walk_case(insns, L['B'], holder, epi)
    check('case 1: the getter is left out; calls 0x82310100; reads +16 / +20; writes *[+20]; r3 is not the record', b['calls'] == [0x82310100]
          and [o for o, _w in b['reads']] == [16, 20] and b['writes'] == [20] and not b['r3_record'], str(b))
    twin('case 1 writes through +16', b['writes'] == [16])
    c = qrcmd.walk_case(insns, L['C'], holder, epi)
    check('case 2: passes &record+16 to 0x82310200', c['passes'] == [16] and c['calls'] == [0x82310200] and not c['r3_record'], str(c))
    twin('case 2 passes &record+20', c['passes'] == [20])


def planted_appenders(tmp):
    ap1 = ['mflr r12', f'bl 0x{HELPER:08x}', 'mr r31,r3', 'li r29,7', 'stw r29,0(r31)', 'li r6,1', 'stw r6,8(r31)', 'blr']
    insns, _L = listing(tmp, 0x82320000, ap1)
    got = qrcmd.scan_appender(insns, helpers={HELPER})
    check('appender (buffer, behind the save helper): op 7, 32 B, form buffer', [(x['op'], x['size_slots'], x['form']) for x in got] == [(7, 1, 'buffer')],
          str(got))
    twin('appender records op 8', [x['op'] for x in got] == [8])
    check('appender: without the helper set the helper call clobbers r3 (nothing found)', qrcmd.scan_appender(insns) == [], str(qrcmd.scan_appender(insns)))
    ap2 = ['lwz r11,0(r10)', 'lwz r9,4(r10)', 'rlwinm r9,r9,4,0,27', 'add r11,r9,r11', 'li r7,3', 'stw r7,0(r11)', 'li r6,0', 'stw r6,8(r11)', 'blr']
    insns, _L = listing(tmp, 0x82320100, ap2)
    got = qrcmd.scan_appender(insns)
    check('appender (list slot): op 3, 16 B, form slot', [(x['op'], x['size_slots'], x['form']) for x in got] == [(3, 0, 'slot')], str(got))
    twin('the slot record is 32 B', bool(got) and got[0]['size_slots'] == 1)
    ap3 = ['lwz r11,0(r12)', 'rlwinm r10,r9,4,0,27', 'add r31,r10,r11', 'li r29,21', 'stwx r29,r10,r11', 'addi r7,r6,1', 'stw r7,8(r31)', 'blr']
    insns, _L = listing(tmp, 0x82320200, ap3)
    got = qrcmd.scan_appender(insns)
    check('appender (stwx slot): op 21, variable size from r7', [(x['op'], x['size_slots'], x['size_reg']) for x in got] == [(21, None, 'r7')], str(got))
    fake = ['mulli r9,r5,68', 'add r11,r9,r10', 'li r8,0', 'stw r8,0(r11)', 'stw r8,8(r11)', 'blr']
    insns, _L = listing(tmp, 0x82320300, fake)
    got = qrcmd.scan_appender(insns)
    check('not an appender: the 68-byte descriptor writer (no cursor shift)', got == [], str(got))
    twin('the descriptor writer is an op-0 appender', [x['op'] for x in got] == [0])
    fake2 = ['lwz r3,0(r3)', 'li r5,9', 'stw r5,0(r3)', 'stw r5,8(r3)', 'blr']
    insns, _L = listing(tmp, 0x82320400, fake2)
    check('not an appender: the entry register was reloaded before the store', qrcmd.scan_appender(insns) == [], str(qrcmd.scan_appender(insns)))


def planted_loop_and_ours(tmp):
    items = ['lwz r3,0(r9)', 'cmpwi cr6,r3,105', 'beq cr6,<X>', 'lwz r11,0(r9)', 'cmpwi cr6,r11,104', 'beq cr6,<Y>', 'cmpwi cr6,r11,7', 'beq cr6,<Y>',
             ('label', 'Y'), 'blr', ('label', 'X'), 'blr']
    insns, L = listing(tmp, 0x82330000, items)
    got = qrcmd.loop_ops(insns)
    check('replay loop: 105 -> X, 104 -> Y (7 is outside the loop range)', [(v, t) for v, _a, t in got] == [(105, L['X']), (104, L['Y'])], str(got))
    twin('replay loop: 104 -> X', [(v, t) for v, _a, t in got][1:] == [(104, L['X'])])
    text = ('#define WWE2K14_RENDER_OP_TABLE(T) \\\n  T(0, Exit, nullptr, 0) \\\n  T(3, Call, sub_82300010, 0x82300020) \\\n'
            '  T(9, Fall, nullptr, 0) \\\n  T(104, Exit, nullptr, 0)\n// T(5, Call, sub_82300030, 0x1) a comment\n')
    rows = qrcmd.replay_rows(text)
    check('ours: four rows parsed (a commented row is not one)', sorted(rows) == [0, 3, 9, 104] and rows[3][:2] == ('Call', 0x82300010), str(rows))
    # ours_status(op, the game case's handler (None = inline or no case), the game case is empty (the epilogue), rows, the loop handles op)
    check('ours: the same handler is no GAP', qrcmd.ours_status(3, 0x82300010, False, rows) == '', qrcmd.ours_status(3, 0x82300010, False, rows))
    check('ours: another handler is a GAP', qrcmd.ours_status(3, 0x82300040, False, rows).startswith('GAP: our row calls'), '')
    check('ours: a missing row is a GAP', qrcmd.ours_status(5, 0x82300030, False, rows).startswith('GAP: no row'), '')
    check('ours: Call for an inline game case is a GAP (the case is not `r3 = record; bl X`)',
          qrcmd.ours_status(3, None, False, rows).startswith('GAP: our row calls'), qrcmd.ours_status(3, None, False, rows))
    check('ours: Call for an empty game case is a GAP', qrcmd.ours_status(3, None, True, rows).startswith('GAP: our row calls'), '')
    check('ours: Exit for a cased opcode is a GAP, appender or not (a record the census finds would be dropped)',
          qrcmd.ours_status(0, None, False, rows).startswith('GAP: our row is Exit'), qrcmd.ours_status(0, None, False, rows))
    check('ours: Exit for an empty game case is no GAP', qrcmd.ours_status(0, None, True, rows) == '', qrcmd.ours_status(0, None, True, rows))
    check('ours: Exit for a loop opcode is no GAP', qrcmd.ours_status(104, None, True, rows, loop_handled=True) == '', '')
    twin('ours: Fall is a GAP', qrcmd.ours_status(9, None, False, rows) != '')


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
    res = qrcmd.build(con)
    ops = {r['op']: r for r in res['ops']}

    def apps(op):
        return [(a['func'], a['size_slots']) for a in ops[op]['appenders']]
    check('real: 106 rows (0..104 cased, 105 the loop), bound 104', len(ops) == 106 and res['bound'] == 104, f'{len(ops)} {res["bound"]}')
    check('real: op 15 handler sub_82BB41E8, recorded by sub_82BB10C0 (32 B)', ops[15]['handler'] == 0x82BB41E8 and apps(15) == [(0x82BB10C0, 1)],
          f'{ops[15]["handler"]} {apps(15)}')
    twin('real: op 15 handler sub_82BB4180', ops[15]['handler'] == 0x82BB4180)
    check('real: op 3 recorded by sub_82C28798 (32 B); op 19 by sub_82C1B350 (variable)', apps(3) == [(0x82C28798, 1)] and apps(19) == [(0x82C1B350, None)],
          f'{apps(3)} {apps(19)}')
    n_app = sum(1 for r in res['ops'] if r['appenders'])
    none = [r['op'] for r in res['ops'] if not r['appenders'] and not r['empty']]
    check('real: 85 opcodes with an appender; the cased opcodes with none = 1 7 11 50 51 54-57 61-63 66 67 70', n_app == 85 and none == NO_APPENDER,
          f'{n_app} {none}')
    twin('real: op 7 has an appender', 7 not in none)
    gaps = [(r['op'], r['ours']) for r in res['ops'] if r['ours']]
    check('real: no GAP between the game cases and our dispatch table', gaps == [], str(gaps))
    check('real: the replay loop handles 104 and 105 itself', [r['op'] for r in res['ops'] if r['loop']] == [104, 105], '')


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    tmp = tempfile.mkdtemp(prefix='qrcmd_selftest_')
    try:
        planted_interpreter(tmp)
        planted_appenders(tmp)
        planted_loop_and_ours(tmp)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    if '--no-real' not in argv:
        real()
    nf, nt = len(FAILS), len(TWINS_MISSED)
    print(f'qrcmd_selftest: {nf} failed, {nt} twins not caught')
    return 1 if nf else 2 if nt else 0


if __name__ == '__main__':
    sys.exit(main())
