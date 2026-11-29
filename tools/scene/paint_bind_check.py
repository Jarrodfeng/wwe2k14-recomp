#!/usr/bin/env python3
"""S111 lane CARBIND check: builds tools\\scene\\paint_bind_unit.cpp (a created arena's repaint goes into the built set's images in place: src\\renderer_scene\\paint_bind.h), runs it, then its
planted twins (each must exit 1 and fail its NAMED check), then the wiring lints (the identity in the set's signature, the in-place sync on the matching signature, the slots noted at Register,
the front end's in-place BC upload). 0 game runs, no SDK.
  py -I tools\\scene\\paint_bind_check.py [--root DIR]
Exit 0 = pass, 1 = fail."""
import argparse
import os
import subprocess
import sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
PLANTS = {'texels_in_identity': 'identity.same_shape_repaint', 'alpha_ignored': 'identity.alpha_moves', 'send_unchanged': 'push.only_changed_pictures', 'shape_ignored': 'identity.shape_moves',
          'ring_gen_kept': 'ring.stored_refreshed_gen_moved'}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    out = os.path.join(root, 'out', 's111', 'carbind')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'paint_bind_unit.exe')
    src = os.path.join(root, 'tools', 'scene', 'paint_bind_unit.cpp')
    flags = ['-std=c++20', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-missing-field-initializers', '-Wno-unused-function', '-Wno-deprecated-declarations', '-Wno-unused-but-set-variable', '-g', '-O1',
             '-D_CRT_SECURE_NO_WARNINGS', '-fuse-ld=lld']
    b = subprocess.run([CLANG] + flags + [src, '-o', exe], capture_output=True, text=True, cwd=out)
    if b.returncode:
        print('FAIL: did not compile\n' + b.stdout + b.stderr)
        return 1
    for ln in b.stderr.splitlines():
        if 'paint_bind' in ln and 'warning' in ln:
            print('WARN ' + ln)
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
        print('twin %-19s %s (%s)' % (plant, 'caught' if ok else 'NOT CAUGHT', name))
        bad += 0 if ok else 1

    def text(rel):
        with open(os.path.join(root, rel), encoding='utf-8') as f:
            return f.read()
    need = [
        ('src/renderer_scene/rf_c_core.cpp', 'h = Fnv(h, paintbind::Identity(*car_paint))', 'the set signature holds the paint identity (shape + alpha), not the texels'),
        ('src/renderer_scene/rf_c_core.cpp', 'paintbind::Sync(ctx.models.front_end(), *st.set, *car_paint, &sent)', 'a matching signature sends the repaint into the built images in place'),
        ('src/renderer_scene/rf_ring.cpp', 'RingStateFor(ctx.models, as->key, as->paint.ring_gen,', 'every cache poses its ring again after a repaint of the ring pieces (CARBIND review)'),
        ('src/renderer_scene/rf_ring.cpp', '->paint_gen != paint_gen', 'RingStateFor starts a cache afresh when the set\'s ring_gen moved'),
        ('src/renderer_scene/rf_c_core.cpp', 'paint->Note(fm.model, m)', 'Register notes which textures of each model hold a picture of the stage list'),
        ('src/renderer_scene/rf_c_core.cpp', 'as->paint.Begin(car_paint)', 'the build starts the slots from its own snapshot'),
        ('src/renderer_scene/rf_c_core.cpp', 'as->paint.Built()', 'the build drops its snapshot once the set is made'),
        ('src/renderer_scene/rf_c.h', 'paintbind::Bound paint;', 'the slots live and die with the arena set'),
        ('src/renderer_scene/front_end.cpp', 'bool FrontEnd::UpdateTextureBlocks(', 'the front end uploads a same-shape BC picture in place'),
    ]
    for rel, needle, what in need:
        if needle not in text(rel):
            print('FAIL: lint: %s (%s: %s missing)' % (what, rel, needle))
            bad += 1
    core = text('src/renderer_scene/rf_c_core.cpp')
    calls = [ln for ln in core.splitlines() if 'Register(ctx,' in ln]
    unnoted = [ln.strip()[:100] for ln in calls if '&as->paint' not in ln]
    if not calls or unnoted:
        print('FAIL: lint: every Register(ctx, ...) call of an arena set passes &as->paint (%d calls, not passing: %s)' % (len(calls), unnoted))
        bad += 1
    print('RESULT', 'OK' if bad == 0 else 'FAIL')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
