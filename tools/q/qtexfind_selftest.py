"""S111 TEXFIND: selftest of q texfind (tools\\q\\qtexfind.py), synthetic pictures only (no game file): py -I tools\\q\\qtexfind_selftest.py
A glyph needle (asymmetric, with alpha) is pasted into a noise picture scaled x2 (stretched in one axis), turned 90 degrees and recoloured (white fill instead of dark: the contrast flips);
it must be FOUND, at the planted place. Planted twins: the noise picture with NO glyph, and a picture with a DIFFERENT glyph (same size, same colours), must not find it; a needle
that is its own mirror image is refused by the decoy rule (lift 0). qtexfind.PLANT = 1 (no rotation tried) must lose the turned copy.
S111 TEXFIND review: what cannot be judged is said (exit 3): the symmetric needle's high hit is JUDGE?, a near-flat picture is named (a uniform one is not), a mirrored copy is MIRROR;
a flat-brightness picture holding the shape in alpha is FOUND (PLANT = 2, the old flat rule, must lose it)."""
import os
import struct
import sys
import tempfile
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qtexfind as T  # noqa: E402

FAILS = []


def check(ok, name):
    print('%s %s' % ('PASS' if ok else 'FAIL', name))
    if not ok:
        FAILS.append(name)


def png(rgba, ft=0):
    h, w = rgba.shape[:2]

    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)
    raw, prev = b'', np.zeros(w * 4, np.uint8)
    for y in range(h):
        row = rgba[y].reshape(-1)
        raw += bytes([ft]) + (((row.astype(np.int16) - prev) & 255).astype(np.uint8).tobytes() if ft == 2 else row.tobytes())
        prev = row
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b'')


def glyph(variant=0):
    """48 wide x 40 high RGBA: a thick F with a notch and a dot (asymmetric); variant 1 = a different glyph of the same size (a T with a ring); dark fill, red stripe."""
    a = np.zeros((40, 48), np.float32)
    col = np.zeros((40, 48, 3), np.float32)
    if variant == 0:
        a[2:38, 4:14] = 1
        a[2:12, 4:44] = 1
        a[17:27, 4:30] = 1
        a[30:38, 36:44] = 1
        a[17:22, 30:38] = 1
    else:
        a[2:12, 2:46] = 1
        a[12:38, 19:29] = 1
        a[26:36, 34:44] = 1
        a[8:30, 2:8] = 0
    col[...] = (0.1, 0.1, 0.1)
    col[:, 20:23, :] = (0.9, 0.1, 0.1)
    return np.concatenate([(col * 255).astype(np.uint8), (a * 255).astype(np.uint8)[..., None]], axis=2)


def noise(seed):
    rng = np.random.RandomState(seed)
    b = rng.rand(258, 258).astype(np.float32)
    s = sum(b[i:i + 256, j:j + 256] for i in range(3) for j in range(3)) / 9.0
    s = 0.25 + 0.5 * (s - s.min()) / (s.max() - s.min())
    return np.stack([s, s * 0.9, s * 0.8], axis=2)


def paste(bg, g, y, x, sx=2, sy=2, turns=1):
    """g (RGBA uint8) stretched by integer sx / sy, turned `turns` x 90 degrees counter-clockwise, recoloured (white fill, blue stripe), alpha-composited at (y, x)."""
    g = g.copy()
    dark = g[..., :3].max(axis=2) < 100
    g[..., :3] = np.where(dark[..., None], 255, g[..., :3])
    g[..., :3] = np.where((g[..., 0] > 200)[..., None] & (g[..., 1] < 100)[..., None], np.array([30, 30, 255], np.uint8), g[..., :3])
    g = np.repeat(np.repeat(g, sy, axis=0), sx, axis=1)
    g = np.rot90(g, turns)
    h, w = g.shape[:2]
    al = (g[..., 3:4].astype(np.float32) / 255.0)
    out = bg.copy()
    out[y:y + h, x:x + w] = out[y:y + h, x:x + w] * (1 - al) + (g[..., :3].astype(np.float32) / 255.0) * al
    return np.concatenate([(out * 255).astype(np.uint8), np.full(out.shape[:2] + (1,), 255, np.uint8)], axis=2), (x, y, w, h)


def main_out(argv):
    import io
    import contextlib
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = T.main(argv)
    return rc, buf.getvalue()


def main():
    tmp = tempfile.mkdtemp(prefix='qtexfind_')
    d = os.path.join(tmp, 'texdump')
    os.makedirs(d)
    needle = os.path.join(tmp, 'needle.png')
    with open(needle, 'wb') as f:
        f.write(png(glyph(0)))
    bg = noise(1)
    hit_img, box = paste(bg, glyph(0), 70, 110, sx=2, sy=1, turns=1)   # 2 x 1 stretch, a quarter turn
    pics = {'rin_mat00_game.png': png(hit_img), 'rin_mat00_ours.png': png(hit_img, ft=2),   # ours: an Up-filtered file of the same pixels
            'twin_noise_game.png': png(np.concatenate([(bg * 255).astype(np.uint8), np.full((256, 256, 1), 255, np.uint8)], axis=2)),
            'twin_glyph_ours.png': png(paste(noise(1), glyph(1), 70, 110, sx=2, sy=1, turns=1)[0])}
    for k, v in pics.items():
        with open(os.path.join(d, k), 'wb') as f:
            f.write(v)
    with open(os.path.join(d, 'texdump.txt'), 'w') as f:
        f.write('[texdump] game rin_mat00: picture 1 content aa frame 5 format BC3 256x256 mips 1 faces 1 bytes 9 -> rin_mat00_game.png (stage list)\n')
        f.write('[texdump] mat rin_mat00: shader=yProp_PSM part=slot 1017 vs=a ps=b\n')

    hits, n, pairs, angles = T.run(needle, d, refine=8)
    by = {}
    for h in hits:   # the best place of each picture (hits come best first)
        by.setdefault((h['texture'], h['side']), h)
    g, o = by.get(('rin_mat00', 'game')), by.get(('rin_mat00', 'ours'))
    check(n == 4 and g is not None and g['found'], 'copy.found (scaled 2 x 1, turned, recoloured: FOUND in the game picture)')
    check(g is not None and abs(g['x'] - box[0]) <= 12 and abs(g['y'] - box[1]) <= 12, 'copy.place (the box lies on the planted place, +-12 px)')
    check(g is not None and g['angle'] in (260.0, 270.0, 280.0, 90.0, 80.0, 100.0), 'copy.angle (a quarter turn either way found: %s)' % (g and g['angle']))
    check(g is not None and 1.5 <= g['kx'] * g['ky'] <= 2.8 and abs(g['kx'] - g['ky']) > 0.4, 'copy.scale (x and y scaled apart, product near 2: %s)' % str((round(g['kx'], 2), round(g['ky'], 2)) if g else None))
    check(g is not None and g['picture_line'] and 'format BC3' in g['picture_line'] and any('part=slot 1017' in m for m in g['mat_lines']), 'copy.lines (the texdump.txt picture and mat lines are attached)')
    check(o is not None and o['found'] and g is not None and o['x'] == g['x'] and o['y'] == g['y'], 'copy.up_filter (an Up-filtered PNG of the same pixels gives the same hit)')
    for name in ('twin_noise', 'twin_glyph'):
        t = [h for h in hits if h['texture'] == name]
        check(bool(t) is False or not any(h['found'] for h in t), 'twin.%s (a picture without the needle is NOT found)' % name)

    # a needle that is its own mirror image: the decoy scores the same, lift 0, never FOUND
    sym = os.path.join(tmp, 'sym.png')
    gs = glyph(0).copy()
    gs[:, 24:] = gs[:, :24][:, ::-1]
    with open(sym, 'wb') as f:
        f.write(png(gs))
    hs, _, _, _ = T.run(sym, d, refine=8)
    check(not any(h['found'] for h in hs), 'decoy.symmetric (a mirror-symmetric needle has lift 0: not FOUND)')

    # S111 TEXFIND review: what the tool cannot judge is said, never a plain NOT FOUND (exit 3)
    rc, txt = main_out([sym, d])
    hsym = [h for h in hs if h['texture'] == 'rin_mat00' and h['side'] == 'game']
    check(bool(hsym) and hsym[0]['score'] >= 0.5 and hsym[0]['cannot_judge'] and rc == 3 and 'CANNOT JUDGE' in txt and 'is under' not in txt,
          'decoy.symmetric_loud (the symmetric needle scores high in its picture: CANNOT JUDGE by the decoy, exit 3, no "score is under" message)')

    def one_dir(name, pics):
        dd = os.path.join(tmp, name)
        os.makedirs(dd)
        for k, v in pics.items():
            with open(os.path.join(dd, k), 'wb') as f:
                f.write(png(v))
        return dd
    g0 = glyph(0)
    gh, gw = g0.shape[:2]
    # a picture whose brightness is flat but whose ALPHA holds the shape (white everywhere, the logo in alpha): shape/A finds it
    al = np.zeros((256, 256), np.uint8)
    al[60:60 + gh, 90:90 + gw] = g0[..., 3]
    only_a = np.concatenate([np.full((256, 256, 3), 255, np.uint8), al[..., None]], axis=2)
    ha, _, _, _ = T.run(needle, one_dir('alpha_only', {'b_ours.png': only_a}), refine=8)
    check(any(h['found'] and h['texture'] == 'b' for h in ha), 'flat.alpha_only (flat brightness, the shape in alpha: FOUND by shape/A, not skipped as flat)')
    T.PLANT = 2   # its planted twin: the old rule (flat by brightness alone) skips the picture
    hp2, _, _, _ = T.run(needle, os.path.join(tmp, 'alpha_only'), refine=8)
    T.PLANT = 0
    check(not any(h['found'] for h in hp2), 'plant.flat_by_brightness (the old flat rule loses the alpha-held shape)')
    # a logo recoloured to within 0.02 of its ground's brightness, no alpha: too flat to search -> CANNOT JUDGE (named), exit 3; a uniform picture is judged (nothing in it)
    faint = np.full((256, 256, 4), 255, np.uint8)
    faint[..., :3] = 128
    faint[60:60 + gh, 90:90 + gw, :3] = np.where(g0[..., 3:4] > 0, 133, 128).astype(np.uint8)
    uni = np.full((64, 64, 4), 255, np.uint8)
    fd = one_dir('faint', {'apron_game.png': faint, 'plain_game.png': uni})
    hf, _, _, _, info = T.run(needle, fd, refine=8, info=True)
    rc, txt = main_out([needle, fd])
    check(not any(h['found'] for h in hf) and info['cannot_judge'] == ['apron_game.png'] and rc == 3 and 'CANNOT JUDGE' in txt and 'apron_game.png' in txt,
          'flat.cannot_judge (a near-flat picture is named as not judged, the uniform one is not; exit 3)')
    # the needle drawn MIRRORED (the raster sub_822B6378 never mirrors: a flip would be the texture's or ours): flagged MIRROR, not a plain NOT FOUND
    mir, _ = paste(noise(3), g0[:, ::-1].copy(), 70, 110, sx=1, sy=1, turns=0)
    hm, _, _, _ = T.run(needle, one_dir('mirror', {'flip_ours.png': mir}), refine=8)
    rc, txt = main_out([needle, os.path.join(tmp, 'mirror')])
    check(any(h['mirrored'] and not h['found'] for h in hm) and rc == 3 and 'MIRROR' in txt, 'mirror.flagged (a mirrored copy is flagged MIRROR, exit 3)')

    # the planted twin of the search: no turns tried -> the quarter-turned copy is lost
    T.PLANT = 1
    hp, _, _, _ = T.run(needle, d, refine=8)
    T.PLANT = 0
    check(not any(h['found'] and h['texture'] == 'rin_mat00' for h in hp), 'plant.no_rotation (angle 0 only: the turned copy is NOT found)')

    # --json and the exit code through main
    import io
    import contextlib
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = T.main([needle, d, '--json'])
    check(rc == 0 and '"found": true' in buf.getvalue(), 'main.json_exit (exit 0 when something is FOUND, a json hit list)')
    print('qtexfind_selftest: %d failed' % len(FAILS) if FAILS else 'ALL PASS')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
