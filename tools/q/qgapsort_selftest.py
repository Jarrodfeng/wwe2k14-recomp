r"""Self-test of `q gapsort` (qgapsort.py, S111 GAPSORT): `py -I tools\q\qgapsort_selftest.py [--no-real]`   (0 game runs)

(1) planted unit facts, one per bucket and per rule, each with its TWIN: the same unit with the one fact that decides it changed, which must
    land in the other bucket (an appender-only unit that is classified E, or a D3D-calling unit classified A, must FAIL here);
(2) the file readers on planted files (record-layer list, feed tsv, group files, rcmd JSON tables);
(3) the real run: every gap unit of `q rjoin --gaps` in exactly one bucket, the counts add up, no unit with a direct D3D call is A, an appender
    unit without one is never E, the known appender / handler unit 14222 is A.
"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qgapsort  # noqa: E402

FAILS = []
TWINS = []


def check(ok, what):
    print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        FAILS.append(what)


def base(**kw):
    f = {'unit': 1, 'nfunc': 1, 'bytes': 400, 'calls': 0, 'distinct': 0, 'kinds': {}, 'tag': '', 'lib': None, 'xdk_libs': [],
         'self_ops': {}, 'c_ops': {}, 'rec_self': [], 'c_rec': [], 'uncovered_ops': [], 'feed': [], 'texbuild': False}
    f.update(kw)
    return f


def expect(name, f, bucket, rule=None):
    b, r, ev = qgapsort.classify(f)
    check(b == bucket and (rule is None or r.startswith(rule)) and bool(ev), '%s -> %s %s (%s)' % (name, b, r, ev[:60]))


def twin(name, f, wrong):
    """the planted twin: classifying `f` as `wrong` must NOT happen (a sorter that did is the bug this test exists to catch)"""
    b = qgapsort.classify(f)[0]
    ok = b != wrong
    check(ok, 'twin %s: not %s (got %s)' % (name, wrong, b))
    if not ok:
        TWINS.append(name)


def main():
    real = '--no-real' not in sys.argv
    # --- planted units, one per rule
    appender = base(self_ops={0x82C28798: [3]}, rec_self=[0x82C28798])
    expect('appender-only', appender, 'A', 'A1')
    twin('appender-only is not E', appender, 'E')
    twin('appender-only is not D', appender, 'D')
    expect('appender that also calls D3D', dict(appender, calls=2, kinds={'?': 2}, distinct=2), 'U', 'U1')
    twin('appender + D3D call is not A', dict(appender, calls=2, kinds={'?': 2}), 'A')
    expect('record-layer member', base(rec_self=[0x82BB75A0]), 'A', 'A2')
    expect('calls an appender', base(c_ops={0x82C28798: [3, 9]}), 'A', 'A3')
    expect('calls the record layer', base(c_rec=[0x82C230A8]), 'A', 'A4')
    twin('record caller with a D3D call is not A', base(c_rec=[0x82C230A8], calls=1, kinds={'?': 1}, distinct=1), 'A')
    expect('opcode without a replay row', base(c_ops={0x82C28798: [77]}, uncovered_ops=[77]), 'U', 'U2')
    twin('uncovered opcode is not A', base(c_ops={0x82C28798: [77]}, uncovered_ops=[77]), 'A')
    expect('third-party library', base(lib=('Havok', 'strings')), 'B', 'B1')
    expect('XDK library', base(nfunc=2, xdk_libs=['xg', 'xapi']), 'B', 'B2')
    twin('half-labelled unit is not B', base(nfunc=2, xdk_libs=['xg', 'unknown']), 'B')
    expect('feed writer', base(feed=['src/x.h:10 dev+48 (sub_82111111)']), 'C', 'C1')
    twin('no feed row is not C', base(), 'C')
    expect('no edge to the layer', base(), 'D', 'D1')
    expect('tiny state function', base(bytes=64, calls=1, kinds={'state': 1}, distinct=1), 'D', 'D2')
    twin('tiny function with a draw target is not D', base(bytes=64, calls=1, kinds={'draw': 1}, distinct=1), 'D')
    expect('draw call', base(bytes=900, calls=3, kinds={'draw': 2, '?': 1}, distinct=3), 'E', 'E1')
    expect('unnamed D3D call', base(bytes=5000, nfunc=20, calls=1, kinds={'?': 1}, distinct=1), 'E', 'E2')
    twin('a unit with a D3D call is not D', base(bytes=900, calls=3, kinds={'?': 3}, distinct=3), 'D')
    ul = qgapsort.unit_line({'unit': 735, 'bucket': 'D', 'rule': 'D1', 'evidence': 'e', 'reading': 'r', 'top': 0x822DA9C0, 'funcs': [0x822DA9C0]})
    check('sub_822DA9C0' in ul and '735' in ul, 'unit line carries the unit number and its function address')
    expect('reading says draw, no edge', base(tag='render:draw'), 'U', 'U3')
    expect('texbuild without feed', base(texbuild=True, bytes=900), 'U', 'U4')
    expect('texbuild, tiny getter', base(texbuild=True, bytes=40), 'D', 'D1')
    twin('feed beats the texbuild doubt', base(texbuild=True, bytes=900, feed=['f:1 x']), 'U')
    # --- S111 E2SHARED: layer-window targets that are not D3D work (the zero-fill thunk sub_82CEBA60) are not D3D calls
    zf = {0x82CEBA60: 'thunk out of the layer to sub_82C79530'}
    c, d, k, gone = qgapsort.strip_targets(14, 1, {'?': 1}, {0x82CEBA60: 14}, zf, lambda t: '?')
    check((c, d, k, [t for t, _r in gone]) == (0, 0, {}, [0x82CEBA60]), 'strip: a unit whose only layer target is the zero-fill thunk has no D3D call left')
    rec_caller = base(bytes=17920, nfunc=44, c_rec=[0x82C230A8], calls=c, distinct=d, kinds=k, dropped=gone)
    expect('record caller whose only layer target was the zero-fill thunk', rec_caller, 'A', 'A4')
    check('sub_82CEBA60' in qgapsort.classify(rec_caller)[2], 'the evidence names the target that was not counted')
    twin('the same unit with the thunk counted is not A', base(bytes=17920, nfunc=44, c_rec=[0x82C230A8], calls=14, distinct=1, kinds={'?': 1}), 'A')
    c, d, k, gone = qgapsort.strip_targets(2, 2, {'?': 2}, {0x82CEBA60: 1, 0x82CA87B8: 1}, zf, lambda t: '?')
    check((c, d, k) == (1, 1, {'?': 1}), 'strip: a real layer target beside the thunk stays counted')
    twin('a record caller with a real layer target beside the thunk is not A', base(c_ops={0x82BB1CF8: [28]}, calls=c, distinct=d, kinds=k, dropped=gone), 'A')
    # --- the readers
    tmp = tempfile.mkdtemp(prefix='gapsort_selftest_')
    gf = os.path.join(tmp, 'gates.txt')
    with open(gf, 'w', encoding='utf-8') as fh:
        fh.write('# comment 82BB0000\nlib:d3d,xg\n82BB75A0 82BB75E8\n82C24678\n')
    check(qgapsort.record_layer('@' + gf, tmp) == {0x82BB75A0, 0x82BB75E8, 0x82C24678}, 'record layer: addresses of the non-comment, non-lib lines')
    try:
        qgapsort.record_layer(gf, tmp)
        check(False, 'a gate argument that is not @FILE is refused')
    except qgapsort.GapsortError:
        check(True, 'a gate argument that is not @FILE is refused')
    tsv = os.path.join(tmp, 'feed.tsv')
    with open(tsv, 'w', encoding='utf-8', newline='') as fh:
        fh.write('file\tline\ttop_writers\taddr\nsrc/a.h\t7\tsub_82200000 sub_82200010\tdev+8\n')
    fw = qgapsort.feed_writers(tsv)
    check(set(fw) == {0x82200000, 0x82200010} and 'src/a.h:7' in fw[0x82200000], 'feed tsv: the top_writers functions with the reading site')
    check(qgapsort.feed_writers(os.path.join(tmp, 'nope.tsv')) == {}, 'a missing feed tsv gives no writers')
    gd = os.path.join(tmp, 'groups')
    os.makedirs(gd)
    with open(os.path.join(gd, 'draw_record.txt'), 'w', encoding='utf-8') as fh:
        fh.write('SYSTEM: render100 / draw_record\n\n## unit 14238, 0x82BB75A0..0x82BB75A0, 1 funcs  the gate\n')
    check(qgapsort.groups_of(gd) == {14238: 'render100_draw_record'}, 'group files: the unit lines name the page')
    res = {'ops': [{'op': 3, 'appenders': [{'func': 'sub_82C28798'}], 'handler': 'sub_82BB4130', 'gap': ''},
                   {'op': 9, 'appenders': [], 'handler': None, 'gap': 'GAP'}]}
    app, hand, bad = qgapsort.rcmd_tables(res)
    check(app == {0x82C28798: [3]} and hand == {0x82BB4130: [3]} and bad == {9}, 'rcmd JSON: appenders, handlers, uncovered opcodes')
    import sqlite3
    db = sqlite3.connect(':memory:')
    db.executescript('create table funcs(addr integer primary key, size integer); create table edges(src integer, dst integer, kind text);'
                     'create table xdk_fn(func integer primary key, lib text, conf text);')
    lo, hi = 0x82CA0000, 0x82D00000
    db.executemany('insert into funcs values (?,?)', [(0x82CEBA60, 12), (0x82CA87B8, 4), (0x82CFCDD0, 2848), (0x82CF0000, 2848), (0x82CAB6C8, 208),
                                                       (0x82CE0000, 64)])
    db.executemany('insert into edges values (?,?,?)', [(0x82CEBA60, 0x82C79530, 'tail'), (0x82CA87B8, 0x82CA76F8, 'tail'), (0x82CAB6C8, 0x82C79000, 'call'),
                                                        (0x82CE0000, 0x82C79530, 'tail'), (0x82300000, 0x82CEBA60, 'call'), (0x82300000, 0x82CEBA60, 'call'),
                                                        (0x82300000, 0x82CAB6C8, 'call')])
    db.executemany('insert into xdk_fn values (?,?,?)', [(0x82CFCDD0, 'xg', 'high'), (0x82CF0000, 'xg', 'low'), (0x82CAB6C8, 'd3d', 'low')])
    nl = qgapsort.non_layer_targets(db, db, [0x82CEBA60, 0x82CA87B8, 0x82CFCDD0, 0x82CF0000, 0x82CAB6C8, 0x82CE0000], lo, hi)
    check(set(nl) == {0x82CEBA60, 0x82CFCDD0}, 'not D3D work: the 12-byte thunk out of the layer and the xg (high) function; kept: the thunk INTO the '
          'layer, the xg (low) one, the 64-byte function, the d3d function (got %s)' % ','.join(qgapsort.hx(t) for t in sorted(nl)))
    le = qgapsort.layer_edges(db, lo, hi)
    check({s: dict(c) for s, c in le.items()} == {0x82300000: {0x82CEBA60: 2, 0x82CAB6C8: 1}}, 'layer edges: the sites into the window from outside it, by target')
    if real:
        real_run()
    print('qgapsort_selftest: %d failed, %d twins not caught' % (len(FAILS), len(TWINS)))
    return 1 if FAILS else 0


def real_run():
    import qnames
    import qgapsort as g

    class A:
        callers_of = None
        feed_tsv = None
        groups = None
    res = g.build(A(), qnames.ro(qnames.INDEX_DB))
    rows = res['rows']
    units = [r['unit'] for r in rows]
    check(len(rows) == res['rjoin_gaps'] and len(set(units)) == len(units), 'real: %d gap units, each once (q rjoin says %d)' % (len(rows), res['rjoin_gaps']))
    check(all(r['bucket'] in g.BUCKETS and r['rule'] and r['evidence'] for r in rows), 'real: every unit has one bucket, a rule and evidence')
    c, _by = g.counts_of(rows)
    check(sum(c.values()) == len(rows), 'real: bucket counts add up to the gap list (%s)' % ' '.join('%s %d' % (b, c.get(b, 0)) for b in g.BUCKETS))
    check(not [r for r in rows if r['bucket'] == 'A' and r['calls']], 'real: no unit with a direct D3D call is in A')
    check(not [r for r in rows if r['bucket'] == 'E' and r['rule'] and 'appender' in r['evidence']], 'real: no appender unit is in E')
    check(not [r for r in rows if r['bucket'] == 'E' and not r['calls']], 'real: every E unit has a direct D3D call')
    k = [r for r in rows if r['unit'] == 14222]
    check(bool(k) and k[0]['bucket'] == 'A' and k[0]['rule'].startswith('A1'), 'real: unit 14222 (an appender) is A1')
    check(len(c) > 2 and c.get('E', 0) > 0 and c.get('A', 0) > 0, 'real: the sorter does not put everything in one bucket')
    byu = {r['unit']: r for r in rows}
    check(1357 not in byu or byu[1357]['bucket'] == 'A', 'real: unit 1357 (14 layer-window calls, all to the zero-fill thunk sub_82CEBA60) is A')
    check(9382 not in byu or byu[9382]['bucket'] in ('E', 'S'), 'real: unit 9382 (a real layer target sub_82CA87B8 beside its op-28 record) is not dropped to D: it stays E, or S once a note settled it (GAPCLOSE: E2SHARED settled it COVERED)')
    check(not [r for r in rows if r['dropped'] and r['calls'] >= r['calls_rjoin']], 'real: a unit with a target not counted has fewer D3D calls than rjoin says')


if __name__ == '__main__':
    sys.exit(main())
