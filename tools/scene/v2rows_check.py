#!/usr/bin/env python3
r"""S115 V2ROWS (docs\research\s115\V2ROWS.md): the Arena Viewer writes the GAME's scene-record rows. Proven against a game record with the
scene-record diff (tools\scene\rsc_diff.cpp, driven by tools\scene\recdiff.py): the viewer, hidden, loads the record's arena and its visible
wrestlers (each with the game's model key and character slot) and writes its record; the arena and wrestler families must PAIR row for row.

    py -I tools\scene\v2rows_check.py [--root DIR] [--game DIR] [--record GAME.rsc] [--out DIR]

PASS needs, in rsc_diff's report of the game record against the viewer's:
  - the arena family pairs: equal + differ >= 1 (rows found in both records under the same "arena:slot:K" id);
  - every visible wrestler of the game pairs (wrestlers: game rows > 0, only-game 0, equal + differ = game rows) and carries the game's own object id
    (no `id` difference: "actor:slot:N").
The planted twin: a viewer record in the S101 form (ONE whole-arena object "arena:N", no wrestler: tools\scene\crowd_make.exe's ref.rsc) diffed
against the same game record must FAIL the same judge.
Needs out\tools\rsc_diff.exe (tools\scene\build_rsc_diff.ps1), out\tools\crowd_make.exe (tools\scene\build_rsc.ps1) and the viewer
out\tools\wwe2k14_assets.exe (tools\assets\build_viewer.ps1) under --root. 0 game runs; the viewer runs hidden once (inside recdiff.py).
Exit 0 = PASS; 1 = FAIL (named)."""
import argparse
import glob
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
# the main checkout (a landing worktree sits at <main>\out\wt\<name>): the game record and the game files live there
_UP = os.path.normpath(os.path.join(REPO, '..', '..', '..'))
MAIN = os.environ.get('RDR_MAIN_CHECKOUT') or (_UP if os.path.basename(os.path.dirname(REPO)).lower() == 'wt' else REPO)
RECORD = os.path.join('out', 'exe', 'lane-s108tip-9986ecb2e', 'captures', '002_p11244', 'after_1900.rsc')   # arena 5, four visible wrestlers (slots 0 1 7 8)
FAMILY = re.compile(r'^FAMILY (.+?) \| (.+?) \| game (\d+) \| viewer (\d+) \| equal (\d+) \| differ (\d+) \| only-game (\d+) \| only-viewer (\d+)$')
ID_DIFF = re.compile(r'^  DIFF wrestlers \| [^|]+ \| id \| ')


def judge(text):
    """(ok, reasons) for one rsc_diff report."""
    fams = {}
    for line in text.splitlines():
        m = FAMILY.match(line)
        if m:
            fams[m.group(1)] = [int(x) for x in m.groups()[2:]]   # game, viewer, equal, differ, only-game, only-viewer
    why = []
    a = fams.get('arena')
    if not a:
        why.append('no arena family in the report')
    elif a[2] + a[3] < 1:
        why.append('arena: no row pairs (game %d, viewer %d, only-game %d, only-viewer %d)' % (a[0], a[1], a[4], a[5]))
    w = fams.get('wrestlers')
    if not w:
        why.append('no wrestlers family in the report')
    else:
        if w[0] == 0:
            why.append('wrestlers: the game record has no wrestler row (a wrong record?)')
        if w[4] or w[2] + w[3] != w[0]:
            why.append('wrestlers: %d of %d game rows pair (only-game %d, only-viewer %d)' % (w[2] + w[3], w[0], w[4], w[5]))
        ids = [ln.strip() for ln in text.splitlines() if ID_DIFF.match(ln)]
        if ids:
            why.append('wrestlers: %d row(s) with another object id than the game\'s (e.g. %s)' % (len(ids), ids[0]))
    return not why, why


def run(cmd, timeout=3600):
    p = subprocess.run(cmd, capture_output=True, text=True, errors='replace', timeout=timeout)
    return p.returncode, p.stdout + p.stderr


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=REPO)
    ap.add_argument('--game', default=os.path.join(MAIN, 'game_data', 'extracted'))
    ap.add_argument('--record', default=os.path.join(MAIN, RECORD))
    ap.add_argument('--out', default='')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    tools = os.path.join(root, 'out', 'tools')
    diff, crowd_make = os.path.join(tools, 'rsc_diff.exe'), os.path.join(tools, 'crowd_make.exe')
    out = os.path.abspath(a.out) if a.out else os.path.join(root, 'out', 's115', 'v2rows')
    os.makedirs(out, exist_ok=True)
    for need in (diff, crowd_make, os.path.join(tools, 'wwe2k14_assets.exe'), a.record, a.game):
        if not os.path.exists(need):
            print('FAIL  missing: %s' % need)
            return 1
    rc, so = run([diff, '--inputs', a.record])
    if rc != 0:
        print('FAIL  rsc_diff --inputs %s: exit %d: %s' % (a.record, rc, so.strip()[-300:]))
        return 1
    arena = json.loads(so)['arena']
    fails = []

    # 1. the viewer's record of the same scene (recdiff.py: one hidden viewer run, the arena + each wrestler by model key and slot) against the game's
    rdir = os.path.join(out, 'recdiff')
    for old in glob.glob(os.path.join(rdir, 'reports', '*.txt')):
        os.remove(old)
    rc, text = run([sys.executable, '-I', os.path.join(HERE, 'recdiff.py'), a.record, '--root', root, '--game', a.game, '--out', rdir, '--fresh'])
    with open(os.path.join(out, 'recdiff.out.txt'), 'w', errors='replace') as f:
        f.write(text)
    reports = glob.glob(os.path.join(rdir, 'reports', '*.txt'))
    if rc != 0 or len(reports) != 1:
        print('FAIL  recdiff.py exit %d, %d report(s); see %s' % (rc, len(reports), os.path.join(out, 'recdiff.out.txt')))
        return 1
    report = open(reports[0], errors='replace').read()
    ok, why = judge(report)
    fam = [ln for ln in report.splitlines() if ln.startswith('FAMILY arena ') or ln.startswith('FAMILY wrestlers ')]
    print(('PASS' if ok else 'FAIL') + '  the viewer\'s record pairs with the game\'s (%s): %s' % (os.path.basename(a.record), '; '.join(why) if why else ' / '.join(fam)))
    if not ok:
        fails.append('the viewer record does not pair')

    # 2. the planted twin: the S101 form (one whole-arena object, no wrestler) must fail the same judge
    tdir = os.path.join(out, 'twin')
    os.makedirs(tdir, exist_ok=True)
    rc, text = run([crowd_make, '--game', a.game, '--arena', str(arena), '--out', tdir], timeout=900)
    ref = os.path.join(tdir, 'ref.rsc')
    if rc != 0 or not os.path.exists(ref):
        print('FAIL  crowd_make wrote no ref.rsc (exit %d): %s' % (rc, text.strip()[-300:]))
        return 1
    rc, twin = run([diff, a.record, ref])
    with open(os.path.join(tdir, 'report.txt'), 'w', errors='replace') as f:
        f.write(twin)
    tok, twhy = judge(twin) if rc == 0 else (True, ['rsc_diff exit %d' % rc])
    print(('PASS' if not tok and rc == 0 else 'FAIL') + '  planted twin (the S101 whole-arena form) fails the judge: %s' % ('; '.join(twhy) if twhy else 'it PASSED: the judge cannot tell the forms apart'))
    if tok or rc != 0:
        fails.append('the planted twin was not caught')
    print('v2rows_check: %s%s' % ('PASS' if not fails else 'FAIL', '' if not fails else ' (' + '; '.join(fails) + ')'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
