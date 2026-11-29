"""S111 QSAVEREC: the 45 logo records of a created arena, offline (`q save PATH --records [--arena SLOT] [--json]`; hooked from arena_save.main).

Read-only, 0 game runs, stdlib only. Prints record fields, the catalogue path a stock kind resolves to and the logo-store header; never a picture's
pixels and never a game asset. Layout (docs/research/s111/CAATRUSSLOGO.md, CAALOGO_ROH.md; docs/systems/arena_look.md "Created-arena logos"):
work +616, 45 records of 32 bytes: +0 category, +1 slot, +2 design (u16), +4..+19 the four slot colours (4 bytes each), +20 x, +22 y (s16),
+24 angle, +26 / +28 scale x / y (percent), +30 KIND (26 = the arena's own player-logo store; else a stock catalogue picture
/CR<kind>/T<design / 30, 3 hex digits> of pac\\car\\car<kind>.pac, entry design mod 30). The logo store header: 8 slots of 8 bytes at work +487432, the
size byte of design d at +487439 + 8 d (8 or 9 = 256x256, else 128x128, 0xFF = empty), then 4 bytes, palette at +487500 + 1024 d.
An unused record has category 0xFF / design 0xFFFF (the game's test is: category < 28, design != 0xFFFF, kind != 0xFF).
"""
import json
import struct

import arena_save as A

LOGO_BASE, LOGO_STRIDE, LOGO_COUNT = A.LAYERS_AT, A.LAYER_SIZE, A.LAYER_COUNT   # 616, 32, 45
STORE_AT, STORE_SLOTS, STORE_STRIDE, STORE_SIZE_BYTE = 487432, 8, 8, 7
KIND_PLAYER = 26


def u16(b, o):
    return struct.unpack_from('>H', b, o)[0]


def s16(b, o):
    return struct.unpack_from('>h', b, o)[0]


def kind_text(kind, design, store):
    if kind == KIND_PLAYER:
        if design < STORE_SLOTS:
            return 'player logo store design %d (%s)' % (design, store[design]['size_text'])
        return 'player logo store design %d (out of range: the game reads designs < 10 of 8 slots)' % design
    return 'stock car%02d.pac /CR%d/T%03X entry %d' % (kind, kind, design // 30, design % 30)


def decode_store(w):
    out = []
    for d in range(STORE_SLOTS):
        o = STORE_AT + STORE_STRIDE * d
        sz = w[o + STORE_SIZE_BYTE]
        out.append({'design': d, 'size_byte': sz, 'bytes': w[o:o + STORE_STRIDE].hex(),
                    'size_text': 'empty' if sz == 0xFF else ('256x256' if sz in (8, 9) else '128x128')})
    return out


def decode_records(w):
    """The work blob (0x9904C bytes) -> {'records': [...], 'store': [...], 'store_tail': hex}."""
    if len(w) != A.WORK_SIZE:
        raise A.SaveError('work blob is %d bytes, expected %d' % (len(w), A.WORK_SIZE))
    store = decode_store(w)
    recs = []
    for i in range(LOGO_COUNT):
        o = LOGO_BASE + LOGO_STRIDE * i
        r = w[o:o + LOGO_STRIDE]
        cat, slot, design, kind = r[0], r[1], u16(r, 2), r[30]
        used = cat < 28 and design != 0xFFFF and kind != 0xFF
        recs.append({'index': i, 'category': cat, 'slot': slot, 'design': design,
                     'colours': [list(r[4 + 4 * j:8 + 4 * j]) for j in range(4)],
                     'x': s16(r, 20), 'y': s16(r, 22), 'angle': u16(r, 24), 'scale_x': u16(r, 26), 'scale_y': u16(r, 28),
                     'kind': kind, 'used': used,
                     'surface': A.CAT_NAMES[cat] if cat < 28 else None,
                     'layer': ('B' if cat in A.B_LAYER else 'A') if cat < 28 else None,
                     'source': kind_text(kind, design, store) if used else None, 'raw': r.hex()})
    return {'records': recs, 'store': store, 'store_tail': w[STORE_AT + STORE_SLOTS * STORE_STRIDE:STORE_AT + STORE_SLOTS * STORE_STRIDE + 4].hex()}


def summary(recs):
    """-> [(category, count, {kind: n}, sorted designs)] for the categories holding a used record, in category order."""
    by = {}
    for r in recs:
        if r['used']:
            by.setdefault(r['category'], []).append(r)
    rows = []
    for k in sorted(by):
        kinds = {}
        for r in by[k]:
            kinds[r['kind']] = kinds.get(r['kind'], 0) + 1
        rows.append((k, len(by[k]), kinds, sorted(set(r['design'] for r in by[k]))))
    return rows


def render_one(a, d):
    lines = ['arena id %d (custom slot %d, file %02d)  logo records (work +%d, %d x %d bytes)' % (
        a['arena_id'], a['custom_slot'], a['file_index'], LOGO_BASE, LOGO_COUNT, LOGO_STRIDE)]
    for r in d['records']:
        if not r['used']:
            continue
        cols = ' '.join('%02x%02x%02x/%02x' % tuple(c) for c in r['colours'])
        lines.append('  rec %2d cat %2d %-12s [%s] slot %d design %5d kind %3d  %s  pos (%d,%d) angle %d scale %dx%d  colours %s' % (
            r['index'], r['category'], r['surface'], r['layer'], r['slot'], r['design'], r['kind'], r['source'],
            r['x'], r['y'], r['angle'], r['scale_x'], r['scale_y'], cols))
    unused = [r for r in d['records'] if not r['used']]
    odd = [r for r in unused if not (r['category'] == 0xFF and r['design'] == 0xFFFF)]
    lines.append('  unused records: %d of %d%s' % (len(unused), LOGO_COUNT, ('  (%d not the plain 0xFF / 0xFFFF empty: records %s)' % (
        len(odd), ' '.join(str(r['index']) for r in odd))) if odd else ''))
    for k, n, kinds, designs in summary(d['records']):
        lines.append('  cat %2d %-12s %2d logo(s)  kinds %s  designs %s' % (k, A.CAT_NAMES[k], n, ' '.join('%d x%d' % kv for kv in sorted(kinds.items())), designs))
    used26 = {}
    for r in d['records']:
        if r['used'] and r['kind'] == KIND_PLAYER:
            used26.setdefault(r['design'], []).append(r['category'])
    lines.append('  logo store header (work +%d, 8 slots x %d bytes, size byte = byte %d; tail %s):' % (STORE_AT, STORE_STRIDE, STORE_SIZE_BYTE, d['store_tail']))
    for s in d['store']:
        u = used26.get(s['design'])
        lines.append('    design %d: size byte 0x%02X = %s  raw %s%s' % (s['design'], s['size_byte'], s['size_text'], s['bytes'],
                                                                      ('  placed on cats %s' % sorted(set(u))) if u else ''))
    return lines


def run(path, arena=None):
    """-> (lines, json_obj, arena count)."""
    want = A.slot_filter(arena) if arena is not None else None
    lines, js, n = [], [], 0
    for folder, p in sorted(A.find_profiles(path).items()):
        for nn in sorted(p['cars']):
            if want is not None and nn != want:
                continue
            w, _ = A.inflate_file(p['cars'][nn])
            d = decode_records(w)
            a = {'file_index': nn, 'custom_slot': nn + 1, 'arena_id': 200 + nn}
            lines += render_one(a, d)
            js.append(dict(a, **d))
            n += 1
    if not n:
        lines.append('no created arena work blob found')
    return lines, js, n


def main(argv):
    """argv: PATH [--arena SLOT] [--json] (--records already removed by the caller)."""
    argv = list(argv)
    as_json = '--json' in argv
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
        print('usage: q save PATH --records [--arena SLOT] [--json]')
        return 2
    try:
        lines, js, n = run(argv[0], arena)
    except (A.SaveError, ValueError) as e:
        print('q save: %s' % e)
        return 2
    print(json.dumps(js, indent=1, sort_keys=True) if as_json else '\n'.join(lines))
    return 0 if n else 1
