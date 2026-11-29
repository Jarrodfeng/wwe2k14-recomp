"""Self-test of the `thread-direct` rows of `q rcmd` (qrcmd_thread.py, S111 QMISS6): `py -I tools/q/qrcmd_thread_selftest.py [--no-real]`   (0 game runs)

A. A planted thread loop (decomp text in the real shape, invented addresses) through the production parser and row builder:
     the callee called twice (two sites, r3 = 0 and r3 = 1), a callee under `if (...)`, a tail call, a register save helper (left out), a callee that is also an
     op handler, the replay loop, a hooked callee; each with its twin (the wrong expectation must FAIL).
B. The real tree (SKIP without the q index / generated tree): the rows E1THREAD found by hand are there as `thread-direct`: sub_82C16178 and sub_82C16510 under
   `if [0x8392E968] != 0` (r3 = [0x8392E968]), sub_82C16B48 / sub_82C16C00 with r3 = 0, the replay loop sub_82BB5BE8; and `q rcmd --handler sub_82C16178`
   (empty before this lane) now answers.
Exit 0 = all pass, 1 = a check failed, 2 = a planted twin was NOT caught.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qdecomp_lines  # noqa: E402
import qrcmd_thread  # noqa: E402

FAILS, TWINS = [], []
T = qrcmd_thread.THREAD_MAIN

PLANTED = [
    '@82BB5CC0  [listing :1]',
    '  +14  call#14 sub_82300010(r3=0)',
    '  +20  call#20 sub_82300010(r3=1)',
    '  +28  call#28 __savegprlr_28(r3=0)',
    '  +30  call#30 sub_82300100(r3=in_r3)',
    '  +38  r3 = u32 [0x83300000]',
    'if ([0x83300000] != 0) {   // +40, skips to @82BB5D00',
    '  @82BB5CF0  [listing :9]',
    '    +44  call#44 sub_82300200(r3=[0x83300000])',
    '}',
    '@82BB5D00  [listing :12]',
    '  +50  call#50 sub_82300300(r3=in_r3)',
    '  +58  tail sub_82300400(r3=in_r3)',
]


def check(name, cond, detail=''):
    if cond:
        print('ok   ' + name)
    else:
        FAILS.append(name)
        print('FAIL %s %s' % (name, detail))


def twin(name, wrong_holds):
    if wrong_holds:
        TWINS.append(name)
        print('TWIN NOT CAUGHT ' + name)
    else:
        print('ok   twin %s (the wrong expectation fails)' % name)


def planted():
    fx = qdecomp_lines.parse_fx(T, PLANTED)
    edges = [(0x82300010, T + 0x14, 'call'), (0x82300010, T + 0x20, 'call'), (0x82C78DFC, T + 0x28, 'call'), (0x82300100, T + 0x30, 'call'),
             (0x82300200, T + 0x44, 'call'), (0x82300300, T + 0x50, 'call'), (0x82300400, T + 0x58, 'tail'), (qrcmd_thread.REPLAY, T + 0x60, 'call')]
    names = {0x82C78DFC: '__savegprlr_28', 0x82300010: 'bracket'}
    rows = qrcmd_thread.thread_rows(edges, fx, names, {0x82300100: ['src/x.h:9 REX_HOOK_RAW']}, {0x82300300: [73]}, helpers={0x82C78DFC})
    by = {r['func']: r for r in rows}
    check('A the register save helper is not a row', 0x82C78DFC not in by, str(sorted(by)))
    twin('A the save helper is a row', 0x82C78DFC in by)
    r = by[0x82300010]
    check('A one row per callee: two sites, args r3=0 and r3=1, the db name', [s['args'] for s in r['sites']] == [{'r3': '0'}, {'r3': '1'}] and r['name'] == 'bracket', str(r))
    twin('A the two sites are one', len(r['sites']) == 1)
    check('A a site under `if` carries its guard', by[0x82300200]['sites'][0]['guards'] == ['[0x83300000] != 0'], str(by[0x82300200]))
    check('A a site after the closed `if` has no guard', by[0x82300300]['sites'][0]['guards'] == [], str(by[0x82300300]))
    twin('A the site after the `if` is guarded', bool(by[0x82300300]['sites'][0]['guards']))
    check('A a tail call is a row marked tail', by[0x82300400]['sites'][0]['kind'] == 'tail', str(by[0x82300400]))
    check('A ours: a hooked callee names its hook; an unhooked one says so', by[0x82300100]['hooks'] == ['src/x.h:9 REX_HOOK_RAW'] and not by[0x82300010]['hooks'], '')
    check('A a callee that is also the handler of op 73 says so', by[0x82300300]['ops'] == [73], str(by[0x82300300]))
    check('A the replay loop is marked as the op rows', by[qrcmd_thread.REPLAY]['replay'], '')
    text = '\n'.join(qrcmd_thread.thread_lines(rows))
    check('A the printed rows say thread-direct, the site, the argument', 'thread-direct' in text and '+14 (0x82BB5CD4) call  r3=0' in text and 'if [0x83300000] != 0' in text, text)
    twin('A the old code (no thread rows) prints no thread-direct line', 'thread-direct' not in text)


def real():
    try:
        import q as qmod
        import qrcmd
        con = qmod.connect(qmod.DB)
    except Exception as ex:  # noqa: BLE001
        print('SKIP B (no q index: %s)' % ex)
        return
    import qdecomp
    if not os.path.isdir(qdecomp.GEN):
        print('SKIP B (no generated/ tree)')
        return
    res = qrcmd.build(con)
    by = {r['func']: r for r in res['thread']}
    for f in (0x82C16178, 0x82C16510, 0x82C16B48, 0x82C16C00, qrcmd_thread.REPLAY):
        check('B real: sub_%08X is a thread-direct row' % f, f in by, str(sorted('%X' % x for x in by)))
    g = lambda f: [(s['args'], s['guards']) for s in by[f]['sites']]  # noqa: E731
    check('B real: sub_82C16178 / sub_82C16510 under `if [0x8392E968] != 0`, r3 = [0x8392E968]',
          g(0x82C16178) == [({'r3': '[0x8392E968]'}, ['[0x8392E968] != 0'])] and g(0x82C16510) == [({'r3': '[0x8392E968]'}, ['[0x8392E968] != 0'])],
          '%s %s' % (g(0x82C16178), g(0x82C16510)))
    check('B real: the timing bracket sub_82C16B48 / sub_82C16C00 called with r3 = 0', g(0x82C16B48) == [({'r3': '0'}, [])] and g(0x82C16C00) == [({'r3': '0'}, [])],
          '%s %s' % (g(0x82C16B48), g(0x82C16C00)))
    twin('B real: sub_82C16B48 is called with r3 = 1 by the thread loop', g(0x82C16B48)[0][0] == {'r3': '1'})
    check('B real: neither drain is hooked in ours', not by[0x82C16178]['hooks'] and not by[0x82C16510]['hooks'], str(by[0x82C16178]['hooks']))


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    planted()
    if '--no-real' not in argv:
        real()
    print('qrcmd_thread_selftest: %d failed, %d twins not caught' % (len(FAILS), len(TWINS)))
    return 1 if FAILS else 2 if TWINS else 0


if __name__ == '__main__':
    sys.exit(main())
