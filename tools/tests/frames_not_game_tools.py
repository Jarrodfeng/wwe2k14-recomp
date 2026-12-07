"""S115 BGFRAME review: the PC tools that take fps from the t_seconds span (rate_check.py, ab_runs.py, ab_verdict.py window_numbers) honour a
frames csv row whose not_game cell is 1 (src/frame_stats.cpp: the app out of front, a harness pause): the row is no sample AND its length is
not the game's time, so it leaves the span too. Planted twin: the same csv with the cell 0 must read slow (so a tool that ignores the column,
or drops the row but keeps its time in the span, FAILs here).
    py -I tools\\tests\\frames_not_game_tools.py"""
import contextlib
import importlib.util
import io
import os
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FAILS = []


def check(ok, name, detail):
    print('%s  %-46s %s' % ('PASS' if ok else 'FAIL', name, detail))
    if not ok:
        FAILS.append(name)


def load(rel, name):
    spec = importlib.util.spec_from_file_location(name, ROOT / rel)
    mod = importlib.util.module_from_spec(spec)
    sys.path.insert(0, str((ROOT / rel).parent))
    spec.loader.exec_module(mod)
    return mod


def write_run(d, mark):
    """frames 2..3000 at 16.7 ms, frame 1500 is 48000 ms (marked `mark`); the match anchor (M3.PAC) at frame 100."""
    with open(os.path.join(d, 'wwe2k14_001.log'), 'w', encoding='utf-8') as f:
        f.write("[wwe2k14][file] open 'game:\\\\M3.PAC' -> 0x00000001 frame=100\n")
    t = 0.0
    rows = ['frame,t_seconds,frame_ms,presented,not_game']
    for fr in range(2, 3001):
        ms = 48000.0 if fr == 1500 else 16.7
        t += ms / 1000.0
        rows.append('%d,%.3f,%.3f,1,%d' % (fr, t, ms, mark if fr == 1500 else 0))
    path = os.path.join(d, 'frames_001.csv')
    with open(path, 'w', encoding='utf-8', newline='') as f:
        f.write('\n'.join(rows) + '\n')
    with open(os.path.join(d, 'cpframes_001.csv'), 'w', encoding='utf-8') as f:
        f.write('guest_frame,busy\n')
    return path


GAME_FPS = 1000.0 / 16.7


def main():
    rate = load('tools/bench/rate_check.py', 'rate_check_t')
    runs = load('tools/perf/ab_runs.py', 'ab_runs_t')
    verdict = load('tools/bench/ab_verdict.py', 'ab_verdict_t')
    for mark in (1, 0):
        with tempfile.TemporaryDirectory() as d:
            csvp = write_run(d, mark)
            # rate_check.py: the match scene (M3.PAC .. the last frame)
            rate.L = d
            out = io.StringIO()
            argv = sys.argv
            sys.argv = ['rate_check.py', '1', '--hz', '60']
            try:
                with contextlib.redirect_stdout(out):
                    rate.main()
            finally:
                sys.argv = argv
            line = next((ln for ln in out.getvalue().splitlines() if ln.startswith('match')), '')
            fps = float(line.split()[3]) if line else -1.0
            # ab_runs.py scenes_of: the match (M3.PAC + 200 .. the last frame)
            runs.L, runs.R = d, d
            fps2 = runs.scenes_of('001').get('match', {}).get('fps', -1.0)
            # ab_verdict.py: shown fps over the window
            fps3 = verdict.window_numbers(verdict.read_frames(csvp))['shown fps'] or -1.0
            for name, v in (('rate_check', fps), ('ab_runs', fps2), ('ab_verdict', fps3)):
                if mark:
                    check(abs(v - GAME_FPS) < 0.2, '%s.marked_row_out_of_span' % name, '%.2f fps (the game: %.2f)' % (v, GAME_FPS))
                else:
                    check(0 < v < 40, '%s.twin_unmarked_row_counted' % name, '%.2f fps (planted twin: the 48 s row is in the span)' % v)
    print('%s: %d failed' % ('FAIL' if FAILS else 'PASS', len(FAILS)))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
