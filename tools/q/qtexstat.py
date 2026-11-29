r"""q texstat (S111 TEXSTAT): the numbers of a TEXDUMP picture, so a dumped texture is judged by count and not by eye (CAATRUSSLOGO4 judged one by eye and was wrong).

    py tools/q/q.py texstat PNG [PNG2] [--band N] [--json]

PNG   a picture --wwe2k14_tex_dump wrote (captures\NNN_pPID\texdump\NAME_ours.png / NAME_game.png) or q texpng wrote: 8-bit RGBA / RGB / grey / grey+alpha, not interlaced.
      Read only (the player's own file under out\ or captures\; never committed).
Prints: size; the alpha histogram (alpha 0 / alpha 255 / between); nonzero = texels with any non-zero byte; a band map (N x N grid, default 8, cells of alpha-255 counts).
With two PNGs: both stats, then the per-band diff (second minus first) and the total.

The census match: the census item countalpha255(ADDR,LEN) counts "the first byte of each 4 (byte 0 of a texel)" of GUEST memory, where a texel is a big-endian ARGB word (alpha at byte
0; q texpng: the game's paint turns the file's B,G,R,A into A,R,G,B). The dump writer (src\renderer_scene\tex_dump.h DecodeRgba) writes RGBA with alpha at byte 3 of each texel. So the
census's byte 0 is the PNG's CHANNEL 3 (A): `alpha255` here = countalpha255 over the same picture, and `nonzero` = countnz / 4-byte texel (a texel counted once, not per byte).
"""
import json
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

# Test only (qtexstat_selftest.py): 1 the alpha is read from PNG byte 0 (R) instead of byte 3 (the off-by-one channel slip).
PLANT = 0
ALPHA_CH = 3


class TexStatError(Exception):
    pass


def read_png(path):
    """-> (w, h, rgba bytes w*h*4). 8-bit, non-interlaced; grey / grey+alpha / RGB / RGBA (a missing alpha is 255)."""
    try:
        with open(path, 'rb') as f:
            b = f.read()
    except OSError as e:
        raise TexStatError('%s: %s' % (path, e))
    if b[:8] != b'\x89PNG\r\n\x1a\n':
        raise TexStatError('%s: not a PNG' % path)
    p, idat, w, h, ct = 8, b'', 0, 0, -1
    while p + 8 <= len(b):
        n = struct.unpack_from('>I', b, p)[0]
        tag, body = b[p + 4:p + 8], b[p + 8:p + 8 + n]
        if tag == b'IHDR':
            w, h, depth, ct, _, _, il = struct.unpack('>IIBBBBB', body[:13])
            if depth != 8 or il != 0 or ct not in (0, 2, 4, 6):
                raise TexStatError('%s: only 8-bit non-interlaced grey / RGB / RGBA PNG (depth %d, colour type %d, interlace %d)' % (path, depth, ct, il))
        elif tag == b'IDAT':
            idat += body
        elif tag == b'IEND':
            break
        p += 12 + n
    if not w or not h or ct < 0:
        raise TexStatError('%s: no IHDR' % path)
    bpp = {0: 1, 2: 3, 4: 2, 6: 4}[ct]
    try:
        raw = zlib.decompress(idat)
    except zlib.error as e:
        raise TexStatError('%s: bad pixel data (%s)' % (path, e))
    stride = w * bpp
    if len(raw) < h * (stride + 1):
        raise TexStatError('%s: pixel data short (%d < %d)' % (path, len(raw), h * (stride + 1)))
    out = bytearray()
    prev = bytearray(stride)
    for y in range(h):
        ft = raw[y * (stride + 1)]
        cur = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = cur[i - bpp] if i >= bpp else 0
            c = prev[i - bpp] if i >= bpp else 0
            up = prev[i]
            if ft == 1:
                cur[i] = (cur[i] + a) & 255
            elif ft == 2:
                cur[i] = (cur[i] + up) & 255
            elif ft == 3:
                cur[i] = (cur[i] + ((a + up) >> 1)) & 255
            elif ft == 4:
                pa, pb, pc = abs(up - c), abs(a - c), abs(a + up - 2 * c)
                pr = a if (pa <= pb and pa <= pc) else (up if pb <= pc else c)
                cur[i] = (cur[i] + pr) & 255
            elif ft != 0:
                raise TexStatError('%s: bad filter %d' % (path, ft))
        prev = cur
        out += cur
    if ct == 6:
        return w, h, bytes(out)
    rgba = bytearray(w * h * 4)
    for i in range(w * h):
        if ct == 2:
            rgba[4 * i:4 * i + 4] = bytes((out[3 * i], out[3 * i + 1], out[3 * i + 2], 255))
        elif ct == 0:
            rgba[4 * i:4 * i + 4] = bytes((out[i], out[i], out[i], 255))
        else:
            rgba[4 * i:4 * i + 4] = bytes((out[2 * i], out[2 * i], out[2 * i], out[2 * i + 1]))
    return w, h, bytes(rgba)


def stats(w, h, rgba, n):
    """-> dict: size, alpha0 / alpha255 / between, nonzero (texels with any non-zero byte), band (n x n alpha-255 counts)."""
    ch = 0 if PLANT == 1 else ALPHA_CH
    al = rgba[ch::4]
    a0, a255 = al.count(0), al.count(255)
    zero4 = b'\0\0\0\0'
    nonzero = sum(1 for i in range(0, len(rgba), 4) if rgba[i:i + 4] != zero4)
    band = [[0] * n for _ in range(n)]
    for y in range(h):
        by = y * n // h
        row = al[y * w:(y + 1) * w]
        for bx in range(n):
            x0, x1 = (bx * w + n - 1) // n, ((bx + 1) * w + n - 1) // n   # the columns whose x*n//w == bx
            band[by][bx] += row[x0:x1].count(255)
    return {'w': w, 'h': h, 'texels': w * h, 'alpha0': a0, 'alpha255': a255, 'between': w * h - a0 - a255, 'nonzero': nonzero, 'band': band}


def grid_text(g, signed=False):
    wd = max([len(('%+d' if signed else '%d') % v) for r in g for v in r] + [1])
    return '\n'.join('    ' + ' '.join((('%+*d' if signed else '%*d') % (wd, v)) for v in r) for r in g)


def head_text(name, s):
    return ('%s: %dx%d  texels %d  alpha0 %d  alpha255 %d  between %d  nonzero %d   (alpha255 = census countalpha255 of the same picture; PNG channel %d)'
            % (name, s['w'], s['h'], s['texels'], s['alpha0'], s['alpha255'], s['between'], s['nonzero'], ALPHA_CH))


def diff(a, b):
    d = {k: b[k] - a[k] for k in ('alpha0', 'alpha255', 'between', 'nonzero')}
    d['band'] = [[b['band'][y][x] - a['band'][y][x] for x in range(len(a['band'][0]))] for y in range(len(a['band']))]
    return d


def main(argv):
    args = list(argv)
    n, js, pos = 8, False, []
    while args:
        a = args.pop(0)
        if a == '--band' and args:
            try:
                n = int(args.pop(0))
            except ValueError:
                raise TexStatError('--band N: N must be a whole number')
        elif a == '--json':
            js = True
        elif a in ('-h', '--help'):
            print(__doc__)
            return 0
        else:
            pos.append(a)
    if not 1 <= len(pos) <= 2 or not 1 <= n <= 64:
        raise TexStatError('usage: q texstat PNG [PNG2] [--band N (1..64)] [--json]   (q texstat -h)')
    st = []
    for p in pos:
        w, h, rgba = read_png(p)
        st.append(stats(w, h, rgba, n))
    if len(st) == 2 and (st[0]['w'], st[0]['h']) != (st[1]['w'], st[1]['h']):
        print('note: sizes differ (%dx%d against %dx%d): the bands cover the whole picture each, so the diff compares fractions of the picture' % (st[0]['w'], st[0]['h'], st[1]['w'], st[1]['h']), file=sys.stderr)
    d = diff(st[0], st[1]) if len(st) == 2 else None
    if js:
        print(json.dumps({'files': pos, 'stats': st, 'diff': d}))
        return 0
    for p, s in zip(pos, st):
        print(head_text(os.path.basename(p), s))
        print('  alpha-255 per band (%dx%d grid, row 0 = top):' % (n, n))
        print(grid_text(s['band']))
    if d:
        print('diff (%s minus %s): alpha0 %+d  alpha255 %+d  between %+d  nonzero %+d' % (os.path.basename(pos[1]), os.path.basename(pos[0]), d['alpha0'], d['alpha255'], d['between'], d['nonzero']))
        print(grid_text(d['band'], True))
    return 0
