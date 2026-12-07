#!/usr/bin/env python3
r"""S115 MATCHSPLIT: the scene host's frame split through the REAL SceneHost (out\tools\host_rig.exe, tools\scene\build_host_rig.ps1) on a match capture. 0 game runs.

Each arm is one host_rig process (--mode host) that draws the capture's records once (warm: the assets load), then the same records --split-reps more times with no read between
ticks, twice: a TIMED pass (no hashing) and a HASHED pass (every frame handed over by rdr_host and every frame rendered, by FrameHash, in order).
  serial   --host-split 0      the one-thread frame (today)
  serial2  --host-split 0      again: is the rendered stream the same run to run at all? (decides whether the cross-run compare below can be asked)
  split    --host-split 1      rung 1: rdr_record renders frame N while rdr_host builds N+1
  twin     --host-split 1 --split-plant unordered   the stage renders the newer of two queued frames first: MUST print FAIL split.order (caught)
Verdict: split's rendered frames = its handed-over frames, in order, and the frames really went through the stage (its census); the twin caught; when serial and serial2 render the
same stream, split must render it too (the stream is identical for any worker count). The timings (ms a frame, post to handled, PC) are printed, never judged.

  py -I tools\scene\host_split_rig.py [--root DIR] [--capture a08_match] [--first 40] [--count 20] [--reps 5]
Exit 0 = pass, 1 = fail."""
# entry: wwe2k14::scene_host::SceneHost::Handle (through host_rig.exe --host-split)
import argparse
import os
import re
import subprocess
import sys


def main_checkout(root):
    env = os.environ.get('RDR_MAIN_CHECKOUT')
    if env:
        return env
    common = subprocess.run(['git', '-C', root, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True).stdout.strip()
    return os.path.dirname(common) if common else root


def run(cmd, timeout=1800):
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    return p.returncode, p.stdout + p.stderr


def parse(text):
    t = re.findall(r'^split timing: host_split (\d+), (\d+) records x (\d+), ([\d.]+) ms a frame', text, re.M)
    s = re.findall(r'^split stream: handed over (\d+), rendered (\d+), first difference (-?\d+), rendered-stream digest ([0-9a-f]+)', text, re.M)
    st = re.findall(r'^\[host\]\[split\] last window: frames rendered on the record stage (\d+), on rdr_host (\d+)', text, re.M)
    return dict(ms=float(t[0][3]) if t else None, handed=int(s[0][0]) if s else None, rendered=int(s[0][1]) if s else None, diff=int(s[0][2]) if s else None,
                digest=s[0][3] if s else None, staged=[int(x[0]) for x in st], hosted=[int(x[1]) for x in st], order_fail='FAIL split.order' in text)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    ap.add_argument('--capture', default='a08_match')
    ap.add_argument('--first', type=int, default=40)
    ap.add_argument('--count', type=int, default=20)
    ap.add_argument('--reps', type=int, default=5)
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    main_dir = main_checkout(root)
    exe = os.path.join(root, 'out', 'tools', 'host_rig.exe')
    if not os.path.exists(exe):
        print('FAIL: no host_rig.exe at %s (pwsh -NoProfile -File tools\\scene\\build_host_rig.ps1)' % exe)
        return 1
    game = os.path.join(main_dir, 'game_data', 'extracted')
    cap = os.path.join(main_dir, 'out', 'captures', a.capture)
    if not os.path.isdir(game) or not os.path.isdir(os.path.join(cap, 'scene')):
        print('FAIL: no game files (%s) or no capture (%s)' % (game, cap))
        return 1
    rc, text = run([exe, '--mode', 'sizes', '--capture', cap])
    m = re.search(r'distinct sizes: (\d+)x(\d+) \(x\d+\)', text)
    size = '%sx%s' % (m.group(1), m.group(2)) if m else '1280x720'
    frames = ','.join(str(n) for n in range(a.first, a.first + a.count))
    out = os.path.join(root, 'out', 's115', 'matchsplit', 'rig')
    # S115 MATCHSPLIT review (PIPESAVE under the split): the split arm runs with a fresh pipeline store, so the store's save clock (StoreMaybeSave, inside Render) runs on
    # rdr_record and on rdr_host by turns, the save worker started and joined from both, the final save at the renderer's end: it must save and end cleanly.
    pstore = os.path.join(out, 'split_pstore')
    if os.path.isdir(pstore):
        for f in os.listdir(pstore):
            os.remove(os.path.join(pstore, f))
    arms = [('serial', ['--host-split', '0']), ('serial2', ['--host-split', '0']), ('split', ['--host-split', '1', '--pipeline-store', pstore]), ('twin', ['--host-split', '1', '--split-plant', 'unordered'])]
    got = {}
    for name, extra in arms:
        od = os.path.join(out, name)
        os.makedirs(od, exist_ok=True)
        rc, text = run([exe, '--mode', 'host', '--scene', os.path.join(cap, 'scene'), '--game', game, '--out', od, '--frames', frames, '--size', size, '--split-reps', str(a.reps)] + extra)
        with open(os.path.join(od, 'host_rig.txt'), 'w', encoding='utf-8') as f:
            f.write(text)
        p = parse(text)
        p['rc'] = rc
        p['saves'] = re.findall(r'\[rdr\]\[pipestore\] saved([^:]*):', text)
        p['save_failed'] = 'could not write' in text
        got[name] = p
        print('%-8s rc %d: %s ms a frame; handed over %s, rendered %s, first difference %s, digest %s; on the record stage %s, on rdr_host %s' % (
            name, rc, p['ms'], p['handed'], p['rendered'], p['diff'], p['digest'], p['staged'], p['hosted']))
    bad = 0
    s = got['split']
    n = a.count * a.reps
    if s['rc'] != 0 or s['handed'] != n or s['rendered'] != n or s['diff'] != -1:
        print('FAIL split.order: the split arm did not render exactly the %d frames it handed over, in order (rc %s)' % (n, s['rc']))
        bad += 1
    if not s['staged'] or min(s['staged']) < n * 9 // 10:
        print('FAIL split.used: the frames did not go through the record stage (census %s): the proof would be hollow' % s['staged'])
        bad += 1
    print('split pipeline store: saves %s%s' % (s['saves'], ', a write FAILED' if s['save_failed'] else ''))
    if s['rc'] != 0 or not s['saves'] or s['save_failed'] or not os.path.exists(os.path.join(pstore, 'pipelines.bin')):
        print('FAIL split.store: the split arm with a pipeline store did not save its list and end cleanly (rc %s)' % s['rc'])
        bad += 1
    for name in ('serial', 'serial2'):
        if got[name]['rc'] != 0 or got[name]['diff'] != -1 or got[name]['handed'] != n:
            print('FAIL %s: the one-thread arm failed or did not hash %d frames' % (name, n))
            bad += 1
        if got[name]['staged'] and max(got[name]['staged']) != 0:
            print('FAIL %s: the switch was off but frames went through the stage' % name)
            bad += 1
    t = got['twin']
    caught = t['order_fail'] and t['diff'] is not None and t['diff'] >= 0
    print('twin unordered: %s' % ('caught' if caught else 'NOT CAUGHT'))
    if not caught:
        bad += 1
    if got['serial']['digest'] and got['serial']['digest'] == got['serial2']['digest']:
        same = s['digest'] == got['serial']['digest']
        print('cross-run: the one-thread stream repeats run to run (digest %s); the split stream %s' % (got['serial']['digest'], 'is the same' if same else 'DIFFERS (%s)' % s['digest']))
        if not same:
            print('FAIL split.stream: the rendered stream differs from the one-thread stream')
            bad += 1
    else:
        print('cross-run: the one-thread stream differs run to run (%s vs %s: time-driven content), so only the in-run order proof applies' % (got['serial']['digest'], got['serial2']['digest']))
    if got['serial']['ms'] and s['ms']:
        print('timing (this PC, post to handled, the last render included): one thread %.3f ms a frame, split %.3f ms a frame (x%.2f)' % (got['serial']['ms'], s['ms'], got['serial']['ms'] / s['ms']))
    print('host_split_rig: %s' % ('FAIL' if bad else 'PASS'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
