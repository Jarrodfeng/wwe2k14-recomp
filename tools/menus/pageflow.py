r"""S111 PAGEFLOW: trace one press on a UIPR layout page the way the game's page code does (read-only, 0 game runs).

    py -I tools\menus\pageflow.py --pac menu/MnUIHD.pac --leaf p2/0 --page 0 --press B
    py -I tools\menus\pageflow.py --pac menu/MnUIHD.pac --leaf p3/0 --page MatchUp --press A --item 0
    options: --press A|B|LB|RB|L<n> (a comma list follows the chain: B,B; L<n> = logical button n of sub_82B44F40)
             --item N (the selected item for an accept, default 0)
             --open PAGE (the page the layout was opened on; default: the first page with a real parent)
             --no-entry (the page was not entered through a request: no return link)
             --assume KEY=VAL (unset = printed as a condition):
                 s1684   session +1684 (Environment's leave-confirmed flag; default 0: its enter clears it)
                 s16738  sub_82B16738's result (the WinCondition gate)
                 changed 1 = the Environment rules changed (sub_82B0F6E0 / sub_82B0CE00), so B asks 51121 first
                 yes     the answer to 51121 (1 = YES)
             --json

Given a layout page and a press, the tool prints the steps in the order the game takes them, each with the frame slot it
calls (docs\systems\menu_ui.md section 6) or the function that decides, a mark [C] (read off a listing in the notes) /
[L] (likely) / [U] (unknown) and, for a frame slot, whether the doc's frame-contract table agrees ([doc ok] /
[doc MISMATCH ...]). The path line carries the weakest mark of the steps that decided it.

The rules (docs\research\s111\MC_SEQ.md Q2, docs\research\s111\M100_W3A.md Q5, menu_ui.md 3-6):
  0. The press: pad -> press word bit of the page's input object (A 0x10, B 0x20, LB 0x100, RB 0x200: [L] which pad
     button is which bit, menus.md 5.3 / Open 15); logical button i -> bit by sub_82B44F40 (0..3 -> 0x10..0x80, 12 / 13 ->
     0x100 / 0x200).
  1. Each running update (sub_82B4AB60) runs the page's command records first (page slot 6 sub_82B584F8, 0x82B4B1FC), then
     the page input (sub_82B4A858, 0x82B4B204).
     - Records: 32 bytes (record +44 count, +192 list): +0 cond, +4 opcode, +12 operand count, +16 operands {type, value}. A
       record runs when cond is out of range or record [cond]'s result is nonzero; the opcode's handler comes from the
       39-entry table 0x820664F0. Opcode 6 (sub_82B56F10) tests logical button op0: in the accept / back mask it reports the
       page's +64 / +60 words (not the press), 8..11 a stick range, else the raw press. Opcode 118 (sub_82B57E50) builds an
       event (name: op1 / op2 / op4 by op0 = 0 / 1 / 2) and calls page slot 38 sub_82B55968 -> frame slot 32.
     - Page input (only on the layout's current page, sub_82B46F38; not for kind 4 / 5 / 6): logical button in the accept
       mask (page+636 = record +72) -> sub_82B4A640 -> sub_82B4A2E8; in the back mask (+640 = record +76) -> sub_82B4A458;
       the tab masks (+648 / +652 = record +84 / +88) -> tab change; else the list widget sub_82B49A70.
  2. The back path sub_82B4A458: page slot 16 = frame slot 13 (the back gate) first; 0 refuses. Then the leave check
     sub_82B49028; 0 stops the back too (+0x54). It is 0 when record +112 == 0 and the parent is -1, or when the parent
     equals record +116 and that page has +112 == 0 and parent -1, or for kind 8 when sub_82B46B08 finds the selected item;
     else 1.
  3. The target: the page's return link (+836 != 0: page index +840 / item +844, set at open by sub_82B44230 ->
     sub_82B44B98 for a page whose parent is -1, from layout +152 / +156 = the requester's node and selected item); the node
     number is used as the page index as it is. Else sub_82B55DF8 takes record +36 / +40 of the parent page when that page's
     kind is 3, else of the page itself.
  4. The request out: sub_82B443A0 tests every page with sub_82B486A8 against the current and the target page: both 1 ->
     the +56 path (sub_82289200), else +828 (sub_82B44B88). +828: page slot 8 sub_82B58390 looks for an opcode-101 record
     with op0 == page+60 (0 on a back); none -> the plain close through page+48: frame slot 6, state 5 (slots 10, 3), state
     6 (slot 4) -> sub_82B44E58. sub_82B44E58 posts sub_82B43B90 (page+60 == 0: layout +152 / +156 = -1) or sub_82B43BD0
     (page+60 set: +152 / +156 = node, selected item). The target opens (sub_82B44230): slots 1, 2, then 5, then 7.
  5. A target that is a root page (record +16 == 1) leaves the layout: record +152 == 1 replays the saved return
     (sub_82B44548), else the record's cross-layout link +144 / +148.
  6. Accept (A in the accept mask): frame slot 12 (accept gate), slot 24 (item allowed), then the item's target page.
  7. The MatchCreator frames (Environment / WinCondition / Rules) take CB_InputCancel in frame slot 32 and issue the back
     themselves: Environment sets session +1700 (at once, or after YES to 51121), its update sub_82B185C0 sets +1684 = 1 and
     calls sub_82B13E70 -> sub_82B4A458 [C]; WinCondition / Rules set +1700 or post 51121 [C], their update's back [L].
Layout data comes from the player's own pac through uipr.Layout; nothing of the game is stored here.
"""
import argparse
import json
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import uipr  # noqa: E402

DOC = os.path.join(REPO, 'docs', 'systems', 'menu_ui.md')

# frame slot -> (page slot, the function that calls it): the expectations the doc table is compared with (menu_ui.md 6).
SLOTS = {
    1: (9, 'sub_82B4AB60'), 2: (10, 'sub_82B4AB60'), 3: (11, 'sub_82B4AB60'), 4: (12, 'sub_82B4AB60'),
    5: (13, 'sub_82B498B8'), 6: (14, 'sub_82B48950'), 7: (26, 'sub_82B4AB60'), 10: (27, 'sub_82B4AB60'),
    11: (28, 'sub_82B49188'), 12: (15, 'sub_82B4A2E8'), 13: (16, 'sub_82B4A458'), 18: (21, 'sub_82B4A858'),
    21: (24, 'sub_82B489A0'), 22: (25, 'sub_82B49990'), 24: (30, 'sub_82B468F0'), 32: (38, 'sub_82B57E50'),
}

# Logical buttons (sub_82B44F40, jump table 0x82B44F60): name -> (index, press-word bit). Which pad button sets which bit is [L].
PRESS = {'A': (0, 0x10), 'B': (1, 0x20), 'LB': (12, 0x100), 'RB': (13, 0x200)}

# The {opcode, handler} table 0x820664F0 (39 entries), the handlers the command records run.
OPCODES = {0: 'sub_82805270', 1: 'sub_833AF3A0', 2: 'sub_82B56D70', 3: 'sub_82B56DB8', 4: 'sub_82B56E50', 5: 'sub_82B56EC0',
           6: 'sub_82B56F10', 7: 'sub_82B57198', 8: 'sub_82B57208', 9: 'sub_82B57268', 10: 'sub_82B572C8', 11: 'sub_82B57328',
           12: 'sub_82B573E0', 13: 'sub_82B574F0', 14: 'sub_82B57580', 100: 'sub_82B57600', 101: 'sub_82B576B8',
           102: 'sub_82B57728', 103: 'sub_82B577D8', 104: 'sub_82B57860', 105: 'sub_82B57908', 106: 'sub_82B579B0',
           107: 'sub_82B57A58', 108: 'sub_82B57B00', 109: 'sub_82B57B78', 110: 'sub_82B57BC8', 111: 'sub_82B57C80',
           112: 'sub_82B57CA8', 113: 'sub_82B57CC0', 114: 'sub_82B57CD8', 115: 'sub_82B57D38', 116: 'sub_8293A178',
           117: 'sub_82B57DE8', 118: 'sub_82B57E50', 119: 'sub_82B57FD0', 120: 'sub_82B58080', 121: 'sub_82B581D0',
           122: 'sub_82B58400', 123: 'sub_82B58250'}

# The back gate (frame slot 13) per page class (the options factory constructor), MC_SEQ Q2 step 1.
BACK_GATE = {
    'sub_82B15518': ('MatchCreator_Rules', 'returns the constant 1', None),
    'sub_82B17CF0': ('MatchCreator_Environment', 'returns 1, or [[0x8392985C]+1684] when a session exists', 's1684'),
    'sub_82B16AE0': ('MatchCreator_WinCondition',
                     'returns 0 (refused, with sub_82B0D6E0(S, 3) and sub_82B14050) when sub_82B16738 returns 0 and +404 / +28 are 0 '
                     '(with a session), else 1', 's16738'),
    'sub_82B07FC0': ('MatchCreator_Observer', 'the frame base default, returns 1', None),
}
# ctor -> vtable (ctor stores it at +0), back gate (slot 13), event handler (slot 32).
CLASS_GATE = {'sub_82B152A0': 'sub_82B15518', 'sub_82B17A00': 'sub_82B17CF0', 'sub_82B16418': 'sub_82B16AE0',
              'sub_82B192D8': 'sub_82B07FC0'}
CLASS_VT = {'sub_82B152A0': 0x82062AF0, 'sub_82B17A00': 0x82062C80, 'sub_82B16418': 0x82062B78, 'sub_82B192D8': 0x82062D08}
SLOT32 = {'sub_82B17A00': 'sub_82B18E00', 'sub_82B16418': 'sub_82B176A0', 'sub_82B152A0': 'sub_82B16168',
          'sub_82B192D8': None}  # the Observer's slot 32 is the empty stub sub_82A2CB80
ENV_CTOR, OBS_CTOR = 'sub_82B17A00', 'sub_82B192D8'
# Frame slot 5 (the page became current) where the notes read it.
ENTER = {OBS_CTOR: 'sub_82B19820 -> sub_82B19660: builds the session if none (sub_82B0D818); session +44 == 0 (first entry) '
                   'state 1 (builds the +44 object, sub_82B0D890); on a return +44 != 0, state 2 (rules changed, save due: '
                   'sub_82B0F6E0 == 1, +1676 == 1, +8 == 1, +32 == 0) or state 3',
         ENV_CTOR: 'sub_82B19278 -> sub_82B190B0: clears session +1684 (the leave-confirmed flag), so the layout back is '
                   'refused until the page confirms the leave'}
# MatchUp mode 2: the accepted item's name -> bit (menus.md section 7 mode 2).
MATCHUP_BITS = {'Play': (1, 'exit 1 (finalize sub_829263B0 outside Universe)'), 'MatchCreator': (2, 'no action in sub_8286A788'),
                'Arena': (4, 'ctl+8 = 4, +44 = 0'), 'ChangeRR': (8, 'no action in sub_8286A788'),
                'Simulate': (16, 'Universe +44 = 3, else mode 21 when ctl+456 != 0'), 'Save': (32, 'Universe +44 = 4')}
RANK = {'C': 0, 'L': 1, 'U': 2}


def doc_table(text=None):
    """The frame-contract table of menu_ui.md section 6: {frame slot: (page slot, called from, meaning)}."""
    if text is None:
        text = open(DOC, encoding='utf-8').read()
    a = text.find('## 6.')
    if a < 0:
        return {}
    b = text.find('## 7.', a)
    out = {}
    for line in text[a:b if b > 0 else len(text)].splitlines():
        m = re.match(r'^\|\s*\**([\d,. ]+?)\**\s*\|\s*\**([\d,. ]+?)\**\s*\|(.*?)\|(.*?)\|(.*?)\|', line)
        if not m:
            continue

        def ints(s):
            r = re.match(r'^(\d+)\.\.(\d+)$', s.strip())
            if r:
                return list(range(int(r.group(1)), int(r.group(2)) + 1))
            return [int(x) for x in re.findall(r'\d+', s)]
        fs, ps = ints(m.group(1)), ints(m.group(2))
        for i, f in enumerate(fs):
            out[f] = (ps[i] if i < len(ps) else None, m.group(3), m.group(4).replace('*', '').strip())
    return out


def doc_check(slot, table):
    """[doc ok] / [doc MISMATCH ...] for a frame slot the trace cites, against the doc's table."""
    ps, caller = SLOTS[slot]
    row = table.get(slot)
    if row is None:
        return '[doc MISMATCH: no row for frame slot %d]' % slot
    bad = []
    if row[0] != ps:
        bad.append('page slot %s != %d' % (row[0], ps))
    if caller not in row[1]:
        bad.append('called from %r lacks %s' % (row[1].strip(), caller))
    return '[doc ok: %s]' % row[2] if not bad else '[doc MISMATCH: %s]' % '; '.join(bad)


# Defaults for a hand-built page (the selftest): A accepts, B backs, no command records.
PAGE_DEFAULTS = {'accept_mask': 0x1, 'back_mask': 0x2, 'tab_left_mask': 0, 'tab_right_mask': 0, 'commands': [],
                 'r628': 0, 'r632': 0, 'rec112': 1, 'rec116': -1, 'parent_item': 0, 'link_152': 0, 'link_layout': -1,
                 'link_page': -1, 'link_flag': 0}


class Flow:
    """A layout as the tracer needs it: pages (dicts) with name, class, kind, root, parent, node, items, masks, command
    records, rec112, rec116, +64 / +68 (page +628 / +632) and the root link words. Built from a uipr.Layout (adapt) or by
    hand (the selftest)."""

    def __init__(self, pages, name='layout'):
        for p in pages:
            for k, v in PAGE_DEFAULTS.items():
                p.setdefault(k, v)
            for it in p['items']:
                it.setdefault('w36', 0)
        self.pages = pages
        self.name = name

    def page(self, i):
        return self.pages[i] if isinstance(i, int) and 0 <= i < len(self.pages) else None

    def find(self, ref):
        if isinstance(ref, int) or str(ref).lstrip('-').isdigit():
            i = int(ref)
            return i if 0 <= i < len(self.pages) else None
        for p in self.pages:
            if p['name'] == ref:
                return p['index']
        hits = [p['index'] for p in self.pages if p['name'] and ref in p['name']]
        return hits[0] if hits else None


def adapt(lay):
    b = lay.body

    def s32(o):
        return struct.unpack_from('>i', b, o)[0]
    pages = []
    for p in lay.pages:
        d = dict(p)
        at = p['at']
        d['rec112'], d['rec116'] = s32(at + 112), s32(at + 116)
        d['r628'], d['r632'] = s32(at + 64), s32(at + 68)
        d['accept_mask'], d['back_mask'] = s32(at + 72) & 0xFFFFFFFF, s32(at + 76) & 0xFFFFFFFF
        d['tab_left_mask'], d['tab_right_mask'] = s32(at + 84) & 0xFFFFFFFF, s32(at + 88) & 0xFFFFFFFF
        d['items'] = [dict({k: it[k] for k in ('index', 'name', 'target_page', 'hidden')},
                           w36=struct.unpack_from('>H', b, it['at'] + 36)[0]) for it in p['items']]
        cmds = []
        n, ca = p['word_count'], p['w192']
        if n > 0 and ca and ca + 32 * n <= len(b):
            for k in range(n):
                r = ca + 32 * k
                nops, ob = s32(r + 12), struct.unpack_from('>I', b, r + 16)[0]
                ops = []
                if ob and 0 < nops <= 16 and ob + 8 * nops <= len(b):
                    for j in range(nops):
                        t, v = s32(ob + 8 * j), s32(ob + 8 * j + 4)
                        ops.append((t, v, lay.name(v) if t == 4 else None))
                cmds.append({'cond': s32(r), 'opcode': s32(r + 4), 'operands': ops})
        d['commands'] = cmds
        pages.append(d)
    return Flow(pages)


def ctor_of(p):
    """The page class's constructor: the options factory table by node name (uipr.OPTIONS)."""
    c = uipr.OPTIONS.get(p['name'] or '')
    return re.sub(r'\(.*', '', c) if c else None


def visible_items(p):
    """sub_82B45CE8: the page's items, hidden ones (+32 bit 0) skipped except on kind 2 pages."""
    return [it for it in p['items'] if p['kind'] == 2 or not it['hidden']]


def kept(flow, p, ti):
    """sub_82B486A8(page p, page index ti): (value or None, mark, why)."""
    t = flow.page(ti)
    if ti == p['node']:
        return 1, 'C', 'the page index %d equals the page\'s node' % ti
    if p['root'] in (1, 2):
        return 0, 'C', 'root %d' % p['root']
    if p['kind'] == 4:
        return 0, 'C', 'kind 4'
    if t is None:
        return 0, 'C', 'no page %s' % ti
    if t['r628'] < 0 or p['r628'] < 0:
        return 0, 'C', '+628 < 0 (page %d: %d, page %d: %d)' % (ti, t['r628'], p['index'], p['r628'])
    band = p['r628'] <= t['r628'] <= p['r632']
    if p['parent_page'] == -1 and all(it['target_page'] == -1 for it in visible_items(p)):
        return int(band), 'C', 'parent -1 and no item target (sub_82B48628): +628 band %d..%d holds %d: %s' % (
            p['r628'], p['r632'], t['r628'], band)
    if t['kind'] == 3 and ti == p['parent_page']:
        return 1, 'C', 'the target is the page\'s kind 3 parent'
    tp = flow.page(t['parent_page'])
    if p['parent_page'] == t['parent_page'] and tp is not None and tp['kind'] == 3:
        return 1, 'C', 'a sibling under a kind 3 page'
    if p['parent_page'] == t['node'] and any(it['target_page'] == p['node'] and it['w36'] & 1 for it in visible_items(t)):
        return 1, 'C', 'the target\'s item to this page has +36 bit 0'
    if p['r628'] == p['r632']:
        return 0, 'C', '+628 == +632 (%d)' % p['r628']
    x, anc = ti, False
    for _ in range(1000):
        px = flow.page(x)
        if px is None:
            break
        if px is p:
            anc = True
            break
        x = px['parent_page']
    if anc:
        return int(band), 'C', 'the page is an ancestor of the target; +628 band %s' % band
    if band and ti < 320:
        return None, 'U', 'the run-time bit page+872[%d] decides (not in the file)' % ti
    return 0, 'C', 'not an ancestor of the target and outside the +628 band'


def leave_check(flow, p):
    """sub_82B49028: (value or None, why)."""
    if p['rec112'] == 0 and p['parent_page'] == -1:
        return 0, 'record +112 == 0 and parent -1'
    if p['parent_page'] == p['rec116']:
        q = flow.page(p['rec116'])
        if q is not None and q['rec112'] == 0 and q['parent_page'] == -1:
            return 0, 'parent == +116 = page %d with +112 == 0 and parent -1' % p['rec116']
    if p['kind'] == 8:
        return None, 'kind 8: 0 when sub_82B46B08 finds the selected item (run time)'
    return 1, 'record +112 = %d, parent %d, +116 = %d, kind %d' % (p['rec112'], p['parent_page'], p['rec116'], p['kind'])


class Trace:
    def __init__(self, flow, table, assume):
        self.flow, self.table, self.assume = flow, table, assume
        self.steps = []
        self.root_exit = None
        self.weak = 'C'

    def say(self, text, mark='C', slot=None, decides=False):
        if slot is not None:
            text += ' ' + doc_check(slot, self.table)
        self.steps.append({'mark': mark, 'text': text, 'slot': slot, 'decides': decides})
        if decides and RANK[mark] > RANK[self.weak]:
            self.weak = mark

    # --- the press -----------------------------------------------------------------------------------------------
    def press(self, cur, st, lg, item_i):
        flow = self.flow
        p = flow.pages[cur]
        frame_back = self.commands(p, lg)
        route = self.page_input(p, lg)
        if route == 'accept':
            return self.accept(cur, st, item_i)
        if route == 'back':
            return self.back_path(cur, st, via='layout')
        if frame_back is not None:
            return frame_back(cur, st)
        self.say('no page change: the page stays', 'C' if route == 'list' else 'U', decides=True)
        return cur

    def commands(self, p, lg):
        """The page's command records on the update that sees the press; returns the frame's back, if one is issued."""
        cmds = p['commands']
        self.say('page slot 6 sub_82B584F8 runs %d command record(s) of page %d (sub_82B4AB60 0x82B4B1FC, before the page '
                 'input)' % (len(cmds), p['index']), 'C')
        fired, out = [], None
        for k, c in enumerate(cmds):
            cond = c['cond']
            by = fired[cond] if 0 <= cond < len(cmds) else None
            if 0 <= cond < len(cmds) and not by:
                fired.append(False)
                continue
            op, ops = c['opcode'], c['operands']
            if op == 6:
                v = ops[0][1] if ops else None
                if v is None:
                    fired.append(None)
                    self.say('  record %d opcode 6 without operands [U]' % k, 'U')
                elif (p['accept_mask'] >> v) & 1 or (p['back_mask'] >> v) & 1:
                    fired.append(False)
                    if v == lg:
                        self.say('  record %d opcode 6 sub_82B56F10 on logical %d: in a page mask, so it reports page +64 / +60 '
                                 '(not the press) [U: run-time words]' % (k, v), 'U')
                elif 8 <= v <= 11:
                    fired.append(False)
                elif v == lg:
                    fired.append(True)
                    self.say('  record %d opcode 6 sub_82B56F10 on logical %d: in neither page mask, the raw press '
                             '(sub_82B44F40) = 1 [C; L: page slot 5 / slot 39 (frame slot 33) and sub_82B44BB0 pass while '
                             'the page runs, +56 != 1]' % (k, v), 'L')
                else:
                    fired.append(False)
                continue
            if by is None and not (0 <= cond < len(cmds)):
                fired.append(None)  # runs every update, not because of this press
                continue
            if op == 118:
                fired.append(None)
                out = self.event(p, k, ops) or out
                continue
            fired.append(None)
            self.say('  record %d (cond %d) opcode %d runs: handler %s not traced [U]' % (
                k, cond, op, OPCODES.get(op, 'not in the table 0x820664F0')), 'U', decides=True)
        return out

    def event(self, p, k, ops):
        sel = ops[0][1] if ops else None
        pick = {0: 1, 1: 2, 2: 4}.get(sel)
        name = ops[pick][2] if pick is not None and pick < len(ops) else None
        ctor = ctor_of(p)
        self.say('  record %d opcode 118 sub_82B57E50: event %s (op0 = %s) -> page slot 38 sub_82B55968 -> frame slot 32' % (
            k, name, sel), 'C', 32)
        if ctor not in SLOT32:
            self.say('  frame slot 32 of class %s: not tabled; what it does with %s [U]' % (ctor or 'unknown', name), 'U',
                     decides=True)
            return None
        h = SLOT32[ctor]
        if h is None:
            self.say('  frame slot 32 of class %s is the empty stub sub_82A2CB80: nothing happens' % ctor, 'C')
            return None
        if name != 'CB_InputCancel':
            self.say('  %s on %s: what the handler does with it is not traced [U]' % (name, h), 'U', decides=True)
            return None
        if ctor == ENV_CTOR:
            return self.env_cancel(h)
        self.say('  %s on CB_InputCancel: sets session +1700 = 1 or posts sub_82B0D6E0(S, 2) (51121) [C, MC_SEQ]' % h, 'C')
        self.say('  the page update issues the back once +1700 is set (read by the shared +1700 pattern only) [L]', 'L',
                 decides=True)
        return lambda cur, st: self.back_path(cur, st, via='frame')

    def env_cancel(self, h):
        changed, yes = self.assume.get('changed'), self.assume.get('yes')
        txt = ('  %s on CB_InputCancel (with a session): session +16 != 0 or the rules unchanged (sub_82B0F6E0 == 0 and '
               'sub_82B0CE00(S, frame+48, 112) == 0) -> +1700 = 1 at once; else it posts sub_82B0D6E0(S, 2) = text 51121 (the '
               'discard-the-changes confirm; 52000 without session +8) and only YES in the update '
               'sub_82B185C0 sets +1700; any other answer -> sub_82B14068, the page stays' % h)
        if changed is None:
            txt += '. CONDITION: with a change, only YES leaves'
        elif changed and yes is not None and not yes:
            self.say(txt + ' (assumed: rules changed, answer NO: the page stays)', 'C', decides=True)
            return lambda cur, st: cur
        else:
            txt += ' (assumed: %s)' % ('no change' if not changed else 'changed, answer YES' if yes else
                                       'changed, answer unset: CONDITION only YES leaves')
        self.say(txt, 'C', decides=True)

        def go(cur, st):
            self.say('the next update sub_82B185C0 sets session +1684 = 1, clears +1700 and calls sub_82B13E70 -> '
                     'sub_82B4A458 (the back)', 'C', decides=True)
            st['s1684_frame'] = 1
            return self.back_path(cur, st, via='frame')
        return go

    def page_input(self, p, lg):
        """sub_82B4A858 on the press: 'accept' / 'back' / 'tab' / 'list' / None."""
        if p['kind'] in (4, 5, 6):
            self.say('page input sub_82B4A858 (0x82B4B204): kind %d skips the masks' % p['kind'], 'C')
            return None
        bit = 1 << lg
        self.say('page input sub_82B4A858 (0x82B4B204; the layout\'s current page, sub_82B46F38): masks accept %#x / back %#x '
                 '(record +72 / +76 = page +636 / +640), tab %#x / %#x; logical %d' % (
                     p['accept_mask'], p['back_mask'], p['tab_left_mask'], p['tab_right_mask'], lg), 'C')
        if p['accept_mask'] & bit:
            self.say('  logical %d is in the accept mask: sub_82B4A640 -> sub_82B4A2E8' % lg, 'C', decides=True)
            return 'accept'
        if p['back_mask'] & bit:
            self.say('  logical %d is in the back mask: sub_82B4A458 (sound 32)' % lg, 'C', decides=True)
            return 'back'
        if (p['tab_left_mask'] | p['tab_right_mask']) & bit:
            self.say('  logical %d is a tab mask: a tab change through the linked tab page (frame slot 18), not traced [U]' % lg,
                     'U', 18, decides=True)
            return 'tab'
        self.say('  logical %d is in no mask: the list widget step sub_82B49A70 (no page change)' % lg, 'C')
        return 'list'

    # --- the back --------------------------------------------------------------------------------------------------
    def back_gate(self, p, st, via):
        ctor = ctor_of(p)
        fn = CLASS_GATE.get(ctor)
        if not fn:
            self.say('frame slot 13 (page slot 16, back gate) of class %s: not tabled, assumed the frame base default '
                     'sub_82B07FC0 (returns 1)' % (ctor or 'unknown (not an options-factory name)'), 'L', 13, decides=True)
            return True
        what, rule, key = BACK_GATE[fn]
        cond, ok, mark = '', True, 'C'
        if key == 's1684':
            if st.pop('s1684_frame', None):
                v, cond = 1, ' Session +1684 = 1: set by sub_82B185C0 just before this back'
            elif 's1684' in self.assume:
                v = self.assume['s1684']
                cond = ' Session +1684 = %d (assumed)' % v
            else:
                v = st.get('s1684', 0)
                cond = ' Session +1684 = 0: the page\'s enter (frame slot 5 sub_82B19278 -> sub_82B190B0) cleared it'
            ok = v != 0
            cond += ' (%s; with no session the gate returns 1)' % ('goes on' if ok else 'REFUSED, the page stays')
        elif key == 's16738':
            v = self.assume.get('s16738')
            cond = ' CONDITION: refused when sub_82B16738 returns 0 and +404 / +28 are 0'
            if v is not None:
                ok = v != 0
                cond += ' (assumed sub_82B16738 = %d: %s)' % (v, 'goes on' if ok else 'REFUSED, the page stays')
        self.say('frame slot 13 (page slot 16, back gate) %s: %s.%s' % (fn, rule, cond), mark, 13, decides=True)
        return ok

    def back_path(self, cur, st, via):
        flow = self.flow
        p = flow.pages[cur]
        self.say('back path sub_82B4A458 on page %d %s (%s)' % (cur, p['name'], 'the layout back mask' if via == 'layout' else
                                                                 'issued by the frame'), 'C')
        if not self.back_gate(p, st, via):
            self.say('the back is refused: the page stays', 'C', decides=True)
            return cur
        lc, why = leave_check(flow, p)
        if lc is None:
            self.say('leave check sub_82B49028: %s [U]' % why, 'U', decides=True)
        else:
            self.say('leave check sub_82B49028 = %d (%s)' % (lc, why), 'C', decides=True)
            if lc == 0:
                self.say('a 0 stops the back (sub_82B4A458 +0x54): the page stays', 'C', decides=True)
                return cur
        link = st['links'].get(cur)
        if link:
            node, item, req, lmark = link
            tgt = node
            self.say('return link set (+836 = 1, %s): sub_82B55E20(page+12, +840 = %d, +844 = %d): target page %d item %d '
                     '(the node number is the page index)' % (
                         'from the assumed entry' if lmark != 'C' else 'set at this page\'s open', node, item, tgt, item),
                     lmark, decides=True)
            if req is not None and req != node:
                self.say('the requester is page %d but its node is %d: the game targets page %d [L that this is meant]' % (
                    req, node, node), 'L', decides=True)
        else:
            par = flow.page(p['parent_page'])
            if par is not None and par['kind'] == 3:
                tgt, item = par['parent_page'], par['parent_item']
                self.say('no return link (+836 == 0), the parent page %d has kind 3: sub_82B55DF8 takes ITS record +36 / +40 = '
                         'page %d item %d' % (par['index'], tgt, item), 'C', decides=True)
            else:
                tgt, item = p['parent_page'], p['parent_item']
                self.say('no return link (+836 == 0), the parent page is not kind 3: sub_82B55DF8 takes the record +36 / +40 = '
                         'page %d item %d' % (tgt, item), 'C', decides=True)
        if flow.page(tgt) is None:
            self.say('the target page %d does not exist in this layout: what the request does [U]' % tgt, 'U', decides=True)
            return cur
        self.say('sub_82B4A458 +0xD0: layout +164 = 1, +168 = %d (when sub_82B44BB0 holds [L])' % tgt, 'C')
        if p['kind'] == 1 and any(x['name'] in MATCHUP_BITS for x in p['items']):
            self.say('MatchUp (mode 2): the page closes with result word 0 (sub_82866250, left through sub_82B4A458) = the BACK; the handler '
                     'sub_8286A788 stores ctl+32 = 1 first, then 22 (Universe, sub_82866828), 15 (SM+11504 set) or 21 (ctl+456 set) '
                     'overwrite it', 'C')
        return self.request_out(p, tgt, item, st, back=True)

    # --- the request out ---------------------------------------------------------------------------------------------
    def request_out(self, p, tgt_page, tgt_item, st, back):
        flow = self.flow
        a, ma, wa = kept(flow, p, p['index'])
        b, mb, wb = kept(flow, p, tgt_page)
        self.say('sub_82B443A0(layout, %d): sub_82B486A8(page %d, current %d) = %s (%s); against the target %d = %s (%s)' % (
            tgt_page, p['index'], p['index'], a, wa, tgt_page, b, wb), 'C' if ma == mb == 'C' else 'U', decides=True)
        if a is None or b is None:
            self.say('  which close path is [U]', 'U', decides=True)
        elif a and b:
            self.say('  both 1: the +56 path (sub_82289200; reaches sub_82B489A0 -> sub_82B44E58: frame slots 21 / 22) [L meaning]',
                     'L')
            self.say('  action slot 21', 'L', 21)
            self.say('  closes-on-an-action slot 22', 'L', 22)
        else:
            self.say('  +828 = 1 (sub_82B44B88): the close', 'C')
            v = 0 if back else None
            if v is None:
                self.say('  page slot 8 sub_82B58390(page, page+60): page+60 on an accept is not traced; the plain close is assumed',
                         'L', decides=True)
            elif any(c['opcode'] == 101 and c['operands'] and c['operands'][0][1] == v for c in p['commands']):
                self.say('  page slot 8 sub_82B58390(page, 0) finds an opcode-101 record: the sub +40 close path is not traced [U]',
                         'U', decides=True)
            else:
                self.say('  page slot 8 sub_82B58390(page, page+60 = 0) finds no opcode-101 record for 0: the plain close through '
                         'page+48', 'C')
            self.say('  close starts slot 6', 'C', 6)
            self.say('  state 5: close-ready slot 10, then slot 3', 'C', 10)
            self.say('  closed slot 3', 'C', 3)
            self.say('  state 6: close-done slot 4 -> sub_82B44E58', 'C', 4)
        if back:
            self.say('sub_82B44E58 (page+60 == 0, cleared by sub_82B55E20 / sub_82B55DF8) -> sub_82B43B90(layout, %d, %d, 2): '
                     'the pending request for page %d, layout +152 / +156 = -1; sub_82B447C0 makes it current, sub_82B44230 opens '
                     'it' % (tgt_page, tgt_item, tgt_page), 'C')
            st['ret'] = None
        else:
            self.say('sub_82B44E58 (page+60 set) -> sub_82B43BD0(layout, %d, %d, 1, node %d, item %d): layout +152 / +156 = '
                     '(%d, %d); sub_82B447C0 makes it current, sub_82B44230 opens it' % (
                         tgt_page, tgt_item, p['node'], st['ret'][1], p['node'], st['ret'][1]), st['ret'][3], decides=True)
        t = flow.pages[tgt_page]
        if t['root'] == 1:
            self.root_exit = tgt_page
            self.leave_layout(t)
            return None
        if t['parent_page'] == -1 and st['ret'] is not None:
            st['links'][tgt_page] = st['ret']
            self.say('open of page %d (parent -1, +152 / +156 >= 0): sub_82B44B98 sets +836 = 1, +840 / +844 = %s '
                     '(sub_82B44230 +0xC8..+0xF0)' % (tgt_page, st['ret'][:2]), st['ret'][3])
        elif t['parent_page'] == -1:
            self.say('open of page %d (parent -1): layout +152 / +156 are -1, +836 keeps its value (%s)' % (
                tgt_page, 'set' if tgt_page in st['links'] else '0 in this trace'), 'C')
        else:
            self.say('open of page %d: parent %d is not -1, +836 keeps its value' % (tgt_page, t['parent_page']), 'C')
        self.say('page %d (%s) state machine sub_82B4AB60: frame slot 1 (open), slot 2 (poll)' % (tgt_page, t['name']), 'C')
        self.say('  open slot 1', 'C', 1)
        self.say('  open-ready slot 2', 'C', 2)
        ctor = ctor_of(t)
        en = ENTER.get(ctor)
        self.say('running: sub_82B55D48 sets page+28 = 1, sub_82B55D68 copies it to +44, sub_82B498B8 calls page slot 13 -> '
                 'frame slot 5 (enter): %s' % (en or 'class %s: slot 5 not tabled' % (ctor or 'unknown')),
                 'C' if en else 'L', 5)
        if ctor == ENV_CTOR:
            st['s1684'] = 0
        self.say('frame slot 7 (the update) runs each running frame', 'C', 7)
        return tgt_page

    def leave_layout(self, t):
        if t['link_152']:
            self.say('target page %d is a root (+580 == 1): the layout leaves; record +152 = %d replays the SAVED RETURN (sub_82B44548)' % (
                t['index'], t['link_152']), 'C', decides=True)
        elif t['link_layout'] != -1:
            self.say('target page %d is a root: the layout leaves to layout %d page %d (record +144 / +148, flag +160 = %d)' % (
                t['index'], t['link_layout'], t['link_page'], t['link_flag']), 'C', decides=True)
        else:
            self.say('target page %d is a root with no link and +152 = 0 [U what the layout does]' % t['index'], 'U', decides=True)

    # --- the accept ----------------------------------------------------------------------------------------------------
    def accept(self, cur, st, item_i):
        flow = self.flow
        p = flow.pages[cur]
        it = next((x for x in p['items'] if x['index'] == item_i), None)
        self.say('accept on page %d %s item %d' % (cur, p['name'], item_i), 'C')
        if it is None:
            self.say('no item %d on this page' % item_i, 'U', decides=True)
            return cur
        self.say('frame slot 12 (accept gate, r4 = the item record): the class default returns 1; an options class commits here [L: '
                 'not tabled per class]', 'L', 12, decides=True)
        self.say('frame slot 24 (item allowed): default 1 [L per class]', 'L', 24, decides=True)
        if p['kind'] == 1 and it['name'] in MATCHUP_BITS:
            bit, what = MATCHUP_BITS[it['name']]
            self.say('MatchUp (mode 2): the page closes with result word 1 (sub_828661D8); item %r gives bit %d: %s' % (it['name'], bit, what),
                     'C')
        t = it['target_page']
        if t == -1 and it['name'] in MATCHUP_BITS and p['kind'] == 1:
            return cur
        if t == -1 or not 0 <= t < len(flow.pages):
            self.say('item target page %d: no page request (the item acts through the frame) [L]' % t, 'L', decides=True)
            return cur
        obs = ctor_of(p) == OBS_CTOR
        st['ret'] = (p['node'], item_i, cur, 'C' if obs else 'L')
        self.say('request page %d with the return (node %d, item %d) [%s]' % (
            t, p['node'], item_i, 'C: the Observer\'s Normal item, MC_SEQ' if obs else 'L: that page+60 is set on this accept'),
            'C' if obs else 'L', decides=True)
        return self.request_out(p, t, item_i, st, back=False)


def entry_state(flow, target_page, open_ref, no_entry):
    """The layout's return words and links when the traced page is current. A layout opened on page O (a page with a real
    parent, e.g. the Observer, MC_SEQ / M100_W3A sub_82870830) enters its item to the first page with parent -1: layout
    +152 / +156 = (O's node, that item); every page opened with parent -1 afterwards takes it (sub_82B44230) [L: tab moves
    keep it]. A link from here carries the mark L."""
    st = {'ret': None, 'links': {}}
    notes = []
    if no_entry:
        return st, notes
    pages = flow.pages
    o = flow.find(open_ref) if open_ref is not None else next(
        (p['index'] for p in pages if p['root'] == 0 and p['parent_page'] != -1), None)
    t = pages[target_page]
    if o is not None and o != target_page and t['parent_page'] == -1:
        item = next((x['index'] for x in pages[o]['items'] if 0 <= x['target_page'] < len(pages)
                     and pages[x['target_page']]['parent_page'] == -1), 0)
        st['links'][target_page] = (pages[o]['node'], item, o, 'L')
        notes.append('assumed entry [L]: the layout opened on page %d %s, its item %d entered the page chain with parent -1; return '
                     'link of page %d = (%d, %d)' % (o, pages[o]['name'], item, target_page, pages[o]['node'], item))
    return st, notes


def parse_press(x):
    x = x.strip().upper()
    if x in PRESS:
        return PRESS[x][0]
    m = re.match(r'^L(\d+)$', x)
    if m and int(m.group(1)) < 24:
        return int(m.group(1))
    return None


def trace(flow, page_ref, presses, item=0, open_ref=None, no_entry=False, assume=None, table=None):
    cur = flow.find(page_ref)
    if cur is None:
        raise SystemExit('no page %r in this layout' % (page_ref,))
    tb = Trace(flow, table if table is not None else doc_table(), assume or {})
    st, notes = entry_state(flow, cur, open_ref, no_entry)
    for n in notes:
        tb.say(n, 'L')
    path = [cur]
    for pr in presses:
        lg = parse_press(pr) if isinstance(pr, str) else pr
        if lg is None:
            raise SystemExit('press %r: A, B, LB, RB or L<n> (n < 24)' % (pr,))
        pad = next((k for k, v in PRESS.items() if v[0] == lg), None)
        tb.say('--- page %d %s, press %s = logical %d (press-word bit %s; [L] which pad button sets it, menus.md 5.3) ---' % (
            cur, flow.pages[cur]['name'], pr, lg, '%#x' % PRESS[pad][1] if pad else 'see sub_82B44F40'), 'L')
        nxt = tb.press(cur, st, lg, item)
        if nxt is None:
            path.append('root page %d (the layout leaves)' % tb.root_exit)
            break
        if nxt == cur:
            path.append(nxt)
            break
        cur = nxt
        path.append(cur)
    return {'path': path, 'steps': tb.steps, 'mark': tb.weak}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--pac', required=True)
    ap.add_argument('--leaf', required=True)
    ap.add_argument('--page', required=True, help='page index or (part of) the page name')
    ap.add_argument('--press', required=True, help='A, B, LB, RB or L<n>; a comma list follows the chain')
    ap.add_argument('--item', type=int, default=0)
    ap.add_argument('--open')
    ap.add_argument('--no-entry', action='store_true')
    ap.add_argument('--assume', action='append', default=[])
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    presses = [x.strip().upper() for x in re.split(r'[,|]', a.press) if x.strip()]
    if not presses or any(parse_press(x) is None for x in presses):
        ap.error('--press takes A, B, LB, RB or L<n> (a comma list for a chain)')
    path = a.pac if os.path.exists(a.pac) else os.path.join(uipr.pac.GAME, 'pac', a.pac)
    leaf = dict(uipr.leaves_of_pac(path)).get(a.leaf)
    if leaf is None:
        print('no UIPR leaf %s in %s' % (a.leaf, a.pac))
        return 1
    flow = adapt(uipr.Layout(leaf))
    assume = {}
    for kv in a.assume:
        k, _, v = kv.partition('=')
        assume[k] = int(v, 0)
    res = trace(flow, int(a.page) if a.page.lstrip('-').isdigit() else a.page, presses, a.item, a.open, a.no_entry, assume)
    if a.json:
        print(json.dumps(res, indent=1))
    else:
        for s in res['steps']:
            print('[%s] %s' % (s['mark'], s['text']))
        print('path: %s  [weakest deciding mark: %s]' % (
            ' -> '.join(x if isinstance(x, str) else 'page %s' % x for x in res['path']), res['mark']))
    return 0


if __name__ == '__main__':
    sys.exit(main())
