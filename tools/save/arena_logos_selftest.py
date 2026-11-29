"""S111 QSAVEREC selftest for tools/save/arena_logos.py (`q save PATH --records`). Part A: a planted work blob (always runs), with a planted twin:
an off-by-one record stride must FAIL the same checks. Part B: the tester save out\\bench\\userdata_tester_roh (arena 201) re-finds what
docs/research/s111/CAALOGO_ROH.md settles (skipped when absent).
Run: py -I tools\\save\\arena_logos_selftest.py
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arena_save as A  # noqa: E402
import arena_logos as L  # noqa: E402
import arena_save_selftest as S  # noqa: E402  (mirror())

FAILS = []


def check(cond, label):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', label))
    if not cond:
        FAILS.append(label)


def put_rec(w, i, cat, slot, design, kind, x=0, y=0, ang=0, sx=100, sy=100, col=(1, 2, 3, 255)):
    o = A.LAYERS_AT + A.LAYER_SIZE * i
    w[o:o + 32] = b'\xff\xff\xff\xff' + b'\0' * 26 + b'\xff\0'
    w[o], w[o + 1] = cat, slot
    w[o + 2:o + 4] = struct.pack('>H', design)
    for j in range(4):
        w[o + 4 + 4 * j:o + 8 + 4 * j] = bytes(col) if j == 0 else bytes((10 * j, 20 * j, 30 * j, 255))
    w[o + 20:o + 30] = struct.pack('>hhHHH', x, y, ang, sx, sy)
    w[o + 30] = kind


def planted():
    w = bytearray(A.WORK_SIZE)
    for i in range(A.LAYER_COUNT):
        o = A.LAYERS_AT + A.LAYER_SIZE * i
        w[o:o + 32] = b'\xff\xff\xff\xff' + b'\0' * 26 + b'\xff\0'
    put_rec(w, 0, 16, 3, 127, 20, x=-7, y=11, ang=320, sx=150, sy=90)       # stock: /CR20/T004 entry 7
    put_rec(w, 1, 16, 4, 112, 20, ang=320)                                   # stock: /CR20/T003 entry 22
    put_rec(w, 8, 2, 0, 0, 26, x=0, y=-1, sx=200, sy=91, col=(9, 8, 7, 255))
    put_rec(w, 9, 13, 0, 0, 26, x=-5, y=19, sx=70, sy=29)
    put_rec(w, 10, 0, 0, 0, 26)
    put_rec(w, 11, 2, 1, 1, 26, sx=200, sy=200)
    put_rec(w, 44, 1, 0, 0, 26)                                              # the LAST record: a stride off by one misses it
    for d in range(8):
        w[L.STORE_AT + 8 * d + 7] = 0xFF
    w[L.STORE_AT + 7], w[L.STORE_AT + 15] = 8, 9
    return bytes(w)


def part_a():
    d = L.decode_records(planted())
    r = d['records']
    used = [x['index'] for x in r if x['used']]
    check(used == [0, 1, 8, 9, 10, 11, 44], 'used records are exactly the planted seven (0 1 8 9 10 11 44), incl. the last one')
    check(len(r) == 45 and sum(1 for x in r if not x['used']) == 38, '45 records, 38 unused')
    check(r[0]['category'] == 16 and r[0]['design'] == 127 and r[0]['kind'] == 20 and r[0]['slot'] == 3 and r[0]['x'] == -7 and r[0]['y'] == 11
          and r[0]['angle'] == 320 and (r[0]['scale_x'], r[0]['scale_y']) == (150, 90), 'record 0: category, slot, design, kind, signed x / y, angle, scale')
    check(r[0]['surface'] == 'caa_m_torona' and r[0]['layer'] == 'B' and r[8]['surface'] == 'rin_mat00' and r[8]['layer'] == 'A', 'category -> surface name and A / B layer')
    check(r[0]['source'] == 'stock car20.pac /CR20/T004 entry 7' and r[1]['source'] == 'stock car20.pac /CR20/T003 entry 22', 'stock kind: /CR<kind>/T<design/30> entry design%30')
    check(r[8]['source'] == 'player logo store design 0 (256x256)' and r[11]['source'] == 'player logo store design 1 (256x256)', 'kind 26: the player store, sizes from the header')
    check(r[8]['colours'][0] == [9, 8, 7, 255] and r[8]['colours'][1] == [10, 20, 30, 255], 'four slot colours, 4 bytes each')
    check([s['size_byte'] for s in d['store']] == [8, 9] + [255] * 6 and d['store'][2]['size_text'] == 'empty', 'logo store header: slots 8, 9, then empty')
    lines = L.render_one({'arena_id': 201, 'custom_slot': 2, 'file_index': 1}, d)
    text = '\n'.join(lines)
    check('unused records: 38 of 45' in text and 'cat 13 ji_top' in text and 'placed on cats [0, 1, 2, 13]' in text and 'placed on cats [2]' in text,
          'text: unused count, per-category line, store line (design 0 on cats 0 1 2 13)')
    return d


def mutation_seen():
    """The planted checks must FAIL when the record stride is off by one."""
    saved = L.LOGO_STRIDE
    L.LOGO_STRIDE = saved + 1
    before = len(FAILS)
    try:
        import io
        import contextlib
        with contextlib.redirect_stdout(io.StringIO()):
            try:
                part_a()
            except Exception:   # a stride past the blob is also a failure of the planted case
                FAILS.append('stride raised')
    finally:
        L.LOGO_STRIDE = saved
    seen = len(FAILS) > before
    del FAILS[before:]
    check(seen, 'mutation: a record stride of 33 instead of 32 is caught by part A')


def part_b():
    m = S.mirror('userdata_tester_roh')
    if not m:
        print('skip  part B: out\\bench\\userdata_tester_roh not found')
        return
    lines, js, n = L.run(m, '201')
    check(n == 1, 'the tester save: arena 201 found')
    r = js[0]['records']
    cats26 = sorted(set(x['category'] for x in r if x['used'] and x['kind'] == 26))
    check(cats26 == [0, 1, 2, 13], 'player logo (kind 26) on categories 0, 1, 2, 13 and none else: %s' % cats26)
    c16 = sorted((x['design'], x['kind']) for x in r if x['used'] and x['category'] == 16)
    check(c16 == [(112, 20)] * 5 + [(127, 20)] * 3, 'category 16: stock designs 112 x5 / 127 x3, kind 20')
    check(sum(1 for x in r if x['used']) == 16 and [s['size_byte'] for s in js[0]['store']] == [8, 9] + [255] * 6, '16 used records, store 8 / 9 / empty')
    print('\n'.join(lines))


def main():
    part_a()
    mutation_seen()
    part_b()
    print('arena_logos_selftest: %d failed' % len(FAILS))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
