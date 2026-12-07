"""S111 QSAVE: decode every created arena in a save, offline (`q save PATH [--arena SLOT] [--paint] [--json]`; hooked from tools/q/qsave.py).

Read-only, 0 game runs, stdlib only. Prints colours, ids, names and flags; never a picture's pixels and never a game asset.
Formats (ported, not re-derived): docs/research/s111/CAAPOSTPAINT.md (the work blob, its colour entries), CAASAVE.md (the 204-byte card, the work
blob offsets), CAAVIS.md (the part-switch bits), docs/formats/create_an_arena.md "The paint" (the 28 categories).

A save folder holds, per custom slot NN: `NNCustomArena.car\\SaveData.Dat` = one ZLIB block (LE header 'ZLIB', 0x3012, packed, unpacked) of the 0x9904C-byte
work blob (big-endian words); and the main `SaveData.dat\\SaveData.Dat` (0x2CA000 zero bytes + the same ZLIB block, payload = 28-byte header + block A)
holds the 50 cards of 204 bytes at blob +472684 (slot = arena id - 200). PATH: a user_data root, any folder inside it, a `.car` folder, or one SaveData.Dat.
SLOT (--arena): 1..50 = the editor's custom slot (file NN = slot NN + 1), 200..249 = the arena id.
"""
import json
import os
import re
import struct
import sys
import zlib

WORK_SIZE = 0x9904C
CARD_BASE = 472684            # blob offset of card 0 (sub_827D9380)
CARD_SIZE = 204
PAYLOAD_A = 0x1C              # block A starts after the 28-byte payload header
ZLIB_WORD = 0x3012
MAIN_PREFIX = 0x2CA000   # the main SaveData.dat's prefix before its ZLIB block (tools\save\unlock_all.py PREFIX)
CHUNK = 0x2E0000              # one paint-category slot of the CAR.cac cache / of the save item (A layer, then B at +0x170000)

# the 28 paint categories (names at names + 256 + 16 k of sub_822B2E98; B = a logo layer texture of its own, CAALOGO)
CAT_NAMES = ['rin_ep01', 'rin_ep02', 'rin_mat00', 'ar_rop01', 'rin_tb03', 'rin_tb02', 'rin_tb01', 'rin_tb04', 'rin_pos01', 'rin_pos02',
             'ar_dm', 'ar_fence', 'rin_fen01', 'ji_top', 'ji_bl', 'banner01', 'caa_m_torona', 'caa_walla_l', 'caa_walla_r', 'caa_headdera',
             'caa_floor', 'caa_slope', 'caa_s_flont', 'caa_glow00', 'caa_glow01', 'caa_glow02', 'caa_b_g_010', 'caa_b_g_011']
B_LAYER = frozenset((8, 9, 11, 16, 17, 18, 19, 20, 21, 22))
# sub_822AA1D0: categories painted from ONE colour (the work blob's +536 table of 4-byte colours); the others from a 20-byte entry (+156)
# sub_822AAD90: category -> index into that table / array
SINGLE_AT = {3: 0, 10: 12, 12: 13, 14: 14, 23: 15, 24: 16, 25: 17, 26: 18, 27: 19}   # k 3 = the twelve rope colours 0..11
# S115 TECAAPAINT review: sub_822AA1D0(23) = 1, so category 23 (caa_glow00) is a single colour at +536 + 4 x 15, not a 20-byte entry
ENTRY_OF = {0: 0, 1: 1, 2: 2, 4: 3, 5: 4, 6: 5, 7: 6, 8: 7, 9: 8, 11: 9, 13: 10, 15: 11, 16: 12, 17: 13, 18: 14, 19: 15, 20: 16, 21: 17, 22: 18}
# sub_822AAC30: category -> the catalogue kind the load paint's preset (sub_822A22A8 -> sub_822A0CB8) is looked up in
KIND_OF = [0, 0, 1, 2, 3, 3, 3, 3, 4, 4, 5, 6, 6, 7, 7, 8, 9, 10, 10, 11, 12, 13, 14, 15, 15, 15, 16, 16]
ENTRIES_AT, ENTRY_SIZE, ENTRY_COUNT = 156, 20, 19
SINGLES_AT, SINGLE_COUNT = 536, 20
LAYERS_AT, LAYER_SIZE, LAYER_COUNT = 616, 32, 45

# the part switches: one u32 (work +152), bit c set = part c switched OFF (CAAVIS). Which on-screen option is which bit is [U] in CAAVIS;
# bit 0 drives all screens (the editor's ENTRANCE VIDEO [L]); bits 1 and 4 are the two screen groups the first test arena switched off (its
# editor options MINI-TRON and FRAME OBJECT, order [U]).
BIT_LABEL = {0: 'ENTRANCE VIDEO [L]', 1: 'MINI-TRON or FRAME OBJECT [U which]', 4: 'MINI-TRON or FRAME OBJECT [U which]',
             2: 'screens 811/812 [L walls]', 3: 'screens 813/814 [L walls]'}

LOAD_PAINT_NOTE = ('the load paint (sub_822A5380) replaces a category\'s saved colours with its catalogue preset (sub_822A22A8) only when the paint '
                   'manager\'s word +36 is 1 [C, CAAPOSTPAINT / CAAPOSTGRAD]; the preset table is the runtime catalogue /CART/TEXP '
                   '([obj+244] of sub_822B3990, read from a game file): its file format is not decoded [U], so the default colours cannot be printed here.')


class SaveError(Exception):
    pass


def be16(b, o):
    return struct.unpack_from('>H', b, o)[0]


def be32(b, o):
    return struct.unpack_from('>I', b, o)[0]


def inflate_file(path):
    """-> (payload bytes, trailing byte count after the ZLIB block). The block starts at 0 (a slot file) or after the main save's 0x2CA000-byte
    prefix. That prefix is NOT always zero (S111, a tester's save: DDS pictures from 6528 on, the player's own images; tools\\save\\unlock_all.py keeps
    it byte for byte), so it is skipped by its fixed size, never required to be zero."""
    with open(path, 'rb') as f:
        d = f.read()
    i = 0 if d[:4] == b'ZLIB' else (MAIN_PREFIX if d[MAIN_PREFIX:MAIN_PREFIX + 4] == b'ZLIB' else -1)
    if i < 0:
        raise SaveError('%s: no ZLIB block at 0 or after the main save prefix 0x%X' % (path, MAIN_PREFIX))
    if len(d) < i + 16:
        raise SaveError('%s: ZLIB header truncated' % path)
    word, csize, usize = struct.unpack_from('<III', d, i + 4)
    if word != ZLIB_WORD:
        raise SaveError('%s: ZLIB word 0x%X, expected 0x%X' % (path, word, ZLIB_WORD))
    try:
        z = zlib.decompress(d[i + 16:i + 16 + csize])
    except zlib.error as e:
        raise SaveError('%s: zlib: %s' % (path, e))
    if len(z) != usize:
        raise SaveError('%s: inflated %d bytes, header says %d' % (path, len(z), usize))
    return z, len(d) - (i + 16 + csize)


def cstr(b):
    return b.split(b'\0')[0].decode('latin-1')


def colour(b, o):
    return (b[o], b[o + 1], b[o + 2])


def part_bits(word):
    off = [c for c in range(32) if word >> c & 1]
    return {'word': word, 'off_bits': off, 'off': [{'bit': c, 'label': BIT_LABEL.get(c, 'part (bit %d)' % c)} for c in off],
            'entrance_video_on': not (word & 1)}


def decode_work(w):
    """The work blob (0x9904C bytes, big-endian) -> a dict. Every offset is from the notes named in the module doc."""
    if len(w) != WORK_SIZE:
        raise SaveError('work blob is %d bytes, expected %d' % (len(w), WORK_SIZE))
    d = {'name': cstr(w[72:72 + 67]), 'in_use_word': be32(w, 64),
         'presentation_arena': w[139],            # card +127: the real arena whose entrance presentation a created arena borrows [C use, L meaning]
         'ring_side_pick': w[140],                # -> [stage+21180] (CAAVIS)
         'caen': w[143], 'casd': w[144], 'carl': w[145],
         'pair_bits_146': w[146],                 # the four 240-247 pair picks (CAAVIS)
         'era': w[148],                           # 0 none, 1/2/3 = the look of arena 28 / 33 / 40 (CAASAVE)
         'unknown_141': w[141], 'unknown_142': w[142], 'unknown_147': w[147]}
    d['pair_picks'] = [w[146] >> i & 1 for i in range(4)]
    d['parts'] = part_bits(be32(w, 152))
    entries = []
    for i in range(ENTRY_COUNT):
        o = ENTRIES_AT + ENTRY_SIZE * i
        entries.append({'colours': [colour(w, o + 4 * j) for j in range(4)], 'pattern': be16(w, o + 16)})
    singles = [colour(w, SINGLES_AT + 4 * i) for i in range(SINGLE_COUNT)]
    layers = []
    for i in range(LAYER_COUNT):
        o = LAYERS_AT + LAYER_SIZE * i
        r = w[o:o + LAYER_SIZE]
        k, design, cat = r[0], be16(r, 2), r[30]
        # sub_822B1620 uses a record for category k when its byte +0 == k, its design word != 0xFFFF and its catalogue byte != 0xFF [C]
        layers.append({'slot': i, 'category': k, 'design': design, 'colour': colour(r, 4), 'catalogue': cat,
                       'placed': k < 28 and design != 0xFFFF and cat != 0xFF, 'raw': r.hex()})
    d['_entries'], d['_singles'], d['_layers'] = entries, singles, layers
    return d


def paint_rows(d):
    rows = []
    for k in range(28):
        row = {'category': k, 'name': CAT_NAMES[k], 'b_layer_texture': k in B_LAYER, 'catalogue_kind': KIND_OF[k]}
        if k in SINGLE_AT:
            i = SINGLE_AT[k]
            row['source'] = 'single colours +%d' % (SINGLES_AT + 4 * i)
            row['colours'] = [d['_singles'][i + j] for j in range(12 if k == 3 else 1)]
            row['pattern'] = None
        else:
            e = ENTRY_OF[k]
            row['source'] = 'entry %d (+%d)' % (e, ENTRIES_AT + ENTRY_SIZE * e)
            row['colours'] = d['_entries'][e]['colours']
            row['pattern'] = d['_entries'][e]['pattern']
        logos = [x for x in d['_layers'] if x['category'] == k and x['placed']]
        row['logos'] = [{'design': x['design'], 'colour': x['colour'], 'catalogue': x['catalogue']} for x in logos]
        row['logo_placed'] = bool(logos)
        rows.append(row)
    return rows


def decode_card(blob, i):
    o = PAYLOAD_A + CARD_BASE + CARD_SIZE * i   # block A (the blob at [0x8376F3C0]) starts at payload offset 0x1C
    if o + CARD_SIZE > len(blob):
        return None
    r = blob[o:o + CARD_SIZE]
    return {'slot_index': i, 'arena_id': 200 + i, 'in_use': be32(r, 56) != 0, 'name': cstr(r[60:127]), 'presentation_arena': r[127],
            'caen': r[193], 'casd': r[194], 'carl': r[195], 'unknown_200': r[200], 'unknown_201': r[201], 'era': r[202],
            'part_word_196': be32(r, 196)}


def find_profiles(path):
    """-> {profile folder: {'cars': {NN: file}, 'main': file or None}} for the saves under PATH."""
    path = os.path.abspath(path)
    cars = re.compile(r'^(\d+)CustomArena\.car$', re.I)
    prof = {}

    def add(folder, nn=None, car=None, main=None):
        p = prof.setdefault(folder, {'cars': {}, 'main': None})
        if car:
            p['cars'][nn] = car
        if main:
            p['main'] = main

    if os.path.isfile(path):
        sd, cd = os.path.dirname(path), os.path.dirname(os.path.dirname(path))
        m = cars.match(os.path.basename(sd))
        if m:
            add(cd, int(m.group(1)), path)
        elif os.path.basename(sd).lower() == 'savedata.dat':
            add(cd, main=path)
        else:
            raise SaveError('%s: not a SaveData.Dat inside a NNCustomArena.car or SaveData.dat folder' % path)
    else:
        if not os.path.isdir(path):
            raise SaveError('%s: no such file or folder' % path)
        for root, dirs, files in os.walk(path):
            depth = root[len(path):].count(os.sep)
            if depth > 6:
                dirs[:] = []
                continue
            base = os.path.basename(root)
            m = cars.match(base)
            if m and 'SaveData.Dat' in files:
                add(os.path.dirname(root), int(m.group(1)), os.path.join(root, 'SaveData.Dat'))
            elif base.lower() == 'savedata.dat' and 'SaveData.Dat' in files:
                add(os.path.dirname(root), main=os.path.join(root, 'SaveData.Dat'))
    for folder, p in prof.items():     # a .car folder's sibling main save
        if p['main'] is None:
            m = os.path.join(folder, 'SaveData.dat', 'SaveData.Dat')
            if os.path.isfile(m):
                p['main'] = m
        if not p['cars']:
            for n in sorted(os.listdir(folder)) if os.path.isdir(folder) else []:
                m = cars.match(n)
                f = os.path.join(folder, n, 'SaveData.Dat')
                if m and os.path.isfile(f):
                    p['cars'][int(m.group(1))] = f
    return prof


def slot_filter(arg):
    """--arena SLOT -> the file index NN (0-based) it names."""
    n = int(arg, 0)
    if 1 <= n <= 50:
        return n - 1
    if 200 <= n <= 249:
        return n - 200
    raise SaveError('--arena %s: 1..50 (the editor\'s custom slot) or 200..249 (the arena id)' % arg)


def decode(path, arena=None):
    out = {'path': os.path.abspath(path), 'profiles': []}
    want = slot_filter(arena) if arena is not None else None
    prof = find_profiles(path)
    for folder in sorted(prof):
        p = prof[folder]
        item = {'folder': folder, 'main_save': p['main'], 'cards': {}, 'arenas': []}
        if p['main']:
            blob, _ = inflate_file(p['main'])
            for i in range(50):
                c = decode_card(blob, i)
                if c and c['in_use']:
                    item['cards'][i] = c
        for nn in sorted(set(p['cars']) | set(item['cards'])):
            if want is not None and nn != want:
                continue
            a = {'file_index': nn, 'custom_slot': nn + 1, 'arena_id': 200 + nn, 'car_file': p['cars'].get(nn), 'card': item['cards'].get(nn)}
            if a['car_file']:
                w, trailing = inflate_file(a['car_file'])
                d = decode_work(w)
                a['work'] = {k: v for k, v in d.items() if not k.startswith('_')}
                a['paint'] = paint_rows(d)
                a['trailing_bytes'] = trailing
                a['trailing_note'] = ('none: the file holds the work blob only (no painted-chunk data, so no logo picture)' if trailing == 0 else
                                      '%d bytes after the work blob (painted-texture chunks of 0x%X?; layout [U], not decoded; pixels never printed)' % (trailing, CHUNK))
            item['arenas'].append(a)
        out['profiles'].append(item)
    return out


def rgb(c):
    return '(%d,%d,%d)' % c


def render(out, paint=False):
    lines = []
    n = 0
    for pr in out['profiles']:
        lines.append('profile %s   main save: %s' % (pr['folder'], pr['main_save'] or 'none'))
        for a in pr['arenas']:
            n += 1
            card, w = a['card'], a.get('work')
            lines.append('arena id %d (custom slot %d, file %02d)  name %r' % (a['arena_id'], a['custom_slot'], a['file_index'],
                                                                              (w or card or {}).get('name')))
            if card:
                lines.append('  card: in use, CAEN %d CASD %d CARL %d era %d presentation arena %d' % (card['caen'], card['casd'], card['carl'], card['era'],
                                                                                                        card['presentation_arena']))
            else:
                lines.append('  card: none in use in the main save' + ('' if pr['main_save'] else ' (no main SaveData.dat beside it)'))
            if not w:
                lines.append('  work blob: no %02dCustomArena.car beside the card' % a['file_index'])
                continue
            lines.append('  stage: CAEN %d (entrance set) CASD %d (stadium) CARL %d (lights) era %d ring-side pick %d pair picks %s presentation arena %d' % (
                w['caen'], w['casd'], w['carl'], w['era'], w['ring_side_pick'], w['pair_picks'], w['presentation_arena']))
            lines.append('  crowd: no field decoded [U]; work +141/+142/+147 = %d/%d/%d (meaning [U])' % (w['unknown_141'], w['unknown_142'], w['unknown_147']))
            pt = w['parts']
            lines.append('  parts word 0x%X (bit set = OFF): ENTRANCE VIDEO %s [L: bit 0]; off: %s' % (
                pt['word'], 'ON' if pt['entrance_video_on'] else 'OFF', ', '.join('bit %d = %s' % (x['bit'], x['label']) for x in pt['off']) or 'none'))
            lines.append('  save file: %s' % a['trailing_note'])
            for r in a['paint']:
                logo = ('logo placed %s' % ', '.join('design %d %s' % (x['design'], rgb(tuple(x['colour']))) for x in r['logos'])) if r['logo_placed'] else 'no logo'
                pat = '' if r['pattern'] is None else ' pattern %d' % r['pattern']
                cols = ' '.join(rgb(tuple(c)) for c in r['colours'])
                line = '  paint %2d %-13s %s%s  %s  [%s%s]' % (r['category'], r['name'], cols, pat, logo, r['source'], ', B layer texture' if r['b_layer_texture'] else '')
                if paint:
                    line += '  | load-paint preset key: catalogue kind %d pattern %s; default colours: not decodable [U]' % (r['catalogue_kind'], r['pattern'])
                lines.append(line)
            if paint:
                lines.append('  note: ' + LOAD_PAINT_NOTE)
    if not n:
        lines.append('no created arena found')
    return lines, n


def main(argv):
    argv = list(argv)
    if '--records' in argv:   # S111 QSAVEREC: the 45 logo records (tools/save/arena_logos.py)
        import arena_logos
        return arena_logos.main([a for a in argv if a != '--records'])
    if '--logo-png' in argv:   # S111 TEXFIND: the player-logo store pictures as PNGs (tools/save/arena_logo_png.py)
        import arena_logo_png
        return arena_logo_png.main(argv)
    as_json = '--json' in argv
    paint = '--paint' in argv
    argv = [a for a in argv if a not in ('--json', '--paint')]
    arena = None
    if '--arena' in argv:
        i = argv.index('--arena')
        if i + 1 >= len(argv):
            print('q save: --arena wants a slot (1..50) or an arena id (200..249)')
            return 2
        arena = argv[i + 1]
        del argv[i:i + 2]
    if len(argv) != 1:
        print('usage: q save PATH [--arena SLOT] [--paint] [--json]   (PATH = a save folder or SaveData.Dat)')
        return 2
    try:
        out = decode(argv[0], arena)
    except (SaveError, ValueError) as e:
        print('q save: %s' % e)
        return 2
    lines, n = render(out, paint)
    if as_json:
        print(json.dumps(out, indent=1, sort_keys=True))
    else:
        print('\n'.join(lines))
    return 0 if n else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
