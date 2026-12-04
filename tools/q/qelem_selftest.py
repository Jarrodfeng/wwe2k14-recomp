r"""Selftest of `q elem writes` (tools\q\qelem.py, S112 QELEMWRITES), through the real CLI (tools\q\q.py), on the real indexes.

    py -I tools\q\qelem_selftest.py [--plant build]

The past bug it re-finds (S112 JUKELEGEND, refuting JUKEBOX's review finding 3): the legend's per-frame DRAW sub_8293D2A0 writes the
footer's bottom_line element's +120 (its run-time x) from the legend's own word ([in_r3+972], this = legend +16, so legend +988) every
frame; a review read only the build code and said the bar does not move. The row must be there, on the DRAW path, from the store as built
now. The planted twin (`--plant build`, also run by default as a must-miss check): the same question restricted to the build / other
functions (`--build`) must NOT find the row, so a check that passed on it would be no check. Exit 0 = all ok, 1 = a FAIL."""
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))


def q(*args):
    r = subprocess.run([sys.executable, os.path.join(HERE, 'q.py'), 'elem', 'writes', *args, '--json'], cwd=ROOT,
                       capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=600)
    try:
        return json.loads(r.stdout)
    except ValueError:
        return {'rows': [], 'error': (r.stderr or r.stdout)[-400:]}


def legend_row(out):
    """the bottom_line +120 write of sub_8293D2A0, on a draw path, valued from the legend word"""
    for r in out.get('rows', []):
        if (r['func'] == 'sub_8293D2A0' and r['field'] == 120 and r['path'] == 'draw'
                and r['element'].get('getter') == 'sub_823BF6B8'
                and any(n['name'] == 'bottom_line' for n in r['names'])
                and '[in_r3+972]' in (r['value'] or '')):
            return r
    return None


def main(argv):
    plant = '--plant' in argv and argv[argv.index('--plant') + 1] if '--plant' in argv else None
    fails = 0
    if plant != 'build':
        out = q('--name', 'bottom_line')
        r = legend_row(out)
        ok = r is not None
        print('%s  q elem writes --name bottom_line: sub_8293D2A0 %s +120 = %s, DRAW (%s)' % (
            'ok  ' if ok else 'FAIL', r['at'] if r else '?', r['value'] if r else '?',
            ' -> '.join(x for x, _o in r['chain']) if r else out.get('error', 'row missing')))
        fails += not ok
        out = q('--in', 'sub_8293D2A0', '--field', '120')
        ok = legend_row(out) is not None and all(x['field'] == 120 and x['func'] == 'sub_8293D2A0' for x in out['rows'])
        print('%s  --in sub_8293D2A0 --field 120 keeps the row and nothing else' % ('ok  ' if ok else 'FAIL'))
        fails += not ok
    out = q('--name', 'bottom_line', '--build')
    found = legend_row(out) is not None
    if plant == 'build':      # the twin: the check run on the build-restricted answer must FAIL
        print('%s  (planted) --build: the legend row %s' % ('FAIL' if not found else 'ok  ', 'is missing, as it must be' if not found else 'is there'))
        fails += not found
    else:
        print('%s  --build (the twin) misses the legend row' % ('ok  ' if not found else 'FAIL'))
        fails += found
    print('qelem_selftest: %s' % ('all passed' if not fails else '%d FAIL' % fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
