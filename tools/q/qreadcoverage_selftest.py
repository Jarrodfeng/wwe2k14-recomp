r"""selftest of tools/q/qreadcoverage.py and tools/handback/check_coverage.py (S111 COVREPORT): a fixture note reading an unmapped unit is listed, a mapped one is not,
the planted twin (WWE_COVREPORT_PLANT=shift: every unit moved by one) is seen failing, the claims' evidence addresses count, the since filter, the aggregate ranking,
the check row (PASS with a WARN line; SKIP with no note)."""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'handback'))

import qreadcoverage as C  # noqa: E402
import check_coverage as CC  # noqa: E402

# functions: 0x82000100 (unit 10, mapped in page_a), 0x82000200 (unit 11, in no page), 0x82000300 (unit 12, in page_b), size 0x80 each
STARTS = [0x82000100, 0x82000200, 0x82000300]
SIZES = [0x80, 0x80, 0x80]
UIDS = [10, 11, 12]
NOTE = """# T
## Verdict
x
## What I read

- `decomp sub_82000100`, `decomp sub_82000210 --range 0x82000210..0x82000230`, `look 0x836F38D0`
- `show src/a.h:1-5`

## Sites the build will touch
sub_82000300 is named here but was not read
"""
NOTE2 = "# T2\n## What I read\n\n- `decomp sub_82000100`\n"
NOCLAIM = "# T3\n## Verdict\nnothing read\n"


def maps(plant=''):
    return C.Maps(C.Lookup(STARTS, SIZES, UIDS, plant), {10: {'page_a'}, 12: {'page_b'}}, {'page_a': {10, 99}, 'page_b': {12}}, {11: {'purpose': 'p11', 'confidence': 'low'}})


def main():
    fails = []

    def check(ok, what):
        print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
        if not ok:
            fails.append(what)
    tmp = tempfile.mkdtemp(prefix='qcov_')
    nd = os.path.join(tmp, 'docs', 'research', 's111')
    os.makedirs(nd)
    os.makedirs(os.path.join(tmp, 'db', 'claims'))
    for n, t in (('A.md', NOTE), ('B.md', NOTE2), ('C.md', NOCLAIM)):
        with open(os.path.join(nd, n), 'w', encoding='utf-8') as fh:
            fh.write(t)
    with open(os.path.join(tmp, 'db', 'claims', 's111_C.json'), 'w', encoding='utf-8') as fh:
        fh.write('[{"address": "0x82000310", "evidence": "decomp sub_82000300", "note": "docs/research/s111/C.md"}]')
    m = maps()
    check(C.read_section(NOTE).count('decomp') == 2 and 'sub_82000300' not in C.read_section(NOTE), 'read_section: the What I read section only, to the next heading')
    line, info = C.analyse_note(os.path.join(nd, 'A.md'), m, tmp)
    check(info['n'] == 2 and info['unmapped'] == {11: 1} and info['pages'] == {'page_a': 1}, 'a note reading an unmapped unit lists it, the mapped unit is not (%s)' % info)
    check('2 game functions beyond the maps (1 in no page: unit 11 (1 fn)); pages used: page_a (1 fn)' in line, 'the one line (%s)' % line)
    check(0x836F38D0 not in [a for a in C.addrs_in(C.read_section(NOTE)) if m.lookup.func_of(a)[0]], 'a data address is not a function read')
    line2, info2 = C.analyse_note(os.path.join(nd, 'B.md'), m, tmp)
    check(info2['unmapped'] == {} and '(0 in no page)' in line2, 'a note reading only a mapped unit lists nothing unmapped (%s)' % line2)
    # the planted twin: every unit shifted by one -> the mapped unit 10 becomes 11 (no page): the same assertion must now FAIL
    pm = maps('shift')
    _l, pinfo = C.analyse_note(os.path.join(nd, 'B.md'), pm, tmp)
    check(pinfo['unmapped'] != {}, 'planted twin (shift): the mapped function is seen as unmapped, so the clean assertion would fail')
    lc, ic = C.analyse_note(os.path.join(nd, 'C.md'), m, tmp)
    check(ic['n'] == 1 and ic['pages'] == {'page_b': 1}, 'a claims file of the note adds its evidence addresses (%s)' % lc)
    # the aggregate
    notes = C.collect(tmp, m)
    rep = C.aggregate(notes, m, [(11, 10), (12, 11)])
    check(rep['notes'] == 3 and rep['unmapped_units'] == 1 and rep['units'][0]['unit'] == 11 and rep['units'][0]['notes'] == 1, 'aggregate: unit 11 is the unmapped one (%s)' % rep['units'])
    check(rep['areas'][0]['units'] == [11] and rep['areas'][0]['nearest'] == [('page_b', 1)], 'aggregate: the area names the nearest page by callers (%s)' % rep['areas'])
    pg = {p['page']: p for p in rep['pages']}
    check(pg['page_a']['read_units'] == 1 and pg['page_b']['read_units'] == 1, 'aggregate: per-page read counts')
    check(C.collect(tmp, m, since='2999-01-01') == [], '--since in the future drops every note (an uncommitted note is dated today)')
    # the check row
    st = {'docs/research/s111/A.md': 'A', 'docs/research/s111/C.md': 'D', 'src/x.cpp': 'M'}
    v, why, ns = CC.judge(st, tmp, m)
    check(v == 'PASS' and len(ns) == 1 and ns[0].startswith('WARN docs/research/s111/A.md: raw reads: 2 game functions'), 'row: PASS with a WARN line for a note with a function in no page (%s)' % ns)
    v, why, ns = CC.judge({'docs/research/s111/B.md': 'A'}, tmp, m)
    check(v == 'PASS' and ns and not ns[0].startswith('WARN'), 'row: a fully mapped note prints its line with no WARN')
    v, why, ns = CC.judge({'src/x.cpp': 'M', 'docs/research/s111/NOPE.md': 'A'}, tmp, m)
    check(v == 'SKIP', 'row: SKIP when the diff holds no note with a What I read section')
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
