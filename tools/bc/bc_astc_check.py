#!/usr/bin/env python3
"""S112 lane BCASTC: the offline proof of the BC -> ASTC 4x4 conversion (0 game runs, no game files, no GPU).

  py -I tools\\bc\\bc_astc_check.py [--root DIR] [--keep] [--mesa DIR]

src\\renderer\\bc_astc.h re-encodes BC1 / BC2 / BC3 blocks as ASTC 4x4 at upload on a device that samples ASTC but not BC (Mali, Xclipse, Adreno 6xx,
PowerVR). The decoder that checks it must not be ours: Mesa's ASTC decoder (src\\util\\texcompress_astc.cpp, MIT, the licence in the file's own
header) is read from the main checkout's thirdparty\\mesa, copied into a scratch folder with small stand-in headers for the Mesa utilities it uses,
and linked into tools\\bc\\bc_astc_unit.cpp. Nothing of it is committed or built into the game. The stand-in for Mesa's half-float conversion
returns its UNORM16 argument unchanged, so the decoder's float path hands back the exact UNORM16 value the GPU computes.

Two runs, each line PASS / FAIL:
  unit           every class of tools\\bc\\bc_astc_unit.cpp passes against bc_decode.h's BC decode (BC1 4-colour, 3-colour, every endpoint pair
                 of each channel, punch-through, one-colour blocks, BC2 / BC3 one-alpha, one-colour, general, a level with edge blocks and a short
                 source)
  twin.order     the planted twin (--plant 1: the weights in reversed texel order) is reported as failing by the same unit
  twin.punch     the planted twin (--plant 2: BC1 punch-through without its exact forms) fails the classes that require transparent texels
                 to decode to (0, 0, 0, 0) exactly
  real           S115 ASTCJAG: the game-data arm (bc_astc_unit --real): the player's own font sheets (fontHD.pac) and menu art (menuHD.pac),
                 written into the scratch folder (never committed); every block within the unit's per-block bar and no hole (a texel the BC decode
                 makes at least half opaque decoding under 32). SKIP when the game files are not on this PC (--game DIR names them)
  twin.real      the planted twin (--plant 1) fails the font000 group of the game-data arm
  cache          S115 ASTCDEVCHECK: tools\\bc\\astc_cache_unit.cpp (std only): the encoder's output golden (bc_astc.h kOutputVersion / kOutputGolden), every
                 block mode legal, the encode pool's ranges, the ASTC cache's hit / miss / damaged / short / version change / cap, the device decode
                 check's host half; bc_astc_unit's decoder arm holds src\\renderer\\astc_decode.h to Mesa (decoder.ours, decoder.random)
  twin.golden    the planted twin (--plant 1: the encoder's output changed without the version bump) fails the golden line
  twin.preview   the review's twin (--plant 2: a cache miss shows transparent black until its encode lands) fails the preview line
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
results = []

SHIMS = {
    'macros.h': '#pragma once\n#include <assert.h>\n#include <stdlib.h>\n#include <string.h>\n'
                '#define MIN2(a, b) ((a) < (b) ? (a) : (b))\n#define MAX2(a, b) ((a) > (b) ? (a) : (b))\n'
                '#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))\n#define UNREACHABLE(s) abort()\n',
    'util/half_float.h': '#pragma once\n#include <stdint.h>\n#define FP16_ONE ((uint16_t)0xFFFF)\n#define FP16_ZERO ((uint16_t)0)\n'
                         'static inline uint16_t _mesa_uint16_div_64k_to_half(uint16_t v) { return v; }\n',
    'util/u_math.h': '#pragma once\n#include <stdint.h>\nstatic inline uint32_t util_le32_to_cpu(uint32_t x) { return x; }\n',
    'util/format/u_format.h': '#pragma once\n#include <stdbool.h>\nenum pipe_format { PIPE_FORMAT_NONE };\nenum { UTIL_FORMAT_LAYOUT_ASTC = 1 };\n'
                              'struct util_format_block { unsigned width, height, depth; };\n'
                              'struct util_format_description { int layout; struct util_format_block block; };\n'
                              'static inline const struct util_format_description *util_format_description(enum pipe_format f) {\n'
                              '  (void)f; static const struct util_format_description d = {UTIL_FORMAT_LAYOUT_ASTC, {4, 4, 1}}; return &d; }\n'
                              'static inline bool util_format_is_srgb(enum pipe_format f) { (void)f; return false; }\n',
}
BRIDGE = ('\nextern "C" int RefDecodeAstc4x4(const uint8_t *block, uint16_t *out) {\n'
          '  Decoder dec(4, 4, 1, false, false);\n  return int(dec.decode(block, out));\n}\n')


def report(name, ok, evidence):
    results.append(ok)
    print(f'{"PASS" if ok else "FAIL"}  {name}: {evidence}', flush=True)


def main_checkout(root):
    out = subprocess.run(['git', '-C', str(root), 'rev-parse', '--git-common-dir'], capture_output=True, text=True)
    if out.returncode:
        return None
    return Path(os.path.abspath(os.path.join(str(root), out.stdout.strip()))).parent


def build(root, tmp, mesa):
    ref = Path(mesa) if mesa else (main_checkout(root) or root) / 'thirdparty' / 'mesa' / 'src' / 'util'
    if not (ref / 'texcompress_astc.cpp').is_file():
        print(f'FAIL  the reference decoder is missing: {ref / "texcompress_astc.cpp"} (thirdparty\\mesa of the main checkout)')
        sys.exit(1)
    for name, text in SHIMS.items():
        (tmp / name).parent.mkdir(parents=True, exist_ok=True)
        (tmp / name).write_text(text, encoding='utf-8')
    shutil.copyfile(ref / 'texcompress_astc.h', tmp / 'texcompress_astc.h')
    (tmp / 'ref_astc.cpp').write_text((ref / 'texcompress_astc.cpp').read_text(encoding='utf-8') + BRIDGE, encoding='utf-8')
    p = subprocess.run([CLANG, '-std=c++17', '-O1', '-w', '-D_CRT_SECURE_NO_WARNINGS', '-I', str(tmp), '-c', str(tmp / 'ref_astc.cpp'), '-o', str(tmp / 'ref_astc.o')],
                       capture_output=True, text=True)
    if p.returncode:
        print(p.stdout + p.stderr)
        print('FAIL  the reference decoder does not compile')
        sys.exit(1)
    exe = tmp / 'bc_astc_unit.exe'
    p = subprocess.run([CLANG, '-std=c++20', '-Wall', '-Wextra', '-O2', '-D_CRT_SECURE_NO_WARNINGS', str(root / 'tools' / 'bc' / 'bc_astc_unit.cpp'), str(tmp / 'ref_astc.o'),
                        '-o', str(exe)], capture_output=True, text=True)
    if p.returncode:
        print(p.stdout + p.stderr)
        print('FAIL  the unit does not compile')
        sys.exit(1)
    if p.stderr.strip():
        print(p.stderr)
        print('FAIL  the unit compiles with warnings')
        sys.exit(1)
    return exe


def build_cache_unit(root, tmp):
    """S115 ASTCDEVCHECK: tools\\bc\\astc_cache_unit.cpp (std only, no Mesa)."""
    exe = tmp / 'astc_cache_unit.exe'
    p = subprocess.run([CLANG, '-std=c++20', '-Wall', '-Wextra', '-O2', '-D_CRT_SECURE_NO_WARNINGS', str(root / 'tools' / 'bc' / 'astc_cache_unit.cpp'), '-o', str(exe)],
                       capture_output=True, text=True)
    if p.returncode or p.stderr.strip():
        print(p.stdout + p.stderr)
        print('FAIL  the cache unit does not compile cleanly')
        sys.exit(1)
    return exe


# S115 ASTCJAG: the game-data arm's sources (group, pac under pac\, leaf prefix) and its cap of blocks a group (the run stays a few seconds).
REAL_SOURCES = (('font000', 'menu/fontHD.pac', 'p0/0/0'), ('fonts', 'menu/fontHD.pac', ''), ('menu', 'menu/menuHD.pac', ''))
REAL_CAP = 200000
REAL_FOURCC = {'DXT1': 1, 'DXT3': 2, 'DXT5': 3}


def write_real(root, tmp, game):
    """The player's own BC blocks (mip 0 of every DXT1 / DXT3 / DXT5 texture of REAL_SOURCES) as the unit's --real file in the scratch folder, or None
    when the game files are not on this PC."""
    game = Path(game) if game else (main_checkout(root) or root) / 'game_data' / 'extracted'
    if not (game / 'pac' / 'menu' / 'fontHD.pac').is_file():
        return None
    sys.path.insert(0, str(root / 'tools' / 'ui'))
    import ui_pacs  # noqa: E402 (the pac reader the UI lanes use: tools\ui\ui_pacs.py over tools\wm30\pac.py)
    out, counts = tmp / 'real.bcrt', {}
    with open(out, 'wb') as f:
        f.write(b'BCRT')
        for group, rel, only in REAL_SOURCES:
            for name, leaf in ui_pacs.leaves_of(str(game / 'pac' / rel)):
                if not name.startswith(only):
                    continue
                for _, lay in ui_pacs.scan_leaf(leaf):
                    fmt = REAL_FOURCC.get(lay['fourcc'])
                    key = '%s.%s' % (group, lay['fourcc'])
                    if not fmt or counts.get(key, 0) >= REAL_CAP:
                        continue
                    bs = 8 if fmt == 1 else 16
                    k = lay['mip0'] // bs
                    f.write(struct.pack('<II32s', fmt, k, key.encode()))
                    f.write(leaf[lay['data']:lay['data'] + k * bs])
                    counts[key] = counts.get(key, 0) + k
    print('real blocks (the player\'s files): ' + ', '.join('%s %d' % kv for kv in sorted(counts.items())))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=str(Path(__file__).resolve().parents[2]))
    ap.add_argument('--keep', action='store_true', help='keep the scratch folder (prints its path)')
    ap.add_argument('--mesa', help='the folder holding texcompress_astc.cpp (default: thirdparty\\mesa\\src\\util of the main checkout)')
    ap.add_argument('--game', help='the extracted game files (default: game_data\\extracted of the main checkout); the game-data arm SKIPs without them')
    args = ap.parse_args()
    root = Path(args.root).resolve()
    tmp = Path(tempfile.mkdtemp(prefix='bc_astc_'))
    try:
        exe = build(root, tmp, args.mesa)
        r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=600)
        print(r.stdout.rstrip())
        report('unit', r.returncode == 0 and ' 0 failed' in r.stdout, f'exit {r.returncode}, {r.stdout.count("PASS ")} PASS lines')
        t = subprocess.run([str(exe), '--plant', '1'], capture_output=True, text=True, timeout=600)
        caught = t.returncode == 1 and 'FAIL  bc1.four' in t.stdout
        report('twin.order', caught, 'the weights in reversed texel order: ' + ('reported (' + str(t.stdout.count('FAIL ')) + ' FAIL lines)' if caught else 'NOT reported: the bars cannot fail'))
        t = subprocess.run([str(exe), '--plant', '2'], capture_output=True, text=True, timeout=600)
        caught = t.returncode == 1 and 'FAIL  bc1.punch.one_colour' in t.stdout and 'FAIL  bc1.punch.partition' in t.stdout
        report('twin.punch', caught, 'no exact punch-through form: ' + ('reported (' + str(t.stdout.count('FAIL ')) + ' FAIL lines)' if caught else 'NOT reported: the exact bars cannot fail'))
        cu = build_cache_unit(root, tmp)   # S115 ASTCDEVCHECK
        r = subprocess.run([str(cu)], capture_output=True, text=True, timeout=600)
        print(r.stdout.rstrip())
        report('cache', r.returncode == 0 and ' 0 failed' in r.stdout, f'exit {r.returncode}, {r.stdout.count("PASS ")} PASS lines')
        t = subprocess.run([str(cu), '--plant', '1'], capture_output=True, text=True, timeout=600)
        caught = t.returncode == 1 and 'FAIL  golden' in t.stdout and t.stdout.count('FAIL ') == 1
        report('twin.golden', caught, 'an output change without the version bump: ' + ('reported by the golden line alone' if caught else 'NOT reported'))
        t = subprocess.run([str(cu), '--plant', '2'], capture_output=True, text=True, timeout=600)   # S115 ASTCDEVCHECK review
        caught = t.returncode == 1 and 'FAIL  preview' in t.stdout and t.stdout.count('FAIL ') == 1
        report('twin.preview', caught, 'a cache miss staged as transparent black (a hole): ' + ('reported by the preview line alone' if caught else 'NOT reported'))
        real = write_real(root, tmp, args.game)   # S115 ASTCJAG: the game-data arm
        if real is None:
            print('SKIP  real: the player\'s game files are not on this PC (game_data\\extracted of the main checkout, or --game DIR)')
        else:
            r = subprocess.run([str(exe), '--real', str(real)], capture_output=True, text=True, timeout=600)
            print(r.stdout.rstrip())
            report('real', r.returncode == 0 and ' 0 failed' in r.stdout, f'exit {r.returncode}, {r.stdout.count("PASS ")} PASS lines')
            t = subprocess.run([str(exe), '--plant', '1', '--real', str(real)], capture_output=True, text=True, timeout=600)
            caught = t.returncode == 1 and 'FAIL  real.font000.DXT5' in t.stdout
            report('twin.real', caught, 'the weights in reversed texel order on the font blocks: ' + ('reported' if caught else 'NOT reported: the game-data bar cannot fail'))
    finally:
        if args.keep:
            print(f'scratch kept: {tmp}')
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    print(f'{len(results)} checks, {results.count(False)} failed')
    return 0 if all(results) else 1


if __name__ == '__main__':
    sys.exit(main())
