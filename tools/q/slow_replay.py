r"""S115 QTAIL: replay q's slowest calls, one at a time, and print each call's time and a hash of its output.

    py -I tools\q\slow_replay.py [--root CHECKOUT] [--list FILE] [--only N[,M..]] [--save OUT.json] [--compare BEFORE.json] [--cold]
    py -I tools\q\slow_replay.py --selftest

The list (default tools\q\slow_calls.txt): `kind<TAB>seconds<TAB>q arguments` per line (POSIX-quoted; `#` lines are comments), the 40 slowest
distinct q calls of the S112 window. Each call runs as `py -I <root>\tools\q\q.py ARGS` with cwd = root (default: this checkout), SERIALLY (one
process at a time: the PC is shared with other lanes' builds; never a pool). Per call: wall seconds, exit code, output lines and a 12-character
sha1 of stdout with every duration (`1.23 s`) replaced by `# s`, so an unchanged answer hashes the same however long it took. stderr is not
hashed (it carries the stale / rebuilt warnings that differ by checkout); its last line is shown when the call fails.
Summary: max, p90, median and the calls over 10 s. --save writes the rows as json; --compare BEFORE.json names every call whose hash differs.
--cold (a worktree only; refused in the main checkout): deletes this checkout's own out\harness\index and out\feed first, so the replay
times a fresh worktree's first calls. --first (S115 QTAIL2; a worktree only): the same wipe plus tools\q\__pycache__ before EACH call, so every
call is timed as a fresh worktree's FIRST call on its own. The main checkout with a lane's code: run `--root <main>` after the merge (q's
modules find their checkout from their own file, so another checkout's code cannot be pointed at main's stores). --seed-from DIR: the checkout its missing stores are copied from (tools\q\qcontent.py seed; default
git's main checkout), to time a fresh worktree against stores a not yet merged q built. The library refresh (out\harness\qrefresh.log, tools\q\qrefresh.py) must not be running: the replay
says so and stops when a qrefresh.py process is alive. 0 game runs.
"""
import argparse
import hashlib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..'))
LIST = os.path.join(HERE, 'slow_calls.txt')
DUR = re.compile(r'\b\d+(?:\.\d+)? ?s\b')


def parse_list(text):
    """-> [(kind, s112 seconds, [args])]"""
    out = []
    for ln in text.splitlines():
        if not ln.strip() or ln.startswith('#'):
            continue
        kind, secs, args = ln.split('\t', 2)
        out.append((kind, float(secs), shlex.split(args)))
    return out


def norm_hash(out):
    return hashlib.sha1(DUR.sub('# s', out).encode('utf-8', 'replace')).hexdigest()[:12]


def is_worktree(root):
    return os.path.isfile(os.path.join(root, '.git'))


def refresh_running():
    try:
        import psutil
    except ImportError:
        return False
    for p in psutil.process_iter(['cmdline']):
        try:
            if any('qrefresh.py' in (a or '') for a in (p.info['cmdline'] or [])):
                return True
        except Exception:      # noqa: BLE001
            continue
    return False


def wipe(root, pycache=False):
    """a worktree's own stores and memos (out\\harness\\index, out\\feed) and, for --first, tools\\q's bytecode: what a fresh worktree lacks"""
    ds = [os.path.join(root, 'out', 'harness', 'index'), os.path.join(root, 'out', 'feed')]
    if pycache:
        ds.append(os.path.join(root, 'tools', 'q', '__pycache__'))
    for d in ds:
        shutil.rmtree(d, ignore_errors=True)


def pct(v, q):
    v = sorted(v)
    return v[min(len(v) - 1, int(len(v) * q))] if v else 0.0


def run_one(root, args, seed_from=None):
    env = dict(os.environ, WWE_AGENT='slow_replay', PYTHONIOENCODING='utf-8')
    if seed_from:
        env['WWE_QSEED_MAIN'] = seed_from       # tools\q\qcontent.py main_checkout: the checkout a missing store is copied from
    t0 = time.time()
    r = subprocess.run([sys.executable, '-I', os.path.join(root, 'tools', 'q', 'q.py')] + args, cwd=root, capture_output=True, env=env)
    wall = time.time() - t0
    out = r.stdout.decode('utf-8', 'replace')
    err = r.stderr.decode('utf-8', 'replace').strip().splitlines()
    return {'wall': round(wall, 2), 'rc': r.returncode, 'lines': out.count('\n'), 'hash': norm_hash(out), 'err': err[-1][:160] if err else ''}


def selftest():
    fails = 0
    rows = parse_list("# c\nmain\t1.5\tmulti 'look sub_1' 'ours text a b'\nwt\t2\tlook sub_2 --where 'x|y'\n")
    if rows != [('main', 1.5, ['multi', 'look sub_1', 'ours text a b']), ('wt', 2.0, ['look', 'sub_2', '--where', 'x|y'])]:
        print('FAIL parse_list', rows)
        fails += 1
    if norm_hash('-- [1/2] exit 0  0.03 s\nmulti: 2 questions in 1.70 s\n') != norm_hash('-- [1/2] exit 0  9.13 s\nmulti: 2 questions in 61 s\n'):
        print('FAIL a duration changes the hash')
        fails += 1
    if norm_hash('size 344\n') == norm_hash('size 345\n'):
        print('FAIL a real difference does not change the hash')
        fails += 1
    print('slow_replay selftest: %s' % ('PASS' if not fails else '%d FAIL' % fails))
    return 1 if fails else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--root', default=REPO)
    ap.add_argument('--list', default=LIST)
    ap.add_argument('--only', default='')
    ap.add_argument('--save')
    ap.add_argument('--compare')
    ap.add_argument('--cold', action='store_true')
    ap.add_argument('--first', action='store_true', help='each call as a fresh worktree\'s FIRST call: its stores, memos and tools\\q\\__pycache__ deleted before EACH call')
    ap.add_argument('--seed-from', help='the checkout a missing store is seeded from (WWE_QSEED_MAIN; default: git\'s main checkout)')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    root = os.path.abspath(a.root)
    if refresh_running():
        print('slow_replay: a qrefresh.py run is alive (out\\harness\\qrefresh.log): a replay now would time its load, not q. Stopped.')
        return 2
    if a.cold or a.first:
        if not is_worktree(root):
            print('slow_replay: --cold / --first delete the checkout\'s own stores: a worktree only, never the main checkout (%s)' % root)
            return 2
        wipe(root, a.first)
    with open(a.list, encoding='utf-8') as f:
        rows = parse_list(f.read())
    pick = {int(x) for x in a.only.split(',') if x.strip()} if a.only else None
    before = {}
    if a.compare:
        with open(a.compare, encoding='utf-8') as f:
            before = {r['n']: r for r in json.load(f)['rows']}
    res = []
    mode = ', each a fresh worktree\'s FIRST call (stores, memos, __pycache__ deleted before each)' if a.first else ', cold' if a.cold else ''
    print('slow_replay: %d calls, root %s (%s)%s' % (len(rows) if pick is None else len(pick), root, 'worktree' if is_worktree(root) else 'main', mode))
    for n, (kind, s112, args) in enumerate(rows, 1):
        if pick is not None and n not in pick:
            continue
        if a.first:
            wipe(root, True)
        r = run_one(root, args, a.seed_from)
        r.update(n=n, kind=kind, s112=s112, args=' '.join(args))
        res.append(r)
        mark = ''
        if n in before and before[n]['hash'] != r['hash']:
            mark = '  DIFFERS from %s' % before[n]['hash']
        print('%3d %7.2f s  rc %d  %5d lines  %s  (S112 %s %.0f s)  %s%s' % (n, r['wall'], r['rc'], r['lines'], r['hash'], kind, s112, r['args'][:90], mark))
        if r['rc'] not in (0, 1) and r['err']:
            print('        stderr: %s' % r['err'])
    v = [r['wall'] for r in res]
    over = [r['n'] for r in res if r['wall'] > 10]
    differ = [r['n'] for r in res if r['n'] in before and before[r['n']]['hash'] != r['hash']]
    print('slow_replay: %d calls  max %.2f s  p90 %.2f s  median %.2f s  total %.0f s  over 10 s: %s%s' % (
        len(v), max(v or [0]), pct(v, .9), pct(v, .5), sum(v), ','.join(map(str, over)) or 'none',
        ('  hash differs: %s' % (','.join(map(str, differ)) or 'none')) if a.compare else ''))
    if a.save:
        with open(a.save, 'w', encoding='utf-8') as f:
            json.dump({'root': root, 'cold': a.cold, 'first': a.first, 'rows': res}, f, indent=1)
    return 0


if __name__ == '__main__':
    sys.exit(main())
