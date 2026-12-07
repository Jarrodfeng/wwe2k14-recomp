#!/usr/bin/env python3
"""S115 V4MAPS review: the planted twins of own_scene_check.py's maps case (maps_case), no viewer and no game files. Each case writes a
viewer.out.txt holding an "[own] census:" line built from LiveMapsHook::CensusLine's own format strings (live_maps.cpp) and runs maps_case
on it: the good census must PASS, and every census whose shot frame made no wrestlers' shadow map (SHADOWS off, no caster resident, a map
made only on the seed frame), no rim map, or a camera that is not the fit, must FAIL.

    py -I tools\\assets\\own_scene_maps_selftest.py      (exit 0 = every case gave its expected verdict)
"""
import contextlib
import io
import os
import sys
import tempfile
import types

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import own_scene_check as osc   # noqa: E402

PRELIGHT = ("the five light rows of each slot: the slot -> light set pick (10010, the first character's set, 10, the pairs (11,1) (14,2) (12,3) (13,4)) is in the "
            "manager row's set ids, the main camera's rotation is the record's camera, but the row FORMULA inside sub_827EBA00 is undecoded [U] (S103 E4: LIVE_MAPS.md)")
CIRCLES = "the record has no circle mesh (kScCircleMesh: written inside the circle pass; a reader at its source is lane A3's)"


def maps_lines(shadow_made, casters, shadow_skip, rim_made, rim_skip, camera, holes):
    """The three [scene][maps] lines as LiveMapsHook::CensusLine prints them (its snprintf formats, field for field)."""
    b = (f"[scene][maps] frames 2 (inputs missing in 0), shadow made {shadow_made} (casters {casters} objects / {casters * 9} meshes; skipped no model 0, hidden 0, "
         f"not a character 0; {shadow_skip or 'ok'}), circles made 0 (drawn 0, rejected 0, incomplete 0; {CIRCLES}), props made 0 (holes 2, props_light_degenerate 0; "
         f"{CIRCLES}), maps handed over {2 if shadow_made else 0}, guest casters 0; E2: see the second line")
    e = (f"\n[scene][maps][e2] rim made {rim_made} (objects {casters}, meshes {casters * 9}; {rim_skip or 'ok'}), plane made 0 (draws 0; inputs missing: the record carries "
         f"no plane frame (kScPlaneFrames); no-draw frames 0; blank-plane frames 0, passes skipped 0; no-caster frames 0; chain-failed frames 0; mask passes 0, of them "
         f"empty 0; seen 2), pre-light made 0 (slots 0; {PRELIGHT}), sweat made 0 (items 0; ok)")
    f = f"\n[scene][maps][e3] shadow camera {camera} (casters sampled 120, radius 95, squeeze 210), holes this frame {holes}"
    return b + e + f + "\n[scene][maps][l7] chains: shadow filtered 2 (passes 4), rim filtered 2 (passes 2); key light rotated 0 times, with |hl_dir.x| > 1e-3: 0"


def census(live):
    mirror = maps_lines(1, 1, '', 1, '', 'FITTED by shadow_fit.h', 3)   # the mirror's hooks: a good census that must never be read for the live path
    return ("[own] shot 640x360: [scene][ready] frame 2: 14 classes ready, holes 0\n"
            "[own] census: [scene][draw] mirror sheets 0 (failed 0); live frames 2 ... [scene][hooks] order game, frames 2; " + live +
            " mirror: [scene][hooks] order game, frames 0; " + mirror + "\n")


FIT = 'FITTED by shadow_fit.h'
CASES = [   # (name, live maps lines, expected exit)
    ('good: shadow + rim made this frame, fitted camera', maps_lines(2, 1, '', 2, '', FIT, 3), 0),
    ('SHADOWS off', maps_lines(0, 0, "SHADOWS off (the player's setting)", 2, '', 'none', 4), 1),
    ('no caster resident', maps_lines(0, 0, 'no caster is resident to measure (the models are not loaded yet)', 0,
                                      'no caster is resident to measure (the models are not loaded yet)', 'none', 5), 1),
    ('shadow made on the seed frame only (the shot frame drew no caster mesh)', maps_lines(1, 1, 'no caster meshes drawn', 2, '', FIT, 4), 1),
    ('rim made on the seed frame only', maps_lines(2, 1, '', 1, "the casters' depth range along the main camera is empty", FIT, 4), 1),
    ("camera from the game's caster state, not the fit", maps_lines(2, 1, '', 2, '', "from the game's caster state", 3), 1),
    ('no census line at all', None, 1),
]


def main():
    bad = 0
    args = types.SimpleNamespace(arena=5, wrestler=156, attire=0)
    with tempfile.TemporaryDirectory() as d:
        P = lambda *n: os.path.join(d, *n)
        for name, live, want in CASES:
            with open(P('viewer.out.txt'), 'w', encoding='utf-8') as f:
                f.write(census(live) if live is not None else '[own] shot 640x360: [scene][ready] frame 2\n')
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                got = osc.maps_case(P, args, 640, 360, (1.0, 0.5, 0.001, 40), 1.0, d)
            ok = got == want
            bad += not ok
            print(f'{"ok  " if ok else "BAD "} {name}: maps_case exit {got} (want {want})')
            if not ok:
                print('      ' + buf.getvalue().replace('\n', '\n      '))
    print(f'{"PASS" if not bad else "FAIL"}  own_scene_check maps case: {len(CASES) - bad} of {len(CASES)} planted cases gave their verdict')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
