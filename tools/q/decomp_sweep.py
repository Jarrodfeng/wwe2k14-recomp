r"""decomp_sweep (S111 DECOMPSWEEP): does any big function still blow up q decomp?

    py -I tools\q\decomp_sweep.py [--top N=400] [--cap-gb 2] [--timeout 60] [--out FILE]

The N largest functions of the index's funcs table (by size), each decompiled ONCE with `q decomp FUNC --no-cache` (the real work, not a cache hit),
STRICTLY ONE AT A TIME, in a child process through tools\harness\capped.py (sys.executable itself, not the py launcher; the working directory is the
checkout the sweep runs from, q.py by absolute path). Per function: seconds, peak GB, exit = ok / killed memory / killed time / error.
Output: a TSV (default out\harness\decomp_sweep.tsv) and a summary `N functions: K ok, M over budget (list)`; exit 1 when any is over budget.
Not a load test (one process at a time, memory capped); the sweep stops at the first 3 memory kills.
Why: sub_82D007E0 grew past 13 GB until DECOMPBLOW (docs\research\s111\DECOMPBLOW.md); nobody knew whether another function still does.

Test hooks (selftest only): --names A,B,C = these names instead of the index; --cmd SCRIPT = run `python -I SCRIPT NAME` instead of q decomp.
"""
import argparse
import os
import re
import sqlite3
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
CAPPED = os.path.join(ROOT, 'tools', 'harness', 'capped.py')
Q = os.path.join(HERE, 'q.py')
MAX_MEM_KILLS = 3
RE_CAPPED = re.compile(r'capped: (exited|KILLED over memory cap|KILLED over time cap) rc=(-?\d+|None) after (\d+) s, peak working set ([\d.]+) GB')


def largest(n):
    """[(name, size)] of the n largest functions in the index."""
    if HERE not in sys.path:
        sys.path.insert(0, HERE)
    import qnames
    con = qnames.ro(qnames.INDEX_DB)
    try:
        return [(r[0], r[1]) for r in con.execute('SELECT name, size FROM funcs ORDER BY size DESC, addr LIMIT ?', (n,))]
    finally:
        con.close()


def run_one(name, cap_gb, timeout, cmd_script):
    """(seconds, peak_gb, exit) for one function; exit is ok / killed memory / killed time / error."""
    if cmd_script:
        child = [sys.executable, '-I', cmd_script, name]
    else:
        child = [sys.executable, '-I', Q, 'decomp', name, '--no-cache']
    cmd = [sys.executable, '-I', CAPPED, str(cap_gb), str(timeout), ROOT, '--'] + child
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', cwd=ROOT)
    m = None
    for m in RE_CAPPED.finditer(p.stdout or ''):
        pass
    if not m:
        return 0.0, 0.0, 'error'
    why, rc, secs, peak = m.group(1), m.group(2), float(m.group(3)), float(m.group(4))
    if why.startswith('KILLED over memory'):
        ex = 'killed memory'
    elif why.startswith('KILLED over time'):
        ex = 'killed time'
    else:
        ex = 'ok' if rc == '0' else 'error'
    return secs, peak, ex


def sweep(funcs, cap_gb, timeout, out, cmd_script=None, log=print):
    rows, over, mem_kills = [], [], 0
    for name, size in funcs:
        secs, peak, ex = run_one(name, cap_gb, timeout, cmd_script)
        rows.append((name, size, secs, peak, ex))
        log('%s\t%d\t%.0f s\t%.2f GB\t%s' % (name, size, secs, peak, ex))
        if ex.startswith('killed'):
            over.append(name)
        if ex == 'killed memory':
            mem_kills += 1
            if mem_kills >= MAX_MEM_KILLS:
                log('stopping: %d memory kills' % mem_kills)
                break
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('func\tsize\tseconds\tpeak_gb\texit\n')
        for name, size, secs, peak, ex in rows:
            f.write('%s\t%d\t%.0f\t%.2f\t%s\n' % (name, size, secs, peak, ex))
    k = sum(1 for r in rows if r[4] == 'ok')
    summary = '%d functions: %d ok, %d over budget (%s)' % (len(rows), k, len(over), ', '.join(over) if over else 'none')
    return summary, bool(over)


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--top', type=int, default=400)
    ap.add_argument('--cap-gb', type=float, default=2)
    ap.add_argument('--timeout', type=float, default=60)
    ap.add_argument('--out', default=os.path.join(ROOT, 'out', 'harness', 'decomp_sweep.tsv'))
    ap.add_argument('--names', help='selftest: comma list of names instead of the index')
    ap.add_argument('--cmd', help='selftest: a script run as `python -I SCRIPT NAME` instead of q decomp')
    a = ap.parse_args(argv)
    funcs = [(n, 0) for n in a.names.split(',')] if a.names else largest(a.top)
    summary, bad = sweep(funcs, a.cap_gb, a.timeout, a.out, a.cmd)
    print(summary)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
