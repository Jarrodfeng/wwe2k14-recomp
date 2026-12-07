#!/usr/bin/env python3
"""S115 V3LIGHTPOST (docs\\research\\s115\\V3LIGHTPOST.md; VIEWRDR lane V3): the lit + post case of the Arena Viewer's own path (src\\assets\\view\\scene_writer.h).
The viewer, hidden, on its own record backend, loads a retro arena (28) and a plain one (5) and for each writes its record (`record`: the SceneWriter::Fill its shots
draw) and takes a shot. Each record must carry what the game build's record carries for that arena, read from the player's own files:
  * the post row (section 29): S+0 = 1, the arena preset (misc02_ingame.pac p0/102/0..4, sub_827F19C0): fog S+656 = 1 in both, sepia S+208 = 1 in 28 and 0 in 5, and S+4 = 0
    (the depth of field: the game's per-frame camera controllers, which the viewer does not run);
  * the final 2D rows (section 58): arena 28's VTGE overlay = 6 rows (rect, grain, four corners: record bytes 70 / 200 / 180), arena 5 none;
  * the light rows: the arena's sets by id (section 7, the game's own arena writer: writer_arena.cpp WriteArena) and the clear colour (45). (S115 V3LIGHTPOST review: since
    S115 V2ROWS the arena is the game's slot set, as the game writes it: no whole-model object, so an arena alone carries no model light rows (38); those are a prop's or
    a wrestler's, as before.)
and each shot must be a picture (not one flat colour). The pixels of the post and the overlay are the drawers' (post_pass.cpp, quads2d_draw.cpp), proven by their own rigs.

    py -I tools\\assets\\own_lit_check.py [--root DIR] [--viewer EXE] [--backend rdr_record] [--size 640x360] [--game DIR]

Output in out\\s115\\own_lit\\. Exit 0 PASS, 1 FAIL.
"""
import argparse
import json
import os
import struct
import subprocess
import sys
import time

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
MAIN = os.environ.get('RDR_MAIN_CHECKOUT') or os.path.normpath(os.path.join(HERE, '..', '..'))


def sections(path):
    """{id: (element_size, count, offset)} and the bytes of a scene record (src\\renderer_scene\\scene_record.h: the 40-byte SceneHeader, then 24-byte SectionEntry rows)."""
    with open(path, 'rb') as f:
        b = f.read()
    magic, version, count = struct.unpack_from('<III', b, 0)
    if magic != 0x4E435352 or version != 1:   # S102 T19 F1: the writers expand, so a record on disk is version 1 (scene_record.h kSceneVersion)
        raise ValueError('not a scene record v1: ' + path)
    secs = {}
    for i in range(count):
        sid, es, cnt, off = struct.unpack_from('<IIQQ', b, 40 + 24 * i)
        secs[sid] = (es, cnt, off)
    return secs, b


def check_record(rsc, arena, bad):
    secs, b = sections(rsc)
    n = lambda sid: secs.get(sid, (0, 0, 0))[1]
    if n(29) != 1:
        bad.append('arena %d: %d post rows (section 29), want 1' % (arena, n(29)))
    else:
        off = secs[29][2] + 24   # S's words follow layout, flags, frame (u64), settings_addr, gsf_code
        word = lambda byte_off: struct.unpack_from('<I', b, off + byte_off)[0]
        want = ((0, 1, 'the post module'), (656, 1, 'the fog (p0/102/4)'), (208, 1 if arena == 28 else 0, 'the sepia (p0/102/2)'), (4, 0, 'no depth of field'))
        for byte_off, v, what in want:
            if word(byte_off) != v:
                bad.append('arena %d: S+%d = %d, want %d (%s)' % (arena, byte_off, word(byte_off), v, what))
    rows = 6 if arena == 28 else 0
    if n(58) != rows:
        bad.append('arena %d: %d final 2D rows (section 58), want %d' % (arena, n(58), rows))
    for sid, what in ((7, 'light rows (the arena sets by id)'), (45, 'stage-look rows (the clear colour)')):   # (kScLights = 7, scene_record.h)
        if n(sid) == 0:
            bad.append('arena %d: no %s (section %d)' % (arena, what, sid))
    return 'arena %d: post %d, 2D rows %d, model lights %d, lights %d' % (arena, n(29), n(58), n(38), n(7))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.path.normpath(os.path.join(HERE, '..', '..')))
    ap.add_argument('--viewer', default='')
    ap.add_argument('--backend', default='rdr_record')
    ap.add_argument('--size', default='640x360')
    ap.add_argument('--game', default=os.path.join(MAIN, 'game_data', 'extracted'), help="the player's extracted game files (a landing worktree has none: pass the main checkout's)")
    args = ap.parse_args()
    root = os.path.abspath(args.root)
    viewer = args.viewer or os.path.join(root, 'out', 'tools', 'wwe2k14_assets_rdr.exe')
    game = os.path.abspath(args.game)
    for need in (viewer, game):
        if not os.path.exists(need):
            print(f'FAIL  cannot read its input: {need}')
            return 1
    out = os.path.join(root, 'out', 's115', 'own_lit')
    os.makedirs(out, exist_ok=True)
    P = lambda *n: os.path.join(out, *n)
    w, h = (int(x) for x in args.size.split('x'))
    arenas = (28, 5)
    for a in arenas:
        for p in (P('a%d.rsc' % a), P('a%d.png' % a)):
            if os.path.exists(p):
                os.remove(p)
    cmds = []
    for a in arenas:
        cmds += [{'cmd': 'load', 'kind': 'arena', 'id': a}, {'cmd': 'record', 'path': P('a%d.rsc' % a), 'preset': 'ring', 'w': w, 'h': h},
                 {'cmd': 'shot', 'path': P('a%d.png' % a), 'preset': 'ring', 'w': w, 'h': h}]
    cmds.append({'cmd': 'quit'})
    with open(P('viewer.jsonl'), 'w') as f:
        for c in cmds:
            f.write(json.dumps(c) + '\n')
    t0 = time.time()
    with open(P('viewer.out.txt'), 'w') as o:
        p = subprocess.run([viewer, '--backend', args.backend, '--game', game, '--script', P('viewer.jsonl'), '--exit', '--hidden'], stdout=o, stderr=subprocess.STDOUT, timeout=900)
    bad, said = [], []
    for a in arenas:
        rsc, png = P('a%d.rsc' % a), P('a%d.png' % a)
        if not (os.path.exists(rsc) and os.path.exists(png)):
            bad.append('arena %d: the viewer wrote no record / shot (exit %d); see %s' % (a, p.returncode, P('viewer.out.txt')))
            continue
        said.append(check_record(rsc, a, bad))
        img = np.asarray(Image.open(png).convert('RGB'))
        if int(img.max()) - int(img.min()) < 16:
            bad.append('arena %d: the shot is one flat colour (nothing drawn)' % a)
    print('%s  own lit + post: %s; viewer %.1f s; pictures and records in %s' % ('FAIL' if bad else 'PASS', '; '.join(said), time.time() - t0, out))
    for x in bad:
        print('FAIL  ' + x)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
