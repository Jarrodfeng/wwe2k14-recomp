r"""qscreens_mouse_selftest: twins for `q screens --mouse` (tools\q\qscreens_mouse.py, mouse_modules.toml). Planted source text, planted units, no index.

    py -I tools\q\qscreens_mouse_selftest.py

Seen to FAIL before the module exists by construction (the import raises ImportError); each case also fails on the fault it names.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import qscreens_mouse as M  # noqa: E402

FAILS = []


def check(ok, what):
    if not ok:
        FAILS.append(what)
        print('FAIL', what)


CFG = {'file': {'planted_menu.h': {'acts': ['click', 'hover-select']}, 'planted_press.h': {'acts': ['click']}, 'planted_hl.h': {'acts': ['hover-highlight']},
                'planted_none.h': {'acts': []}},
       'func': {'sub_82B53068': {'ignore': True}, 'sub_82856B40': {'widget': 'grid'}}}
FILES = {'planted_menu.h': '// the grid frame: sub_82856B40 (comment only: a hook is below)\n'
                           'REX_HOOK_RAW(sub_AAAA0001) {\n  /* sub_AAAA0009 is only said here */\n  __imp__sub_AAAA0001(ctx, base);\n}\n'
                           'REX_HOOK_RAW(sub_82856B40) { x = "//"; }\n'
                           'REX_HOOK_RAW(sub_82B53068) { NoteText(); }\n',
         'planted_press.h': 'void F() { sub_BBBB0002(ctx, base); }  // a plain call\n',
         'planted_hl.h': 'REX_HOOK_RAW(sub_CCCC0003) {}\n',
         'planted_none.h': 'REX_HOOK_RAW(sub_DDDD0004) {}\n',
         'planted_new.h': 'REX_HOOK_RAW(sub_EEEE0005) {}\n'}


def scr(name, kind, *units):
    return {'name': name, 'kind': kind, 'source': 'plant', 'texts': [], 'hits': [], 'units': [{'unit': u, 'ids': {}, 'ntexts': 1} for u in units]}


def main():
    # scan: comments and strings do not name a function; a hook beats a reference
    f = M.scan_text(FILES['planted_menu.h'])
    check(f == {0xAAAA0001: 'hook', 0x82856B40: 'hook', 0x82B53068: 'hook'}, 'scan: hooks of the code, none from comments: %r' % {hex(k): v for k, v in f.items()})
    check(M.scan_text(FILES['planted_press.h']) == {0xBBBB0002: 'ref'}, 'scan: a plain call is a reference')
    check(M.strip_comments('a // b\nc /* d\ne */ f "//g"') == 'a \nc   \n   f "//g"','strip_comments: %r' % M.strip_comments('a // b\nc /* d\ne */ f "//g"'))

    t, skipped = M.touches(CFG, FILES)
    check(skipped == ['planted_new.h'], 'a source with no toml block is reported, not guessed: %r' % skipped)
    check(0x82B53068 not in t, 'an ignored function is no mouse path')
    check(t[0xAAAA0001] == [('planted_menu.h', ('click', 'hover-select'), 'hook', None)], 'touch row: %r' % t.get(0xAAAA0001))

    units = {1: [0xAAAA0001], 2: [0xBBBB0002], 3: [0x82856B40], 4: [0xCCCC0003], 5: [0x11111111], 6: [0xDDDD0004], 7: [0x11111111, 0xBBBB0002]}
    joined = [scr('planted:hook', 'screen', 1), scr('planted:press', 'screen', 2), scr('planted:grid', 'screen', 3), scr('planted:hl', 'screen', 4),
              scr('planted:free', 'screen', 5), scr('planted:nomouse', 'screen', 6), scr('planted:nounit', 'screen'), scr('planted:second', 'list', 5, 7),
              scr('planted:editor', 'editor page', 5)]
    rows = {r['name']: r for r in M.classify(joined, t, units, {5: 'a preview of the model'})}
    st = {k: r['state'] for k, r in rows.items()}
    check(st['planted:hook'] == 'click+hover-select', 'a screen whose unit holds a function a planted mouse hook names is click (and hover-select here): %r' % st)
    check(st['planted:press'] == 'click', 'a plain call from a click-only file is click, no hover')
    check(st['planted:grid'] == 'click+hover-select' and rows['planted:grid']['widget'] == 'grid', 'the grid hover path (sub_82856B40) marks hover-select, widget grid: %r' % rows['planted:grid'])
    check(st['planted:hl'] == 'hover-highlight', 'a hover-highlight module is its own state')
    check(st['planted:free'] == 'none' and rows['planted:free']['via'] == [], 'an unhooked screen is none')
    check(st['planted:nomouse'] == 'none', 'a module that acts on nothing gives none')
    check(st['planted:nounit'] == 'none', 'a screen with no unit is none')
    check(st['planted:second'] == 'click', 'a second unit counts: %r' % st['planted:second'])
    # the unit list is the best 6 unless --all
    many = scr('planted:many', 'screen', 5, 5, 5, 5, 5, 5, 1)
    check(M.classify([many], t, units, {})[0]['state'] == 'none' and M.classify([many], t, units, {}, show_all=True)[0]['state'] == 'click+hover-select', 'only the best 6 units unless all')
    # a class rule: a list page is served by the generic list hook whatever units it joined to; a screen of another kind is not
    cl = M.classify([scr('planted:page', 'list', 5), scr('planted:other', 'screen', 5)], t, units, {}, classes={'list': {'acts': ['click', 'hover-select'], 'widget': 'list', 'note': 'n'}})
    check(cl[0]['state'] == 'click+hover-select' and cl[0]['widget'] == 'list' and cl[0]['via'][0][3] == 'class' and cl[1]['state'] == 'none', 'class rule: %r' % cl)
    check('class rule: n' in M.row_line(cl[0]), 'the line says the state is a class rule')
    # widget kind: hook > screen kind > purpose words > unknown
    check(rows['planted:editor']['widget'] == 'editor', 'widget from the screen kind')
    check(rows['planted:free']['widget'] == '3D preview', 'widget from the purpose words: %r' % rows['planted:free']['widget'])
    check(rows['planted:nomouse']['widget'] == 'unknown', 'no word, no kind: unknown')
    tot = M.totals(list(rows.values()))
    check(tot['state'] == {'click+hover-select': 2, 'click': 2, 'hover-select': 0, 'hover-highlight': 1, 'none': 4}, 'state totals: %r' % tot['state'])
    check(sum(tot['widget'].values()) == 9, 'widget totals cover every screen')
    lines, view = M.render(list(rows.values()), True, skipped)
    check(all(r['state'] != 'click+hover-select' for r in view) and len(view) == 7, '--missing keeps the screens lacking click or hover-select: %d' % len(view))
    check(M.lacks(rows['planted:press']) == ['hover-select'] and M.lacks(rows['planted:hl']) == ['click', 'hover-select'], 'lacks: %r' % M.lacks(rows['planted:press']))
    check(lines[-1].startswith('mouse totals: 9 screens') and 'click+hover-select 2' in lines[-1], 'totals line: %s' % lines[-1])

    # the real toml: every scanned source has a block, the three grid hover functions are hooks of widget grid
    cfg = M.load_toml()
    files = M.read_files(cfg)
    rt, rskipped = M.touches(cfg, files)
    check(files and not rskipped, 'every real mouse source has a toml block: %r' % rskipped)
    for fn in (0x82856B40, 0x8282F550, 0x82856E58):
        check(any(x[2] == 'hook' and 'hover-select' in x[1] and x[3] == 'grid' for x in rt.get(fn, ())), 'the real grid hover path sub_%08X is a hover-select hook' % fn)

    # S111 LBRBTABS: the LB / RB census from planted image words, the today path from planted source, the screen column
    base = 0x82000000
    img = bytearray(0x1000)

    def put(addr, v):
        img[addr - base:addr - base + 4] = v.to_bytes(4, 'big')
    def vtab(vt, tick, lb, rb):
        put(vt + 4 * M.SLOT_TICK, tick)
        put(vt + 4 * M.SLOT_FILL, M.MIXIN_FILL)
        put(vt + 4 * M.SLOT_LB, lb)
        put(vt + 4 * M.SLOT_RB, rb)
    vtab(0x82000100, M.MIXIN_TICK, 0x8AAA0001, M.MIXIN_STUB)        # LB only: kept
    vtab(0x82000200, M.MIXIN_TICK, M.MIXIN_STUB, M.MIXIN_STUB)      # both stubs: no handler
    vtab(0x82000300, 0x8BADF00D, 0x8AAA0002, 0x8AAA0003)            # the fill word in a table whose slot 1 is not the tick: no mixin
    vtab(0x82000400, M.MIXIN_TICK, 0x8CCC0001, 0x8CCC0002)          # claimed by a handler row
    vtab(0x82000500, M.MIXIN_TICK, 0x8DDD0001, 0x8DDD0002)          # nobody claims it
    img[0x602:0x606] = M.MIXIN_FILL.to_bytes(4, 'big')              # a misaligned fill word: no table
    mix = M.lbrb_mixins(bytes(img), base)
    check(mix == [(0x82000100, 0x8AAA0001, M.MIXIN_STUB), (0x82000400, 0x8CCC0001, 0x8CCC0002), (0x82000500, 0x8DDD0001, 0x8DDD0002)],
          'lbrb_mixins keeps a tick + fill table with a non-stub LB or RB slot only: %r' % [tuple(hex(x) for x in m) for m in mix])
    check(M.image_word(bytes(img), base)(base + 0x1000) is None and M.image_word(bytes(img), base)(0x82000104) == M.MIXIN_TICK, 'image_word bounds and order')
    lcfg = {'lbrb': {'a_tabs': {'screens': '^planted:tabs', 'kind': 'page', 'mark': 'C', 'vtables': [0x82000100, 0x82000900],
                                'ours': [['planted_lb.h', 'kPlantLb']], 'path': 'native', 'indicator': 'group 1'},
                     'b_virtual': {'screens': '^planted:tabs|^planted:both', 'kind': 'page', 'handlers': [0x8CCC0002],
                                   'ours': [['planted_lb.h', 'kPlantPad']], 'path': 'virtual'},
                     'c_none': {'screens': '^planted:nothing', 'kind': 'page', 'ours': [['planted_lb.h', 'kOnlyInComment']], 'path': 'native'},
                     'd_other': {'screens': '^planted:other', 'kind': 'other', 'vtables': []}}}
    lfiles = {'planted_lb.h': 'Arm(m, kPlantLb);\nPress(kPlantPad);  // kOnlyInComment\nint ns::kOnlyQualified = 1;\n'}
    check(M.lbrb_today(lcfg['lbrb']['a_tabs'], lfiles) == 'native' and M.lbrb_today(lcfg['lbrb']['b_virtual'], lfiles) == 'virtual',
          'today: a token in the named file\'s code makes the row its path')
    check(M.lbrb_today(lcfg['lbrb']['c_none'], lfiles) == 'no', 'today: a token only in a comment is no path')
    check(M.lbrb_today({'ours': [['missing.h', 'kPlantLb']], 'path': 'native'}, lfiles) == 'no' and M.lbrb_today({'path': 'native'}, lfiles) == 'no',
          'today: a missing file or no ours is no path')
    check(M.lbrb_today({'ours': [['planted_lb.h', 'kOnlyQualified']], 'path': 'native'}, lfiles) == 'native', 'today: a qualified use counts')
    check(M.lbrb_of('planted:tabs', lcfg, lfiles) == 'virtual', 'a screen two rows match takes the weaker path: %s' % M.lbrb_of('planted:tabs', lcfg, lfiles))
    check(M.lbrb_of('planted:nothing', lcfg, lfiles) == 'no' and M.lbrb_of('planted:free', lcfg, lfiles) == '-' and M.lbrb_of('planted:other', lcfg, lfiles) == '-',
          'no path = no; no row = -; an other-kind row is no page row')
    lrows, uncl, stale = M.lbrb_census(mix, lcfg, lfiles)
    got = {r['id']: r for r in lrows}
    check([c[0] for c in got['a_tabs']['classes']] == [0x82000100] and [c[0] for c in got['b_virtual']['classes']] == [0x82000400],
          'census: a row claims its vtables and the mixins of its handlers: %r' % {k: v['classes'] for k, v in got.items()})
    check(uncl == [(0x82000500, 0x8DDD0001, 0x8DDD0002)] and stale == [('a_tabs', 0x82000900)], 'census: unclaimed %r, stale %r' % (uncl, stale))
    check(got['d_other']['today'] == '-' and got['a_tabs']['today'] == 'native', 'census: only page rows have a today state')
    ll = M.lbrb_lines(lrows, uncl, stale, len(mix))
    check(ll[-1] == 'lbrb totals: 4 rows (page 3, other 1, sound 0, none 0); page rows today: native 1, virtual 1, no 1; 2 classes claimed, 1 unclaimed, 1 stale'
          and any(x.startswith('unclaimed: vtable 0x82000500') for x in ll) and any(x.startswith('STALE: [lbrb.a_tabs]') for x in ll), 'census lines: %r' % ll[-1])
    lr = M.add_lbrb([{'name': 'planted:tabs', 'widget': 'list', 'state': 'none', 'via': []}], lcfg, lfiles)
    check(' lbrb virtual ' in M.row_line(lr[0]) and M.totals(lr)['lbrb'] == {'native': 0, 'virtual': 1, 'no': 0, '-': 0}, 'the row and the totals carry lbrb: %s' % M.row_line(lr[0]))

    # the real toml: every page row's tokens are real today where it says virtual; with the index's image, every LB / RB mixin is claimed, none stale
    rrows, runcl, rstale = M.lbrb_census([], cfg, files)
    rtoday = {r['id']: r['today'] for r in rrows}
    check(rtoday.get('select_arena') == 'virtual' and rtoday.get('ui_list_pages') == 'virtual', 'the real virtual paths are found in mouse_menu.h: %r' % rtoday)
    data = M.read_image()
    if data is None:
        print('lbrb: no guest image at %s: the real-image census check is skipped' % M.IMAGE)
    else:
        rmix = M.lbrb_mixins(data)
        rrows, runcl, rstale = M.lbrb_census(rmix, cfg, files)
        check(rmix and not runcl and not rstale, 'the real toml claims every LB / RB mixin of the image: unclaimed %r, stale %r' % (runcl[:4], rstale[:4]))
        cas = [r for r in rrows if r['id'] == 'cas_tabs']
        check(cas and [c[0] for c in cas[0]['classes']] == [0x821BB170] and cas[0]['classes'][0][1:] == (0x833BEBD8, 0x833BEBE8),
              'the CAS host mixin 0x821BB170 holds LB sub_833BEBD8 / RB sub_833BEBE8: %r' % (cas[0]['classes'] if cas else None))

    print('qscreens_mouse_selftest: %s' % ('FAIL %d' % len(FAILS) if FAILS else 'ok'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
