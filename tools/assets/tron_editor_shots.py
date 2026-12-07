r"""S115 TECAM: the TRON EDITOR's fixed camera on every arena (src\assets\view\tron_editor.h Frame), for the owner's eyes and a mechanical check.
ONE hidden viewer launch (wwe2k14_assets.exe --hidden --tron-editor: never on screen, no focus) with a TEST save mirror (default
out\bench\userdata_frozen, read only; never the player's real save), per arena one `tron_editor` command (it answers the stage, the titantron,
the camera and the frame) and one shot; then ONE contact sheet, every panel labelled with the arena id (the bottom bar's share is shaded:
the editor's UV bar covers it), and the check per arena:
  - the eye is above the floor (the arena origin's y) and on the ring-side floor (within RING_FLOOR of the ring: the deleted rule's eye
    stood up to 26 000 out, behind the stands);
  - the titantron's box and the box of the Part that sets the zoom (the outermost) are inside the picture above the bar.
The planted twin: the deleted rule (S115 TEVIEW's orbit camera: yaw from the stage centre to the ring, pitch 6, fov 40, the distance that fits the
stage box's corners, the target moved down for the bar), computed here from the same stage box, must FAIL the check on at least one arena.
S115 TECAM2 --looks: per arena the stage look (shot, sheet, check as above), then the match look (tron -1) and the match look with the
camera measured from the shown look's own keys ({"full_keys":false}: the planted twin, TECAM's rule); the camera (eye, target, fov) must
be the SAME in the stage and match looks on every arena, and the twin must differ on at least one (bg28 when it is in the list).
0 game runs.
  py -I tools\assets\tron_editor_shots.py [--save DIR] [--arenas 4,5,200] [--created N] [--out DIR] [--bar PX] [--phone] [--looks]
Exit 0 = every arena with a stage passed and the old rule failed at least one (--looks: and the looks check above held)."""
import argparse
import json
import math
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import viewer_link  # noqa: E402

MAIN = r'C:\Users\Jarrod\wwe2k14-recomp'   # the main checkout: the bench mirrors and game_data live there (a landing worktree has neither)
W, H = 1280, 720


def first_dir(*cands):
    for c in cands:
        if c and os.path.isdir(c):
            return c
    return None


class EditorViewer(viewer_link.Viewer):
    """viewer_link.Viewer started in the TRON EDITOR mode with --user-data (the save whose created arenas join the arena list)."""

    def __init__(self, user_data, **kw):
        super().__init__(**kw)
        self.user_data = user_data

    def start(self, hidden=True):
        self.stop()
        self.proc = subprocess.Popen([self.exe, '--game', self.game, '--pipe', self.name, '--size', '%dx%d' % (W, H), '--parent', str(os.getpid()),
                                      '--user-data', self.user_data, '--tron-editor', '--hidden'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        path = r'\\.\pipe\%s' % self.name
        for _ in range(300):  # 30 s for the pipe to appear
            if self.proc.poll() is not None:
                raise RuntimeError('viewer exited at start (%s)' % self.proc.returncode)
            try:
                self.pipe = open(path, 'r+b', buffering=0)
                return
            except OSError:
                time.sleep(0.1)
        self._kill()
        raise RuntimeError('viewer pipe never appeared')


# ---- vectors (camera.h's frame: Y up, row vectors, left-handed)
def sub(a, b):
    return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def norm(a):
    n = math.sqrt(dot(a, a))
    return [x / n for x in a] if n > 1e-20 else [0.0, 0.0, 0.0]


def orbit_eye(cam):
    """camera.h Eye for an orbit camera: target + (cos p sin yaw, sin p, cos p cos yaw) x dist."""
    p, y = math.radians(cam['pitch']), math.radians(cam['yaw'])
    t = cam['target']
    return [t[0] + math.cos(p) * math.sin(y) * cam['dist'], t[1] + math.sin(p) * cam['dist'], t[2] + math.cos(p) * math.cos(y) * cam['dist']]


def inside(eye, target, fov, box_mn, box_mx, b):
    """Every corner of the box in front of the eye and inside ndc x in [-1, 1], y in [-1 + 2b, 1] (camera.h LookAt + Perspective)."""
    f = norm(sub(target, eye))
    r = norm(cross([0.0, 1.0, 0.0], f))
    u = cross(f, r)
    tv = math.tan(math.radians(fov) * 0.5)
    worst = None
    for k in range(8):
        q = [box_mx[0] if k & 1 else box_mn[0], box_mx[1] if k & 2 else box_mn[1], box_mx[2] if k & 4 else box_mn[2]]
        d = sub(q, eye)
        z = dot(d, f)
        if z <= 0:
            return False, 'corner %d behind the eye' % k
        x, y = dot(d, r) / z / (tv * W / H), dot(d, u) / z / tv
        if abs(x) > 1 + 1e-3 or y > 1 + 1e-3 or y < -1 + 2 * b - 1e-3:
            worst = 'corner %d at ndc (%.2f, %.2f)' % (k, x, y)
            return False, worst
    return True, ''


def old_rule(mn, mx, bar_px):
    """The deleted S115 TEVIEW Frame (kPitch 6, kFov 40, kMargin 1.08), from the stage box: returns (eye, target, fov)."""
    b = min(max(bar_px / H, 0.0), 0.6)
    ctr = [(mn[i] + mx[i]) * 0.5 for i in range(3)]
    dx, dz = -ctr[0], -ctr[2]
    if math.sqrt(dx * dx + dz * dz) < 1:
        dx, dz = 0.0, 1.0
    pitch, fov, margin = 6.0, 40.0, 1.08
    yaw = math.degrees(math.atan2(dx, dz))
    p, y = math.radians(pitch), math.radians(yaw)
    o = [math.cos(p) * math.sin(y), math.sin(p), math.cos(p) * math.cos(y)]
    z = [-o[0], -o[1], -o[2]]
    rt = norm(cross([0.0, 1.0, 0.0], z))
    up = cross(z, rt)
    tanv = math.tan(math.radians(fov) * 0.5)
    tanh = tanv * W / H
    dist = 100.0
    for k in range(8):
        q = [(mx[0] if k & 1 else mn[0]) - ctr[0], (mx[1] if k & 2 else mn[1]) - ctr[1], (mx[2] if k & 4 else mn[2]) - ctr[2]]
        xr, yu, zf = dot(q, rt), dot(q, up), dot(q, z)
        dist = max(dist, margin * abs(xr) / tanh - zf, margin * abs(yu) / ((1 - b) * tanv) - zf)
    sh = b * dist * tanv
    target = [ctr[i] - up[i] * sh for i in range(3)]
    eye = [target[i] + o[i] * dist for i in range(3)]
    return eye, target, fov


RING_FLOOR = 2000.0  # [L] the ring-side floor's reach from the ring centre (the apron 321, the barriers / desk to ~700, the first rows beyond)


def check(eye, target, fov, floor, boxes, b):
    """(ok, why): the eye above the floor and on the ring-side floor (not out in the stands), every (name, mn, mx) box inside the
    picture above the bar."""
    if not eye[1] > floor:
        return False, 'eye y %.0f not above the floor %.0f' % (eye[1], floor)
    out = math.hypot(eye[0], eye[2])
    if out > RING_FLOOR:
        return False, 'eye %.0f from the ring: out in the stands' % out
    for name, mn, mx in boxes:
        ok, why = inside(eye, target, fov, mn, mx, b)
        if not ok:
            return False, '%s: %s' % (name, why)
    return True, ''


def same_camera(c1, c2):
    """(same, why): two replies' cameras: eye and target within 0.5, fov within 0.01 degrees (one Measure on one model gives equal floats)."""
    e1, e2 = orbit_eye(c1), orbit_eye(c2)
    de = math.sqrt(dot(sub(e1, e2), sub(e1, e2)))
    dt = math.sqrt(dot(sub(c1['target'], c2['target']), sub(c1['target'], c2['target'])))
    df = abs(c1['fov'] - c2['fov'])
    if de > 0.5 or dt > 0.5 or df > 0.01:
        return False, 'eye moves %.0f, target %.0f, fov %.1f -> %.1f' % (de, dt, c1['fov'], c2['fov'])
    return True, ''


def sheet(panels, path, bar_px):
    from PIL import Image, ImageDraw
    pw, ph, cols = 480, int(480 * H / W), 6
    rows = (len(panels) + cols - 1) // cols
    m = Image.new('RGB', (pw * cols, ph * rows), (24, 24, 24))
    for i, (img, lines, good) in enumerate(panels):
        x0, y0 = (i % cols) * pw, (i // cols) * ph
        if img and os.path.isfile(img):
            im = Image.open(img).convert('RGB').resize((pw, ph))  # (a phone picture is squeezed to the panel)
        else:
            im = Image.new('RGB', (pw, ph), (40, 40, 40))
        ov = Image.new('RGBA', (pw, ph), (0, 0, 0, 0))
        d = ImageDraw.Draw(ov)
        by = ph - int(round(bar_px / H * ph))
        d.rectangle([0, by, pw, ph], fill=(0, 0, 0, 150))           # the UV bar's place (the editor draws its bar there)
        d.rectangle([0, 0, pw, 16 * len(lines) + 6], fill=(0, 0, 0, 170))
        im = Image.alpha_composite(im.convert('RGBA'), ov)
        d = ImageDraw.Draw(im)
        for k, t in enumerate(lines):
            d.text((5, 3 + 16 * k), t, fill=(255, 255, 255) if k else ((120, 255, 120) if good else (255, 110, 90)))
        d.rectangle([0, 0, pw - 1, ph - 1], outline=(70, 70, 70))
        m.paste(im.convert('RGB'), (x0, y0))
    m.save(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--save', default=None)
    ap.add_argument('--arenas', default='', help='comma list (default: every arena of the list)')
    ap.add_argument('--created', type=int, default=2, help='how many of the save\'s created arenas (ids 200..249) with the default list')
    ap.add_argument('--out', default=None)
    ap.add_argument('--bar', type=float, default=None, help='the bar height in pixels (default: the panel\'s rule for the size)')
    ap.add_argument('--phone', action='store_true', help='a landscape phone picture, 2340x1080 (the bar: 170 x the UI scale 2.6 = 442 px)')
    ap.add_argument('--tron', type=int, default=None, help='the tron shown (-1 = the arena\'s match look: its load keeps the match set of '
                    'screen keys, no 804 / 803, so the titantron is key 800; default: the editor\'s first tron)')
    ap.add_argument('--looks', action='store_true', help='S115 TECAM2: also the match look and the planted twin per arena; the camera must '
                    'be the same in both looks (the sheet stays the stage look\'s)')
    a = ap.parse_args()
    global W, H
    if a.phone:
        W, H = 2340, 1080
    if a.bar is None:  # ui_tron_editor.cpp: clamp(height x 0.34, 170 d, 300 d); d = 1 on the PC, ~2.6 on a phone (an [L] figure)
        a.bar = 442.0 if a.phone else 245.0
    save = a.save or first_dir(os.path.join(viewer_link.REPO, 'out', 'bench', 'userdata_frozen'), os.path.join(MAIN, 'out', 'bench', 'userdata_frozen'))
    game = first_dir(viewer_link.GAME, os.path.join(MAIN, 'game_data', 'extracted'))
    out = os.path.abspath(a.out or os.path.join(viewer_link.REPO, 'out', 'tron_editor_shots'))
    if not save or not game or not os.path.isfile(viewer_link.EXE):
        print('FAIL: missing %s' % ('the TEST save mirror' if not save else 'game_data\\extracted' if not game else viewer_link.EXE))
        return 1
    os.makedirs(out, exist_ok=True)
    b = min(max(a.bar / H, 0.0), 0.45)
    v = EditorViewer(save, game=game, name='tecam_shot_%d' % os.getpid())
    if a.looks and a.tron == -1:
        print('FAIL: --looks takes the stage look\'s tron (not -1)')
        return 1
    panels, rows, bad, twin_fail, staged = [], [], 0, 0, 0
    looks_diff, looks_twin_diff, stage_tron = [], [], a.tron
    try:
        if a.arenas:
            ids = [int(x) for x in a.arenas.split(',') if x.strip()]
        else:
            lst = v.send({'cmd': 'list', 'kind': 'arena'}, timeout=120.0).get('ids') or []
            ids = [i for i in lst if not 200 <= i <= 249] + [i for i in lst if 200 <= i <= 249][:a.created]
        for aid in ids:
            cmd = {'cmd': 'tron_editor', 'arena': aid, 'bar': a.bar}
            if stage_tron is not None:
                cmd['tron'] = stage_tron
            if a.looks:
                cmd['full_keys'] = True
            r = v.send(cmd, timeout=240.0)
            if a.looks and stage_tron is None:
                stage_tron = r.get('tron')
            img = os.path.join(out, 'arena%d%s.png' % (aid, '_phone' if a.phone else ''))
            s = v.send({'cmd': 'shot', 'path': img, 'w': W, 'h': H}, timeout=120.0)
            if a.looks:  # S115 TECAM2: the match look, then the planted twin (its camera from the shown look's own keys)
                rm = v.send({'cmd': 'tron_editor', 'tron': -1, 'bar': a.bar}, timeout=240.0)
                rt = v.send({'cmd': 'tron_editor', 'tron': -1, 'bar': a.bar, 'full_keys': False}, timeout=240.0)
                c0 = r.get('camera') or {}
                same, swhy = same_camera(c0, rm.get('camera') or {}) if c0 and rm.get('camera') else (False, 'no camera in a reply')
                tsame, twhy = same_camera(c0, rt.get('camera') or {}) if c0 and rt.get('camera') else (False, 'no camera in a reply')
                if not same:
                    looks_diff.append(aid)
                if not tsame:
                    looks_twin_diff.append(aid)
                mt = ((rm.get('frame') or {}).get('titantron') or {})
                print('arena %3d  looks: %s%s  (match look shows %s, camera titantron %s) | twin: %s%s' % (
                    aid, 'same' if same else 'DIFFER', (': ' + swhy) if swhy else '', mt.get('shown_key'), mt.get('key'),
                    'same' if tsame else 'differs', (': ' + twhy) if twhy else ''))
                rows.append({'arena': aid, 'looks_same': same, 'looks_why': swhy, 'twin_same': tsame, 'twin_why': twhy,
                             'match_shown_key': mt.get('shown_key'), 'camera_key': mt.get('key')})
            st, fr, cam = r.get('stage') or {}, r.get('frame') or {}, r.get('camera') or {}
            if not r.get('ok') or not st.get('ok'):
                panels.append((img if s.get('ok') else None, ['arena %d: no stage screens' % aid, (r.get('error') or '')[:60]], True))
                rows.append({'arena': aid, 'stage': False})
                continue
            staged += 1
            tt = fr.get('titantron') or {}
            boxes = [('titantron %s' % tt.get('key'), tt['min'], tt['max'])]
            if fr.get('far'):
                boxes.append(('outermost %s' % fr['far']['key'], fr['far']['min'], fr['far']['max']))
            ok, why = check(orbit_eye(cam), cam['target'], cam['fov'], fr.get('floor', 0.0), boxes, b)
            oe, ot, of = old_rule(st['min'], st['max'], a.bar)
            ook, owhy = check(oe, ot, of, fr.get('floor', 0.0), boxes, b)
            bad += 0 if ok else 1
            twin_fail += 0 if ook else 1
            eye = orbit_eye(cam)
            rows.append({'arena': aid, 'stage': True, 'ok': ok, 'why': why, 'old_ok': ook, 'old_why': owhy, 'titantron': tt.get('key'),
                         'rule': tt.get('rule'), 'height': fr.get('height'), 'eye': [round(x) for x in eye], 'fov': cam['fov'],
                         'far': (fr.get('far') or {}).get('key'), 'left_out': fr.get('left_out'), 'clamped': fr.get('clamped'),
                         'old_eye': [round(x) for x in oe], 'shot': img if s.get('ok') else None})
            print('arena %3d  %-4s titantron %s (%s, %s)  eye (%s)  fov %.1f  outermost %s  | old rule %s%s%s' % (
                aid, 'ok' if ok else 'FAIL', tt.get('key'), tt.get('rule'), fr.get('height'), ', '.join('%.0f' % x for x in eye), cam['fov'],
                (fr.get('far') or {}).get('key'), 'ok' if ook else 'FAIL', (': ' + owhy) if owhy else '', ('  NEW: ' + why) if why else ''))
            panels.append((img if s.get('ok') else None,
                           ['arena %d  %s' % (aid, 'ok' if ok else 'FAIL: ' + why[:40]),
                            'titantron %s (%s), eye at its %s' % (tt.get('key'), tt.get('rule'), fr.get('height')),
                            'fov %.1f, outermost %s' % (cam['fov'], (fr.get('far') or {}).get('key'))], ok))
    finally:
        v.stop()
    path = os.path.join(out, 'tron_editor_contact_sheet%s.png' % ('_phone' if a.phone else ''))
    sheet(panels, path, a.bar)
    with open(os.path.join(out, 'tron_editor_shots%s.json' % ('_phone' if a.phone else '')), 'w') as f:
        json.dump(rows, f, indent=1)
    print('contact sheet: %s (%d panels)' % (path, len(panels)))
    print('check: %d of %d arenas with a stage pass; the planted twin (the deleted rule) fails %d of %d' % (staged - bad, staged, twin_fail, staged))
    looks_ok = True
    if a.looks:
        need28 = 28 in ids
        looks_ok = not looks_diff and bool(looks_twin_diff) and (not need28 or 28 in looks_twin_diff)
        print('looks: %d of %d arenas get the same camera in the stage and match looks%s; the planted twin (the shown look\'s keys) differs on %d: %s%s' % (
            len(ids) - len(looks_diff), len(ids), (' (DIFFER: %s)' % looks_diff) if looks_diff else '', len(looks_twin_diff), looks_twin_diff,
            ('' if not need28 else ' (bg28 %s)' % ('caught' if 28 in looks_twin_diff else 'NOT caught'))))
    return 0 if bad == 0 and twin_fail > 0 and staged > 0 and looks_ok else 1


if __name__ == '__main__':
    sys.exit(main())
