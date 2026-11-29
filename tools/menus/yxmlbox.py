r"""S111 YXMLBOX: every element's screen box of a YXMLBIN layout record, by the game's own draw arithmetic (read-only).

    py -I tools\menus\yxmlbin.py --boxes LEAF RECORD [--pac PAC] [--at X,Y] [--json]

    LEAF    a pac leaf path (p13/7000) of PAC (default menu/MnLayHD.pac), or a raw leaf file
    RECORD  a record index (125), `id:N` (the record's id word) or the record's name (DrawFacePanel)
    --at    the record node's own +80 / +84 (the slot bars' records get theirs written each frame by sub_828620B8; default 0 0)

The arithmetic (docs\research\s111\MOUSEGRID.md, "Draw arithmetic"; every step [C] but the leaf's own, which is [L]):
- sub_823C6668 starts the draw context at translation 0, scale 1; entering a record node (sub_823BEE70) adds its +80 / +84
  (`--at`; the file holds none, so 0) and visits the node's children = the elements of the record's group.
- a group element (sub_823C54C8 +1F4..+300; the file's record kind 9 link) adds its local +4 / +8 times the context scale
  (the runtime +120 / +124 offsets are 0 in the file), multiplies the scale by +12 / +16 (the runtime +132 / +136 are 1),
  then enters the linked record's node: its group's elements are its children.
- a leaf is placed the same way; its size +20 / +24 times its scale and the context's; centred except anchor (+52) 0 = from its
  top left [L: the leaf draws' own arithmetic (sub_823C0740) was not traced].
- layout units are 640 x 360, the screen 1280 x 720: screen pixels = layout units x 2 [L: S67's screenshot boxes agree within 1-4 px].
A text element (kind 1) has no height here (the font sets it): its box is a zero-height line of the element's width.
Only the player's own files are read; nothing from the game is written to the repo.
"""

import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import yxmlbin as Y  # noqa: E402

KIND_GROUP = 9          # a group element: its linked record's group is entered (sub_823C54C8)
KIND_TEXT = 1
MAX_DEPTH = 16


class BoxRule:
    """The arithmetic's constants; the defaults ARE the note's. A test plants a twin by changing one."""
    def __init__(self, to_screen=2.0, scale_mult=True):
        self.to_screen = to_screen      # layout units -> screen pixels [L]
        self.scale_mult = scale_mult    # the position and size multiply by the context scale (sub_823C54C8 +1F4..+300)


GAME_BOX = BoxRule()


def find_record(layout, key):
    """The record index named by KEY: an index, `id:N`, or a name; None when none."""
    recs = layout['records']
    key = str(key)
    if key.startswith('id:'):
        return next((r['index'] for r in recs if r['id'] == int(key[3:])), None)
    if key.lstrip('-').isdigit():
        i = int(key)
        return i if 0 <= i < len(recs) else None
    return next((r['index'] for r in recs if r['name'] == key), None)


def leaf_box(el, ctx, rule):
    """(x0, y0, x1, y1) screen pixels of a leaf element in the context (x, y, sx, sy)."""
    x, y, sx, sy = ctx
    if not rule.scale_mult:
        sx = sy = 1.0
    px, py_ = x + el['x'] * sx, y + el['y'] * sy
    w, h = el['w'] * el['sx'] * sx, el['h'] * el['sy'] * sy
    x0, y0 = (px, py_) if el['anchor'] == 0 else (px - w / 2, py_ - h / 2)
    k = rule.to_screen
    return (x0 * k, y0 * k, (x0 + w) * k, (y0 + h) * k)


def walk(layout, rec, rule=GAME_BOX, at=(0.0, 0.0)):
    """Rows for every element drawn under record index REC: dicts record / index / kind / box / name / text."""
    rows = []
    recs, groups, els = layout['records'], layout['groups'], layout['elements']
    tail = layout['tail']

    def enter(ri, ctx, path):
        if len(path) > MAX_DEPTH or ri in path:
            return
        g = recs[ri]['group']
        if not (0 <= g < len(groups)):
            return
        grp = groups[g]
        for el in els[grp['first']:grp['first'] + grp['count']]:
            link = el['link']
            kind = recs[link]['kind'] if 0 <= link < len(recs) else None
            x, y, sx, sy = ctx
            if not rule.scale_mult:
                sx = sy = 1.0
            nm = el['name'] + ('|' + el['name2'] if el['name2'] else '')
            text = None
            if kind == KIND_TEXT and 0 <= el['+64'] < len(tail) and tail[el['+64']]:
                text = tail[el['+64']]
            if kind == KIND_GROUP:
                nx, ny = x + el['x'] * sx, y + el['y'] * sy
                k = rule.to_screen
                rows.append({'record': ri, 'index': el['index'], 'kind': kind, 'box': (nx * k, ny * k, nx * k, ny * k),
                             'name': nm, 'text': None})
                enter(link, (nx, ny, ctx[2] * el['sx'], ctx[3] * el['sy']), path + [ri])
                continue
            box = leaf_box(el, ctx, rule)
            if kind == KIND_TEXT:
                box = (box[0], box[1], box[2], box[1])
            rows.append({'record': ri, 'index': el['index'], 'kind': kind, 'box': box, 'name': nm, 'text': text})

    enter(rec, (float(at[0]), float(at[1]), 1.0, 1.0), [])
    return rows


def header(leaf, layout, rec, rule, at):
    r = layout['records'][rec]
    return ('# %s record %d (id %d kind %d group %d %s), node +80/+84 = %g %g: screen pixels = layout units x %g '
            '[L: 640 x 360 layout on the 1280 x 720 screen, S67 screenshots agree within 1-4 px]; '
            'columns: record element kind x0 y0 x1 y1 name [text id]' % (leaf, rec, r['id'], r['kind'], r['group'], r['name'],
                                                                        at[0], at[1], rule.to_screen))


def format_row(r):
    b = r['box']
    return '%d %d %s %.1f %.1f %.1f %.1f %s%s' % (r['record'], r['index'], '?' if r['kind'] is None else r['kind'], b[0], b[1],
                                                  b[2], b[3], r['name'], '' if r['text'] is None else ' text %d' % r['text'])


def load(leaf, pac):
    """The decoded layout of LEAF (a pac leaf path of PAC, or a raw file path)."""
    if os.path.isfile(leaf):
        return Y.parse(open(leaf, 'rb').read())
    for name, dec in Y.pac_leaves(pac):
        if name == leaf:
            return Y.parse(dec)
    raise SystemExit('no YXMLBIN leaf %s in %s' % (leaf, pac))


def run(leaf, key, pac='menu/MnLayHD.pac', at=(0.0, 0.0), as_json=False, out=sys.stdout):
    lay = load(leaf, pac)
    rec = find_record(lay, key)
    if rec is None:
        raise SystemExit('no record %s in %s (%d records)' % (key, leaf, len(lay['records'])))
    rows = walk(lay, rec, GAME_BOX, at)
    if as_json:
        out.write(json.dumps({'leaf': leaf, 'record': rec, 'rows': rows}) + '\n')
    else:
        out.write(header(leaf, lay, rec, GAME_BOX, at) + '\n')
        for r in rows:
            out.write(format_row(r) + '\n')
    return 0
