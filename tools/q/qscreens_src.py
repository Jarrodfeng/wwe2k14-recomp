r"""qscreens_src (lane SCREENJOIN): the menu screens our tools name, each with the text a player sees on it.

A screen = {'name', 'kind', 'source', 'texts': [(text, role)]}; role 'title' (the screen's own title) or 'legend' (a row, tab or label on it). Sources, in the order used:
  atlas list pages   qmenu's data (docs\systems\game_atlas.json + tools\atlas\screens.json through `q menu`): a list page = its row labels (legend), its title = the label of the
                     row of the parent list that opens it. STRUCTURED and the widest (60 lists); the atlas was read from the game's flow table
  atlas nodes        the same data's screens / modes that carry a label (title)
  lodge screens      tools\q\qmenu_lodge.py SCREENS (finisher, title, streak, wm30, universe, replay: title) and CAW (the Create a Superstar editor: tabs + one page per tab, rows)
  extra screens      tools\q\screens_extra.toml: screens a doc names by their text and no structured source lists (select grid, tournament results, timeline)
states.toml was read first and not used: it holds memory words (menu id, cursor ...), no title or legend text; the db claims of the menu lanes hold code facts, no screen text.
Pure functions: a test passes its own data.
"""
import os
import re

try:
    import tomllib
except ImportError:                     # pragma: no cover
    tomllib = None

HERE = os.path.dirname(os.path.abspath(__file__))
EXTRA = os.path.join(HERE, 'screens_extra.toml')
ID_PREFIX = '#'         # a text given as an id ('#32049'): screens_extra.toml names it so, because the repo holds no game text (check.py game_text)
PAREN = re.compile(r'\s*\([^)]*\)\s*$')


def norm(s):
    """the fold of qmenu._norm: ASCII only, runs of non-alphanumerics -> one space, upper case"""
    return re.sub(r'[^A-Za-z0-9]+', ' ', ''.join(ch for ch in (s or '') if ord(ch) < 0x7F)).strip().upper()


def bare(title):
    """a title without its trailing parenthetical note ('The Streak (CStreakMeunSequence)' -> 'The Streak')"""
    return PAREN.sub('', title or '').strip()


def from_menu(d):
    """screens of qmenu's data dict d (keys lists, nodes): list pages and labelled nodes"""
    out = []
    lists = d.get('lists', {})
    for m in sorted(lists, key=int):
        x = lists[m]
        legend = [r['label'] for r in x.get('rows', []) if r.get('label')]
        texts = [(t, 'legend') for t in legend]
        of = x.get('opened_from')
        if of and str(of.get('menu')) in lists:
            prow = [r for r in lists[str(of['menu'])].get('rows', []) if r.get('i') == of.get('item')]
            if prow and prow[0].get('label'):
                texts.insert(0, (prow[0]['label'], 'title'))
        if texts:
            out.append({'name': 'list:%s' % m, 'kind': 'list', 'source': 'atlas list page (game flow table)', 'texts': texts})
    for nid, v in sorted(d.get('nodes', {}).items()):
        if v.get('label'):
            out.append({'name': nid, 'kind': v.get('kind') or 'node', 'source': 'atlas node (game flow table / screens.json)', 'texts': [(bare(v['label']), 'title')]})
    return out


def from_lodge(screens, caw):
    """screens of qmenu_lodge: SCREENS {key: {title ...}} and CAW {tabs, pages}"""
    out = []
    for k, v in sorted(screens.items()):
        out.append({'name': 'lodge:%s' % k, 'kind': 'screen', 'source': 'tools/q/qmenu_lodge.py SCREENS', 'texts': [(bare(v['title']), 'title')]})
    if caw:
        out.append({'name': 'caw:editor', 'kind': 'editor', 'source': 'tools/q/qmenu_lodge.py CAW', 'texts': [(t, 'legend') for t, _n in caw.get('tabs', [])]})
        for page, rows in sorted(caw.get('pages', {}).items()):
            out.append({'name': 'caw:%s' % page, 'kind': 'editor page', 'source': 'tools/q/qmenu_lodge.py CAW',
                        'texts': [(page, 'title')] + [(r, 'legend') for r in rows if r and r != '...']})
    return out


def from_extra(path=EXTRA):
    """screens of screens_extra.toml"""
    if tomllib is None or not os.path.exists(path):
        return []
    with open(path, 'rb') as f:
        data = tomllib.load(f)
    out = []
    for s in data.get('screen', []):
        texts = ([(s['title'], 'title')] if s.get('title') else []) + [(t, 'legend') for t in s.get('legend', [])]
        texts += [(ID_PREFIX + str(i), 'title') for i in s.get('title_ids', [])] + [(ID_PREFIX + str(i), 'legend') for i in s.get('legend_ids', [])]
        out.append({'name': s['name'], 'kind': 'screen', 'source': s.get('source', 'screens_extra.toml'), 'texts': texts})
    return out


def real_screens():
    """every source of the real tree (qmenu's data is built / read from its cache)"""
    import qmenu
    import qmenu_lodge
    return from_menu(qmenu.load()) + from_lodge(qmenu_lodge.SCREENS, qmenu_lodge.CAW) + from_extra()
