r"""Self-test of `q gamediff` (S111 GAMEDIFF): `py -I tools/q/qgamediff_selftest.py`   (0 game runs, no stores read).
Planted pairs through the production classify(): the verdict of each planted expression pair is made by qexprdiff.judge (the real compare), the rows
are shaped like exprdiff's / codediff's / gapsort's own rows. Planted: a same constant, a different constant, a different formula, a different
branch, an uncomparable pair (only an unsettled lane; a pair no tool reads), a codediff field that differs, and three gap units (E draw path = MISSING,
A replay and S settled = not MISSING). Also the ranking (visibility first), the per-page summary, the lead lines, the cache key."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qexprdiff as X   # noqa: E402
import qgamediff as G   # noqa: E402

FAILS = []


def check(name, cond, detail=''):
    if not cond:
        FAILS.append(name)
        print('FAIL %s %s' % (name, detail))
    else:
        print('ok   %s' % name)


def erow(game_text, ours_text, name, at, game_at, effect='fx'):
    g = X.parse_game(game_text)
    o = X.parse_cpp(X._clean(ours_text))
    v, why = X.judge(g, o)
    return {'verdict': v, 'why': why, 'name': name, 'lane': 'x', 'game': X.canon(g), 'ours': X.canon(o), 'ours_at': [at], 'game_at': game_at,
            'effect': effect, 'resolver': 'char'}


def crow(fn, game, field, verdict, gv, ov):
    return {'fn': fn, 'game': game, 'field': field, 'verdict': verdict, 'why': 'planted', 'game_vals': [{'value': gv, 'at': 'x'}] if gv is not None else [],
            'ours': [{'value': ov, 'at': 'src/a.cpp:9', 'cond': None, 'kind': 'set'}]}


def gap(unit, bucket, rule, top, page='(no page)', calls=2):
    return {'unit': unit, 'bucket': bucket, 'rule': rule, 'evidence': '%d D3D call(s)' % calls, 'page': page, 'calls': calls, 'funcs': [top], 'top': top,
            'reading': 'planted: draws a thing'}


FILES = {'src/a.cpp': [(10, 30, 'ns::Apply', 1, 'Ring'), (40, 60, 'ns::Menu', 8, 'Menus')]}


def ctx_of(**kw):
    def fn_at(file, line):
        for s, e, n, _r, _f in FILES.get(file, ()):
            if s <= line <= e:
                return n
        return None

    def rank_of(name, file):
        for rows in FILES.values():
            for s, e, n, r, f in rows:
                if n.split('::')[-1] == name.split('::')[-1]:
                    return r, f
        return 10, ''
    c = {'pairs': [], 'code': [], 'expr': [], 'gaps': [], 'fn_of': lambda a: a & ~0xFF, 'fn_at': fn_at, 'rank_of': rank_of,
         'page_of': lambda a: 'page_ring' if a < 0x82100000 else 'page_menu'}
    c.update(kw)
    return c


def stale_twins():
    """GDREAD: a query on a cache whose key moved answers from it with the stale line and never calls the build (load-independent: the build is counted, not timed)"""
    import io
    import json
    import contextlib
    import tempfile
    tmp = tempfile.mkdtemp()
    cp = os.path.join(tmp, 'gamediff.s1.json')
    row = {'verdict': 'DIFFERS', 'page': 'p', 'ours': 'ns::SkinThing', 'file': 'f', 'game': 1, 'what': 'w', 'rank': 1, 'n_lead': 0, 'game_val': 'g', 'ours_val': 'o'}
    with open(cp, 'w') as f:
        json.dump({'key': 'old|code=A', 'rows': [row], 'info': {'seconds': 99, 'problems': [], 'inputs': {}}}, f)
    built = []

    def boom(*_a):
        built.append(1)
        raise RuntimeError('built')
    saved = (G.cache_path, G.input_stamp, G.store_paths, G.gather, G.write_outputs, G.qshaderdiff.refresh)
    G.cache_path, G.input_stamp, G.store_paths = (lambda: cp), (lambda _p: 'new|code=B'), (lambda: [])
    G.gather, G.write_outputs, G.qshaderdiff.refresh = boom, (lambda rows: ('t', 'l')), boom
    try:
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            G.main(['--where', '(?i)skin'], con=object())
        out = buf.getvalue()
        check('stale cache: a --where query prints the stale line and finds its row', 'stale against the code; q gamediff --rebuild refreshes it' in out and '1 rows' in out, out)
        check('stale cache: the query never ran the build (build called = fail)', not built, str(built))
        try:
            G.compute(object(), rebuild=True)       # the twin: the old always-rebuild path
        except RuntimeError:
            pass
        check('twin: the always-rebuild path trips the same build-called check', bool(built), str(built))
        del built[:]
        os.remove(cp)
        try:
            G.compute(object(), read_only=True)
            check('read-only with no cache is an error', False)
        except G.GamediffError:
            check('read-only with no cache is an error, no build', not built)
    finally:
        G.cache_path, G.input_stamp, G.store_paths, G.gather, G.write_outputs, G.qshaderdiff.refresh = saved


def closure_twins():
    """DIFFKEY: the cache key covers the import closure of qgamediff, not every q module (planted folder + the real one)"""
    import tempfile
    import qcodeclosure as C
    real = G.code_files()
    check('closure: qanswer / qbrief (not imported by gamediff) are outside the real closure, qcodediff / qgapsort inside',
          'qanswer.py' not in real and 'qbrief.py' not in real and 'qcodediff.py' in real and 'qgapsort.py' in real, str(len(real)))
    with tempfile.TemporaryDirectory() as d:
        def put(n, t):
            with open(os.path.join(d, n), 'w') as f:
                f.write(t)
        put('qroot.py', 'import qa\n\ndef f():\n    import qdeep\n    from qdeep import x\n    return open("r.toml")\n')
        put('qa.py', 'X = 1\n')
        put('qdeep.py', 'x = 1\n')
        put('r.toml', 'a = 1\n')
        put('qother.py', 'import qroot\n')           # imports the root, but the root does not import it
        put('qunrel.py', 'Y = 1\n')
        base = C.stamp('qroot.py', qdir=d)
        check('closure twin: root + a top import + a function-local import + a named toml, not the unrelated modules',
              C.closure('qroot.py', qdir=d) == ['qa.py', 'qdeep.py', 'qroot.py', 'r.toml'], str(C.closure('qroot.py', qdir=d)))
        put('qunrel.py', 'Y = 2\n')
        put('qother.py', 'import qroot\nZ = 1\n')
        check('closure twin: an edit outside the closure keeps the key', C.stamp('qroot.py', qdir=d) == base)
        for n, t in (('qdeep.py', 'x = 2\n'), ('qa.py', 'X = 2\n'), ('r.toml', 'a = 2\n'), ('qroot.py', 'import qa\n\ndef f():\n    import qdeep\n    from qdeep import x\n    return open("r.toml")  \n')):
            before = C.stamp('qroot.py', qdir=d)
            put(n, t)
            check('closure twin: an edit inside the closure (%s) moves the key' % n, C.stamp('qroot.py', qdir=d) != before)
    k0 = G.input_stamp([])
    check('src / store twin: a store path that changes its stat moves the input key',
          G.input_stamp([os.path.abspath(__file__)]) != k0)


def trow(role, field, verdict, g, o, quant=()):
    return {'role': role, 'field': field, 'verdict': verdict, 'detail': 'planted' if verdict == 'DIFF' else '', 'pair': 'C', 'game_values': [g], 'ours_values': [o],
            'game_fns': ['sub_82500010'], 'ours_file': 'src/a.cpp', 'ours_fn': 'ns::Make_' + role, 'ours_at': ['src/a.cpp:12'], 'quant': list(quant)}


def format_twins():
    """FMTDIFF: targetfmt's verdicts as FORMAT rows (class DIFFERS / SAME), the missing tool, the LIQUID4BIT re-find on the real code"""
    tr = [trow('sweat_map', 'precision', 'DIFF', 'k_4_4_4_4 (unorm4 x4)', 'RGBA8 (unorm8 x4)'), trow('sweat_map', 'target_format', 'OK', 'k_8_8_8_8 (unorm8 x4)', 'RGBA8 (unorm8 x4)'),
          trow('scene_colour', 'precision', 'OK', 'k_8_8_8_8 (unorm8 x4)', 'RGBA8 (unorm8 x4)'), trow('scene_colour', 'blend_space', 'OK', 'as written', 'as written'),
          trow('crowd_atlas', 'target_format', 'UNSETTLED', '?', '?')]
    rows = [r for r in G.classify(ctx_of(**{'format': tr})) if r['what'] == 'FORMAT']
    by = {r['gname']: r for r in rows}
    check('FORMAT: a role whose formats differ = DIFFERS, both sides in the lead',
          by['role sweat_map']['verdict'] == 'DIFFERS' and 'k_4_4_4_4' in by['role sweat_map']['game_val'] and 'RGBA8' in by['role sweat_map']['ours_val']
          and by['role sweat_map']['game'] == 'sub_82500010' and by['role sweat_map']['file'] == 'src/a.cpp', str(by.get('role sweat_map')))
    check('FORMAT: a role whose formats are equal = SAME', by['role scene_colour']['verdict'] == 'SAME', str(by.get('role scene_colour')))
    check('FORMAT: an unsettled role = CANNOT-COMPARE', by['role crowd_atlas']['verdict'] == 'CANNOT-COMPARE')
    ls = [x for x in G.lead_lines(G.classify(ctx_of(**{'format': tr}))) if 'FORMAT' in x]
    check('FORMAT: one STATUS lead per differing field, the sweat map first',
          len(ls) == 1 and ls[0].startswith('Lead (not probed): ns::Make_sweat_map vs sub_82500010 ') and 'FORMAT precision sweat_map differs' in ls[0], str(ls))
    q = [trow('sweat_map', 'precision', 'DIFF', 'k_4_4_4_4 (unorm4 x4)', 'RGBA8 + 15-step quantise (unorm8 x4)', [{'steps': 15, 'variant': 'v', 'at': 'src/a.cpp:30'}])]
    check('FORMAT: the quantise step is in the lead', 'quantise 15 steps' in G.lead_lines(G.classify(ctx_of(**{'format': q})))[0])
    check('FORMAT rank: sweat map (rank 1) before a rank-3 map', G.classify(ctx_of(**{'format': tr + [trow('rim_map', 'precision', 'DIFF', 'a', 'b')]}))[0]['ours'].endswith('sweat_map'))
    saved = G.qtargetdiff.T
    G.qtargetdiff.T = None
    try:
        r0, p0 = G.qtargetdiff.collect(None)
    finally:
        G.qtargetdiff.T = saved
    check('FORMAT: targetfmt missing = 0 rows and one problem line (gamediff runs)', r0 == [] and len(p0) == 1 and 'not importable' in p0[0], str((r0, p0)))
    real_refind()


def real_refind():
    """the LIQUID4BIT re-find through the real targetfmt: the sweat map's FORMAT row is DIFFERS before a59900d3d, SAME at the tip (needs the q index, else SKIP)"""
    try:
        import q as qq
        if not os.path.exists(qq.DB):
            print('SKIP real re-find: no q index')
            return
        con = qq.connect(qq.DB)
        sites = G.qtargetdiff.T.default_sites(con)
    except Exception as e:      # noqa: BLE001
        print('SKIP real re-find: %s' % e)
        return
    import qostate
    for ref, want in (('a59900d3d^1', 'DIFFERS'), ('HEAD', 'SAME')):
        rows, probs = G.qtargetdiff.collect(con, ref=ref, read=qostate.default_reader(ref), sites=sites)
        got = [r for r in G.classify(ctx_of(**{'format': rows})) if r['gname'] == 'role sweat_map']
        check('FORMAT re-find at %s: the sweat map role is %s' % (ref, want), len(got) == 1 and got[0]['verdict'] == want,
              str([(r['verdict'], r['game_val'], r['ours_val']) for r in got] + probs))


def main():
    # one planted pair of ours x game per case; the game function = the setter address rounded down to 0x100
    expr = [
        erow('2', '2.f', 'SameC', 'src/a.cpp:12', '0x82000010'),                        # same constant
        erow('2', '3.f', 'DiffC', 'src/a.cpp:13', '0x82000110'),                        # different constant
        erow('([in_r3+16] * 2)', 's * 3', 'DiffF', 'src/a.cpp:14', '0x82000210'),       # different formula (a coefficient)
        erow('[in_r3+16]', '0.f', 'Lit', 'src/a.cpp:15', '0x82000310'),              # ours a literal where the game feeds a leaf
        {'verdict': 'UNSETTLED', 'why': 'ours reads c.x', 'name': 'U', 'lane': 'x', 'game': 'g', 'ours': 'o', 'ours_at': ['src/a.cpp:45'],
         'game_at': '0x82200010', 'effect': 'fx', 'resolver': 'char'},                 # uncomparable: only an unsettled lane (the menu function)
    ]
    # the planted twins must come out of the real judge as expected, else the plant is wrong
    check('plant judge: same constant OK', expr[0]['verdict'] == 'OK', expr[0]['verdict'])
    check('plant judge: different constant DIFF', expr[1]['verdict'] == 'DIFF', expr[1]['verdict'])
    check('plant judge: different formula DIFF', expr[2]['verdict'] == 'DIFF', expr[2]['verdict'])
    code = [crow('ns::Menu', 'sub_82200100', 'z_func', 'DIFF', 'LEQUAL', 'GEQUAL'), crow('ns::Menu', 'sub_82200100', 'cull', 'OK', 0, 0)]
    pairs = [{'ours': 'ns::Apply()', 'file': 'src/a.cpp', 'game': 0x82300044, 'rel': 'MIRRORS', 'src': 'comment'},      # a pair no tool reads
             {'ours': 'ns::Apply()', 'file': 'src/a.cpp', 'game': 0x82300055, 'rel': 'MIRRORS', 'src': 'follows[L]'}]
    gaps = [gap(1, 'E', 'E1 draw-path call', 0x82400000, 'targets_post', 5), gap(2, 'A', 'A1 appender / handler', 0x82400110),
            gap(3, 'S', 'S1 settled by a note', 0x82400210), gap(4, 'U', 'U1 appender that also calls D3D', 0x82400310),
            gap(5, 'D', 'D1 no edge to the render layer', 0x82400410), gap(6, 'U', 'U4 texbuild, read by ours unproven', 0x82400510)]
    dev = gap(7, 'E', 'E1 draw-path call', 0x82400610, 'd3d_device_0')
    dev['ours_sites'], dev['ours_kinds'] = 2, {'reads': 2}                  # a device unit whose state our reader reads (a `reads` site of q ours for)
    fol = gap(8, 'E', 'E1 draw-path call', 0x82400710)
    fol['ours_sites'], fol['ours_follows'] = 0, 1                           # only a stored follows: answer [L]
    gaps += [dev, fol]
    rows = G.classify(ctx_of(pairs=pairs, code=code, expr=expr, gaps=gaps))
    by = {(r['ours'], r['game']): r for r in rows if r['verdict'] != 'MISSING'}
    miss = [r for r in rows if r['verdict'] == 'MISSING']
    apply_rows = [r for r in rows if r['ours'] == 'ns::Apply' and r['verdict'] != 'MISSING']
    byg = {r['game']: r for r in apply_rows}
    check('same constant = SAME', byg['sub_82000000']['verdict'] == 'SAME', str(byg.get('sub_82000000')))
    check('different constant = DIFFERS, what constant, both values', byg['sub_82000100']['verdict'] == 'DIFFERS' and byg['sub_82000100']['what'] == 'constant'
          and byg['sub_82000100']['game_val'] == '2' and '3' in byg['sub_82000100']['ours_val'], str(byg['sub_82000100']))
    check('different formula = DIFFERS, what formula', byg['sub_82000200']['verdict'] == 'DIFFERS' and byg['sub_82000200']['what'] == 'formula', str(byg['sub_82000200']))
    check('a literal where the game feeds a leaf = DIFFERS constant', byg['sub_82000300']['verdict'] == 'DIFFERS' and byg['sub_82000300']['what'] == 'constant')
    check('uncomparable: only an unsettled lane = CANNOT-COMPARE with the why', by[('ns::Menu', 'sub_82200000')]['verdict'] == 'CANNOT-COMPARE'
          and 'unsettled' in by[('ns::Menu', 'sub_82200000')]['detail'])
    check('uncomparable: a pair no tool reads = CANNOT-COMPARE (no comparator)', byg['sub_82300000']['verdict'] == 'CANNOT-COMPARE'
          and 'no comparator' in byg['sub_82300000']['detail'])
    cm = by[('ns::Menu', 'sub_82200100')]
    check('a codediff field that differs = DIFFERS, what field, values', cm['verdict'] == 'DIFFERS' and cm['what'] == 'field' and cm['game_val'] == 'LEQUAL'
          and cm['ours_val'] == 'GEQUAL' and cm['n_same'] == 1, str(cm))
    check('MISSING: E and U1 units with 0 sites only (A replay, S settled, D bookkeeping, U4 texbuild, a device unit our reader reads are not; a follows-only unit is)',
          sorted(r['unit'] for r in miss) == [1, 4, 8], str([r['unit'] for r in miss]))
    check('MISSING follows-only row says so', 'follows' in [r for r in miss if r['unit'] == 8][0]['ours_val'])
    e = [r for r in miss if r['unit'] == 1][0]
    check('MISSING row carries the reading, the calls and the page', 'draws a thing' in e['game_val'] and e['n_diff'] == 5 and e['page'] == 'targets_post'
          and 'no site of ours' in e['ours_val'], str(e))
    check('MISSING twin: the same E unit whose function a MIRRORS pair names is not MISSING', not [r for r in G.classify(ctx_of(
        pairs=[{'ours': 'ns::Apply', 'file': 'src/a.cpp', 'game': 0x82400000, 'rel': 'MIRRORS', 'src': 'comment'}], gaps=gaps[:1])) if r['verdict'] == 'MISSING'])
    check('MISSING twin: a follows[L] pair (a model lead) does not hide it', [r for r in G.classify(ctx_of(
        pairs=[{'ours': 'ns::Apply', 'file': 'src/a.cpp', 'game': 0x82400000, 'rel': 'follows', 'src': 'follows[L]'}], gaps=gaps[:1])) if r['verdict'] == 'MISSING'])
    order = [r['verdict'] for r in rows]
    check('rank: DIFFERS / MISSING before CANNOT-COMPARE before SAME', order == sorted(order, key=lambda v: {'DIFFERS': 0, 'MISSING': 0, 'CANNOT-COMPARE': 1, 'SAME': 2}[v]), str(order))
    lead_rows = [r for r in rows if r['verdict'] in ('DIFFERS', 'MISSING')]
    check('rank: the ring function (rank 1) before the menu function (rank 8) and before a rank-10 MISSING on a menu page',
          [r['rank'] for r in lead_rows] == sorted(r['rank'] for r in lead_rows) and lead_rows[0]['rank'] == 1, str([(r['ours'], r['rank']) for r in lead_rows]))
    s = G.summary(rows)
    check('summary by page counts every class', sum(sum(c.values()) for c in s.values()) == len(rows) and s['targets_post']['MISSING'] == 1
          and s['page_ring']['DIFFERS'] >= 3, str(s))
    ls = G.lead_lines(rows)
    check('lead lines: STATUS format, one per DIFFERS group and MISSING unit', all(x.startswith('Lead (not probed): ') for x in ls) and len(ls) == sum(r['n_lead'] for r in rows)
          and any('MISSING game unit 1' in x for x in ls), str(ls))
    check('page_rank keeps the OURS100 order', G.page_rank('render100_crowd') == 2 and G.page_rank('ui_2d_0') == 8 and G.page_rank('misc_9') == 10)
    stale_twins()
    check('cache key moves with the code stamp', G.code_stamp() == G.code_stamp() and G.code_stamp() != G.qcodestamp.stamp('no_such_file.py'))
    closure_twins()
    format_twins()
    print('FAIL %d' % len(FAILS) if FAILS else 'qgamediff selftest: all ok')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
