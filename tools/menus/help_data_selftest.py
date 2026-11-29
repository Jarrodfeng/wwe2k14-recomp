r"""S111 MC_FILES selftest: tools\menus\help_data.py (the /HLPM/HLPD legend tables and the keyboard's key characters).

    py -I tools\menus\help_data_selftest.py [--no-game]

1. Synthetic bytes (written here, no game data): an EPAC with section HLPM row HLPD -> a PACH with key 0 (two 24-byte
   bottom records) and key 1 (one 36-byte popup record), little-endian as the game's byte-swap (sub_82940F08 /
   sub_82941000) implies; the reader finds /HLPM/HLPD, keeps the pairs that are not 65535 / 65535, reads the id at +16 /
   +32, and refuses a body that is not a whole number of records (sub_829411D8's "Not Equal Data Size" check).
2. key_element pins (sub_8292E860 +0x9C..+0x150): the first and last character key of each row.
3. The player's files (read-only; skipped with --no-game or when absent, and then said so): menu.pac /HLPM/HLPD decodes
   whole (309 bottom, 185 popup legends, ids unique); every character key's element in MnLayHD p40/7000 (/MLYE/SKYL) is
   a font000 text element named after its page-0 character (letters and digits), which ties the image table to the leaf.
"""

import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import help_data as H  # noqa: E402

FAILS = []
SKIPPED = []


def ok(cond, what):
    print('  %s %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        FAILS.append(what)


def make_pach(entries):
    head = b'PACH' + struct.pack('<I', len(entries))
    body = b''
    rows = b''
    for key, data in entries:
        rows += struct.pack('<III', key, len(body), len(data))
        body += data
    return head + rows + body


def make_epac(section, name, blob):
    out = bytearray(0x4000)
    out[0:4] = b'EPAC'
    out[0x800:0x80C] = section.encode('latin-1') + struct.pack('<II', 1, 0)
    out[0x80C:0x818] = name.encode('latin-1') + struct.pack('<II', 0, (len(blob) + 255) // 256)
    out += blob + b'\0' * ((-len(blob)) % 256)
    return bytes(out)


def bottom_record(pairs, rid):
    h = []
    for k in range(4):
        h += list(pairs[k]) if k < len(pairs) else [H.NONE, H.NONE]
    return struct.pack('<9H', *(h + [rid])) + bytes([40, 16, 0, 0, 0, 0])


def popup_record(pairs, rid):
    h = []
    for k in range(8):
        h += list(pairs[k]) if k < len(pairs) else [H.NONE, H.NONE]
    return struct.pack('<17H', *(h + [rid])) + bytes([255, 0])


def part1():
    print('1. synthetic HLPD')
    b = bottom_record([(45000, 45038), (45001, 45040)], 40) + bottom_record([(45002, 45040)], 999)
    p = popup_record([(45000, 45049), (45001, 45050), (45003, 45051)], 10)
    epac = make_epac('HLPM', 'HLPD', make_pach([(0, b), (1, p)]))
    ents = H.pach_entries(H.epac_entry(epac, 'HLPM', 'HLPD'))
    ok(sorted(ents) == [0, 1], 'the PACH under /HLPM/HLPD holds keys 0 and 1')
    rows = H.bottom_rows(ents[H.BOTTOM_KEY])
    ok([r['id'] for r in rows] == [40, 999], 'bottom ids are the u16 at +16')
    ok(rows[0]['pairs'] == [(45000, 45038), (45001, 45040)] and rows[1]['pairs'] == [(45002, 45040)], 'bottom pairs, 65535 pairs dropped')
    ok(rows[0]['b19'] == 16 and rows[0]['b18'] == 40, 'bottom bytes +18 / +19')
    pr = H.popup_rows(ents[H.POPUP_KEY])
    ok(len(pr) == 1 and pr[0]['id'] == 10 and len(pr[0]['pairs']) == 3, 'popup id is the u16 at +32, 8 pair slots')
    try:
        H.bottom_rows(b + b'\0')
        ok(False, 'a 49-byte body is refused')
    except H.HelpError:
        ok(True, 'a 49-byte body is refused (not whole 24-byte records)')
    try:
        H.epac_entry(epac, 'HLPM', 'HLPX')
        ok(False, 'a missing row is refused')
    except H.HelpError:
        ok(True, 'a missing row is refused')
    swapped = b''.join(struct.pack('>9H', *struct.unpack_from('<9H', r, 0)) + r[18:] for r in H.records(b, H.BOTTOM_SIZE))
    be = [r['id'] for r in H.bottom_rows(swapped)]
    ok(be == [0x2800, 0xE703], 'twin: the same records written big-endian read back through the reader as ids %s, not [40, 999] (the reader is little-endian, as sub_82940F08 swaps)' % be)


def part2():
    print('2. key_element pins')
    pins = {2: 39, 13: 61, 16: 67, 27: 89, 30: 96, 40: 116, 43: 128, 53: 148}
    ok(all(H.key_element(k) == e for k, e in pins.items()), 'rows 0..3 first / last character keys -> 39 61 / 67 89 / 96 116 / 128 148')
    ok(H.key_element(0) is None and H.key_element(57) is None, 'keys 0 and 57 have no element')


def part3():
    print('3. the player\'s files')
    try:
        bottom, popup = H.load_help()
    except (OSError, SystemExit, H.HelpError) as ex:
        SKIPPED.append('menu.pac (%s)' % ex)
        print('  skip menu.pac: %s' % ex)
        return
    b = H.bottom_rows(bottom)
    p = H.popup_rows(popup)
    ok(len(b) == 309 and len(p) == 185, 'HLPD: %d bottom, %d popup legends (309 / 185)' % (len(b), len(p)))
    ok(len({r['id'] for r in b}) == len(b) and len({r['id'] for r in p}) == len(p), 'ids unique in each table')
    r40 = [r for r in b if r['id'] == 40]
    ok(bool(r40) and [ic for ic, _ in r40[0]['pairs']] == [45000, 45001], 'legend 40 shows the A and B glyphs')
    try:
        img = H.load_image()
    except (OSError, H.HelpError) as ex:
        SKIPPED.append('image (%s)' % ex)
        print('  skip image: %s' % ex)
        return
    kb = H.keyboard(img)
    import yxmlbin as Y  # noqa: E402
    leaves = dict(Y.pac_leaves('MnLayHD.pac'))
    lay = Y.parse(leaves['p40/7000'])
    els = {e['index']: e for e in lay['elements']}
    bad = []
    n = 0
    for k, c in kb['records']:
        if c < 0:
            continue
        ch = kb['pages'][0][c]
        e = els.get(H.key_element(k))
        if e is None or e['name'] != 'font000':
            bad.append((k, 'no font000 element'))
            continue
        if ch and ch.isalnum():
            n += 1
            if e['name2'] != '_' + ch:
                bad.append((k, ch, e['name2']))
    ok(not bad and n == 36, 'every character key lands on a font000 element; the 36 letters / digits match their names %s' % (bad[:4] or ''))
    ok(kb['grid'][0][:3] == [1, 2, 3] and kb['grid'][4][-1] == 56, 'the key grid is 5 x 15 key numbers 1..56')


def main():
    part1()
    part2()
    if '--no-game' in sys.argv:
        SKIPPED.append('--no-game')
        print('3. skipped (--no-game)')
    else:
        part3()
    if SKIPPED:
        print('skipped: %s' % '; '.join(SKIPPED))
    print('help_data_selftest: %s (%d failed)' % ('FAIL' if FAILS else 'PASS', len(FAILS)))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
