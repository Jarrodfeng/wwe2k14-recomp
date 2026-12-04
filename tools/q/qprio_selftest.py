"""Selftest of qprio (S112 lane BATCHPRIO): batch 01 of a mapping pass holds the priority spots. 0 game runs, no index: a planted case.

The planted case is the S112 music pilot: a hand-built unit list (`q read pick --units @FILE`) that names 40 periphery units first and the core
after them: 12818 (an entry, nothing of ours on it), 12838 (an entry, cited by a recent [L] note), 12536 (our hooks), 12532 (our guest read, depth 1).
Each code-first sheet is 10 KB, so qbatches.CODEFIRST_BUDGET puts 12 in a batch.

A. production path: qreadunits.main (`--units LIST --from E --decomp 6 --code-first --out DIR`, the real hook and the real write / qbatches split; the
   sheet builder, the read store and the index are planted) -> batch_list_01 holds the four core units, each line with its tier column, batch.txt the same.
   In batch.txt every entry / dispatcher (tier 1) comes before every ours-only unit (tier 2).
B. the twins: the same call with `--order given` (the old hand order) -> batch_list_01 does NOT hold the core; with qprio.PLANT = 'ours_first'
   (the first build's tier order, ours before entries) -> an ours-only unit stands ahead of an entry in batch.txt (the A check fails on each).
C. qprio.rank: tier, then depth, then the bonus, then unit id (tier 3 by cite weight first); with no reach the pick's own order stands for the
   depth; an ours unit outside the reach does not count; tier = the first tier met.
D. the index: ours_units (pairs hook / native / midasm / replay / feed writer -> hook / replaces / reads), cite_scores (newest session weighs most,
   an open [L] row twice), reach_info (entries = depth 0, fan = other reached units called or built), order_mode refuses a bad value.

    py -I tools\\q\\qprio_selftest.py           exit 0 = all ok
    py -I tools\\q\\qprio_selftest.py --old     check A runs on the old order (`--order given`): it must FAIL (exit 1)
    py -I tools\\q\\qprio_selftest.py --ours-first   check A runs with ours ranked before the entries: it must FAIL (exit 1)
"""
import io
import os
import sys
import tempfile
from contextlib import redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qprio  # noqa: E402

CORE = [12818, 12838, 12536, 12532]
PERIPH = list(range(13000, 13040))
SHEET = 10_000


def planted_index():
    return qprio.Index(ours={12536: {'hook': 7}, 12532: {'reads': 1}, 13005: {'reads': 1}},
                       cites={12838: [2.0, 1, 1], 13001: [0.5, 1, 0], 13002: [0.25, 1, 0]})


def planted_reach():
    depth = {12818: 0, 12838: 0, 12536: 1, 12532: 1}
    depth.update({u: 2 + (u % 2) for u in PERIPH})
    fan = {u: 1 for u in depth}
    fan.update({12818: 9, 12838: 6, 12536: 4})
    return {'depth': depth, 'entry': {12818, 12838}, 'fan': fan}


class _Dummy:
    def __init__(self, *a, **k):
        pass

    def hooks(self):
        pass

    def close(self):
        pass


def run_units(order_given):
    """qreadunits.main through the real hook; -> (batch_list_01 lines, batch.txt lines, printed text)"""
    import qread
    import qreadunits
    import qsheet
    import qshape
    import qreadcodefirst
    import qreadissued
    saved = [(qread, 'open_ro', qread.open_ro), (qprio, 'real_index', qprio.real_index), (qprio, 'units_reach', qprio.units_reach),
             (qsheet, 'Ctx', qsheet.Ctx), (qshape, 'Shaper', qshape.Shaper), (qreadcodefirst, 'build', qreadcodefirst.build),
             (qreadissued, 'record', qreadissued.record)]
    qread.open_ro = lambda *a, **k: _Dummy()
    qprio.real_index = lambda units, root=None: planted_index()
    qprio.units_reach = lambda rest: planted_reach() if '--from' in rest else None
    qsheet.Ctx = _Dummy
    qshape.Shaper = _Dummy
    qreadcodefirst.build = lambda ctx, u, deep: ('code-first sheet (unit %d)\n' % u + 'x' * (SHEET - 40), {'bytes': SHEET})
    qreadissued.record = lambda *a, **k: None
    try:
        with tempfile.TemporaryDirectory() as d:
            argv = ['--units', ','.join(str(u) for u in PERIPH + CORE), '--from', 'sub_82AEDAD8', '--depth', '3', '--decomp', '6', '--code-first', '--out', d]
            if order_given:
                argv += ['--order', 'given']
            buf = io.StringIO()
            with redirect_stdout(buf):
                qreadunits.main(argv)
            with open(os.path.join(d, 'batch_list_01'), encoding='utf-8') as f:
                b1 = f.read().splitlines()
            with open(os.path.join(d, 'batch.txt'), encoding='utf-8') as f:
                bt = f.read().splitlines()
            return b1, bt, buf.getvalue()
    finally:
        for m, n, v in saved:
            setattr(m, n, v)


def batch1_core(b1):
    units = {int(ln.split('\t')[1].split()[1]) for ln in b1}
    return all(u in units for u in CORE)


def entries_first(bt):
    """every tier-1 (entry / dispatcher) line comes before every ours-only line (a unit with ours that is no entry / dispatcher)"""
    kinds = []
    for ln in bt:
        tag = ln.split('\t')[3]
        kinds.append('E' if ('entry' in tag or 'dispatcher' in tag) else 'O' if ' ours ' in ' ' + tag.split(': ', 1)[-1] else '-')
    e = [i for i, k in enumerate(kinds) if k == 'E']
    o = [i for i, k in enumerate(kinds) if k == 'O']
    return bool(e) and bool(o) and max(e) < min(o)


def main():
    fails = []

    def check(ok, what):
        print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
        if not ok:
            fails.append(what)
    old = '--old' in sys.argv
    if '--ours-first' in sys.argv:
        qprio.PLANT = 'ours_first'
    b1, bt, out = run_units(order_given=old)
    twin = old or qprio.PLANT
    check(batch1_core(b1) and entries_first(bt), 'A: batch_list_01 (%d sheets) holds the core units %s and batch.txt puts the entries ahead of ours-only units%s'
          % (len(b1), CORE, ' [a twin: must fail]' if twin else ''))
    if twin:
        return 1 if fails else 0
    tiers = {int(ln.split('\t')[1].split()[1]): ln.split('\t')[3] for ln in b1}
    check(tiers.get(12536, '').startswith('tier 2: ours hook 7') and tiers.get(12532, '').startswith('tier 2: ours reads 1')
          and tiers.get(12818, '').startswith('tier 1: entry') and tiers.get(12838, '').startswith('tier 1: entry'),
          'A: each line carries its tier column (%s)' % '; '.join('%d %s' % (u, tiers.get(u)) for u in CORE))
    head = [int(ln.split('\t')[1].split()[1]) for ln in bt[:5]]
    check(head == [12838, 12818, 12532, 12536, 13005] and len(bt) == len(PERIPH) + len(CORE),
          'A: batch.txt in priority order: entries (depth, the cite breaks their tie), ours (depth, then id), cited, rest (%s)' % head)
    check('priority: 44 units: tier 1 entry 2, tier 2 ours 3, tier 3 cited 2, tier 4 rest 37' in out, 'A: one priority line with the units per tier')
    b1o, bto, outo = run_units(order_given=True)
    check(not batch1_core(b1o) and [int(ln.split('\t')[1].split()[1]) for ln in bto] == PERIPH + CORE and 'order given' in bto[0],
          'B: twin (--order given, the old order): batch_list_01 lacks the core (the A check fails on it)')
    qprio.PLANT = 'ours_first'
    try:
        _b1f, btf, _o = run_units(order_given=False)
    finally:
        qprio.PLANT = ''
    check(not entries_first(btf), 'B: twin (ours before entries, the first build): an ours-only unit stands ahead of an entry (the A check fails on it)')
    # C. rank
    ix = qprio.Index(ours={5: {'hook': 1}}, cites={3: [1.0, 1, 0], 4: [1.0, 1, 0]})
    rch = {'depth': {1: 3, 2: 0, 3: 2, 4: 1, 5: 3, 6: 1, 7: 1}, 'entry': {2}, 'fan': {6: qprio.FANOUT_MIN, 7: qprio.FANOUT_MIN - 1}}
    r = qprio.rank([1, 2, 3, 4, 5, 6, 7], ix, rch)
    check([u for u, _t in r] == [2, 6, 5, 4, 3, 7, 1], 'C: tier, then depth, then bonus, then unit id: %s' % [u for u, _t in r])
    check(r[1][1].startswith('tier 1: dispatcher, fan %d' % qprio.FANOUT_MIN) and r[5][1] == 'tier 4: fan %d, depth 1' % (qprio.FANOUT_MIN - 1),
          'C: a unit with fan >= FANOUT_MIN is a dispatcher, one below is the rest (%s | %s)' % (r[1][1], r[5][1]))
    r3 = qprio.rank([5, 50], qprio.Index(ours={5: {'hook': 1}, 50: {'hook': 1}}), {'depth': {5: 1}, 'entry': set(), 'fan': {}})
    check([t[:6] for _u, t in r3] == ['tier 2', 'tier 4'], 'C: an ours unit outside the reach does not count (%s)' % r3)
    r2 = qprio.rank([9, 8, 3, 7], ix)
    check([u for u, _t in r2] == [3, 9, 8, 7], 'C: no reach: the pick\'s own order breaks the tie (%s)' % [u for u, _t in r2])
    check(qprio.rank([9, 8], ix, given=True) == [(9, 'order given'), (8, 'order given')], 'C: given keeps the order')
    # D. the index
    uo = lambda a: {0x82000000: 1, 0x82000100: 2, 0x82000200: 3, 0x82000300: 4, 0x82000400: 5}.get(a & 0xFFFFFF00)
    ours = qprio.ours_units(uo, [('82000010', 'REX_HOOK_RAW(sub_82000010)', ''), ('82000110', 'WWE2K14_NATIVE_FN(x)', ''),
                                 ('82000210', 'a comment naming it', 'cites'), ('82000220', 'x', 'hook pair')],
                            [0x82000014], [0x82000310], [0x82000410, 0x82000420])
    check(ours == {1: {'hook': 2}, 2: {'replaces': 1}, 3: {'hook': 1}, 4: {'replaces': 1}, 5: {'reads': 2}}, 'D: ours_units kinds per unit: %s' % ours)
    cs = qprio.cite_scores(uo, [('claims/s112_X.json', 112, True, 0x82000010), ('claims/s110_Y.json', 110, False, 0x82000110)],
                           [('docs/research/s111/N.md', 111, 'sub_82000210 is the runner [C]\nsub_82000310 maybe [L]\nno cite here'),
                            ('docs/research/s112/M.md', 112, 'see 0x82000010 and sub_82000010')])
    check(cs == {1: [3.0, 2, 1], 2: [1.0 / 3, 1, 0], 3: [0.5, 1, 0], 4: [1.0, 1, 1]},
          'D: cite_scores: newest session 1, older 1/(1+gap), an open row x2, one count per source: %s' % cs)

    class G:
        pass
    g = G()
    g.members = {1: [10], 2: [20], 3: [30]}
    g.out = {10: {20, 30, 99}, 20: {21}}
    g.uof = {10: 1, 20: 2, 21: 2, 30: 3, 99: 9}
    g.cls = {20: [30]}
    g.use_cls = True
    ri = qprio.reach_info(g, {'units': [(1, 0), (2, 1), (3, 1)]})
    check(ri == {'depth': {1: 0, 2: 1, 3: 1}, 'entry': {1}, 'fan': {1: 2, 2: 1, 3: 0}}, 'D: reach_info: %s' % ri)
    try:
        qprio.order_mode(['--order', 'reach'])
        bad = False
    except qprio.PrioError:
        bad = True
    check(bad and qprio.order_mode([]) == 'priority' and qprio.order_mode(['--order', 'given']) == 'given', 'D: order_mode: priority by default, given, a bad value refused')
    print('qprio selftest: %d failed' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
