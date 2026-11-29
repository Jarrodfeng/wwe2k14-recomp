r"""q texpng (S111 TEXDUMP): a pac entry that is a picture -> a PNG, from the player's own files (read-only; the PNG goes where you say, under out\, never committed).

    py tools/q/q.py texpng PAC ENTRY [--name TEX] [--png OUT] [--list]

PAC    a pac name or path (car04, car20, pac\car\car04.pac, parts_ent ...), found under the game's pac folder.
ENTRY  the PACH index and the entry key as `asset pac PAC` lists them: 4/1023 (or p4/1023) = PACH 4, entry 1023; a nested key keeps its slashes (3/1/0).
       Three picture kinds are read: a colour-mapped / true-colour / grey TGA (the Create-an-Arena pattern and logo entries: car04.pac 4/1023 = /CR04/T004,
       car20.pac 3/112 = /CR20/T003 design 112), a DDS file, and a texture directory (--name TEX picks one texture; --list names them).
OUT    default <checkout>\out\texpng\PAC_ENTRY.png. Inside the checkout an OUT is refused outside out\ (the only gitignored folder for it: the PNG is the game's picture); outside the
       checkout it goes where you say.

A TGA is read as the file holds it (the game's own paint reverses the palette B,G,R,A -> A,R,G,B and recolours it: CAAPOSTS2.md); rows are put top-down by the header's origin bit.
The line printed says kind, size, palette / format, and the alpha range, so a ramp that is grey at A = 255 is seen as text too.
"""
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, 'tools', 'wm30'))

# Test only (qtexpng_selftest.py): 1 swap_rb (the palette / BGRA order is taken as RGBA: the old channel slip).
PLANT = 0


class TexPngError(Exception):
    pass


# ------------------------------------------------------------------------------------------------------------------------------------- PNG
def png_bytes(rgba, w, h):
    """RGBA8 (bytes, w*h*4) -> PNG file bytes."""
    if len(rgba) != w * h * 4:
        raise TexPngError('picture %dx%d needs %d bytes, has %d' % (w, h, w * h * 4, len(rgba)))
    raw = b''.join(b'\0' + rgba[y * w * 4:(y + 1) * w * 4] for y in range(h))

    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b'')


# ------------------------------------------------------------------------------------------------------------------------------------- decoders
def _swap(rgba):
    a = bytearray(rgba)
    a[0::4], a[2::4] = rgba[2::4], rgba[0::4]
    return bytes(a)


def decode_tga(b):
    """-> (rgba, w, h, text). Types 1 (colour-mapped), 2 (true colour), 3 (grey); uncompressed."""
    if len(b) < 18:
        raise TexPngError('TGA shorter than its header (%d bytes)' % len(b))
    idl, ctype, itype = b[0], b[1], b[2]
    cfirst, clen, cbits = struct.unpack_from('<HHB', b, 3)
    w, h, bpp, desc = struct.unpack_from('<HHBB', b, 12)
    if itype not in (1, 2, 3) or not w or not h:
        raise TexPngError('TGA type %d %dx%d is not read (types 1, 2, 3 only)' % (itype, w, h))
    p = 18 + idl
    pal = None
    if ctype == 1:
        eb = (cbits + 7) // 8
        if eb not in (3, 4) or p + clen * eb > len(b):
            raise TexPngError('TGA palette of %d x %d bits does not fit' % (clen, cbits))
        pal = []
        for i in range(clen):
            e = b[p + i * eb:p + (i + 1) * eb]
            pal.append((e[2], e[1], e[0], e[3] if eb == 4 else 255))   # file order B, G, R, A
        p += clen * eb
    n = bpp // 8
    if itype == 1 and (n != 1 or pal is None):
        raise TexPngError('colour-mapped TGA with %d bpp / no palette' % bpp)
    if p + w * h * n > len(b):
        raise TexPngError('TGA image data short: %d bytes after the header, %d needed' % (len(b) - p, w * h * n))
    out = bytearray(w * h * 4)
    for y in range(h):
        sy = y if desc & 0x20 else h - 1 - y   # bit 5 set = top-down in the file
        row = b[p + sy * w * n:p + (sy + 1) * w * n]
        for x in range(w):
            if itype == 1:
                i = row[x] - cfirst
                px = pal[i] if 0 <= i < len(pal) else (0, 0, 0, 0)
            elif itype == 3:
                px = (row[x], row[x], row[x], 255)
            else:
                e = row[x * n:(x + 1) * n]
                px = (e[2], e[1], e[0], e[3] if n == 4 else 255)
            o = (y * w + x) * 4
            out[o:o + 4] = bytes(px)
    rgba = bytes(out)
    if PLANT == 1:
        rgba = _swap(rgba)
    a = rgba[3::4]
    text = 'TGA type %d %dx%d %d bpp%s, alpha %d..%d' % (itype, w, h, bpp, (', palette %d x %d bits' % (clen, cbits)) if pal else '', min(a), max(a))
    return rgba, w, h, text


def _bc_colour(b, one_bit):
    c0, c1 = b[0] | b[1] << 8, b[2] | b[3] << 8

    def e(c):
        r, g, bl = (c >> 11) & 31, (c >> 5) & 63, c & 31
        return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (bl << 3) | (bl >> 2), 255)
    p0, p1 = e(c0), e(c1)
    if c0 > c1 or not one_bit:
        p2 = tuple((2 * p0[k] + p1[k]) // 3 for k in range(3)) + (255,)
        p3 = tuple((p0[k] + 2 * p1[k]) // 3 for k in range(3)) + (255,)
    else:
        p2 = tuple((p0[k] + p1[k]) // 2 for k in range(3)) + (255,)
        p3 = (0, 0, 0, 0)
    idx = b[4] | b[5] << 8 | b[6] << 16 | b[7] << 24
    return [(p0, p1, p2, p3)[(idx >> (2 * k)) & 3] for k in range(16)]


def decode_dds(b):
    """-> (rgba, w, h, text): level 0 of a DDS (DXT1 / DXT3 / DXT5, 32-bit BGRA / RGBA, 16-bit A4R4G4B4)."""
    if b[:4] != b'DDS ' or len(b) < 128:
        raise TexPngError('not a DDS')
    h, w = struct.unpack_from('<II', b, 12)
    fc = bytes(b[84:88])
    bits, rm, gm, bm, am = struct.unpack_from('<5I', b, 88)
    d = b[128:]
    out = bytearray(w * h * 4)
    if fc in (b'DXT1', b'DXT3', b'DXT5'):
        bs = 8 if fc == b'DXT1' else 16
        bw, bh = (w + 3) // 4, (h + 3) // 4
        if len(d) < bw * bh * bs:
            raise TexPngError('DDS data short')
        for by in range(bh):
            for bx in range(bw):
                blk = d[(by * bw + bx) * bs:(by * bw + bx + 1) * bs]
                cols = _bc_colour(blk if bs == 8 else blk[8:], fc == b'DXT1')
                al = None
                if fc == b'DXT5':
                    a0, a1 = blk[0], blk[1]
                    tab = [a0, a1] + [((8 - i) * a0 + (i - 1) * a1) // 7 if a0 > a1 else (((6 - i) * a0 + (i - 1) * a1) // 5 if i < 6 else (0 if i == 6 else 255)) for i in range(2, 8)]
                    ab = int.from_bytes(blk[2:8], 'little')
                    al = [tab[(ab >> (3 * k)) & 7] for k in range(16)]
                for k in range(16):
                    x, y = bx * 4 + (k & 3), by * 4 + (k >> 2)
                    if x < w and y < h:
                        c = cols[k]
                        a = al[k] if al else (((blk[k // 2] >> (4 * (k & 1))) & 15) * 17 if fc == b'DXT3' else c[3])
                        out[(y * w + x) * 4:(y * w + x) * 4 + 4] = bytes((c[0], c[1], c[2], a))
        fmt = fc.decode()
    elif fc == b'\0\0\0\0' and bits == 32:
        if len(d) < w * h * 4:
            raise TexPngError('DDS data short')
        bgra = rm == 0x00FF0000
        for i in range(w * h):
            p = d[4 * i:4 * i + 4]
            out[4 * i:4 * i + 4] = bytes((p[2], p[1], p[0], p[3]) if bgra else (p[0], p[1], p[2], p[3]))
        fmt = 'BGRA8' if bgra else 'RGBA8'
    elif fc == b'\0\0\0\0' and bits == 16 and am == 0xF000:
        if len(d) < w * h * 2:
            raise TexPngError('DDS data short')
        for i in range(w * h):
            v = d[2 * i] | d[2 * i + 1] << 8
            out[4 * i:4 * i + 4] = bytes((((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17, (v >> 12) * 17))
        fmt = 'A4R4G4B4'
    else:
        raise TexPngError('DDS format fourcc %s bits %d not read' % (fc.hex(), bits))
    rgba = bytes(out)
    if PLANT == 1:
        rgba = _swap(rgba)
    a = rgba[3::4]
    return rgba, w, h, 'DDS %s %dx%d, alpha %d..%d' % (fmt, w, h, min(a), max(a))


def texdir_records(dec):
    """[(name, blob)] of a texture directory (LE32 count, then 32-byte records from +16: name[16], 'dds\\0', LE32 size, LE32 offset, 4 more bytes)."""
    cnt = struct.unpack_from('<I', dec, 0)[0]
    out = []
    for i in range(cnt):
        r = 16 + 32 * i
        if r + 32 > len(dec):
            break
        name = bytes(dec[r:r + 16]).split(b'\0')[0].decode('latin1')
        size, off = struct.unpack_from('<II', dec, r + 20)
        out.append((name, dec[off:off + size]))
    return out


def is_texdir(dec):
    return len(dec) >= 48 and 1 <= struct.unpack_from('<I', dec, 0)[0] <= 8192 and dec[32:36] == b'dds\0'


def decode_entry(dec, name=None):
    """-> (rgba, w, h, text) of one entry's bytes, or raises TexPngError (a texture directory without --name lists its names)."""
    if dec[:4] == b'DDS ':
        return decode_dds(dec)
    if is_texdir(dec):
        recs = texdir_records(dec)
        if not name:
            raise TexPngError('a texture directory of %d textures: pick one with --name: %s' % (len(recs), ' '.join(n for n, _ in recs[:40]) + (' ...' if len(recs) > 40 else '')))
        for n, blob in recs:
            if n.lower() == name.lower():
                r = decode_dds(blob)
                return r[0], r[1], r[2], n + ': ' + r[3]
        raise TexPngError('no texture %s in the directory (%s)' % (name, ' '.join(n for n, _ in recs[:40])))
    if len(dec) >= 18 and dec[1] in (0, 1) and dec[2] in (1, 2, 3):
        return decode_tga(dec)
    raise TexPngError('entry of %d bytes starting %s is not a TGA, a DDS or a texture directory' % (len(dec), bytes(dec[:8]).hex()))


# ------------------------------------------------------------------------------------------------------------------------------------- the files
def find_pac(word):
    import pac
    if os.path.isfile(word):
        return word
    base = os.path.join(pac.GAME, 'pac')
    stem = word.lower().replace('\\', '/')
    stem = stem if stem.endswith('.pac') else stem + '.pac'
    hits = []
    for dp, _, fs in os.walk(base):
        for f in fs:
            full = os.path.join(dp, f)
            rel = os.path.relpath(full, base).replace('\\', '/').lower()
            if f.lower() == stem or rel == stem:
                hits.append(full)
    if not hits:
        raise TexPngError('no pac %s under %s' % (word, base))
    return sorted(hits)[0]


def entry_bytes(pac_path, entry):
    import pac
    want = entry if entry.startswith('p') else 'p' + entry
    for name, dec in pac.entries(pac.load(pac_path)):
        if name == want:
            return dec
    raise TexPngError('no entry %s in %s (entries are listed by: py tools\\q\\q.py asset pac PAC PACH)' % (want, os.path.basename(pac_path)))


def out_path(out, default_name):
    """The PNG's path: the default under ROOT\\out\\texpng; an OUT inside the checkout must be under out\\ (TexPngError otherwise)."""
    p = os.path.abspath(out) if out else os.path.join(ROOT, 'out', 'texpng', default_name)
    root, keep = os.path.normcase(os.path.abspath(ROOT)), os.path.normcase(os.path.join(os.path.abspath(ROOT), 'out'))
    np = os.path.normcase(p)
    if (np == root or np.startswith(root + os.sep)) and not np.startswith(keep + os.sep):
        raise TexPngError('%s is inside the checkout but not under out\\ (the PNG is the game\'s picture: never where git can take it)' % p)
    return p


def main(argv):
    args = [a for a in argv]
    out = name = None
    listing = False
    pos = []
    while args:
        a = args.pop(0)
        if a == '--png' and args:
            out = args.pop(0)
        elif a == '--name' and args:
            name = args.pop(0)
        elif a == '--list':
            listing = True
        elif a in ('-h', '--help'):
            print(__doc__)
            return 0
        else:
            pos.append(a)
    if len(pos) != 2:
        raise TexPngError('usage: q texpng PAC ENTRY [--name TEX] [--png OUT] [--list]   (q texpng -h)')
    if out:
        out = out_path(out, '')   # refused before any file is read
    path = find_pac(pos[0])
    dec = entry_bytes(path, pos[1])
    if listing and is_texdir(dec):
        for n, blob in texdir_records(dec):
            print('  %-16s %d B' % (n, len(blob)))
        return 0
    rgba, w, h, text = decode_entry(dec, name)
    if not out:
        out = out_path(None, '%s_%s%s.png' % (os.path.splitext(os.path.basename(path))[0], pos[1].replace('/', '_'), ('_' + name) if name else ''))
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, 'wb') as f:
        f.write(png_bytes(rgba, w, h))
    print('texpng %s %s: %s -> %s' % (os.path.basename(path), pos[1], text, out))
    return 0
