#!/usr/bin/env python3
"""S112 CAALOGO check: builds tools\\scene\\caa_overlay_unit.cpp (the Create-an-Arena placement overlay store: src\\scene_live\\caa_overlay.h), runs it, then its planted twins (each must exit 1
and fail its NAMED check), then the wiring lints (the latch reads it, the car.pac table is published, the front end draws a switched part with it).
S112 CAALOGO2: + the ring / desk parts, the read rule's +392 arm (read_rule.h ArrayOf, its twin), and the side path's removal (front_end.cpp holds no `caa_ask`). 0 game runs, no SDK.
  py -I tools\\scene\\caa_overlay_check.py [--root DIR]
Exit 0 = pass, 1 = fail."""
import argparse
import os
import subprocess
import sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
PLANTS = {'switch_ignored': 'flags.switched_slots', 'next_buffer': 'overlay.bound_buffer', 'gen_ignored': 'overlay.reread_after_two_encodes', 'all_slots': 'flags.only_switch_slots',
          'ring_ignored': 'flags.ring_keys', 'desk_ignored': 'flags.desk_top', 'overlay_over_selector': 'rule.selector_wins', 'bind_ignored': 'flash.default_until_raster',
          'skip_noted': 'flash.skipped_raster_no_note'}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    out = os.path.join(root, 'out', 's112', 'caalogo')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'caa_overlay_unit.exe')
    src = os.path.join(root, 'tools', 'scene', 'caa_overlay_unit.cpp')
    flags = ['-std=c++20', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-missing-field-initializers', '-Wno-unused-function', '-Wno-deprecated-declarations', '-Wno-unused-but-set-variable', '-g', '-O1',
             '-D_CRT_SECURE_NO_WARNINGS', '-fuse-ld=lld']
    b = subprocess.run([CLANG] + flags + [src, '-o', exe], capture_output=True, text=True, cwd=out)
    if b.returncode:
        print('FAIL: did not compile\n' + b.stdout + b.stderr)
        return 1
    r = subprocess.run([exe], capture_output=True, text=True, cwd=out)
    print(r.stdout.strip())
    if r.returncode:
        print('FAIL: the unit test failed\n' + r.stderr)
        return 1
    bad = 0
    for plant, name in PLANTS.items():
        p = subprocess.run([exe, '--plant', plant], capture_output=True, text=True, cwd=out)
        failed = [ln for ln in p.stdout.splitlines() if ln.startswith('FAIL')]
        ok = p.returncode != 0 and any(name in ln for ln in failed)
        print('twin %-22s %s (%s)' % (plant, 'caught' if ok else 'NOT CAUGHT', name))
        bad += 0 if ok else 1

    def text(rel):
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'compile'))
        from module_text import part_text   # S115 SPLIT-3: a header's hooks live in <stem>.hooks.cpp; the module = header + part
        with open(os.path.join(root, rel), encoding='utf-8') as f:
            return f.read() + part_text(root, rel)
    need = [
        ('src/scene_live/stage_fx_contrib.h', 'caaoverlay::OnLatch(f.vis.stage, read_)', 'the latch reads the placement overlay of a created arena\'s stage'),
        ('src/scene_live/stage_fx_contrib.h', 'caaoverlay::Leave()', 'a stage that is not a created arena leaves nothing switched'),
        ('src/renderer_scene/effect_table_build.h', 'PublishCaaEffectTable(', 'the car.pac /CART/CSS table is published'),
        ('src/renderer_scene/front_end.cpp', 'read_rule::CaaEffectTableNow()', 'a switched part picks its row from the car.pac table'),
        ('src/renderer_scene/front_end.cpp', 'live::caaoverlay::PartOf(', 'the draw asks the store which parts are switched'),
        ('src/renderer_scene/front_end.cpp', 'read_rule::ArrayOf(sel, caa_slot)', 'the read rule chooses the array in the game\'s order (selector, then the switch)'),
        ('src/renderer_scene/front_end.cpp', 'r.shadow_used, r.array == 392)', 'the read rule\'s pair of the car.pac array may bind slot 14'),
        ('src/renderer_scene/front_end.cpp', 'b->cube_slot[slotn] = 6', 'slot 14 of a switched bind is the overlay picture, set at the draw'),
        ('src/renderer_scene/front_end.cpp', 'MainWeaponOfLabel(model.label)', 'a desk-top model knows its weapon id'),
        ('src/scene_live/caa_overlay_hooks.h', 'REX_HOOK_RAW(sub_822B79B8)', 'S112 CAAFLASH: the raster\'s fetch-14 bind is noted'),
        ('src/scene_live/caa_overlay_hooks.h', 'REX_HOOK_RAW(sub_822B5298)', 'S112 CAAFLASH: the close\'s default bind is noted'),
        ('src/scene_live/caa_overlay_hooks.h', 'co::OnRaster(enc, before, ', 'S112 CAAFLASH review: the raster hook notes through the tested rule (caa_overlay.h OnRaster)'),
        ('CMakeLists.txt', 'src/scene_live/caa_overlay_hooks.hooks.cpp', 'S112 CAAFLASH: the bind hooks are compiled (one unit; S115 S3: its part is a unit of the game)'),
    ]
    for rel, needle, what in need:
        if needle not in text(rel):
            print('FAIL: lint: %s (%s: %s missing)' % (what, rel, needle))
            bad += 1
    gone = [
        ('src/renderer_scene/front_end.cpp', 'caa_ask', 'the side path that turned the read rule off for a switched stage slot is gone'),
    ]
    for rel, needle, what in gone:
        if needle in text(rel):
            print('FAIL: lint: %s (%s still holds %s)' % (what, rel, needle))
            bad += 1
    # S112 CAALOGO2 review: sites that must exist N times (one rule, every bind that needs it)
    count = [
        ('src/renderer_scene/front_end.cpp', 'CaaOverlayTestsAlpha(mat, ', 2,
         'both caa binds (BindMaterial, BindRule) test a card whose diffuse has clear texels: the overlay fragment outputs max(diffuse, picture) alpha (out_alpha 0), so GameTestsAlpha does not'),
        ('src/renderer_scene/front_end.cpp', 'read_rule::ArrayOf(read_rule::Selector(', 1,
         'a switched stage slot whose read-rule pick fails takes the caa bind when the game\'s chooser takes +392 for it (selector 0), never the plain bind'),
    ]
    for rel, needle, n, what in count:
        have = text(rel).count(needle)
        if have < n:
            print('FAIL: lint: %s (%s: %s found %d times, want %d)' % (what, rel, needle, have, n))
            bad += 1
    print('RESULT', 'OK' if bad == 0 else 'FAIL')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
