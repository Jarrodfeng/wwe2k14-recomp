"""qslotgate_selftest (S111 SLOTLINTS): proves `q slotgate` on planted slot flags (no game data needed; the compiled header is ours, the flags are typed in) and one planted
twin of OURS that must raise DIFF. With the player's parts_ent.pac present it also checks the created-arena flag reader. 0 game runs.
Run:  py -I tools/q/qslotgate_selftest.py"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qslotgate as S  # noqa: E402

fails = []


def check(name, ok, detail=''):
    print(('ok   ' if ok else 'FAIL ') + name + ('' if ok else '  ' + str(detail)))
    if not ok:
        fails.append(name)


ALL = ['match', 'entrance', 'cutscene']
r = S.run_slot(240, 'g l(101) n', 200, ALL)
check('created header 240: match depends only on the tail pair word', r['looks']['match']['game'][0] == 'DEPENDS' and r['looks']['match']['game'][1] == ['[stage+21212] != 0'], r['looks']['match'])
check('created header 240: entrance depends on [stage+22120] and [0x836F3934]', 'st22120' in r['rel'] and 'w3934' in r['rel'], r['rel'])
check('created header 240: the match look does not depend on [stage+22120]', not any('22120' in c for c in r['looks']['match']['game'][1]), r['looks']['match'])
check('created header 240: cutscene (r30 by [stage+23112]) shows it like the match', r['looks']['cutscene']['game'] == r['looks']['match']['game'])
check('no DIFF on the real header', not any(x['diff'] for x in r['looks'].values()), r['looks'])

r = S.run_slot(100, 'e', 5, ALL)
check('e slot on a stock arena: hidden in the match, shown at phase 4', r['looks']['match']['game'] == ('HIDDEN', []) and r['looks']['entrance']['game'] == ('SHOWN', []) and r['looks']['cutscene']['game'] == ('SHOWN', []), r['looks'])

r = S.run_slot(50, 'g', 5, ALL)
check('g slot on a stock arena: shown in the game look, entrance depends on [0x836F3934] alone', r['looks']['match']['game'] == ('SHOWN', []) and r['looks']['entrance']['game'] == ('DEPENDS', ['[0x836F3934] != 0']), r['looks'])

r = S.run_slot(207, 'l(101) n p', 200, ALL)
check('an unflagged logo slot is shown everywhere', all(x['game'] == ('SHOWN', []) for x in r['looks'].values()), r['looks'])

r = S.run_slot(65, 'l', 5, ALL)
check('slot 65 hide range: only the match look depends on sub_822BC3C0 (r31 turns the rule off at phase 4)',
      r['rel'] == ['hide'] and r['looks']['match']['game'] == ('DEPENDS', ['sub_822BC3C0() == 0']) and r['looks']['entrance']['game'] == ('SHOWN', []), (r['rel'], r['looks']))


def planted_ours(cases):
    """The PLANT: ours forgets the g exception for 240 / 241 (an entrance without the game look hides every g slot)."""
    real = S.ours_run(cases)
    out = []
    for (slot, fl, arena, phase, st, v), skipped in zip(cases, real):
        if (fl & 8) and slot in (240, 241) and phase == 4 and not st and not v['w3934']:
            skipped = True
        out.append(skipped)
    return out


r = S.run_slot(240, 'g', 200, ALL, ours=planted_ours)
check('PLANT: ours without the 22120 exception is caught as DIFF in the entrance only', r['looks']['entrance']['diff'] and not r['looks']['match']['diff'], r['looks'])

try:
    fl = S.caen_flags(0)
except S.SlotGateError as e:
    print('skip created-arena reader (%s)' % e)
else:
    check('CAEN 0 entry 50001: slot 240 carries g', 'g' in fl.get(240, '').split(), fl.get(240))
    check('asset slot caen: the same row through asset_slot', S.asset_slot(None, ['caen', '0', '240'], None)['flags'] == [dict(slot=240, tokens=fl[240])])
try:
    S.parse_arena(['bogus'])
    check('parse_arena refuses a bogus ARENA', False)
except S.SlotGateError:
    check('parse_arena refuses a bogus ARENA', True)
check('parse_arena: caen7 / caen 7 / 12', S.parse_arena(['caen7']) == ('caen', 7, []) and S.parse_arena(['caen', '7', '240']) == ('caen', 7, ['240']) and S.parse_arena(['12']) == ('bg', 12, []))
print('RESULT', 'FAIL' if fails else 'OK')
sys.exit(1 if fails else 0)
