r"""S111 LOGOVERIFY: selftest of q logoverify (tools\q\qlogoverify.py) on planted pictures only (no game file, no save): py -I tools\q\qlogoverify_selftest.py   (exit 0 = all pass)

A lop-sided logo (an L bar with a dot: no mirror or quarter-turn twin) is composed into a noisy ground at a record's transform by an independent placement (centre = picture centre
+ position), and judge_box / judge_record / headline are asked about it. The planted twins (the same picture drawn with the angle 90 degrees off, with the scale x / y swapped, mirrored)
must be MISSING; a flat ground (a logo recoloured to the ground's brightness) and a missing picture CANNOT JUDGE; a later record covering the logo's corner must not turn a PASS into a MISSING.
"""
import os
import shutil
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, 'tools', 'save'))

import qlogoverify as V   # noqa: E402
import qtexfind as T      # noqa: E402
import arena_logo_png as P   # noqa: E402

FAILS = []


def check(ok, what):
    print('%s %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        FAILS.append(what)


def make_logo():
    """64 x 64: an L (bar down the left, bar along the bottom) and a dot top right; alpha 255 on the drawing, 0 elsewhere; white."""
    a = np.zeros((64, 64), np.uint8)
    a[4:60, 6:16] = 255
    a[50:60, 6:50] = 255
    a[8:18, 40:50] = 255
    rgba = np.zeros((64, 64, 4), np.uint8)
    rgba[..., :3] = 255
    rgba[..., 3] = a
    return V.Logo(rgba.tobytes(), 64, 64)


def ground(w, h, seed=3, flat=None):
    if flat is not None:
        return np.full((h, w), flat, np.float32)
    r = np.random.RandomState(seed).rand(h // 4 + 1, w // 4 + 1).astype(np.float32)
    big = np.kron(r, np.ones((4, 4), np.float32))[:h, :w]
    return 0.15 + 0.35 * big


def compose(logo, gr, kx, ky, angle, x, y, light=1.0):
    """The logo drawn into the ground the way the raster rule says, placed independently of qlogoverify.top_left."""
    h, w = gr.shape
    aw, lw = T.warp(logo.alpha, logo.lum, kx, ky, angle)
    ch, cw = aw.shape
    ty, tx = int(round(h / 2.0 + y - ch / 2.0)), int(round(w / 2.0 + x - cw / 2.0))
    out = gr.copy()
    for j in range(ch):
        for i in range(cw):
            yy, xx = ty + j, tx + i
            if 0 <= yy < h and 0 <= xx < w and aw[j, i] >= 0.5:
                out[yy, xx] = light
    return out


def planes(lum):
    return {'L': lum, 'A': np.ones_like(lum)}


def rec(category=16, x=0, y=0, angle=0, sx=100, sy=100, slot=0, index=0, design=1, kind=20):
    return {'category': category, 'x': x, 'y': y, 'angle': angle, 'scale_x': sx, 'scale_y': sy, 'slot': slot, 'index': index, 'design': design, 'kind': kind}


def case_transform():
    logo = make_logo()
    gr = ground(256, 256)
    r = rec(x=20, y=-15, angle=30, sx=160, sy=70)
    good = compose(logo, gr, 1.6, 0.7, 30, 20, -15)
    j = V.judge_box(logo, r, planes(good), 256, 256)
    check(j['verdict'] == 'PASS' and j['score'] >= 0.8, 'the record\'s own picture passes (%s %.2f lift %.2f)' % (j['verdict'], j.get('score', 0), j.get('lift', 0)))
    off90 = compose(logo, gr, 1.6, 0.7, 120, 20, -15)
    j = V.judge_box(logo, r, planes(off90), 256, 256)
    check(j['verdict'] == 'MISSING', 'the angle 90 degrees off is MISSING (%s %.2f)' % (j['verdict'], j.get('score', 0)))
    swapped = compose(logo, gr, 0.7, 1.6, 30, 20, -15)
    j = V.judge_box(logo, r, planes(swapped), 256, 256)
    check(j['verdict'] == 'MISSING', 'scale x / y swapped is MISSING (%s %.2f)' % (j['verdict'], j.get('score', 0)))
    moved = compose(logo, gr, 1.6, 0.7, 30, 20 + 60, -15)
    j = V.judge_box(logo, r, planes(moved), 256, 256)
    check(j['verdict'] == 'MISSING', 'the position 60 px off is MISSING (%s %.2f)' % (j['verdict'], j.get('score', 0)))
    mirrored = compose(logo.mirrored(), gr, 1.6, 0.7, 30, 20, -15)
    j = V.judge_box(logo, r, planes(mirrored), 256, 256)
    check(j['verdict'] == 'MISSING', 'a mirrored logo is MISSING (%s %.2f)' % (j['verdict'], j.get('score', 0)))
    near = compose(logo, gr, 1.6, 0.7, 30, 21, -14)
    j = V.judge_box(logo, r, planes(near), 256, 256)
    check(j['verdict'] == 'PASS', 'a 1 px rounding slip still passes (%s %.2f)' % (j['verdict'], j.get('score', 0)))


def case_mat_turn():
    logo = make_logo()
    gr = ground(256, 256)
    r = rec(category=2, angle=0, sx=120, sy=80)
    turned = compose(logo, gr, 1.2, 0.8, 90, 0, 0)
    check(V.judge_box(logo, r, planes(turned), 256, 256)['verdict'] == 'PASS', 'category 2 is turned 90 degrees more than the record says')
    plain = compose(logo, gr, 1.2, 0.8, 0, 0, 0)
    check(V.judge_box(logo, r, planes(plain), 256, 256)['verdict'] == 'MISSING', 'category 2 drawn without the extra 90 is MISSING')


def case_cannot_judge():
    logo = make_logo()
    r = rec(angle=0, sx=100, sy=100)
    flat = ground(256, 256, flat=0.5)
    j = V.judge_box(logo, r, planes(flat), 256, 256)
    check(j['verdict'] == 'CANNOT JUDGE', 'a flat ground (the logo recoloured to it) CANNOT JUDGE (%s)' % j['verdict'])
    j = V.judge_box(logo, rec(x=900, y=0), planes(ground(256, 256)), 256, 256)
    check(j['verdict'] == 'CANNOT JUDGE' and 'inside' in j['why'], 'a box off the picture CANNOT JUDGE (%s)' % j.get('why'))


def case_cover():
    logo = make_logo()
    gr = ground(256, 256)
    first = rec(x=0, y=0, angle=0, sx=100, sy=100, slot=0, index=0)
    later = rec(x=-20, y=-20, angle=0, sx=100, sy=100, slot=1, index=1)
    pic = compose(logo, gr, 1.0, 1.0, 0, 0, 0)
    pic = compose(logo, pic, 1.0, 1.0, 0, -20, -20)
    # the later logo's bar crosses the first one's left bar: without the cover mask the first scores lower than with it
    occl = V.occlusion([(later, logo)], 256, 256)
    check(occl is not None and occl.any(), 'a later record leaves a cover mask')
    a = V.judge_box(logo, first, planes(pic), 256, 256)
    b = V.judge_box(logo, first, planes(pic), 256, 256, occl)
    check(b['verdict'] == 'PASS' and b['score'] >= a.get('score', 0) - 1e-6, 'with the later record\'s cover the earlier one passes (%.2f, uncovered %.2f)' % (b.get('score', 0), a.get('score', 0)))


def case_dump_and_headline():
    d = tempfile.mkdtemp(prefix='logoverify_')
    try:
        logo = make_logo()
        gr = ground(256, 256)
        r = rec(category=0, x=10, y=5, angle=45, sx=110, sy=90)
        good = compose(logo, gr, 1.1, 0.9, 45, 10, 5)
        for side, lum in (('game', good), ('ours', gr)):
            rgba = np.zeros((256, 256, 4), np.uint8)
            rgba[..., :3] = (lum * 255)[..., None].astype(np.uint8)
            rgba[..., 3] = 255
            with open(os.path.join(d, 'rin_ep01_%s.png' % side), 'wb') as f:
                f.write(P.png_bytes(rgba.tobytes(), 256, 256))
        dump = V.Dump(d)
        res = V.judge_record(logo, r, dump, 'rin_ep01')
        check(res['game']['verdict'] == 'PASS' and res['ours']['verdict'] == 'MISSING', 'game PASS / ours MISSING from a dump folder (%s / %s)' % (res['game']['verdict'], res['ours']['verdict']))
        arenas = [{'arena_id': 201, 'custom_slot': 2, 'records': [dict(r, index=0, texture='rin_ep01', source='planted', **res)]}]
        check(len(V.headline(arenas)) == 1, 'a game PASS with ours MISSING is the headline')
        check('HEADLINE' in '\n'.join(V.render(arenas)), 'the render names the headline')
        none = V.judge_record(logo, r, dump, 'no_such_texture')
        check(none['game']['verdict'] == 'CANNOT JUDGE' and 'no game picture' in none['game']['why'], 'a texture absent from the dump CANNOT JUDGE')
    finally:
        shutil.rmtree(d, ignore_errors=True)


def case_plant_angle_sign():
    """The measured turn direction is what the planted picture uses: the opposite sign must fail the 30-degree case (the check can fail)."""
    logo = make_logo()
    gr = ground(256, 256)
    r = rec(angle=30, sx=160, sy=70)
    pic = compose(logo, gr, 1.6, 0.7, 30, 0, 0)
    V.ANGLE_SIGN = -1
    try:
        j = V.judge_box(logo, r, planes(pic), 256, 256)
    finally:
        V.ANGLE_SIGN = 1
    check(j['verdict'] == 'MISSING', 'planted: the opposite turn direction is MISSING (the check can fail)')


def main():
    for fn in (case_transform, case_mat_turn, case_cannot_judge, case_cover, case_dump_and_headline, case_plant_angle_sign):
        fn()
    print('logoverify selftest: %d failed' % len(FAILS))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
