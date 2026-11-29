"""S111 TEXDUMP: selftest of q texpng (tools\\q\\qtexpng.py), planted pictures only (no game file): py -I tools\\q\\qtexpng_selftest.py
Planted twin: the swapped channel order (qtexpng.PLANT = 1) must change the PNG."""
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qtexpng  # noqa: E402

FAILS = []


def check(ok, name):
    print('%s %s' % ('PASS' if ok else 'FAIL', name))
    if not ok:
        FAILS.append(name)


def unpng(b):
    """-> (w, h, rgba) of a PNG written by png_bytes (RGBA8, filter 0)."""
    assert b[:8] == b'\x89PNG\r\n\x1a\n'
    p, idat = 8, b''
    w = h = 0
    while p < len(b):
        n = struct.unpack_from('>I', b, p)[0]
        tag, body = b[p + 4:p + 8], b[p + 8:p + 8 + n]
        assert struct.unpack_from('>I', b, p + 8 + n)[0] == zlib.crc32(tag + body) & 0xFFFFFFFF
        if tag == b'IHDR':
            w, h = struct.unpack('>II', body[:8])
        elif tag == b'IDAT':
            idat += body
        p += 12 + n
    raw = zlib.decompress(idat)
    rows = [raw[y * (w * 4 + 1) + 1:(y + 1) * (w * 4 + 1)] for y in range(h)]
    return w, h, b''.join(rows)


def tga_cmap_2x2():
    """colour-mapped 2x2, 8 bpp, a 4-entry palette (file order B, G, R, A), bottom-up rows; indices bottom row 0 1, top row 2 3."""
    hdr = bytes([0, 1, 1]) + struct.pack('<HHB', 0, 4, 32) + struct.pack('<HHHHBB', 0, 0, 2, 2, 8, 0)
    pal = bytes([10, 20, 30, 255, 40, 50, 60, 200, 70, 80, 90, 100, 110, 120, 130, 0])
    return hdr + pal + bytes([0, 1, 2, 3])


def main():
    b = tga_cmap_2x2()
    qtexpng.PLANT = 0
    rgba, w, h, text = qtexpng.decode_entry(b)
    # file bottom-up: the first stored row (indices 0 1) is the BOTTOM row of the picture
    top, bottom = rgba[:8], rgba[8:]
    check((w, h) == (2, 2) and top == bytes([90, 80, 70, 100, 130, 120, 110, 0]) and bottom == bytes([30, 20, 10, 255, 60, 50, 40, 200]), 'tga.palette_bgra_to_rgba_rows_flipped')
    check('palette 4 x 32 bits' in text and 'alpha 0..255' in text, 'tga.text')
    p0 = qtexpng.png_bytes(rgba, w, h)
    check(unpng(p0) == (2, 2, rgba), 'png.roundtrip')
    qtexpng.PLANT = 1
    rgba1, _, _, _ = qtexpng.decode_entry(b)
    p1 = qtexpng.png_bytes(rgba1, w, h)
    qtexpng.PLANT = 0
    check(p1 != p0 and rgba1[0] == rgba[2], 'twin.swapped_channel_order_changes_png')
    # a DDS: BGRA8 1x1 (B 1, G 2, R 3, A 4) -> R 3 G 2 B 1 A 4
    dds = bytearray(128)
    dds[:4] = b'DDS '
    struct.pack_into('<II', dds, 12, 1, 1)
    struct.pack_into('<5I', dds, 88, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000)
    r, _, _, t = qtexpng.decode_entry(bytes(dds) + bytes([1, 2, 3, 4]))
    check(r == bytes([3, 2, 1, 4]) and 'BGRA8' in t, 'dds.bgra8_order')
    try:
        qtexpng.decode_entry(b'\x00' * 40)
        check(False, 'refuse.unknown_entry')
    except qtexpng.TexPngError:
        check(True, 'refuse.unknown_entry')
    # the PNG is the game's picture: inside the checkout only under out\ (gitignored); the default goes there whatever the folder q runs from
    try:
        qtexpng.out_path(os.path.join(qtexpng.ROOT, 'docs', 'x.png'), 'x.png')
        check(False, 'refuse.png_in_repo_outside_out')
    except qtexpng.TexPngError:
        check(True, 'refuse.png_in_repo_outside_out')
    d = qtexpng.out_path(None, 'car04_4_1023.png')
    check(os.path.normcase(d) == os.path.normcase(os.path.join(qtexpng.ROOT, 'out', 'texpng', 'car04_4_1023.png')), 'default.under_root_out')
    print('ALL PASS' if not FAILS else 'FAILED: ' + ', '.join(FAILS))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
