"""S111 TEXFIND: a created arena's player-logo store pictures (kind 26, designs 0..7) as PNGs, offline (`q save PATH --logo-png DIR [--arena SLOT]`; hooked from arena_save.main).

Read-only, 0 game runs, stdlib only. The PNGs are the player's own pictures: DIR must be under out\\ (or outside the checkout), never committed.
Layout (docs/systems/arena_look.md "Created-arena logos", docs/research/s111/CAATRUSSLOGO.md; the game's reader is sub_822AFAF8):
  size byte of design d  work + 487439 + 8 d   8 or 9 = 256x256, 0xFF = empty, anything else = 128x128
  palette                work + 487500 + 1024 d  256 entries x 4 bytes, byte 0 = alpha, then R, G, B (the game's ARGB word, big-endian; sub_822AFAF8 hands the
                         palette to sub_822AF7C8 with r9 = r10 = 0: NO byte reversal and NO row flip, unlike a stock catalogue TGA, so what is here is the game's own order)
  index plane            work + 495692 + (d << 16 for a 256 picture, d << 14 for a 128 one), one palette index a byte, rows top-down
The PNG is written as RGBA with the palette's alpha as the picture's alpha, plus a one-line text (design, size, alpha range, opaque texel count).
"""
import os
import struct
import zlib

import arena_save as A

PAL_AT, PAL_STRIDE, PLANE_AT = 487500, 1024, 495692
SIZE_AT, SIZE_STRIDE = 487439, 8
DESIGNS = 8


def png_bytes(rgba, w, h):
    raw = b''.join(b'\0' + rgba[y * w * 4:(y + 1) * w * 4] for y in range(h))

    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b'')


def decode_design(w, d):
    """The work blob + design -> (rgba bytes, width, height) or None when the slot is empty (size byte 0xFF)."""
    sz = w[SIZE_AT + SIZE_STRIDE * d]
    if sz == 0xFF:
        return None
    side, shift = (256, 16) if sz in (8, 9) else (128, 14)
    pal = w[PAL_AT + PAL_STRIDE * d:PAL_AT + PAL_STRIDE * (d + 1)]
    plane_at = PLANE_AT + (d << shift)
    plane = w[plane_at:plane_at + side * side]
    if len(plane) < side * side:
        raise A.SaveError('design %d: index plane at +%d runs past the work blob (%d bytes)' % (d, plane_at, len(w)))
    table = [bytes((pal[4 * i + 1], pal[4 * i + 2], pal[4 * i + 3], pal[4 * i])) for i in range(256)]   # A,R,G,B -> R,G,B,A
    return b''.join(table[i] for i in plane), side, side


def decode_all(w):
    """-> [(design, rgba, width, height, text)] for every non-empty design 0..7."""
    out = []
    for d in range(DESIGNS):
        r = decode_design(w, d)
        if r is None:
            continue
        rgba, pw, ph = r
        al = rgba[3::4]
        opaque = sum(1 for a in al if a == 255)
        out.append((d, rgba, pw, ph, 'design %d %dx%d alpha %d..%d, %d opaque texels of %d' % (d, pw, ph, min(al), max(al), opaque, pw * ph)))
    return out


def check_out_dir(out_dir):
    """DIR inside the checkout must be under its out\\ (S111 TEXFIND review: the pictures are the player's own, never where git can take them); outside the checkout is the caller's."""
    root = os.path.normcase(os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')))
    p = os.path.normcase(os.path.abspath(out_dir))
    if (p == root or p.startswith(root + os.sep)) and not p.startswith(os.path.join(root, 'out') + os.sep):
        raise A.SaveError('%s is inside the checkout but not under out\\ (the logo pictures are the player\'s own)' % os.path.abspath(out_dir))


def run(path, out_dir, arena=None):
    """-> (lines, files written)."""
    check_out_dir(out_dir)
    want = A.slot_filter(arena) if arena is not None else None
    lines, files = [], []
    os.makedirs(out_dir, exist_ok=True)
    for folder, p in sorted(A.find_profiles(path).items()):
        for nn in sorted(p['cars']):
            if want is not None and nn != want:
                continue
            w, _ = A.inflate_file(p['cars'][nn])
            if len(w) != A.WORK_SIZE:
                raise A.SaveError('work blob is %d bytes, expected %d' % (len(w), A.WORK_SIZE))
            lines.append('arena id %d (custom slot %d, file %02d) player-logo store:' % (200 + nn, nn + 1, nn))
            pics = decode_all(w)
            for d, rgba, pw, ph, text in pics:
                f = os.path.join(out_dir, 'arena%d_logo%d.png' % (200 + nn, d))
                with open(f, 'wb') as fh:
                    fh.write(png_bytes(rgba, pw, ph))
                files.append(f)
                lines.append('  %s -> %s' % (text, f))
            if not pics:
                lines.append('  no design holds a picture (all size bytes 0xFF)')
    if not lines:
        lines.append('no created arena work blob found')
    return lines, files


def main(argv):
    """argv: PATH --logo-png DIR [--arena SLOT]."""
    argv = list(argv)
    arena = out_dir = None
    for flag in ('--arena', '--logo-png'):
        if flag in argv:
            i = argv.index(flag)
            if i + 1 >= len(argv):
                print('q save: %s wants a value' % flag)
                return 2
            if flag == '--arena':
                arena = argv[i + 1]
            else:
                out_dir = argv[i + 1]
            del argv[i:i + 2]
    if len(argv) != 1 or not out_dir:
        print('usage: q save PATH --logo-png DIR [--arena SLOT]   (DIR under out\\ : the pictures are the player\'s own)')
        return 2
    try:
        lines, files = run(argv[0], out_dir, arena)
    except (A.SaveError, ValueError) as e:
        print('q save: %s' % e)
        return 2
    print('\n'.join(lines))
    return 0 if files else 1
