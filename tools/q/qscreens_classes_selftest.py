r"""qscreens_classes_selftest (S114 LODGE): twins for the class store behind `q screens --vt` / `--classes` (tools\q\qscreens_classes.py). No index.

    py -I tools\q\qscreens_classes_selftest.py [VIEW_JSON]     (default: this checkout's cache file, when it exists; it is never rebuilt here)

1. build_entries on a planted class table: a class a rule row holds is `served` (its rule's fields and comment kept); a class whose note line is ABOUT it
   (its first address) with a verdict marker takes that verdict; a class a note only lists in passing is `mentioned`, never the verdict of the line's own
   subject. Planted twin: subject() answering yes for any line must FAIL that check (the passing mention would take "(a) base").
2. order_ctors puts the real ctor before a dtor body in the class table (the class lines then name it); planted twin: no reorder FAILS.
3. resolve finds a class by its mixin vt, its object vt and a ctor; an unknown address answers "not one of".
4. rule_rows reads a planted .inc: the row's name, page_vt, designated fields (a nested Cells{...} whole) and the comment above it.
5. The cache (when present): every class of the table has a verdict; spot rows: 0x82040728 is served by universe_match_cards with
   sub_828BA488 [ctor] first; 0x82049668 is online (LAST20).
6. S114 LODGE review (the view is a cache, never committed): on a planted tree, editing IN PLACE a rule file, a mouse source, an s114 note, an
   s111 note, a lodged claim or the screens store each changes tree_key; cached() builds once, serves the file while the key holds and
   rebuilds when it changes. Planted twin: the old freshness key (the s114 note NAMES + the rules digest) does NOT change on an in-place
   note edit, so it would serve the stale view.
"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import qscreens_classes as C  # noqa: E402

FAILS = []


def check(ok, what):
    if not ok:
        FAILS.append(what)
        print('FAIL', what)
    return ok


VT_A, OB_A, CT_A, DT_A = 0x82000100, 0x820001D8, 0x82900000, 0x82900100       # invented addresses (rule 1: no game data in a test)
VT_B, OB_B, CT_B = 0x82000300, 0x820003D8, 0x82900200
VT_C, OB_C, CT_C = 0x82000500, 0x820005D8, 0x82900300


def planted():
    table = {'classes': [
        {'vt': VT_A, 'object_vt': OB_A, 'mixin_off': 28, 'ctors': [{'func': DT_A, 'unit': 7}, {'func': CT_A, 'unit': 7}], 'units': [7]},
        {'vt': VT_B, 'object_vt': OB_B, 'mixin_off': 28, 'ctors': [{'func': CT_B, 'unit': 8}], 'units': [8]},
        {'vt': VT_C, 'object_vt': OB_C, 'mixin_off': 44, 'ctors': [{'func': CT_C, 'unit': 9}], 'units': [9]}]}
    roles = {CT_A: 'ctor', DT_A: 'dtor body', CT_B: 'ctor', CT_C: 'ctor'}
    rules = [{'name': 'planted_rule', 'file': 'planted.inc', 'page_vt': OB_A, 'page_off': '28', 'fields': 'page_off = 28; row = kMixinRow',
              'note': 'rects: planted', 'comment': 'PLANTED: the planted list'}]
    line_b = '| 0x%08X (object 0x%08X) | 8 | (d) online | one caller: the planted factory; listed beside 0x%08X |' % (VT_B, OB_B, VT_C)
    notes = {VT_B: [('docs/research/s114/PLANT.md', line_b)], VT_C: [('docs/research/s114/PLANT.md', line_b)]}
    claims = [{'address': '0x%08X' % CT_B, 'mark': 'C', 'note': 'docs/research/s114/PLANT.md', 'claim': 'the planted ctor has one caller'}]
    return table, roles, rules, notes, claims


def build_cases():
    table, roles, rules, notes, claims = planted()
    es = {int(e['vt'], 16): e for e in C.build_entries(table, roles, {}, rules, {}, notes, claims, [('mode:plant', 'PLANT', {VT_A})])}
    a, b, c = es[VT_A], es[VT_B], es[VT_C]
    check(a['verdict'] == 'served' and a['rules'][0]['name'] == 'planted_rule' and a['rules'][0]['comment'].startswith('PLANTED')
          and a['screens'] == ['mode:plant (PLANT)'], 'a class a rule row holds is served, its rule kept: %r' % a)
    check([x[0] for x in a['ctors']] == ['sub_%08X' % CT_A, 'sub_%08X' % DT_A] and a['ctors'][0][1] == 'ctor', 'the real ctor first in the entry: %r' % a['ctors'])
    check(b['verdict'] == 'online' and 'PLANT' in b['verdict_by'] and b['claims']['n'] == 1, 'a note line about the class gives its verdict: %r' % b)
    check(c['verdict'] == 'mentioned', 'a class a line lists in passing is only mentioned: %r' % c['verdict'])
    real = C.subject
    C.subject = (lambda line, names: True)       # planted twin: any line naming the class is "about" it
    try:
        es2 = {int(e['vt'], 16): e for e in C.build_entries(table, roles, {}, rules, {}, notes, claims, [])}
    finally:
        C.subject = real
    check(es2[VT_C]['verdict'] != 'mentioned', 'planted twin: without the subject test the passing mention takes the line\'s verdict (%s)' % es2[VT_C]['verdict'])
    store = {'meta': {}, 'classes': list(es.values())}
    check(C.resolve('0x%08X' % OB_A, store) is a and C.resolve('sub_%08X' % CT_A, store) is a and C.resolve('vt:%08X' % VT_B, store) is b,
          'resolve: by object vt, ctor, vt: prefix')
    vt, ls = C.vt_lines('0x9ABCDEF0', store)
    check(vt is None and 'not one of the 3' in ls[0], 'an unknown address: %r' % ls)
    vt, ls = C.vt_lines('0x%08X' % VT_A, store)
    txt = '\n'.join(ls)
    check(vt == VT_A and 'verdict: served' in txt and 'rule planted_rule' in txt and 'sub_%08X [ctor]' % CT_A in txt and 'stored screen: mode:plant' in txt,
          'vt_lines prints the stored entry: %s' % txt)
    return table, roles


def order_cases(table, roles):
    store = {'classes': [{'vt': '0x%08X' % VT_A, 'ctors': [['sub_%08X' % CT_A, 'ctor'], ['sub_%08X' % DT_A, 'dtor body']]}]}
    t = {'classes': [dict(c, ctors=[dict(x) for x in c['ctors']]) for c in table['classes']]}
    C.order_ctors(t, store)
    check(t['classes'][0]['ctors'][0]['func'] == CT_A, 'order_ctors: the ctor before the dtor body')
    t2 = {'classes': [dict(c, ctors=[dict(x) for x in c['ctors']]) for c in table['classes']]}
    check(t2['classes'][0]['ctors'][0]['func'] != CT_A, 'planted twin: the table as built names the dtor body first (what the reorder fixes)')


def rule_cases():
    inc = ('// planted family\n'
           '    // PLANTED: the planted page (ctor sub_82900000): rows 5 + k.\n'
           '    {.name = "planted_rows", .hook = Hook::MixinFill, .page_vt = 0x820001D8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,\n'
           '     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 92, .first = 5, .settled = true},\n'
           '     .note = "rects: rows 5 + k"},\n')
    with tempfile.TemporaryDirectory() as tmp:
        os.makedirs(os.path.join(tmp, 'src', 'mouse_rules'))
        with open(os.path.join(tmp, 'src', 'mouse_rules', 'planted.inc'), 'w', encoding='utf-8') as f:
            f.write(inc)
        with open(os.path.join(tmp, 'src', 'mouse_rules', 'planted_hooks.inc'), 'w', encoding='utf-8') as f:
            f.write('{"planted_hook", nullptr, nullptr, nullptr, nullptr, nullptr},\n')
        menus = os.path.normpath(os.path.join(HERE, '..', 'menus'))
        if menus not in sys.path:
            sys.path.insert(0, menus)
        rows = C.rule_rows(tmp)
    check(len(rows) == 1 and rows[0]['name'] == 'planted_rows' and rows[0]['page_vt'] == OB_A and rows[0]['note'] == 'rects: rows 5 + k'
          and 'cells = Cells{.layout_off = 92, .first = 5, .settled = true}' in rows[0]['fields'] and rows[0]['comment'].startswith('PLANTED'),
          'rule_rows: one row (the hooks file skipped), fields, comment: %r' % rows)


def committed_cases(path):
    if not os.path.exists(path):
        print('SKIP the cached view (%s missing: the first q screens --vt builds it)' % path)
        return
    st = C.load(path)
    check(len(st['classes']) >= 400 and all(e.get('verdict') for e in st['classes']), 'the cached view: every class has a verdict (%d)' % len(st['classes']))
    e = C.resolve('0x82040728', st)
    check(e is not None and e['verdict'] == 'served' and any(r['name'] == 'universe_match_cards' for r in e['rules'])
          and e['ctors'][0] == ['sub_828BA488', 'ctor'], 'committed: 0x82040728 served by universe_match_cards, real ctor first: %r' % ((e and (e['verdict'], e['ctors'])),))
    e = C.resolve('0x82049668', st)
    check(e is not None and e['verdict'] == 'online' and 'LAST20' in e['verdict_by'], 'committed: 0x82049668 online (LAST20): %r' % (e and e['verdict_by']))


def cache_cases():
    files = {'src/mouse_rules/planted.inc': '{.name = "p"},\n', 'src/mouse_planted.h': '// 0x82000100\n',
             'docs/research/s114/PLANT.md': '| 0x82000100 | (d) online |\n', 'docs/research/s111/OLD.md': 'old 0x82000100\n',
             'db/claims/s114_PLANT.json': '[]\n', 'db/screens/input_screens.json': '{"screens": []}\n'}
    with tempfile.TemporaryDirectory() as tmp:
        for rp, text in files.items():
            os.makedirs(os.path.dirname(os.path.join(tmp, rp)), exist_ok=True)
            with open(os.path.join(tmp, rp), 'w', encoding='utf-8') as f:
                f.write(text)
        old_key = (lambda: (C.rules_digest(tmp), sorted(C.rel(p, tmp) for p in C.note_files(tmp) if '/s114/' in C.rel(p, tmp))))
        for rp in files:
            before, old_before = C.tree_key(tmp), old_key()
            with open(os.path.join(tmp, rp), 'a', encoding='utf-8') as f:
                f.write('edited in place\n')
            check(C.tree_key(tmp) != before, 'an in-place edit of %s changes the key' % rp)
            if rp == 'docs/research/s114/PLANT.md':
                check(old_key() == old_before, 'planted twin: the old key (s114 note names + rules digest) misses an in-place note edit')
        builds = []

        def build():
            builds.append(1)
            return [{'vt': '0x%08X' % (0x82000100 + len(builds)), 'verdict': 'open', 'verdict_by': '-', 'rules': [], 'notes': []}], {'built': 'now'}
        path = os.path.join(tmp, 'view.json')
        k1 = C.tree_key(tmp)
        s1, r1 = C.cached(k1, build, path)
        s2, r2 = C.cached(k1, build, path)
        check(r1 and not r2 and len(builds) == 1 and s2['classes'] == s1['classes'], 'cached: built once, then served while the key holds')
        with open(os.path.join(tmp, 'db/claims/s114_PLANT.json'), 'w', encoding='utf-8') as f:
            f.write('[{"address": "0x82000100"}]\n')
        s3, r3 = C.cached(C.tree_key(tmp), build, path)
        check(r3 and len(builds) == 2 and s3['classes'][0]['vt'] == '0x82000102', 'cached: a changed input rebuilds by itself, no command')
        check(C.load(path)['classes'] == s3['classes'], 'load(path) reads the written view as it is')


def main(argv):
    table, roles = build_cases()
    order_cases(table, roles)
    rule_cases()
    cache_cases()
    committed_cases(argv[1] if len(argv) > 1 else C.cache_path())
    print('qscreens_classes_selftest: %s' % ('FAIL %d' % len(FAILS) if FAILS else 'ok'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
