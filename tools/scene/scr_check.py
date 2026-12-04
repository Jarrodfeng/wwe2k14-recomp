#!/usr/bin/env python3
r"""Lane SCR (Session 103): the movie-surface rule runs in the live loader (the ghost floor decal of the stage screens), offline (0 game runs).

  py -I tools\scene\scr_check.py [--capture C:\...\out\captures\a04_entrance] [--frame 60] [--plant] [--expect-fail] [--out DIR]

The screens' floor reflection copy (key 805 / 808: flat at the floor, stored vertex alpha 0..17 of 255) must be a faint reflection (SrcAlpha / InvSrcAlpha by the vertex alpha), not an
opaque white band under the wall. The rig draws the frame's SCREENS panel twice: with the rule (the loader's) and with WWE_RDR_PLANT_NO_SCREEN_RULE=1 (the old viewer-only rule: rf::c::Plants::no_screen_rule).
  ghost region = the pixels where the planted picture is brighter than the ruled one by more than 10 % of the wall's brightness M (M = the 90th percentile of the panel's excess over the clear colour).
  1. the region exists (>= 300 px): the plant really draws a band (else the check proves nothing).
  2. the SUBJECT picture's mean excess over that region <= 0.10 x M (the floor copy is at most ~7 % of the wall's brightness; bar 10 % allows the clear-colour blend).
  --plant makes the subject the planted picture: it must FAIL 2 (--expect-fail turns that into the exit code). Info: the count of bright pixels per row below the wall.

S112 MINIREFL, --case stageref [--arena 1] [--slot 214]: the stage's baked floor reflection of the mini-tron (arena 1 slot 214, raw_titan02_ref: vertex alpha 0..178 of 255, no `s` / `a`)
must be a faint fading reflection (the game blends every stage draw, sub_825B9860), not a solid slab. No capture: arena_rec builds the arena's match beauty record from the files (the MAIN
checkout's arena_rec.exe and game files) and THIS checkout's frame_rig.exe draws its ARENA family three times: ruled; planted (WWE_RDR_PLANT_STAGE_VTX_OPAQUE=1: the old opaque draw);
hidden (WWE_RDR_HIDE_STAGE_SLOT=<slot>: the floor without the piece).
  slab region = the pixels where the planted picture differs from the hidden one by more than 6 levels (the piece's own pixels).
  1. the region exists (>= 300 px): the piece is in view (else the check proves nothing).
  2. the SUBJECT picture's mean distance from the hidden one over the region <= 0.60 x the planted one's (the reflection adds at most its alpha: peak 0.35 in arena 1).
  --plant makes the subject the planted picture: ratio 1.0, it must FAIL 2.
"""
import argparse, os, subprocess, sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
CLEAR = np.array([31, 36, 46], dtype=np.float64)


def rig(capture, frame, out, plant):
    env = dict(os.environ)
    env['WWE_FVIEW_ALLOW_STALE'] = '1'
    env.pop('WWE_RDR_PLANT_NO_SCREEN_RULE', None)
    if plant:
        env['WWE_RDR_PLANT_NO_SCREEN_RULE'] = '1'
    p = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'frame_rig.py'), '--capture', capture, '--frames', str(frame), '--repeat', '1', '--out', out],
                       capture_output=True, text=True, errors='replace', env=env, timeout=1800)
    f = os.path.join(out, 'work_' + os.path.basename(os.path.normpath(capture)), 'ours_%d_screens.png' % frame)
    if not os.path.exists(f):
        print('FAIL  rig run gave no screens panel (%s): %s' % (f, (p.stdout or '')[-600:]))
        sys.exit(1)
    return np.asarray(Image.open(f).convert('RGB'), dtype=np.float64)


def excess(a):
    return np.abs(a - CLEAR).sum(-1) / 3.0


def stage_rig(game, rsc, prefix, extra):
    """S112 MINIREFL: THIS checkout's frame_rig.exe draws the ARENA family (--families 0x1) of an offline arena_rec record in the match look's screen set; one process per arm"""
    env = dict(os.environ)
    for k in [k for k in env if k.startswith('WWE_RDR_PLANT_') or k == 'WWE_RDR_HIDE_STAGE_SLOT']:
        env.pop(k)
    env.update(extra)
    p = subprocess.run([os.path.join(ROOT, 'out', 'tools', 'frame_rig.exe'), '--record', rsc, '--game', game, '--size', '1280x720', '--prefix', prefix, '--show', '800,801,805,806,808', '--families', '0x1'],
                       capture_output=True, text=True, errors='replace', env=env, timeout=900)
    f = prefix + '_mask1.png'
    if not os.path.exists(f):
        print('FAIL  rig run gave no arena panel (%s): %s' % (f, ((p.stdout or '') + (p.stderr or ''))[-600:]))
        sys.exit(1)
    return np.asarray(Image.open(f).convert('RGB'), dtype=np.float64)


def stageref(a):
    """S112 MINIREFL: the stage's baked floor reflection (a stage slot with vertex alpha < 255, no `s` / `a`) is blended by its vertex alpha, as the game's stage groups draw it"""
    sys.path.insert(0, HERE)
    import frame_rig, arena_sheet
    main_root = frame_rig.main_checkout()
    game = os.path.join(main_root, 'game_data', 'extracted')
    out = a.out or os.path.join(ROOT, 'out', 'scr_stageref')
    os.makedirs(out, exist_ok=True)
    top, st, note = arena_sheet.stage_info(game, a.arena)
    rsc = os.path.join(out, 'a%02d_match.rsc' % a.arena)
    info = arena_sheet.run_arena_rec(os.path.join(main_root, 'out', 'tools', 'arena_rec.exe'), game, a.arena, 'match', rsc, top, st)
    if info['rc'] != 0:
        print('FAIL  arena_rec rc %d: %s' % (info['rc'], (info['text'].strip().splitlines() or ['?'])[-1]))
        return 1
    ruled = stage_rig(game, rsc, os.path.join(out, 'ruled'), {})
    planted = stage_rig(game, rsc, os.path.join(out, 'planted'), {'WWE_RDR_PLANT_STAGE_VTX_OPAQUE': '1'})
    hidden = stage_rig(game, rsc, os.path.join(out, 'hidden'), {'WWE_RDR_HIDE_STAGE_SLOT': str(a.slot)})
    if not (ruled.shape == planted.shape == hidden.shape):
        print('FAIL  panel sizes differ')
        return 1
    dp = np.abs(planted - hidden).sum(-1) / 3.0
    region = dp > 6.0
    n = int(region.sum())
    fails = []
    print('  arena %d slot %d (%s): slab region (planted differs from hidden by > 6 levels): %d px%s' % (a.arena, a.slot, info.get('beauty') or 'beauty camera', n, ('; ' + note) if note else ''))
    if n < 300:
        print('FAIL  1: slab region only %d px (the piece is not in view: nothing to prove)' % n)
        return 1
    print('PASS  1: the planted piece covers %d px of the floor' % n)
    subj = planted if a.plant else ruled
    ratio = float((np.abs(subj - hidden).sum(-1) / 3.0)[region].mean()) / float(dp[region].mean())
    ok = ratio <= 0.60
    print('%s  2: %s picture over the slab region: %.3f x the planted slab\'s distance from the floor (bar 0.60)' % ('PASS' if ok else 'FAIL', 'PLANTED' if a.plant else 'ruled', ratio))
    if not ok:
        fails.append('the reflection drawn at %.2f of the slab' % ratio)
    if a.expect_fail:
        print('%s  planted: %s' % ('PASS' if fails else 'FAIL', 'failed as it must (%s)' % '; '.join(fails) if fails else 'did NOT fail'))
        return 0 if fails else 1
    return 1 if fails else 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--case', choices=['screens', 'stageref'], default='screens', help='screens = the movie keys\' floor copy (S103 SCR); stageref = a stage slot\'s baked floor reflection (S112 MINIREFL)')
    ap.add_argument('--arena', type=int, default=1, help='--case stageref: the arena (default 1, RAW)')
    ap.add_argument('--slot', type=int, default=214, help='--case stageref: the reflection piece\'s stage slot (default 214, raw_titan02_ref)')
    ap.add_argument('--capture', default=None)
    ap.add_argument('--frame', type=int, default=60)
    ap.add_argument('--plant', action='store_true')
    ap.add_argument('--expect-fail', action='store_true')
    ap.add_argument('--out', default=None)
    a = ap.parse_args()
    if a.case == 'stageref':
        return stageref(a)
    cap = a.capture
    if not cap:
        sys.path.insert(0, HERE)
        import frame_rig
        cap = os.path.join(frame_rig.main_checkout(), 'out', 'captures', 'a04_entrance')
    out = a.out or os.path.join(ROOT, 'out', 'scr')
    ruled = excess(rig(cap, a.frame, os.path.join(out, 'fix'), False))
    planted = excess(rig(cap, a.frame, os.path.join(out, 'plant'), True))
    if ruled.shape != planted.shape:
        print('FAIL  panel sizes differ')
        return 1
    M = float(np.percentile(ruled[ruled > 5], 90)) if (ruled > 5).any() else 0.0
    ghost = (planted - ruled) > 0.1 * M
    n = int(ghost.sum())
    fails = []
    print('  wall brightness M %.1f (90th percentile of the ruled panel); ghost region (planted brighter by > 0.1 M): %d px' % (M, n))
    if n < 300:
        fails.append('ghost region only %d px (the planted twin draws no band: nothing to prove)' % n)
        print('FAIL  1: %s' % fails[-1])
        return 1
    print('PASS  1: the planted picture draws a band of %d px under / around the wall' % n)
    subj = planted if a.plant else ruled
    mean = float(subj[ghost].mean()) / M
    ok = mean <= 0.10
    print('%s  2: %s picture over the ghost region: mean excess %.3f x M (bar 0.10)' % ('PASS' if ok else 'FAIL', 'PLANTED' if a.plant else 'ruled', mean))
    if not ok:
        fails.append('floor copy at %.2f of the wall' % mean)
    if a.expect_fail:
        print('%s  planted: %s' % ('PASS' if fails else 'FAIL', 'failed as it must (%s)' % '; '.join(fails) if fails else 'did NOT fail'))
        return 0 if fails else 1
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
