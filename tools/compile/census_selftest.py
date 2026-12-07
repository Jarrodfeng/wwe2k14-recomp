#!/usr/bin/env python3
r"""S115 CENSUS: selftest of tools\compile\census.py on a fixture built in a temp folder (0 compiles, 0 game runs).

  py -I tools\compile\census_selftest.py

The fixture: a PC stream-free tree (.ninja_log + a binary v4 .ninja_deps written here), an Android tree, a third-party tree that must be
skipped, a fake git history (`@epoch` + file lines), a prove.py result.json and a release log. The planted case: `src/hot.h` (churn 5 x
three 10 s units = 150 s / month) must rank FIRST among the headers, above `src/app.h` (main.cpp's 100 s unit, churn 1 = 100) and the
widest header `src/wide.h` (five units, churn 2 = 90)."""
import json
import os
import shutil
import struct
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import census  # noqa: E402

NOW = 1000000000
fails = []


def check(cond, what):
    print('%s  %s' % ('PASS' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


def write(p, text):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)


def ninja_log(entries):
    return '# ninja log v6\n' + ''.join('0\t%d\t0\t%s\th\n' % (ms, out) for out, ms in entries)


def deps_v4(records):
    """records: [(output, [inputs])] -> bytes of a v4 .ninja_deps."""
    buf = bytearray(b'# ninjadeps\n' + struct.pack('<i', 4))
    ids = {}

    def pid(p):
        if p in ids:
            return ids[p]
        b = p.encode()
        b += b'\0' * ((4 - len(b) % 4) % 4)
        i = len(ids)
        buf.extend(struct.pack('<I', len(b) + 4) + b + struct.pack('<I', (~i) & 0xFFFFFFFF))
        ids[p] = i
        return i

    for out, ins in records:
        o = pid(out)
        iid = [pid(x) for x in ins]
        buf.extend(struct.pack('<I', (4 + 8 + 4 * len(iid)) | 0x80000000) + struct.pack('<iQ', o, 123) + struct.pack('<%di' % len(iid), *iid))
    return bytes(buf)


def build(root):
    r = census.norm(root)
    for f in ('src/main.cpp', 'src/a.cpp', 'src/b.cpp', 'src/c.cpp', 'src/d.cpp', 'src/hot.h', 'src/app.h', 'src/wide.h', 'src/churny.h'):
        write(os.path.join(root, f), '// fixture\n')
    # S115 STREAMDEL: the stream-only marks come from tools/q/qfeedstream.py: c.cpp is a unit only the frame viewer compiles, stream.h what only it includes
    write(os.path.join(root, 'CMakeLists.txt'), 'set(WWE2K14_SOURCES\n    src/main.cpp\n    src/a.cpp\n    src/b.cpp\n    src/d.cpp\n)\n')
    write(os.path.join(root, 'tools/fview/session_deps.txt'), '# fview\nsrc\\c.cpp\n')
    write(os.path.join(root, 'src/c.cpp'), '#include "stream.h"\n')
    write(os.path.join(root, 'src/stream.h'), '// fixture\n')
    pc = os.path.join(root, 'out', 'build', 'pc-off')
    write(os.path.join(pc, 'CMakeCache.txt'), 'CMAKE_HOME_DIRECTORY:INTERNAL=%s\nWWE2K14_KEEP_STREAM:BOOL=OFF\n' % r)
    D = 'CMakeFiles/wwe2k14.dir/'
    write(os.path.join(pc, '.ninja_log'), ninja_log([
        (D + 'src/main.cpp.obj', 100000),
        (D + 'src/a.cpp.obj', 500000), (D + 'src/a.cpp.obj', 9000), (D + 'src/a.cpp.obj', 10000), (D + 'src/a.cpp.obj', 11000),
        (D + 'src/a.cpp.obj', 10000), (D + 'src/a.cpp.obj', 12000),              # last 5 -> median 10 s (the old 500 s dropped)
        (D + 'src/b.cpp.obj', 10000), (D + 'src/c.cpp.obj', 10000), (D + 'src/d.cpp.obj', 10000),
        (D + 'generated/default/wwe2k14_recomp.1.cpp.obj', 5000), (D + 'generated/default/wwe2k14_recomp.2.cpp.obj', 5000),
        (D + 'C_/x/thirdparty/foo/foo.cpp.obj', 70000),                           # third party: not ours
        ('sdl3/CMakeFiles/SDL3-static.dir/src/SDL.c.obj', 80000),                # a subproject's src/: not ours
        ('wwe2k14.exe', 9000)]))
    rel = '../../../src/'
    ab = r.lower() + '/src/'                                                     # the msvc deps come lower-cased
    with open(os.path.join(pc, '.ninja_deps'), 'wb') as f:
        f.write(deps_v4([
            (D + 'src/main.cpp.obj', [ab + 'main.cpp', ab + 'app.h', 'C:/sdk/include/vector']),
            (D + 'src/a.cpp.obj', [rel + 'a.cpp', rel + 'hot.h', ab + 'wide.h']),
            (D + 'src/b.cpp.obj', [rel + 'b.cpp', rel + 'hot.h', rel + 'wide.h']),
            (D + 'src/c.cpp.obj', [rel + 'c.cpp', rel + 'hot.h', rel + 'wide.h']),
            (D + 'src/d.cpp.obj', [rel + 'd.cpp', rel + 'wide.h', rel + 'churny.h']),
            (D + 'generated/default/wwe2k14_recomp.1.cpp.obj', [rel + 'wide.h']),
            (D + 'generated/default/wwe2k14_recomp.2.cpp.obj', ['C:/sdk/include/vector'])]))
    an = os.path.join(root, 'out', 'android', 'game-off')
    write(os.path.join(an, 'CMakeCache.txt'), 'CMAKE_HOME_DIRECTORY:INTERNAL=%s\nWWE2K14_KEEP_STREAM:BOOL=OFF\n' % r)
    write(os.path.join(an, '.ninja_log'), ninja_log([(D + 'src/main.cpp.o', 150000), (D + 'src/a.cpp.o', 20000),
                                                     (D + 'src/view.cpp.o', 7000)]))   # REVIEW: Android-only (the viewer: no PC ninja tree)
    write(os.path.join(root, 'src/view.cpp'), '// fixture\n')
    # REVIEW (S115 CENSUS): src/e.cpp is 30 s in the deps tree (one entry under unknown machine load), 10 / 12 s in two other
    # stream-free release trees and 100 s in the instrumented coverage tree: compile(e) = 12 s, the median of the comparable trees.
    write(os.path.join(root, 'src/e.cpp'), '// fixture\n')
    write(os.path.join(pc, '.ninja_log'), open(os.path.join(pc, '.ninja_log'), encoding='utf-8').read() + '0\t30000\t0\t%ssrc/e.cpp.obj\th\n' % D)
    for name, ms in (('pc-off2', 10000), ('pc-off3', 12000), ('win-amd64-coverage-off', 100000)):
        t = os.path.join(root, 'out', 'build', name)
        write(os.path.join(t, 'CMakeCache.txt'), 'CMAKE_HOME_DIRECTORY:INTERNAL=%s\nWWE2K14_KEEP_STREAM:BOOL=OFF\n' % r)
        write(os.path.join(t, '.ninja_log'), ninja_log([(D + 'src/e.cpp.obj', ms)]))
    write(os.path.join(root, 'src/launcher_mobile/mobile_main.cpp'), '// fixture\n')
    lm = os.path.join(root, 'out', 'launcher_mobile', 'pc')                    # a sub-project of ours: units relative to its folder
    write(os.path.join(lm, 'CMakeCache.txt'), 'CMAKE_HOME_DIRECTORY:INTERNAL=%s/src/launcher_mobile\n' % r)
    write(os.path.join(lm, '.ninja_log'), ninja_log([('CMakeFiles/launcher.dir/mobile_main.cpp.obj', 40000),
                                                     ('CMakeFiles/launcher.dir/C_/x/src/importer/core.cpp.obj', 3000),
                                                     # REVIEW: cmake's hashed folder for a long third-party path in the sub-project
                                                     ('CMakeFiles/launcher.dir/e40c15c9/wt/x/third_party/opus/silk/a.c.obj', 100)]))
    tp = os.path.join(root, 'out', 'tools', 'sdl3')
    write(os.path.join(tp, 'CMakeCache.txt'), 'CMAKE_HOME_DIRECTORY:INTERNAL=%s/thirdparty/sdl\n' % r)
    write(os.path.join(tp, '.ninja_log'), ninja_log([('CMakeFiles/x.dir/src/a.cpp.obj', 1000)]))
    day = 86400
    hist = []
    hist += ['@%d\nsrc/hot.h\nsrc/wide.h\n' % (NOW - 1 * day), '@%d\nsrc/hot.h\nsrc/wide.h\n' % (NOW - 2 * day)]
    hist += ['@%d\nsrc/hot.h\n' % (NOW - k * day) for k in (3, 4, 5)]
    hist += ['@%d\nsrc/app.h\n' % (NOW - 6 * day)]
    hist += ['@%d\nsrc/churny.h\n' % (NOW - k * day) for k in range(7, 16)]
    hist += ['@%d\nsrc/hot.h\n' % (NOW - 60 * day)]
    write(os.path.join(root, 'gitlog.txt'), '\n'.join(hist))
    write(os.path.join(root, 'out', 'prove', '20261201-000000', 'result.json'), json.dumps({'results': [
        {'raw': 'serial: pwsh -NoProfile -File tools\\scene\\build_rig.ps1', 'verdict': 'PASS', 'secs': 90.0, 'rc': 0},
        {'raw': 'py -I tools\\x_selftest.py', 'verdict': 'PASS', 'secs': 2.0, 'rc': 0},
        {'raw': 'lints', 'verdict': 'FAIL', 'secs': 30.0, 'rc': 1}]}))
    write(os.path.join(root, 'out', 'release', 'make_v9.log'), 'build: wwe2k14.exe passed in 104 s (log x)\nbuild: 223 s\n')
    write(os.path.join(root, 'deps_dump.txt'),
          '%ssrc/a.cpp.obj: #deps 2, deps mtime 1 (VALID)\n    %shot.h\n    %swide.h\n\n' % (D, ab, ab))


def main():
    tmp = tempfile.mkdtemp(prefix='census_selftest_')
    try:
        build(tmp)
        out_json, out_md = os.path.join(tmp, 'o', 'census.json'), os.path.join(tmp, 'o', 'CENSUS.md')
        rc = census.main(['--repo', tmp, '--logs-root', tmp, '--json', out_json, '--md', out_md,
                          '--git-log', os.path.join(tmp, 'gitlog.txt'), '--now', str(NOW)])
        check(rc == 0, 'census runs on the fixture')
        c = json.load(open(out_json, encoding='utf-8'))
        H = {h['header']: h for h in c['headers']}
        U = {u['unit']: u for u in c['units']}
        check(c['deps_tree'] == 'out/build/pc-off', 'the deps tree is the stream-free PC tree (%s)' % c['deps_tree'])
        check(c['headers'][0]['header'] == 'src/hot.h', 'PLANTED: hot.h (churn 5 x 3 units) ranks first (got %s)' % c['headers'][0]['header'])
        check(H['src/hot.h']['monthly_s'] == 150.0 and H['src/hot.h']['units'] == 3 and H['src/hot.h']['critical_s'] == 10.0,
              'hot.h: 3 units, 150 s / month, critical 10 s (%s)' % H['src/hot.h'])
        check([h['header'] for h in c['headers'][1:4]] == ['src/app.h', 'src/wide.h', 'src/churny.h'],
              'then app.h (100), wide.h (90, wider), churny.h (90)')
        check(H['src/wide.h']['units'] == 5 and H['src/wide.h']['generated_units'] == 1 and H['src/wide.h']['serial_s'] == 45.0,
              'wide.h reaches 5 units (one generated), 45 s serial')
        check(H['src/app.h']['main_in'] and not H['src/hot.h']['main_in'], 'main.cpp marked on app.h only')
        check(U['src/a.cpp']['pc_s'] == 10.0, 'a.cpp: the median of its last 5 entries (10 s), the old 500 s dropped (%s)' % U['src/a.cpp']['pc_s'])
        check(U['src/main.cpp']['android_s'] == 150.0 and U['src/main.cpp']['pc_s'] == 100.0, 'PC and Android kept apart for main.cpp')
        check(not any('thirdparty' in u or 'SDL' in u for u in U), 'third-party and subproject units left out')
        check(c['generated']['n'] == 2 and c['generated']['pc_s'] == 10.0 and not any(u.startswith('generated/') for u in U),
              'generated units summed as one row')
        check(U.get('src/launcher_mobile/mobile_main.cpp', {}).get('pc_s') == 40.0 and U.get('src/importer/core.cpp', {}).get('pc_s') == 3.0,
              'a sub-project tree (src/launcher_mobile) maps its relative and absolute units into the checkout')
        check(any(t.get('skipped') for t in c['trees']), 'the thirdparty tree is skipped')
        check(U['src/c.cpp']['stream_only'] and H['src/stream.h']['stream_only'] and H['src/stream.h']['units'] == 0,
              'stream-only units / headers marked')
        check(H['src/hot.h']['churn90'] == 6 and H['src/hot.h']['churn30'] == 5, 'churn 30 / 90 day windows')
        s = c['main_share']
        # REVIEW: the stream-only c.cpp (10 s x hot.h's 5) is not built by the stream-free build: out of both totals and the pinning list
        check(s['model_total_s'] == 360.0 and s['model_main_s'] == 100.0, 'model total 360 s without the stream-only c.cpp (10 s x hot.h 5 + wide.h 2), main.cpp 100 s (%s)' % s)
        check(s['per_commit_total_s'] == 320.0 and s['per_commit_main_s'] == 100.0, 'per-commit total 320 s (a unit once per commit, stream-only left out)')
        check(c['pinning'][0]['unit'] == 'src/d.cpp', 'pinning: d.cpp first (10 s x churn 11)')
        check(not any(r['stream_only'] for r in c['pinning']), 'REVIEW: no stream-only unit in the pinning list')
        check(U['src/e.cpp']['pc_s'] == 12.0, 'REVIEW: compile(e) = the median over the comparable stream-free PC trees (12 s), not the deps tree alone '
              'nor the coverage tree (%s)' % U['src/e.cpp']['pc_s'])
        check(not any('third_party' in u for u in U), 'REVIEW: a sub-project\'s hashed third_party objects are not our units')
        check(U['src/view.cpp'].get('pc_logged') is False and U['src/launcher_mobile/mobile_main.cpp'].get('in_deps') is False,
              'REVIEW: an Android-only unit says it has no PC log; a unit outside the deps tree says it has no fan-in')
        check(any(r['step'].startswith('pwsh -NoProfile -File tools\\scene\\build_rig.ps1') and r['median_s'] == 90.0 for r in c['rig']),
              'rig time from the proof step (serial: prefix stripped)')
        check(not any(r['step'] == 'lints' for r in c['proof_steps']['rows']), 'lints rows dropped')
        check({'log': 'make_v9.log', 'step': 'build wwe2k14.exe', 'secs': 104} in c['release'], 'release split read')
        md = open(out_md, encoding='utf-8').read()
        check('| 1 | src/hot.h | 3 |' in md, 'CENSUS.md header table row 1 is hot.h')
        check('| src/view.cpp | - | 7.0 |' in md and '| src/launcher_mobile/mobile_main.cpp | 40.0 | - | 0.0 | - | - |' in md,
              'REVIEW: CENSUS.md shows a missing PC log and a missing fan-in as "-", not 0')
        check('| src/c.cpp |' not in md.split('## Top 40 headers')[0], 'REVIEW: the stream-only c.cpp is not in the units table')
        files = census.repo_files(tmp)
        cl, inv = census.fan_in(census.parse_deps_dump(os.path.join(tmp, 'deps_dump.txt')), os.path.join(tmp, 'out', 'build', 'pc-off'), tmp, files)
        check(cl.get('src/a.cpp') == {'src/hot.h', 'src/wide.h'}, 'a text `ninja -t deps` dump gives the same closure')
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print('selftest: %s (%d failed)' % ('FAIL' if fails else 'OK', len(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
