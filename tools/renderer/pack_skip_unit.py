#!/usr/bin/env python3
"""S112 TILELINEAR: builds and runs tools\\renderer\\pack_skip_unit.cpp (src\\renderer_game\\pack_skip_core.h: the three repack sites R4 / R5 / R6
whose untile and DXT encode the stream-free build skips; no game, no GPU, 0 game runs), then its planted twins (each, built with
-DWWE2K14_PACK_SKIP_PLANT=N, must exit 1), then the wiring lints:
  - pack_skip.h is included by caw_portrait.h (stream-free only) and caw_portrait.h's sub_82CFA318 hook asks SkipUntile before anything else;
  - sub_82CFD8F0 is hooked once, in pack_skip.h, and runs the original otherwise.
  py -I tools\\renderer\\pack_skip_unit.py [--root DIR]
Exit 0 = pass, 1 = fail."""
import argparse
import os
import subprocess
import sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
PLANTS = {1: 'skips_every_untile', 2: 'misses_first_r4_encode'}


def build_run(root, out, plant):
    exe = os.path.join(out, 'pack_skip_unit%s.exe' % ('_p%d' % plant if plant else ''))
    cmd = [CLANG, '-std=c++20', '-O1', '-Wall'] + (['-DWWE2K14_PACK_SKIP_PLANT=%d' % plant] if plant else []) + ['-o', exe, os.path.join(root, 'tools', 'renderer', 'pack_skip_unit.cpp')]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout + r.stderr)
        return None, 'build failed'
    return subprocess.run([exe], capture_output=True, text=True, timeout=120), None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    out = os.path.join(root, 'out', 'pack_skip_unit')
    os.makedirs(out, exist_ok=True)
    bad = []
    p, err = build_run(root, out, 0)
    if err:
        print('FAIL ' + err)
        return 1
    sys.stdout.write(p.stdout)
    if p.returncode != 0:
        bad.append('unit arms')
    for n, name in PLANTS.items():
        p, err = build_run(root, out, n)
        caught = err is None and p.returncode == 1 and 'FAIL' in p.stdout
        print(('ok   ' if caught else 'FAIL ') + 'planted twin %d (%s) is caught' % (n, name))
        if not caught:
            bad.append('plant %d' % n)
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'compile'))
    from module_text import module_text   # S115 SPLIT-4 review: the sub_82CFA318 hook lives in caw_portrait.hooks.cpp; the module = header + part
    cp = module_text(root, 'src/renderer_game/caw_portrait.h')
    i = cp.index('REX_HOOK_RAW(sub_82CFA318)')
    body = cp[i:cp.index('}', cp.index('__imp__sub_82CFA318(ctx, base);', i))]
    first = body.split('{', 1)[1].strip().splitlines()[0] if '{' in body else ''
    ok = '#include "pack_skip.h"' in cp and 'SkipUntile(uint32_t(ctx.lr))' in first
    print(('ok   ' if ok else 'FAIL ') + "caw_portrait.h includes pack_skip.h and its sub_82CFA318 hook asks SkipUntile first")
    if not ok:
        bad.append('untile wiring')
    n_hooks = 0
    for dp, _, fs in os.walk(os.path.join(root, 'src')):
        for f in fs:
            if f.endswith(('.h', '.cpp', '.inc')):
                n_hooks += open(os.path.join(dp, f), encoding='utf-8', errors='replace').read().count('REX_HOOK_RAW(sub_82CFD8F0)')
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'compile'))
    from module_text import module_text   # S115 SPLIT-3: the hook lives in pack_skip.hooks.cpp; the module = header + part
    ps = module_text(root, 'src/renderer_game/pack_skip.h')
    ok = n_hooks == 1 and 'REX_HOOK_RAW(sub_82CFD8F0)' in ps and '__imp__sub_82CFD8F0(ctx, base);' in ps   # (S115 STREAMRIGS: the stream-free #if guard went with the stream)
    print(('ok   ' if ok else 'FAIL ') + 'sub_82CFD8F0 hooked once (pack_skip.h), original run otherwise')
    if not ok:
        bad.append('encode hook')
    print('pack_skip_unit.py: ' + ('FAIL ' + ', '.join(bad) if bad else 'PASS'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
