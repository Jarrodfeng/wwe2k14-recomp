#!/usr/bin/env python3
"""S102 lane T15 check (offline, 0 game runs, 0 Surface runs): the reader's per-draw slot / sampler / geometry-hash memos (src\\renderer_adapter\\slot_geo_memo.h).

  py -I tools\\t15\\t15_check.py [--root DIR] [--part test|wiring|all]

test:   builds tools\\t15\\t15_memo_test.cpp (-DT15_PLANTS; the planted twins exist only in that build) with the main checkout's xxHash, runs it and requires: exit 0,
        "all checks passed", no FAIL line, every arm's off/on equality line, the lever-does-something lines, the 9 planted twins caught, the census lines. Prints the
        microbench numbers.
wiring: rdr_switches.h / slot_geo_memo.h still have the shape the test's models transcribe (each pattern below; the stream reader's half went with it, S115), and each requirement removed from a copy of the
        text must be reported by name (a plant that no longer applies is its own failure: DID NOT APPLY).
A check that cannot read its input fails loudly (missing source, missing clang, no result line)."""
import argparse
import os
import re
import subprocess
import sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'


def fail(msg):
    print('FAIL: ' + msg)
    return 1


def main_checkout(root):
    out = subprocess.run(['git', '-C', root, 'rev-parse', '--git-common-dir'], capture_output=True, text=True)
    if out.returncode:
        return None
    return os.path.dirname(os.path.abspath(os.path.join(root, out.stdout.strip())))


def run_test(root):
    if not os.path.isfile(CLANG):
        return fail('%s not found' % CLANG)
    src = os.path.join(root, 'tools', 't15', 't15_memo_test.cpp')
    if not os.path.isfile(src):
        return fail('missing ' + src)
    main = main_checkout(root)
    xxh = os.path.join(main or '', 'thirdparty', 'rexglue-sdk-src', 'thirdparty', 'xxHash')
    if not os.path.isfile(os.path.join(xxh, 'xxhash.h')):
        return fail('xxhash.h not found under ' + xxh)
    out_dir = os.path.join(root, 'out', 't15')
    os.makedirs(out_dir, exist_ok=True)
    exe = os.path.join(out_dir, 't15_memo_test.exe')
    if os.path.exists(exe):
        os.remove(exe)
    b = subprocess.run([CLANG, '-std=c++20', '-O2', '-Wall', '-Wextra', '-Werror', '-DNOMINMAX', '-DT15_PLANTS', '-I', xxh, '-I', os.path.join(root, 'src', 'renderer_adapter'),
                        '-o', exe, src], capture_output=True, text=True)
    if b.returncode or not os.path.isfile(exe):
        return fail('t15_memo_test did not compile\n' + b.stdout + b.stderr)
    r = subprocess.run([exe], capture_output=True, text=True, timeout=900)
    text = r.stdout
    print(text.rstrip())
    passes = len(re.findall(r'^PASS ', text, re.M))
    fails = len(re.findall(r'^FAIL ', text, re.M))
    twins = len(re.findall(r'^PASS planted twin caught', text, re.M))
    equal = len(re.findall(r'^PASS .*equal off / on', text, re.M))
    does = len(re.findall(r'^PASS +.*\(the lever does something\)|^PASS +sampler memo: fewer sampler builds', text, re.M))
    if r.returncode != 0 or fails or 'all checks passed' not in text:
        return fail('t15_memo_test exit %d, %d FAIL lines' % (r.returncode, fails))
    if not re.search(r'^PASS CombineSmall\(', text, re.M):
        return fail('the CombineSmall identity check did not run')
    if twins != 9:
        return fail('expected 9 planted twins caught, got %d' % twins)
    if equal != 9:  # 4 arms x 2 patterns + the geometry arm
        return fail('expected 9 off/on equality arms, got %d (a check that reads nothing proves nothing)' % equal)
    if does < 4:
        return fail('expected the lever-does-something lines of every lever, got %d' % does)
    print('PASS: t15_memo_test: %d checks, %d equality arms, %d planted twins caught, exit 0' % (passes, equal, twins))
    return 0


# ---- wiring ---------------------------------------------------------------------------------------------------------------------------------
def scope(text, start, end):
    a = text.find(start)
    b = text.find(end, a + 1) if a >= 0 else -1
    return text[a:b] if a >= 0 and b > a else ''


def requirements(files):
    """S115 STREAMSRC: the reader the memos' models transcribed is deleted (renderer_adapter's stream reader); what is left to hold is the switch table
    and the memo header's own shape."""
    sw, memo = files['switches'], files['memo']
    R = []  # (name, text, regex)
    for cv in ('slot_content_skip', 'slot_ways', 'sampler_memo', 'geo_hash_once'):
        R.append(('switch table row %s PerFrame 0' % cv, sw, r'X\(\w+, "wwe2k14_rdr_%s", PerFrame, 0\)' % cv))
    R.append(('SlotKey::Equal compares every field', memo, r'generation == o\.generation && epoch == o\.epoch && fetch == o\.fetch && object == o\.object && std::memcmp\(w, o\.w, sizeof\(w\)\) == 0 &&\s*aniso_override == o\.aniso_override && lod_bias_bits == o\.lod_bias_bits &&\s*\(!object \|\| std::memcmp\(header_raw, o\.header_raw, sizeof\(header_raw\)\) == 0\)'))
    R.append(('ContentDone as EnsureContent returns', memo, r'return !copy_dest && checked_frame == record_frame;'))
    return R


def check_one(text, rx):
    if not text:
        return False
    return bool(rx(text)) if callable(rx) else bool(re.search(rx, text, re.M))


def evaluate(reqs):
    return [r[0] for r in reqs if not check_one(r[1], r[2])]


def run_wiring(root):
    paths = {'switches': 'src/renderer_adapter/rdr_switches.h', 'memo': 'src/renderer_adapter/slot_geo_memo.h'}
    files = {}
    for k, p in paths.items():
        fp = os.path.join(root, p)
        if not os.path.isfile(fp):
            return fail('missing ' + fp)
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'split'))
        from read_unit import read_path  # a split file is read with its parts expanded (tools/split/read_unit.py)
        files[k] = read_path(fp)
    reqs = requirements(files)
    bad = evaluate(reqs)
    for name in bad:
        print('FAIL wiring: ' + name)
    if bad:
        return fail('%d wiring requirement(s) missing' % len(bad))
    print('PASS wiring: %d requirements hold on the real files' % len(reqs))
    # planted twins: each requirement removed from its text must be reported by name
    missed = 0
    for req in reqs:
        name, text, rx = req[0], req[1], req[2]
        if len(req) > 3:
            planted = req[3](text)
        else:
            m = re.search(rx, text, re.M)
            planted = text[:m.start()] + text[m.end():]
        if planted == text:
            print('FAIL planted twin DID NOT APPLY: ' + name)
            missed += 1
            continue
        caught = evaluate([(name, planted, rx)]) == [name]
        if not caught:
            print('FAIL planted twin NOT caught: ' + name)
            missed += 1
    if missed:
        return fail('%d wiring plant(s) not caught' % missed)
    print('PASS wiring planted twins: all %d removals reported by name' % len(reqs))
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    ap.add_argument('--part', default='all', choices=['all', 'test', 'wiring'])
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    rc = 0
    if a.part in ('all', 'wiring'):
        rc |= run_wiring(root)
    if a.part in ('all', 'test'):
        rc |= run_test(root)
    return rc


if __name__ == '__main__':
    sys.exit(main())
