#!/usr/bin/env python3
"""S115 V2WRITER (docs\\research\\s115\\VIEWRDR.md section 5, check 1 "same-record identity"): the Arena Viewer's own backend draws the scene it WRITES
(src\\assets\\view\\scene_writer.h) through the game's own entry (LiveSceneDraw::DrawLive, scene_draw_own.h). The viewer, hidden, loads an arena,
writes its record (`record`, the same SceneWriter::Fill the shot draws) and takes a shot on its own path; the offline rig (rsc_draw) draws the
record (rsc_draw draws as DrawLive does: the effect tables, AttachFrameHooks, the record's post row, and the same frame end, src\\assets\\view\\final_own.h: the final
2D rows and the display curve: S115 V3LIGHTPOST review); the two pictures must be equal at the owned_verdict tolerance (tools\\native\\owned_verdict.py: on d = the largest channel difference of
each pixel, p99.9 of d <= 8, no 16x16 block mean > 2, the share of d > 4 <= 0.3 %). They are one renderer: this proves the writer + draw path,
not the look. (A retro arena's grain picture follows the record's frame: the `record` and `shot` commands write different frames, so arena 5, which has no overlay, is the identity case.)

    py -I tools\\assets\\own_scene_check.py [--root DIR] [--viewer EXE] [--backend rdr_record] [--arena 5] [--size 640x360] [--game DIR] [--wrestler ID [--attire N]]

S115 V2ROWS review (V3 review [C]): the default backend is rdr_record, OwnScene (the record drawn by LiveSceneDraw::DrawLive). The old default `own` is V1's
renderer_own.cpp, whose hidden shot is its own front-end draw with no record, so it never compared the record's draw with rsc_draw. Even on rdr_record the
check compares the record with ITSELF drawn twice: a wrong record draws wrong on both sides and passes (V2ROWS Review R3).
S115 V2ROWS round 2 (R8, main session's decision): the arena case also takes a REFERENCE from outside the record: the viewer's own vk shot of the same
arena and camera preset (the viewer's renderer, no record), compared with the own shot by the tile check arena_selftest uses (tools\\scene\\selftest.py
compare: tiles close in mean colour, none flat / black, structure correlation >= 0.60). Planted twin (--no-twin skips it): the same own shot with the record's
camera written in the other space (the viewer's --plant-camera-space: scene_writer.h CameraSpacePlant) must FAIL that tile check.

S115 V4MAPS, the maps case (--wrestler): the wrestler stands in the ring at a fixed pose, framed by spot_cam; the verdict is the maps census the own shot prints
("[own] census:": the live hooks' [scene][maps] lines): the wrestlers' shadow map made from >= 1 caster with the FITTED camera (shadow_fit.h, the game's light
rule) and the rim map made; every map not made is listed with its reason. The identity numbers against rsc_draw are printed as information only: rsc_draw
attaches no maps hook, so the wrestler differs by its self-shadow and rim.

Needs under --root: the viewer (--viewer; default out\\tools\\wwe2k14_assets_rdr.exe, tools\\assets\\build_viewer.ps1 -Backend rdr) and
out\\tools\\rsc_draw.exe (tools\\scene\\build_rsc.ps1); the game files under the main checkout's game_data\\extracted. Output in out\\s115\\own_scene\\.
A picture that is one flat colour (nothing drawn) fails, so two empty pictures never pass. Exit 0 PASS, 1 FAIL.
"""
import argparse
import importlib.util
import json
import os
import re
import subprocess
import sys
import time

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
MAIN = os.environ.get('RDR_MAIN_CHECKOUT') or os.path.normpath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, os.path.join(HERE, '..', 'native'))
import owned_verdict as ov   # noqa: E402  (TOL_SMALL, TOL_P999, TOL_BLOCK, TOL_SHARE, load_diff, block_mean_max: the tolerance as owned_verdict states it)


def maps_case(P, args, w, h, stats, secs, out):
    """S115 V4MAPS: the maps census of the own shot (scene_draw_own.cpp OwnScene::ShotPixels "[own] census:"; live_maps.cpp LiveMapsHook::CensusLine). PASS = the wrestlers'
    shadow map made from >= 1 caster object with the fitted camera, and the rim map made. Every map not made is printed with its reason (a counted hole, or the game's own no)."""
    with open(P('viewer.out.txt'), encoding='utf-8', errors='replace') as f:
        text = f.read()
    at = text.find('[own] census:')
    if at < 0:
        print(f'FAIL  maps case: the viewer printed no "[own] census:" line; see {P("viewer.out.txt")}')
        return 1
    live = text[at:].split(' mirror: ')[0]   # the live hooks (DrawLive's); the mirror's census follows and is not this path
    ready = re.search(r'\[scene\]\[ready\][^\n]*', text)
    sh = re.search(r'\[scene\]\[maps\] frames \d+ \(inputs missing in \d+\), shadow made (\d+) \(casters (\d+) objects / (\d+) meshes; .*?; (.*?)\), circles made (\d+) '
                   r'\(drawn \d+, rejected \d+, incomplete \d+; (.*?)\), props made (\d+) \(holes \d+, props_light_degenerate \d+; (.*?)\), maps handed over (\d+)', live)
    e2 = re.search(r'\[scene\]\[maps\]\[e2\] rim made (\d+) \(objects (\d+), meshes \d+; (.*?)\), plane made (\d+) \(draws \d+; (.*?); no-draw frames.*?'
                   r'pre-light made (\d+) \(slots \d+; (.*?)\), sweat made (\d+) \(items \d+; (.*?)\)[ \t]*$', live, re.M)
    e3 = re.search(r'\[scene\]\[maps\]\[e3\] shadow camera (.*?) \(casters sampled (\d+).*?holes this frame (\d+)', live)
    if not (sh and e2 and e3):
        print(f'FAIL  maps case: the [scene][maps] / [e2] / [e3] lines were not found in the census (LiveMapsHook::CensusLine changed?); see {P("viewer.out.txt")}')
        return 1
    rows = [('shadow (map B)', int(sh.group(1)), sh.group(4)), ('circles', int(sh.group(5)), sh.group(6)), ('props map', int(sh.group(7)), sh.group(8)),
            ('rim', int(e2.group(1)), e2.group(3)), ('plane', int(e2.group(4)), e2.group(5)), ('pre-light', int(e2.group(6)), e2.group(7)), ('sweat', int(e2.group(8)), e2.group(9))]
    for name, made, why in rows:
        print(f'      {name:15s} made {made}' + ('' if why == 'ok' else f'; this frame: {why}'))
    print(f'      shadow camera: {e3.group(1)} (casters sampled {e3.group(2)}); maps holes this frame {e3.group(3)}; maps handed over {sh.group(9)}')
    print(f'      {ready.group(0) if ready else "(no [scene][ready] line)"}')
    # "made N" counts every frame of the drawer (the shot's seed frame too); the skip strings are the SHOT frame's (the hook resets them per
    # frame and sets one only when that map was not made): both maps must be made on the frame the shot reads back.
    ok = (int(sh.group(1)) >= 1 and sh.group(4) == 'ok' and int(sh.group(2)) >= 1 and e3.group(1).startswith('FITTED')
          and int(e2.group(1)) >= 1 and e2.group(3) == 'ok')
    p999, block, share, dmax = stats
    print(f'{"PASS" if ok else "FAIL"}  maps case: arena {args.arena} + wrestler {args.wrestler} attire {args.attire} {w}x{h}: shadow made {sh.group(1)} '
          f'(casters {sh.group(2)} objects, camera {e3.group(1)}), rim made {e2.group(1)}; information: own vs rsc_draw (no maps there) p99.9 {p999:.2f}, '
          f'block max {block:.3f}, share d>{ov.TOL_SMALL} {share * 100:.3f} %, max d {dmax}; viewer {secs:.1f} s; pictures in {out}')
    return 0 if ok else 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.path.normpath(os.path.join(HERE, '..', '..')))
    ap.add_argument('--viewer', default='')
    ap.add_argument('--backend', default='rdr_record')
    ap.add_argument('--arena', type=int, default=5)
    ap.add_argument('--wrestler', type=int, default=0, help='S115 V4MAPS: the maps case: this wrestler placed in the ring (see the docstring)')
    ap.add_argument('--attire', type=int, default=0)
    ap.add_argument('--size', default='640x360')
    ap.add_argument('--game', default=os.path.join(MAIN, 'game_data', 'extracted'), help="the player's extracted game files (a landing worktree has none: pass the main checkout's)")
    ap.add_argument('--no-twin', action='store_true', help='S115 V2ROWS: skip the planted twin of the reference (the camera written in the other space)')
    args = ap.parse_args()
    root = os.path.abspath(args.root)
    tools = os.path.join(root, 'out', 'tools')
    viewer = args.viewer or os.path.join(tools, 'wwe2k14_assets_rdr.exe')
    draw = os.path.join(tools, 'rsc_draw.exe')
    game = os.path.abspath(args.game)
    for need in (viewer, draw, game):
        if not os.path.exists(need):
            print(f'FAIL  cannot read its input: {need}')
            return 1
    out = os.path.join(root, 'out', 's115', 'own_scene' + (f'_w{args.wrestler}' if args.wrestler else ''))
    os.makedirs(out, exist_ok=True)
    P = lambda *n: os.path.join(out, *n)
    w, h = (int(x) for x in args.size.split('x'))
    rsc, own, ref = P('viewer.rsc'), P('own.png'), P('rsc_draw.png')
    for p in (rsc, own, ref):
        if os.path.exists(p):
            os.remove(p)

    # 1. the viewer, hidden, on its own backend: the record it writes and the shot it draws of the same scene and camera
    with open(P('viewer.jsonl'), 'w') as f:
        if args.wrestler:   # S115 V4MAPS: selftest.py wrestler_cmds' scene (the idle at frame 30, the spot camera); record and shot take that camera (no preset)
            cmds = ({'cmd': 'load', 'kind': 'arena', 'id': args.arena},
                    {'cmd': 'place', 'wrestler': args.wrestler, 'attire': args.attire, 'spot': 'ring', 'id': 'w1', 'motion': 'idle', 'frame': 30},
                    {'cmd': 'spot_cam', 'actor': 'w1', 'dist': 300, 'side': 25, 'pitch': 8, 'fov': 40},
                    {'cmd': 'record', 'path': rsc, 'w': w, 'h': h},
                    {'cmd': 'shot', 'path': own, 'w': w, 'h': h}, {'cmd': 'quit'})
        else:
            cmds = ({'cmd': 'load', 'kind': 'arena', 'id': args.arena},
                    {'cmd': 'record', 'path': rsc, 'preset': 'ring', 'w': w, 'h': h},
                    {'cmd': 'shot', 'path': own, 'preset': 'ring', 'w': w, 'h': h}, {'cmd': 'quit'})
        for c in cmds:
            f.write(json.dumps(c) + '\n')
    t0 = time.time()
    with open(P('viewer.out.txt'), 'w') as o:
        p = subprocess.run([viewer, '--backend', args.backend, '--game', game, '--script', P('viewer.jsonl'), '--exit', '--hidden'],
                           stdout=o, stderr=subprocess.STDOUT, timeout=900)
    if not (os.path.exists(rsc) and os.path.exists(own)):
        print(f'FAIL  the viewer wrote no record / shot (exit {p.returncode}, {time.time() - t0:.1f} s); see {P("viewer.out.txt")}')
        return 1

    # 2. the offline rig draws the same record
    with open(P('rsc_draw.out.txt'), 'w') as o:
        q = subprocess.run([draw, rsc, '--game', game, '--out', ref, '--size', args.size], stdout=o, stderr=subprocess.STDOUT, timeout=900)
    if q.returncode != 0 or not os.path.exists(ref):
        print(f'FAIL  rsc_draw exit {q.returncode}; see {P("rsc_draw.out.txt")}')
        return 1

    # 3. the comparison at the owned_verdict tolerance
    a = np.asarray(Image.open(own).convert('RGB'))
    if int(a.max()) - int(a.min()) < 16:
        print(f'FAIL  the own shot is one flat colour (min {int(a.min())}, max {int(a.max())}): nothing was drawn')
        return 1
    d = ov.load_diff(own, ref)
    if d is None:
        print(f'FAIL  the pictures differ in size ({own} vs {ref})')
        return 1
    p999 = float(np.percentile(d, 99.9))
    block = ov.block_mean_max(d)
    share = float((d > ov.TOL_SMALL).mean())
    ok = p999 <= ov.TOL_P999 and block <= ov.TOL_BLOCK and share <= ov.TOL_SHARE
    ident = int(d.max()) == 0
    if args.wrestler:   # S115 V4MAPS: the maps case's verdict is the census (rsc_draw draws no maps: the identity is information)
        return maps_case(P, args, w, h, (p999, block, share, int(d.max())), time.time() - t0, out)
    print(f'{"PASS" if ok else "FAIL"}  arena {args.arena} {w}x{h}: own path (LiveSceneDraw::DrawLive of the viewer-written record) vs rsc_draw of the same record: '
          f'{"identical" if ident else f"p99.9 {p999:.2f} (<= {ov.TOL_P999}), block max {block:.3f} (<= {ov.TOL_BLOCK}), share d>{ov.TOL_SMALL} {share * 100:.3f} % (<= {ov.TOL_SHARE * 100:.1f} %), max d {int(d.max())}"}'
          f'; viewer {time.time() - t0:.1f} s; pictures in {out}')
    if not ok:
        Image.fromarray(ov.heat_map(d)).save(P('heat.png'))
        print(f'      heat map: {P("heat.png")}')
    ref_ok = reference_case(P, args, viewer, game, w, h, own)
    return 0 if ok and ref_ok else 1


def reference_case(P, args, viewer, game, w, h, own):
    """S115 V2ROWS round 2 (R8): the own shot against the viewer's own vk shot (no record) of the same arena and camera preset, by arena_selftest's tile check;
    the planted twin (the record's camera in the other space) must fail it. True = PASS."""
    spec = importlib.util.spec_from_file_location('lane6_selftest', os.path.join(HERE, '..', 'scene', 'selftest.py'))
    lane6 = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(lane6)
    look = {'cmd': 'look', 'mode': 'lit', 'shadows': False, 'dof': False, 'fxaa': False, 'bloom': False, 'glare': False, 'gamma': False, 'haze': False}

    def shoot(name, backend, extra=()):
        png = P(name + '.png')
        if os.path.exists(png):
            os.remove(png)
        with open(P(name + '.jsonl'), 'w') as f:
            for c in ((look,) if backend == 'vk' else ()) + ({'cmd': 'load', 'kind': 'arena', 'id': args.arena}, {'cmd': 'shot', 'path': png, 'preset': 'ring', 'w': w, 'h': h}, {'cmd': 'quit'}):
                f.write(json.dumps(c) + '\n')
        with open(P(name + '.out.txt'), 'w') as o:
            subprocess.run([viewer, '--backend', backend, '--game', game, '--script', P(name + '.jsonl'), '--exit', '--hidden'] + list(extra), stdout=o,
                           stderr=subprocess.STDOUT, timeout=900)
        return lane6.read_png(png) if os.path.exists(png) else None

    vk = shoot('vk', 'vk')
    if vk is None:
        print(f'FAIL  reference: the viewer wrote no vk shot; see {P("vk.out.txt")}')
        return False
    t_ok, notes = lane6.compare(vk, lane6.read_png(own))
    print(('PASS' if t_ok else 'FAIL') + '  reference: the own shot vs the viewer\'s own vk shot (no record), tile check: ' + '; '.join(notes))
    if args.no_twin:
        return t_ok
    twin = shoot('own_twin_camera_space', args.backend, ['--plant-camera-space'])
    if twin is None:
        print(f'FAIL  planted twin: the viewer wrote no shot; see {P("own_twin_camera_space.out.txt")}')
        return False
    p_ok, pnotes = lane6.compare(vk, twin)
    print(('PASS' if not p_ok else 'FAIL') + '  planted twin (the record\'s camera written in the other space) fails the reference: ' + '; '.join(pnotes))
    return t_ok and not p_ok


if __name__ == '__main__':
    sys.exit(main())
