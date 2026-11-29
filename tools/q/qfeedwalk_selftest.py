"""Selftest of tools\\q\\qfeedwalk.py (S111 WRITERS166). 0 game runs; planted reads and a planted `q consumers` runner.

The planted read has a writer ONLY the flow walk finds (no field-index store for it): before apply() the row is `unknown`, after it `known` with the
method flow-walk; a chain read finds its writer through the loaders of the parent field; a helper-parameter read stays a named cut.
"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qfeedwalk as W   # noqa: E402

fails = []


def check(name, ok, info=''):
    print(('PASS ' if ok else 'FAIL ') + name + (' ' + str(info) if (info and not ok) else ''))
    if not ok:
        fails.append(name)


def ent(off, rw, func, letter='C', mark='exact', width=4):
    return dict(off=off, rw=rw, func='sub_%08X' % func, func_addr=func, letter=letter, mark=mark, width=width)


def walk(entries, cuts=None):
    offs = {}
    for e in entries:
        offs.setdefault(str(e['off']), []).append(e)
    return W.Walk({'offsets': offs, 'coverage': {'cut': cuts or {}}, 'verdict': [{'verdict': 'NOT PROVEN'}]})


A, B, F1, F2 = 0x82500000, 0x82500100, 0x82500200, 0x82500300
g_walk = walk([ent(476, 'W', A), ent('0+4*n', 'W', B, 'L', 'exact'), ent(608, 'R', F1), ent(608, 'W', F2, 'L', 'superset')],
              {'a stack address holding the object leaves sub_82C79000 through a phi row': 4})
f_walk = walk([ent(8, 'W', F2), ent(12, 'R', F1)])


def runner(args):
    if args[:2] == ['--global', '0x83000010']:
        return g_walk
    if args[:2] == ['--global', '0x83000020']:
        return walk([ent(4, 'W', A)], {'a callee reads r31 at entry, which the call rows do not carry: the object may be in it': 3})
    if args[:2] == ['--field', '608']:
        return f_walk if args[-1] == 'sub_%08X' % F1 else W.Walk(None)
    return W.Walk(None)


def prow(addr, off, route='global', key='g:83000010', kind='field', reason='', line=10):
    return dict(file='src/x.h', line=line, func='Fn', reader='ReadWord', kind=kind, addr=addr, family='arena', base='b', off=str(off), width='4',
                route=route, key=key, reason=reason, result='unknown', writers_n='', top_writers='')


# ranges / lattice / steps
check('ranges', W.parse_ranges('0-80,0x10-inf') == [(0, 80), (16, W.INF)])
check('step list', W.parse_step('104672+28*3') == [104672, 104700, 104728])
check('lattice reaches 476 (0 + 4n)', W.lattice_hits(0, 4, 4, [(476, 480)]))
check('lattice misses 477..479 only range', not W.lattice_hits(0, 8, 4, [(4, 8)]))
check('root parse', W.parse_root('G:A;B>608>4+4*2') == ('G', [0xA, 0xB], [[608], [4, 8]]))

# 1. a global-rooted read: the exact writer A is C; the lattice writer B comes with it (<= WIDE)
x = W.resolve_row(prow('obj+476', 476), {}, runner)
check('global read: state C', x.state == 'C', (x.state, x.cuts))
check('global read: exact writer A [C], lattice writer B gated [L]', x.gate.get(A) == 'C' and x.gate.get(B) == 'L', x.gate)
# an offset only the lattice reaches: L
x = W.resolve_row(prow('obj+12', 12), {}, runner)
check('lattice-only read: L', x.state == 'L' and list(x.gate) == [B], (x.state, x.gate))
# 2. a chain read: the loaders of +608 are F1; the field walk of F1 writes +8 (F2)
x = W.resolve_row(prow('p+8', 8, route='chain', key='p(g:83000010,608)'), {}, runner)
check('chain read: L through the loaders', x.state == 'L' and list(x.gate) == [F2], (x.state, x.gate, x.cuts))
# 3. cuts stay named
x = W.resolve_row(prow('x+4', 4, route='unresolved', key='', reason='parameter of a helper (its callers are not followed)'), {}, runner)
check('helper parameter: cut, named', x.state == 'cut' and 'helper parameter' in x.cuts[0], (x.state, x.cuts))
x = W.resolve_row(prow('r13', 0, route='', key='', kind='forward'), {}, runner)
check('forwarded address: cut', x.state == 'cut', x.state)
# 4. a curated origin names the root of an unresolved base; its acc narrows to a range
org = {('src/x.h', 10, 'm+idx'): ('G:83000010', '476-480', 'planted')}
x = W.resolve_row(prow('m+idx', 0, route='unresolved', key='', reason='parameter of a helper'), org, runner)
check('curated origin: C', x.state == 'C' and A in x.gate, (x.state, x.gate))
# 5. no writer found: unknown with the walk's cuts named
x = W.resolve_row(prow('obj+900', 900, key='g:83000020'), {}, runner)
check('no writer: unknown, NOT PROVEN with cuts named', x.state == 'unknown' and any('NOT PROVEN' in c for c in x.cuts), (x.state, x.cuts))

# 5b. a set of writers wider than GATE_MAX is found but is no gate
wide_walk = walk([ent(0, 'W', 0x82600000 + 0x100 * i) for i in range(W.GATE_MAX + 1)])
x = W.resolve_row(prow('obj+idx', 0, key='g:83000030'), {}, lambda a: wide_walk)
check('too many writers: wide, no gate', x.state == 'wide' and not x.gate, (x.state, len(x.gate)))

# 6. the writers file and apply(): the planted read is unknown before, known (flow-walk) after
tmp = os.path.join(tempfile.mkdtemp(), 'w.tsv')
res = [(prow('obj+476', 476), W.resolve_row(prow('obj+476', 476), {}, runner))]
W.write_writers(res, tmp)
tab = W.load_writers(tmp)
check('writers file roundtrip', tab.get(('src/x.h', 10, 'obj+476'), {}).keys() == {A, B}, tab)
rows = [prow('obj+476', 476), prow('obj+900', 900)]
check('before apply: unknown', rows[0]['result'] == 'unknown')
n = W.apply(rows, tab)
check('after apply: known, method flow-walk, the other row untouched',
      n == 1 and rows[0]['result'] == 'known' and 'flow-walk' in rows[0]['top_writers'] and rows[1]['result'] == 'unknown', rows)
grow = [dict(prow('obj+476', 476), result='writer unknown', wfuncs={}, methods='', cand=set())]
W.apply(grow, tab)
check('qfeedgates row: known with the method flow-walk and the writers as gates', grow[0]['result'] == 'known' and grow[0]['methods'] == 'flow-walk' and set(grow[0]['wfuncs']) == {A, B}, grow)
import qfeedgates   # noqa: E402
check('qfeedgates.boundary counts the flow-walk writers (a gated row)', set(qfeedgates.boundary([dict(grow[0], source='qfeed')])[0]) == {A, B})

print('FAILED: %s' % fails if fails else 'qfeedwalk selftest: all passed')
sys.exit(1 if fails else 0)
