r"""q camcuts: the CAMERA-CUT INDEX (S112 CAMIDX): the game's camera motions (the entrance banks' leaf 10, the Season / Winning scene pacs, the mot pacs' camera tracks), stored
as raw per-frame eye / turn steps so a probe answers "how big is a real camera step, which steps are cuts, how does the in-between frame sit" in one lookup (CUTGLITCH spent
113 s of tool time scanning, CUTBLEND 48 s more). 0 game runs; built from the PLAYER'S files, nothing game-derived is committed.

    py tools\q\q.py camcuts --summary [--view pair|shown] [--split N]            every group (entrance / scene / mot): real-step max, cut counts, the gap, the distribution
    py tools\q\q.py camcuts --track NAME [...]                                    one track (a substring of its id): its steps, its cuts
    py tools\q\q.py camcuts --over N [--under M] [--turn-under D] [--group G]     the cuts whose eye step is in (N, M] (and the turn is at most D degrees)
    py tools\q\q.py camcuts --rot-only [--rot DEG]                                steps that turn over DEG (default 25) while the eye step is at most the split
    py tools\q\q.py camcuts --fov-only                                            (refused: the motion reader decodes no FOV track, see below)
    py -I tools\q\qcamcuts.py --rebuild | --selftest

NO CIRCULAR SPLIT: the store holds the RAW numbers (every step's histogram; for each even frame pair e0, e0+1, e0+2 whose steps pass a floor (eye over 20 units or turn over
10 degrees): the two steps s1 / s2, the even-to-even distance d02, the odd frame's distance from the midpoint, the turns), never a "cut" flag. What a cut is = the QUERY's
`--split N` (default 30 units, the CUTGLITCH hold's own bound; printed with every answer, never a finding); the answer reports the real-step maximum AND the cut minimum, so the
gap between them is read off, not assumed. A split under the floor (20) is refused.
VIEWS: pair  = CUTGLITCH's: a cut is an even pair whose larger step is over the split (one cut per pair, its size = d02; the odd frame's place classifies it: mid = within 10 % of d02
               from the midpoint, old = within 10 % of the earlier even frame, new = of the later, line = on the segment within 5 %, else = elsewhere);
       shown = CUTBLEND's: the picture shown per tick (an odd tick whose step is over the split keeps the previous pose: the CUTGLITCH hold), a cut = a shown step over the split.
GROUPS: entrance (Entrance0N.pac leaf 10, Camera01), scene (Season0N / Winning0N, Camera01), mot (mot*.pac, Camera01 + Camera50..59; distinct tracks only).
FOV: yanm.py decodes node (eye / turn) tracks only; Camera01's fov track is not read, so fov columns do not exist and `--fov-only` says so (open: a fov reader first).
STORE: out\harness\index\camcuts.s1.json. Key: VERSION + the code stamp of this file and the readers (yanm / image_names / pac) + a stat of every pac read + the guest image.
Built once when missing and by --rebuild / qrefresh; a reader never rebuilds an existing store (a stale one is answered from and said stale).
"""
import argparse
import bisect
import hashlib
import json
import math
import os
import re
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
VERSION = 1
FLOOR_EYE = 20.0           # a pair is stored as a row when a step passes this (units per motion frame) ...
FLOOR_TURN = 10.0          # ... or a turn passes this (degrees); below both, only the histogram and the track maxima keep it
EYE_EDGES = [0.0, 1, 2, 5, 10, 20, 30, 40, 60, 100, 200, 500, 1e9]
TURN_EDGES = [0.0, 1, 2, 5, 10, 15, 25, 45, 90, 1e9]
DEFAULT_SPLIT = 30.0
FR_MID, FR_END, FR_LINE = 0.10, 0.10, 0.05
CAM_NAMES = ['Camera01'] + ['Camera%02d' % i for i in range(50, 60)]
GROUPS = ('entrance', 'scene', 'mot')
# row = [e0, s1, s2, d02, dmid, r1, r2, r02, tail]
E0, S1, S2, D02, DMID, R1, R2, R02, TAIL = range(9)


class CamError(Exception):
    pass


def use_root(root):
    global ROOT
    ROOT = os.path.abspath(root)


def index_path():
    return os.environ.get('WWE_QCAMCUTS_STORE') or os.path.join(ROOT, 'out', 'harness', 'index', 'camcuts.s1.json')


# ---------------------------------------------------------------- analysis of one track (pure: positions + quaternions per motion frame)
def _turn(a, b):
    d = min(1.0, abs(sum(x * y for x, y in zip(a, b))))
    return math.degrees(2 * math.acos(d))


def analyze(P, Q):
    """P / Q = eye position / quaternion per motion frame 0..N. -> {'n', 'lo_eye', 'lo_turn', 'rows', 'eh', 'th'}: n = steps, lo_* = the largest step in the pairs that are
    not rows, rows = the pairs with a step over the floors, eh / th = histograms of every step over EYE_EDGES / TURN_EDGES."""
    n = len(P) - 1
    rows, lo_eye, lo_turn = [], 0.0, 0.0
    eh, th = [0] * (len(EYE_EDGES) - 1), [0] * (len(TURN_EDGES) - 1)
    de = [math.dist(P[f], P[f + 1]) for f in range(n)]
    dr = [_turn(Q[f], Q[f + 1]) for f in range(n)]
    for f in range(n):
        eh[bisect.bisect_right(EYE_EDGES, de[f]) - 1] += 1
        th[bisect.bisect_right(TURN_EDGES, dr[f]) - 1] += 1
    e0 = 0
    while e0 < n:
        if e0 + 1 < n:
            s1, s2, r1, r2 = de[e0], de[e0 + 1], dr[e0], dr[e0 + 1]
            if max(s1, s2) > FLOOR_EYE or max(r1, r2) > FLOOR_TURN:
                d02 = math.dist(P[e0], P[e0 + 2])
                mid = tuple((a + b) / 2 for a, b in zip(P[e0], P[e0 + 2]))
                rows.append([e0, round(s1, 3), round(s2, 3), round(d02, 3), round(math.dist(P[e0 + 1], mid), 3), round(r1, 3), round(r2, 3),
                             round(_turn(Q[e0], Q[e0 + 2]), 3), 0])
            else:
                lo_eye, lo_turn = max(lo_eye, s1, s2), max(lo_turn, r1, r2)
            e0 += 2
        else:   # an odd number of steps: the last step stands alone (tail)
            s1, r1 = de[e0], dr[e0]
            if s1 > FLOOR_EYE or r1 > FLOOR_TURN:
                rows.append([e0, round(s1, 3), 0.0, round(s1, 3), 0.0, round(r1, 3), 0.0, round(r1, 3), 1])
            else:
                lo_eye, lo_turn = max(lo_eye, s1), max(lo_turn, r1)
            e0 += 1
    return {'n': n, 'lo_eye': round(lo_eye, 3), 'lo_turn': round(lo_turn, 3), 'rows': rows, 'eh': eh, 'th': th}


# ---------------------------------------------------------------- classification and steps (query side; thresholds are parameters, printed)
def classify(r):
    """where the odd frame sits between its even neighbours: mid / old / new / line / else (tail rows: tail)"""
    if r[TAIL]:
        return 'tail'
    d02, s1, s2 = r[D02], r[S1], r[S2]
    if d02 <= 0:
        return 'else'
    if r[DMID] < FR_MID * d02 and abs(s1 + s2 - d02) < FR_LINE * d02 + 1e-6:
        return 'mid'
    if s1 < FR_END * d02:
        return 'old'
    if s2 < FR_END * d02:
        return 'new'
    if abs(s1 + s2 - d02) < FR_LINE * d02:
        return 'line'
    return 'else'


def events(tr, view, split):
    """-> (steps, cuts): the stored rows read as steps in the view at the split. A step = (frame, eye, turn, cls or None); cut steps are those over the split.
    Steps not in any row are the track's lo_* (small); they are counted in the totals, not listed."""
    out = []   # (frame, the step the split is tested on, turn, row, size shown for a cut)
    for r in tr['rows']:
        f = r[E0]
        if view == 'pair':
            st = max(r[S1], r[S2])
            out.append((f, st, max(r[R1], r[R2]), r, r[D02] if st > split else st))
        else:
            if r[TAIL]:
                out.append((f, r[S1], r[R1], r, r[S1]))
            elif r[S1] > split:      # the hold: the odd tick keeps the previous pose, the even tick then steps the whole d02
                out.append((f, 0.0, 0.0, r, 0.0))
                out.append((f + 1, r[D02], r[R02], r, r[D02]))
            else:
                out.append((f, r[S1], r[R1], r, r[S1]))
                out.append((f + 1, r[S2], r[R2], r, r[S2]))
    return out


def track_stats(tr, view, split, rot):
    """per track: real-step max (eye, turn), cut list [(frame, size, turn, cls, step)], rotation-only list [(frame, eye, turn)]"""
    real_e, real_t, cuts, rotonly = tr['lo_eye'], tr['lo_turn'], [], []
    for f, eye, turn, r, size in events(tr, view, split):
        if eye > split:
            cuts.append((f, size, turn, classify(r), eye))
        else:
            if turn > rot:
                rotonly.append((f, eye, turn))
            real_e = max(real_e, eye)
            real_t = max(real_t, turn)
    return real_e, real_t, cuts, rotonly


# ---------------------------------------------------------------- build (reads the player's pacs)
def _paths():
    """-> (game extracted dir, main checkout dir) through the same worktree fallback tools\\wm30\\pac.py uses"""
    sys.path.insert(0, os.path.join(ROOT, 'tools', 'wm30'))
    sys.path.insert(0, os.path.join(ROOT, 'tools', 'assets'))
    import pac
    game = pac.GAME
    return game, os.path.dirname(os.path.dirname(game))


def _inputs(game, main):
    out = []
    evt = os.path.join(game, 'pac', 'evt')
    pacs = [os.path.join(evt, f) for f in sorted(os.listdir(evt)) if re.match(r'(Entrance0|Season0|Winning0)\w*\.pac$', f)] if os.path.isdir(evt) else []
    pd = os.path.join(game, 'pac')
    pacs += [os.path.join(pd, f) for f in sorted(os.listdir(pd)) if f.lower().startswith('mot') and f.lower().endswith('.pac')] if os.path.isdir(pd) else []
    pacs.append(os.path.join(main, 'out', 'harness', 'index', 'image.bin'))
    for p in pacs:
        try:
            st = os.stat(p)
            out.append((os.path.relpath(p, main).replace('\\', '/'), st.st_size, st.st_mtime_ns))
        except OSError:
            out.append((os.path.relpath(p, main).replace('\\', '/'), -1, 0))
    return out


def signature():
    import qcodestamp
    game, main = _paths()
    h = hashlib.sha1((str(VERSION) + qcodestamp.stamp('qcamcuts.py', '../assets/yanm.py', '../assets/image_names.py', '../wm30/pac.py')).encode())
    for rel, size, mt in _inputs(game, main):
        h.update(f'{rel}|{size}|{mt}\n'.encode())
    return h.hexdigest()


def _sections(d):
    """every BPE section after a pac's directory (one per bank / scene), in order"""
    last, o = 0, 0x80C
    while o + 16 <= 0x4000:
        nm = d[o:o + 8].decode('latin1').strip(' \0')
        if not nm or not nm.isdigit():
            break
        st, sz = struct.unpack_from('<II', d, o + 8)
        last = max(last, 0x4000 + st * 0x800 + sz * 256)
        o += 16
    p = (last + 0x7FF) & ~0x7FF
    while p < len(d) and d[p:p + 4] != b'BPE ':
        p += 0x800
    while p + 16 < len(d) and d[p:p + 4] == b'BPE ':
        yield p
        p += (struct.unpack_from('<I', d, p + 8)[0] + 16 + 0x7FF) & ~0x7FF
        while p < len(d) and d[p:p + 4] != b'BPE ' and d[p:p + 0x800].strip(b'\0') == b'':
            p += 0x800


def _camera_track(trs, hashes):
    return [t for t in trs if t.hash in hashes and t.keys_pos and t.keys_pos[0] != 'const']


def build(root=None, log=None):
    if root:
        use_root(root)
    log = log or (lambda s: None)
    game, main = _paths()
    import pac
    import yanm
    yanm.PACDIR = os.path.join(game, 'pac')
    lay = yanm.image_layouts(os.path.join(main, 'out', 'harness', 'index', 'image.bin'))
    cam1 = yanm.node_hash('Camera01')
    mothash = {yanm.node_hash(n): n for n in CAM_NAMES}
    t0 = time.time()
    tracks, skipped = [], {'entrance': 0, 'scene': 0, 'mot': 0}

    def add(group, tid, tr):
        N = int(yanm.motion_length([tr]))
        P = [yanm.sample_pos(tr, f) for f in range(N + 1)]
        Q = [yanm.sample_rot(tr, f) for f in range(N + 1)]
        a = analyze(P, Q)
        a.update({'id': tid, 'group': group})
        tracks.append(a)

    def leaf(group, prefix, x, names):
        for mi, m in enumerate(re.finditer(rb'YANM', x)):
            try:
                cam = _camera_track(yanm.parse_motion(x, m.start(), lay), {cam1})
            except Exception:   # noqa: BLE001
                skipped[group] += 1
                continue
            if cam:
                add(group, '%s/%s' % (prefix, names[mi] if mi < len(names) and names[mi] else 'm%d' % mi), cam[0])

    evt = os.path.join(game, 'pac', 'evt')
    for fn in sorted(os.listdir(evt)):
        if re.match(r'Entrance0\w*\.pac$', fn):
            d = pac.load(os.path.join(evt, fn))
            banks, o = [], 0x80C
            while o + 16 <= 0x4000:
                nm = d[o:o + 8].decode('latin1').strip(' \0')
                if not nm or not nm.isdigit():
                    break
                if int(nm) < 1000:
                    banks.append(int(nm))
                o += 16
            for bank, p in zip(banks, _sections(d)):
                try:
                    x = dict(pac.walk(pac.bpe_decode(d[p:]), 's', 8)).get('s/10')
                    e, _, n, _f = struct.unpack_from('>4I', x, 0)
                except Exception:   # noqa: BLE001
                    continue
                names = [x[q + 4:q + 36].split(b'\0')[0].decode('latin1') for q in range(n, e, 40)][2:]
                leaf('entrance', '%s/%d' % (fn[:-4], bank), x, names)
            log('entrance %s: %d tracks (%.0f s)' % (fn, len(tracks), time.time() - t0))
        elif re.match(r'(Season0|Winning0)\w*\.pac$', fn):
            d = pac.load(os.path.join(evt, fn))
            for si, p in enumerate(_sections(d)):
                try:
                    leaves = dict(pac.walk(pac.bpe_decode(d[p:]), 's', 8))
                except Exception:   # noqa: BLE001
                    continue
                for k, x in leaves.items():
                    if b'YANM' in x:
                        leaf('scene', '%s/sec%d/%s' % (fn[:-4], si, k), x, [])
            log('scene %s: %d tracks (%.0f s)' % (fn, len(tracks), time.time() - t0))
    # the mot pacs: every act of every bank, both halves; the BPE half's layout tables say whether a camera track is in a motion
    layc = {}
    needles = [struct.pack('>I', h) for h in mothash]
    seen = set()
    pdir = os.path.join(game, 'pac')
    for pn in sorted(f[:-4] for f in os.listdir(pdir) if f.lower().startswith('mot') and f.lower().endswith('.pac')):
        try:
            d = yanm.open_pac(pn)
            bl = yanm.banks(d)
        except Exception:   # noqa: BLE001
            continue
        for bank, _o, _s in bl:
            try:
                acts = list(yanm.iter_acts(d, bank))
            except Exception:   # noqa: BLE001
                continue
            for top, mid, half, act, o, s in acts:
                try:
                    a = yanm.load_act(d, o, s)
                except Exception:   # noqa: BLE001
                    continue
                direct = any(nd in a.blk for nd in needles)
                for p in a.yanm:
                    b1, cnt = a.blk[p + 9], struct.unpack_from('>H', a.blk, p + 10)[0]
                    if b1 & 2:
                        if cnt not in layc:
                            try:
                                layc[cnt] = any(h in mothash for h, _ in lay(cnt))
                            except Exception:   # noqa: BLE001
                                layc[cnt] = False
                        if not layc[cnt]:
                            continue
                    elif not direct:
                        continue
                    try:
                        trs = yanm.parse_motion(a.blk, p, lay)
                    except Exception:   # noqa: BLE001
                        skipped['mot'] += 1
                        continue
                    for tr in _camera_track(trs, set(mothash)):
                        N = int(yanm.motion_length([tr]))
                        key = (tuple(round(c, 2) for c in yanm.sample_pos(tr, 0)), tuple(round(c, 2) for c in yanm.sample_pos(tr, N)), N)
                        if key in seen:
                            continue
                        seen.add(key)
                        add('mot', '%s/%s/%s.%d.%s/%s' % (pn, bank, top, act, half, mothash[tr.hash]), tr)
        log('mot %s: %d tracks (%.0f s)' % (pn, len(tracks), time.time() - t0))
    data = {'version': VERSION, 'sig': signature(), 'built': time.strftime('%Y-%m-%d %H:%M:%S'), 'build_s': round(time.time() - t0, 1), 'skipped': skipped,
            'floor_eye': FLOOR_EYE, 'floor_turn': FLOOR_TURN, 'eye_edges': EYE_EDGES, 'turn_edges': TURN_EDGES, 'tracks': tracks}
    p = index_path()
    os.makedirs(os.path.dirname(p), exist_ok=True)
    tmp = '%s.%d.tmp' % (p, os.getpid())
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(data, f, separators=(',', ':'))
    os.replace(tmp, p)
    return data


def store_state(path=None, root=None):
    """-> (fresh / stale / missing, why); reads only (qrefresh, q fact)"""
    if root:
        use_root(root)
    path = path or index_path()
    if not os.path.exists(path):
        return 'missing', 'no camcuts.s1.json'
    try:
        with open(path, encoding='utf-8') as f:
            d = json.load(f)
    except (OSError, ValueError) as e:
        return 'stale', f'unreadable ({e})'
    if d.get('version') != VERSION:
        return 'stale', f'version {d.get("version")}, qcamcuts.py writes {VERSION}'
    try:
        if d.get('sig') != signature():
            return 'stale', 'qcamcuts / the readers (yanm, image_names, pac) or a pac / the guest image changed (qcamcuts.signature)'
    except Exception as e:   # noqa: BLE001
        return 'unknown', 'the key could not be taken: %r' % e
    return 'fresh', 'code stamp and input stats match'


def ensure(force=False, no_rebuild=False):
    """-> (data, rebuilt_seconds or None, stale_why or None). An existing store is never rebuilt inline (only --rebuild); a missing one is built once."""
    p = index_path()
    if not force and os.path.exists(p):
        with open(p, encoding='utf-8') as f:
            d = json.load(f)
        st, why = store_state(p)
        return d, None, (None if st == 'fresh' else why)
    if no_rebuild and not force:
        raise CamError(f'no camera-cut store at {p}: run `py tools\\q\\q.py camcuts --rebuild`')
    t = time.time()
    d = build(log=lambda s: print('camcuts: ' + s, file=sys.stderr))
    return d, time.time() - t, None


# ---------------------------------------------------------------- queries
def _hist_text(edges, hist, unit):
    parts = []
    for i, c in enumerate(hist):
        hi = edges[i + 1]
        parts.append('%s%s: %d' % ('<=%g' % hi if hi < 1e8 else '>%g' % edges[i], unit, c))
    return '  '.join(parts)


def summary(data, view, split, rot):
    lines = ['view %s, split %g units (a definition, not a finding: set with --split), rotation-only turn over %g deg; floor %g units / %g deg' % (
        view, split, rot, data['floor_eye'], data['floor_turn'])]
    allreal = 0.0
    for g in GROUPS:
        trs = [t for t in data['tracks'] if t['group'] == g]
        if not trs:
            continue
        re_max, rt_max, ncut, nrot = 0.0, 0.0, 0, 0
        cmin, cls_n = None, {}
        steps = sum(t['n'] for t in trs)
        eh = [sum(t['eh'][i] for t in trs) for i in range(len(trs[0]['eh']))]
        th = [sum(t['th'][i] for t in trs) for i in range(len(trs[0]['th']))]
        for t in trs:
            e, tu, cuts, ro = track_stats(t, view, split, rot)
            re_max, rt_max, ncut, nrot = max(re_max, e), max(rt_max, tu), ncut + len(cuts), nrot + len(ro)
            for _f, _size, _tu, c, step in cuts:
                cmin = step if cmin is None else min(cmin, step)
                cls_n[c] = cls_n.get(c, 0) + 1
        gap = ('smallest cut step %.2f, gap to the largest real step %.2f' % (cmin, cmin - re_max)) if cmin is not None else 'no cut'
        lines.append('%-8s %5d tracks, %9d motion-frame steps: largest real step %.2f units / %.2f deg; %d cuts (%s); %s; rotation-only steps %d' % (
            g, len(trs), steps, re_max, rt_max, ncut, ', '.join('%s %d' % kv for kv in sorted(cls_n.items())) or '-', gap, nrot))
        lines.append('         eye steps: ' + _hist_text(data['eye_edges'], eh, 'u'))
        lines.append('         turns:     ' + _hist_text(data['turn_edges'], th, 'deg'))
        allreal = max(allreal, re_max)
    return lines


def cut_lines(data, view, split, rot, group, track, over, under, turn_under, rot_only, limit):
    sel, total_tracks = [], 0
    for t in data['tracks']:
        if group and t['group'] != group:
            continue
        if track and not any(w.lower() in t['id'].lower() for w in track):
            continue
        total_tracks += 1
        e, tu, cuts, ro = track_stats(t, view, split, rot)
        if rot_only:
            sel += [(t['id'], f, eye, turn, 'rot-only') for f, eye, turn in ro]
        else:
            lo = over if over is not None else split
            sel += [(t['id'], f, size, turn, c) for f, size, turn, c, step in cuts
                    if size > lo and (under is None or size <= under) and (turn_under is None or turn <= turn_under)]
    sel.sort(key=lambda r: (-r[2], r[0], r[1]))
    return sel, total_tracks


def main(argv=None):
    ap = argparse.ArgumentParser(prog='q camcuts', description=__doc__.split('\n')[0])
    ap.add_argument('words', nargs='*', help='with --track: ignored; otherwise track-id words that narrow the list')
    ap.add_argument('--summary', action='store_true')
    ap.add_argument('--track', nargs='+', default=None, metavar='NAME')
    ap.add_argument('--group', choices=GROUPS, default=None)
    ap.add_argument('--view', choices=('pair', 'shown'), default='pair')
    ap.add_argument('--split', type=float, default=DEFAULT_SPLIT)
    ap.add_argument('--over', type=float, default=None)
    ap.add_argument('--under', type=float, default=None)
    ap.add_argument('--turn-under', type=float, default=None)
    ap.add_argument('--rot-only', action='store_true')
    ap.add_argument('--rot', type=float, default=25.0)
    ap.add_argument('--fov-only', action='store_true')
    ap.add_argument('--limit', type=int, default=30)
    ap.add_argument('--rebuild', action='store_true')
    ap.add_argument('--no-rebuild', action='store_true')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args(argv)
    if a.selftest:
        import qcamcuts_selftest
        return qcamcuts_selftest.run()
    if a.fov_only:
        print('camcuts: no FOV data: tools\\assets\\yanm.py decodes node tracks (eye, rotation) only, not Camera01\'s fov track. A fov reader comes first (open item).', file=sys.stderr)
        return 2
    if a.split < FLOOR_EYE or a.rot < FLOOR_TURN:
        print('camcuts: the store keeps pairs over %g units / %g degrees: a split under %g or a --rot under %g cannot be answered' % (FLOOR_EYE, FLOOR_TURN, FLOOR_EYE, FLOOR_TURN), file=sys.stderr)
        return 2
    data, rebuilt, stale = ensure(force=a.rebuild, no_rebuild=a.no_rebuild)
    if a.rebuild and not (a.summary or a.track or a.over is not None or a.rot_only):
        print('camcuts: rebuilt in %.0f s: %d tracks' % (rebuilt or 0, len(data['tracks'])))
        return 0
    if stale:
        print('camcuts: the store is STALE (%s): `py tools\\q\\q.py camcuts --rebuild`' % stale)
    if rebuilt:
        print('camcuts: built the store once in %.0f s' % rebuilt)
    words = a.track or a.words or None
    if a.summary or not (words or a.over is not None or a.under is not None or a.rot_only or a.turn_under is not None):
        if words or a.group:
            data = dict(data, tracks=[t for t in data['tracks'] if (not a.group or t['group'] == a.group) and (not words or any(w.lower() in t['id'].lower() for w in words))])
        for ln in summary(data, a.view, a.split, a.rot):
            print(ln)
        return 0
    sel, nt = cut_lines(data, a.view, a.split, a.rot, a.group, words, a.over, a.under, a.turn_under, a.rot_only, a.limit)
    if a.json:
        print(json.dumps({'view': a.view, 'split': a.split, 'rows': sel, 'tracks': nt}))
        return 0
    what = 'rotation-only steps (turn over %g deg, eye at most %g)' % (a.rot, a.split) if a.rot_only else 'cuts (eye step over %g%s%s)' % (
        a.over if a.over is not None else a.split, '' if a.under is None else ', at most %g' % a.under, '' if a.turn_under is None else ', turning at most %g deg' % a.turn_under)
    print('view %s, split %g units (a definition: --split); %d tracks searched' % (a.view, a.split, nt))
    for tid, f, eye, turn, c in sel[:a.limit]:
        print('  %-60s frame %5d  eye %9.2f  turn %7.2f deg  %s' % (tid, f, eye, turn, c))
    tail = '' if len(sel) <= a.limit else '; all: add --limit %d' % len(sel)
    print('showing %d of %d %s%s' % (min(len(sel), a.limit), len(sel), what, tail))
    return 0


if __name__ == '__main__':
    sys.exit(main())
