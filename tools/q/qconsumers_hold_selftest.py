"""Self-test of q consumers' QMISS5 parts (S111): `py -I tools/q/qconsumers_hold_selftest.py`   (0 game runs; planted listings only, no game code)

  cut sites   every cut is kept with its function, offset, register and reason (text and --json `cut_at`), not only counted; the text groups
              them by reason, then function, `--cuts N` functions per reason with a `shown K of N` line (review: 198 flat lines)
  tail        a function that tail-calls the origin passes the result on: the tail caller's callers are followed (the old code cut: "tail call")
  holders     a pointer stored into a global word / a field of the object a global points to: the readers of that location load it back (--holders N);
              a store into a field of any other object stays a cut (its readers are class-blind; review S111 QMISS5)
Each check has its twin (the same question against the old behaviour / without the flag must NOT find it).
Exit 0 = all pass, 1 = a check failed, 2 = a planted twin was NOT caught.
"""
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qconsumers  # noqa: E402
import qconsumers_hold as hold  # noqa: E402
import qslice_selftest as qs  # noqa: E402
from qslice_selftest import check, twin  # noqa: E402

G = 0x839400F8
LIS = 'lis r11,-31852'          # 0x8394 << 16


def reads(r, off):
    return [h for h in r['offsets'].get(str(off), []) if h['rw'] == 'R']


def planted():
    tmp = tempfile.mkdtemp(prefix='qconsumers_hold_selftest_')
    try:
        S = qs.PlantSource(tmp)
        X = 0x82400000
        S.add(X, ['blr'])
        # ---- cut sites: a callee entered past the depth limit is listed with its place, register and reason
        R = 0x82400020
        S.add(R, ['lwz r4,60(r3)', 'blr'])
        C = 0x82400100
        S.add(C, ['bl 0x%08x' % X, 'bl 0x%08x' % R, 'blr'])
        S.edge(C, C, X)
        sc, ex = qconsumers.run_ret(S, X, None, 0)
        r = qconsumers.result_of(sc, ex, None, 'ret')
        ca = r['coverage']['cut_at']
        d = ca.get('depth', [])
        check('cut sites: the depth cut is kept with function, offset, register and reason',
              len(d) == 1 and d[0]['func'] == S.name(C) and d[0]['off'] == '+0x4' and d[0]['reg'] == 'r3' and 'depth 0 reached' in d[0]['detail'] and d[0]['site'] == '0x%08X' % (C + 4), str(ca))
        lines = []
        qconsumers.print_result(r, lines.append)
        check('cut sites: the text output prints the function, its site and the callee', any('cut sites' in x for x in lines)
              and any(S.name(C) in x and '+0x4 r3' in x and S.name(R) in x for x in lines), '\n'.join(lines))
        twin('cut sites: nothing printed', not any(S.name(C) in x and '+0x4 r3' in x for x in lines))
        # ---- cut sites, grouped and bounded: 12 callers each pass the result to R past the depth: one line per function, `per` functions, then `shown`
        many = {'depth': [{'site': '0x%08X' % (0x82410000 + 0x100 * i + 4), 'func': 'sub_%08X' % (0x82410000 + 0x100 * i), 'off': '+0x4', 'reg': 'r3',
                           'detail': '+0 -> sub_82400020 (depth 0 reached)'} for i in range(12) for _ in (0,)]}
        many['depth'] += [{'site': '0x%08X' % (0x82410000 + 8 + 4 * k), 'func': 'sub_82410000', 'off': '+0x%X' % (8 + 4 * k), 'reg': 'r4',
                           'detail': '+0 -> sub_82400020 (depth 0 reached)'} for k in range(9)]
        lines = []
        hold.print_cuts(many, lines.append, 5)
        body = [x for x in lines if x.startswith('    sub_')]
        check('cut sites grouped: 5 function lines of 12, the first lists 6 sites and +4 more, a shown-5-of-12 line',
              len(body) == 5 and '(+4 more)' in body[0] and any('shown 5 of 12 functions, 14 of 21 sites' in x for x in lines), '\n'.join(lines))
        twin('cut sites grouped: one line per site (21 lines)', len(body) == 21)
        lines = []
        hold.print_cuts(many, lines.append, 0)
        check('cut sites grouped: --cuts 0 prints every function', len([x for x in lines if x.startswith('    sub_')]) == 12 and not any('shown' in x for x in lines), '\n'.join(lines))
        # ---- an indexed cut says the offset from the origin it starts at: the result +100, plus r5, plus 28 = `+128 + a register index`
        C2 = 0x82400140
        S.add(C2, ['bl 0x%08x' % X, 'addi r10,r3,100', 'add r11,r10,r5', 'lwz r4,28(r11)', 'blr'])
        S.edge(C2, C2, X)
        rx = qconsumers.result_of(*qconsumers.run_ret(S, X, None, 1), None, 'ret')
        ix = [c for c in rx['coverage']['cut_at'].get('indexed address', []) if c['func'] == S.name(C2)]
        check('indexed cut: the detail names the offset from the origin (+128) in words', len(ix) == 1 and ix[0]['detail'].startswith('load at +128 + a register index'), str(ix))
        twin('indexed cut: the detail is the raw expression', bool(ix) and "('add'" in ix[0]['detail'])
        # ---- tail: T tail-calls X, U calls T and reads +24 off what T returns
        T, U = 0x82400200, 0x82400220
        S.add(T, ['b 0x%08x' % X])
        S.edge(T, T, X, 'tail')
        S.add(U, ['bl 0x%08x' % T, 'lwz r6,24(r3)', 'blr'])
        S.edge(U, U, T)
        r = qconsumers.result_of(*qconsumers.run_ret(S, X, None, 1), None, 'ret')
        h24 = reads(r, 24)
        check('tail: the tail caller\'s caller reads +24 (the result goes on)', len(h24) == 1 and h24[0]['func_addr'] == U and 'tail-calls' in h24[0]['paths'][0], str(r['offsets']))
        twin('tail: nobody reads +24', not h24)
        check('tail: no "tail call" cut any more', not any('tail call' in k for k in r['coverage']['cut']), str(r['coverage']['cut']))
        # ---- holders: H stores the pointer into the global word G; Q reads G and reads +40 off it
        H, Q = 0x82400400, 0x82400420
        S.add(H, ['bl 0x%08x' % X, LIS, 'stw r3,248(r11)', 'blr'])
        S.edge(H, H, X)
        S.add(Q, [LIS, 'lwz r3,248(r11)', 'lwz r6,40(r3)', 'blr'])
        ff = lambda target, limit, rw: ([Q], 1) if target == G else ([], 0)  # noqa: E731
        r_h = qconsumers.result_of(*qconsumers.run_ret(S, X, None, 1, holders=1, field_funcs_fn=ff), None, 'ret')
        r_0 = qconsumers.result_of(*qconsumers.run_ret(S, X, None, 1, holders=0, field_funcs_fn=ff), None, 'ret')
        h40 = reads(r_h, 40)
        check('holders: the reader of the global word loads the pointer back and reads +40, marked held',
              len(h40) == 1 and h40[0]['func_addr'] == Q and 'held' in h40[0]['paths'][0], str(r_h['offsets']) + str(r_h['coverage']['cut_at']))
        twin('holders: without --holders the stored pointer is not followed', bool(reads(r_0, 40)))
        st = r_0['coverage']['cut_at'].get('stored into memory', [])
        check('holders off: the store is a listed cut with the address it went to', len(st) == 1 and st[0]['func'] == S.name(H) and '[0x839400F8]' in st[0]['detail']
              and '--holders' in st[0]['detail'], str(st))
        # ---- holders through [[G]+K]: P2 stores into the object the global G points to (+8); Q2 reads it back and reads +44
        H2, Q2 = 0x82400500, 0x82400520
        S.add(H2, ['bl 0x%08x' % X, LIS, 'lwz r11,248(r11)', 'stw r3,8(r11)', 'blr'])
        S.edge(H2, H2, X)
        S.add(Q2, [LIS, 'lwz r11,248(r11)', 'lwz r3,8(r11)', 'lwz r6,44(r3)', 'blr'])
        ff2 = lambda target, limit, rw: ([Q2], 1) if target == (G, 8) else ([], 0)  # noqa: E731
        r_g = qconsumers.result_of(*qconsumers.run_ret(S, X, None, 1, holders=1, field_funcs_fn=ff2), None, 'ret')
        h44 = reads(r_g, 44)
        check('holders [[G]+8]: the reader of the object field loads it back and reads +44', len(h44) == 1 and h44[0]['func_addr'] == Q2 and 'held' in h44[0]['paths'][0], str(r_g['coverage']['cut_at']))
        twin('holders [[G]+8]: nobody reads +44 without --holders', bool(reads(qconsumers.result_of(*qconsumers.run_ret(S, X, None, 1, field_funcs_fn=ff2), None, 'ret'), 44)))
        # ---- holders, a field of another object (review S111 QMISS5): H3 stores the pointer at +12 of the object in r31; Q3 reads +12 of ANY object and
        # reads +52 off it. Every class with a +12 reads there: following it would report Q3's +52 as a consumer. It stays a cut, with its place.
        H3, Q3 = 0x82400600, 0x82400620
        S.add(H3, ['bl 0x%08x' % X, 'stw r3,12(r31)', 'blr'])
        S.edge(H3, H3, X)
        S.add(Q3, ['lwz r3,12(r30)', 'lwz r6,52(r3)', 'blr'])
        ff3 = lambda target, limit, rw: ([Q3], 1) if target == 12 else ([], 0)  # noqa: E731
        r_f = qconsumers.result_of(*qconsumers.run_ret(S, X, None, 1, holders=1, field_funcs_fn=ff3), None, 'ret')
        cf = [k for k in r_f['coverage']['cut_at'] if k.startswith('stored into memory (a field of another object')]
        check('holders, a field of another object: not followed, a listed cut (+12 of another object)', not reads(r_f, 52) and len(cf) == 1
              and '+12 of another object' in r_f['coverage']['cut_at'][cf[0]][0]['detail'], str(r_f['offsets']) + str(r_f['coverage']['cut_at']))
        twin('holders, a field of another object: Q3 reported as a consumer of +52', bool(reads(r_f, 52)))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main():
    planted()
    nf, nt = len(qs.FAILS), len(qs.TWINS_MISSED)
    print(f'qconsumers_hold_selftest: {nf} failed, {nt} twins not caught')
    return 1 if nf else 2 if nt else 0


if __name__ == '__main__':
    sys.exit(main())
