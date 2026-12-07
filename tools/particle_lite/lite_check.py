#!/usr/bin/env python3
"""S102 lane T18 check (offline, 0 game runs, 0 Surface runs): wwe2k14_rdr_particle_lite (src\\renderer_adapter\\particle_lite.h; its stream-reader glue is deleted, S115 STREAMSRC).

  py -I tools\\particle_lite\\lite_check.py [--root DIR] [--part test|wiring|all]

test:   exports two real captures' op sequences (Brock's entrance = the pyro burst, Bryan's entrance; tools\\particle_lite\\lite_trace.py, from the MAIN checkout's out\\ in place), builds
        tools\\particle_lite\\particle_lite_test.cpp against the SHIPPED particle_lite.h (-DT18_PLANTS), and requires per trace: exit 0, "all checks passed", the lite stream equal to the full
        stream on every field of every draw, taken > 0, the burst frames' take count printed; the three mutated traces pass with the real gate; and the planted twins each FAIL the
        stream-equality line (1 texture change does not break the run, 2 a different shader merged, 3 an op between draws does not end the run, 4 a bank delta dropped, 5 slot records not
        copied; a plant that no longer applies is its own failure).
wiring: the switch is a PerFrame default-off table entry, the gate's constants equal particle_runs.h's; each requirement removed from a copy of the text, and a constant changed,
        must be reported by name (a plant that no longer applies is its own failure: DID NOT APPLY). (S115 STREAMSRC: the stream reader's half of the wiring, the candidate filter,
        key, copies, order and stay-per-draw rules the test's model transcribed, went with the reader.)
A check that cannot read its input fails loudly (missing capture, missing clang, no result line)."""
import argparse
import os
import re
import subprocess
import sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
HERE = os.path.dirname(os.path.abspath(__file__))
BURST = '210:248'  # capture frames of Brock's pyro burst (R15: capture frames 210..248 of out\lane86\brock\capture)
STREAM = 'FAIL lite stream == full stream'
# (plant, mutation the plant mishandles, extra args, the check line that must name it)
PLANTS = [(1, 'state', [], STREAM), (2, 'shader', [], STREAM), (3, 'gap', [], STREAM), (4, None, [], STREAM), (5, 'tex', [], STREAM),
          (6, 'tex_unmarked', [], STREAM),            # F1: the slot snapshot ignored
          (7, None, ['--bundle', 'default'], 'FAIL thin query count'),  # F6: the thin query skipped after a draw that DID query
          (8, 'z', [], STREAM),                        # F2: draw entries ignored
          (9, 'header', [], STREAM),                   # F3: the snapshot ignores the header part
          (10, None, [], 'FAIL C7 hole'),
          (1, 'state', ['--marks', 'live'], STREAM)]   # live marks: ignoring the state compare under set marks              # the C7 by_marks entry counter ignored
MUTATIONS = ('tex', 'shader', 'gap', 'state', 'tex_unmarked', 'header', 'z')


def fail(msg):
    print('FAIL: ' + msg)
    return 1


def main_checkout(root):
    out = subprocess.run(['git', '-C', root, 'rev-parse', '--git-common-dir'], capture_output=True, text=True)
    if out.returncode:
        return None
    return os.path.dirname(os.path.abspath(os.path.join(root, out.stdout.strip())))


def run(cmd, timeout=900):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)


def part_test(root):
    if not os.path.isfile(CLANG):
        return fail('%s not found' % CLANG)
    main = main_checkout(root)
    if not main:
        return fail('no git common dir: the captures live in the main checkout')
    caps = [('brock', os.path.join(main, 'out', 'lane86', 'brock', 'capture')),
            ('bryan', os.path.join(main, 'out', 'lane86', 'bryan', 'capture'))]      # S106 0E: the S101 case zip is lost; lite_trace.py reads a capture folder too (offline: taken 2429 in 91 runs)
    for name, path in caps:
        if not os.path.exists(path):
            return fail('capture %s missing: %s' % (name, path))
    out_dir = os.path.join(root, 'out', 't18')
    os.makedirs(out_dir, exist_ok=True)
    exe = os.path.join(out_dir, 'particle_lite_test.exe')
    if os.path.exists(exe):
        os.remove(exe)
    b = run([CLANG, '-std=c++20', '-O2', '-Wall', '-Wextra', '-Werror', '-DNOMINMAX', '-D_CRT_SECURE_NO_WARNINGS', '-o', exe, os.path.join(root, 'tools', 'particle_lite', 'particle_lite_test.cpp')])
    if b.returncode or not os.path.isfile(exe):
        return fail('particle_lite_test did not compile\n' + b.stdout + b.stderr)
    bad = 0
    traces = {}
    for name, path in caps:
        trace = os.path.join(out_dir, name + '.txt')
        r = run([sys.executable, '-I', os.path.join(root, 'tools', 'particle_lite', 'lite_trace.py'), path, trace])
        print(r.stdout.strip())
        if r.returncode or not os.path.isfile(trace):
            return fail('lite_trace failed for %s\n%s%s' % (name, r.stdout, r.stderr))
        traces[name] = trace
    for name in ('brock', 'bryan'):
        for bundle, live in ((False, False), (True, False), (True, True)):  # arm 2: the default bundle (the thin-lite facts table on); arm 3: + live marks (every candidate carries them, PC run 7245)
            args = [exe, traces[name]] + (['--burst', BURST] if name == 'brock' else []) + (['--bundle', 'default'] if bundle else []) + (['--marks', 'live', '--bench'] if live else [])
            r = run(args)
            text = r.stdout
            print('--- %s (real gate, clean%s%s) ---' % (name, ', default bundle' if bundle else '', ', live marks' if live else ''))
            print(text.rstrip() if not bundle else '\n'.join(l for l in text.splitlines() if not l.startswith('PASS unit')))
            if r.returncode != 0 or 'all checks passed' not in text or re.search(r'^FAIL', text, re.M):
                print('FAIL: %s: the clean run did not pass (exit %d)' % (name, r.returncode))
                bad += 1
            m = re.search(r'taken (\d+) in (\d+) runs', text)
            if not m or int(m.group(1)) == 0:
                print('FAIL: %s: the lever took no draws on the real capture (a lever that takes 0 does nothing)' % name)
                bad += 1
            if live:
                m2 = re.search(r'taken (\d+) of (\d+), marked but equal (\d+)', text)
                if not m2 or int(m2.group(3)) == 0 or int(m2.group(3)) != int(m2.group(1)):
                    print('FAIL: %s: the live-mark arm took %s draws but counted marked-but-equal %s (every taken draw carries marks)' % (name, m2 and m2.group(1), m2 and m2.group(3)))
                    bad += 1
            if bundle and 'PASS thin query count' not in text:
                print('FAIL: %s: the bundle arm did not check the thin query count' % name)
                bad += 1
    for mut in MUTATIONS:
        for extra in ([], ['--marks', 'live']):
            r = run([exe, traces['brock'], '--mutate', mut, '--bundle', 'default'] + extra)
            ok = r.returncode == 0 and 'all checks passed' in r.stdout
            print('%s the real gate passes the %s-mutated trace%s (exit %d)' % ('PASS' if ok else 'FAIL', mut, ' (live marks)' if extra else '', r.returncode))
            bad += not ok
    for n, mut, extra, needle in PLANTS:
        args = [exe, traces['brock'], '--plant', str(n)] + (['--mutate', mut] if mut else []) + extra
        r = run(args)
        caught = r.returncode == 1 and needle in r.stdout
        print('%s planted twin %d%s: %s' % ('PASS' if caught else 'FAIL', n, ' (+ mutate %s)' % mut if mut else '', 'caught (exit 1, "%s" named it)' % needle if caught else 'NOT caught (exit %d)' % r.returncode))
        bad += not caught
    return 1 if bad else 0


# --- wiring ---------------------------------------------------------------------------------------------------------------------------------------------------------------------
SWITCHES = os.path.join('src', 'renderer_adapter', 'rdr_switches.h')
LITE = os.path.join('src', 'renderer_adapter', 'particle_lite.h')
RUNS = os.path.join('src', 'renderer_adapter', 'particle_runs.h')

REQ = [  # (name, file, regex that must match)
    ('switch table entry, PerFrame, default off', SWITCHES, r'X\(ParticleLite, "wwe2k14_rdr_particle_lite", PerFrame, 0\)'),
]


def read(root, rel):
    p = os.path.join(root, rel)
    if not os.path.isfile(p):
        raise IOError('missing ' + p)
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'split'))
    from read_unit import read_path  # a split file is read with its parts expanded (tools/split/read_unit.py)
    return read_path(p)


def wiring_problems(texts):
    out = []
    for name, rel, rx in REQ:
        if not re.search(rx, texts[rel], re.S):
            out.append(name)
    runs, lite = texts[RUNS], texts[LITE]
    for const, rx in (('kVs', r'kParticleVs = (0x[0-9A-Fa-f]+)ull'), ('kPs', r'kParticlePs = (0x[0-9A-Fa-f]+)ull'), ('kSpriteSite', r'kSpriteSite = (0x[0-9A-Fa-f]+)u'), ('kQuadSite', r'kQuadSite = (0x[0-9A-Fa-f]+)u')):
        a = re.search(rx, runs)
        b = re.search(r'%s = (0x[0-9A-Fa-f]+)u' % const if const.endswith('Site') else r'%s = (0x[0-9A-Fa-f]+)ull' % const, lite)
        if not a or not b or int(a.group(1), 16) != int(b.group(1), 16):
            out.append('constant %s differs from particle_runs.h' % const)
    return out


def part_wiring(root):
    try:
        texts = {rel: read(root, rel) for rel in (SWITCHES, LITE, RUNS)}
    except IOError as e:
        return fail(str(e))
    bad = wiring_problems(texts)
    for b in bad:
        print('FAIL: wiring: ' + b)
    if not bad:
        print('PASS: wiring: %d requirement(s) and the constants check hold' % len(REQ))
    # planted twins: each requirement removed from a copy must be reported by name
    missed = 0
    for name, rel, rx in REQ:
        t = dict(texts)
        m = re.search(rx, t[rel], re.S)
        if not m:
            print('FAIL: wiring plant "%s": DID NOT APPLY (the pattern is not in %s)' % (name, rel))
            missed += 1
            continue
        t[rel] = t[rel][:m.start()] + t[rel][m.end():]
        if name not in wiring_problems(t):
            print('FAIL: wiring plant "%s": NOT caught' % name)
            missed += 1
    t = dict(texts)  # constant plant: the gate's sprite site differs from particle_runs.h's
    m = re.search(r'kSpriteSite = (0x[0-9A-Fa-f]+)u', t[LITE])
    if not m:
        print('FAIL: wiring plant "constant": DID NOT APPLY (no kSpriteSite in %s)' % LITE)
        missed += 1
    else:
        t[LITE] = t[LITE][:m.start(1)] + hex(int(m.group(1), 16) + 4) + t[LITE][m.end(1):]
        if 'constant kSpriteSite differs from particle_runs.h' not in wiring_problems(t):
            print('FAIL: wiring plant "constant": NOT caught')
            missed += 1
    if not missed:
        print('PASS: wiring: %d planted twins (each requirement removed, a constant changed) all reported by name' % (len(REQ) + 1))
    return 1 if (bad or missed) else 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    ap.add_argument('--part', default='all', choices=['test', 'wiring', 'all'])
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    rc = 0
    if a.part in ('wiring', 'all'):
        rc |= part_wiring(root)
    if a.part in ('test', 'all'):
        rc |= part_test(root)
    print('exit %d' % rc)
    return rc


if __name__ == '__main__':
    sys.exit(main())
