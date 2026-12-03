r"""S112 QTIMELOG: one line per q call in out\harness\q_calls.log (append-only, tab-separated, ~1 MB cap with one rotation to q_calls.log.1).

Why: the session audit saw trivial verbs take 1-3 minutes (`q show` 119 s, `q fact` 180 s) and q kept no record of why. A line says when, who, which verb,
how long, how it ended, WHAT WAS REBUILT INLINE in that call (and its seconds), and whether the machine was busy.

Line (tab-separated):  time  pid  agent  in  verb  args(80)  wall_s  rc  rebuilds  load
  time      local YYYY-MM-DD HH:MM:SS (the call's end)
  agent     $WWE_AGENT, else the first 8 characters of $CLAUDE_CODE_SESSION_ID (Claude Code sets no per-subagent variable; a subagent has its own session), else empty
  in        `multi` for a question run inside `q multi` (the batch itself is one more line, in empty), else empty
  rebuilds  `name=secs,name=secs` from note_rebuild(name, secs) calls the rebuild sites make during the call (innermost frame: a multi question owns its own)
  load      `cpu=NN% own=S.Ss`: the whole machine's CPU busy share DURING the call (psutil.cpu_times delta) and this process's own CPU seconds. A stall with
            low cpu and low own = waiting (a lock, a held file, disk); high cpu with low own = contention from other processes; own ~ wall = q's own work.

Rules: never fails a call (every error here is swallowed), < 5 ms a call (two cpu_times reads, one append of < 300 bytes).
Entry points: begin(argv) / end(rc) around a call (nest: multi questions), run(fn, argv) = the wrapper for a process, note_rebuild(name, secs), summary(path) for `q calls`.
Selftest: py -I tools\q\qcalllog.py --selftest
"""
import os
import sys
import time

CAP = 1_000_000
_STACK = []
_PATH = [None]


def log_path():
    if _PATH[0]:
        return _PATH[0]
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.dirname(os.path.dirname(here))
    marker = os.sep + os.path.join('.claude', 'worktrees') + os.sep
    if marker in root:      # a worktree logs into the MAIN checkout's out\ (one log for every lane; no git call)
        root = root.split(marker)[0]
    return os.path.join(root, 'out', 'harness', 'q_calls.log')


def _cpu():
    try:
        import psutil
        t = psutil.cpu_times()
        return sum(t) - getattr(t, 'idle', 0), sum(t)
    except Exception:      # noqa: BLE001
        return None


def begin(argv, nested=False):
    try:
        _STACK.append({'t0': time.time(), 'c0': _cpu(), 'p0': time.process_time(), 'argv': list(argv), 'reb': [], 'in': 'multi' if nested else ''})
    except Exception:      # noqa: BLE001
        pass


def note_rebuild(name, secs):
    """a rebuild site calls this once it has rebuilt something inline: name = what, secs = how long (None / 0 = nothing was rebuilt: ignored)"""
    try:
        if secs and _STACK:
            _STACK[-1]['reb'].append((str(name), float(secs)))
    except Exception:      # noqa: BLE001
        pass


def timed(name):
    """decorator for a build function: its wall time is noted as an inline rebuild of `name` (an error still notes the time spent)"""
    def deco(fn):
        def wrapper(*a, **k):
            t = time.time()
            try:
                return fn(*a, **k)
            finally:
                note_rebuild(name, time.time() - t)
        wrapper.__name__, wrapper.__doc__ = fn.__name__, fn.__doc__
        return wrapper
    return deco


def _clean(s):
    return ' '.join(str(s).replace('\t', ' ').split())


def _line(fr, rc):
    wall = time.time() - fr['t0']
    av = fr['argv']
    verb = av[0] if av else ''
    args = _clean(' '.join(av[1:]))[:80]
    load = ''
    c1 = _cpu()
    if c1 and fr['c0']:
        busy, tot = c1[0] - fr['c0'][0], c1[1] - fr['c0'][1]
        load = 'cpu=%d%%' % round(100.0 * busy / tot) if tot > 0 else ''
    load += (' ' if load else '') + 'own=%.1fs' % (time.process_time() - fr['p0'])
    agent = os.environ.get('WWE_AGENT') or os.environ.get('CLAUDE_CODE_SESSION_ID', '')[:8]
    reb = ','.join('%s=%.1f' % (n, s) for n, s in fr['reb'])
    return '\t'.join([time.strftime('%Y-%m-%d %H:%M:%S'), str(os.getpid()), agent, fr['in'], _clean(verb), args, '%.2f' % wall, str(rc), reb, load]) + '\n'


def end(rc):
    try:
        fr = _STACK.pop()
        p = log_path()
        os.makedirs(os.path.dirname(p), exist_ok=True)
        try:
            if os.path.getsize(p) > CAP:
                os.replace(p, p + '.1')
        except OSError:
            pass
        with open(p, 'a', encoding='utf-8', errors='replace') as f:
            f.write(_line(fr, rc))
    except Exception:      # noqa: BLE001
        pass


def run(fn, argv, nested=False):
    """fn() -> exit code, logged; SystemExit / any exception passes through unchanged"""
    begin(argv, nested)
    rc = 3
    try:
        rc = fn()
        return rc
    except SystemExit as e:
        rc = e.code if isinstance(e.code, int) else (0 if e.code is None else 1)
        raise
    finally:
        end(0 if rc is None else rc)


# ---------------------------------------------------------------- q calls
def _read(path):
    rows = []
    for p in (path + '.1', path):
        try:
            with open(p, encoding='utf-8', errors='replace') as f:
                for ln in f:
                    c = ln.rstrip('\n').split('\t')
                    if len(c) >= 10:
                        rows.append(c)
        except OSError:
            pass
    return rows


def _pct(v, q):
    v = sorted(v)
    return v[min(len(v) - 1, int(q * len(v)))]


def summary(path=None, top=10, since=None):
    """-> the summary text: per verb n / median / p95 / max, rebuilds by name, the slowest calls with their load"""
    rows = _read(path or log_path())
    if since:
        rows = [r for r in rows if r[0] >= since]
    if not rows:
        return 'no calls logged in %s' % (path or log_path())
    by, reb, out = {}, {}, []
    for r in rows:
        try:
            w = float(r[6])
        except ValueError:
            continue
        by.setdefault(r[4] + (' (in multi)' if r[3] else ''), []).append(w)
        for part in filter(None, r[8].split(',')):
            n, _, s = part.rpartition('=')
            try:
                a = reb.setdefault(n, [0, 0.0])
                a[0] += 1
                a[1] += float(s)
            except ValueError:
                pass
    out.append('q calls: %d logged (%s .. %s)' % (len(rows), rows[0][0], rows[-1][0]))
    out.append('%-26s %5s %8s %8s %8s' % ('verb', 'n', 'median', 'p95', 'max'))
    for v, ws in sorted(by.items(), key=lambda kv: -sum(kv[1])):
        out.append('%-26s %5d %7.2fs %7.2fs %7.2fs' % (v[:26], len(ws), _pct(ws, 0.5), _pct(ws, 0.95), max(ws)))
    out.append('rebuilt inline (name: calls, total seconds):' + ('' if reb else ' none'))
    for n, (c, s) in sorted(reb.items(), key=lambda kv: -kv[1][1]):
        out.append('  %-30s %4d  %8.1fs' % (n, c, s))
    out.append('slowest %d calls:' % top)
    for r in sorted(rows, key=lambda r: -float(r[6]) if r[6].replace('.', '', 1).isdigit() else 0)[:top]:
        out.append('  %s %7ss rc=%s %s%s %s | rebuilt: %s | %s | agent %s pid %s' % (r[0], r[6], r[7], r[4], ' ' + r[5] if r[5] else '', '[multi]' if r[3] else '',
                                                                                       r[8] or 'none', r[9], r[2] or '-', r[1]))
    return '\n'.join(out)


def main(argv):
    """q calls [--top N] [--since 'YYYY-MM-DD[ HH:MM]'] [--log PATH]"""
    import argparse
    ap = argparse.ArgumentParser(prog='q calls', description='summary of out\\harness\\q_calls.log: per verb n / median / p95 / max, inline rebuilds, slowest calls with load')
    ap.add_argument('--top', type=int, default=10)
    ap.add_argument('--since')
    ap.add_argument('--log')
    a = ap.parse_args(argv)
    print(summary(a.log, a.top, a.since))
    return 0


# ---------------------------------------------------------------- selftest
def selftest():
    import tempfile
    fails = []

    def check(ok, what):
        print(('PASS ' if ok else 'FAIL ') + what)
        if not ok:
            fails.append(what)

    d = tempfile.mkdtemp(prefix='qcalllog_')
    _PATH[0] = os.path.join(d, 'q_calls.log')
    try:
        def planted():
            time.sleep(0.12)
            note_rebuild('fact library index', 1.5)
            note_rebuild('feed table', 0)       # zero = nothing rebuilt: ignored
            return 0
        run(planted, ['show', 'a.cpp:1-2', 'x\ty'])
        run(lambda: 2, ['find', 'zzz'])
        begin(['multi', 'q1'])
        run(lambda: (note_rebuild('clocks store', 2.0), 0)[1], ['ours', 'fn', 'f'], nested=True)
        end(0)
        rows = _read(_PATH[0])
        check(len(rows) == 4, 'four lines written (call, call, multi question, multi batch): %d' % len(rows))
        r = rows[0]
        check(r[4] == 'show' and r[5] == 'a.cpp:1-2 x y' and float(r[6]) >= 0.12 and r[7] == '0', 'verb / args (tab cleaned) / wall >= sleep / rc: %r' % (r,))
        check(r[8] == 'fact library index=1.5', 'the planted rebuild is on its call, the zero one is not: %r' % r[8])
        check('own=' in r[9], 'load field present: %r' % r[9])
        check(rows[1][7] == '2', 'rc 2 kept')
        check(rows[2][3] == 'multi' and rows[2][8] == 'clocks store=2.0' and rows[3][8] == '', 'the multi question owns its rebuild, the batch line has none')
        s = summary(_PATH[0])
        check('show' in s and 'fact library index' in s and 'clocks store' in s and 'slowest' in s, 'summary reads the log back')
        # twin: logging raises -> swallowed, the call's result unchanged
        _PATH[0] = os.path.join(d, 'q_calls.log', 'sub', 'x')       # a file is in the way: makedirs / open raise
        try:
            rc = run(lambda: 7, ['x'])
            check(rc == 7, 'twin: a log that cannot be written is swallowed, rc kept')
        except Exception as e:      # noqa: BLE001
            check(False, 'twin: logging error leaked %r' % e)
        _PATH[0] = os.path.join(d, 'q_calls.log')
        t = time.time()
        for _ in range(50):
            run(lambda: 0, ['ours', 'text', 'x'])
        per = (time.time() - t) / 50 * 1000
        check(per < 5, 'overhead %.2f ms per call (< 5)' % per)
        _PATH[0] = os.path.join(d, 'cap.log')
        with open(_PATH[0], 'w') as f:
            f.write('x' * (CAP + 1))
        run(lambda: 0, ['y'])
        check(os.path.exists(_PATH[0] + '.1') and os.path.getsize(_PATH[0]) < 1000, 'size cap: one rotation')
    finally:
        _PATH[0] = None
        import shutil
        shutil.rmtree(d, ignore_errors=True)
    print('qcalllog selftest: %s' % ('FAIL (%d)' % len(fails) if fails else 'ok'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(selftest() if '--selftest' in sys.argv else main(sys.argv[1:]))
