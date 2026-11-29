r"""q logoverify (S111 LOGOVERIFY): is every placed logo record of a created arena drawn at the record's own place in the dumped texture of its category? Offline, numpy only, read-only.

    py tools/q/q.py logoverify SAVEPATH DUMPDIR [--arena SLOT] [--json]

SAVEPATH  a save folder / profile as `q save PATH --records` reads (tools/save/arena_logos.py).
DUMPDIR   a TEXDUMP folder (--wwe2k14_tex_dump=* run: captures\NNN_pPID\texdump\NAME_game.png / NAME_ours.png).
--arena   one created arena (custom slot 1..50 or arena id 200..249); default every arena in the save.

For each USED record (category < 28, design != 0xFFFF, kind != 0xFF): the target is the dumped picture of the record's category (CATEGORY_TEXTURE: the table "The custom-logo categories" of
docs\formats\create_an_arena.md; a logo-layer category 8, 9, 11, 16..22 composes into its B picture, every other into its A picture). The logo picture is the arena's own player-logo store
design (kind 26: decoded in process from the work blob, the same bytes `q save --logo-png` writes) or the stock catalogue picture (kind != 26: car<kind>.pac PACH design // 30, entry design,
the same entry `q texpng car20 3/112` reads, from the player's own game_data: never copied or committed). The raster is sub_822B6378's rule (docs\systems\arena_look.md "Created-arena logos"):
the logo's width is scaled by record scale x percent, its height by scale y percent, the result turned by the record's angle degrees (+90 more for category 2, the mat), its centre put at
the target's centre plus the record's position (x, y). That one box is SCORED directly (no search), with qtexfind's channels (shape/L, shape/A, inner/L: a zero-normalised correlation
over the logo's support; the best of the three, as an absolute value), at the expected place and at the places within +-JITTER pixels (the game rounds the centre and the turned size; the
decoys get the same jitter). The chance level of the picture there (`decoy`) is the best score of the mirrored logo (skipped when the logo is its own mirror) and of the logo shifted by half
its box; `lift` = score - decoy.
    PASS          score >= 0.5 and lift >= 0.15 (qtexfind's FOUND rule)
    MISSING       the window is judgeable and the logo is not there
    CANNOT JUDGE  the picture is not in the dump, the box is under an eighth inside the picture, the logo is transparent / invisible (scale 0), or the ground under the box is flat in
                  brightness and alpha (a logo recoloured to the ground's brightness cannot be told by brightness)
The game copy (`NAME_game*.png`) and ours (`NAME_ours*.png`) are judged separately (a name with several pictures: the best). A record PASS on game and MISSING on ours is the HEADLINE
finding (exit code 1; 0 when none; 2 on an error). A logo drawn over by a later record of the same target scores low where they overlap: read the record next to its neighbours.
"""
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, 'tools', 'save'))

import qtexfind as T   # noqa: E402

THRESHOLD = 0.5      # qtexfind's FOUND rule: the score ...
MIN_LIFT = T.MIN_LIFT   # ... and the lift above the chance level
JITTER = 2           # pixels either way around the expected top-left
MIN_INSIDE = 0.12    # a box (its bounding rectangle) less than this share inside the picture is not judged
ANGLE_SIGN = 1       # measured on run 7395 (see docs\systems\arena_look.md): the record angle turns the logo this way in warp()'s clockwise convention
MAT_CATEGORY, MAT_TURN = 2, 90.0   # sub_822B6378 adds 90 degrees when the record's category is 2 (CAATRUSSLOGO4)

# category -> the dumped texture whose picture the category's logos are composed into (lower case, as TEXDUMP names them)
CATEGORY_TEXTURE = ['rin_ep01', 'rin_ep02', 'rin_mat00', 'ar_rop01', 'rin_tb03', 'rin_tb02', 'rin_tb01', 'rin_tb04',
                    'design_01', 'design_02', 'ar_dm', 'design', 'rin_fen01', 'ji_top', 'ji_bl', 'banner01',
                    'caa_m_toronb', 'caa_wallb_l', 'caa_wallb_r', 'caa_headderb', 'design_03', 'design_05', 'design_04',
                    'caa_glow00', 'caa_glow01', 'caa_glow02', 'caa_b_g_010', 'caa_b_g_011']


class VerifyError(Exception):
    pass


# ------------------------------------------------------------------------------------------------------------------------------------- the box score
class Logo:
    """The logo picture as feature planes (uncropped: the record's position is of its centre)."""

    def __init__(self, rgba, w, h):
        arr = np.frombuffer(bytes(rgba), np.uint8).reshape(h, w, 4)
        self.alpha, self.lum = T.features(arr)
        self.h, self.w = h, w
        self.visible = float(self.alpha.max()) >= 0.02
        self.flat = float(self.alpha.max() - self.alpha.min()) < 0.02   # no alpha range: the brightness is the picture

    def mirrored(self):
        m = Logo.__new__(Logo)
        m.alpha, m.lum = np.ascontiguousarray(self.alpha[:, ::-1]), np.ascontiguousarray(self.lum[:, ::-1])
        m.h, m.w, m.visible, m.flat = self.h, self.w, self.visible, self.flat
        return m

    def self_mirror(self):
        """The correlation of the logo's alpha with its own mirror (1 = the logo is symmetric: its mirror is no decoy)."""
        a, b = self.alpha - self.alpha.mean(), self.alpha[:, ::-1] - self.alpha.mean()
        d = math.sqrt(float((a * a).sum() * (b * b).sum()))
        return float((a * b).sum()) / d if d > 1e-9 else 1.0


class Template:
    """The warped logo at one record's transform: the channel templates (plane, t, w) cropped to the visible part, and the offset of that crop from the logo's centre."""

    def __init__(self, logo, kx, ky, angle):
        aw, lw = T.warp(logo.alpha, logo.lum, kx, ky, angle)
        self.canvas = aw.shape   # (h, w): the centre of the turned logo is at (w / 2, h / 2)
        ys, xs = np.nonzero(aw > 0.02)
        self.ok = ys.size >= T.MIN_SUPPORT
        if not self.ok:
            return
        y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        self.off = (y0, x0)
        a, l = aw[y0:y1, x0:x1], lw[y0:y1, x0:x1]
        self.shape = a.shape
        self.opaque = a >= 0.9   # the texels the game copies over (alpha 255): a later record's opaque texels cover an earlier record's
        self.ch = []
        if not logo.flat:
            ones = np.ones_like(a)
            self.ch.append(('shape/L', 'L', a, ones))
            self.ch.append(('shape/A', 'A', a, ones))
        sup = (a >= 0.5).astype(np.float32)
        if float(sup.sum()) >= T.MIN_SUPPORT:
            self.ch.append(('inner/L', 'L', l, sup))


def _window(plane, y0, x0, th, tw):
    """The picture rows / columns under a box at (x0, y0), clipped: -> (view, (ty0, ty1, tx0, tx1) the template's clipped part) or None when the box is outside."""
    h, w = plane.shape
    ty0, tx0 = max(0, -y0), max(0, -x0)
    ty1, tx1 = min(th, h - y0), min(tw, w - x0)
    if ty1 <= ty0 or tx1 <= tx0:
        return None
    return plane[y0 + ty0:y0 + ty1, x0 + tx0:x0 + tx1], (ty0, ty1, tx0, tx1)


def ncc_at(plane, t, wgt, y0, x0, occl=None):
    """Zero-normalised correlation of template t (weights wgt) with the picture at top-left (x0, y0), over the part of the template inside the picture and not covered by a later
    record (occl: bool picture, True = covered): -> (score, inside share) or (None, share) when the window is flat / has no support."""
    th, tw = t.shape
    win = _window(plane, y0, x0, th, tw)
    if win is None:
        return None, 0.0
    view, (ty0, ty1, tx0, tx1) = win
    w = wgt[ty0:ty1, tx0:tx1]
    if occl is not None:
        w = w * (~occl[y0 + ty0:y0 + ty1, x0 + tx0:x0 + tx1]).astype(np.float32)
    t = t[ty0:ty1, tx0:tx1]
    total = float(wgt.sum())
    sw = float(w.sum())
    inside = sw / total if total else 0.0
    if sw < T.MIN_SUPPORT:
        return None, inside
    t = t - float((w * t).sum()) / sw
    t2 = float((w * t * t).sum())
    s1, s2 = float((view * w).sum()), float((view * view * w).sum())
    var = s2 - s1 * s1 / sw
    if t2 < 1e-6 or var <= T.MIN_STD * T.MIN_STD * sw:
        return None, inside
    return float((w * t * view).sum()) / math.sqrt(var * t2), inside


def best_in_box(planes, tpl, y0, x0, jitter=JITTER, occl=None):
    """The best |score| over the channels and the +-jitter places: -> dict(score, sign, channel, dx, dy, inside) or None when no channel could judge."""
    best = None
    inside = 0.0
    for name, plane, t, w in tpl.ch:
        pl = planes.get(plane)
        if pl is None:
            continue
        for dy in range(-jitter, jitter + 1):
            for dx in range(-jitter, jitter + 1):
                s, ins = ncc_at(pl, t, w, y0 + dy, x0 + dx, occl)
                inside = max(inside, ins)
                if s is not None and (best is None or abs(s) > best['score']):
                    best = {'score': abs(s), 'sign': '-' if s < 0 else '+', 'channel': name, 'dx': dx, 'dy': dy}
    if best:
        best['inside'] = inside
    return best


def planes_of(rgba):
    a, l = T.features(rgba)
    return {'L': l, 'A': a}


def top_left(tpl, width, height, x, y):
    """The picture position of the template's top-left for a record at (x, y) from the target's centre."""
    ch, cw = tpl.canvas
    return int(round(height / 2.0 + y - ch / 2.0)) + int(tpl.off[0]), int(round(width / 2.0 + x - cw / 2.0)) + int(tpl.off[1])


def record_template(logo, rec, mirrored=False):
    ang = ANGLE_SIGN * rec['angle'] + (MAT_TURN if rec['category'] == MAT_CATEGORY else 0.0)
    return Template(logo.mirrored() if mirrored else logo, rec['scale_x'] / 100.0, rec['scale_y'] / 100.0, ang)


def occlusion(later, width, height):
    """The picture's texels a LATER record of the same target covers with opaque texels (the compositor copies alpha-255 texels): -> bool (height, width) or None when nothing is."""
    occ = None
    for r2, l2 in later:
        t2 = record_template(l2, r2)
        if not t2.ok:
            continue
        y0, x0 = top_left(t2, width, height, r2['x'], r2['y'])
        win = _window(np.zeros((height, width), np.uint8), y0, x0, *t2.shape)
        if win is None:
            continue
        if occ is None:
            occ = np.zeros((height, width), bool)
        _, (ty0, ty1, tx0, tx1) = win
        occ[y0 + ty0:y0 + ty1, x0 + tx0:x0 + tx1] |= t2.opaque[ty0:ty1, tx0:tx1]
    return occ


def judge_box(logo, rec, planes, width, height, occl=None):
    """One record against one picture's planes -> dict(verdict, score, decoy, lift, ...)."""
    tpl = record_template(logo, rec)
    if not tpl.ok:
        return {'verdict': 'CANNOT JUDGE', 'why': 'the logo is invisible at this transform'}
    y0, x0 = top_left(tpl, width, height, rec['x'], rec['y'])
    th, tw = tpl.shape
    box = [x0, y0, tw, th]
    ins = max(0, min(x0 + tw, width) - max(x0, 0)) * max(0, min(y0 + th, height) - max(y0, 0)) / float(tw * th)
    if ins < MIN_INSIDE:
        return {'verdict': 'CANNOT JUDGE', 'why': 'the box is %d%% inside the picture' % int(100 * ins), 'box': box}
    hit = best_in_box(planes, tpl, y0, x0, occl=occl)
    if hit is None:
        win = _window(planes['L'], y0, x0, th, tw)
        sd = float(win[0].std()) if win else 0.0
        return {'verdict': 'CANNOT JUDGE', 'why': 'the ground under the box is flat (brightness std %.3f under %.2f, and no alpha pattern)' % (sd, T.MIN_STD), 'box': box}
    decoys = []
    if logo.self_mirror() < 0.9:
        mt = record_template(logo, rec, True)
        if mt.ok:
            decoys.append(best_in_box(planes, mt, *top_left(mt, width, height, rec['x'], rec['y']), occl=occl))
    for sx, sy in ((1, 1), (-1, -1)):   # the logo moved by half its box: the picture's own chance level for this logo's shape
        decoys.append(best_in_box(planes, tpl, y0 + sy * (th // 2), x0 + sx * (tw // 2), occl=occl))
    dec = max([d['score'] for d in decoys if d] + [0.0])
    lift = hit['score'] - dec
    ok = hit['score'] >= THRESHOLD and lift >= MIN_LIFT
    return {'verdict': 'PASS' if ok else 'MISSING', 'score': round(hit['score'], 3), 'sign': hit['sign'], 'decoy': round(dec, 3), 'lift': round(lift, 3), 'channel': hit['channel'],
            'box': box, 'jitter': [hit['dx'], hit['dy']], 'inside': round(ins, 2), 'covered': round(hit['inside'], 2) if occl is not None else None}


# ------------------------------------------------------------------------------------------------------------------------------------- the dump
def dump_pictures(dumpdir):
    """-> {(texture, side): [(file, rgba array)]} of every PNG of the folder (read when asked)."""
    out = {}
    for fn in sorted(os.listdir(dumpdir)):
        if fn.lower().endswith('.png'):
            name, side, _ = T.side_name(fn[:-4])
            out.setdefault((name.lower(), side), []).append(fn)
    return out


class Dump:
    def __init__(self, dumpdir):
        if not os.path.isdir(dumpdir):
            raise VerifyError('%s: not a folder' % dumpdir)
        self.dir = dumpdir
        self.files = dump_pictures(dumpdir)
        self.cache = {}

    def pictures(self, name, side):
        out = []
        for fn in self.files.get((name, side), []):
            if fn not in self.cache:
                try:
                    img = T.read_png(os.path.join(self.dir, fn))
                    self.cache[fn] = (img.shape[1], img.shape[0], planes_of(img))
                except T.TexFindError:
                    self.cache[fn] = None
            if self.cache[fn]:
                out.append((fn,) + self.cache[fn])
        return out


def judge_record(logo, rec, dump, name, later=()):
    """-> {'game': result, 'ours': result}: the best picture of the name on each side. later = [(record, Logo)] drawn after this one on the same target."""
    res = {}
    for side in ('game', 'ours'):
        pics = dump.pictures(name, side)
        if not pics:
            res[side] = {'verdict': 'CANNOT JUDGE', 'why': 'no %s picture of %s in the dump' % (side, name)}
            continue
        best = None
        for fn, w, h, planes in pics:
            r = dict(judge_box(logo, rec, planes, w, h, occlusion(later, w, h)), picture=fn, size=[w, h])
            rank = {'PASS': 3, 'MISSING': 2, 'CANNOT JUDGE': 1}[r['verdict']]
            if best is None or (rank, r.get('score', 0)) > (best[0], best[1].get('score', 0)):
                best = (rank, r)
        res[side] = best[1]
    return res


# ------------------------------------------------------------------------------------------------------------------------------------- the logo pictures
class LogoSource:
    def __init__(self, work):
        self.work = work
        self.cache = {}

    def get(self, rec):
        """-> (Logo, text) or (None, why)."""
        key = (rec['kind'], rec['design'])
        if key not in self.cache:
            self.cache[key] = self._load(rec)
        return self.cache[key]

    def _load(self, rec):
        if rec['kind'] == 26:
            import arena_logo_png as P
            if rec['design'] >= P.DESIGNS:
                return None, 'player logo design %d is out of the store (0..7)' % rec['design']
            r = P.decode_design(self.work, rec['design'])
            if r is None:
                return None, 'player logo store design %d is empty' % rec['design']
            return Logo(*r), 'player logo design %d' % rec['design']
        try:
            import qtexpng
            path = qtexpng.find_pac('car%02d' % rec['kind'])
            dec = qtexpng.entry_bytes(path, '%d/%d' % (rec['design'] // 30, rec['design']))
            rgba, w, h, text = qtexpng.decode_entry(dec)
        except Exception as e:   # noqa: BLE001  (a missing game file / entry: the record cannot be judged, the rest still run)
            return None, 'stock car%02d %d/%d unreadable: %s' % (rec['kind'], rec['design'] // 30, rec['design'], e)
        return Logo(rgba, w, h), 'stock car%02d %d/%d (%s)' % (rec['kind'], rec['design'] // 30, rec['design'], text)


def verify(path, dumpdir, arena=None):
    """-> list of arenas: {'arena_id', 'records': [{index, category, texture, kind, design, source, game, ours}]}."""
    import arena_logos as L
    import arena_save as A
    dump = Dump(dumpdir)
    want = A.slot_filter(arena) if arena is not None else None
    out = []
    for folder, p in sorted(A.find_profiles(path).items()):
        for nn in sorted(p['cars']):
            if want is not None and nn != want:
                continue
            w, _ = A.inflate_file(p['cars'][nn])
            d = L.decode_records(w)
            src = LogoSource(w)
            rows = []
            used = [r for r in d['records'] if r['used']]
            for r in used:
                name = CATEGORY_TEXTURE[r['category']]
                logo, text = src.get(r)
                row = {'index': r['index'], 'category': r['category'], 'texture': name, 'kind': r['kind'], 'design': r['design'], 'x': r['x'], 'y': r['y'], 'angle': r['angle'],
                       'scale_x': r['scale_x'], 'scale_y': r['scale_y'], 'source': text}
                if logo is None or not logo.visible:
                    why = text if logo is None else '%s is fully transparent' % text
                    row['game'] = row['ours'] = {'verdict': 'CANNOT JUDGE', 'why': why}
                elif r['scale_x'] <= 0 or r['scale_y'] <= 0:
                    row['game'] = row['ours'] = {'verdict': 'CANNOT JUDGE', 'why': 'scale %dx%d draws nothing' % (r['scale_x'], r['scale_y'])}
                else:
                    # the driver sub_822B7AD8 walks a category's slots in order: a higher slot is composed later and covers (opaque texels) what the lower ones drew
                    later = [(r2, src.get(r2)[0]) for r2 in used if r2['category'] == r['category'] and (r2['slot'], r2['index']) > (r['slot'], r['index'])]
                    later = [(r2, l2) for r2, l2 in later if l2 is not None and l2.visible and r2['scale_x'] > 0 and r2['scale_y'] > 0]
                    row.update(judge_record(logo, r, dump, name, later))
                rows.append(row)
            out.append({'arena_id': 200 + nn, 'custom_slot': nn + 1, 'records': rows})
    return out


def headline(arenas):
    return [(a['arena_id'], r) for a in arenas for r in a['records'] if r['game']['verdict'] == 'PASS' and r['ours']['verdict'] == 'MISSING']


def cell(r):
    if r['verdict'] == 'CANNOT JUDGE':
        return 'CANNOT JUDGE (%s)' % r['why']
    part = ('  [only %d%% of the box is inside the picture]' % int(100 * r['inside'])) if r['inside'] < 0.5 else ''
    return '%s %.2f%s lift %.2f %s box x %d y %d %dx%d%s' % (r['verdict'], r['score'], r['sign'], r['lift'], r['channel'], r['box'][0], r['box'][1], r['box'][2], r['box'][3], part)


def render(arenas):
    out = []
    for a in arenas:
        out.append('arena id %d (custom slot %d): %d logo record(s); PASS = score >= %.2f and lift >= %.2f' % (a['arena_id'], a['custom_slot'], len(a['records']), THRESHOLD, MIN_LIFT))
        for r in a['records']:
            out.append('  rec %2d cat %2d %-13s kind %d design %d  pos (%d,%d) angle %d scale %dx%d  %s' % (r['index'], r['category'], r['texture'], r['kind'], r['design'], r['x'], r['y'],
                                                                                                           r['angle'], r['scale_x'], r['scale_y'], r['source']))
            out.append('      game: ' + cell(r['game']))
            out.append('      ours: ' + cell(r['ours']))
        tally = {}
        for r in a['records']:
            for side in ('game', 'ours'):
                tally.setdefault(side, {}).setdefault(r[side]['verdict'], 0)
                tally[side][r[side]['verdict']] += 1
        for side in ('game', 'ours'):
            out.append('  %s: %s' % (side, ', '.join('%d %s' % (n, v) for v, n in sorted(tally.get(side, {}).items()))))
    hl = headline(arenas)
    if hl:
        out.append('HEADLINE: %d record(s) PASS in the game copy and MISSING in ours: %s' % (len(hl), ' '.join('arena %d rec %d (%s)' % (i, r['index'], r['texture']) for i, r in hl)))
    else:
        out.append('no record is PASS in the game copy and MISSING in ours')
    return out


def main(argv):
    args = list(argv)
    js, arena, pos = False, None, []
    while args:
        a = args.pop(0)
        if a == '--json':
            js = True
        elif a in ('-h', '--help'):
            print(__doc__)
            return 0
        elif a == '--arena':
            if not args:
                raise VerifyError('--arena wants a slot (1..50) or an arena id (200..249)')
            arena = args.pop(0)
        else:
            pos.append(a)
    if len(pos) != 2:
        raise VerifyError('usage: q logoverify SAVEPATH DUMPDIR [--arena SLOT] [--json]   (q logoverify -h)')
    try:
        arenas = verify(pos[0], pos[1], arena)
    except (T.TexFindError, ValueError) as e:
        raise VerifyError(str(e))
    except Exception as e:   # noqa: BLE001
        if e.__class__.__name__ == 'SaveError':
            raise VerifyError(str(e))
        raise
    if not arenas:
        raise VerifyError('no created arena work blob found in %s' % pos[0])
    if js:
        print(json.dumps({'save': pos[0], 'dump': pos[1], 'arenas': arenas, 'headline': [{'arena_id': i, 'record': r['index']} for i, r in headline(arenas)]}, indent=1))
    else:
        print('\n'.join(render(arenas)))
    return 1 if headline(arenas) else 0
