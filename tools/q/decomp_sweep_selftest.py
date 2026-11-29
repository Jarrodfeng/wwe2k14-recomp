r"""decomp_sweep_selftest: the sweep on a fake decomp command (this file run as the child) shows ok / killed memory / killed time / error and the
summary, and stops at the third memory kill. 0 game runs.   py -I tools\q\decomp_sweep_selftest.py
Before tools\q\decomp_sweep.py exists the import below fails (by construction)."""
import os
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)


def child(name):
    if name.startswith('mem'):
        buf = bytearray(900 * 2 ** 20)
        for i in range(0, len(buf), 4096):
            buf[i] = 1
        time.sleep(30)
    elif name.startswith('slow'):
        time.sleep(30)
    elif name.startswith('err'):
        sys.exit(1)
    sys.exit(0)


def main():
    import decomp_sweep as D
    fails = []

    def check(what, cond, extra=''):
        print('%s  %s %s' % ('ok  ' if cond else 'FAIL', what, extra))
        if not cond:
            fails.append(what)

    tmp = tempfile.mkdtemp(prefix='sweeptest')
    out = os.path.join(tmp, 'o.tsv')
    me = os.path.abspath(__file__)
    lines = []
    summary, bad = D.sweep([('fine', 1), ('mem1', 2), ('slow1', 3), ('err1', 4)], 0.4, 4, out, me, log=lines.append)
    print('\n'.join(lines))
    exits = [l.split('\t')[4] for l in lines]
    check('four outcomes', exits == ['ok', 'killed memory', 'killed time', 'error'], str(exits))
    check('summary', summary == '4 functions: 1 ok, 2 over budget (mem1, slow1)', summary)
    check('over budget -> exit 1', bad)
    tsv = open(out, encoding='utf-8').read().splitlines()
    check('tsv header + 4 rows', len(tsv) == 5 and tsv[0].startswith('func\tsize\tseconds\tpeak_gb\texit'), str(len(tsv)))
    lines2 = []
    summary2, _ = D.sweep([('mem1', 1), ('mem2', 1), ('mem3', 1), ('fine', 1)], 0.4, 10, out, me, log=lines2.append)
    check('stops at the third memory kill', summary2.startswith('3 functions: 0 ok, 3 over budget'), summary2)
    r = D.sweep([('fine', 1)], 0.4, 10, out, me, log=lambda s: None)
    check('clean sweep -> no over budget', r == ('1 functions: 1 ok, 0 over budget (none)', False), str(r))
    print('FAILED %d' % len(fails) if fails else 'all passed')
    return 1 if fails else 0


if __name__ == '__main__':
    if len(sys.argv) == 2 and not sys.argv[1].startswith('-'):
        child(sys.argv[1])
    sys.exit(main())
