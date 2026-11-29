r"""S111 MC_FILES: the button legends (/HLPM/HLPD) and the on-screen keyboard's key characters, read the way the game reads them.

    py -I tools\menus\help_data.py --legend [--names] [--id N]     the bottom legends (menu.pac /HLPM/HLPD key 0)
    py -I tools\menus\help_data.py --popup [--id N]                the popup legends (the same PACH, key 1)
    py -I tools\menus\help_data.py --keyboard                      the keyboard's five character pages (the game image)

Read-only, 0 game runs; prints our summary of the player's own files (never commit the output: it is game data).
Format pages: docs\formats\help_data.md (the legend file), docs\formats\yxmlbin.md section "The on-screen keyboard" (the keys).
Selftest: tools\menus\help_data_selftest.py.

- The legend file: CBottomHelpDataReader (vtable 0x82048964, built by sub_82940BE8, which stores itself at 0x839294E4)
  asks for "/HLPM/HLPD" (sub_82940C98); its read end sub_829411D8 takes PACH key 0, records of 24 bytes (size / 24 =
  the count, +52; a size that is not a multiple logs "Not Equal Data Size"), and byte-swaps halfwords 0..16 of each
  (sub_82940F08): the file is little-endian. Its twin CPopupHelpDataReader (vtable 0x8204897C, built by sub_82940C40,
  stored at 0x839294E8) asks for the same path (sub_82940CB8) and takes key 1: 36-byte records, halfwords 0..32 swapped
  (sub_82941000): 8 {icon, label} pairs at +0..+31 and the id u16 at +32 (sub_82940E80 finds it; sub_8293D928 reads it).
- A bottom record: 4 {icon text id, label text id} u16 pairs at +0..+15 (65535 = none) and the legend id u16 at +16
  (sub_82940D68 finds it; sub_8293E150 reads the pairs, byte +19 -> legend +768 as a float, byte +20 -> slot +32).
- The keyboard: sub_8292E860 walks the 56 key records {key number, character index or -1} at 0x82047E30 and sets each
  key's text element (sub_823BF6B8 on the layout /MLYE/SKYL) to the string pointer at 0x820479D0 + 4 x (page x 56 +
  index); sub_8292CCE0 picks the page (0..4). The key grid the cursor walks is 5 rows x 15 key numbers at 0x82047FF0.
"""

import argparse
import os
import struct
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

BOTTOM_SIZE = 24      # sub_829411D8 +0x34 (li r11,24; divwu)
POPUP_SIZE = 36       # sub_82941328 +0x34 (li r11,36; divwu)
BOTTOM_KEY = 0        # sub_829411D8 +0x1C (pach_table_find_index_by_key16 r4=0)
POPUP_KEY = 1         # sub_82941328 +0x1C (r4=1)
NONE = 0xFFFF

KEY_RECORDS = 0x82047E30   # 56 x {u32 key number, s32 character index}; sub_8292E860 loop 0x82047E30..0x82047FF0
KEY_COUNT = 56
PAGES = 0x820479D0         # 5 pages x 56 string pointers; sub_8292E860 +0x164
PAGE_COUNT = 5
NAV_GRID = 0x82047FF0      # 5 rows x 15 key numbers; sub_82933218 (row x 15 + column)
NAV_ROWS, NAV_COLS = 5, 15
IMAGE_BASE = 0x82000000


class HelpError(Exception):
    pass


# ---------------------------------------------------------------- the pac side

def epac_rows(data):
    """[(section, name, start sector, size in 256 B)] of an EPAC directory: 12-byte rows from 0x800; a row of size 0 opens
    a section (its name is the section), the first row at 0x800 is the first section."""
    if data[:4] != b'EPAC':
        raise HelpError('not an EPAC pac')
    rows, sec = [], None
    o = 0x800
    while o + 12 <= 0x4000:
        nm = data[o:o + 4]
        if nm == b'\0\0\0\0':
            break
        st, sz = struct.unpack_from('<II', data, o + 4)
        if sz == 0:
            sec = nm.decode('latin-1')
        else:
            rows.append((sec, nm.decode('latin-1'), st, sz))
        o += 12
    return rows


def epac_entry(data, section, name):
    """The bytes of /SECTION/NAME (start sectors count 2 KB from 0x4000)."""
    for sec, nm, st, sz in epac_rows(data):
        if sec == section and nm == name:
            return data[0x4000 + st * 0x800: 0x4000 + st * 0x800 + sz * 256]
    raise HelpError('no /%s/%s in the directory' % (section, name))


def pach_entries(blob):
    """{key: raw bytes} of one PACH ('PACH', LE32 count, count x {LE32 key, offset, size}, data at 8 + 12 x count)."""
    if blob[:4] != b'PACH':
        raise HelpError('not a PACH')
    n = struct.unpack_from('<I', blob, 4)[0]
    first = 8 + 12 * n
    out = {}
    for i in range(n):
        key, off, size = struct.unpack_from('<III', blob, 8 + 12 * i)
        out[key] = blob[first + off: first + off + size]
    return out


def records(body, size):
    if len(body) % size:
        raise HelpError('%d bytes is not a whole number of %d-byte records (the game logs "Not Equal Data Size")' % (len(body), size))
    return [body[i:i + size] for i in range(0, len(body), size)]


def bottom_rows(body):
    """[{id, pairs [(icon, label)], b18, b19, b20, tail}] of the bottom legend table (PACH key 0, decoded)."""
    out = []
    for r in records(body, BOTTOM_SIZE):
        h = struct.unpack_from('<9H', r, 0)
        pairs = [(h[2 * k], h[2 * k + 1]) for k in range(4)]
        out.append({'id': h[8], 'pairs': [p for p in pairs if p != (NONE, NONE)], 'b18': r[18],
                    'b19': struct.unpack('b', r[19:20])[0], 'b20': r[20], 'tail': tuple(r[21:24])})
    return out


def popup_rows(body):
    """[{id, pairs [(icon, label)], b34, b35}] of the popup table (PACH key 1, decoded): 8 pairs, the id u16 at +32."""
    out = []
    for r in records(body, POPUP_SIZE):
        h = struct.unpack_from('<17H', r, 0)
        pairs = [(h[2 * k], h[2 * k + 1]) for k in range(8)]
        out.append({'id': h[16], 'pairs': [p for p in pairs if p != (NONE, NONE)], 'b34': r[34], 'b35': r[35]})
    return out


def load_help():
    """(bottom body, popup body) from the player's menu.pac, leaves decoded by tools\\wm30\\pac.py."""
    sys.path.insert(0, os.path.join(REPO, 'tools', 'wm30'))
    import pac  # noqa: E402
    data = pac.load(os.path.join(pac.GAME, 'pac', 'menu', 'menu.pac'))
    ents = pach_entries(epac_entry(data, 'HLPM', 'HLPD'))
    return pac.decode(ents[BOTTOM_KEY]), pac.decode(ents[POPUP_KEY])


# ---------------------------------------------------------------- the image side

def key_element(k):
    """The layout element that shows key k's character: sub_8292E860 +0x9C..+0x150 (character keys; keys 42 / 54 have
    no character and an extra request-kind-16 offset this function does not model)."""
    if k <= 0 or k >= 57:
        return None
    e = (k + 17) * 2 + (k > 29) + (k > 41) + 5 * (k > 42) + 4 * (k > 54)
    return e + 1


def keyboard(image):
    """{records [(k, c)], pages [[str or None] x 56] x 5, grid [[k] x 15] x 5} from the game image (base 0x82000000);
    a null pointer is None (the game then stores 0 as the key's text)."""
    def u32(a):
        return struct.unpack_from('>I', image, a - IMAGE_BASE)[0]

    def s32(a):
        return struct.unpack_from('>i', image, a - IMAGE_BASE)[0]

    def cstr(p):
        if not (IMAGE_BASE < p < IMAGE_BASE + len(image)):
            return None
        o = p - IMAGE_BASE
        return image[o:image.index(b'\0', o)].decode('utf-8', 'replace')

    recs = [(u32(KEY_RECORDS + 8 * i), s32(KEY_RECORDS + 8 * i + 4)) for i in range(KEY_COUNT)]
    pages = [[cstr(u32(PAGES + 4 * (p * KEY_COUNT + c))) for c in range(KEY_COUNT)] for p in range(PAGE_COUNT)]
    grid = [[s32(NAV_GRID + 4 * (r * NAV_COLS + c)) for c in range(NAV_COLS)] for r in range(NAV_ROWS)]
    return {'records': recs, 'pages': pages, 'grid': grid}


def load_image():
    sys.path.insert(0, os.path.join(REPO, 'tools', 'q'))
    import qwords  # noqa: E402
    p = qwords.image_path(REPO)
    if not p:
        raise HelpError('no game image (out\\harness\\index\\image.bin)')
    with open(p, 'rb') as f:
        return f.read()


# ---------------------------------------------------------------- the command line

def show_pairs(pairs, names):
    return ' | '.join('%s=%s' % ('-' if ic == NONE else ic, '-' if lb == NONE else names.get(lb, lb)) for ic, lb in pairs)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--legend', action='store_true')
    ap.add_argument('--popup', action='store_true')
    ap.add_argument('--keyboard', action='store_true')
    ap.add_argument('--names', action='store_true', help='the label texts (string.pac, language 0)')
    ap.add_argument('--id', type=int)
    a = ap.parse_args(argv)
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(encoding='utf-8')
    if not (a.legend or a.popup or a.keyboard):
        ap.error('--legend, --popup or --keyboard')
    if a.legend or a.popup:
        bottom, popup = load_help()
        tables = []
        if a.legend:
            tables.append(('key 0', 'bottom legends', 'legend', bottom_rows(bottom), len(bottom), 'b18 %(b18)d b19 %(b19)d b20 %(b20)d'))
        if a.popup:
            tables.append(('key 1', 'popup legends', 'popup', popup_rows(popup), len(popup), 'b34 %(b34)d b35 %(b35)d'))
        for key, what, word, rows, size, extra in tables:
            shown = [r for r in rows if a.id is None or r['id'] == a.id]
            names = {}
            if a.names:
                sys.path.insert(0, os.path.join(REPO, 'tools', 'menus'))
                import flow_graph  # noqa: E402
                names = flow_graph.text_names({lb for r in shown for _, lb in r['pairs'] if lb != NONE})
            print('/HLPM/HLPD %s: %d %s (%d bytes)' % (key, len(rows), what, size))
            for r in shown:
                print('  %s %4d  %s  %s' % (word, r['id'], extra % r, show_pairs(r['pairs'], names)))
    if a.keyboard:
        kb = keyboard(load_image())
        used = [c for _, c in kb['records'] if c >= 0]
        print('key records (key:character index@element): %s' % ' '.join(
            '%d:%s@%s' % (k, c if c >= 0 else '-', key_element(k) if c >= 0 else '-') for k, c in kb['records']))
        for p, page in enumerate(kb['pages']):
            print('page %d: %s' % (p, ' '.join('(none)' if page[c] is None else (page[c] or '(empty)') for c in used)))
        for r, row in enumerate(kb['grid']):
            print('grid row %d: %s' % (r, ' '.join(str(k) for k in row)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
