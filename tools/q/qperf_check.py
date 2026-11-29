r"""S111 QPERF: named large REAL cases per q verb, checked on the load-independent part of the answer (its COUNTS), with a generous wall-time ceiling.
`py -I tools\q\qperf_check.py [--twin] [--only NAME]`   (0 game runs; reads the real q index; no index = exit 2 BLOCKED)

The reference counts live in tools\handback\rows\q_real_cases.json (beside the row q_real_cases.toml): per case the verb argv, `min` counts that must not DROP
(constant sites) and `max` counts that must not RISE (`?` sites), and `ceiling_s` = 10 x the recorded warm time, never tighter (a timing test is load-independent
by design: only a runaway fails it). A case with a `twin` key also runs with those extra arguments and MUST FAIL its counts (the planted twin: callargs --budget 1).
Counts: `sites` (call sites), `const` / `set` / `unknown` (arguments of the named registers by value kind).
A real improvement that RAISES a min count (or lowers a max) passes; re-record the file then so the guard follows. Exit 0 PASS, 1 FAIL, 2 blocked."""
import collections
import json
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
Q = os.path.join(HERE, 'q.py')
REF = os.path.join(os.path.dirname(HERE), 'handback', 'rows', 'q_real_cases.json')


def counts(argv):
    """-> (counts dict, seconds): the case run as `q VERB ... --json`; callargs is the verb with counts here"""
    t = time.time()
    p = subprocess.run([sys.executable, '-I', Q] + argv + ['--json'], capture_output=True, text=True, encoding='utf-8', errors='replace', stdin=subprocess.DEVNULL)
    dt = time.time() - t
    if p.returncode != 0:
        raise RuntimeError('q %s exit %d: %s' % (' '.join(argv), p.returncode, (p.stderr or p.stdout)[-300:]))
    d = json.loads(p.stdout)
    kinds = collections.Counter(a['kind'] for s in d['sites'] for a in s['args'].values())
    c = {'sites': len(d['sites'])}
    c.update(kinds)
    return c, dt


def judge(case, c, dt):
    """-> [problem text]: a min count dropped, a max count rose, or the wall time passed the ceiling"""
    bad = []
    for k, v in case.get('min', {}).items():
        if c.get(k, 0) < v:
            bad.append('%s: %s %d < recorded %d' % (case['name'], k, c.get(k, 0), v))
    for k, v in case.get('max', {}).items():
        if c.get(k, 0) > v:
            bad.append('%s: %s %d > recorded %d' % (case['name'], k, c.get(k, 0), v))
    if dt > case['ceiling_s']:
        bad.append('%s: %.1f s > ceiling %d s' % (case['name'], dt, case['ceiling_s']))
    return bad


def main(argv):
    only = argv[argv.index('--only') + 1] if '--only' in argv else None
    cases = [c for c in json.load(open(REF, encoding='utf-8'))['cases'] if only in (None, c['name'])]
    fails = []
    for case in cases:
        try:
            c, dt = counts(case['argv'])
        except (RuntimeError, OSError, ValueError, KeyError) as ex:
            print('BLOCKED %s: %s' % (case['name'], ex))
            return 2
        bad = judge(case, c, dt)
        print('%s %s  %s  %.1f s (ceiling %d s)' % ('FAIL' if bad else 'ok  ', case['name'], dict(c), dt, case['ceiling_s']))
        for b in bad:
            print('  ' + b)
        fails += bad
        if '--twin' in argv or 'twin' in case:
            tw = case.get('twin')
            if tw:
                try:
                    c2, dt2 = counts(case['argv'] + tw)
                except (RuntimeError, OSError, ValueError, KeyError) as ex:
                    print('BLOCKED %s twin: %s' % (case['name'], ex))
                    return 2
                bad2 = [b for b in judge(case, c2, dt2) if 'ceiling' not in b]
                print('%s %s twin %s  %s' % ('ok  ' if bad2 else 'FAIL', case['name'], ' '.join(tw), dict(c2)))
                if not bad2:
                    fails.append('%s: the planted twin %s was NOT caught by the counts' % (case['name'], ' '.join(tw)))
    print('qperf_check: %d case(s), %d problem(s)' % (len(cases), len(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
