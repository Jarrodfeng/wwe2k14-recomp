"""S111 MC_UNLOCK: print the game's unlock id table (what each unlock id 0..195 is, and what it gates) to the console.

  py -I tools/save/unlock_items.py [--pac PATH] [--kind KIND] [--names] [--absent]

Reads the player's own pac\\misc01_Start.pac at run time (leaf 6 `HID`: the 196 per-id records; leaf 5 `COS`: the attire slots;
leaf 7 `ULK`: the unlock chain) through tools\\wm30\\pac.py, and prints one line per id: the id, its category, the panel sort key, the
icon index, the name / description / hint text ids, and what gates it (the character id of a superstar, the arena id of an arena, the
(character, slot) of an attire). --names adds the English strings from the string packs (tools\\q\\qmenu.py _string_table). It never
writes a file: the output is game-derived (print it, never commit it). Layout and readers: docs\\formats\\unlock_table.md.
KIND = superstar | arena | championship | attire | bonus | entitlement | hidden.
"""
# entry: parse_hid / parse_cos / parse_ulk / rows / main
import argparse
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)

IDS = 196
REC = 24
COS_REC = 88
COS_SLOTS = 10
KINDS = {0: 'superstar', 1: 'arena', 2: 'championship', 3: 'attire', 4: 'bonus', 5: 'entitlement', 15: 'hidden'}

# The superstar gate character_available_check sub_822BCFB8: character id -> unlock id (read from its compare tree; MC_UNLOCK).
CHAR_OF_ID = {58: 101, 9: 109, 94: 114, 65: 115, 5: 119, 37: 130, 19: 136, 31: 138, 70: 144, 45: 145, 164: 156, 103: 160, 43: 177,
              34: 193, 7: 196, 13: 197, 39: 198, 3: 215, 6: 249, 40: 250, 52: 251, 24: 253, 44: 334, 47: 335, 11: 336, 63: 344,
              159: 346, 80: 347, 61: 348, 102: 349, 67: 351, 88: 356, 99: 357, 68: 358, 90: 361, 91: 362, 77: 363, 109: 364, 84: 365,
              135: 374}
# The arena gate sub_822BE318: arena 15 -> 136, arenas 28..55 -> these ids in order (MC_UNLOCK).
_ARENA_IDS = (4, 8, 17, 21, 25, 29, 32, 38, 41, 49, 53, 54, 59, 62, 64, 71, 73, 78, 86, 92, 96, 100, 105, 111, 119, 120, 126, 132)
ARENA_OF_ID = {u: 28 + k for k, u in enumerate(_ARENA_IDS)}
ARENA_OF_ID[136] = 15


def _counted(leaf, tag, stride):
    """(count, base) of a counted leaf: 4-byte tag, LE u32 count at +4, records from +8; refuses a short or mis-tagged leaf."""
    if leaf is None or len(leaf) < 8 or leaf[:4] != tag:
        raise ValueError('not a %r leaf' % tag)
    n = struct.unpack_from('<I', leaf, 4)[0]
    if len(leaf) < 8 + stride * n:
        raise ValueError('%r leaf: %d records do not fit in %d bytes' % (tag, n, len(leaf)))
    return n, 8


def parse_hid(leaf):
    """The per-id records of leaf 6: a list of dicts in id order."""
    n, base = _counted(leaf, b'HID\x00', REC)
    out = []
    for i in range(n):
        o = base + REC * i
        present, init, cat, b3 = leaf[o], leaf[o + 1], leaf[o + 2], leaf[o + 3]
        sort, icon = struct.unpack_from('<hH', leaf, o + 4)
        name, desc, hint = struct.unpack_from('<III', leaf, o + 12)
        out.append({'id': i, 'present': present, 'init': init, 'cat': cat, 'b3': b3, 'sort': sort, 'icon': icon,
                    'b8': leaf[o + 8:o + 12], 'name': name, 'desc': desc, 'hint': hint})
    return out


def parse_cos(leaf):
    """The attire slots of leaf 5: {unlock id: [(character id, slot, slot text id)]} for the slots naming 0..195, and the other values."""
    n, base = _counted(leaf, b'COS\x00', COS_REC)
    by_id, other = {}, []
    for r in range(n):
        w = struct.unpack_from('<22i', leaf, base + COS_REC * r)
        for s in range(min(w[1], COS_SLOTS)):
            text, uid = w[2 + 2 * s], w[3 + 2 * s]
            if 0 <= uid < IDS:
                by_id.setdefault(uid, []).append((w[0], s, text))
            elif uid != -1:
                other.append((w[0], s, uid))
    return by_id, other


def parse_ulk(leaf):
    """The unlock chain of leaf 7: [(trigger id, [ids it also sets])]."""
    n, base = _counted(leaf, b'ULK\x00', 18)
    out = []
    for r in range(n):
        w = struct.unpack_from('<9h', leaf, base + 18 * r)
        ids = []
        for v in w[1:]:
            if v == -1:
                break
            ids.append(v)
        out.append((w[0], ids))
    return out


def kind(rec):
    return KINDS.get(rec['cat'], 'cat%d' % rec['cat']) if rec['present'] else 'absent'


def gate(rec, cos):
    """What gates the id, in our words (the readers: docs\\formats\\unlock_table.md)."""
    i, k = rec['id'], kind(rec)
    if k == 'superstar':
        return 'character %s' % CHAR_OF_ID.get(i, '?')
    if k == 'arena':
        return 'arena %s' % ARENA_OF_ID.get(i, '?')
    if k == 'attire':
        return ' '.join('character %d slot %d' % (c, s) for c, s, _t in cos.get(i, [])) or 'no COS slot'
    if k == 'championship':
        return 'a title record +184'
    if k == 'bonus':
        return 'match type 116'
    if k == 'entitlement':
        return 'DLC content manager'
    if k == 'hidden':
        return '30 Years era tab'
    return ''


def rows(hid, cos, want=None, absent=False):
    out = []
    for rec in hid:
        k = kind(rec)
        if (want and k != want) or (k == 'absent' and not absent):
            continue
        out.append((rec, k, gate(rec, cos)))
    return out


def _leaves(path):
    sys.path.insert(0, os.path.join(TOOLS, 'wm30'))
    import pac  # noqa: E402
    got = {}
    for lf, dec in pac.entries(pac.load(path), 1):
        if lf in ('p0/5', 'p0/6', 'p0/7'):
            got[lf] = dec
    return got


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--pac', help='misc01_Start.pac (default: the game files tools\\wm30\\pac.py uses)')
    ap.add_argument('--kind', choices=sorted(set(KINDS.values())))
    ap.add_argument('--names', action='store_true', help='add the English strings (console only)')
    ap.add_argument('--absent', action='store_true', help='also list the ids whose record is absent')
    a = ap.parse_args(argv)
    if a.pac:
        path = a.pac
    else:
        sys.path.insert(0, os.path.join(TOOLS, 'wm30'))
        import pac  # noqa: E402
        path = os.path.join(pac.GAME, 'pac', 'misc01_Start.pac')
    if not os.path.isfile(path):
        print('unlock_items: no %s (the player\'s own game files)' % path)
        return 2
    lv = _leaves(path)
    try:
        hid = parse_hid(lv.get('p0/6'))
        cos, other = parse_cos(lv.get('p0/5'))
        ulk = parse_ulk(lv.get('p0/7'))
    except ValueError as e:
        print('unlock_items: %s: %s' % (path, e))
        return 2
    tab = {}
    if a.names:
        sys.path.insert(0, os.path.join(TOOLS, 'q'))
        import qmenu  # noqa: E402
        tab = qmenu._string_table()
    counts = {}
    for rec, k, g in rows(hid, cos, a.kind, a.absent):
        counts[k] = counts.get(k, 0) + 1
        line = '%3d  %-12s sort %4d  icon %3d  text %5d / %5d / %5d  %s' % (rec['id'], k, rec['sort'], rec['icon'], rec['name'],
                                                                          rec['desc'], rec['hint'], g)
        if a.names:
            line += '  | %s' % tab.get(rec['name'], '-').replace('\n', ' ')
        print(line)
    print('chain (ULK): %s' % '; '.join('%d -> %s' % (t, ids) for t, ids in ulk))
    if other:
        print('attire slots gated by a DLC id: %s' % other)
    print('unlock_items: %d ids listed (%s)' % (sum(counts.values()), ', '.join('%s %d' % kv for kv in sorted(counts.items()))))
    return 0


if __name__ == '__main__':
    sys.exit(main())
