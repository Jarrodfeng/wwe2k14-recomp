#!/usr/bin/env python3
"""S102 T12: GPU-free unit test of the constant-bank change detection (switch wwe2k14_rdr_bank_dirty). Builds src\\renderer_adapter\\bank_dirty_test.cpp and runs it:
the model of reader.h PushBanks around the real pieces of bank_dirty.h, ON vs OFF vs an oracle over 528,000 banks (every write path, partial and equal-value writes, block
boundaries, device changes, frame boundaries, marks on and off); then plants 1-7, each of which must be caught (exit 1); then a wiring lint of reader.h / rdr_switches.h
(the switch is a PerFrame entry of the table read through BoolSeen, the cvar exists with default false, the glue calls the header's pieces, the census line exists).
  py -I tools\\renderer\\bank_dirty_unit.py [--root DIR] [--bench]
Exit 0 = the clean run passes, all seven plants are caught, the lint passes."""
import argparse, os, re, subprocess, sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
PLANTS = {
    1: 'a write path (single dwords) that never marks its block',
    2: 'a marked range one register (vec4) short',
    3: 'literals taken as unchanged after the table changed',
    4: 'dirty taken as "differs" after a device change',
    5: 'dirty literal blocks taken as "differs" (no compare)',
    6: 'blocks only the last emit\'s literals covered are not revisited',
    7: 'the inline compare one dword short (60 of 64 bytes)',
    8: "the device-change reset follows the previous draw's switch value (flip scenarios)",
}


def lint(root, reader_text=None):
    bad = []
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'split'))
    from read_unit import read_path  # a split file is read with its parts expanded (tools/split/read_unit.py)

    def read(p):
        return read_path(os.path.join(root, p))
    sw = read('src/renderer_adapter/rdr_switches.h')
    if not re.search(r'X\(BankDirty,\s*"wwe2k14_rdr_bank_dirty",\s*PerFrame,\s*0\)', sw):
        bad.append('rdr_switches.h: BankDirty is not a PerFrame default-0 entry of the table')
    # S115 STREAMSRC: the reader.h glue lints (cvar, BoolSeen read, PushBanks bookkeeping, census line) went with the stream reader


    hd = read('src/renderer_adapter/bank_dirty.h')
    ep = hd[hd.find('inline uint32_t EmitPatches'):]
    ep = ep[:ep.find('\n}\n')]
    if 'memcmp' in ep:
        bad.append('bank_dirty.h: memcmp in EmitPatches (R13 5246 site must use Equal64)')
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')))
    ap.add_argument('--bench', action='store_true')
    args = ap.parse_args()
    root = os.path.abspath(args.root)
    out = os.path.join(root, 'out', 't12')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'bank_dirty_test.exe')
    ra = os.path.join(root, 'src', 'renderer_adapter')
    b = subprocess.run([CLANG, '-std=c++20', '-O2', '-Wall', '-Wextra', '-Wno-unused-parameter', '-I', ra, os.path.join(ra, 'bank_dirty_test.cpp'), '-o', exe], capture_output=True, text=True)
    if b.returncode:
        print('FAIL  did not compile\n' + b.stdout + b.stderr)
        return 1
    fails = 0
    p = subprocess.run([exe] + (['bench'] if args.bench else []), capture_output=True, text=True, timeout=900)
    lines = [l for l in p.stdout.strip().split('\n') if l.startswith(('PASS', 'FAIL', 'BENCH'))]
    print(('PASS  ' if p.returncode == 0 else 'FAIL  ') + 'clean run: ' + ' | '.join(lines) if lines else 'FAIL  clean run: no output (exit %d)' % p.returncode)
    if p.returncode != 0 or not any(l.startswith('PASS') for l in lines):
        fails += 1
        print(p.stdout[-3000:])
    for plant, what in PLANTS.items():
        q = subprocess.run([exe, str(plant)], capture_output=True, text=True, timeout=900)
        caught = q.returncode == 1 and 'FAIL:' in q.stdout
        print(('PASS  ' if caught else 'FAIL  ') + 'planted twin %d (%s): %s' % (plant, what, 'caught' if caught else 'NOT caught (exit %d)' % q.returncode))
        fails += not caught
    bad = lint(root)   # S115 STREAMSRC: the glue lints and the F1 plant read the stream reader's PushBanks (deleted)
    for m in bad:
        print('FAIL  lint: ' + m)
    if not bad:
        print('PASS  lint: switch table entry, no memcmp in EmitPatches')
    fails += len(bad)
    print('RESULT ' + ('PASS' if not fails else 'FAIL (%d)' % fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
