"""S111 TEXSTAT: selftest of q texstat (tools\\q\\qtexstat.py), synthetic PNGs only (no game file): py -I tools\\q\\qtexstat_selftest.py
Planted twin: the alpha read from PNG byte 0 instead of byte 3 (qtexstat.PLANT = 1) must give different counts."""
import os
import struct
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qtexstat  # noqa: E402

FAILS = []


def check(ok, name):
    print('%s %s' % ('PASS' if ok else 'FAIL', name))
    if not ok:
        FAILS.append(name)


def png(rgba, w, h, ft=0):
    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)
    raw = b''
    prev = bytes(w * 4)
    for y in range(h):
        row = rgba[y * w * 4:(y + 1) * w * 4]
        if ft == 2:   # up filter
            row = bytes((row[i] - prev[i]) & 255 for i in range(len(row)))
        raw += bytes([ft]) + row
        prev = rgba[y * w * 4:(y + 1) * w * 4]
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b'')


def picture():
    """4x4 RGBA: row 0 = alpha 255 with R = 0; row 1 = all zero; row 2 = alpha 128; row 3 = alpha 255, R = 255."""
    px = bytearray()
    for y in range(4):
        for x in range(4):
            px += bytes({0: (0, 9, 9, 255), 1: (0, 0, 0, 0), 2: (7, 7, 7, 128), 3: (255, 1, 1, 255)}[y])
    return bytes(px)


def main():
    d = tempfile.mkdtemp(prefix='texstat_')
    pa, pb = os.path.join(d, 'a.png'), os.path.join(d, 'b.png')
    px = picture()
    open(pa, 'wb').write(png(px, 4, 4))
    px2 = bytearray(px)
    px2[3] = 0   # texel (0,0) loses its alpha
    open(pb, 'wb').write(png(bytes(px2), 4, 4, ft=2))
    try:
        qtexstat.PLANT = 0
        w, h, rgba = qtexstat.read_png(pa)
        s = qtexstat.stats(w, h, rgba, 2)
        check((w, h) == (4, 4) and s['alpha255'] == 8 and s['alpha0'] == 4 and s['between'] == 4, 'hist.alpha255_is_png_channel_3')
        check(s['nonzero'] == 12, 'nonzero.texels_with_any_byte')
        check(s['band'] == [[2, 2], [2, 2]] and sum(map(sum, s['band'])) == 8, 'band.2x2_grid')
        w, h, rgba2 = qtexstat.read_png(pb)
        check(rgba2 == bytes(px2), 'png.up_filter_decoded')
        s2 = qtexstat.stats(w, h, rgba2, 2)
        dd = qtexstat.diff(s, s2)
        check(dd['alpha255'] == -1 and dd['alpha0'] == 1 and dd['band'] == [[-1, 0], [0, 0]], 'diff.per_band')
        qtexstat.PLANT = 1
        sp = qtexstat.stats(4, 4, px, 2)
        check(sp['alpha255'] != s['alpha255'] and sp['alpha0'] != s['alpha0'], 'plant.channel_0_is_caught')
        qtexstat.PLANT = 0
        try:
            qtexstat.read_png(os.path.join(d, 'none.png'))
            check(False, 'error.missing_file')
        except qtexstat.TexStatError:
            check(True, 'error.missing_file')
    finally:
        qtexstat.PLANT = 0
        for f in (pa, pb):
            try:
                os.remove(f)
            except OSError:
                pass
        os.rmdir(d)
    print('texstat selftest: %s' % ('FAIL %s' % FAILS if FAILS else 'ok'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
