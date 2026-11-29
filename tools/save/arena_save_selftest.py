"""S111 QSAVE selftest for tools/save/arena_save.py (`q save PATH`). Part A: planted bytes for every decoded field + twin arenas (always runs).
Part B: the two bench mirrors out\\bench\\userdata_caa / userdata_caa2 re-find what docs/research/s111/CAAPOSTPAINT.md states (skipped when absent).
Run: py -I tools\\save\\arena_save_selftest.py
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arena_save as A  # noqa: E402

FAILS = []


def check(cond, label):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', label))
    if not cond:
        FAILS.append(label)


def zfile(path, payload, prefix=0):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    z = zlib.compress(payload)
    with open(path, 'wb') as f:
        f.write(b'\0' * prefix + b'ZLIB' + struct.pack('<III', A.ZLIB_WORD, len(z), len(payload)) + z)


def put_entry(w, i, cols, pat):
    o = A.ENTRIES_AT + A.ENTRY_SIZE * i
    for j, c in enumerate(cols):
        w[o + 4 * j:o + 4 * j + 3] = bytes(c)
    w[o + 16:o + 18] = struct.pack('>H', pat)


def put_layer(w, i, k, design, col, cat):
    o = A.LAYERS_AT + A.LAYER_SIZE * i
    w[o:o + 32] = b'\xff\xff\xff\xff' + b'\0' * 26 + b'\xff\0'
    w[o] = k
    w[o + 2:o + 4] = struct.pack('>H', design)
    w[o + 4:o + 7] = bytes(col)
    w[o + 30] = cat


def make_work(name, caen, casd, carl, era, ring, pairs, partword, pres, tag):
    w = bytearray(A.WORK_SIZE)
    for i in range(A.LAYER_COUNT):
        o = A.LAYERS_AT + A.LAYER_SIZE * i
        w[o:o + 32] = b'\xff\xff\xff\xff' + b'\0' * 26 + b'\xff\0'
    w[64:68] = struct.pack('>I', 0x000388FF)
    w[72:72 + len(name)] = name.encode()
    w[139], w[140], w[141], w[143], w[144], w[145], w[146], w[147], w[148] = pres, ring, 11, caen, casd, carl, pairs, 0, era
    w[152:156] = struct.pack('>I', partword)
    put_entry(w, 2, [(1 + tag, 2, 3), (4, 5, 6), (7, 8, 9), (0, 0, 0)], 2)          # category 2 (mat)
    put_entry(w, 7, [(160 + tag, 165, 155), (1, 2, 3), (0, 0, 0), (0, 0, 0)], 2)    # post group 1 = category 8
    put_entry(w, 8, [(100, 100 + tag, 100), (0, 0, 0), (9, 8, 7), (0, 0, 0)], 3)    # post group 2 = category 9
    put_entry(w, 13, [(11, 12, 13), (0, 0, 0), (0, 0, 0), (0, 0, 0)], 50)           # category 17
    for i in range(12):                                                              # the twelve rope colours (category 3)
        o = A.SINGLES_AT + 4 * i
        w[o:o + 3] = bytes((20 + i, 30 + tag, 40))
    w[A.SINGLES_AT + 4 * 12:A.SINGLES_AT + 4 * 12 + 3] = bytes((45, 46, 47))        # category 10
    w[A.SINGLES_AT + 4 * 16:A.SINGLES_AT + 4 * 16 + 3] = bytes((70, 71, 72))        # category 24
    put_layer(w, 3, 8, 77, (35, 170, 55 + tag), 0x11)                                # a logo on post group 1
    return bytes(w)


def make_main(cards):
    """cards: {slot: (name, caen, casd, carl, era, pres)} -> the inflated payload of the main save."""
    a = bytearray(0x1224AC)
    for i, (name, caen, casd, carl, era, pres) in cards.items():
        o = A.CARD_BASE + A.CARD_SIZE * i
        a[o + 56:o + 60] = struct.pack('>I', 0x388FF)
        a[o + 60:o + 60 + len(name)] = name.encode()
        a[o + 127] = pres
        a[o + 193], a[o + 194], a[o + 195], a[o + 202] = caen, casd, carl, era
    return struct.pack('>I', 0x1224AC) + b'\0' * 24 + bytes(a)


def plant(root, twin_off=False):
    prof = os.path.join(root, 'B13EBABEBABEBABE', '545408B2', '00000001')
    zfile(os.path.join(prof, '00CustomArena.car', 'SaveData.Dat'), make_work('FIRST', 13, 3, 0, 0, 0, 0b0101, 0x12, 75, 0))
    zfile(os.path.join(prof, '03CustomArena.car', 'SaveData.Dat'), make_work('TWIN', 5, 6, 2, 2, 1, 0b1010, 0x1 | 0x4000, 70, 9))
    cards = {0: ('FIRST', 13, 3, 0, 0, 75), 3: ('TWIN', 5, 6, 2, 2, 70)}
    zfile(os.path.join(prof, 'SaveData.dat', 'SaveData.Dat'), make_main(cards), prefix=0x2CA000 if not twin_off else 16)
    return prof


def part_a():
    root = tempfile.mkdtemp(prefix='arena_save_selftest_')
    try:
        plant(root)
        out = A.decode(root)
        arenas = out['profiles'][0]['arenas']
        check([a['arena_id'] for a in arenas] == [200, 203], 'two arenas found: ids 200 and 203 (twins)')
        f, t = arenas
        fw, tw = f['work'], t['work']
        check((fw['name'], fw['caen'], fw['casd'], fw['carl'], fw['era'], fw['ring_side_pick'], fw['presentation_arena']) == ('FIRST', 13, 3, 0, 0, 0, 75), 'arena 200 name / parts / era / ring / presentation')
        check((tw['name'], tw['caen'], tw['casd'], tw['carl'], tw['era'], tw['ring_side_pick'], tw['presentation_arena']) == ('TWIN', 5, 6, 2, 2, 1, 70), 'arena 203 (twin) has its own values, none of 200\'s')
        check(fw['pair_picks'] == [1, 0, 1, 0] and tw['pair_picks'] == [0, 1, 0, 1], 'pair picks (work +146 bits) per arena')
        check(fw['parts']['off_bits'] == [1, 4] and fw['parts']['entrance_video_on'], 'arena 200: parts word 0x12 = bits 1 and 4 off, ENTRANCE VIDEO on')
        check(tw['parts']['off_bits'] == [0, 14] and not tw['parts']['entrance_video_on'], 'arena 203: bit 0 off = ENTRANCE VIDEO off; bit 14 off')
        check(f['card']['name'] == 'FIRST' and f['card']['caen'] == 13 and t['card']['name'] == 'TWIN' and t['card']['casd'] == 6 and t['card']['era'] == 2, 'the main-save cards decode per slot')
        fp, tp = {r['category']: r for r in f['paint']}, {r['category']: r for r in t['paint']}
        check(fp[8]['colours'][0] == (160, 165, 155) and fp[8]['pattern'] == 2 and fp[9]['colours'][0] == (100, 100, 100) and fp[9]['pattern'] == 3,
              'post group 1 = entry 7 (category 8), group 2 = entry 8 (category 9): colours and pattern words')
        check(tp[8]['colours'][0] == (169, 165, 155) and tp[9]['colours'][0] == (100, 109, 100), 'twin arena\'s post colours are its own')
        check(fp[9]['colours'][2] == (9, 8, 7), 'all four colours of an entry are kept (third colour of group 2)')
        check(fp[2]['colours'][0] == (1, 2, 3) and fp[17]['colours'][0] == (11, 12, 13) and fp[17]['pattern'] == 50, 'mat = entry 2; category 17 = entry 13')
        check(len(fp[3]['colours']) == 12 and fp[3]['colours'][5] == (25, 30, 40) and tp[3]['colours'][5] == (25, 39, 40), 'category 3: the twelve single (rope) colours at +536')
        check(fp[10]['colours'] == [(45, 46, 47)] and fp[24]['colours'] == [(70, 71, 72)] and fp[10]['pattern'] is None, 'single-colour categories 10 and 24 map to table slots 12 and 16')
        check(fp[8]['logo_placed'] and fp[8]['logos'][0]['design'] == 77 and fp[8]['logos'][0]['colour'] == (35, 170, 55), 'a logo record on category 8 is "placed" with its design and colour')
        check(not fp[9]['logo_placed'] and not fp[2]['logo_placed'], 'categories without a layer record show no logo (0xFF records are not logos)')
        check(fp[8]['b_layer_texture'] and not fp[2]['b_layer_texture'], 'category 8 has a B layer texture, the mat does not')
        check(f['trailing_bytes'] == 0, 'no trailing bytes: the file is the work blob only')
        one = A.decode(root, '4')
        check([a['arena_id'] for a in one['profiles'][0]['arenas']] == [203], '--arena 4 (editor slot 4 = file 03) selects arena 203')
        one = A.decode(root, '200')
        check([a['arena_id'] for a in one['profiles'][0]['arenas']] == [200], '--arena 200 selects by arena id')
        # a bare .car file and a bad path
        car = os.path.join(root, 'B13EBABEBABEBABE', '545408B2', '00000001', '03CustomArena.car', 'SaveData.Dat')
        one = A.decode(car)
        by_id = {a['arena_id']: a for a in one['profiles'][0]['arenas']}
        check(by_id[203]['card']['name'] == 'TWIN' and by_id[203]['car_file'] and not by_id[200]['car_file'],
              'PATH = one .car file finds the main save beside it (arena 200 is listed card-only, no work blob)')
        try:
            A.decode(os.path.join(root, 'nope'))
            check(False, 'a missing path is an error')
        except A.SaveError:
            check(True, 'a missing path is an error')
        text, n = A.render(out, paint=True)
        joined = '\n'.join(text)
        check(n == 2 and 'ENTRANCE VIDEO ON' in joined and 'catalogue kind 4 pattern 2' in joined and 'design 77' in joined, 'text output names ENTRANCE VIDEO, the preset key and the logo')
    finally:
        shutil.rmtree(root, ignore_errors=True)


def mutation_seen():
    """The planted checks must FAIL on a wrong map (post group 1 read from entry 8): proves the twins / entries are seen."""
    saved = dict(A.ENTRY_OF)
    A.ENTRY_OF[8] = 8
    before = len(FAILS)
    try:
        import io
        import contextlib
        with contextlib.redirect_stdout(io.StringIO()):
            part_a()
    finally:
        A.ENTRY_OF.clear()
        A.ENTRY_OF.update(saved)
    seen = len(FAILS) > before
    del FAILS[before:]
    check(seen, 'mutation: post group 1 read from the wrong entry is caught by part A')


def mirror(name):
    here = os.path.abspath(HERE)
    cands = []
    p = here
    for _ in range(6):
        p = os.path.dirname(p)
        cands.append(os.path.join(p, 'out', 'bench', name))
    try:
        gc = subprocess.run(['git', '-C', here, 'rev-parse', '--git-common-dir'], capture_output=True, text=True, timeout=20).stdout.strip()
        if gc:
            cands.append(os.path.join(os.path.dirname(os.path.abspath(os.path.join(here, gc))), 'out', 'bench', name))
    except Exception:
        pass
    for c in cands:
        if os.path.isdir(c):
            return c
    return None


def part_b():
    m2, m1 = mirror('userdata_caa2'), mirror('userdata_caa')
    if not m2 or not m1:
        print('skip  part B: out\\bench\\userdata_caa / userdata_caa2 not found')
        return
    a2 = A.decode(m2)['profiles'][0]['arenas'][0]
    p2 = {r['category']: r for r in a2['paint']}
    check(p2[8]['colours'][0] == (160, 165, 155) and p2[8]['pattern'] == 2 and p2[9]['colours'][0] == (100, 100, 100) and p2[9]['pattern'] == 3,
          'caa2: post group 1 (160,165,155) pattern 2, group 2 (100,100,100) pattern 3 (CAAPOSTPAINT)')
    check(p2[2]['colours'][:3] == [(80, 130, 190), (250, 235, 220), (145, 210, 80)] and p2[2]['pattern'] == 2, 'caa2: mat colours / pattern 2 as CAAPOSTPAINT states')
    lg = {r['category']: r['logos'] for r in a2['paint'] if r['logos']}
    check(lg.get(2) and lg[2][0]['colour'] == (145, 10, 130) and lg[8][0]['colour'] == (35, 170, 55) and lg[9][0]['colour'] == (235, 100, 0),
          'caa2: logo colours k 2 (145,10,130), k 8 green (35,170,55), k 9 orange (235,100,0)')
    a1 = A.decode(m1)['profiles'][0]['arenas'][0]
    p1 = {r['category']: r for r in a1['paint']}
    check(p1[8]['colours'][0] == (255, 235, 0) and p1[9]['colours'][0] == (255, 235, 0) and p1[8]['pattern'] == 0, 'caa: ALL GROUPS yellow (255,235,0) in both post entries')
    pt = a1['work']['parts']
    check(pt['entrance_video_on'] and pt['off_bits'] == [1, 4], 'caa: ENTRANCE VIDEO on, the MINI-TRON and FRAME OBJECT bits (1 and 4) off (caa_match_entrance.txt header)')
    check(a1['card'] and a1['card']['arena_id'] == 200 and a1['card']['name'] == 'CUSTOM ARENA', 'caa: the main save\'s card 0 is the arena 200')


def main():
    part_a()
    mutation_seen()
    part_b()
    print('arena_save_selftest: %d failed' % len(FAILS))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
