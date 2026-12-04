r"""S112 VICTORYTHEME2: are the return-address hooks of src\entrance_theme_core.h on the path the report names?

  py -I tools\audio\entrance_theme_sites_test.py [--plant]

For every row of kSites {ret, func, callee, scenario, path}: (1) the listing (`q asm`) has `bl callee` at ret - 4 inside func;
(2) every function of `path` ran in the coverage scenario (out\harness\coverage\coverage.json). --plant adds the first VICTORYTHEME
design's site (the music manager's track post, return 0x82AD8D44 in sub_82AD8CD8, reached from sub_82ACDCE8) as an entrance site:
it must FAIL (sub_82ACDCE8 never ran in an entrance), or the test itself fails. The generated listing and the coverage file are
local (never committed): both are read from the main checkout (git's common dir). Exit 0 = pass, 1 = a finding, 2 = inputs missing.
0 game runs."""
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
ROW = re.compile(r'\{0x([0-9A-Fa-f]{8}), 0x([0-9A-Fa-f]{8}), 0x([0-9A-Fa-f]{8}), "([a-z_]*)", "([0-9A-Fa-f ]*)"\}')
OLD_DESIGN = (0x82AD8D44, 0x82AD8CD8, 0x82AA6300, 'entrances', '82ACDCE8 82AD8CD8')


def main_checkout():
    r = subprocess.run(['git', '-C', ROOT, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True)
    common = r.stdout.strip()
    return os.path.dirname(common) if common else ROOT


def rows():
    with open(os.path.join(ROOT, 'src', 'entrance_theme_core.h'), encoding='utf-8') as f:
        text = f.read()
    return [(int(a, 16), int(b, 16), int(c, 16), s, p) for a, b, c, s, p in ROW.findall(text)]


def check(row, main, cov):
    ret, func, callee, scen, path = row
    bad = []
    q = subprocess.run([sys.executable, '-I', os.path.join(main, 'tools', 'q', 'q.py'), 'asm', 'sub_%08X' % func, '--range',
                        '0x%08X..0x%08X' % (ret - 4, ret)], capture_output=True, text=True, cwd=main)
    want = re.compile(r'^%08X\s+bl 0x%08x\b' % (ret - 4, callee), re.M)
    if not want.search(q.stdout):
        bad.append('no "bl 0x%08x" at 0x%08X in sub_%08X' % (callee, ret - 4, func))
    if scen:
        for fn in path.split():
            ran = cov.get('functions', {}).get('0x%08X' % int(fn, 16), [])
            if scen not in ran:
                bad.append('sub_%s never ran in %s (ran: %s)' % (fn.upper(), scen, ', '.join(ran) or 'never'))
    return bad


def main():
    plant = '--plant' in sys.argv[1:]
    main_dir = main_checkout()
    cov_path = os.path.join(main_dir, 'out', 'harness', 'coverage', 'coverage.json')
    if not os.path.exists(cov_path):
        print('inputs missing: %s' % cov_path)
        return 2
    with open(cov_path, encoding='utf-8') as f:
        cov = json.load(f)
    rs = rows()
    if not rs:
        print('FAIL: no kSites rows in src\\entrance_theme_core.h')
        return 1
    if plant:
        rs.append(OLD_DESIGN)
    fails = 0
    for r in rs:
        bad = check(r, main_dir, cov)
        print('%s  0x%08X in sub_%08X -> sub_%08X (%s)%s' % ('FAIL' if bad else 'ok  ', r[0], r[1], r[2], r[3] or '-',
                                                            ''.join('\n      ' + b for b in bad)))
        fails += bool(bad)
    print('%d sites, %d failing: %s' % (len(rs), fails, 'FAIL' if fails else 'PASS'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
