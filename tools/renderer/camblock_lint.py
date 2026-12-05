#!/usr/bin/env python3
r"""S112 CAMBLOCK-A: no yBG_ / yProp_ vertex variant reads a camera field (ViewProj, EyePos) from its per-draw block.

  py -I tools\renderer\camblock_lint.py [--registry FILE] [--tables FILE] [--plant opt-out] [--quiet]

The camera of those effects lives in ONE block per view at set 0 binding 2 (tools\renderer\camera_block.py; docs\research\s112\CAMBLOCK.md).
For every vertex variant of every opted effect (src\renderer\shaders\fx\*.fx.json, camera_block.opted) it checks:
  shader    the text compile_shaders ships (wrapped_source with the camera flag compile_effect passes) has no `vc.ViewProj` / `vc.EyePos`
            read and no ViewProj / EyePos member left in a VertexConstants block, and declares CameraConstants
  registry  src\renderer\shaders\spv\fx_registry.h: the variant's kC_ ranges hold none of the registers its fx.json maps to ViewProj /
            EyePos; its kCam_ ranges hold exactly those (offset 0 / 64 in the camera block); its row's camera bits match; no other
            variant has a kCam_ table or camera bits
  tables    src\renderer_scene\fx_tables.h: the variant's field table names neither ViewProj nor EyePos
Exit 1 on any failure (each printed). Planted twins (each must FAIL): --plant opt-out (the shader text built without the camera rewrite, the
build before this lane), and --registry / --tables pointed at headers generated before the lane (tools\renderer\camblock_lint_selftest.py
takes them from git).
"""
import argparse
import glob
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
FX = os.path.join(ROOT, 'src', 'renderer', 'shaders', 'fx')
REGISTRY = os.path.join(ROOT, 'src', 'renderer', 'shaders', 'spv', 'fx_registry.h')
TABLES = os.path.join(ROOT, 'src', 'renderer_scene', 'fx_tables.h')
sys.path.insert(0, HERE)
import camera_block  # noqa: E402

READ = re.compile(r'\bvc\s*\.\s*(ViewProj|EyePos)\b')
VC_BLOCK = re.compile(r'uniform\s+VertexConstants\s*\{(.*?)\}\s*vc\s*;', re.S)
MEMBER = re.compile(r'\b(ViewProj|EyePos)\b')
RANGE = re.compile(r'\{(\d+), (\d+), (\d+), (\d+)\}')


def opted_variants():
    """[(effect, variant spec, ident)] of every opted effect's vertex variants."""
    out = []
    for path in sorted(glob.glob(os.path.join(FX, '*.fx.json'))):
        with open(path, encoding='utf-8') as f:
            spec = json.load(f)
        effect = spec['effect']
        if not camera_block.opted(effect):
            continue
        for v in spec.get('vertex', []):
            out.append((effect, v, f'{effect}_{v["name"]}_vertex'))
    return out


def camera_registers(v):
    """{field: (register, count)} of the camera fields the variant's fx.json feeds."""
    return {c['field']: (int(c['register']), int(c['count'])) for c in v.get('constants', []) if c['field'] in camera_block.CAMERA_FIELDS}


def check_shaders(variants, plant, bad):
    import compile_shaders as cs
    for effect, v, ident in variants:
        path = os.path.join(cs.FX, v.get('source', effect) + '.vert')
        integer = {a['location'] for a in v.get('attributes', []) if a.get('integer')}
        camera = camera_block.opted(effect) and plant != 'opt-out'
        text = cs.wrapped_source(path, 'vert', False, None, integer, defines=v.get('defines', []), camera=camera)
        reads = sorted(set(READ.findall(text)))
        if reads:
            bad.append(f'shader {ident}: reads {", ".join("vc." + r for r in reads)} from its per-draw block')
        for block in VC_BLOCK.findall(text):
            left = sorted(set(MEMBER.findall(block)))
            if left:
                bad.append(f'shader {ident}: VertexConstants still declares {", ".join(left)}')
                break
        if 'uniform CameraConstants' not in text:
            bad.append(f'shader {ident}: no CameraConstants block')


def parse_registry(text):
    """({ident: [(reg, count, offset, blend)]} of kC_, the same of kCam_, {ident: (camera bits, kCam_ pointer, count)} of the variant rows)."""
    kc = {m.group(1): [tuple(int(x) for x in r) for r in RANGE.findall(m.group(2))] for m in re.finditer(r'ConstantRange kC_(\w+)\[\] = \{(.*?)\};', text)}
    kcam = {m.group(1): [tuple(int(x) for x in r) for r in RANGE.findall(m.group(2))] for m in re.finditer(r'ConstantRange kCam_(\w+)\[\] = \{(.*?)\};', text)}
    rows = {}
    start = text.find('Variant kVariants[] = {')
    if start >= 0:
        for m in re.finditer(r'^  \{"(\w+)", (.*)\},?\s*$', text[start:text.find('};', start)], re.M):
            fields = [x.strip() for x in m.group(2).split(',')]
            rows[m.group(1)] = fields
    return kc, kcam, rows


def check_registry(variants, text, bad):
    kc, kcam, rows = parse_registry(text)
    opted = set()
    for effect, v, ident in variants:
        opted.add(ident)
        want = camera_registers(v)
        regs = {(reg + k) for reg, count in want.values() for k in range(count)}
        for reg, count, _off, _blend in kc.get(ident, []):
            hit = sorted(regs & set(range(reg, reg + count)))
            if hit:
                bad.append(f'registry {ident}: kC_ (the per-draw block) maps camera register(s) {hit}')
                break
        cam = kcam.get(ident, [])
        want_rows = sorted((reg, count, camera_block.CAMERA_OFFSETS[f]) for f, (reg, count) in want.items())
        if sorted((r, c, o) for r, c, o, _b in cam) != want_rows:
            bad.append(f'registry {ident}: kCam_ {sorted((r, c, o) for r, c, o, _b in cam)} != the fx.json camera rows {want_rows}')
        row = rows.get(ident)
        if row is None:
            bad.append(f'registry {ident}: no kVariants row')
            continue
        if len(row) < 15:
            bad.append(f'registry {ident}: the kVariants row has no camera columns ({len(row)} fields after the name)')
            continue
        bits, ptr, count = row[-3], row[-2], row[-1]
        if want and (not bits.isdigit() or int(bits) == 0 or ptr != f'kCam_{ident}' or count != str(len(want))):
            bad.append(f'registry {ident}: row camera columns ({bits}, {ptr}, {count}) do not name its kCam_ table')
    for ident, row in rows.items():
        if ident in opted:
            continue
        if ident in kcam or (len(row) >= 15 and row[-3].isdigit() and int(row[-3]) != 0):
            bad.append(f'registry {ident}: a variant outside yBG_ / yProp_ has camera columns')


def check_tables(variants, text, bad):
    fields = {m.group(1): m.group(2) for m in re.finditer(r'Field kF(\d+)\[\] = \{(.*?)\};', text)}
    table = {m.group(1): m.group(2) for m in re.finditer(r'\{"(\w+)", (?:kI\d+|nullptr), \d+, (?:kF(\d+)|nullptr), \d+', text)}
    for _effect, _v, ident in variants:
        if ident not in table:
            bad.append(f'tables {ident}: no row')
            continue
        f = fields.get(table[ident] or '', '')
        left = sorted(set(re.findall(r'\{"(ViewProj|EyePos)", ', f)))
        if left:
            bad.append(f'tables {ident}: the field table still names {", ".join(left)} (the front end would pack it into the per-draw block)')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--registry', default=REGISTRY)
    ap.add_argument('--tables', default=TABLES)
    ap.add_argument('--plant', choices=['opt-out'], default=None)
    ap.add_argument('--quiet', action='store_true')
    args = ap.parse_args()
    variants = opted_variants()
    bad = []
    if not variants:
        bad.append('no opted vertex variant found (camera_block.CAMERA_PREFIXES matches no effect)')
    check_shaders(variants, args.plant, bad)
    with open(args.registry, encoding='utf-8') as f:
        check_registry(variants, f.read(), bad)
    with open(args.tables, encoding='utf-8') as f:
        check_tables(variants, f.read(), bad)
    for line in bad[:40] if args.quiet else bad:
        print('FAIL ' + line)
    kinds = {k: sum(1 for b in bad if b.startswith(k + ' ')) for k in ('shader', 'registry', 'tables')}
    print(f'camblock_lint: {len(variants)} yBG_ / yProp_ vertex variants, {len(bad)} failures (shader {kinds["shader"]}, registry {kinds["registry"]}, '
          f'tables {kinds["tables"]})' + (f' (plant {args.plant})' if args.plant else ''))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
