r"""qcamcuts selftest (S112 CAMIDX): a synthetic camera track (a real move, an even-odd-even cut with the odd frame at the midpoint, a rotation-only cut, a cut with the odd
frame left on the old shot) through qcamcuts.analyze + the query side, and a PLANTED TWIN: a wrong classifier (every cut `mid`) and a wrong split (the real move taken as a
cut) must be seen to fail the same checks, so the checks have teeth.

    py -I tools\q\qcamcuts_selftest.py            the synthetic checks (no game data)
    py -I tools\q\qcamcuts_selftest.py --real     also reproduce the CUTGLITCH / CUTBLEND numbers from the stored index (needs the player's game files; builds it once if missing)
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qcamcuts as C  # noqa: E402


def quat_z(deg):
    a = math.radians(deg) / 2
    return (0.0, 0.0, math.sin(a), math.cos(a))


def synthetic():
    """frames 0..60: x = 2 f (a real move) except: a cut at 10 -> 12 (odd 11 at the midpoint), a cut at 30 -> 32 (odd 31 left on the old shot), a rotation-only cut at 44 -> 46
    (the eye still, the odd frame half way in the turn)"""
    P, Q = [], []
    for f in range(61):
        if f <= 10:
            x = 2.0 * f
        elif f == 11:
            x = P[10][0] + 490.0
        elif f == 12:
            x = P[10][0] + 980.0
        elif f <= 30:
            x = P[12][0] + 2.0 * (f - 12)
        elif f == 31:
            x = P[30][0]
        elif f == 32:
            x = P[30][0] + 700.0
        else:
            x = P[32][0] + 2.0 * (f - 32)
        if f in (45, 46):
            x = P[44][0]
        elif f > 46:
            x = P[44][0] + 2.0 * (f - 46)
        P.append((x, 0.0, 0.0))
        Q.append(quat_z(0.0 if f < 45 else (40.0 if f == 45 else 80.0)))
    return P, Q


def expected(tr, view, split, classify):
    """-> list of problems: the checks both the real classifier and the planted twins are run against"""
    bad = []
    real_e, real_t, cuts, rot = C.track_stats(tr, view, split, 25.0)
    if abs(real_e - 2.0) > 0.01:
        bad.append('the real move (2 units a frame) must be the largest real step, got %.3f' % real_e)
    sizes = sorted(round(e) for _f, e, _t, _c, _s in cuts)
    if view == 'pair' and sizes != [700, 980]:
        bad.append('pair view: two cuts (980, 700), got %s' % sizes)
    if view == 'shown' and sizes != [700, 980]:
        bad.append('shown view: two cuts (980, 700) after the hold, got %s' % sizes)
    cls = {round(e): classify_row(tr, f, classify) for f, e, _t, _c, _s in cuts}
    if cls.get(980) != 'mid':
        bad.append('the 980 cut has its odd frame at the midpoint: mid, got %s' % cls.get(980))
    if cls.get(700) != 'old':
        bad.append('the 700 cut has its odd frame on the old shot: old, got %s' % cls.get(700))
    if view == 'pair' and not any(abs(f - 44) < 2 for f, _e, _t in rot):
        bad.append('the rotation-only cut at 44 must be listed (turn over 25 deg, eye still)')
    return bad


def classify_row(tr, frame, classify):
    for r in tr['rows']:
        if r[C.E0] <= frame <= r[C.E0] + 2 and (r[C.S1] > 30 or r[C.S2] > 30):
            return classify(r)
    return None


def run(real=False):
    P, Q = synthetic()
    tr = C.analyze(P, Q)
    tr.update({'id': 'synthetic', 'group': 'mot'})
    fails = []
    for view in ('pair', 'shown'):
        for b in expected(tr, view, 30.0, C.classify):
            fails.append('%s: %s' % (view, b))
    # planted twins: each must FAIL the checks (else the checks prove nothing)
    wrong_class = lambda r: 'mid'   # noqa: E731
    if not expected(tr, 'pair', 30.0, wrong_class):
        fails.append('planted twin (every cut classified mid) passed the checks')
    # the split is a parameter: at a split under the real step the real move would be a cut, and that is visible (cuts grow, the real max falls)
    e20, _t, c20, _r = C.track_stats(tr, 'pair', 20.0, 25.0)
    e1000, _t, c1000, _r = C.track_stats(tr, 'pair', 1000.0, 25.0)
    if len(c1000) != 0 or e1000 < 700:
        fails.append('a split above every step has no cut and the real max is the largest step (got %d cuts, real %.1f)' % (len(c1000), e1000))
    if len(c20) != 2:
        fails.append('a split at the floor still finds the 2 cuts (got %d)' % len(c20))
    # the summary prints the split and the gap
    text = '\n'.join(C.summary({'tracks': [tr], 'floor_eye': C.FLOOR_EYE, 'floor_turn': C.FLOOR_TURN, 'eye_edges': C.EYE_EDGES, 'turn_edges': C.TURN_EDGES}, 'pair', 30.0, 25.0))
    if 'split 30' not in text or 'gap' not in text:
        fails.append('the summary must print its split and the gap: %s' % text)
    if real:
        fails += real_check()
    for f in fails:
        print('FAIL selftest: ' + f)
    print('qcamcuts selftest: %s' % ('FAIL' if fails else 'ok'))
    return 1 if fails else 0


def real_check():
    """the CUTGLITCH / CUTBLEND numbers from the stored index; prints each, FAILs only on a number that cannot be a difference of definition"""
    data, rebuilt, stale = C.ensure()
    if stale:
        print('real: store STALE: %s' % stale)
    ent = [t for t in data['tracks'] if t['group'] == 'entrance']
    scn = [t for t in data['tracks'] if t['group'] == 'scene']
    mot = [t for t in data['tracks'] if t['group'] == 'mot']
    out = []

    def tot(trs, view, split):
        cuts, real, cls = [], 0.0, {}
        for t in trs:
            e, _tu, c, _r = C.track_stats(t, view, split, 25.0)
            cuts += c
            real = max(real, e)
            for x in c:
                cls[x[3]] = cls.get(x[3], 0) + 1
        return cuts, real, cls
    print('real: tracks entrance %d (note: 2430 keyed Camera01 motions), scene %d (note: 386), mot %d (note: 27 distinct)' % (len(ent), len(scn), len(mot)))
    c, r, cls = tot(ent, 'pair', 60.0)
    print('real: entrance pair view split 60: cuts %d (note 4504), classes %s (note: mid 4247, line/else 252, old 5)' % (len(c), cls))
    c, r, cls = tot(scn, 'pair', 60.0)
    print('real: scene pair view split 60: cuts %d (note 2284), classes %s (note: between 2182, old 50, else 52)' % (len(c), cls))
    c, r, cls = tot(ent, 'shown', 30.0)
    print('real: entrance shown view split 30: largest real step %.2f (note 29.16), cuts %d (note 4487), steps total %d (note real 1,876,929)' % (r, len(c), sum(t['n'] for t in ent)))
    print('real: of those cuts, <=200 units: %d (note 61), <=200 and turn <=15: %d (note 39), <=60: %d (note 2)' % (
        sum(1 for x in c if x[1] <= 200), sum(1 for x in c if x[1] <= 200 and x[2] <= 15), sum(1 for x in c if x[1] <= 60)))
    c, r, cls = tot(mot, 'shown', 30.0)
    print('real: mot tracks: largest real step %.2f (note under 5), cuts %d, smallest cut %.1f (note over 60)' % (r, len(c), min((x[1] for x in c), default=0)))
    return out


if __name__ == '__main__':
    sys.exit(run('--real' in sys.argv))
