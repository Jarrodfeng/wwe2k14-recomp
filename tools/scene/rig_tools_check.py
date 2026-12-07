#!/usr/bin/env python3
r"""S115 RIGTOOLS proof (docs\research\s115\RIGTOOLS.md): the two rig tools re-find S112 CROWDBAND. Offline, 0 game runs; needs out\tools\host_rig.exe.

  py -I tools\scene\rig_tools_check.py [--capture brock_losswin] [--frames 120,160] [--box 1036,0,1279,44] [--size 1280x720] [--skip-gpu]

1. rig_lifetime.py --selftest (no GPU): the lint on synthetic dumps (the pre-fix grab pattern fails, also with no halfway flag; the fixed one passes; intended pairs pass).
2. WHO (tools\scene\who.py, one host_rig --mode ref run): on brock_losswin record 120, the band CROWDBAND found by a bisect, (1036,0)-(1279,44), must be named as the
   stage screen: in the pass that writes the live grab's source (the frame's tick copy, FrontEnd::Record: scene colour -> FrontEnd::live_screen_), the draw the box SHOWS
   (who.py's COVER: the largest last-writer lower bound, at least half the box) is a "slot 80N" part (800-809) that samples the grab's destination. (The draw that WROTE
   the most samples is the arena wall drawn first, under the screen: S115 review.)
2b. PICTURE: the ref picture of that record with --step-dump is byte-identical to the one without (the dump only reads).
3. LIFETIME (host_rig --mode host --tween --step-dump): today's tree passes the HALFWAY-FEEDS-HISTORY lint; the same run with --tween-plant halfway_off (the halfway
   frame's flag left false = the renderer's step behaviour before CROWDBAND's fix: the tick copy runs in both renders) FAILS it, naming FrontEnd::live_screen_ and a
   slot 80N reader. Both dumps keep the view of live_screen_ (printed).
Exit 0 = every check passes, 1 = a check failed, 2 = no rig / capture.
"""
import argparse
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rig_lifetime  # noqa: E402
import who  # noqa: E402

ROOT = who.ROOT
SLOT_SCREEN = re.compile(r'\bslot 80\d\b')


def check_who(a, bad):
    t0 = time.time()
    res = who.run_who(a.capture, int(a.frames.split(',')[0]), a.box, a.size, 'ref', a.exe, os.path.join(a.out, 'who'))
    dt = time.time() - t0
    if not res['ok']:
        print('FAIL who: the rig run failed (%s)\n%s' % (res['why'], res.get('text', '')[-1500:]))
        return bad + 1
    an = who.who_analyze(res['rows'], res['labels'], res['renders'], res['head']['serial'])
    for ln in who.report(a.capture, int(a.frames.split(',')[0]), res['head'], an, res['renders']):
        print('  | ' + ln)
    render = an['render']
    why = ''
    if render is None:
        why = 'the step dump has no line for the who render r%d' % res['head']['serial']
    else:
        grabs = [st for st in render['steps'] if st['k'] == 'copy' and st.get('tick_copy') and st.get('ran')]
        if not grabs:
            why = 'the who render ran no tick copy (no stage screen grab in this record?)'
        else:
            g = grabs[-1]
            src, dst = g['r'][0][0], g['w'][0]
            writer = None
            for st in render['steps'][:g['s']]:
                if st['k'] == 'pass' and st.get('ran') and src in st.get('w', []):
                    writer = st
            p = an['by_pass'].get(writer['i']) if writer else None
            if not p:
                why = 'no who rows in the pass that writes the grab source img %d' % src
            else:
                cov = p['cover']
                lab = res['labels'].get(cov['draw'], '')
                share = 100.0 * cov['last_lb'] / max(1, cov['box_px'])
                ok = bool(SLOT_SCREEN.search(lab)) and dst in cov['reads'] and share >= 50.0 and not res['head']['overflow']
                print('%s who [%s %s box %s]: in %.1f s, one rig run: the scene pass (step %d -> %s) shows draw %d (%s) last on >= %.1f %% of the box (the most samples: draw %d); '
                      'it samples %s, the destination of the tick copy step %d (%s -> live grab)' % ('PASS' if ok else 'FAIL', a.capture, a.frames.split(',')[0], a.box, dt, writer['s'],
                                                                                                    who.iname(an['facts'], src), cov['draw'], lab or 'no label', share, p['most']['draw'],
                                                                                                    who.iname(an['facts'], dst), g['s'], who.iname(an['facts'], src)))
                return bad + (0 if ok else 1)
    print('FAIL who: %s' % why)
    return bad + 1


def check_picture(a, bad):
    """The step dump (and the draw labels it turns on) only READS: the ref picture with --step-dump is byte-identical to the one without (S115 review). The who box is not
    checked here: a who render is not a picture by design (who.py)."""
    exe = who.find_exe(ROOT, a.exe)
    cap = who.capture_dir(ROOT, a.capture)
    game = os.path.join(who.main_checkout(ROOT), 'game_data', 'extracted')
    frame = a.frames.split(',')[0]
    pics = []
    for arm in ('plain', 'dump'):
        od = os.path.join(a.out, 'picture_' + arm)
        os.makedirs(od, exist_ok=True)
        png = os.path.join(od, 'ref_%s.png' % frame)
        if os.path.exists(png):
            os.remove(png)
        cmd = [exe, '--mode', 'ref', '--scene', os.path.join(cap, 'scene'), '--game', game, '--out', od, '--frames', frame, '--size', a.size]
        if arm == 'dump':
            cmd += ['--step-dump', os.path.join(od, 'steps.jsonl')]
        p = subprocess.run(cmd, capture_output=True, text=True, errors='replace', timeout=900)
        if p.returncode != 0 or not os.path.exists(png):
            print('FAIL picture: the %s ref run failed (exit %d)\n%s' % (arm, p.returncode, ((p.stdout or '') + (p.stderr or ''))[-1500:]))
            return bad + 1
        with open(png, 'rb') as f:
            pics.append(f.read())
    ok = pics[0] == pics[1]
    print('%s picture [%s %s ref]: the picture with --step-dump is %s the one without (%d bytes)' % ('PASS' if ok else 'FAIL', a.capture, frame,
                                                                                               'byte-identical to' if ok else 'DIFFERENT from', len(pics[0])))
    return bad + (0 if ok else 1)


def run_tween(a, plant, od):
    exe = who.find_exe(ROOT, a.exe)
    cap = who.capture_dir(ROOT, a.capture)
    game = os.path.join(who.main_checkout(ROOT), 'game_data', 'extracted')
    os.makedirs(od, exist_ok=True)
    dump = os.path.join(od, 'steps.jsonl')
    cmd = [exe, '--mode', 'host', '--tween', '--scene', os.path.join(cap, 'scene'), '--game', game, '--frames', a.frames, '--size', a.size, '--out', od, '--step-dump', dump]
    if plant:
        cmd += ['--tween-plant', plant]
    t0 = time.time()
    p = subprocess.run(cmd, capture_output=True, text=True, errors='replace', timeout=1800)
    return p.returncode, (p.stdout or '') + (p.stderr or ''), dump, time.time() - t0


def check_lifetime(a, bad):
    for plant in ('', 'halfway_off'):
        od = os.path.join(a.out, 'tween_' + (plant or 'tip'))
        rc, text, dump, dt = run_tween(a, plant, od)
        if rc != 0 or not os.path.exists(dump):
            print('FAIL lifetime%s: the host tween run failed (exit %d)\n%s' % (' (' + plant + ')' if plant else '', rc, text[-1500:]))
            bad += 1
            continue
        renders = rig_lifetime.load(dump)
        fails, warns, notes = rig_lifetime.lint(renders, rig_lifetime.read_intended(rig_lifetime.DEFAULT_INTENDED))
        facts = rig_lifetime.facts_of(renders)
        grab = rig_lifetime.match_images(facts, ['live_screen_'])
        v = rig_lifetime.view(renders, grab)
        print('  | %s' % notes[0])
        for ln in v[:1] + v[-14:]:   # the image line and the last renders (the measured pass)
            print('  | ' + ln)
        for x in warns[:4]:
            print('  | WARN ' + x)
        if not plant:
            ok = not fails and bool(grab)
            print('%s lifetime [today\'s tree, %s %s, %.1f s]: the HALFWAY-FEEDS-HISTORY lint passes (%d failures, %d warnings; live_screen_ %s)' % (
                'PASS' if ok else 'FAIL', a.capture, a.frames, dt, len(fails), len(warns), 'found' if grab else 'NOT in the dump'))
            for x in fails[:4]:
                print('  | FAIL ' + x)
        else:
            hit = [x for x in fails if 'live_screen_' in x and SLOT_SCREEN.search(x)]
            ok = bool(hit)
            print('%s lifetime twin [halfway_off = the steps before CROWDBAND\'s fix, %.1f s]: the lint FAILS on the grab (%d failures, %d naming live_screen_ read by a slot 80N draw)' % (
                'PASS' if ok else 'FAIL', dt, len(fails), len(hit)))
            for x in (hit or fails)[:2]:
                print('  | ' + x)
        bad += 0 if ok else 1
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--capture', default='brock_losswin')
    ap.add_argument('--frames', default='120,160')
    ap.add_argument('--box', default='1036,0,1279,44')
    ap.add_argument('--size', default='1280x720')
    ap.add_argument('--exe', default='')
    ap.add_argument('--out', default=os.path.join(ROOT, 'out', 'rig', 'rigtools'))
    ap.add_argument('--skip-gpu', action='store_true')
    a = ap.parse_args()
    bad = 0
    rc = rig_lifetime.selftest()
    bad += 1 if rc else 0
    bad += 1 if who.selftest() else 0
    if a.skip_gpu:
        print('rig tools check: %d failed (selftest only)' % bad)
        return 1 if bad else 0
    if not who.find_exe(ROOT, a.exe):
        print('FAIL: no host_rig.exe (pwsh -NoProfile -File tools\\scene\\build_host_rig.ps1)')
        return 2
    if not os.path.isdir(os.path.join(who.capture_dir(ROOT, a.capture), 'scene')):
        print('FAIL: no capture %s' % who.capture_dir(ROOT, a.capture))
        return 2
    bad = check_who(a, bad)
    bad = check_picture(a, bad)
    bad = check_lifetime(a, bad)
    print('rig tools check: %d failed' % bad)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
