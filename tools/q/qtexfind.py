r"""q texfind (S111 TEXFIND): which dumped textures contain a known picture (a placed logo), where, and at what size / turn. Offline, numpy only, read-only.

    py tools/q/q.py texfind NEEDLE.png DUMPDIR [--min-scale 25] [--max-scale 200] [--angles step:45 | LIST | all] [--top N] [--threshold T] [--coarse N] [--refine N] [--json]

NEEDLE.png   the picture to find (the player-logo store picture from `q save PATH --logo-png DIR`, or any RGBA PNG). Its alpha is the shape; a needle with no alpha range is matched by its brightness.
DUMPDIR      a TEXDUMP folder (<captures>\NNN_pPID\texdump\: NAME_ours.png / NAME_game.png and texdump.txt; run with --wwe2k14_tex_dump=* to hold every texture of the scene).
--min-scale / --max-scale   the placed size, percent of the needle (default 25..200: the game places a logo at 0..200 %). The width and the height are scaled SEPARATELY (a logo record has a
             scale x and a scale y: the tester's ROH is stretched on the entrance screen), on a ladder of ratio 1.35 (aspect within 1/3..3).
--angles     the turns tried, degrees clockwise: a comma list, `all` (every 15), `step:N` (every N; default step:45).
--coarse N   the REFINE pass works on the picture shrunk (block mean) to a longer side <= N (default 256); 0 = full size (slow). The first (screening) pass is always <= 128.
--refine N   the screening pass scores every picture, the refine pass re-searches the best N (default 24) of those scoring >= 0.25 around their best (finer scale, +-30 degrees in 10s).
--threshold  a hit counts as FOUND at or above this score (default 0.5) when it also beats its mirrored decoy by MIN_LIFT. Exit 0 = a hit is FOUND; 1 = NOT FOUND and every picture was
             judged; 3 = nothing FOUND and something could NOT be judged (below).

The match is a zero-normalised correlation over the needle's support (weights: its bounding box for the shape, its opaque texels for the inner brightness), so a recoloured logo still matches
(the sign of the contrast may flip: the score is the absolute value, `-` marks an inverted contrast). Three channels are tried and the best kept: `shape/L` (needle alpha against the
picture's brightness: a logo on a plain ground), `shape/A` (against the picture's alpha; skipped when the picture has none) and `inner/L` (the needle's own brightness pattern against the
picture's). A picture whose brightness is nearly flat is not searched (faint noise correlates by chance with any shape). The window must have a brightness spread of MIN_STD; a logo recoloured
to the colour of its ground cannot be found by brightness. Output: score, picture, side (game = the paint store's copy of the game's picture, ours = what our renderer was handed), box x,y,w,h
in picture pixels (and u,v fractions; w / h are the turned needle's extent), scale x / y, angle, and the texdump.txt lines of that name (the picture line: format / size / frame / where taken;
the `mat` lines: shader, part = slot). A needle that is NOT in a picture scores low there; read the score.
CANNOT JUDGE (S111 TEXFIND review; said, never a silent NOT FOUND): (1) a picture too flat to search (brightness std under FLAT_PICTURE and no alpha range, yet not one uniform colour:
a logo recoloured to within a few levels of its ground's brightness) is named; (2) `JUDGE?`: a hit at or above the threshold whose lift cannot pass because the needle is nearly its own
mirror (the decoy is then no chance level: it scores about score x the needle's mirror likeness); (3) `MIRROR`: the decoy beats the needle by MIN_LIFT at or above the threshold (the
picture may hold the needle MIRRORED: the logo raster sub_822B6378 never mirrors, its source map is a turn over the record's unsigned scales, so a flip is the texture's or our dump's). The
decoy's own best place is searched (every size and turn) in each refined picture for (3): the decoy scored at the needle's place alone cannot see a mirrored copy elsewhere.
"""
import json
import math
import os
import re
import struct
import sys
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

# Test only (qtexfind_selftest.py): 1 no_rotation (only angle 0 is tried, in both passes: a rotated copy is missed); 2 flat_by_brightness (a picture is flat by its brightness alone:
# the old rule, a shape held in alpha is skipped).
PLANT = 0
MIN_PX = 8          # a scaled needle smaller than this (search pixels) on a side is not tried
MIN_SUPPORT = 40    # weights below this many search pixels: not a shape
MIN_STD = 0.08      # a haystack window flatter than this (std of brightness, 0..1) scores 0: faint noise correlates by chance with any shape
FLAT_PICTURE = 0.03   # a picture whose brightness std is under this (and whose alpha is as flat) is not searched: CANNOT JUDGE unless it is one uniform colour
UNIFORM = 1.5 / 255   # a picture whose brightness and alpha each span under this is one colour: it holds no picture (judged, not listed)
SCREEN_PX = 128     # the screening pass's longer side
SCREEN_MIN = 0.25   # a picture scoring under this in the screening pass is not refined
MIN_LIFT = 0.15     # FOUND needs the score to beat the mirrored decoy's score (the chance level of that picture) by this much
SCREEN_KEEP = 6     # the screening pass keeps this many distinct places a picture and refines each
PER_PICTURE = 2     # a picture lists at most this many distinct places
LADDER = 1.35
ASPECT = 3.0


class TexFindError(Exception):
    pass


# ------------------------------------------------------------------------------------------------------------------------------------- PNG in
def read_png(path):
    """-> (h, w, 4) uint8 RGBA. 8-bit, non-interlaced grey / grey+alpha / RGB / RGBA (a missing alpha is 255)."""
    try:
        with open(path, 'rb') as f:
            b = f.read()
    except OSError as e:
        raise TexFindError('%s: %s' % (path, e))
    if b[:8] != b'\x89PNG\r\n\x1a\n':
        raise TexFindError('%s: not a PNG' % path)
    p, idat, w, h, ct = 8, [], 0, 0, -1
    while p + 8 <= len(b):
        n = struct.unpack_from('>I', b, p)[0]
        tag, body = b[p + 4:p + 8], b[p + 8:p + 8 + n]
        if tag == b'IHDR':
            w, h, depth, ct, _, _, il = struct.unpack('>IIBBBBB', body[:13])
            if depth != 8 or il != 0 or ct not in (0, 2, 4, 6):
                raise TexFindError('%s: only 8-bit non-interlaced grey / RGB / RGBA PNG' % path)
        elif tag == b'IDAT':
            idat.append(body)
        elif tag == b'IEND':
            break
        p += 12 + n
    if not w or not h or ct < 0:
        raise TexFindError('%s: no IHDR' % path)
    bpp = {0: 1, 2: 3, 4: 2, 6: 4}[ct]
    try:
        raw = np.frombuffer(zlib.decompress(b''.join(idat)), np.uint8)
    except zlib.error as e:
        raise TexFindError('%s: bad pixel data (%s)' % (path, e))
    stride = w * bpp
    if raw.size < h * (stride + 1):
        raise TexFindError('%s: pixel data short' % path)
    rows = raw[:h * (stride + 1)].reshape(h, stride + 1)
    filt = rows[:, 0]
    img = rows[:, 1:].copy()
    if np.any(filt > 2) or np.any(filt == 3):
        import qtexstat   # Average / Paeth rows: the (slow) per-byte reader
        _, _, rgba = qtexstat.read_png(path)
        return np.frombuffer(bytes(rgba), np.uint8).reshape(h, w, 4).copy()
    for y in range(h):
        if filt[y] == 1:
            img[y] = (np.cumsum(img[y].reshape(w, bpp), axis=0, dtype=np.uint32) % 256).astype(np.uint8).reshape(-1)
        elif filt[y] == 2 and y:
            img[y] = (img[y].astype(np.uint16) + img[y - 1]).astype(np.uint8)
    px = img.reshape(h, w, bpp)
    out = np.empty((h, w, 4), np.uint8)
    if bpp == 1:
        out[..., :3], out[..., 3] = px, 255
    elif bpp == 2:
        out[..., :3], out[..., 3] = px[..., :1], px[..., 1]
    elif bpp == 3:
        out[..., :3], out[..., 3] = px, 255
    else:
        out[...] = px
    return out


# ------------------------------------------------------------------------------------------------------------------------------------- features
def features(rgba):
    """RGBA uint8 -> (alpha, brightness) float32 0..1."""
    f = rgba.astype(np.float32) / 255.0
    return f[..., 3], 0.299 * f[..., 0] + 0.587 * f[..., 1] + 0.114 * f[..., 2]


def block_mean(a, k):
    if k <= 1:
        return a
    h, w = (a.shape[0] // k) * k, (a.shape[1] // k) * k
    return a[:h, :w].reshape(h // k, k, w // k, k).mean(axis=(1, 3), dtype=np.float32)


def bilinear(img, xs, ys):
    """img (h, w); xs / ys float source coordinates (any shape): bilinear, zero outside."""
    h, w = img.shape
    x0, y0 = np.floor(xs).astype(np.int64), np.floor(ys).astype(np.int64)
    fx, fy = (xs - x0).astype(np.float32), (ys - y0).astype(np.float32)

    def at(yy, xx):
        ok = (xx >= 0) & (xx < w) & (yy >= 0) & (yy < h)
        return np.where(ok, img[np.clip(yy, 0, h - 1), np.clip(xx, 0, w - 1)], 0.0)
    return (at(y0, x0) * (1 - fx) * (1 - fy) + at(y0, x0 + 1) * fx * (1 - fy) + at(y0 + 1, x0) * (1 - fx) * fy + at(y0 + 1, x0 + 1) * fx * fy).astype(np.float32)


def warp(alpha, lum, kx, ky, angle):
    """Scale the width by kx and the height by ky, then turn `angle` degrees clockwise (y down) about the centre: -> (alpha, lum) on the canvas that holds the result. lum is the
    brightness under the shape (premultiplied sampling, divided back)."""
    h, w = alpha.shape
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    ow = max(1, int(math.ceil(abs(w * kx * c) + abs(h * ky * s) - 1e-6)))
    oh = max(1, int(math.ceil(abs(w * kx * s) + abs(h * ky * c) - 1e-6)))
    yy, xx = np.mgrid[0:oh, 0:ow].astype(np.float32)
    dx, dy = xx + 0.5 - ow / 2.0, yy + 0.5 - oh / 2.0
    ux, uy = c * dx + s * dy, -s * dx + c * dy   # the inverse turn, then the inverse scale
    sx = ux / kx + w / 2.0 - 0.5
    sy = uy / ky + h / 2.0 - 0.5
    a = bilinear(alpha, sx, sy)
    lp = bilinear(alpha * lum, sx, sy)
    return a, np.where(a > 1e-3, lp / np.maximum(a, 1e-3), 0.0).astype(np.float32)


def fast_len(n):
    best = None
    for p2 in range(0, 16):
        for p3 in range(0, 10):
            for p5 in range(0, 6):
                v = (2 ** p2) * (3 ** p3) * (5 ** p5)
                if v >= n and (best is None or v < best):
                    best = v
    return best


class Haystack:
    """One picture's feature planes at the search resolution, with the FFTs the correlations reuse. flat = nothing to search."""

    def __init__(self, rgba, longest):
        a, l = features(rgba)
        self.full = a.shape
        f = 1 if not longest else max(1, int(math.ceil(max(a.shape) / float(longest))))
        self.f = f
        self.uniform = float(np.ptp(l)) < UNIFORM and float(np.ptp(a)) < UNIFORM   # one colour at full size: nothing in it
        self.planes = {'L': block_mean(l, f), 'A': block_mean(a, f)}
        self.hh, self.hw = self.planes['L'].shape
        self.l_flat = float(self.planes['L'].std()) < FLAT_PICTURE
        self.has_alpha = float(self.planes['A'].std()) >= FLAT_PICTURE
        self.flat = self.l_flat and (PLANT == 2 or not self.has_alpha)   # a flat brightness with a shaped alpha is still searched (shape/A)
        self.size = (fast_len(self.hh), fast_len(self.hw))
        self.ff = {}
        if not self.flat:
            for k, p in self.planes.items():
                if (k == 'A' and not self.has_alpha) or (k == 'L' and self.l_flat):
                    continue
                self.ff[k] = (np.fft.rfft2(p, s=self.size), np.fft.rfft2(p * p, s=self.size))

    def ncc(self, plane, t, w):
        """Zero-normalised correlation of template t (zero-mean under weights w) over the valid window positions: -> (hh-th+1, hw-tw+1) float32, signed."""
        th, tw = t.shape
        if th > self.hh or tw > self.hw or plane not in self.ff:
            return None
        sw = float(w.sum())
        t2 = float((w * t * t).sum())
        if sw < MIN_SUPPORT or t2 < 1e-6:
            return None
        fh, fh2 = self.ff[plane]
        fw = np.fft.rfft2(w, s=self.size)
        ft = np.fft.rfft2(w * t, s=self.size)
        oh, ow = self.hh - th + 1, self.hw - tw + 1

        def corr(a, b):
            return np.fft.irfft2(a * np.conj(b), s=self.size)[:oh, :ow]
        s1, s2, num = corr(fh, fw), corr(fh2, fw), corr(fh, ft)
        var = s2 - s1 * s1 / sw
        ok = var > (MIN_STD * MIN_STD) * sw
        den = np.sqrt(np.where(ok, var, 1.0) * t2)
        return np.where(ok, num / den, 0.0).astype(np.float32)


def ladder(lo, hi, ratio=LADDER):
    """Scale factors (not percent) lo..hi percent: 100 % * ratio^k inside the range, plus both ends."""
    ks, k = [1.0], 1.0
    while k * ratio <= hi / 100.0 + 1e-9:
        k *= ratio
        ks.append(k)
    k = 1.0
    while k / ratio >= lo / 100.0 - 1e-9:
        k /= ratio
        ks.append(k)
    ks += [lo / 100.0, hi / 100.0]
    return sorted(set(round(x, 4) for x in ks if lo / 100.0 - 1e-9 <= x <= hi / 100.0 + 1e-9 and x > 0))


def pairs_of(ks):
    return [(a, b) for a in ks for b in ks if 1.0 / ASPECT <= a / b <= ASPECT]


def parse_angles(txt):
    if txt == 'all':
        return [float(a) for a in range(0, 360, 15)]
    if txt.startswith('step:'):
        try:
            st = int(txt[5:])
        except ValueError:
            raise TexFindError('--angles step:N wants a whole N')
        if not 1 <= st <= 180:
            raise TexFindError('--angles step:N wants N in 1..180')
        return [float(a) for a in range(0, 360, st)]
    try:
        return [float(x) % 360 for x in txt.split(',') if x.strip() != '']
    except ValueError:
        raise TexFindError('--angles wants a comma list of degrees, `all` or `step:N`')


class Needle:
    def __init__(self, rgba):
        a, l = features(rgba)
        self.flat = float(a.max() - a.min()) < 0.02   # no alpha range: the brightness is the picture
        if self.flat:
            self.alpha, self.lum = np.ones_like(a), l
        else:
            ys, xs = np.nonzero(a > 0.02)
            if ys.size == 0:
                raise TexFindError('the needle is fully transparent')
            y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
            self.alpha, self.lum = a[y0:y1, x0:x1], l[y0:y1, x0:x1]
        self.h, self.w = self.alpha.shape
        self.msim = mirror_likeness(self.alpha, self.lum, self.flat)


def mirror_likeness(a, l, flat):
    """How alike the needle and its left-right mirror are, per channel family ('shape' = the zero-mean alpha over the box, 'inner' = the brightness under the opaque texels), as the
    correlation the search computes: 1 = the needle is its own mirror, so the decoy scores as high as the needle wherever the needle is (no chance level)."""
    def like(t):
        n = float((t * t).sum())
        return float((t * t[:, ::-1]).sum()) / n if n > 1e-9 else 1.0
    out = {}
    if not flat:
        out['shape'] = like(a - a.mean())
    sup = (a >= 0.5).astype(np.float32)
    if sup.sum() >= 1:
        out['inner'] = like((l - float((sup * l).sum() / sup.sum())) * sup)
    return out


def variants(needle, hay, kx, ky, angle):
    """The (name, plane, template, weights) triples for the needle at scales kx / ky (of the picture's pixels) and angle, at the haystack's search resolution."""
    kx, ky = kx / hay.f, ky / hay.f
    a, l = needle.alpha, needle.lum
    pre = 1
    while max(kx, ky) * pre < 0.5 and min(a.shape) // (pre * 2) >= 4:
        pre *= 2
    if pre > 1:
        w0 = block_mean(a, pre)
        l = block_mean(needle.alpha * needle.lum, pre) / np.maximum(w0, 1e-3)
        a, kx, ky = w0, kx * pre, ky * pre
    aw, lw = warp(a, l, kx, ky, angle)
    if min(aw.shape) < MIN_PX:
        return []
    out = []
    if not needle.flat:
        t = aw - aw.mean()
        ones = np.ones_like(aw)
        out.append(('shape/L', 'L', t, ones))
        if hay.has_alpha:
            out.append(('shape/A', 'A', t, ones))
    sup = (aw >= 0.5).astype(np.float32)
    sw = float(sup.sum())
    if sw >= MIN_SUPPORT:
        mean = float((sup * lw).sum() / sw)
        out.append(('inner/L', 'L', (lw - mean) * sup, sup))
    return out


def iou(a, b):
    ix = max(0, min(a['x'] + a['w'], b['x'] + b['w']) - max(a['x'], b['x']))
    iy = max(0, min(a['y'] + a['h'], b['y'] + b['h']) - max(a['y'], b['y']))
    inter = ix * iy
    return inter / float(a['w'] * a['h'] + b['w'] * b['h'] - inter) if inter else 0.0


def pick(cs, k):
    """The k best candidates whose boxes do not overlap (IoU < 0.25) a better one."""
    out = []
    for c in sorted(cs, key=lambda c: -c['score'] * math.sqrt(c['w'] * c['h'])):   # a small window correlates high by chance: the ranking weighs the window's size in (the score itself is the plain correlation)
        if all(iou(c, o) < 0.25 for o in out):
            out.append(c)
            if len(out) >= k:
                break
    return out


def search(needle, hay, pairs, angles, keep=1):
    """-> up to `keep` best, distinct-place hit dicts of this picture (best first); [] when the picture is flat."""
    cs = []
    if hay.flat:
        return cs
    for kx, ky in pairs:
        for ang in angles:
            for name, plane, t, w in variants(needle, hay, kx, ky, ang):
                m = hay.ncc(plane, t, w)
                if m is None:
                    continue
                i = int(np.argmax(np.abs(m)))
                y, x = divmod(i, m.shape[1])
                sc = float(m[y, x])
                th, tw = t.shape
                cs.append({'score': abs(sc), 'sign': '-' if sc < 0 else '+', 'channel': name, 'kx': kx, 'ky': ky, 'angle': ang,
                           'x': x * hay.f, 'y': y * hay.f, 'w': tw * hay.f, 'h': th * hay.f})
    return pick(cs, keep)


def mirrored(needle):
    """The decoy: the same needle flipped left-right. It has the needle's size, colours and edge statistics, so what it scores in a picture is the CHANCE level of that picture (a line
    pattern or a busy texture correlates with any shape of that size); the needle's own score must beat it (`lift`)."""
    d = Needle.__new__(Needle)
    d.flat, d.alpha, d.lum = needle.flat, np.ascontiguousarray(needle.alpha[:, ::-1]), np.ascontiguousarray(needle.lum[:, ::-1])
    d.h, d.w, d.msim = needle.h, needle.w, needle.msim
    return d


def refine_sets(best, lo=0.0, hi=1e9):
    ks = lambda k: sorted(set(round(min(hi, max(lo, k * 1.12 ** i)), 4) for i in range(-3, 4)))   # noqa: E731  (inside the asked scale range)
    pairs = [(a, b) for a in ks(best['kx']) for b in ks(best['ky'])]
    angs = [(best['angle'] + d) % 360 for d in range(-30, 31, 10)]
    return pairs, ([0.0] if PLANT == 1 else angs)


# ------------------------------------------------------------------------------------------------------------------------------------- dump folder
def side_name(stem):
    m = re.match(r'^(.*)_(game|ours)(?:_(\d+))?$', stem)
    return (m.group(1), m.group(2), int(m.group(3) or 1)) if m else (stem, '?', 1)


def read_lines(dumpdir):
    try:
        with open(os.path.join(dumpdir, 'texdump.txt'), encoding='utf-8', errors='replace') as f:
            return [ln.rstrip('\n') for ln in f]
    except OSError:
        return []


def lines_for(lines, name, side, pic):
    """The picture line of (name, side, picture number) and up to 3 `mat` lines of the name."""
    pre = '[texdump] %s %s: picture %d ' % (side, name, pic)
    pl = [ln[len('[texdump] '):] for ln in lines if ln.startswith(pre)]
    ml = [ln[len('[texdump] '):] for ln in lines if ln.startswith('[texdump] mat %s: ' % name)]
    return pl[:1], ml[:3]


def run(needle_path, dumpdir, lo=25.0, hi=200.0, angles=None, coarse=256, threshold=0.5, top=8, refine=24, info=False):
    """-> (hits, pictures searched, scale pairs, angles) [+ {'cannot_judge': [file names too flat to search], 'msim': the needle's mirror likeness} with info=True]."""
    if not os.path.isdir(dumpdir):
        raise TexFindError('%s: not a folder' % dumpdir)
    needle = Needle(read_png(needle_path))
    if not ladder(lo, hi):
        raise TexFindError('no scale lies in %g..%g %%' % (lo, hi))
    pairs = pairs_of(ladder(lo, hi))
    angles = [0.0] if PLANT == 1 else (angles if angles else parse_angles('step:45'))
    lines = read_lines(dumpdir)
    npath = os.path.abspath(needle_path)
    decoy = mirrored(needle)
    files, uniq = [], {}   # the same picture under two names / sides (ours = game) is searched once
    for fn in sorted(os.listdir(dumpdir)):
        if not fn.lower().endswith('.png') or os.path.abspath(os.path.join(dumpdir, fn)) == npath:
            continue
        try:
            img = read_png(os.path.join(dumpdir, fn))
        except TexFindError:
            continue
        key = (img.shape, zlib.crc32(img.tobytes()))
        u = uniq.get(key)
        if u is None:
            hay = Haystack(img, SCREEN_PX)
            u = uniq[key] = {'img': img, 'bests': search(needle, hay, pairs, angles, SCREEN_KEEP), 'fin': None, 'unjudged': hay.flat and not hay.uniform, 'mirror': None}
        files.append((fn, u))
    unjudged = [fn for fn, u in files if u['unjudged']]
    order = sorted(uniq.values(), key=lambda u: -(u['bests'][0]['score'] if u['bests'] else -1))
    for rank, u in enumerate(order):
        fin = []
        if rank < refine and u['bests']:   # the refine pass: finer scale and turn around each screening candidate, at the finer resolution (the screening is coarse: its best place may be a chance one)
            hay = Haystack(u['img'], coarse)
            for b in u['bests']:
                if b['score'] >= SCREEN_MIN:
                    rp, ra = refine_sets(b, lo / 100.0, hi / 100.0)
                    r = search(needle, hay, rp, ra, 1)
                    if r:
                        d = search(decoy, hay, rp, ra, 1)   # the chance level of this picture at the same sizes and turns
                        r[0]['decoy'] = d[0]['score'] if d else 0.0
                        fin += r
            # the decoy's OWN best place over every size and turn (a MIRRORED copy sits where the needle's refine never searches the decoy: it scores the chance level there only)
            for c in search(decoy, Haystack(u['img'], SCREEN_PX), pairs, angles, SCREEN_KEEP):   # every kept place: pick() ranks a big chance window over a small true one
                if c['score'] >= SCREEN_MIN:
                    rp, ra = refine_sets(c, lo / 100.0, hi / 100.0)
                    dr = search(decoy, hay, rp, ra, 1)
                    if dr and (u['mirror'] is None or dr[0]['score'] > u['mirror']['score']):
                        u['mirror'] = dr[0]
        for b in u['bests']:
            b.setdefault('decoy', None)
        u['fin'] = fin or u['bests'][:1]
    hits = []
    for fn, u in files:
        if not u['fin']:
            continue
        name, side, pic = side_name(fn[:-4])
        pl, ml = lines_for(lines, name, side, pic)
        h, w = u['img'].shape[:2]
        best_here = max(b['score'] for b in u['fin'])
        mb = u['mirror']
        mirror_at = mb if (mb and mb['score'] >= threshold and mb['score'] - best_here >= MIN_LIFT) else None   # the mirrored needle beats every place of the needle in this picture
        for b in pick(u['fin'], PER_PICTURE):
            dec = b.get('decoy')
            lift = b['score'] - dec if dec is not None else None
            found = bool(b['score'] >= threshold and lift is not None and lift >= MIN_LIFT)
            ms = needle.msim.get('shape' if b['channel'].startswith('shape') else 'inner', 0.0)
            judge = bool(not found and b['score'] >= threshold and b['score'] * (1.0 - ms) < MIN_LIFT)   # even a perfect copy could not lift over a decoy this alike
            mirror = bool(not found and mirror_at is not None)
            hits.append(dict(b, file=fn, texture=name, side=side, picture=pic, size=[w, h], decoy=dec, lift=lift, found=found, cannot_judge=judge, mirrored=mirror, mirror_likeness=round(ms, 3),
                             mirror_at=({k: mirror_at[k] for k in ('score', 'x', 'y', 'w', 'h', 'kx', 'ky', 'angle', 'channel')} if mirror else None),
                             scale_x=round(b['kx'] * 100, 1), scale_y=round(b['ky'] * 100, 1),
                             u0=round(b['x'] / w, 4), v0=round(b['y'] / h, 4), u1=round(min(w, b['x'] + b['w']) / w, 4), v1=round(min(h, b['y'] + b['h']) / h, 4),
                             picture_line=pl[0] if pl else None, mat_lines=ml))
    hits.sort(key=lambda r: (0 if r['found'] else 1 if (r['cannot_judge'] or r['mirrored']) else 2, -(r['lift'] if r['lift'] is not None else -1)))   # a FOUND / unjudged hit is never cut by --top
    out = (hits[:top], len(files), pairs, angles)
    return out + ({'cannot_judge': unjudged, 'msim': needle.msim},) if info else out


def verdict(hits, unjudged):
    """The exit code: 0 a hit is FOUND, 3 nothing FOUND but something could not be judged, 1 NOT FOUND with everything judged."""
    if any(r['found'] for r in hits):
        return 0
    return 3 if unjudged or any(r['cannot_judge'] or r['mirrored'] for r in hits) else 1


def render(hits, n, pairs, angles, threshold, unjudged=()):
    out = ['texfind: %d picture(s) searched; %d scale pairs 25..200 %% style, angles %s; FOUND = score >= %.2f and lift >= %.2f' % (
        n, len(pairs), ' '.join('%g' % a for a in angles), threshold, MIN_LIFT)]
    for r in hits:
        tag = 'FOUND' if r['found'] else 'JUDGE?' if r['cannot_judge'] else 'MIRROR' if r['mirrored'] else ''
        out.append('%-6s %.3f%s lift %s  %-22s %-4s %dx%d  box x %d y %d w %d h %d  (u %.3f..%.3f v %.3f..%.3f)  scale x %g%% y %g%%  angle %g  via %s' % (
            tag, r['score'], r['sign'], ('%.3f' % r['lift']) if r['lift'] is not None else 'n/a', r['texture'], r['side'], r['size'][0], r['size'][1], r['x'], r['y'], r['w'], r['h'],
            r['u0'], r['u1'], r['v0'], r['v1'], r['scale_x'], r['scale_y'], r['angle'], r['channel']))
        if r['cannot_judge']:
            out.append('        CANNOT JUDGE: the needle is %.2f alike its own mirror (%s), so its decoy is no chance level here; read the score and the box' % (
                r['mirror_likeness'], r['channel']))
        if r['mirrored']:
            m = r['mirror_at']
            out.append('        MIRROR: the needle flipped left-right scores %.3f at box x %d y %d w %d h %d, scale x %g%% y %g%%, angle %g (via %s): the picture may hold it flipped (the logo raster never '
                       'mirrors: a flip is the texture\'s or our dump\'s)' % (m['score'], m['x'], m['y'], m['w'], m['h'], round(m['kx'] * 100, 1), round(m['ky'] * 100, 1), m['angle'], m['channel']))
        if r['found'] or r is hits[0]:
            if r['picture_line']:
                out.append('        ' + r['picture_line'])
            for m in r['mat_lines']:
                out.append('        ' + m)
    if not hits:
        out.append('no picture to search (every picture is flat, or none fits the needle)')
    elif not any(r['found'] for r in hits):
        best = max(hits, key=lambda r: r['score'])
        out.append('NOT FOUND: no hit scores >= %.2f with a lift >= %.2f over its mirrored decoy (best score %.3f, lift %s, in %s)' % (
            threshold, MIN_LIFT, best['score'], ('%.3f' % best['lift']) if best['lift'] is not None else 'n/a', best['file']))
    if unjudged:
        out.append('CANNOT JUDGE %d picture(s) too flat to search (brightness std < %.2f, no alpha range, not one colour: a logo recoloured to its ground\'s brightness is not seen): %s%s' % (
            len(unjudged), FLAT_PICTURE, ' '.join(unjudged[:12]), ' ... (--json lists all)' if len(unjudged) > 12 else ''))
    return out


def main(argv):
    args = list(argv)
    opts = {'lo': 25.0, 'hi': 200.0, 'angles': None, 'coarse': 256, 'threshold': 0.5, 'top': 8, 'refine': 24}
    js, pos = False, []
    keys = {'--min-scale': 'lo', '--max-scale': 'hi', '--coarse': 'coarse', '--threshold': 'threshold', '--top': 'top', '--refine': 'refine', '--angles': 'angles'}
    try:
        while args:
            a = args.pop(0)
            if a == '--json':
                js = True
            elif a in ('-h', '--help'):
                print(__doc__)
                return 0
            elif a in keys:
                if not args:
                    raise TexFindError('%s wants a value' % a)
                v = args.pop(0)
                k = keys[a]
                opts[k] = parse_angles(v) if k == 'angles' else (int(v) if k in ('coarse', 'top', 'refine') else float(v))
            else:
                pos.append(a)
    except ValueError:
        raise TexFindError('a number was expected (q texfind -h)')
    if len(pos) != 2:
        raise TexFindError('usage: q texfind NEEDLE.png DUMPDIR [--min-scale P] [--max-scale P] [--angles LIST|all|step:N] [--top N] [--threshold T] [--coarse N] [--refine N] [--json]   (q texfind -h)')
    hits, n, pairs, angles, inf = run(pos[0], pos[1], opts['lo'], opts['hi'], opts['angles'], opts['coarse'], opts['threshold'], opts['top'], opts['refine'], info=True)
    if js:
        print(json.dumps({'needle': pos[0], 'dump': pos[1], 'searched': n, 'scale_pairs': len(pairs), 'angles': angles, 'hits': hits, 'cannot_judge': inf['cannot_judge'],
                          'mirror_likeness': inf['msim']}, indent=1))
    else:
        print('\n'.join(render(hits, n, pairs, angles, opts['threshold'], inf['cannot_judge'])))
    return verdict(hits, inf['cannot_judge'])
