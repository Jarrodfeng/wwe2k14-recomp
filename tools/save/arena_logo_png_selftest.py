"""S111 TEXFIND selftest for tools/save/arena_logo_png.py (`q save PATH --logo-png DIR`). Part A: a planted work blob (a 256 picture in design 0, a 128 picture in design 2, the rest empty):
size, channel order (palette byte 0 = alpha, then R G B), the plane offsets (d << 16 / d << 14), empty slots skipped; planted twin: the plane base off by one must FAIL part A. Part B: the tester
save out\\bench\\userdata_tester_roh (arena 201): slots 0 and 1 decode to non-empty 256x256 pictures (skipped when absent).
Run: py -I tools\\save\\arena_logo_png_selftest.py
"""
import os
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import arena_save as A  # noqa: E402
import arena_logo_png as P  # noqa: E402
import arena_save_selftest as S  # noqa: E402  (mirror())

FAILS = []


def check(cond, label):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', label))
    if not cond:
        FAILS.append(label)


def planted():
    w = bytearray(A.WORK_SIZE)
    for d in range(8):
        w[P.SIZE_AT + 8 * d] = 0xFF
    w[P.SIZE_AT + 0] = 8                      # design 0: 256x256
    w[P.SIZE_AT + 16] = 7                     # design 2: 128x128 (any other byte)
    p0, p2 = P.PAL_AT, P.PAL_AT + 2 * P.PAL_STRIDE
    w[p0 + 4 * 5:p0 + 4 * 5 + 4] = bytes((255, 10, 20, 30))    # index 5 = A 255, R 10, G 20, B 30
    w[p0 + 4 * 6:p0 + 4 * 6 + 4] = bytes((128, 200, 100, 50))
    w[p2 + 4 * 9:p2 + 4 * 9 + 4] = bytes((255, 1, 2, 3))
    plane0 = 495692 + (0 << 16)               # the layout's own numbers (arena_look.md), not the module's constant
    w[plane0 + 3 * 256 + 7] = 5               # row 3, col 7
    w[plane0 + 255 * 256 + 255] = 6           # the last texel
    plane2 = 495692 + (2 << 14)
    w[plane2 + 100 * 128 + 4] = 9
    return bytes(w)


def part_a():
    w = planted()
    pics = P.decode_all(w)
    check([p[0] for p in pics] == [0, 2], 'only the two non-empty designs decode (0 and 2)')
    d0 = [p for p in pics if p[0] == 0][0]
    d2 = [p for p in pics if p[0] == 2][0]
    check(d0[2:4] == (256, 256) and d2[2:4] == (128, 128), 'size byte 8 = 256x256, another byte = 128x128')
    px = lambda p, x, y: tuple(p[1][4 * (y * p[2] + x):4 * (y * p[2] + x) + 4])   # noqa: E731
    check(px(d0, 7, 3) == (10, 20, 30, 255), 'texel (7,3) of design 0: palette A,R,G,B -> R,G,B,A = 10 20 30 255')
    check(px(d0, 255, 255) == (200, 100, 50, 128), 'the last texel of design 0 (alpha 128 kept)')
    check(px(d0, 0, 0) == (0, 0, 0, 0), 'an index 0 texel is the palette entry 0 (here clear)')
    check(px(d2, 4, 100) == (1, 2, 3, 255), 'design 2 plane at +(2 << 14), its own palette (+2 x 1024)')
    out = tempfile.mkdtemp(prefix='logopng_')
    from arena_logo_png import png_bytes
    data = png_bytes(d0[1], 256, 256)
    check(data[:8] == b'\x89PNG\r\n\x1a\n' and zlib.decompress(data[data.index(b'IDAT') + 4:data.index(b'IEND') - 8])[:1] == b'\0', 'a PNG file is written (signature, one filter byte a row)')
    return out


def mutation_seen():
    saved = P.PLANE_AT
    P.PLANE_AT = saved + 1
    before = len(FAILS)
    try:
        import io
        import contextlib
        with contextlib.redirect_stdout(io.StringIO()):
            part_a()
    finally:
        P.PLANE_AT = saved
    seen = len(FAILS) > before
    del FAILS[before:]
    check(seen, 'mutation: an index plane base off by one is caught by part A')


def part_b():
    m = S.mirror('userdata_tester_roh')
    if not m:
        print('skip  part B: out\\bench\\userdata_tester_roh not found')
        return
    out = tempfile.mkdtemp(prefix='logopng_b_')
    lines, files = P.run(m, out, '201')
    check(len(files) == 2 and all(os.path.getsize(f) > 1000 for f in files), 'the tester save, arena 201: two PNGs (slots 0 and 1)')
    w = None
    for folder, p in sorted(A.find_profiles(m).items()):
        w, _ = A.inflate_file(p['cars'][1])
    for d in (0, 1):
        rgba, pw, ph = P.decode_design(w, d)
        opaque = sum(1 for a in rgba[3::4] if a == 255)
        check((pw, ph) == (256, 256) and opaque > 500, 'slot %d: a 256x256 picture with %d opaque texels' % (d, opaque))
    print('\n'.join(lines))


def part_guard():
    """S111 TEXFIND review: DIR inside the checkout but not under out\\ is refused before anything is written (the pictures are the player's own)."""
    root = os.path.abspath(os.path.join(HERE, '..', '..'))
    bad = os.path.join(root, 'docs', 'logo_png_guard_selftest')
    try:
        P.run(os.path.join(root, 'out', 'no_such_save_folder'), bad)
        refused = False
    except A.SaveError as e:
        refused = 'under out' in str(e)
    made = os.path.isdir(bad)
    if made:
        os.rmdir(bad)
    check(refused and not made, 'a DIR inside the checkout but not under out\\ is refused, nothing made')


def main():
    part_a()
    mutation_seen()
    part_guard()
    part_b()
    print('arena_logo_png_selftest: %d failed' % len(FAILS))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
