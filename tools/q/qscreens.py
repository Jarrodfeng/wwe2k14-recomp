r"""qscreens (lane SCREENJOIN): `q screens` joins the menu SCREENS our tools name to the CODE that draws them.

    py tools\q\q.py screens [--screen RX] [--missing] [--all] [--rebuild] [--json]

`--screen RX` keeps the screens whose name or texts match RX (case-insensitive). `--where` is q's own line filter on any verb (qwhere), not this verb's.

screen (qscreens_src: atlas list pages and nodes, qmenu_lodge, screens_extra.toml)  ->  its texts (title / legend, the English strings of the game's string tables)
  ->  text ids (every id whose string equals the text after case / punctuation folding; `~` = no equal string, the ids whose string STARTS with it, texts of 8+ letters only)
  ->  units (qscreens_ids: the units whose code passes the id to the text lookup; `?` after an id = inferred through a vtable slot +24 call no run observed, see qscreens_ids)
  each unit with its stored purpose (qreadbest.best_row; the role purpose where there is one).
A unit is listed for a screen when it passes at least one of the screen's ids; units that match the most of the screen's texts come first (`--all` = every unit, default 6).
`--missing`: the screens with no text id or no unit, and the units of the `menus` page that no screen reaches. Ends with a totals line. `--rebuild` rebuilds the ids table.

S114 LODGE: `--vt 0xVT|sub_CTOR` prints the class's entry first (the input-class view, tools\q\qscreens_classes.py: verdict, rule rows,
notes, claims, screens; a cache rebuilt by itself when its inputs change), then the class table's lines; `--classes [--verdict RX]` the
census of every input class from that view, `--classes --rebuild` rebuilds it now; `--store` with no file prints the store's rules and
answer format (qscreens_store.STORE_HELP).
"""
import argparse
import bisect
import collections
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import qscreens_src as S  # noqa: E402

TOP_UNITS = 6
MAX_IDS = 6
PREFIX_MIN = 8
MENUS_PAGE = 'menus'
SHOW_UNREACHED = 40


class ScreensError(Exception):
    pass


# ---------------------------------------------------------------- pure join
def reverse(texts):
    """{folded text: [ids]} of {id: string}"""
    rev = collections.defaultdict(list)
    for i, t in texts.items():
        rev[S.norm(t)].append(i)
    return {k: sorted(v) for k, v in rev.items() if k}


def ids_for(text, rev, keys):
    """-> (ids, mode): 'equal' = ids whose string equals text; '~' = none equal, ids whose string starts with it (text of PREFIX_MIN+ letters); 'none'. keys = sorted(rev)"""
    if text.startswith(S.ID_PREFIX) and text[1:].isdigit():
        return [int(text[1:])], 'equal'
    n = S.norm(text)
    if not n:
        return [], 'none'
    if n in rev:
        return list(rev[n]), 'equal'
    if len(n) >= PREFIX_MIN:
        ids = []
        k = bisect.bisect_left(keys, n)
        while k < len(keys) and keys[k].startswith(n):
            ids += rev[keys[k]]
            k += 1
        if ids:
            return sorted(ids), '~'
    return [], 'none'


def join(screens, rev, table, texts):
    """-> [screen dict + 'hits' [(text, role, ids, mode)] + 'units' [{unit, ids {id: [seen, slot24]}, ntexts}]] in the screens' order. table = {unit: {id: [seen, slot24]}}"""
    keys = sorted(rev)
    by_id = collections.defaultdict(list)
    for u, ids in table.items():
        for i, n in ids.items():
            by_id[i].append((u, n))
    out = []
    for s in screens:
        hits, per = [], {}
        for text, role in s['texts']:
            ids, mode = ids_for(text, rev, keys)
            hits.append((text, role, ids, mode))
            for i in ids:
                for u, n in by_id.get(i, ()):
                    e = per.setdefault(u, {'unit': u, 'ids': {}, 'texts': set()})
                    e['ids'][i] = n
                    e['texts'].add(text)
        units = sorted(per.values(), key=lambda e: (-len(e['texts']), -len(e['ids']), e['unit']))
        for e in units:
            e['ntexts'] = len(e.pop('texts'))
        out.append(dict(s, hits=hits, units=units))
    return out


def totals(joined, ntable, menus_units, reached):
    """the dict behind the totals line"""
    return {'screens': len(joined), 'with_ids': sum(1 for s in joined if any(h[2] for h in s['hits'])), 'with_units': sum(1 for s in joined if s['units']),
            'units_reached': len(reached), 'units_with_ids': ntable, 'menus_units': len(menus_units), 'menus_unreached': len(menus_units - reached)}


def totals_line(t, how):
    return ('totals: %d screens, %d with a text id, %d with a unit; %d units reached of %d units that pass a text id; menus page: %d units, %d reached by no screen; ids table %s'
            % (t['screens'], t['with_ids'], t['with_units'], t['units_reached'], t['units_with_ids'], t['menus_units'], t['menus_unreached'], how))


# ---------------------------------------------------------------- lines
def id_str(i, n, texts=None):
    return '%d%s' % (i, '?' if n[0] == 0 and n[1] > 0 else '')


def purpose_of(c, u):
    if c is None:
        return ''
    import qreadbest
    b = qreadbest.best_row(c, u)
    return re.sub(r'\s+', ' ', b.get('purpose') or '')[:110] if b else ''


def screen_lines(s, purposes, show_all):
    lines = ['%s  [%s; %s]' % (s['name'], s['kind'], s['source'])]
    for text, role, ids, mode in s['hits']:
        lines.append('  %-6s "%s" -> %s' % (role, text, ('%s%s%s' % ('~ ' if mode == '~' else '', ' '.join(str(i) for i in ids[:MAX_IDS]), ' (+%d)' % (len(ids) - MAX_IDS) if len(ids) > MAX_IDS else '')) if ids else 'no text id'))
    us = s['units'] if show_all else s['units'][:TOP_UNITS]
    for e in us:
        shown = sorted(e['ids'].items())
        lines.append('  unit %-6d %d of %d texts, ids %s%s  %s' % (e['unit'], e['ntexts'], len(s['hits']), ' '.join(id_str(i, n) for i, n in shown[:MAX_IDS]),
                                                                   ' (+%d)' % (len(shown) - MAX_IDS) if len(shown) > MAX_IDS else '', purposes.get(e['unit']) or ''))
    if len(s['units']) > len(us):
        lines.append('  ... %d more units (--all)' % (len(s['units']) - len(us)))
    if not s['units']:
        lines.append('  no unit passes any of these ids')
    return lines


# ---------------------------------------------------------------- main
def main(argv):
    ap = argparse.ArgumentParser(prog='q screens', add_help=False)
    ap.add_argument('--screen')         # NOT --where: q.py takes --where on every verb as its own line filter (qwhere) before a verb sees it
    ap.add_argument('--missing', action='store_true')
    ap.add_argument('--all', action='store_true')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--rebuild', action='store_true')
    ap.add_argument('--mouse', action='store_true')     # MOUSECENSUS: qscreens_mouse (click / hover-select per screen)
    ap.add_argument('--input', nargs='?', const='', default=None)   # SCREENINPUT: qscreens_input (the input mixin + rect source per screen); the value = a screen regex
    ap.add_argument('--unit')
    ap.add_argument('--vt')
    ap.add_argument('--lbrb', action='store_true')      # LBRBTABS: with --mouse, the LB / RB input-mixin class census
    ap.add_argument('--sheet')                          # SCREENJOIN2: with --input, one sheet per screen into this folder (qscreens_store.write_sheets)
    ap.add_argument('--store', nargs='?', const='')     # SCREENJOIN2: a reader's answer file into db\screens\input_screens.json (qscreens_store.store_main);
                                                        # S114 LODGE: no file = print the rules and the answer format
    ap.add_argument('--classes', action='store_true')   # S114 LODGE: the class store's census (qscreens_classes); with --rebuild: rebuild it
    ap.add_argument('--verdict')                        # S114 LODGE: with --classes, the verdicts to list (a regex)
    ap.add_argument('--into')                           # SCREENJOIN2 review: with --store, the store file to write instead (a pilot's own copy, until audited)
    a, rest = ap.parse_known_args(argv)
    if rest:
        raise ScreensError('q screens: unknown argument %s (screens [--screen RX] [--missing] [--all] [--rebuild] [--json])' % ' '.join(rest))
    rx = re.compile(a.screen or a.input, re.I) if (a.screen or a.input) else None
    if a.store == '' or a.classes:                      # S114 LODGE: the store's help; the class census / rebuild
        if a.classes:
            import qscreens_classes
            return qscreens_classes.main_classes(a)
        import qscreens_store
        print(qscreens_store.STORE_HELP)
        return 0
    if a.store:                                         # SCREENJOIN2: parse, refuse, write the store; no index needed
        import qscreens_store
        return qscreens_store.store_main(a.store, a.into)
    import qnames
    import qread
    import qreadrole_extra
    import qscreens_ids
    import qsheet
    import qunits
    ix = qsheet.ro(qnames.INDEX_DB)
    units = qsheet.ro(qunits.UNITS_DB)
    lk = qreadrole_extra.Lookups(ix)
    texts = lk.texts()
    if not texts:
        raise ScreensError('q screens: the string tables are not readable (game files missing)')
    table, how = qscreens_ids.load(ix, units, texts, lk, rebuild=a.rebuild)
    if how == 'none':
        raise ScreensError('q screens: no text consumer is known (the seen db is missing): the ids table cannot be built')
    screens = S.real_screens()
    joined = join(screens, reverse(texts), table, texts)
    c = qread.open_ro()
    try:
        if a.input is not None or a.unit or a.vt:
            import qscreens_store                       # SCREENJOIN2: the stored answers (db\screens\input_screens.json) first, the unit join (qscreens_input) for the rest
            return qscreens_store.run(joined, units, c, rx, a)
        if a.mouse:
            import qscreens_mouse
            return qscreens_mouse.run(joined, units, purpose_of, c, rx, a.missing, a.all, a.json, lbrb=a.lbrb)
        import qclaimview
        menus = qclaimview.page_units(c, MENUS_PAGE) if c is not None else set()
        reached = {e['unit'] for s in joined for e in s['units']}
        t = totals(joined, len(table), menus, reached)
        view = [s for s in joined if not rx or rx.search(' | '.join([s['name']] + [h[0] for h in s['hits']]))]
        if a.missing:
            view = [s for s in view if not s['units']]
        want = {e['unit'] for s in view for e in (s['units'] if a.all else s['units'][:TOP_UNITS])}
        unreached = sorted(menus - reached)
        if a.missing:
            want |= set(unreached if a.all else unreached[:SHOW_UNREACHED])
        purposes = {u: purpose_of(c, u) for u in want}
        if a.json:
            print(json.dumps({'screens': [dict(s, texts=[list(x) for x in s['texts']], hits=[list(h) for h in s['hits']]) for s in view], 'totals': t, 'ids_table': how,
                              'menus_unreached': [{'unit': u, 'purpose': purposes.get(u, '')} for u in unreached] if a.missing else None}, default=list))
            return 0
        for s in view:
            print('\n'.join(screen_lines(s, purposes, a.all)))
        if a.missing:
            show = unreached if a.all else unreached[:SHOW_UNREACHED]
            print('menus-page units no screen reaches: %d' % len(unreached))
            for u in show:
                print('  unit %-6d %s' % (u, purposes.get(u, '')))
            if len(unreached) > len(show):
                print('  ... %d more (--all)' % (len(unreached) - len(show)))
        print('shown %d of %d screens' % (len(view), len(joined)))
        print(totals_line(t, how))
    finally:
        if c is not None:
            c.close()
    return 0
