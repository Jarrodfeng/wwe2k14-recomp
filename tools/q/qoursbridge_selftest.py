"""Self-test of qoursbridge (S111 OURS100 lane B): `py -I tools/q/qoursbridge_selftest.py [--no-real]`   (0 game runs)

A. A FAKED answer per verb (feed / pairs / ostate / exprdiff / texdiff / variantdiff / str, invented files and addresses): each verb's
   answer reaches the right site, and its planted twin (the same site one block down, or a function the verb does not know) gets the
   "none" answer. A twin that is NOT told apart from the real site exits 2.
B. The real tree (skipped by --no-real): every namecmp literal of src\\renderer_scene\\front_end.cpp gets "image string at 0x.. / none"
   (or the prefix answer), and the define test in ChooseEffect reads "no diff tool covers this site".
Exit 0 = all pass, 1 = a check failed, 2 = a planted twin was NOT caught.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qoursbridge as qb  # noqa: E402

FAILS, UNCAUGHT = [], []


def check(name, ok, detail=''):
    print('%s  %s%s' % ('ok  ' if ok else 'FAIL', name, '' if ok else '   ' + detail))
    if not ok:
        FAILS.append(name)


def twin(name, real_ok, twin_ok, detail=''):
    """The real case passes AND the twin (the wrong expectation / the other site) is not mistaken for it."""
    check(name, real_ok, detail)
    if not twin_ok:
        print('TWIN NOT CAUGHT  %s   %s' % (name, detail))
        UNCAUGHT.append(name)


F = 'src/fake/look.cpp'


class Fake:
    """Answers by the verb's first words; counts calls (each verb must run once per file / per run, not per site)."""
    root = qb.ROOT

    def __init__(self, fail=()):
        self.calls, self.fail = [], set(fail)

    def run(self, argv, timeout=0):
        self.calls.append(list(argv))
        v = argv[0]
        if v in self.fail:
            return 1, 'boom: %s verb failed\n' % v
        if v == 'feed':
            return 0, ('%s:40 model        ReadWord   field  dev+48   writer K  |  x\n      seen: yes\n%s:41 ring ReadWord field\n' % (F, 'src/fake/other.cpp'))
        if v == 'pairs':
            return 0, json.dumps({'ours': F, 'n': 2, 'pairs': [
                {'file': F, 'line': 11, 'game': '82BAAEE8', 'rel': 'MIRRORS', 'ours': 'A'},
                {'file': F, 'line': 90, 'game': '8259F1E8', 'rel': 'WATCHES', 'ours': 'B'}]})
        if v == 'ostate':
            return 0, json.dumps({'ref': 'x', 'facts': [   # S111 SHEETFAST: one run answers every function (argv = ostate --facts)
                {'fn': 'ns::Fn', 'field': 'alpha_test', 'value': {'rule': 'kRef'}, 'at': F + ':60'}]})
        if v == 'exprdiff':
            return 0, json.dumps({'rows': [{'input': 'yX:ps.c1.x', 'verdict': 'DIFF', 'ours_at': [F + ':20']}]})
        if v == 'texdiff':
            return 0, json.dumps({'rows': [{'effect': 'yX', 'stage': 'ps', 'slot': 2, 'ours': [{'flag': 'HABIT', 'at': [F + ':30-32']}]}]})
        if v == 'variantdiff':
            return 0, ('== yX\n    HABIT     m0 shadow   game p3 a  ours p3 b  -- see src/fake/zzz.cpp:5 in the prose  [%s:50, %s:51]\n' % (F, F))
        return 2, 'unknown verb'

    def multi(self, argvs, timeout=0):
        out = []
        for a in argvs:
            self.calls.append(list(a))
            pat = a[1]
            exact = pat.startswith('^')
            lit = pat[1:-1].replace('\\', '') if exact else pat.replace('\\', '')
            if exact and lit == 'yCh_trans':
                out.append((0, '1 strings match /%s/\n  0x8201E978 "yCh_trans"\n      sub_825AB5E0                 0x825AB6C0\n' % pat))
            elif not exact and lit == 'yBG_':
                out.append((0, '2 strings match /yBG_/\n  0x82010000 "yBG_Foo"\n      sub_8250\n'))
            elif exact and lit == 'boom':
                out.append((1, 'str: failed'))
            else:
                out.append((0, '0 strings match /%s/\n' % pat))
        return out


def site(line, kind='pick', fn='Fn', end=None, text=None):
    s = {'file': F, 'function': fn, 'line': line, 'kind': kind}
    if end:
        s['end_line'] = end
    if text is not None:
        s['text'] = text
    return s


def part_a():
    f = Fake()
    b = qb.Bridge(f)
    rows = b.run_sites([site(40), site(41), site(11), site(60), site(20), site(21), site(31), site(34), site(51), site(80),
                        site(99, fn='NoFacts')])
    by = {r['line']: r['bridge'] for r in rows}
    feed_hit, feed_twin = by[40]['feed'], by[41]['feed']
    twin('feed: the row at the site line, not the other file / line', feed_hit.startswith('1 feed row') and 'model' in feed_hit,
         feed_twin == 'no feed row', feed_twin)
    twin('pairs: a cite on the site line (and +3 either side), the cite 80 lines away is not one',
         '0x82BAAEE8 MIRRORS' in by[11]['pairs'] and 'no cite' not in by[11]['pairs'], 'no cite' in by[80]['pairs'], by[80]['pairs'])
    twin('ostate: the fact at the site line; twin: another line of the same function',
         'alpha_test=kRef' in by[60]['ostate'], by[40]['ostate'].startswith('no fact at this site (1 in the function)'), by[40]['ostate'])
    twin('exprdiff row at its ours_at line, twin one line down is uncovered',
         'exprdiff: 1 row(s) yX:ps.c1.x DIFF' in by[20]['diff'], by[21]['diff'] == qb.NO_COVER, by[21]['diff'])
    twin('texdiff row covers a range (30-32); twin line 34 is outside it',
         'texdiff: 1 row(s) yX:ps s2 HABIT' in by[31]['diff'], by[34]['diff'] == qb.NO_COVER, by[34]['diff'])
    twin('variantdiff reads the trailing [file:line] list, not the file:line in the prose',
         'variantdiff:' in by[51]['diff'] and 'HABIT' in by[51]['diff'], by[80]['diff'] == qb.NO_COVER, by[80]['diff'])
    check('a site at a line with only an ostate fact is "ostate fact only", not "no diff tool covers"',
          by[60]['diff'].startswith('ostate fact only'), by[60]['diff'])
    check('the covered flag follows the diff answer', by[20]['covered'] and not by[21]['covered'])
    check('the line carries every cell', all(k + ':' in by[40]['line'] for k in ('feed', 'pairs', 'ostate', 'diff')), by[40]['line'])
    # each verb once per file / per run, however many sites
    cnt = {}
    for c in f.calls:
        cnt[c[0]] = cnt.get(c[0], 0) + 1
    check('one feed / pairs / exprdiff / texdiff / variantdiff run for 11 sites', all(cnt.get(v) == 1 for v in
          ('feed', 'pairs', 'exprdiff', 'texdiff', 'variantdiff')), str(cnt))
    check('ostate once per run, not per function name (Fn, NoFacts)', cnt.get('ostate') == 1, str(cnt))


def part_a2():
    # the string lookups
    b = qb.Bridge(Fake())
    rows = b.run_sites([
        site(70, 'namecmp', text='if (n == "yCh_trans" || n == "nonesuch") {'),
        site(71, 'namecmp', text='if (s.rfind("yBG_", 0) == 0) {'),
        site(72, 'namecmp', text='if (x == "boom") {'),
        site(73, 'namecmp', text='int a = 1;'),
        site(74, 'pick', text='if (n == "yCh_trans") {')])
    s = [r['bridge'] for r in rows]
    twin('str: an exact image string gives its address and refs; the unknown literal gives "none"',
         '"yCh_trans": image string at 0x8201E978 (1 code/data ref)' in s[0]['str'], '"nonesuch": none' in s[0]['str'], s[0]['str'])
    check('str: a prefix test names the substring hits', 'no exact image string; 2 contain it (first 0x82010000)' in s[1]['str'], s[1]['str'])
    check('str: a failed lookup is UNAVAILABLE, not "none"', 'UNAVAILABLE (str: str: failed)' in s[2]['str'], s[2]['str'])
    check('str: a namecmp site with no literal says so', s[3]['str'] == 'no string literal on the site', s[3]['str'])
    check('str: only namecmp sites are looked up', 'str' not in s[4])
    twin('literals(): compares and name calls found, a bare literal argument is not',
         qb.literals('if (a == "x" || "y" != b || s.rfind("z", 0) == 0 || std::strcmp(d, "w") == 0)') == ['x', 'y', 'z', 'w'],
         qb.literals('Log("hello"); f("q", 1);') == [])
    # a verb that fails is UNAVAILABLE in its cell, never silently "none" / "no diff tool covers"
    for v, cell in (('feed', 'feed'), ('pairs', 'pairs'), ('ostate', 'ostate'), ('texdiff', 'diff')):
        r = qb.Bridge(Fake(fail=(v,))).run_sites([site(40)])[0]['bridge']
        check('a failed %s is UNAVAILABLE in its cell' % v, 'UNAVAILABLE (%s' % v in r[cell], r[cell])
    r = qb.Bridge(Fake(fail=('texdiff',))).run_sites([site(21)])[0]['bridge']
    check('a failed diff verb never reads "no diff tool covers this site"', r['diff'] != qb.NO_COVER, r['diff'])
    # parse_multi
    t = '== [1/2] q a\nx\n-- [1/2] exit 0  0.1 s\n== [2/2] q b\ny\n-- [2/2] exit 1  0.1 s\nmulti: 2 questions\n'
    check('parse_multi: bodies and exit codes in order', qb.parse_multi(t, 2) == [(0, 'x'), (1, 'y')], str(qb.parse_multi(t, 2)))


def part_b():
    root = qb.ROOT
    fe = 'src/renderer_scene/front_end.cpp'
    if not os.path.exists(os.path.join(root, fe)):
        print('SKIP  part B: no %s' % fe)
        return
    sites = qb.scan_namecmp(fe)
    lits = sorted({x for s in sites for x in qb.literals(s['text'])})
    check('B: front_end.cpp has namecmp literals', len(lits) > 20, str(len(lits)))
    b = qb.Bridge(qb.Runner(root))
    got = b.lookup_strings(lits)
    ok = lambda v: v.startswith('image string at 0x') or v == 'none' or v.startswith('no exact image string;')
    badv = {k: v for k, v in got.items() if not ok(v)}
    check('B: every namecmp literal (%d) answered "image string at 0x.. / none / prefix"' % len(lits), len(got) == len(lits) and not badv,
          str(list(badv.items())[:3]))
    img = [k for k, v in got.items() if v.startswith('image string at 0x')]
    print('     B: %d exact image strings, %d none, %d prefix-only' % (len(img), sum(v == 'none' for v in got.values()),
                                                                     sum(v.startswith('no exact') for v in got.values())))
    # the CAAPOSTCAST site: ChooseEffect's define test
    lines = open(os.path.join(root, fe), encoding='utf-8', errors='replace').read().splitlines()
    start = next(i for i, l in enumerate(lines, 1) if l.startswith('FxChoice ChooseEffect('))
    line = next(i for i in range(start, start + 170) if 'HasDefine' in lines[i - 1])
    r = b.run_sites([{'file': fe, 'function': 'ChooseEffect', 'line': line, 'kind': 'pick'}])[0]['bridge']
    print('     B: ChooseEffect define test at line %d: %s' % (line, r['line'][:300]))
    check('B: the CAAPOSTCAST define test reads "%s"' % qb.NO_COVER, r['diff'] == qb.NO_COVER, r['diff'])


def main():
    part_a()
    part_a2()
    if '--no-real' not in sys.argv:
        part_b()
    if UNCAUGHT:
        print('selftest: %d planted twin(s) NOT caught' % len(UNCAUGHT))
        return 2
    print('selftest: %s' % ('%d FAILED' % len(FAILS) if FAILS else 'all passed'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
