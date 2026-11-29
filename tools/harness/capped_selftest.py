"""Selftest of tools\\harness\\capped.py (S111): the kernel job limit holds a GRANDCHILD to the cap (the old per-process sampler did not see it),
a command under the cap exits clean, a command past the time cap is killed with its tree. Small sizes only (at most 0.3 GB): not a load test.

    py -I tools\\harness\\capped_selftest.py
"""
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
CAPPED = os.path.join(HERE, 'capped.py')
CHILD = r'''import subprocess, sys, time
mode, mb = sys.argv[1], int(sys.argv[2])
if mode == 'child':
    sys.exit(subprocess.call([sys.executable, __file__, 'self', str(mb)]))
if mode == 'sleep':
    time.sleep(mb)
    sys.exit(0)
keep = [bytearray(10 * 2 ** 20) for _ in range(mb // 10)]
print('allocated %d MB' % mb)
'''
fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


def run(cap_gb, tmo, *args):
    d = tempfile.mkdtemp(prefix='capped_t')
    p = os.path.join(d, 'child.py')
    with open(p, 'w') as f:
        f.write(CHILD)
    r = subprocess.run([sys.executable, '-I', CAPPED, str(cap_gb), str(tmo), d, '--', sys.executable, '-I', p] + [str(a) for a in args],
                       capture_output=True, text=True, timeout=120)
    m = re.search(r'capped: (.+?) rc=.*peak working set ([\d.]+) GB', r.stdout)
    return r.returncode, (m.group(1) if m else None), (float(m.group(2)) if m else None), r.stdout + r.stderr


def main():
    rc, why, pk, out = run(0.15, 60, 'child', 300)
    check(rc == 3 and why == 'KILLED over memory cap' and pk is not None and pk <= 0.16, 'a grandchild asking 300 MB under a 0.15 GB cap is stopped at the cap (got %s %s %s)' % (rc, why, pk))
    rc, why, pk, out = run(0.3, 60, 'self', 50)
    check(rc == 0 and why == 'exited' and 'allocated 50 MB' in out, 'a command under the cap exits clean (got %s %s)' % (rc, why))
    rc, why, pk, out = run(0.3, 2, 'sleep', 30)
    check(rc == 3 and why == 'KILLED over time cap', 'a command past the time cap is killed (got %s %s)' % (rc, why))
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
