#!/usr/bin/env python3
r"""S115 RECDIFF (docs\research\s115\RECDIFF.md): the whole-game scene-record diff. Two independent writers of one format: the GAME writes the scene
record live (src\scene_live\*_contrib.h; saved as .rsc by the capture sink or SceneHost::RequestRecordSave) and the Arena Viewer writes it from the
files (src\assets\view\scene_writer.h SceneWriter::Fill). For each game record this tool takes the run-time inputs the viewer cannot know (the arena
id, the visible wrestlers and the model keys of their attires: `rsc_diff --inputs`), has the viewer, hidden, load the same scene and write its record
(the `record` command), and diffs the two family by family, row by row, field by field (`rsc_diff GAME VIEWER`): rows equal / differ / only in one,
every difference with its field, both values and both writers. Borrowed families (camera, pose, crowd, particles, the game's run-time rows) are
counted, never "equal"; families no viewer lane writes yet are counted with their lane.

    py -I tools\scene\recdiff.py [RECORD.rsc | FOLDER ...] [--search DIR] [--root DIR] [--viewer EXE] [--backend NAME] [--game DIR] [--out DIR]
                                 [--all-frames] [--fresh] [--max N]

No RECORD / FOLDER: SWEEP every game record under --search (default: the main checkout's out\, without worktrees (out\wt), notes, proof logs
and this tool's own output): one record per capture folder (its last frame_NNNNNN.rsc; --all-frames = every one) and every other .rsc (SceneHost's
saved records). A FOLDER argument is swept the same way.
ONE hidden viewer run writes the viewer records of every distinct input set (arena + wrestlers); they are kept in --out\viewer\ and reused while
they are newer than the viewer exe (--fresh = write them again), so a sweep after the first run takes seconds.
Reports: --out\reports\<record>.txt (rsc_diff's whole report); stdout: one line per record (per compared family equal/differ/only-game/only-viewer)
and the totals per family.
Needs: out\tools\rsc_diff.exe (tools\scene\build_rsc_diff.ps1); the viewer out\tools\wwe2k14_assets.exe (tools\assets\build_viewer.ps1; it must hold
SceneWriter, S115 V2WRITER, and the `load ... "model_key"` argument, S115 RECDIFF); the game files (the main checkout's game_data\extracted).
0 game runs; the viewer runs hidden only. Exit 0 = every picked record was diffed; 1 = a tool step failed (named); 2 = nothing to diff.
"""
import argparse
import hashlib
import json
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
MAIN = os.environ.get('RDR_MAIN_CHECKOUT') or REPO
FRAME = re.compile(r'^frame_\d+\.rsc$', re.I)
PRUNE = {'wt', 'notes', 'prove', 'recdiff'}   # worktrees (and the bisect's), staged notes, proof logs, this tool's own output
LABEL = re.compile(r'^wrestler (\d+) attire (\d+)')
FAMILY = re.compile(r'^FAMILY (.+?) \| (.+?) \| game (\d+) \| viewer (\d+) \| equal (\d+) \| differ (\d+) \| only-game (\d+) \| only-viewer (\d+)$')


def pick(folder, all_frames):
    """The records of one folder tree: per directory the last frame_NNNNNN.rsc (or all) and every other .rsc."""
    out = []
    for d, dirs, files in os.walk(folder):
        dirs[:] = sorted(x for x in dirs if x.lower() not in PRUNE)
        frames = sorted(f for f in files if FRAME.match(f))
        others = sorted(f for f in files if f.lower().endswith('.rsc') and not FRAME.match(f))
        out += [os.path.join(d, f) for f in others + (frames if all_frames else frames[-1:])]
    return out


def run(cmd, timeout=600):
    p = subprocess.run(cmd, capture_output=True, text=True, errors='replace', timeout=timeout)
    return p.returncode, p.stdout, p.stderr


def signature(inp):
    """The scene the viewer must write: the arena and the wrestlers in record order (repeats pair by order in rsc_diff)."""
    ws = [(w['id'], w['model_key'], w['attire'], slot_of(w['object'])) for w in inp['wrestlers'] if w['model_key'] >= 0 or w['attire'] >= 0]
    # (the exact asset names join the key: a tagged entry, "model_key:K/c:..", gets its own viewer record, so its alias is always written)
    text = json.dumps({'arena': inp['arena'], 'wrestlers': ws, 'assets': [w['asset'] for w in inp['wrestlers']]}, sort_keys=True)
    return hashlib.sha1(text.encode()).hexdigest()[:12], ws


def slot_of(obj):
    """S115 V2ROWS: the game's character slot of a wrestler row ("actor:slot:N" -> N; -1 = none): the viewer writes the same id when told it."""
    m = re.match(r'^actor:slot:(\d+)$', obj or '')
    return int(m.group(1)) if m else -1


def viewer_commands(arena, ws, rsc):
    """(command, what) pairs for one scene: clear, the arena, each wrestler by its model key (and its game slot), the record."""
    plan = [({'cmd': 'clear'}, ('clear', None))]
    if arena >= 0:
        plan.append(({'cmd': 'load', 'kind': 'arena', 'id': arena}, ('arena', arena)))
    for (wid, key, attire, slot) in ws:
        c = {'cmd': 'add', 'kind': 'wrestler', 'id': wid}
        if key >= 0:
            c['model_key'] = key
        else:
            c['attire'] = attire
        if slot >= 0:
            c['slot'] = slot
        plan.append((c, ('wrestler', (wid, key, attire, slot))))
    plan.append(({'cmd': 'record', 'path': rsc}, ('record', None)))
    return plan


def write_viewer_records(todo, viewer, backend, game, vdir):
    """ONE hidden viewer run for every scene in todo {sig: (arena, ws, game_assets)}; writes vdir\\<sig>.rsc and vdir\\<sig>.json (aliases, notes)."""
    script = os.path.join(vdir, 'viewer.jsonl')
    plans = []
    with open(script, 'w') as f:
        for sig, (arena, ws, _) in sorted(todo.items()):
            rsc = os.path.join(vdir, sig + '.rsc')
            if os.path.exists(rsc):
                os.remove(rsc)
            plan = viewer_commands(arena, ws, rsc)
            plans.append((sig, plan))
            for c, _ in plan:
                f.write(json.dumps(c) + '\n')
        f.write(json.dumps({'cmd': 'quit'}) + '\n')
    cmd = [viewer, '--game', game, '--script', script, '--exit', '--hidden'] + (['--backend', backend] if backend else [])
    t0 = time.time()
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, errors='replace', timeout=3600)
        text, rc = p.stdout + p.stderr, p.returncode
    except subprocess.TimeoutExpired as e:
        text, rc = (e.stdout or '') if isinstance(e.stdout, str) else '', 'timeout'
    with open(os.path.join(vdir, 'viewer.out.txt'), 'w', errors='replace') as f:
        f.write(text)
    replies = []
    for line in text.splitlines():   # (the replies come in command order, one JSON line each; log lines never start with {"ok")
        if line.startswith('{"ok"'):
            try:
                replies.append(json.loads(line))
            except ValueError:
                replies.append({'ok': False, 'error': 'an unreadable reply: ' + line[:120]})
    k = 0
    for sig, plan in plans:
        aliases, notes = {}, []
        game_assets = todo[sig][2]
        for c, (what, arg) in plan:
            r = replies[k] if k < len(replies) else {'ok': False, 'error': 'no reply (the viewer stopped: exit %s)' % rc}
            k += 1
            if not r.get('ok'):
                notes.append('the viewer could not %s %s: %s' % (c['cmd'], json.dumps(arg) if arg is not None else '', r.get('error', '?')))
                continue
            if what == 'wrestler':
                m = LABEL.match(r.get('label', ''))
                wid, key, _, _ = arg
                if m and key >= 0:   # the game names the model by its key, the viewer by its attire ordinal: one model, two names
                    for ga in game_assets.get((wid, key), []):
                        aliases[ga] = 'pac\\ch\\ch%03d.pac|attire|%s' % (int(m.group(1)), m.group(2))
        rsc = os.path.join(vdir, sig + '.rsc')
        with open(os.path.join(vdir, sig + '.json'), 'w') as f:
            json.dump({'aliases': aliases, 'notes': notes, 'ok': os.path.exists(rsc)}, f, indent=1)
    print('viewer: %d scene(s) written in %.1f s (exit %s; log %s)' % (len(plans), time.time() - t0, rc, os.path.join(vdir, 'viewer.out.txt')))
    return rc == 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('paths', nargs='*', help='game records (.rsc) or folders to sweep; none = sweep --search')
    ap.add_argument('--root', default=REPO, help='the checkout whose out\\tools holds rsc_diff.exe and the viewer')
    ap.add_argument('--search', default=os.path.join(MAIN, 'out'))
    ap.add_argument('--viewer', default='')
    ap.add_argument('--backend', default='')
    ap.add_argument('--game', default=os.path.join(MAIN, 'game_data', 'extracted'))
    ap.add_argument('--out', default='')
    ap.add_argument('--all-frames', action='store_true')
    ap.add_argument('--fresh', action='store_true')
    ap.add_argument('--max', type=int, default=40)
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    diff = os.path.join(root, 'out', 'tools', 'rsc_diff.exe')
    viewer = os.path.abspath(a.viewer) if a.viewer else os.path.join(root, 'out', 'tools', 'wwe2k14_assets.exe')
    game = os.path.abspath(a.game)
    out = os.path.abspath(a.out) if a.out else os.path.join(root, 'out', 's115', 'recdiff')
    vdir, rdir = os.path.join(out, 'viewer'), os.path.join(out, 'reports')
    os.makedirs(vdir, exist_ok=True)
    os.makedirs(rdir, exist_ok=True)
    for need in (diff, viewer, game):
        if not os.path.exists(need):
            print('FAIL  missing: %s (rsc_diff: pwsh -NoProfile -File tools\\scene\\build_rsc_diff.ps1; viewer: tools\\assets\\build_viewer.ps1; --game)' % need)
            return 1

    records = []
    for p in (a.paths or [a.search]):
        p = os.path.abspath(p)
        records += pick(p, a.all_frames) if os.path.isdir(p) else [p]
    records = sorted(set(records))
    bad = 0
    picked = []   # (record, inputs, sig)
    skipped = {}
    for rec in records:
        rc, so, se = run([diff, '--inputs', rec])
        if rc != 0:
            skipped.setdefault('does not read (%s)' % se.strip()[:80], []).append(rec)
            continue
        inp = json.loads(so)
        if inp['source'] != 1:
            skipped.setdefault('not a game record (source %d)' % inp['source'], []).append(rec)
            continue
        if inp['arena'] >= 200:
            skipped.setdefault('a created arena (200-249): the viewer loads those from the save, not swept', []).append(rec)
            continue
        sig, ws = signature(inp)
        if inp['arena'] < 0 and not ws:
            skipped.setdefault('no arena and no wrestler: nothing the viewer writes from the files', []).append(rec)
            continue
        picked.append((rec, inp, sig))
    for why, recs in sorted(skipped.items()):
        print('skip %d record(s): %s (e.g. %s)' % (len(recs), why, os.path.relpath(recs[0], MAIN) if recs[0].startswith(MAIN) else recs[0]))
    if not picked:
        print('recdiff: nothing to diff (%d record(s) found, none a game scene the viewer can write)' % len(records))
        return 2

    # the viewer records: one per distinct scene, reused while newer than the viewer exe
    vtime = os.path.getmtime(viewer)
    todo = {}
    for rec, inp, sig in picked:
        rsc, side = os.path.join(vdir, sig + '.rsc'), os.path.join(vdir, sig + '.json')
        fresh = os.path.exists(rsc) and os.path.exists(side) and os.path.getmtime(rsc) > vtime and not a.fresh
        if fresh and sig not in todo:
            continue
        entry = todo.setdefault(sig, (inp['arena'], signature(inp)[1], {}))
        for w in inp['wrestlers']:
            entry[2].setdefault((w['id'], w['model_key']), [])
            if w['asset'] not in entry[2][(w['id'], w['model_key'])]:
                entry[2][(w['id'], w['model_key'])].append(w['asset'])
    if todo and not write_viewer_records(todo, viewer, a.backend, game, vdir):
        print('FAIL  the viewer run did not end cleanly (see %s)' % os.path.join(vdir, 'viewer.out.txt'))
        bad += 1

    totals = {}
    for rec, inp, sig in picked:
        rsc, side = os.path.join(vdir, sig + '.rsc'), os.path.join(vdir, sig + '.json')
        meta = json.load(open(side)) if os.path.exists(side) else {'aliases': {}, 'notes': ['no viewer side file'], 'ok': False}
        name = os.path.relpath(rec, MAIN) if rec.startswith(MAIN) else rec
        who = ' '.join('ch%d' % w['id'] for w in inp['wrestlers'])
        if not os.path.exists(rsc):
            print('FAIL  %s: the viewer wrote no record of arena %d + %s: %s' % (name, inp['arena'], who or 'no wrestler', '; '.join(meta['notes']) or '?'))
            bad += 1
            continue
        cmd = [diff, rec, rsc, '--max', str(a.max)]
        for g, v in sorted(meta['aliases'].items()):
            cmd += ['--alias', '%s=%s' % (g, v)]
        rc, so, se = run(cmd)
        report = os.path.join(rdir, re.sub(r'[\\/:]+', '_', name) + '.txt')
        with open(report, 'w', errors='replace') as f:
            f.write(so + se)
            for n in meta['notes']:
                f.write('VIEWER NOTE %s\n' % n)
        if rc != 0:
            print('FAIL  %s: rsc_diff exit %d: %s' % (name, rc, se.strip()[:200]))
            bad += 1
            continue
        cells = []
        for line in so.splitlines():
            m = FAMILY.match(line)
            if not m:
                continue
            fam, mode = m.group(1), m.group(2)
            n = [int(x) for x in m.groups()[2:]]
            t = totals.setdefault(fam, [mode, 0, 0, 0, 0, 0, 0, 0])
            for i in range(6):   # game rows, viewer rows, equal, differ, only-game, only-viewer
                t[1 + i] += n[i]
            t[7] += 1
            if mode == 'compared' and (n[0] or n[1]):
                cells.append('%s %d/%d/%d/%d' % (fam, n[2], n[3], n[4], n[5]))
        print('REC %s  arena %d  %s  | %s%s' % (name, inp['arena'], who or '-', '  '.join(cells),
                                                 ('  [viewer: ' + '; '.join(meta['notes']) + ']') if meta['notes'] else ''))
    print('per family over %d record(s) (compared: equal/differ/only-game/only-viewer rows; others: their rows, never "equal"):' % len(picked))
    for fam, t in totals.items():
        if t[0] == 'compared':
            print('  %-15s compared   equal %d  differ %d  only-game %d  only-viewer %d' % (fam, t[3], t[4], t[5], t[6]))
        else:
            print('  %-15s %s   game rows %d  viewer rows %d' % (fam, t[0], t[1], t[2]))
    print('reports in %s; viewer records in %s' % (rdir, vdir))
    print('recdiff: %d record(s) diffed, %d failed' % (len(picked) - bad, bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
