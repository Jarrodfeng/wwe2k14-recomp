r"""SHADERMAP selftest: the planted twins (a)-(g) of docs\research\s111\SHADERMAP.md item 9, each must be CAUGHT and its control must pass; (h)-(l) are the
S111 SHADERSHEETS review's (a dead constant read, a sampling loop, a prefixed listing, an ALLOW fixture copied from a game listing, diff.json rebuilt when stale).

    py -I tools\shaders\shadermap\shadermap_selftest.py [--plant a|...|l]      exit 0 all caught, 1 a twin missed

--plant X disables the code that twin X tests (the proof that the twin FAILS without it): the run must then exit 1. Fixtures are invented values and
files in a temp folder; no game data is read."""
import argparse
import json
import os
import struct
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools', 'q'))
import listing_lint  # noqa: E402
import shader_compare as sc  # noqa: E402
import shader_sheet as ss  # noqa: E402


def game(**kw):
    g = {'type': 'PS', 'float': [1, 2, 3], 'dynamic': False, 'tex': [], 'vfetch': [], 'interp_written': 0, 'gpr_bound': 4, 'gpr_dynamic': False,
         'color_targets': 1, 'writes_depth': False, 'kills': False}
    g.update(kw)
    return g


def ours(**kw):
    o = {'floats': [1, 2, 3], 'samplers': {}, 'inputs': [0], 'outputs': [0], 'depth': False, 'kill': False, 'attributes': []}
    o.update(kw)
    return o


def checks(g, o):
    return [r['check'] for r in sc.compare(g, o)]


def listing_text(n):
    lines = ['mul r1.xyz_, r1.xyzz, c184.zzzz', 'mad r2.xyz_, r2.xyzz, c255.xxxx, c255.zzzz', 'max r0.xyz_, r2.xyzz, c255.yyyy']
    return 'notes\n' + '\n'.join(lines[:n]) + '\nend\n'


def lint_exit(text, name='a.md', listing=''):
    """listing_lint on one planted file; `listing` = a folder of planted game listings for the ALLOW check ('' = none)"""
    with tempfile.TemporaryDirectory() as d:
        os.makedirs(os.path.dirname(os.path.join(d, name)), exist_ok=True)
        open(os.path.join(d, name), 'w').write(text)
        return listing_lint.main(['--root', d, '--listing', listing])


def spv(in_loop):
    """a hand-built SPIR-V module: one 2D sampler (binding 0) sampled once, inside a loop construct or not"""
    def ins(op, *a):
        return [(len(a) + 1) << 16 | op] + list(a)
    w = [0x07230203, 0x10000, 0, 40, 0]
    w += ins(71, 20, 33, 0)                       # OpDecorate %20 Binding 0
    w += ins(22, 1, 32) + ins(25, 2, 1, 1, 0, 0, 0, 1, 0) + ins(27, 3, 2) + ins(32, 4, 0, 3) + ins(59, 4, 20, 0)
    w += ins(248, 30)
    if in_loop:
        w += ins(246, 31, 32, 0) + ins(248, 33)  # OpLoopMerge %31 %32, the loop body block
    w += ins(61, 3, 21, 20) + ins(87, 5, 22, 21, 23)
    if in_loop:
        w += ins(248, 31)                         # the merge block: out of the loop
    return w


def sheet_fixture(tmp, words):
    """one group of one shader whose microcode is `words`; its listing file holds invented instruction lines (no microcode numbers)"""
    key = ('PS', 0x1234567890ABCDEF)
    ldir = os.path.join(tmp, 'listing')
    os.makedirs(ldir)
    open(os.path.join(ldir, '1234567890ABCDEF.txt'), 'w').write('/*    0.0 */       exec\n/*    2   */          mul r1.xyz_, r1.xyzz, c184.zzzz\n')
    f = game(i=0, dwords=len(words), bool=[], loop=[], vfetch_bitmap=[], float_count=3, interp_written=0, special_exports=0, memexport=0, cf_pairs=2, labels=0)
    ctx = {'shaders': {key: {'ctab': [('g_f4Foo', 'float4', 184, 1)], 'lits': [], 'pacs': {'_startup'}, 'effects': {'yFoo'}, 'code': b''.join(struct.pack('>I', w) for w in words)}},
           'facts': {key: f}, 'bind': {}, 'ours': {}, 'setters': {}, 'diff': {}, 'pages': {}, 'listing_dir': ldir, 'swap': {}, 'picked': {key: True}}
    return ss.make_sheet(1, {'effect': 'yFoo', 'g': 1, 'members': [key]}, ctx)


def run(plant):
    res = []

    def twin(name, caught, control):
        res.append((name, caught, control))
    compare = (lambda g, o, *a, **k: []) if plant == 'a' else sc.compare
    # (a) ours drops a game-read register
    bad = [r['check'] for r in compare(game(), ours(floats=[1, 2]))]
    twin('a REG-UNREAD', bad == ['REG-UNREAD'], checks(game(), ours()) == [])
    # (b) the game fetches a cube, ours a 2D
    cube = game(tex=[{'fc': 4, 'dim': 3}])
    bad = [r['check'] for r in ((lambda g, o: []) if plant == 'b' else sc.compare)(cube, ours(samplers={4: {'kind': '2d', 'fetches': 1}}))]
    twin('b SAMPLER', bad == ['SAMPLER'], checks(cube, ours(samplers={4: {'kind': 'cube', 'fetches': 1}})) == [])
    # (c) the game kills, ours does not
    bad = [r['check'] for r in ((lambda g, o: []) if plant == 'c' else sc.compare)(game(kills=True), ours())]
    twin('c KILL', bad == ['KILL'], checks(game(kills=True), ours(kill=True)) == [])
    # (d) a sheet over the cap is refused
    over, refused = 'x' * (ss.SHEET_MAX_BYTES + 1), False
    try:
        (lambda t: t)(over) if plant == 'd' else ss.check_sheet(over)
    except ss.SheetTooBig:
        refused = True
    twin('d sheet cap', refused, ss.check_sheet('x' * ss.SHEET_MAX_BYTES) is not None)
    # (e) listing lint: 3 listing-shaped lines fail, 2 pass
    three = 0 if plant == 'e' else lint_exit(listing_text(3))
    twin('e listing_lint', three == 1, lint_exit(listing_text(2)) == 0)
    # (f) diff.json missing: no shader rows, one problem line, gamediff's classify still runs
    import qshaderdiff
    import qgamediff
    rows, probs = qshaderdiff.collect(os.path.join(tempfile.gettempdir(), 'no_such_dir_shadermap', 'diff.json'))
    ctx = {'pairs': [], 'code': [], 'expr': [], 'gaps': [], 'shader': rows, 'fn_of': lambda a: a, 'fn_at': lambda f, l: None, 'rank_of': lambda n, f: (10, ''), 'page_of': lambda a: '(no page)'}
    try:
        out = qgamediff.classify(ctx)
        ran = plant != 'f'
    except Exception:  # noqa: BLE001
        out, ran = None, False
    twin('f diff.json missing', ran and out == [] and rows == [] and len(probs) == 1, qshaderdiff.game_rows(
        [{'effect': 'yFoo', 'stage': 'fragment', 'variant': 'base', 'hash': '00000000000000AA', 'fx_file': 'f.fx.json', 'check': 'KILL', 'what': 'kill', 'game': 'g', 'ours': 'o'}],
        lambda a: '(no page)')[0]['verdict'] == 'DIFFERS')
    # (g) no dword of the microcode reaches a sheet
    words = [0xC4F1A2B3, 0x1E22D007, 0x7A5C0F19]
    with tempfile.TemporaryDirectory() as tmp:
        text = sheet_fixture(tmp, words)
    leaked = lambda t: [w for w in words if ('%08x' % w) in t.lower()]
    planted = text + ('\n// word %08X\n' % words[1] if plant == 'g' else '')
    twin('g no microcode words', not leaked(planted), leaked(text + '\n// word %08X\n' % words[0]) == [words[0]])
    # (h) a constant read only by a vector op that writes nothing (the filler `max rN._, c0, c0`) is no REG-UNREAD; the same op writing x is
    def dead_rows(lst):
        g = game(float=[0, 1, 2, 3])
        try:
            dead = set() if plant == 'h' else ss.dead_const_reads(lst)
            return [r['check'] for r in sc.compare(g, ours(), dead=dead)]
        except (AttributeError, TypeError) as e:
            return ['ERROR %s' % e]
    twin('h dead constant read', dead_rows('/*  4   */          max r6._, c0, c0\n') == [], dead_rows('/*  4   */          max r6.x___, c0, c0\n') == ['REG-UNREAD'])
    # (i) ours samples inside a loop (ySprite's 7-tap blur: 3 sample instructions, 15 samples): no FETCH-COUNT; the same sample outside a loop is one
    import spv_reads

    def loop_rows(in_loop):
        r = spv_reads.walk(spv(in_loop), {}, {})
        if plant == 'i':
            for s in r['samplers'].values():
                s.pop('in_loop', None)
        return [x['check'] for x in sc.compare(game(tex=[{'fc': 0, 'dim': 1}]), ours(samplers=r['samplers']), tf_counts={0: 15})]
    twin('i sampling loop', loop_rows(True) == [], loop_rows(False) == ['FETCH-COUNT'])
    # (j) a listing pasted as comments / predicated lines fails the lint; two such lines pass
    pref = ['// mul r1.xyz_, r1.xyzz, c184.zzzz', '#   (p0) mul r2.xyz_, r2.xyzz, c255.xxxx', '-  max r0._, r2, r2', '| retain_prev r6._ |']
    caught = 0 if plant == 'j' else lint_exit('notes\n' + '\n'.join(pref) + '\nend\n')
    twin('j prefixed listing', caught == 1, lint_exit('notes\n' + '\n'.join(pref[:2]) + '\nend\n') == 0)
    # (k) an ALLOW fixture line found verbatim in a (planted) game listing fails; an invented one passes
    allow = sorted(listing_lint.ALLOW)[0]
    fixture = 'x = 1\n/*   10   */          add r12.xy__, c250.zwww, -c250.xyyy\n'
    with tempfile.TemporaryDirectory() as ld:
        open(os.path.join(ld, 'A.txt'), 'w').write('/*    3   */          add r12.xy__, c250.zwww, -c250.xyyy\n')
        hit = lint_exit(fixture, allow, '' if plant == 'k' else ld)
        miss = lint_exit(fixture.replace('r12', 'r31'), allow, ld)
    twin('k ALLOW verbatim', hit == 1, miss == 0)
    # (l) diff.json missing or built from other inputs: collect() rebuilds it and the rows come back; present and fresh: no rebuild
    builds = []
    with tempfile.TemporaryDirectory() as dd:
        dp = os.path.join(dd, 'diff.json')

        def fake_build():
            builds.append(1)
            if plant != 'l':
                json.dump({'inputs': stamp[0], 'rows': [{'check': 'KILL'}], 'problems': []}, open(dp, 'w'))
        stamp = ['S1']
        try:
            r1, _p1 = qshaderdiff.collect(dp, build=fake_build, stamp=lambda: stamp[0])
            r2, _p2 = qshaderdiff.collect(dp, build=fake_build, stamp=lambda: stamp[0])
            n_fresh = len(builds)
            stamp[0] = 'S2'
            r3, _p3 = qshaderdiff.collect(dp, build=fake_build, stamp=lambda: stamp[0])
            ok_l = len(r1) == 1 and n_fresh == 1 and len(r3) == 1
            ctl_l = len(r2) == 1 and len(builds) == 2
        except TypeError:
            ok_l = ctl_l = False
    twin('l diff.json rebuilt', ok_l, ctl_l)
    # (m) a labeller answer that quotes one instruction is refused by q read store (listing_lint.quoted_instructions); naming c184 / tf0 is not a quote
    quote = 'purpose: scales the colour | because: it runs mul r1.xyz_, r1.xyzz, c184.zzzz on the base'
    own = 'purpose: scales the colour by g_f4Foo (c184) after the tf0 fetch | because: c184 read, tf0 2d'
    q_hit = [] if plant == 'm' else listing_lint.quoted_instructions(quote)
    twin('m quoted instruction', q_hit == [1], listing_lint.quoted_instructions(own) == [])
    # (n)-(p) XDKTAG: a planted `_xex_image` blob with a library debug name is tagged, a game blob is not; a library shader is no family and no gamediff row
    import shader_groups as sgp
    import shader_library as sl_
    img = bytearray(0x400)
    img[0x100 + 0x2C:0x100 + 0x2C + 64] = b'e:\\xenon\\xdknov12\\private\\xdk\\codecs\\wmv\\RangeRedV9'.ljust(64, b'\0')
    img[0x200 + 0x2C:0x200 + 0x2C + 12] = b'GameShader\0\0'
    wmv = sl_.tag(bytes(img), 0x100)
    gm = sl_.tag(bytes(img), 0x200)
    plain_off = sl_.XMEDIA_REGION[0] + 0x10
    xm = sl_.tag(bytes(0x40), 0)['lib'], sl_.classify(plain_off, ''), sl_.classify(0x300000, '')
    if plant == 'n':
        wmv['lib'] = None
    twin('n library blob tagged', wmv['lib'] == 'wmv_decoder' and wmv['off'] == 0x100 and 'RangeRedV9' in wmv['dbg'],
         gm['lib'] is None and xm == (None, 'xmedia_xmv', None))
    solo = sl_.library_only([wmv], {'_xex_image'})
    shared = sl_.library_only([wmv], {'_xex_image', 'yPostBase'})
    mixed = sl_.library_only([wmv, gm], {'_xex_image'})
    if plant == 'o':
        shared = 'wmv_decoder'
    twin('o a shader only the image names is library; one a game effect names, or a game blob, is not', solo == 'wmv_decoder', shared is None and mixed is None)
    shaders = {('VS', 1): {'blobs': [wmv], 'effects': {'_xex_image'}}, ('PS', 2): {'blobs': [gm], 'effects': {'_xex_image'}}, ('PS', 3): {'effects': {'yFoo'}}}
    of = {('VS', 1): 1, ('PS', 2): 2, ('PS', 3): 3}
    tab = sl_.library_table(shaders, of, {1: {'members': [('VS', 1)]}, 2: {'members': [('PS', 2)]}, 3: {'members': [('PS', 3)]}})
    rows = [{'hash': '%016X' % 1, 'check': 'KILL'}, {'hash': '%016X' % 3, 'check': 'KILL'}]
    kept = rows if plant == 'p' else sl_.drop_rows(rows, {r['hash'] for r in tab['shaders']})
    gfam, libs = sl_.split([('_xex_image:cDim', [1]), ('_xex_image:inImage', [2]), ('yFoo', [3])], tab['gids'])
    if plant == 'p':
        libs = []
    ev = sl_.evidence(tab, [1])
    twin('p a library shader gives no gamediff row and no game family, the evidence is listed',
         [r['check'] for r in kept] == ['KILL'] and kept[0]['hash'].endswith('3') and [n for n, _k, _g in libs] == [1] and [n for n, _k, _g in gfam] == [2, 3],
         tab['gids'] == [1] and 'wmv_decoder | 1 shaders | 1 blobs (1 named) | image offsets 0x100-0x100 | RangeRedV9' in ev)
    # (q) the passthrough vertex shader a game effect also binds goes to that effect's family, not the container's
    vs = {'effect': '_xex_image', 'ctab': [], 'f': {'effects': ['_xex_image', 'yPostBase']}, 'library': None}
    lib_vs = dict(vs, library='wmv_decoder', ctab=[('inFlags', 'sampler', 1, 1)])
    twin('q shared shader takes the game effect as its family', (sgp.family_key(vs) == 'yPostBase') if plant != 'q' else False, sgp.family_key(lib_vs) == '_xex_image:inFlags')
    fails = 0
    for name, caught, control in res:
        ok = caught and control
        fails += not ok
        print('%-22s twin %s, control %s' % (name, 'CAUGHT' if caught else 'MISSED', 'passes' if control else 'FAILS'))
    return 1 if fails else 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--plant', choices=list('abcdefghijklmnopq'))
    a = ap.parse_args()
    return run(a.plant)


if __name__ == '__main__':
    sys.exit(main())
