r"""q layout (S114 LAYOUTSLOTS): the menu layouts the menu system manager holds at RUN TIME, slot by slot, and their elements.

    py tools/q/q.py layout                                   the slot table: slot, word, loader, pac path, pac + leaf, counts
    py tools/q/q.py layout SLOT [--el N [--children] [--depth D]] [--group G [--child C]] [--groups] [--sd] [--json]
    py tools/q/q.py layout --global 0x839294B4+OFF [...]     the same, the slot named by the word the code reads

SLOT = a slot number (17), a word offset (+72), or the PACH name (UM14 / /MLYE/UM14). Answers read the player's own pacs and the image
(out/harness/index/image.bin, for the path strings); nothing from the game is written anywhere. Format page: docs/formats/layout_slots.md.

The rules (each [C] at the address named; docs/research/s114/LAYOUTSLOTS.md has the claim rows):
- The manager M = [0x839294B4] keeps layout slot s (0..31) at M + 4 (s + 1) and its animation object at M + 4 (s + 33)
  (sub_829055E0 / sub_82905488: [(s + 1) << 2], [(s + 33) << 2], s below 32). So [[0x839294B4] + OFF] is slot OFF / 4 - 1.
- One loader per slot builds the layout (class 0x8200F734, sub_823C4528) and hands the reader a pac path with keys 7000 / 7001 / 7002
  (sub_823BE960). Most paths are "/<prefix>/<tag>" (sub_82905250: "/%s/%s" with a language prefix, then "/MLYE/<tag>" when that path
  does not resolve); slots 17..22 come from the {tag, slot} table at 0x8204684C (sub_82907070); slots 12 / 14 pass a whole path,
  slot 13 a numbered path, slot 23 a numbered tag; slot 24 has no loader.
- The parse mode is the loader's r8 (sub_823BE960 -> layout +1304 -> sub_823C59E8 r5 -> sub_823C4618 r4): 0 for every slot but 2 (the
  select screen, mode 1: kind-9 / 10 / 11 instancing appends copies). In mode 0 the arrays are the file's, so an element number of the
  getter sub_823BF6B8 is the file's element order (tools/menus/yxmlbin.py), and the two-level getter sub_823BE9A0(X, g, c) is element c
  of group g = file element groups[g].first + c.
- The getter remaps its number through [X+48] only when [X+40] and [X+48] are both set; this class's methods write them only to 0
  (ctor sub_823C31A0, dtor sub_823C2F88) [L: no other writer found]: the number is the index.
- A negative element link -k names record k of the parent layout X+188, which sub_829055E0 sets to slot 0's layout for every loader
  but slot 0's own (r6 = 1) [record found by index: sub_823BF640 scans by id only when that layout's +40 is set].
Boxes: local x / y / w / h / anchor / scale as the file holds them; `screen` = tools/menus/yxmlbox.py's walk from the kind-11 records
(layout units x 2, runtime offsets 0) [L, as that tool says].
"""
import argparse
import json
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def _repo():
    d = HERE
    for _ in range(12):
        if os.path.isfile(os.path.join(d, 'tools', 'menus', 'yxmlbin.py')):
            return d
        d = os.path.dirname(d)
    return os.path.dirname(os.path.dirname(HERE))


REPO = _repo()
for _p in (os.path.join(REPO, 'tools', 'menus'), os.path.join(REPO, 'tools', 'q'), os.path.join(REPO, 'tools', 'wm30')):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import yxmlbin as Y  # noqa: E402
import yxmlbox as B  # noqa: E402

MANAGER = 0x839294B4
NSLOTS = 32
KEY_LAYOUT = 7000
TABLE_17 = 0x8204684C        # {tag pointer, slot} x 6 read by sub_82907070 (r27 = 0x82046844 + 8 i: tag [r27+8], slot [r27+12])
TABLE_17_N = 6
DEFAULT_PREFIX = 0x8204687C  # "/<prefix>/%s": sub_82905250's fallback format when the language path does not resolve
GROUP_KINDS = (9, 10, 11)    # record kinds that own a group the draw enters (yxmlbin.md: 9 a group to instance, 11 a scene)
PLANT = os.environ.get('WWE_QLAYOUT_PLANT', '')   # selftest twins: slot_off | child_record

# slot -> how its loader names the pac path. Addresses only (the text is read from the image at run time).
#   ('tag', A)            sub_82905250(tag A): "/<prefix>/<tag>"
#   ('tag2', A0, A1)      the loader's r4 == 0 -> A0, else A1
#   ('table',)            the table at TABLE_17
#   ('path', A)           a whole path string at A
#   ('fmt_path', A, ...)  a path format with a run-time number (fallback paths after it)
#   ('fmt_tag', A)        a tag format with a run-time number, then as 'tag'
SLOTS = {
    0: ('sub_82907DD0', ('tag', 0x820468C8)),
    1: ('sub_829081C8', ('tag', 0x820469B4)),
    2: ('sub_829057B0', ('tag2', 0x820468D8, 0x820468D0)),
    3: ('sub_82905AB0', ('tag', 0x820468E8)),
    4: ('sub_82905950', ('tag', 0x820468E0)),
    5: ('sub_82905ED0', ('tag', 0x820468F8)),
    6: ('sub_82906030', ('tag', 0x82046900)),
    7: ('sub_82906190', ('tag', 0x82046908)),
    8: ('sub_829062F0', ('tag', 0x82046910)),
    9: ('sub_82906450', ('tag', 0x82046918)),
    10: ('sub_829065D0', ('tag', 0x82046920)),
    11: ('sub_82906750', ('tag', 0x82046928)),
    12: ('sub_829068B0', ('path', 0x82046930)),
    13: ('sub_82906A00', ('fmt_path', 0x82046954, 0x82046948, 0x8204693C)),
    14: ('sub_82906C38', ('path', 0x82046964)),
    15: ('sub_82906DB0', ('tag', 0x82046970)),
    16: ('sub_82906F10', ('tag', 0x82046978)),
    17: ('sub_82907070', ('table',)), 18: ('sub_82907070', ('table',)), 19: ('sub_82907070', ('table',)),
    20: ('sub_82907070', ('table',)), 21: ('sub_82907070', ('table',)), 22: ('sub_82907070', ('table',)),
    23: ('sub_82908370', ('fmt_tag', 0x820469BC)),
    25: ('sub_82905C10', ('tag', 0x820468F0)),
    26: ('sub_82905D70', ('tag', 0x820468F0)),
    27: ('sub_82907458', ('tag', 0x82046980)),
    28: ('sub_829075B8', ('tag', 0x82046988)),
    29: ('sub_82907718', ('tag', 0x82046990)),
    30: ('sub_82907878', ('tag', 0x82046998)),
    31: ('sub_829079D8', ('tag', 0x820469AC)),
}
MODE1_SLOTS = {2}            # sub_829057B0 passes r8 = 1 (q callargs sub_823BE960 r8: every other loader 0)
NO_PARENT_SLOTS = {0}        # sub_82907DD0 passes r6 = 0 to sub_829055E0 (no parent layout)


class LayoutError(Exception):
    pass


# ------------------------------------------------------------------------------------------------ the manager word <-> slot

def slot_of_offset(off):
    """-> (slot, 'layout' | 'anim') for the word [M + off]"""
    if off % 4:
        raise LayoutError('+%d is not a word of the manager (offsets are multiples of 4)' % off)
    k = off // 4
    if PLANT == 'slot_off':          # twin: the slot without the +1 (sub_829055E0 reads (s + 1) << 2)
        k += 1
    if 1 <= k <= NSLOTS:
        return k - 1, 'layout'
    if 33 <= k <= 32 + NSLOTS:
        return k - 33, 'anim'
    raise LayoutError('+%d is not a layout slot word: slots are +4..+%d (layouts) and +%d..+%d (their animation objects)'
                      % (off, 4 * NSLOTS, 4 * 33, 4 * (32 + NSLOTS)))


def offset_of_slot(s):
    return 4 * (s + 1)


# ------------------------------------------------------------------------------------------------ the image (path strings)

class Image:
    def __init__(self, path=None):
        import qwords
        p = path or qwords.image_path()
        if not p or not os.path.exists(p):
            raise LayoutError('no image.bin (out/harness/index/image.bin): build the code index first')
        self.data = open(p, 'rb').read()
        self.base = 0x82000000

    def u32(self, a):
        o = a - self.base
        if o < 0 or o + 4 > len(self.data):
            raise LayoutError('0x%08X is outside the image' % a)
        return struct.unpack_from('>I', self.data, o)[0]

    def cstr(self, a):
        o = a - self.base
        if o < 0 or o >= len(self.data):
            raise LayoutError('0x%08X is outside the image' % a)
        e = self.data.find(b'\0', o, o + 64)
        if e < 0:
            raise LayoutError('no string at 0x%08X' % a)
        return self.data[o:e].decode('latin-1')


def prefix_path(img, tag):
    """sub_82905250's fallback "/<prefix>/%s" with the tag: the path when the language path does not resolve (English)"""
    return img.cstr(DEFAULT_PREFIX) % tag


def table_17(img):
    """[(slot, tag address)] of the six-entry table sub_82907070 walks"""
    out = []
    for i in range(TABLE_17_N):
        out.append((img.u32(TABLE_17 + 8 * i + 4), img.u32(TABLE_17 + 8 * i)))
    return out


def slot_paths(img, s):
    """-> (loader, [candidate paths in the order the loader tries them], note)"""
    if s not in SLOTS:
        return None, [], 'no loader writes this slot (q callargs sub_829055E0 r4: 26 sites, none for %d)' % s
    loader, how = SLOTS[s]
    kind = how[0]
    if kind == 'tag':
        return loader, [prefix_path(img, img.cstr(how[1]))], ''
    if kind == 'tag2':
        return loader, [prefix_path(img, img.cstr(how[1])), prefix_path(img, img.cstr(how[2]))], \
            'the loader\'s r4 == 0 picks the first, else the second'
    if kind == 'table':
        for slot, tag_addr in table_17(img):
            if slot == s:
                return loader, [prefix_path(img, img.cstr(tag_addr))], 'from the table at 0x%08X' % TABLE_17
        return loader, [], 'slot %d is not in the table at 0x%08X' % (s, TABLE_17)
    if kind == 'path':
        return loader, [img.cstr(how[1])], 'a whole path (no language prefix)'
    if kind == 'fmt_path':
        fmt = img.cstr(how[1])
        cands = [fmt % n for n in range(0, 100)] + [img.cstr(a) for a in how[2:]]
        return loader, cands, 'a numbered path (%s, the number is a run-time value); shown: the first that exists' % fmt
    if kind == 'fmt_tag':
        fmt = img.cstr(how[1])
        return loader, [prefix_path(img, fmt % n) for n in range(0, 10)], \
            'a numbered tag (%s, the number is a run-time value); shown: the first that exists' % fmt
    raise LayoutError('slot %d: unknown path kind %s' % (s, kind))


# ------------------------------------------------------------------------------------------------ the pacs

class Pacs:
    """the menu pacs' PACH directories (vpath -> pac, PACH ordinal, offset) and their 7000 leaves"""

    def __init__(self, sd=False):
        import pac
        import qasset
        self.pac, self.qasset = pac, qasset
        self.names = ['MnLaySD.pac', 'MatchSD.pac'] if sd else ['MnLayHD.pac', 'MatchHD.pac']
        self.data = {}
        self.dirs = {}

    def _load(self, name):
        if name not in self.data:
            path = os.path.join(self.pac.GAME, 'pac', 'menu', name)
            if not os.path.exists(path):
                raise LayoutError('no %s (the player\'s game files: %s)' % (name, os.path.join(self.pac.GAME, 'pac', 'menu')))
            data = self.pac.load(path)
            arc = self.qasset.read_dir(data) if data[:4] in self.qasset.PAC_MAGICS else []
            by_pos = {0x4000 + sec * 0x800: '/%s/%s' % (tag, nm) for tag, nm, sec, _ in arc}
            d = {}
            for k, (pos, _count, _end) in enumerate(self.qasset.pach_positions(data)):
                vp = by_pos.get(pos)
                if vp:
                    d.setdefault(vp.upper(), (k, pos))
            self.data[name], self.dirs[name] = data, d
        return self.data[name], self.dirs[name]

    def find(self, vpath):
        """-> (pac name, PACH ordinal, offset) or None"""
        for name in self.names:
            _, d = self._load(name)
            hit = d.get(vpath.upper())
            if hit:
                return name, hit[0], hit[1]
        return None

    def leaf(self, name, pos):
        data, _ = self._load(name)
        for eid, raw in self.pac.pach(data, pos):
            if eid == KEY_LAYOUT:
                return self.pac.decode(raw)
        raise LayoutError('%s PACH at 0x%X has no entry %d' % (name, pos, KEY_LAYOUT))


def resolve(img, pacs, s):
    """-> dict: slot, offset, loader, paths, path, pac, pach, leaf, note, mode"""
    loader, cands, note = slot_paths(img, s)
    r = {'slot': s, 'offset': offset_of_slot(s), 'anim_offset': 4 * (s + 33), 'loader': loader, 'paths': cands[:3], 'note': note,
         'mode': 1 if s in MODE1_SLOTS else 0, 'parent_slot': None if (s in NO_PARENT_SLOTS or loader is None) else 0,
         'path': None, 'pac': None, 'pach': None, 'leaf': None, '_pos': None}
    for p in cands:
        hit = pacs.find(p)
        if hit:
            r['path'], r['pac'], r['pach'], r['_pos'] = p, hit[0], hit[1], hit[2]
            r['leaf'] = 'p%d/%d' % (hit[1], KEY_LAYOUT)
            break
    return r


def layout_of(pacs, r):
    if r['_pos'] is None:
        raise LayoutError('slot %d: no pac holds %s' % (r['slot'], ' / '.join(r['paths']) or 'a path'))
    return Y.parse(pacs.leaf(r['pac'], r['_pos']))


# ------------------------------------------------------------------------------------------------ elements

def group_element(lay, g, c):
    """sub_823BE9A0(X, g, c) in mode 0: element c of group g (None out of range, as the getter returns 0)"""
    if PLANT == 'child_record':      # twin: g taken as a record index whose group word is used (the record nodes [X+4], not [X+12])
        recs = lay['records']
        if not (0 <= g < len(recs)):
            return None
        g = recs[g]['group']
    groups = lay['groups']
    if not (0 <= g < len(groups)) or not (0 <= c < groups[g]['count']):
        return None
    return groups[g]['first'] + c


def screen_boxes(lay):
    """element index -> (record walked from, box) for every element a kind-11 record's walk reaches (first hit)"""
    out = {}
    for rec in lay['records']:
        if rec['kind'] != 11:
            continue
        try:
            rows = B.walk(lay, rec['index'])
        except (IndexError, KeyError, RecursionError):
            continue
        for row in rows:
            out.setdefault(row['index'], (rec['index'], row['box']))
    return out


def text_id(lay, el):
    tail = lay['tail']
    v = el['+64']
    return tail[v] if 0 < v < len(tail) and tail[v] else None


def children_of(lay, el):
    """-> (record index, group index, [element indices]) when the element links a record that owns a group, else None"""
    link = el['link']
    recs, groups = lay['records'], lay['groups']
    if not (0 <= link < len(recs)) or recs[link]['kind'] not in GROUP_KINDS:
        return None
    g = recs[link]['group']
    if not (0 <= g < len(groups)) or g == el['group']:
        return None
    grp = groups[g]
    return link, g, list(range(grp['first'], grp['first'] + grp['count']))


def element_row(lay, i, boxes, parent=None):
    el = lay['elements'][i]
    recs, groups = lay['records'], lay['groups']
    g = el['group']
    grp = groups[g]
    link = el['link']
    if 0 <= link < len(recs):
        target = {'record': link, 'name': recs[link]['name'], 'kind': recs[link]['kind'], 'id': recs[link]['id']}
    elif link < 0:
        target = {'parent_record': -link}
        if parent is not None and -link < len(parent['records']):
            pr = parent['records'][-link]
            target.update({'name': pr['name'], 'kind': pr['kind']})
    else:
        target = {'record': link, 'name': '?'}
    sb = boxes.get(i)
    ch = children_of(lay, el)
    return {'element': i, 'name': el['name'] + ('|' + el['name2'] if el['name2'] else ''), 'group': g,
            'group_record': grp['record'], 'group_record_name': recs[grp['record']]['name'] if grp['record'] >= 0 else None,
            'child': i - grp['first'], 'link': target, 'text_id': text_id(lay, el) if target.get('kind') == 1 else None,
            'word64': el['+64'], 'x': el['x'], 'y': el['y'], 'w': el['w'], 'h': el['h'], 'sx': el['sx'], 'sy': el['sy'],
            'anchor': el['anchor'], 'screen': list(sb[1]) if sb else None, 'screen_from_record': sb[0] if sb else None,
            'children': {'record': ch[0], 'group': ch[1], 'elements': [ch[2][0], ch[2][-1]], 'count': len(ch[2])} if ch else None}


def fmt_row(r, indent='  '):
    t = r['link']
    if 'parent_record' in t:
        tgt = 'parent layout record %d%s' % (t['parent_record'], (' %s kind %s' % (t.get('name'), t.get('kind'))) if 'name' in t else '')
    else:
        tgt = 'record %s %s kind %s' % (t.get('record'), t.get('name'), t.get('kind'))
    s = '%s#%d %s  group %d child %d  -> %s  xy %.4g %.4g  size %.4g %.4g  scale %.4g %.4g  anchor %d' % (
        indent, r['element'], r['name'], r['group'], r['child'], tgt, r['x'], r['y'], r['w'], r['h'], r['sx'], r['sy'], r['anchor'])
    if r['text_id'] is not None:
        s += '  text %d' % r['text_id']
    if r['screen']:
        b = r['screen']
        s += '  screen %.0f,%.0f..%.0f,%.0f (rec %d)' % (b[0], b[1], b[2], b[3], r['screen_from_record'])
    if r['children']:
        c = r['children']
        s += '  children: group %d = #%d..#%d (%d)' % (c['group'], c['elements'][0], c['elements'][1], c['count'])
    return s


# ------------------------------------------------------------------------------------------------ the verb

def pick_slot(img, word, pacs):
    w = word.strip()
    m = re.fullmatch(r'(?:0x839294B4|g:0x839294B4)?\s*\+\s*(\d+|0x[0-9A-Fa-f]+)', w, re.I)
    if m:
        s, what = slot_of_offset(int(m.group(1), 0))
        return s, what
    if w.isdigit():
        s = int(w)
        if not (0 <= s < NSLOTS):
            raise LayoutError('slot %d: slots are 0..%d' % (s, NSLOTS - 1))
        return s, 'layout'
    name = w.strip('/').split('/')[-1].upper()
    for s in range(NSLOTS):
        _, cands, _ = slot_paths(img, s)
        if any(c.strip('/').split('/')[-1].upper() == name for c in cands[:3]):
            return s, 'layout'
    raise LayoutError('%s: not a slot number, +OFFSET or a slot\'s PACH name (q layout lists them)' % word)


def slot_table(img, pacs, as_json, out):
    rows = []
    for s in range(NSLOTS):
        r = resolve(img, pacs, s)
        if r['_pos'] is not None:
            lay = layout_of(pacs, r)
            r['counts'] = lay['counts']
        rows.append(r)
    if as_json:
        out.write(json.dumps([{k: v for k, v in r.items() if not k.startswith('_')} for r in rows]) + '\n')
        return 0
    out.write('# the menu system manager M = [0x%08X]: layout slot s at M + 4(s + 1), its animation object at M + 4(s + 33) '
              '(sub_829055E0); pacs %s\n' % (MANAGER, ' / '.join(pacs.names)))
    for r in rows:
        if r['loader'] is None:
            out.write('slot %2d  +%-3d  -              %s\n' % (r['slot'], r['offset'], r['note']))
            continue
        where = '%s %s' % (r['pac'], r['leaf']) if r['leaf'] else 'NOT FOUND (%s)' % ' / '.join(r['paths'])
        cnt = r.get('counts')
        extra = ' %d records, %d elements, %d groups' % (cnt['records'], cnt['elements'], cnt['groups']) if cnt else ''
        mode = '  MODE 1 (instancing: numbers past the file\'s are copies)' if r['mode'] else ''
        out.write('slot %2d  +%-3d  %s  %-12s %s:%s%s%s\n' % (r['slot'], r['offset'], r['loader'], r['path'] or '-', where, extra, mode,
                                                         ('  [' + r['note'] + ']') if r['note'] else ''))
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(prog='q layout', description=__doc__.split('\n')[0])
    ap.add_argument('slot', nargs='?')
    ap.add_argument('--global', dest='glob', help='0x839294B4+OFF: the slot the code reads at [[0x839294B4] + OFF]')
    ap.add_argument('--el', type=int, action='append', help='an element number (sub_823BF6B8\'s; repeat for several)')
    ap.add_argument('--children', action='store_true', help='with --el: the linked group\'s elements')
    ap.add_argument('--depth', type=int, default=1, help='--children levels (default 1)')
    ap.add_argument('--group', type=int, help='a group (sub_823BE9A0\'s first index): its elements with their child index')
    ap.add_argument('--child', type=int, help='with --group: one child (sub_823BE9A0(X, group, child))')
    ap.add_argument('--groups', action='store_true', help='every group of the layout (default when no --el / --group)')
    ap.add_argument('--sd', action='store_true', help='the SD pacs (MnLaySD / MatchSD) instead of HD')
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    out = sys.stdout
    img = Image()
    pacs = Pacs(a.sd)
    word = a.glob or a.slot
    if not word:
        return slot_table(img, pacs, a.json, out)
    s, what = pick_slot(img, word, pacs)
    r = resolve(img, pacs, s)
    if what == 'anim':
        out.write('+%d is slot %d\'s ANIMATION object (sub_823E4F10, M + 4(s + 33)), not a layout; its layout is +%d\n'
                  % (r['anim_offset'], s, r['offset']))
    lay = layout_of(pacs, r)
    parent = None
    if r['parent_slot'] is not None:
        pr = resolve(img, pacs, r['parent_slot'])
        if pr['_pos'] is not None:
            parent = layout_of(pacs, pr)
    boxes = screen_boxes(lay)
    res = {k: v for k, v in r.items() if not k.startswith('_')}
    res['counts'] = lay['counts']
    c = lay['counts']
    if not a.json:
        out.write('slot %d = [[0x%08X] + %d]  loader %s  path %s  %s %s  mode %d  parent layout: %s\n'
                  % (s, MANAGER, r['offset'], r['loader'], r['path'], r['pac'], r['leaf'], r['mode'],
                     'slot %d' % r['parent_slot'] if r['parent_slot'] is not None else 'none'))
        out.write('  %d records, %d elements, %d groups, %d tail words%s\n' % (c['records'], c['elements'], c['groups'], c['tail'],
                                                                              ('  [' + r['note'] + ']') if r['note'] else ''))
        if r['mode']:
            out.write('  NOTE parse mode 1 (sub_829057B0 r8 = 1): sub_823C4618 instances kind-9 / 10 / 11 groups and appends the copies; '
                      'the file\'s own element numbers hold, copies (past %d) are not modelled here\n' % (c['elements'] - 1))
    n = c['elements']
    if a.el:
        rows = []
        for i in a.el:
            if not (0 <= i < n):
                raise LayoutError('element %d: the layout has %d (sub_823BF6B8 returns 0 past [X+24])' % (i, n))
            row = element_row(lay, i, boxes, parent)
            if a.children:
                row['child_rows'] = []

                def add(k, depth):
                    ch = children_of(lay, lay['elements'][k])
                    if not ch or depth > a.depth:
                        return
                    for j in ch[2]:
                        cr = element_row(lay, j, boxes, parent)
                        cr['level'] = depth
                        row['child_rows'].append(cr)
                        add(j, depth + 1)
                add(i, 1)
            rows.append(row)
        res['elements'] = rows
        if not a.json:
            for row in rows:
                out.write(fmt_row(row) + '\n')
                for cr in row.get('child_rows', []):
                    out.write(fmt_row(cr, '  ' + '    ' * cr['level']) + '\n')
    elif a.group is not None:
        g = a.group
        groups = lay['groups']
        if a.child is not None:
            i = group_element(lay, g, a.child)
            if i is None:
                raise LayoutError('sub_823BE9A0(X, %d, %d) returns 0: group %d %s' % (
                    g, a.child, g, 'has %d children' % groups[g]['count'] if 0 <= g < len(groups) else 'does not exist (%d groups)' % len(groups)))
            idx = [i]
        else:
            if not (0 <= g < len(groups)):
                raise LayoutError('group %d: the layout has %d groups' % (g, len(groups)))
            idx = list(range(groups[g]['first'], groups[g]['first'] + groups[g]['count']))
        rows = [element_row(lay, i, boxes, parent) for i in idx]
        res['elements'] = rows
        if not a.json:
            gr = groups[g]
            out.write('  group %d (record %d %s): elements #%d..#%d; sub_823BE9A0(X, %d, c) = #%d + c\n'
                      % (g, gr['record'], lay['records'][gr['record']]['name'] if gr['record'] >= 0 else '-', gr['first'],
                         gr['first'] + gr['count'] - 1, g, gr['first']))
            for row in rows:
                out.write(fmt_row(row) + '\n')
    else:
        res['groups'] = []
        for gr in lay['groups']:
            nm = lay['records'][gr['record']]['name'] if gr['record'] >= 0 else '-'
            res['groups'].append({'group': gr['index'], 'record': gr['record'], 'name': nm, 'first': gr['first'], 'count': gr['count']})
            if not a.json:
                out.write('  group %3d  #%d..#%d (%d)  record %d %s\n' % (gr['index'], gr['first'], gr['first'] + gr['count'] - 1,
                                                                       gr['count'], gr['record'], nm))
        if not a.json:
            out.write('  (--el N [--children] for an element; --group G [--child C] for sub_823BE9A0\'s numbering)\n')
    if a.json:
        out.write(json.dumps(res) + '\n')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except LayoutError as ex:
        sys.stderr.write('q layout: %s\n' % ex)
        sys.exit(2)
