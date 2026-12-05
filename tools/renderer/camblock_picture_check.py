#!/usr/bin/env python3
r"""S112 CAMBLOCK-A proof (offline, 0 game runs, no window): the pictures before and after the camera block are byte-identical.

  py -I tools\renderer\camblock_picture_check.py --before DIR [--after-rplay EXE] [--after-rig EXE] [--out DIR] [--quick]

DIR holds rplay.exe and frame_rig.exe built from the commit BEFORE the lane (tools\renderer\build.ps1 -NoShaders, tools\scene\build_rig.ps1, then
copied); the after side defaults to this worktree's out\renderer\dev\rplay.exe and out\tools\frame_rig.exe. Both read the same inputs in place from
the MAIN checkout (captures, game files), never copied.
  stream  rplay (the binder: stream, replace and thin paths; the yBG_ / yProp_ arena draws pack their camera block from the game's rows):
          the presented picture after chosen frames of the stream captures below, --validation 1; every PNG compared pixel for pixel.
  scene   frame_rig (FrontEnd::Record: the scene front end packs its own blocks; the frame camera's block once per Record): a scene record of each
          capture below drawn alone (--synth-camera, 960x540); every PNG it writes compared pixel for pixel.
Any differing pixel, a missing picture or a tool that fails is a FAIL. Exit 0 = every picture identical.
"""
import argparse
import glob
import os
import re
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
STREAM = [('s100_match300', 3, [1, 2]), ('brock_s15', 16, [4, 15]), ('s100_heenan_build', 100, [20, 99])]
SCENE = [('brock_losswin_rt', [30, 180]), ('a04_entrance', [60]), ('a08_match', None), ('a55_entrance', None), ('d02_match', None)]


def main_checkout():
    try:
        common = subprocess.run(['git', '-C', ROOT, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True, timeout=20).stdout.strip()
        if common:
            return os.path.dirname(common)
    except Exception:
        pass
    return ROOT


def run(cmd, timeout=1500):
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    return p.returncode, p.stdout + p.stderr


def same_pixels(a, b):
    if not os.path.exists(a) or not os.path.exists(b):
        return None
    ia, ib = np.asarray(Image.open(a).convert('RGBA')), np.asarray(Image.open(b).convert('RGBA'))
    if ia.shape != ib.shape:
        return -1
    return int(np.count_nonzero(np.any(ia != ib, axis=-1)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--before', required=True)
    ap.add_argument('--after-rplay', default=os.path.join(ROOT, 'out', 'renderer', 'dev', 'rplay.exe'))
    ap.add_argument('--after-rig', default=os.path.join(ROOT, 'out', 'tools', 'frame_rig.exe'))
    ap.add_argument('--out', default=os.path.join(ROOT, 'out', 's112', 'camblock_pictures'))
    ap.add_argument('--quick', action='store_true')
    a = ap.parse_args()
    main_root = main_checkout()
    caps = os.path.join(main_root, 'out', 'captures')
    game = os.path.join(main_root, 'game_data', 'extracted')
    sides = {'before': (os.path.join(a.before, 'rplay.exe'), os.path.join(a.before, 'frame_rig.exe')), 'after': (a.after_rplay, a.after_rig)}
    for side, (rp, rig) in sides.items():
        for exe in (rp, rig):
            if not os.path.exists(exe):
                print(f'FAIL {side}: {exe} is missing')
                return 1
    if not os.path.isdir(game):
        print(f'FAIL no game files at {game}')
        return 1
    bad, compared = 0, 0
    for name, frames, shots in (STREAM[:1] if a.quick else STREAM):
        cap = os.path.join(caps, name)
        if not os.path.isdir(cap):
            print(f'FAIL stream {name}: no capture at {cap}')
            bad += 1
            continue
        dirs = {}
        for side, (rp, _rig) in sides.items():
            d = os.path.join(a.out, 'stream', name, side)
            os.makedirs(d, exist_ok=True)
            rc, text = run([rp, '--capture', cap, '--validation', '1', '--frames', str(frames), '--shot-dir', d, '--shots', ','.join(map(str, shots))])
            vm = re.findall(r'validation[^\n]*?(\d+) (?:errors|messages)', text)
            print(f'stream {name} {side}: exit {rc}' + (f'; validation line: {vm[-1]}' if vm else ''))
            if rc != 0:
                print(text[-1500:])
                bad += 1
            dirs[side] = d
        for s in shots:
            f = f'frame_{s:04d}.png'
            diff = same_pixels(os.path.join(dirs['before'], f), os.path.join(dirs['after'], f))
            compared += 1
            ok = diff == 0
            print(f'  {"PASS" if ok else "FAIL"} stream {name} {f}: ' + ('identical' if ok else 'missing' if diff is None else 'size differs' if diff < 0 else f'{diff} pixels differ'))
            bad += 0 if ok else 1
    for name, frames in (SCENE[:1] if a.quick else SCENE):
        scene = os.path.join(caps, name, 'scene')
        records = sorted(glob.glob(os.path.join(scene, 'frame_*.rsc')))
        if not records:
            print(f'FAIL scene {name}: no records under {scene}')
            bad += 1
            continue
        if frames is None:   # the middle record
            pick = [records[len(records) // 2]]
        else:
            pick = [os.path.join(scene, 'frame_%06d.rsc' % n) for n in frames]
        for rec in pick:
            tag = os.path.splitext(os.path.basename(rec))[0]
            outs = {}
            for side, (_rp, rig) in sides.items():
                d = os.path.join(a.out, 'scene', name, side)
                os.makedirs(d, exist_ok=True)
                for old in glob.glob(os.path.join(d, tag + '*.png')):
                    os.remove(old)
                rc, text = run([rig, '--synth-camera', '--game', game, '--size', '960x540', '--record', rec, '--prefix', os.path.join(d, tag)])
                print(f'scene {name} {tag} {side}: exit {rc}')
                if rc != 0:
                    print(text[-1500:])
                    bad += 1
                outs[side] = d
            names = sorted(os.path.basename(p) for p in glob.glob(os.path.join(outs['before'], tag + '*.png')))
            after_names = sorted(os.path.basename(p) for p in glob.glob(os.path.join(outs['after'], tag + '*.png')))
            if not names or names != after_names:
                print(f'  FAIL scene {name} {tag}: pictures written differ (before {len(names)}, after {len(after_names)})')
                bad += 1
                continue
            differing = []
            for f in names:
                diff = same_pixels(os.path.join(outs['before'], f), os.path.join(outs['after'], f))
                compared += 1
                if diff != 0:
                    differing.append(f'{f}: {diff}')
            print(f'  {"PASS" if not differing else "FAIL"} scene {name} {tag}: {len(names)} pictures, ' + ('all identical' if not differing else 'differ: ' + '; '.join(differing[:6])))
            bad += 1 if differing else 0
    print(f'camblock_picture_check: {compared} pictures compared, {bad} failures -> ' + ('PASS' if not bad and compared else 'FAIL'))
    return 0 if not bad and compared else 1


if __name__ == '__main__':
    sys.exit(main())
