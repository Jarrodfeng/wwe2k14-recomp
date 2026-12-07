#!/usr/bin/env python3
"""S111 TEXDUMP check: builds tools\\scene\\tex_dump_unit.cpp (src\\renderer_scene\\tex_dump.h: the runtime texture dump's decode / PNG / once-per-name / frame gate), runs it, then its planted twin
(swap_rb must exit 1 and fail decode.channel_order), then the wiring lints (the two hooks, the mat line, the cvar header, the registration).
  py -I tools\\scene\\tex_dump_check.py [--root DIR]
Exit 0 = pass, 1 = fail. 0 game runs."""
import argparse
import os
import subprocess
import sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'


def text(root, rel):
    with open(os.path.join(root, rel), encoding='utf-8') as f:
        return f.read()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    out = os.path.join(root, 'out', 's111', 'texdump')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'tex_dump_unit.exe')
    flags = ['-std=c++20', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-missing-field-initializers', '-g', '-O1', '-D_CRT_SECURE_NO_WARNINGS', '-fuse-ld=lld']
    b = subprocess.run([CLANG] + flags + [os.path.join(root, 'tools', 'scene', 'tex_dump_unit.cpp'), '-o', exe], capture_output=True, text=True, cwd=out)
    if b.returncode:
        print('FAIL: did not compile\n' + b.stdout + b.stderr[-4000:])
        return 1
    for ln in b.stderr.splitlines():
        if 'tex_dump' in ln and 'warning' in ln:
            print('WARN ' + ln)
    r = subprocess.run([exe], capture_output=True, text=True, cwd=out)
    print(r.stdout.strip())
    if r.returncode:
        print('FAIL: the unit failed\n' + r.stderr)
        return 1
    bad = 0
    for plant, check in (('swap_rb', 'decode.channel_order'), ('content_ignored', 'dump.new_picture'), ('no_ignore', 'dump.ignored'), ('no_end', 'dump.all_window'), ('no_cap', 'dump.all_cap'),
                         ('no_cap', 'dump.all_bytes'), ('mat_ungated', 'dump.mat_gate')):
        p = subprocess.run([exe, '--plant', plant], capture_output=True, text=True, cwd=out)
        failed = [ln for ln in p.stdout.splitlines() if ln.startswith('FAIL')]
        caught = p.returncode != 0 and any(check in ln for ln in failed)
        print('twin %-18s %s (%s)' % (plant, 'caught' if caught else 'NOT CAUGHT', check))
        bad += 0 if caught else 1
    fe, rf, cv, app = text(root, 'src/renderer_scene/front_end.cpp'), text(root, 'src/renderer_scene/rf_c_core.cpp'), text(root, 'src/tex_dump_cvars.h'), text(root, 'src/app/app_registrations.cpp')
    rp = text(root, 'src/renderer_scene/rf_props.cpp')
    wires = [('front_end.cpp dumps ours at the bind', 'texdump::Dump("ours", t,' in fe), ('front_end.cpp notes the drawing material', 'texdump::NoteMat(mat.diffuse_name' in fe),
             ('front_end.cpp gates the mat line by its room', 'texdump::WantedMat(mat.diffuse_name)' in fe),
             ('rf_c_core.cpp dumps the game copy after Apply', 'texdump::Dump(texdump::GameListSide(t.name), g,' in rf and rf.find('texdump::Dump(texdump::GameListSide') > rf.find('live::carpaint::Apply(full')),
             ('rf_props.cpp dumps the desk key (game_key)', 'texdump::Dump(texdump::kSideGameKey' in rp),
             # S111 CLAIMCLASH review: from the key set at every new picture, BEFORE the bound-copy lookup: a bind runs only for a new bound copy, and since CARBIND2
             # (key_bind.h) a repaint of the same shape is written into the bound copy in place, with no new bind: a dump inside the bind would keep the first (stock) key
             ('rf_props.cpp dumps the desk key before the bound-copy lookup', 0 <= rp.find('const auto& plate = keys_ask.set;') < rp.find('texdump::Dump(texdump::kSideGameKey')
              < rp.find('auto bit = aux.find(bkey);')),
             ('the cvar header registers the reader', 'g_source.store(&ReadCvars)' in cv and 'wwe2k14_tex_dump_frame' in cv), ('app_registrations.cpp includes the cvar header', 'tex_dump_cvars.h' in app)]
    for what, ok in wires:
        print('wire %-48s %s' % (what, 'ok' if ok else 'MISSING'))
        bad += 0 if ok else 1
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
