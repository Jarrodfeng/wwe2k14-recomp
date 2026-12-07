r"""S115 TECAAPAINT: ONE hidden viewer launch (wwe2k14_assets.exe --hidden: never on screen, no focus) that loads a created arena of a TEST
save mirror (never the player's real save) and saves shots of it, to look at the player's paint and logos (src\assets\created_arena_paint.h,
applied by loader_seam_game.cpp LoadCreated). 0 game runs; the save is only read.
  py -I tools\assets\created_arena_paint_shot.py [--save DIR] [--id 200] [--out DIR]
Defaults: the TEST mirror out\bench\userdata_caa2 (this checkout's, else the main checkout's), id 200, shots under out\created_arena_paint_test\shots.
Prints the load answer (its label ends with the paint summary "[paint: N categories, ...]"; its warnings carry the paint's holes) and one line
per shot. Exit 0 = the arena loaded with a paint summary and every shot was written."""
import argparse
import json
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import viewer_link  # noqa: E402

MAIN = r'C:\Users\Jarrod\wwe2k14-recomp'   # the main checkout: the bench mirrors and game_data live there (a landing worktree has neither)
PRESETS = ('ring', 'three_quarter', 'close', 'front')


def first_dir(*cands):
    for c in cands:
        if c and os.path.isdir(c):
            return c
    return None


class SaveViewer(viewer_link.Viewer):
    """viewer_link.Viewer plus --user-data (the save whose created arenas join the arena list)."""

    def __init__(self, user_data, **kw):
        super().__init__(**kw)
        self.user_data = user_data

    def start(self, hidden=True):
        self.stop()
        self.proc = subprocess.Popen([self.exe, '--game', self.game, '--pipe', self.name, '--size', '1280x720', '--parent', str(os.getpid()),
                                      '--user-data', self.user_data, '--hidden'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        path = r'\\.\pipe\%s' % self.name
        for _ in range(300):  # 30 s for the pipe to appear
            if self.proc.poll() is not None:
                raise RuntimeError('viewer exited at start (%s)' % self.proc.returncode)
            try:
                self.pipe = open(path, 'r+b', buffering=0)
                return
            except OSError:
                time.sleep(0.1)
        self._kill()
        raise RuntimeError('viewer pipe never appeared')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--save', default=None)
    ap.add_argument('--id', type=int, default=200)
    ap.add_argument('--out', default=None)
    a = ap.parse_args()
    save = a.save or first_dir(os.path.join(viewer_link.REPO, 'out', 'bench', 'userdata_caa2'), os.path.join(MAIN, 'out', 'bench', 'userdata_caa2'))
    game = first_dir(viewer_link.GAME, os.path.join(MAIN, 'game_data', 'extracted'))
    out = os.path.abspath(a.out or os.path.join(viewer_link.REPO, 'out', 'created_arena_paint_test', 'shots'))
    if not save or not game or not os.path.isfile(viewer_link.EXE):
        print('FAIL: missing %s' % ('the TEST save mirror' if not save else 'game_data\\extracted' if not game else viewer_link.EXE))
        return 1
    os.makedirs(out, exist_ok=True)
    v = SaveViewer(save, game=game, name='tecaapaint_shot_%d' % os.getpid())
    bad = 0
    try:
        r = v.send({'cmd': 'load', 'kind': 'arena', 'id': a.id}, timeout=240.0)
        print('load: ' + json.dumps({k: r.get(k) for k in ('ok', 'label', 'textures', 'warnings', 'error')}))
        if not r.get('ok') or '[paint:' not in (r.get('label') or ''):
            print('FAIL: the created arena did not load with a paint summary')
            return 1
        for p in PRESETS:
            path = os.path.join(out, 'arena%d_%s.png' % (a.id, p))
            s = v.send({'cmd': 'shot', 'path': path, 'preset': p, 'w': 1280, 'h': 720}, timeout=120.0)
            ok = bool(s.get('ok')) and os.path.isfile(path)
            print('shot %-14s %s %s' % (p, 'ok  ' if ok else 'FAIL', path if ok else s.get('error')))
            bad += 0 if ok else 1
    finally:
        v.stop()
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
