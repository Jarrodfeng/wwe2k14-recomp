r"""S111 YXMLSLOTS: each panel row's SLOT box of a panel-layout table entry, by the game's own draw arithmetic (read-only).

    py -I tools\menus\yxmlbin.py --slots ENTRY [--pac PAC] [--leaf LEAF] [--json]

    ENTRY   the panel-layout table entry, 0..16 (the table at 0x82036A10, 156 bytes per entry; the player's own image,
            out\harness\index\image.bin, read locally and never committed)
    --leaf  the layout leaf (default p13/7000 of menu/MnLayHD.pac, the select screen's)

One line per row: `entry panel participant dummy x0 y0 x1 y1` or `entry panel participant dummy no slot`.
Entry layout (LETTERUI claim 6, [C]): 3 head words, then 6 rows of 24 bytes {+0 kind byte (14 = none), +2 side byte (0 left, 1
centre, 2 right), +4 dummy element index (-1 = none), ...}; row k is panel k, whose participant is k.
The box (src\mouse_layout.h SlotBox, the same arithmetic as --boxes; anchor 4 only, the MOUSEGRID review):
- sub_828620B8 writes the panel's place = its dummy element's +4 / +8 into the bar record's +80 / +84; the record is the bar
  table word [0x82038480 + 8 x participant] (a record index: records 119 + k own groups 33 + k); a paired participant's floats
  (+312 / +316) are runtime state and are not added here (0).
- the record's children are its group's elements; the bar is child BarSlotFor(side) (sub_828595C0: left 6, right 7, centre 8;
  src\letter_ui_core.h), a group element: its local position times the scale, its scale multiplied in, then its node's children
  are the pieces; the box is the union of the pieces that are pictures (kinds 3 / 4) with anchor 4.
Not modelled (runtime): hidden flags, the list mode's centre bar 9, the paired offsets.
"""

import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import yxmlbin as Y  # noqa: E402
import yxmlbox as B  # noqa: E402

TABLE = 0x82036A10
ENTRY_SIZE = 156
ENTRIES = 17
HEAD = 12
ROW_SIZE = 24
ROWS = 6
BAR_TABLE = 0x82038480
BAR_STRIDE = 8
IMAGE_BASE = 0x82000000
KIND_PICTURES = (3, 4)
KIND_GROUPS = (9, 10)
ANCHOR_CENTRE = 4
BAR_SLOT = {0: 6, 2: 7, 1: 8}   # sub_828595C0 by side byte (the list mode's 9 is runtime)


def image_path():
    """out\\harness\\index\\image.bin of this checkout, else of the main checkout (a worktree has no out\\)."""
    rel = os.path.join('out', 'harness', 'index', 'image.bin')
    here = os.path.join(Y.REPO, rel)
    if os.path.exists(here):
        return here
    try:
        common = subprocess.check_output(['git', 'rev-parse', '--git-common-dir'], cwd=Y.REPO, text=True).strip()
        main = os.path.join(os.path.dirname(os.path.abspath(os.path.join(Y.REPO, common))), rel)
        if os.path.exists(main):
            return main
    except (OSError, subprocess.CalledProcessError):
        pass
    raise SystemExit('no guest image %s (the player\'s own, built by the harness index)' % rel)


class Image:
    def __init__(self, data):
        self.d = data

    def u32(self, a):
        o = a - IMAGE_BASE
        if o < 0 or o + 4 > len(self.d):
            raise SystemExit('image word 0x%08X out of range' % a)
        return int.from_bytes(self.d[o:o + 4], 'big')

    def s32(self, a):
        v = self.u32(a)
        return v - (1 << 32) if v & 0x80000000 else v

    def u8(self, a):
        return self.d[a - IMAGE_BASE]


def read_rows(img, entry):
    """[{row, kind, side, dummy, record}] of table entry ENTRY, from the image."""
    if not 0 <= entry < ENTRIES:
        raise SystemExit('entry %d: the table has %d entries (0..%d)' % (entry, ENTRIES, ENTRIES - 1))
    base = TABLE + ENTRY_SIZE * entry + HEAD
    out = []
    for k in range(ROWS):
        a = base + ROW_SIZE * k
        out.append({'row': k, 'kind': img.u8(a), 'side': img.u8(a + 2), 'dummy': img.s32(a + 4),
                    'record': img.s32(BAR_TABLE + BAR_STRIDE * k)})
    return out


class SlotRule:
    """The arithmetic; the default IS the game's. A test plants a twin by changing one."""
    def __init__(self, anchor_only=True, scale_mult=True, to_screen=2.0):
        self.anchor_only = anchor_only
        self.scale_mult = scale_mult
        self.to_screen = to_screen


GAME_SLOT = SlotRule()


def slot_box(layout, row, rule=GAME_SLOT):
    """(x0, y0, x1, y1) of the row's slot in screen pixels, or None (no slot / nothing drawn)."""
    recs, groups, els = layout['records'], layout['groups'], layout['elements']
    d = row['dummy']
    if d < 0 or d >= len(els) or row['kind'] == 14 or row['side'] not in BAR_SLOT:
        return None
    r = row['record']
    if not 0 <= r < len(recs) or not 0 <= recs[r]['group'] < len(groups):
        return None
    grp = groups[recs[r]['group']]
    k = BAR_SLOT[row['side']]
    if k >= grp['count']:
        return None
    bar = els[grp['first'] + k]
    link = bar['link']
    if not 0 <= link < len(recs) or recs[link]['kind'] not in KIND_GROUPS or not 0 <= recs[link]['group'] < len(groups):
        return None
    cx, cy = els[d]['x'], els[d]['y']                       # record node +80 / +84 = the dummy's place; scale 1 there
    ctx = (cx + bar['x'], cy + bar['y'], bar['sx'], bar['sy'])
    pg = groups[recs[link]['group']]
    box = None
    for e in els[pg['first']:pg['first'] + pg['count']]:
        lk = e['link']
        kind = recs[lk]['kind'] if 0 <= lk < len(recs) else None
        if kind not in KIND_PICTURES or (rule.anchor_only and e['anchor'] != ANCHOR_CENTRE):
            continue
        x0, y0, x1, y1 = B.leaf_box(e, ctx, B.BoxRule(rule.to_screen, rule.scale_mult))
        box = (x0, y0, x1, y1) if box is None else (min(box[0], x0), min(box[1], y0), max(box[2], x1), max(box[3], y1))
    return box


def lines(layout, entry, rows, rule=GAME_SLOT):
    out = []
    for row in rows:
        b = slot_box(layout, row, rule)
        tail = 'no slot' if b is None else '%.1f %.1f %.1f %.1f' % b
        out.append({'entry': entry, 'panel': row['row'], 'participant': row['row'], 'dummy': row['dummy'], 'box': b,
                    'text': '%d %d %d %d %s' % (entry, row['row'], row['row'], row['dummy'], tail)})
    return out


def run(entry, pac='menu/MnLayHD.pac', leaf='p13/7000', as_json=False, out=sys.stdout, img=None):
    lay = B.load(leaf, pac)
    rows = read_rows(img or Image(open(image_path(), 'rb').read()), entry)
    res = lines(lay, entry, rows)
    if as_json:
        out.write(json.dumps({'leaf': leaf, 'entry': entry, 'rows': res}) + '\n')
    else:
        out.write('# %s panel-layout entry %d: entry panel participant dummy x0 y0 x1 y1 (screen pixels, anchor 4 only; "no slot" '
                  'when the dummy is -1 or the row is kind 14)\n' % (leaf, entry))
        for r in res:
            out.write(r['text'] + '\n')
    return 0
