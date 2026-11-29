r"""Selftest of qsettled + the gapsort S bucket + the claims `settled=` column (S111 GAPCLOSE): `py -I tools\q\qsettled_selftest.py`   (0 game runs)

Planted verdict rows: COVERED / HABIT move an E unit to S (the note named), DIFFERS keeps it in E marked "lead", an [L] row or a row without the
column (even when its prose says COVERED) settles nothing, a superseded row is struck. The claims block accepts `settled=` on a [C] row only.
A planted claim that denies a stored reading flags it; the same claim without the denial does not.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import qgapsort  # noqa: E402
import qsettled  # noqa: E402

FAILS = []


def check(ok, what):
    print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        FAILS.append(what)


def row(addr, mark, claim, note, **kw):
    r = {'address': '0x%08X' % addr, 'function': '0x%08X' % addr, 'mark': mark, 'claim': claim, 'evidence': 'e', 'note': 'docs/research/s111/%s.md' % note,
         'file': 'claims/s111_%s.json' % note}
    r.update(kw)
    return r


def e_facts(**kw):
    f = {'unit': 1, 'nfunc': 1, 'bytes': 900, 'calls': 3, 'distinct': 3, 'kinds': {'draw': 2, '?': 1}, 'tag': '', 'lib': None, 'xdk_libs': [],
         'self_ops': {}, 'c_ops': {}, 'rec_self': [], 'c_rec': [], 'uncovered_ops': [], 'feed': [], 'texbuild': False}
    f.update(kw)
    return f


def main():
    F, G = 0x82C16178, 0x82C16B48
    rows = [row(F, 'C', 'drains the deferred releases', 'N1', settled='COVERED'),
            row(G, 'C', 'times the pass', 'N2', settled='DIFFERS'),
            row(G, 'C', 'times the render thread', 'N3', settled='HABIT'),
            row(0x82D68748, 'L', 'quad upload', 'N4', settled='COVERED'),
            row(0x82D68810, 'C', 'COVERED: the rect writer is covered by our replay', 'N5'),
            row(0x82BD47A0, 'C', 'old: texture lock', 'OLD', settled='DIFFERS'),
            row(0x82BD47A0, 'C', 'new: texture lock draws nothing', 'NEW', settled='COVERED', supersedes='docs/research/s111/OLD.md')]
    vm = qsettled.verdicts(rows)
    check(set(vm) == {F, G, 0x82BD47A0}, 'verdicts: only live [C] rows with the column (L row, prose-only row left out; got %s)' % sorted(hex(a) for a in vm))
    check(vm[0x82BD47A0][0][0] == 'COVERED' and len(vm[0x82BD47A0]) == 1, 'verdicts: the superseded DIFFERS row is struck')
    check(qsettled.decide([F], vm)[0] == 'settled' and 'N1' in qsettled.decide([F], vm)[1], 'decide: COVERED -> settled, the note named')
    check(qsettled.decide([G], vm)[0] == 'lead' and 'N2' in qsettled.decide([G], vm)[1], 'decide: DIFFERS beside HABIT -> lead')
    check(qsettled.decide([F, G], vm)[0] == 'lead', 'decide: one DIFFERS function keeps the unit a lead')
    check(qsettled.decide([0x82D68748, 0x82D68810], vm) == (None, ''), 'decide: [L] row and prose-only row settle nothing')
    # the sorter
    plain = e_facts()
    b, rule, ev = qgapsort.classify(plain)
    check(b == 'E' and rule.startswith('E1'), 'twin: the E unit without a verdict stays E')
    b, rule, ev = qgapsort.classify(e_facts(settled=qsettled.decide([F], vm)))
    check(b == 'S' and rule.startswith('S1') and 'COVERED by N1' in ev and 'was E1' in ev, 'COVERED row: E -> S, note and old rule in the evidence (%s)' % ev[:70])
    b, rule, ev = qgapsort.classify(e_facts(settled=qsettled.decide([0x82BD47A0], vm)))
    check(b == 'S' and 'NEW' in ev and 'OLD' not in ev, 'the live (superseding) row decides')
    b, rule, ev = qgapsort.classify(e_facts(settled=qsettled.decide([G], vm)))
    check(b == 'E' and rule.startswith('E1') and 'lead: DIFFERS in N2' in ev, 'DIFFERS row: stays E, marked lead (%s)' % ev[-40:])
    for name, f in (('D', dict(calls=0, kinds={}, distinct=0)), ('A', dict(calls=0, kinds={}, distinct=0, c_rec=[0x82C230A8]))):
        got = qgapsort.classify(e_facts(settled=('settled', 'COVERED by N1'), **f))[0]
        check(got == name, 'a verdict moves only E: a %s unit stays %s (got %s)' % (name, name, got))
    check('S' in qgapsort.BUCKETS and 'S' in qgapsort.BUCKET_NAMES, 'S is a bucket with a name')
    # the claims block
    sys.path.insert(0, os.path.join(REPO, 'tools', 'handback'))
    import importlib.util
    spec = importlib.util.spec_from_file_location('claims', os.path.join(REPO, 'tools', 'handback', 'claims.py'))
    cl = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(cl)
    base = '0x82C16178 | %s | the drain unbinds | evidence: decomp sub_82C16178 +E0'

    def parse(mark, extra):
        try:
            return cl.parse_claims('```claims\n' + base % mark + extra + '\n```\n')[0], None
        except cl.ClaimsError as e:
            return None, str(e)
    r, e = parse('C', ' | settled=COVERED | system=render')
    check(r is not None and r['settled'] == 'COVERED' and r['system'] == 'render', 'claims: settled=COVERED parses on a [C] row')
    r, e = parse('C', ' | settled=covered')
    check(r is None and 'COVERED|HABIT|DIFFERS' in (e or ''), 'claims: a value outside COVERED|HABIT|DIFFERS is refused')
    r, e = parse('L', ' | settled=COVERED')
    check(r is None and '[C] row' in (e or ''), 'claims: settled= on an [L] row is refused')
    r, e = parse('C', ' | settled=HABIT | settled=COVERED')
    check(r is None and 'two settled' in (e or ''), 'claims: two settled= fields are refused')
    r, e = parse('C', '')
    check(r is not None and r['settled'] is None, 'claims: no column = no verdict')
    # the contradicted reading
    reading = 'Render command thread routine: under a lock binds buffers to slots and sets indices.'
    deny = [row(F, 'C', 'the drain binds no buffer to any slot and sets no index: each bind call passes null', 'N1')]
    keep = [row(F, 'C', 'the drain unbinds buffers from slots with null binds before freeing its lists', 'N1')]
    fl = qsettled.reading_flags(7, reading, deny, lambda a: 7)
    check(len(fl) == 1 and 'contradicted by [C]' in fl[0] and 'N1' in fl[0], 'reading: a [C] claim that denies it is flagged, note named (%s)' % fl[:1])
    check(qsettled.reading_flags(7, reading, keep, lambda a: 7) == [], 'twin: the same claim without the denial flags nothing')
    check(qsettled.reading_flags(7, reading, deny, lambda a: 8) == [], 'twin: a claim on a function of another unit flags nothing')
    check(qsettled.reading_flags(7, reading, [dict(deny[0], mark='L')], lambda a: 7) == [], 'twin: an [L] claim flags nothing')
    print('qsettled_selftest: %d failed' % len(FAILS))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
