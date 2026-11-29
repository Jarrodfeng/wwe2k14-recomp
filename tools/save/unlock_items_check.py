"""S111 MC_UNLOCK proof for tools/save/unlock_items.py: synthetic leaves only (no game data), 0 game runs.

  py -I tools/save/unlock_items_check.py      exit 0 = every arm is as expected

Arms: the HID / COS / ULK parsers read planted records back field by field; the gate text names the character / arena / COS slot;
planted faults (a wrong tag, a count that does not fit, a COS slot count above 10) must be refused or bounded.
"""
# entry: unlock_items.parse_hid / parse_cos / parse_ulk / rows
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import unlock_items as UI  # noqa: E402

FAILS = []


def arm(name, ok, detail=''):
    print('%s  %s  %s' % ('PASS' if ok else 'FAIL', name, detail))
    if not ok:
        FAILS.append(name)


def hid_leaf(recs):
    out = b'HID\x00' + struct.pack('<I', len(recs))
    for present, init, cat, sort, icon, name, desc, hint in recs:
        out += bytes([present, init, cat, 0]) + struct.pack('<hH', sort, icon) + b'\x00' * 4 + struct.pack('<III', name, desc, hint)
    return out


def cos_leaf(rows):
    out = b'COS\x00' + struct.pack('<I', len(rows))
    for char, slots, count in rows:
        w = [char, len(slots) if count is None else count]
        for text, uid in slots:
            w += [text, uid]
        w += [0, -1] * (UI.COS_SLOTS - len(slots))
        out += struct.pack('<22i', *w)
    return out


def raised(fn, *args):
    try:
        fn(*args)
    except ValueError:
        return True
    return False


def main():
    recs = [(1, 0, 5, 255, 255, 41300, 41400, 99999)] * 3 + [(1, 0, 0, 0, 3, 41303, 41403, 43503), (1, 0, 1, 1, 4, 41304, 41404, 43504),
                                                             (0, 0, 2, 255, 255, 1, 2, 3), (1, 0, 3, 2, 6, 41306, 41406, 43506)]
    hid = UI.parse_hid(hid_leaf(recs))
    arm('hid count', len(hid) == 7, str(len(hid)))
    r3 = hid[3]
    arm('hid fields', (r3['present'], r3['cat'], r3['sort'], r3['icon'], r3['name'], r3['desc'], r3['hint']) == (1, 0, 0, 3, 41303, 41403, 43503))
    arm('kinds', [UI.kind(r) for r in hid] == ['entitlement'] * 3 + ['superstar', 'arena', 'absent', 'attire'])
    cos, other = UI.parse_cos(cos_leaf([(215, [(11, -1), (12, 6), (13, 1600)], None)]))
    arm('cos slot', cos == {6: [(215, 1, 12)]}, str(cos))
    arm('cos dlc value', other == [(215, 2, 1600)], str(other))
    capped, _o = UI.parse_cos(cos_leaf([(100, [(1, 6)], 99)]))
    arm('cos slot count capped at 10', capped == {6: [(100, 0, 1)]}, str(capped))
    ulk = UI.parse_ulk(b'ULK\x00' + struct.pack('<I', 1) + struct.pack('<9h', 0, 1, 2, -1, -1, -1, -1, -1, -1))
    arm('ulk chain', ulk == [(0, [1, 2])], str(ulk))
    lines = {rec['id']: g for rec, _k, g in UI.rows(hid, cos)}
    arm('gate superstar', lines.get(3) == 'character 215', lines.get(3))
    arm('gate arena', lines.get(4) == 'arena 28', lines.get(4))
    arm('gate attire', lines.get(6) == 'character 215 slot 1', lines.get(6))
    arm('absent hidden by default', 5 not in lines)
    arm('absent listed on request', 5 in {rec['id'] for rec, _k, _g in UI.rows(hid, cos, absent=True)})
    arm('kind filter', [rec['id'] for rec, _k, _g in UI.rows(hid, cos, 'arena')] == [4])
    more = UI.parse_hid(hid_leaf([(1, 0, 15, 255, 255, 41300, 41400, 99999), (1, 0, 4, 0, 5, 1, 2, 3), (1, 0, 2, 0, 6, 1, 2, 3)]))
    arm('kinds hidden / bonus / championship', [(k, g) for _r, k, g in UI.rows(more, {})] ==
        [('hidden', '30 Years era tab'), ('bonus', 'match type 116'), ('championship', 'a title record +184')])
    arm('maps: 40 superstars, 29 arenas', (len(UI.CHAR_OF_ID), len(UI.ARENA_OF_ID)) == (40, 29))
    # planted faults: each must be refused
    arm('plant: wrong tag refused', raised(UI.parse_hid, b'XID\x00' + hid_leaf(recs)[4:]))
    arm('plant: count that does not fit refused', raised(UI.parse_hid, hid_leaf(recs)[:-1]))
    arm('plant: missing leaf refused', raised(UI.parse_cos, None))
    print('unlock_items_check: %s' % ('ALL PASS' if not FAILS else 'FAILED: %s' % '; '.join(FAILS)))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
