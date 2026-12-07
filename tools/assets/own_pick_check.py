#!/usr/bin/env python3
r"""S115 V6PICK (docs\research\s115\V6PICK.md): the Arena Viewer's click-to-inspect on OUR renderer (--backend own: src\renderer_scene\pick_pass.cpp +
src\assets\view\pick_own.cpp) against the old backend's pick (--backend d3d11: src\assets\view\pick.cpp, the behaviour to match).

  py -I tools\assets\own_pick_check.py [--exe out\tools\wwe2k14_assets_rdr.exe] [--game DIR] [--arena 5]

Two hidden viewer launches (no window, no game): arena 5 from the ring camera at 640x360, the `pick` command at a 7 x 5 grid of pixels, once per backend.
A pixel is a known mesh under a known pixel: the d3d11 backend's answer (model, mesh, instance) is the reference, and the own backend must give the same.
PASS when at least 20 reference pixels hit a part and at least 90 % of all pixels agree (a pixel on a part's edge may round to the neighbour).
The planted twin, on the same launch: the own backend's answers at the vertically mirrored pixels (x, h - 1 - y), i.e. an ID pass drawn upside down (the
renderer's y flip lost, the S111 FLASHCHAIN class) must FAIL the same comparison; if it passes, the check is blind and the run fails.
Exit 0 = pass, 1 = fail, 2 = setup (no exe / no game files)."""
import argparse
import json
import os
import subprocess
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
W, H = 640, 360
XS = [80, 160, 240, 320, 400, 480, 560]
YS = [60, 120, 180, 240, 300]


def game_default():
    for base in (os.environ.get('RDR_MAIN_CHECKOUT'), ROOT, os.path.normpath(os.path.join(ROOT, '..', '..', '..'))):
        if base and os.path.isdir(os.path.join(base, 'game_data', 'extracted')):
            return os.path.join(base, 'game_data', 'extracted')
    return os.path.join(ROOT, 'game_data', 'extracted')


def run(exe, backend, game, arena, outdir, points):
    script = os.path.join(outdir, f'pick_{backend}.jsonl')
    cmds = [{'cmd': 'look', 'mode': 'lit', 'shadows': False, 'dof': False, 'fxaa': False, 'bloom': False, 'glare': False, 'gamma': False, 'haze': False},
            {'cmd': 'load', 'kind': 'arena', 'id': arena},
            {'cmd': 'camera', 'preset': 'ring'}]
    cmds += [{'cmd': 'pick', 'x': x, 'y': y, 'w': W, 'h': H} for x, y in points]
    cmds.append({'cmd': 'quit'})
    with open(script, 'w') as f:
        for c in cmds:
            f.write(json.dumps(c) + '\n')
    out_path = os.path.join(outdir, f'pick_{backend}.out.txt')
    with open(out_path, 'w') as out, open(os.path.join(outdir, f'pick_{backend}.err.txt'), 'w') as err:
        p = subprocess.run([exe, '--backend', backend, '--game', game, '--script', script, '--exit', '--hidden'], stdout=out, stderr=err, timeout=600)
    answers = {}
    with open(out_path, encoding='utf-8', errors='replace') as f:
        for line in f:
            line = line.strip()
            if not line.startswith('{'):
                continue
            try:
                r = json.loads(line)
            except ValueError:
                continue
            if 'x' in r and 'y' in r and 'w' in r:
                hit = r.get('hit') if isinstance(r.get('hit'), dict) else r
                answers[(int(r['x']), int(r['y']))] = (hit.get('model', -1), hit.get('mesh', -1), hit.get('instance', 0)) if r.get('valid', True) else (-1, -1, 0)
    return p.returncode, answers


def compare(ref, got, pairs):
    """pairs: (reference point, answer point). Returns (hits in the reference, agreeing points, points compared)."""
    hits = agree = n = 0
    for rp, gp in pairs:
        if rp not in ref or gp not in got:
            continue
        n += 1
        hits += ref[rp][0] >= 0
        agree += ref[rp] == got[gp]
    return hits, agree, n


def judge(hits, agree, n):
    return n > 0 and hits >= 20 and agree >= 0.9 * n


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--exe', default=os.path.join(ROOT, 'out', 'tools', 'wwe2k14_assets_rdr.exe'))
    ap.add_argument('--game', default=game_default())
    ap.add_argument('--arena', type=int, default=5)
    a = ap.parse_args()
    if not os.path.isfile(a.exe) or not os.path.isdir(a.game):
        print(f'own_pick_check: setup: exe {a.exe} or game files {a.game} missing (build: pwsh -NoProfile -File tools\\assets\\build_viewer_rdr_unit.ps1)')
        return 2
    outdir = os.path.join(ROOT, 'out', 's115', 'v6pick')
    os.makedirs(outdir, exist_ok=True)
    grid = [(x, y) for y in YS for x in XS]
    mirrored = [(x, H - 1 - y) for x, y in grid]
    code_ref, ref = run(a.exe, 'd3d11', a.game, a.arena, outdir, grid)
    code_own, own = run(a.exe, 'own', a.game, a.arena, outdir, grid + [p for p in mirrored if p not in grid])
    print(f'reference (d3d11) exit {code_ref}, {len(ref)} answers; own exit {code_own}, {len(own)} answers ({outdir})')
    for (x, y) in grid:
        print(f'  ({x:3d},{y:3d}) d3d11 {ref.get((x, y))}  own {own.get((x, y))}')
    hits, agree, n = compare(ref, own, [(p, p) for p in grid])
    ok = judge(hits, agree, n) and code_ref == 0 and code_own == 0
    print(f'own vs d3d11: {agree}/{n} agree, {hits} reference hits -> {"PASS" if ok else "FAIL"}')
    th, ta, tn = compare(ref, own, list(zip(grid, mirrored)))
    caught = not judge(th, ta, tn)
    print(f'planted twin (the ID pass upside down: own at (x, h-1-y)): {ta}/{tn} agree -> {"caught" if caught else "NOT CAUGHT (the check is blind)"}')
    good = ok and caught
    print('selftest: ' + ('PASS' if good else 'FAIL'))
    return 0 if good else 1


if __name__ == '__main__':
    sys.exit(main())
