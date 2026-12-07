r"""S112 VICTORYMGR: are the return-address hooks of src\victory_theme_core.h on the music manager's path?

  py -I tools\audio\victory_theme_sites_test.py [--plant]

For every row of kSites {ret, func, callee, scenario, path}: (1) the listing (`q asm`) has, at ret - 4 inside func, `bl callee`
(callee != 0) or `bctrl` (callee == 0: a vcall); (2) every function of `path` ran in the coverage scenario
(out\harness\coverage\coverage.json). Coverage has no victory scenario: "boot" is the one where the manager's track build ran
(the victory's own evidence is MODVICTORY's log). --plant adds the entrance's own name expansion (sub_82ACFDE0 calling
sub_82AA6768, return 0x82ACFF64) claimed as a manager site that ran in boot: it must FAIL (sub_82ACFDE0 never ran in boot), or the
test itself fails. The generated listing and the coverage file are local (never committed): both are read from the main checkout
(git's common dir). Exit 0 = pass, 1 = a finding, 2 = inputs missing. 0 game runs."""
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
ROW = re.compile(r'\{0x([0-9A-Fa-f]{8}), 0x([0-9A-Fa-f]{8}), 0x([0-9A-Fa-f]{8}), "([a-z_]*)", "([0-9A-Fa-f ]*)"\}')
PLANT = (0x82ACFF64, 0x82ACFDE0, 0x82AA6768, 'boot', '82ACFDE0 82AA6768')


def main_checkout():
    r = subprocess.run(['git', '-C', ROOT, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True)
    common = r.stdout.strip()
    return os.path.dirname(common) if common else ROOT


def rows():
    with open(os.path.join(ROOT, 'src', 'victory_theme_core.h'), encoding='utf-8') as f:
        text = f.read()
    return [(int(a, 16), int(b, 16), int(c, 16), s, p) for a, b, c, s, p in ROW.findall(text)]


def asm_all(rs, main):
    """S115 FASTTESTS-A: every row's `q asm sub_F --range ret-4..ret` in ONE `q multi` call (one python start-up and one listing load, not one
    per row). -> [the listing text of row i]; a row whose answer is missing gets '' (its check then fails: nothing is passed unread)."""
    qs = ['asm sub_%08X --range 0x%08X..0x%08X' % (r[1], r[0] - 4, r[0]) for r in rs]
    p = subprocess.run([sys.executable, '-I', os.path.join(main, 'tools', 'q', 'q.py'), 'multi'] + qs, capture_output=True, text=True, cwd=main)
    parts = re.split(r'^== \[(\d+)/\d+\] .*$', p.stdout, flags=re.M)
    out = [''] * len(rs)
    for i in range(1, len(parts) - 1, 2):
        k = int(parts[i]) - 1
        if 0 <= k < len(rs):
            out[k] = parts[i + 1]
    return out


def check(row, cov, listing):
    ret, func, callee, scen, path = row
    bad = []
    if callee:
        want = re.compile(r'^%08X\s+bl 0x%08x\b' % (ret - 4, callee), re.M)
        what = 'bl 0x%08x' % callee
    else:
        want = re.compile(r'^%08X\s+bctrl\b' % (ret - 4), re.M)
        what = 'bctrl'
    if not want.search(listing):
        bad.append('no "%s" at 0x%08X in sub_%08X' % (what, ret - 4, func))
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
        print('FAIL: no kSites rows in src\\victory_theme_core.h')
        return 1
    if plant:
        rs.append(PLANT)
    fails = 0
    listings = asm_all(rs, main_dir)
    for r, listing in zip(rs, listings):
        bad = check(r, cov, listing)
        print('%s  0x%08X in sub_%08X -> %s (%s)%s' % ('FAIL' if bad else 'ok  ', r[0], r[1],
                                                       'sub_%08X' % r[2] if r[2] else 'vcall', r[3] or '-',
                                                       ''.join('\n      ' + b for b in bad)))
        fails += bool(bad)
    print('%d sites, %d failing: %s' % (len(rs), fails, 'FAIL' if fails else 'PASS'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
