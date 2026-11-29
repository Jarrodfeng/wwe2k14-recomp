r"""qflow_census_lint (S111 FLOWWALK, asked by the FLOWPASS review): the flow pass against the listing's own instruction census. 0 game runs.

    py -I tools\q\qflow_census_lint.py [--root ROOT] [--selftest]

FAILS on
  (a) any row on an `x:` atom (a register of unreachable code / a join of states of different origin: FLOWPASS census, 0 over the image) in the current
      stamp's flow index (out\harness\index\flow.s1.<stamp>.db, read when it exists; never built here) and in the pass run now over a fixed sample of
      functions (qflow_agree.sample + PICKED: the census's shapes), so a changed pass is checked before its index exists;
  (b) any listing mnemonic that writes a GPR and reaches only the pass's default arm (a U row + a fresh u:SITE atom: a cut where a model may be missing)
      and is not in DEFAULT_OK below (the reviewed list: FLOWPASS "The instruction census"). The census of the listing (every `\t// mn ops` line of
      generated\default\wwe2k14_recomp.*.cpp: the mnemonic, its count, one operand sample) is cached per listing fingerprint and code stamp in
      out\harness\index\flow_census.<fingerprint>.<stamp>.json (game-derived: never committed).
--selftest: planted twins: a pass whose `addi` falls to the default arm, and a planted x: row, must each FAIL. Both twins go through run() on a planted
two-mnemonic census, so --selftest also reads what run() reads besides the census: the current stamp's flow index when it exists (qflow_db.db_path) and
the 200-function sample through the pass (qflow_agree.sample, qx7's code index and listing reader).
"""
import glob
import json
import os
import re
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qflow_pass as fp  # noqa: E402

# the census of this listing (S111 FLOWWALK, 2026-11-28: 410 mnemonics, 5,037,911 instructions; these 63 forms, dot forms folded, reach the default arm with
# their listing sample): 32 / 64-bit integer value arithmetic, shifts and logic, the carry forms, the inserts (rlwimi / rldimi read their destination too) and
# the record forms of rlwinm (FLOWPASS "The instruction census": the default arm is a U row for every register read + a fresh atom: a cut, never a loss).
# A mnemonic outside this set that reaches the default arm is a FAIL: a new form, or a pass that stopped modelling one.
DEFAULT_OK = {
    'addc', 'adde', 'addme', 'addze', 'and', 'andc', 'andi', 'andis', 'cntlzd', 'cntlzw', 'divd', 'divdu', 'divw', 'divwu', 'eqv', 'mulhw', 'mulhwu', 'mulld', 'mullw',
    'nand', 'nor', 'not', 'or', 'orc', 'ori', 'oris', 'rldicl', 'rldicr', 'rldimi', 'rlwimi', 'rlwinm', 'rotldi', 'rotlw', 'sld', 'slw', 'srad', 'sradi', 'sraw', 'srawi',
    'srd', 'srw', 'subfc', 'subfe', 'subfze', 'xor', 'xori', 'xoris',
}
# the modelled moves are also tried in their canonical form (the listing's own sample may be an odd one): each must NOT reach the default arm
MODELLED_SAMPLE = {'addi': 'r4,r3,16', 'mr': 'r4,r3', 'rotlwi': 'r4,r3,0', 'add': 'r4,r3,r5', 'lis': 'r4,-32000', 'li': 'r4,12', 'addis': 'r4,r3,1',
                   'subf': 'r4,r3,r5', 'mulli': 'r4,r3,12', 'neg': 'r4,r3', 'clrlwi': 'r4,r3,0', 'extsw': 'r4,r3'}


def census_path(fpr):
    """out\\harness\\index\\flow_census.<listing fingerprint>.<code stamp>.json: keyed on the listing and on this module's code (qcodestamp)"""
    import qcodestamp
    import qx7
    return os.path.join(qx7.IDX, 'flow_census.%s.%s.json' % (fpr, qcodestamp.stamp('qflow_census_lint.py')))


def census(quiet=False):
    """-> {mnemonic: [count, operand sample]} of the listing (cached per fingerprint)"""
    import qx7
    fpr = qx7._fingerprint()
    p = census_path(fpr)
    if fpr != '?' and os.path.exists(p):
        with open(p, encoding='utf-8') as f:
            return json.load(f)
    out = {}
    pat = re.compile(r'^\t// ([A-Za-z][\w.+\-]*) ?(.*?)\s*$', re.M)
    for fn in sorted(glob.glob(os.path.join(qx7.GEN, 'wwe2k14_recomp.*.cpp'))):
        with open(fn, encoding='utf-8', errors='replace') as f:
            for m in pat.finditer(f.read()):
                e = out.get(m.group(1))
                if e is None:
                    out[m.group(1)] = [1, m.group(2)]
                else:
                    e[0] += 1
    if not out:
        return None
    if fpr != '?':
        tmp = '%s.%d.tmp' % (p, os.getpid())
        with open(tmp, 'w', encoding='utf-8') as f:
            json.dump(out, f)
        os.replace(tmp, p)
    return out


class Probe(fp.Pass):
    """the pass with the default arm of arith recorded"""
    hit = None

    def arith(self, site, mn, p):
        fp.Pass.arith(self, site, mn, p)
        if p and fp.REG.match(p[0]) and not mn.startswith(('cmp', 'fcmp', 'mt')) and mn not in ('mflr', 'mfctr', 'mfcr', 'mfocrf', 'mfmsr', 'mftb', 'mfspr', 'mfvscr') \
                and len(p) > 1 and self.cur.d.get(p[0]) == fp.atomf('u:%X' % site):
            Probe.hit = mn


def default_arm(mn, ops, passcls=Probe):
    """-> True when `mn ops` writes a GPR and goes through the pass's default arm"""
    Probe.hit = None
    toks = [x.strip() for x in ops.split(',')] if ops else []
    if not toks or not fp.REG.match(toks[0]):
        return False
    cls = type('P', (passcls,), {})
    p = cls(0x82000000, [[0x82000000, mn, ops, None], [0x82000004, 'blr', '', None]], {}, set(), {})
    try:
        p.run()
    except Exception:      # noqa: BLE001  (a mnemonic the pass cannot step: a finding)
        return True
    return Probe.hit is not None


def x_rows_index():
    """-> (rows on x: atoms in the current stamp's index, the file) or (None, why)"""
    import qflow_db
    p = qflow_db.db_path()
    if not os.path.exists(p):
        return None, 'no flow index for this stamp (%s): the sample below stands in' % os.path.basename(p)
    c = sqlite3.connect('file:%s?mode=ro' % p, uri=True)
    try:
        n = 0
        for k in fp.KINDS:
            n += c.execute("SELECT COUNT(*) FROM ev WHERE kind = ? AND atom >= 'x:' AND atom < 'x;'", (k,)).fetchone()[0]
        for k in ('C', 'H', 'B'):
            n += c.execute("SELECT COUNT(*) FROM ev WHERE kind = ? AND x1 >= 'x:' AND x1 < 'x;'", (k,)).fetchone()[0]
    finally:
        c.close()
    return n, os.path.basename(p)


def x_rows_sample(passcls=None, n=200):
    import qflow_agree
    import qflow_db
    import qx7
    con = qx7._index_con()
    funcs = qflow_agree.sample(con, n)
    ctx = qflow_db._context(con)
    bad = []
    byfile = {}
    for f in funcs:
        r = con.execute('SELECT file FROM funcs WHERE addr = ? AND has_body = 1', (f,)).fetchone()
        if r and r[0]:
            byfile.setdefault(r[0], []).append(f)
    for fn, fs in sorted(byfile.items()):
        with open(os.path.join(qx7.GEN, fn), encoding='utf-8', errors='replace') as fh:
            lines = fh.read().split('\n')
        want = set(fs)
        for i, ln in enumerate(lines):
            m = qx7.DEF_RE.match(ln)
            if not m or int(m.group(1), 16) not in want:
                continue
            fa = int(m.group(1), 16)
            insns, _j = qx7._read_body(lines, i, fa)
            rows = (passcls or fp.Pass)(fa, insns, ctx[0], ctx[1], ctx[2]).run()
            bad += [(fa,) + r for r in rows if str(r[2]).startswith('x:') or (r[1] in ('C', 'H', 'B') and str(r[4]).startswith('x:'))]
    return bad, len(funcs)


def run(passcls=Probe, cen=None, extra_x=0):
    fails = []
    cen = cen if cen is not None else census()
    if cen is None:
        print('could not run: no generated listing (generated\\default is local only)')
        return 2
    nd = []
    for mn, (cnt, ops) in sorted(cen.items()):
        base = mn.rstrip('.')
        if base in DEFAULT_OK:
            continue
        for o in ([MODELLED_SAMPLE[base]] if base in MODELLED_SAMPLE else []) + [ops]:
            if default_arm(mn, o, passcls):
                nd.append((mn, cnt, o))
                break
    for mn, cnt, ops in nd:
        fails.append('mnemonic %s (%d in the listing, e.g. `%s %s`) writes a GPR and reaches only the default arm (not in DEFAULT_OK)' % (mn, cnt, mn, ops))
    n, what = x_rows_index()
    if n is None:
        print('index: %s' % what)
    else:
        print('index %s: %d row(s) on x: atoms' % (what, n + extra_x))
        if n + extra_x:
            fails.append('%d row(s) on x: atoms in %s' % (n + extra_x, what))
    bad, nf = x_rows_sample(None if passcls is Probe else passcls)
    print('sample: %d functions through the pass now: %d row(s) on x: atoms' % (nf, len(bad)))
    if bad:
        fails.append('%d row(s) on x: atoms in the sample, first %s' % (len(bad), bad[0]))
    print('census: %d mnemonics, %d instructions; %d reach the default arm outside DEFAULT_OK' % (len(cen), sum(v[0] for v in cen.values()), len(nd)))
    for f in fails:
        print('FAIL ' + f)
    print('qflow_census_lint: %s' % ('FAIL (%d)' % len(fails) if fails else 'ok'))
    return 1 if fails else 0


def selftest():
    class AddiDefault(Probe):           # the planted twin: addi falls to the default arm
        def arith(self, site, mn, p):
            if mn == 'addi':
                return Probe.arith(self, site, 'addi_unmodelled', p)
            return Probe.arith(self, site, mn, p)
    ok = True
    good = default_arm('addi', 'r4,r3,16')
    print('%s the real pass models `addi r4,r3,16`' % ('ok  ' if not good else 'FAIL'))
    ok &= not good
    bad = default_arm('addi', 'r4,r3,16', AddiDefault)
    print('%s planted: a pass whose addi falls to the default arm is caught' % ('ok  ' if bad else 'FAIL'))
    ok &= bad
    cen = {'addi': [1, 'r4,r3,16'], 'mulld': [1, 'r4,r3,r5']}
    rc = run(AddiDefault, cen)
    print('%s planted: the lint FAILS on that pass (exit %d)' % ('ok  ' if rc == 1 else 'FAIL', rc))
    ok &= rc == 1
    rc = run(Probe, cen, extra_x=1)
    print('%s planted: one row on an x: atom FAILS (exit %d)' % ('ok  ' if rc == 1 else 'FAIL', rc))
    ok &= rc == 1
    print('selftest %s' % ('PASSED' if ok else 'FAILED'))
    return 0 if ok else 1


def main(argv):
    if '--selftest' in argv:
        return selftest()
    return run()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
