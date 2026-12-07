#!/usr/bin/env python3
"""S112 PLATEEVID check: builds tools\\scene\\prop_draw_census_unit.cpp (src\\renderer_scene\\prop_draw_census.h: the [scene][prop_draw] line of an event-prop draw and the event prop's
live key dump), runs it, then its planted twins (each must exit 1 and fail its named check), then the wiring lints (the four hooks, in the order the census needs).
  py -I tools\\scene\\prop_draw_census_check.py [--root DIR]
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
    out = os.path.join(root, 'out', 's112', 'prop_census')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'prop_draw_census_unit.exe')
    flags = ['-std=c++20', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-missing-field-initializers', '-g', '-O1', '-D_CRT_SECURE_NO_WARNINGS', '-fuse-ld=lld']
    b = subprocess.run([CLANG] + flags + [os.path.join(root, 'tools', 'scene', 'prop_draw_census_unit.cpp'), '-o', exe], capture_output=True, text=True, cwd=out)
    if b.returncode:
        print('FAIL: did not compile\n' + b.stdout + b.stderr[-4000:])
        return 1
    for ln in b.stderr.splitlines():
        if 'prop_draw_census' in ln and 'warning' in ln:
            print('WARN ' + ln)
    r = subprocess.run([exe], capture_output=True, text=True, cwd=out)
    print(r.stdout.strip())
    if r.returncode:
        print('FAIL: the unit failed\n' + r.stderr)
        return 1
    bad = 0
    for plant, check in (('change_blind', 'census.on_change'), ('dump_unnamed', 'census.dump_named'), ('uv_first_vertex', 'census.uv'), ('ungated', 'census.off_no_work')):
        p = subprocess.run([exe, '--plant', plant], capture_output=True, text=True, cwd=out)
        failed = [ln for ln in p.stdout.splitlines() if ln.startswith('FAIL')]
        caught = p.returncode != 0 and any(check in ln for ln in failed)
        print('twin %-18s %s (%s)' % (plant, 'caught' if caught else 'NOT CAUGHT', check))
        bad += 0 if caught else 1
    fe, rp = text(root, 'src/renderer_scene/front_end.cpp'), text(root, 'src/renderer_scene/rf_props.cpp')
    la, tdh = text(root, 'src/renderer_scene/live_assets.cpp'), text(root, 'src/renderer_scene/tex_dump.h')
    pch, cv, app = text(root, 'src/renderer_scene/prop_draw_census.h'), text(root, 'src/prop_census_cvars.h'), text(root, 'src/app/app_registrations.cpp')
    cvs = ''.join(text(root, 'src/cvars/' + f) for f in sorted(os.listdir(os.path.join(root, 'src', 'cvars'))) if f.endswith('.cpp'))
    wires = [
        ('live_assets.cpp notes the PACH', 'prop_census::NotePach(pid, pach)' in la),
        # the key dump reads the key set itself before the bound-copy lookup (a bind runs only for a new bound copy), as the desk's (tex_dump_check.py)
        ('rf_props.cpp dumps the event key before the bound-copy lookup', 0 <= rp.find('const auto& plate = keys_ask.set;') < rp.find('prop_census::DumpKeys(') < rp.find('auto bit = aux.find(bkey);')),
        ('rf_props.cpp notes the model after it is made', 0 <= rp.find('id = ctx.models.PosedModel(pool, inst') < rp.find('prop_census::NoteModel(id, pool,')),
        # the line is formatted from the FINAL draw state: after the blend / test / textures are set, before the draw is submitted
        ('front_end.cpp writes the line from the final state', 0 <= fe.find('state.blend[0].dst_color = it.blend == 2') < fe.find('op.instances = 1;') < fe.find('prop_census::Line(pd, pl)') < fe.find('fb.Draw(op, group);')),
        ('front_end.cpp gates the line on the weapon group', 'uint32_t(m.group) == uint32_t(rdr::kGrpWeapon) && !in_seed_ && prop_census::Active()' in fe),
        ('tex_dump.h Dump hands back the file name', 'std::string* file_out = nullptr' in tdh and '*file_out = png.filename().string();' in tdh),
        # diagnostics cost nothing by default: every entry point returns on the switch first (the unit's census.off_no_work drives it)
        ('NotePach / NoteModel return on the switch first', pch.count('if (!Enabled() && g_plant != 4) return;') == 1 and 'if (asset < 0 || (!Enabled() && g_plant != 4)) return;' in pch),
        ('Active (the front end gate, Line) reads the switch', 'inline bool Active() { return Enabled() &&' in pch),
        ('the switch defaults off', 'REXCVAR_DEFINE_BOOL(wwe2k14_prop_census, false,' in cvs + cv and 'g_source.store(&ReadCvar)' in cv),
        ('app_registrations.cpp includes the switch header', '#include "prop_census_cvars.h"' in app),
    ]
    for what, ok in wires:
        print('wire %-56s %s' % (what, 'ok' if ok else 'MISSING'))
        bad += 0 if ok else 1
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
