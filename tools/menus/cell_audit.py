r"""S114 CELLAUDIT: every mouse rule's cells against the game's own show / hide code for that page.

    py -I tools\menus\cell_audit.py [--rules DUMP] [--rule NAME_RX] [--verbose] [--report]
    py -I tools\menus\cell_audit.py --selftest        (the planted twins: tools\menus\cell_audit_selftest.py)
    exit 0 = no rule flagged; 1 = a rule flagged (each printed with the stores that decide it); 2 = could not run

Why (S114, four times in one day): a rule's cells were the element the game shows ONLY for the cursor, or a label beside the picture
the player clicks, so every other cell had no drawn box and took no click: the 30 Years era cards (frame 585 + c shown for the cursor's
card only: docs\research\s114\WM30LIST.md), the tournament bracket highlight frames (TOURNEY.md review), the Create-a-Story SCENE /
MATCH tiles (labels, swapped) and the story calendar (one column) (STORYMISS.md), the select screen's name bar hidden for a whole step
(SELECT2.md). The recorder boxes only DRAWN elements (src\ui_box_recorder_core.h), so a cell the page hides has no box.

The rules: the kRules dump of tools\menus\rules_dump (out\tools\rules_dump.exe, built by build_rules_dump.ps1; --rules FILE = a saved
dump), every field by name. The game: the page's functions = the slot functions of every table of the page object (the input class
table of `q screens --input`: the mixin's table at its offset and the object's sibling tables), the class's constructors, and the
callees they reach (3 levels, a callee called by at most 6 functions: a shared helper is not the page's), each with its `this` offset
from the page. In each, from the decomp text (qdecomp, the same text `q decomp` prints):
  - a STORE = an element getter call (sub_823BF6B8(X, e) or the group getter sub_823BE9A0(X, g, c)) whose result gets the hide word
    +144 (yxmlbin.md: the draw skips an element whose +144 != 0): its layout X (as a page offset), its element (or group / child)
    index, the value (1 hide, 0 show, else a computed value), and the conditions it sits under;
  - a one-level SETTER: a callee whose own store indexes its argument (r4 / r5) is applied at the call with the caller's arguments.
An index is a constant, a loop (a variable that starts at S and steps by K), a set of constants, a FIELD index (a page word + base:
the cursor's, or a copy of it), an argument, or unresolved. A condition is a PICK (a loop variable compared `==` with a page word or
an argument: one item only), an ARG test (the caller's argument decides) or a state test.

The checks, per rule, on its cell elements (first + c x col_step + r x row_step, or child first + ... of group group + ...):
  (a) CURSOR ONLY: the page hides the cells for every item (a constant / loop store of 1) and shows them only at a FIELD index or
      under a PICK / ARG condition (no store shows every item).
  (b) HIDDEN: the page hides the cells and no function read shows them (no 0 / computed store on them).
  (c) LABEL: a cell is a text element while a picture element of the same layout group, at least 3 x its area, sits beside it (not
      around it: a band behind the row is Cells::band_first's case) and is no cell of the rule (Adapter::join takes it).
  (d) ONE COLUMN: a store on the cells indexes them by a rule axis's cursor word AND another page word that is no axis of the rule
      (the page draws a 2-D grid, the rule walks one axis of it).
A rule whose hidden cells take the layout's placed box (Cells::placed_record / placed_key: src\mouse_layout.h PlacedBox) is exempt
from (a) / (b). Undecided is said per rule with its reason, never guessed: no rects (settled = 0, whole_screen), an Adapter::element
or Adapter::group (the cells are run-time values), a layout reached through a child object (layout_via) the stores cannot be tied
to, no input class for the page vtable, no layout slot for (c).
Pure logic here (planted readers in the selftest); RealSource reads the q index. 0 game runs.
"""
import collections
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def _repo():
    d = HERE
    for _ in range(12):
        if os.path.isfile(os.path.join(d, 'tools', 'q', 'q.py')) and os.path.isfile(os.path.join(d, 'src', 'mouse_mixin_page_rules.h')):
            return d
        d = os.path.dirname(d)
    return os.path.normpath(os.path.join(HERE, '..', '..'))


REPO = _repo()
for _p in (os.path.join(REPO, 'tools', 'q'), os.path.join(REPO, 'tools', 'menus'), HERE):
    if _p not in sys.path:
        sys.path.insert(0, _p)

GETTER = 0x823BF6B8          # element getter (X, e)
GROUP_GETTER = 0x823BE9A0    # group getter (X, g, c): element c of group g
MANAGER = 0x839294B4         # the menu system manager: layout slot s at [M + 4 (s + 1)] (q layout)
HIDE = 144                   # the element hide word
DEPTH = 3                    # callee levels below a slot / ctor
HELPER_CALLERS = 6           # a callee with more callers is a shared helper, not the page's
OWN_MAX = 4                  # a slot function in more table words is a shared base (qscreens_input.OWN_MAX)
SPAN = 24                    # cells enumerated per axis (a cell family is matched up to this many items)
PICTURE_AREA = 3.0           # (c): a picture at least this many times the label's area
TEXT_H = 24.0                # (c): a text element's box has height 0 in the layout (q layout: `size 152 0`); its line is taken this tall
# The selftest's plants (each undoes one checker fix, so its false alarm must come back): all_cells (the verdict on every SPAN cell),
# arg_loop (an argument test around a loop picks), deref_pick (a test of what an argument points at picks), setter_end (a setter's
# offset leaves the loop's end).
PLANT = ''

CALL = re.compile(r'\bcall#([0-9A-F]+) sub_([0-9A-F]{8})(?: \([A-Za-z0-9_]+\))?\((.*)\)\s*$')
STORE = re.compile(r'^\+([0-9A-F]+)\s+\[(ret#[0-9A-F]+|r\d+@[0-9A-F]{8})\+%d\] = (.*?)\s+\(u32\)\s*$' % HIDE)
VARDEF = re.compile(r'^(r\d+@[0-9A-F]{8}) = one of: (.*)$')
VAREQ = re.compile(r'^(r\d+@[0-9A-F]{8}) = (ret#[0-9A-F]+)\s*$')
IFLINE = re.compile(r'^if \((.*)\) \{')
FIELD = re.compile(r'\[in_r3\+(\d+)\]')
INT = re.compile(r'^-?(?:0x[0-9A-Fa-f]+|\d+)$')
VARREF = re.compile(r'^(r\d+@[0-9A-F]{8})([+-]\d+)?$')
ARGREF = re.compile(r'^in_r(\d+)([+-]\d+)?$')
NULLTEST = re.compile(r'^ret#[0-9A-F]+ [!=]= 0$')
GLOBAL_LAYOUT = re.compile(r'^\[in_r3\+(\d+)\] = \[\[0x%08X\]\+(\d+)\]\s+\(u32\)' % MANAGER)
VT_STORE = re.compile(r'^\[in_r3(?:\+(\d+))?\] = 0x([0-9A-F]{8})\s+\(u32\)')


def hx(a):
    return '0x%08X' % a


def _int(t):
    return int(t, 0)


# ------------------------------------------------------------------------------------------------ the rules dump
def parse_rules(text):
    """the rules_dump text -> [rule dict]: name, page_vt, page_off, row / col {cur, fixed, ...}, cells {...}, adapter {fn: id}, flags"""
    rules, cur = [], None
    kv = re.compile(r'(\w+)=(\S+)')

    def vals(s):
        out = {}
        for k, v in kv.findall(s):
            try:
                out[k] = int(v, 0)
            except ValueError:
                out[k] = v
        return out
    for ln in text.splitlines():
        if ln.startswith('rule '):
            cur = vals(ln)
            cur['index'] = int(ln.split()[1])
            rules.append(cur)
        elif cur is None:
            continue
        elif ln.startswith('  row:'):
            cur['row'] = vals(ln[6:])
        elif ln.startswith('  col:'):
            cur['col'] = vals(ln[6:])
        elif ln.startswith('  cells:'):
            cur['cells'] = vals(ln[8:])
        elif ln.startswith('  note='):
            cur['note'] = ln[7:]
        elif ln.startswith('  gate_off='):
            cur.update(vals(ln))
        elif ln.startswith('  value:'):
            cur['value'] = vals(ln[8:])
        elif ln.startswith('  adapter:'):
            a = {}
            for k, v in re.findall(r'(\w+)=fn#(\d+)', ln):
                a[k] = int(v)
            cur['adapter'] = a
    return rules


# ------------------------------------------------------------------------------------------------ one function's stores
def split_args(s):
    out = {}
    for p in re.split(r', (?=[rf]\d+=)', s):
        if '=' in p:
            k, v = p.split('=', 1)
            out[k.strip()] = v.strip()
    return out


def bracket_depth_at(text, pos):
    d = 0
    for ch in text[:pos]:
        if ch == '[':
            d += 1
        elif ch == ']':
            d -= 1
    return d


def trailing_const(text):
    m = re.search(r'([+-]\d+)$', text)
    return int(m.group(1)) if m and not re.fullmatch(r'[+-]?\d+', text) else 0


class Var:
    def __init__(self, kind, start=None, step=None, values=None, exprs=None):
        self.kind, self.start, self.step, self.values, self.exprs = kind, start, step, values or [], exprs or []
        self.end = None         # a loop's last value (inclusive) from its `} while (v+K < N);`, None = not a constant bound


WHILE = re.compile(r'^\}\s*while \((r\d+@[0-9A-F]{8})([+-]\d+)? (<=|<|!=)u? (-?\d+)\);')     # `<u`: an unsigned test, the same bound


def loop_end(m, step):
    """the last value of a loop var from its while test: v + d < n (step > 0) -> the largest v of the walk below n - d"""
    d, op, n = int(m.group(2) or 0), m.group(3), int(m.group(4))
    if step is None or step <= 0:
        return None
    return n - d + step - (1 if op in ('<', '!=') else 0)   # the test reads the next value v + d (d = step): the last v passes it


def parse_var(name, body):
    """`rN@A = one of: @X S, @Y rN@A+K (previous iteration)` -> loop S step K; all constants -> set; else exprs"""
    ents = [e.strip() for e in re.split(r',\s*(?=@[0-9A-F]{8} )', body)]
    inits, step, exprs = [], None, []
    for e in ents:
        m = re.match(r'@[0-9A-F]{8} (.*)$', e)
        if not m:
            return Var('unknown')
        v = m.group(1).strip()
        sm = re.fullmatch(re.escape(name) + r'([+-]\d+) \(previous iteration\)', v)
        if sm:
            step = int(sm.group(1))
        elif INT.match(v):
            inits.append(_int(v))
        else:
            exprs.append(v)
    if step is not None and len(inits) == 1 and not exprs:
        return Var('loop', start=inits[0], step=step)
    if inits and not exprs and step is None:
        return Var('set', values=sorted(set(inits)))
    return Var('exprs', values=inits, exprs=exprs)


def index_of(text, vars_, shift, depth=0):
    """-> {kind: const|loop|set|field|arg|unknown, ...}; field offsets are page offsets (this shift added); None shift = this unknown"""
    t = (text or '').strip()
    if depth > 4:
        return {'kind': 'unknown', 'text': t}
    if not t:
        return {'kind': 'unknown', 'text': t}
    if INT.match(t):
        return {'kind': 'const', 'values': [_int(t)]}
    m = VARREF.match(t)
    if m:
        v = vars_.get(m.group(1))
        off = int(m.group(2) or 0)
        if v is None:
            return {'kind': 'unknown', 'text': t}
        if v.kind == 'loop':
            return {'kind': 'loop', 'start': v.start + off, 'step': v.step, 'end': None if v.end is None else v.end + off}
        if v.kind == 'set':
            return {'kind': 'set', 'values': [x + off for x in v.values]}
        if v.kind == 'exprs' and v.exprs:
            subs = [index_of(e, vars_, shift, depth + 1) for e in v.exprs]
            if all(s['kind'] == 'field' for s in subs):
                return {'kind': 'field', 'fields': sorted({f for s in subs for f in s['fields']}),
                        'bases': sorted({b + off for s in subs for b in s['bases']}) + [x + off for x in v.values], 'text': t}
            if all(s['kind'] in ('loop', 'const', 'set') for s in subs):     # one of several loop / constant indices (a branch picks)
                parts = [shift_idx(s, off) for s in subs] + ([{'kind': 'set', 'values': [x + off for x in v.values]}] if v.values else [])
                return {'kind': 'multi', 'parts': parts, 'text': t}
        return {'kind': 'unknown', 'text': t}
    m = ARGREF.match(t)
    if m:
        return {'kind': 'arg', 'reg': 'r%s' % m.group(1), 'off': int(m.group(2) or 0), 'text': t}
    fm = list(FIELD.finditer(t))
    if fm and 'ret#' not in t and '@' not in t and 'sp+' not in t:
        top = [f for f in fm if bracket_depth_at(t, f.start()) == 0]
        if top and len(top) == len(fm):
            fs = sorted({int(f.group(1)) + shift for f in top}) if shift is not None else []
            return {'kind': 'field', 'fields': fs, 'bases': [trailing_const(t)], 'text': t}
        return {'kind': 'tabled', 'fields': sorted({int(f.group(1)) + shift for f in fm}) if shift is not None else [], 'text': t}
    return {'kind': 'unknown', 'text': t}


def shift_idx(i, off):
    if not off:
        return i
    if i['kind'] == 'loop':
        if PLANT == 'setter_end':
            return dict(i, start=i['start'] + off)
        return dict(i, start=i['start'] + off, end=None if i.get('end') is None else i['end'] + off)
    if i['kind'] in ('const', 'set'):
        return dict(i, values=[x + off for x in i['values']])
    return i


def layout_of(text, shift):
    """the getter's r3 -> ('page', off) | ('via', via, off) | ('global', G, off) | ('this', 0) for in_r3 | None"""
    t = (text or '').strip()
    m = re.fullmatch(r'\[in_r3\+(\d+)\]', t)
    if m and shift is not None:
        return ('page', int(m.group(1)) + shift)
    m = re.fullmatch(r'\[\[in_r3\+(\d+)\]\+(\d+)\]', t)
    if m and shift is not None:
        return ('via', int(m.group(1)) + shift, int(m.group(2)))
    m = re.fullmatch(r'\[\[(0x[0-9A-Fa-f]{8})\]\+(\d+)\]', t)
    if m:
        return ('global', int(m.group(1), 16), int(m.group(2)))
    if re.fullmatch(r'in_r(\d+)', t):
        return ('arg', t[3:])
    return None


def guard_kind(cond, is_else, loopvars):
    """a condition the store sits under -> 'pick' (one item: a loop var == a page word / an argument) | 'arg' | 'state' | None (a null test)"""
    c = cond.strip()
    if NULLTEST.match(c):
        return None
    has_loop = any(v in c for v in loopvars)
    eq = (' == ' in c and not is_else) or (' != ' in c and is_else)
    if has_loop and eq and ('[in_r3+' in c or re.search(r'\bin_r\d', c)):
        return 'pick'
    if re.search(r'\bin_r(?:[4-9]|10)\b', c):
        return 'arg'
    return 'state'


def parse_func(lines, shift):
    """-> (stores, calls, aliases, vars) of one function's decomp lines.
    store = {site, rel, layout, kind 'el'|'grp', idx, grp, child, value '0'|'1'|'expr', guards [kind]}; calls = [(callee, args, guards, rel)];
    aliases = {page off: manager offset} for `[in_r3+K] = [[0x839294B4]+O]`, and {('vt', page off): table} for `[in_r3+K] = 0xVT` (an object
    the function builds inside the page: its own table's functions are the page's too)."""
    vars_, loopvars = {}, set()
    for ln in lines or ():
        s = ln.strip()
        m = VARDEF.match(s)
        if m:
            v = parse_var(m.group(1), m.group(2))
            vars_[m.group(1)] = v
            if v.kind == 'loop':
                loopvars.add(m.group(1))
        m = VAREQ.match(s)
        if m:
            vars_[m.group(1)] = Var('ret', exprs=[m.group(2)])
        m = WHILE.match(s)
        if m and m.group(1) in vars_ and vars_[m.group(1)].kind == 'loop':
            v = vars_[m.group(1)]
            v.end = loop_end(m, v.step)
    trips = {}                  # loop head -> trip count, from the one var of the head whose while test is a constant
    for name, v in vars_.items():
        if v.kind == 'loop' and v.end is not None and v.step:
            trips[name.split('@')[1]] = (v.end - v.start) // v.step + 1
    for name, v in vars_.items():
        if v.kind == 'loop' and v.end is None and name.split('@')[1] in trips:
            v.end = v.start + v.step * (trips[name.split('@')[1]] - 1)      # an induction var of the same loop: the same trips
    stack, getters, stores, calls, aliases = [], {}, [], [], {}
    for ln in lines or ():
        ind = len(ln) - len(ln.lstrip(' '))
        s = ln.strip()
        if s.startswith('}'):
            while stack and stack[-1][0] > ind:
                stack.pop()
            if stack and stack[-1][0] == ind:
                if re.match(r'\}\s*else\s*\{', s):
                    stack[-1] = (ind, stack[-1][1], True)
                else:
                    stack.pop()
            continue
        m = IFLINE.match(s)
        if m:
            stack.append((ind, m.group(1), False))
            continue
        if re.match(r'do \{', s):
            stack.append((ind, None, False))
            continue
        gpairs = [(g, c, e) for g, c, e in ((guard_kind(c, e, loopvars), c, e) for _i, c, e in stack if c is not None) if g]
        guards = [g for g, _c, _e in gpairs]
        body = re.sub(r'^\+[0-9A-F]+\s+', '', s)
        m = GLOBAL_LAYOUT.match(body)
        if m and shift is not None:
            aliases[int(m.group(1)) + shift] = int(m.group(2))
        m = VT_STORE.match(body)
        if m and shift is not None:
            aliases[('vt', int(m.group(1) or 0) + shift)] = int(m.group(2), 16)
        m = CALL.search(s)
        if m:
            site, callee, args = m.group(1), int(m.group(2), 16), split_args(m.group(3))
            rel = int(site, 16)
            if callee == GETTER:
                getters['ret#' + site] = ('el', args, rel)
            elif callee == GROUP_GETTER:
                getters['ret#' + site] = ('grp', args, rel)
            else:
                calls.append((callee, args, guards, rel))
            continue
        m = STORE.match(s)
        if m:
            base = m.group(2)
            if base.startswith('r'):
                v = vars_.get(base)
                base = v.exprs[0] if v is not None and v.kind == 'ret' else base
            g = getters.get(base)
            val = m.group(3).strip()
            value = val if val in ('0', '1') else ('arg:' + val if ARGREF.match(val) else 'expr')
            if g is None:
                stores.append({'rel': int(m.group(1), 16), 'layout': None, 'kind': 'el', 'idx': {'kind': 'unknown', 'text': base},
                               'value': value, 'guards': guards, 'gtext': gpairs})
                continue
            kind, args, _crel = g
            st = {'rel': int(m.group(1), 16), 'layout': layout_of(args.get('r3'), shift), 'layout_text': args.get('r3'), 'kind': kind,
                  'value': value, 'guards': guards, 'gtext': gpairs}
            if kind == 'el':
                st['idx'] = index_of(args.get('r4'), vars_, shift)
            else:
                st['grp'] = index_of(args.get('r4'), vars_, shift)
                st['idx'] = index_of(args.get('r5'), vars_, shift)
            stores.append(st)
    return stores, calls, aliases, vars_


def _const_test(cond):
    """a test whose operands are all constants now: -> True / False, None when it is not one of `A op B` with integer A, B"""
    m = re.fullmatch(r'\(?\(?(-?(?:0x[0-9A-Fa-f]+|\d+))\)?\)? (==|!=|<|<=|>|>=) \(?(-?(?:0x[0-9A-Fa-f]+|\d+))\)?', cond.strip())
    if not m:
        return None
    a, op, b = _int(m.group(1)), m.group(2), _int(m.group(3))
    return {'==': a == b, '!=': a != b, '<': a < b, '<=': a <= b, '>': a > b, '>=': a >= b}[op]


def apply_setter(setter_stores, args, caller_vars, caller_shift, guards):
    """a setter's stores (index / layout / value from its arguments) at one call -> stores in the caller's terms"""
    out = []
    r3 = (args.get('r3') or '').strip()
    m3 = re.fullmatch(r'in_r3(?:\+(\d+))?', r3)
    for st in setter_stores:
        if not any(st.get(k, {}).get('kind') == 'arg' for k in ('idx', 'grp')):
            continue
        n = dict(st)
        for k in ('idx', 'grp'):
            if k in st and st[k]['kind'] == 'arg':
                a = args.get(st[k]['reg'])
                if a is None:
                    n[k] = {'kind': 'unknown', 'text': 'setter %s not passed' % st[k]['reg']}
                else:
                    i = index_of(a, caller_vars, caller_shift)
                    if i['kind'] == 'multi':
                        i = dict(i, parts=[shift_idx(p, st[k]['off']) for p in i['parts']])
                    elif i['kind'] == 'field':
                        i = dict(i, bases=[b + st[k]['off'] for b in i['bases']])
                    else:
                        i = shift_idx(i, st[k]['off'])
                    n[k] = i
        lay = st['layout']
        if lay and lay[0] == 'arg':
            n['layout'] = layout_of(args.get('r' + lay[1]), caller_shift)
        elif lay and lay[0] == 'page':
            n['layout'] = ('page', lay[1] - (st.get('shift') or 0) + (int(m3.group(1) or 0) + caller_shift if m3 and caller_shift is not None else 0)) \
                if m3 and caller_shift is not None else None
        v = st['value']
        if v.startswith('arg:'):
            a = (args.get(v[4:].split('+')[0].replace('in_', '')) or '').strip()
            v = a if a in ('0', '1') else 'expr'
        n['value'] = v
        # The setter's own ARG tests read the caller's arguments. A test of an argument's own VALUE (`in_r6 != 0`) whose value at the
        # call is chosen per call (a branch's constant set, a comparison: the bracket's `slot == cursor` flag in r6) is a PICK of one
        # item; a constant decides it once (a store under a test the constant fails never runs: dropped). A test of what the argument
        # points at (`[in_r6+28] != 0`: the row's own record) is a per-item data test: a state test.
        own, dead = [], False
        for g, cond, is_else in st.get('gtext', ()):
            if g != 'arg':
                own.append(g)
                continue
            if re.search(r'\[in_r(?:[4-9]|10)\b', cond):
                own.append('pick' if PLANT == 'deref_pick' else 'state')
                continue
            regs = re.findall(r'\bin_(r(?:[4-9]|10))\b', cond)
            vals = [(args.get(r) or '').strip() for r in regs]
            if regs and all(INT.match(v) for v in vals):
                c = cond
                for r_, v_ in zip(regs, vals):
                    c = re.sub(r'\bin_%s\b' % r_, '(%s)' % v_, c)
                ok = _const_test(c)
                if ok is not None and ok == is_else:
                    dead = True
                continue
            def chosen(v):
                vv = caller_vars.get(v)
                return (vv is not None and vv.kind == 'set') or bool(re.search(r' [!=]= |cntlzw', v))
            own.append('pick' if any(chosen(v) for v in vals) else 'state')
        if dead:
            continue
        n['guards'] = list(guards) + own
        n['setter'] = True
        out.append(n)
    return out


# ------------------------------------------------------------------------------------------------ the page's functions
def this_shift_of(args):
    r3 = (args.get('r3') or '').strip()
    m = re.fullmatch(r'in_r3(?:([+-])(\d+))?', r3)
    if not m:
        return None
    return (-1 if m.group(1) == '-' else 1) * int(m.group(2) or 0)


def page_stores(src, cls, page_vt):
    """-> (stores [with func], aliases {page off: manager off}, funcs read) for the page object of input class `cls`"""
    roots = []
    for off, vt in [(cls['mixin_off'], cls['vt'])] + [tuple(s) for s in cls['siblings']]:
        if off is None:
            continue
        for f in src.table_words(vt):
            if f and src.is_func(f) and src.slot_count(f) <= OWN_MAX:
                roots.append((f, off))
    for c in cls['ctors']:
        if c['base'] == 'in_r3':
            roots.append((c['func'], 0))
    seen, stores, aliases, setter_memo = set(), [], {}, {}

    def setter(g):
        if g not in setter_memo:
            st, _c, _a, _v = parse_func(src.lines(g) or [], 0)
            setter_memo[g] = [dict(s, shift=0) for s in st if any(s.get(k, {}).get('kind') == 'arg' for k in ('idx', 'grp'))]
        return setter_memo[g]
    todo = [(f, sh, 0) for f, sh in roots]
    tables = {vt for off, vt in [(cls['mixin_off'], cls['vt'])] + [tuple(s) for s in cls['siblings']]}
    while todo:
        f, sh, depth = todo.pop(0)
        if (f, sh) in seen:
            continue
        seen.add((f, sh))
        lines = src.lines(f) or []
        st, calls, al, vars_ = parse_func(lines, sh)
        for s in st:
            s['func'] = f
            stores.append(s)
        for k, v in al.items():
            if isinstance(k, tuple):
                # an object built inside the page (its vtable stored at page + K by a page function): its own slot functions
                if k[1] > 0 and v not in tables and src.is_table(v):
                    tables.add(v)
                    todo += [(g, k[1], depth + 1) for g in src.table_words(v) if g and src.is_func(g) and src.slot_count(g) <= OWN_MAX]
            else:
                aliases[k] = v
        for callee, args, guards, rel in calls:
            for s in apply_setter(setter(callee), args, vars_, sh, guards):
                s.update(func=f, rel=rel, via=callee)
                stores.append(s)
            if depth < DEPTH and src.is_func(callee) and src.slot_count(callee) == 0 and len(src.callers_of(callee)) <= HELPER_CALLERS:
                d = this_shift_of(args)
                todo.append((callee, sh + d if (d is not None and sh is not None) else None, depth + 1))
    # The layout words: a page base constructor shared by many pages stores [page + K] = [[0x839294B4] + O] (the 30 Years base
    # sub_82864A28 +170): the ctors' callees are read for these stores only, whatever their caller count.
    base = [(c['func'], 0, 0) for c in cls['ctors'] if c['base'] == 'in_r3']
    done = set()
    while base:
        f, sh, depth = base.pop(0)
        if (f, sh) in done:
            continue
        done.add((f, sh))
        _st, calls, al, _v = parse_func(src.lines(f) or [], sh)
        for k, v in al.items():
            if not isinstance(k, tuple):
                aliases.setdefault(k, v)
        for callee, args, _g, _rel in calls:
            d = this_shift_of(args)
            if depth < 2 and d is not None and src.is_func(callee) and src.slot_count(callee) == 0:
                base.append((callee, sh + d, depth + 1))
    return stores, aliases, sorted({f for f, _ in seen})


# ------------------------------------------------------------------------------------------------ the rule's cells
def axis_n(ax):
    if not ax:
        return 1
    if ax.get('cur', 0) or ax.get('fixed', 0):
        return ax['fixed'] if ax.get('fixed', 0) > 0 and not ax.get('count_off') else SPAN
    return 1


def cell_family(rule):
    """-> [(col, row, group or None, element)] of the rule's static cells (None when the rule's cells are no static family)"""
    c = rule['cells']
    nc, nr = axis_n(rule.get('col')), axis_n(rule.get('row'))
    out = []
    for col in range(nc):
        for row in range(nr):
            el = c['first'] + col * c['col_step'] + row * c['row_step']
            grp = c['group'] + col * c['group_col_step'] + row * c['group_row_step'] if c['group'] >= 0 else None
            out.append((col, row, grp, el))
    return out


def rule_layout(rule):
    c = rule['cells']
    if c.get('layout_global'):
        if c.get('layout_via'):
            return None
        return ('global', c['layout_global'], c['layout_off'])
    if c.get('layout_via'):
        return ('via', c['layout_via'], c['layout_off'])
    return ('page', c['layout_off'])


def layout_matches(rl, sl, aliases):
    if sl is None or rl is None:
        return False
    if rl == sl:
        return True
    if rl[0] == 'global' and rl[1] == MANAGER and sl[0] == 'page':
        return aliases.get(sl[1]) == rl[2]
    if rl[0] == 'page' and sl[0] == 'global' and sl[1] == MANAGER:
        return aliases.get(rl[1]) == sl[2]
    return False


def idx_hits(idx, values):
    """the values of `values` (a set of ints) the index can be; field / arg / unknown -> by the base"""
    k = idx['kind']
    if k == 'multi':
        return set().union(*[idx_hits(p, values) for p in idx['parts']])
    if k in ('const', 'set'):
        return {v for v in idx['values'] if v in values}
    if k == 'loop':
        if idx['step'] == 0:
            return {idx['start']} & values
        end = idx.get('end')
        return {v for v in values if (v - idx['start']) % idx['step'] == 0 and (v - idx['start']) // idx['step'] >= 0
                and (end is None or v <= end)}
    if k == 'field':
        return {b for b in idx['bases'] if b in values}
    return set()


def store_hits(st, fam, group_rule):
    """the cells (col, row) a store can touch"""
    if group_rule:
        if st['kind'] != 'grp':
            return set()
        gs = {g for _c, _r, g, _e in fam}
        es = {e for _c, _r, _g, e in fam}
        hg, he = idx_hits(st['grp'], gs), idx_hits(st['idx'], es)
        return {(c, r) for c, r, g, e in fam if g in hg and e in he}
    if st['kind'] != 'el':
        return set()
    es = {e for _c, _r, _g, e in fam}
    he = idx_hits(st['idx'], es)
    return {(c, r) for c, r, _g, e in fam if e in he}


def walks(i):
    return i['kind'] == 'loop' or (i['kind'] == 'multi' and any(p['kind'] == 'loop' for p in i['parts']))


def selective(st):
    """True when the store reaches one item chosen at run time: a field / argument index, a PICK condition (a loop var == a page word),
    or an ARG condition on a store that walks no loop (one call per item, the caller's argument says which: the bracket's highlight).
    An argument test around a loop (a range check of the call's level) selects no item."""
    idx = [st['idx']] + ([st['grp']] if 'grp' in st else [])
    if any(i['kind'] in ('field', 'arg') for i in idx) or 'pick' in st['guards']:
        return True
    return 'arg' in st['guards'] and (PLANT == 'arg_loop' or not any(walks(i) for i in idx))


def where(st):
    return 'sub_%08X +%X%s' % (st['func'], st['rel'], (' (setter sub_%08X)' % st['via']) if st.get('via') else '')


def finite(i):
    """the element numbers a bounded index names (const / set / a loop with a constant bound / a multi of those), else None"""
    k = i['kind']
    if k in ('const', 'set'):
        return set(i['values'])
    if k == 'loop':
        if i.get('end') is None or not i['step'] or (i['end'] - i['start']) // i['step'] > 256:
            return None
        return set(range(i['start'], i['end'] + 1, i['step'])) if i['step'] > 0 else None
    if k == 'multi':
        parts = [finite(p) for p in i['parts']]
        return None if any(p is None for p in parts) else set().union(*parts)
    return None


def page_leads(stores, rl, aliases, group=False):
    """the page's own cursor-only / hidden elements on layout rl: -> [(kind 'a'|'b', [elements] (or (group, child) pairs), [where])].
    Per element: hidden for every item (a bounded non-selective store of 1), shown for every item (a non-selective 0 / computed store),
    shown for one (a selective show; a field index's base b counts for every element of a hide loop that starts at b)."""
    st = [s for s in stores if layout_matches(rl, s.get('layout'), aliases) and (s['kind'] == 'grp') == group]
    def keys(s):
        if group:
            gs, cs = finite(s['grp']), finite(s['idx'])
            return {(g, c) for g in gs for c in cs} if gs is not None and cs is not None else None
        return finite(s['idx'])
    ha, sa, ss = collections.defaultdict(list), set(), collections.defaultdict(list)
    loops = []
    for s in st:
        ks = keys(s)
        if s['value'] == '1' and not selective(s) and ks:
            for k in ks:
                ha[k].append(s)
            if not group and s['idx']['kind'] == 'loop':
                loops.append((s['idx']['start'], ks))
    for s in st:
        if s['value'] == '1':
            continue
        if selective(s):
            ks = keys(s) or set()
            if not group and s['idx']['kind'] == 'field':
                for b in s['idx']['bases']:
                    for start, members in loops:
                        if start == b:
                            ks |= members
                    ks.add(b)
            for k in ks:
                ss[k].append(s)
        else:
            ks = keys(s)
            if ks is None and not group and s['idx']['kind'] == 'loop':
                ks = {k for k in ha if (k - s['idx']['start']) % (s['idx']['step'] or 1) == 0 and k >= s['idx']['start']}
            sa |= ks or set()
    out = []
    a = sorted(k for k in ha if k not in sa and k in ss)
    b = sorted(k for k in ha if k not in sa and k not in ss)
    if a:
        out.append(('a', a, sorted({where(s) for k in a for s in ss[k]})[:4]))
    if b:
        out.append(('b', b, sorted({where(s) for k in b for s in ha[k]})[:4]))
    return out


def two_d(st, axes, n_axes):
    """(d): a show / computed store whose index reads a rule axis's cursor word AND another page word, on a rule of one axis"""
    if st['value'] == '1' or n_axes != 1:
        return None
    fs = set()
    for k in ('idx', 'grp'):
        if k in st and st[k]['kind'] in ('field', 'tabled'):
            fs |= set(st[k]['fields'])
    if fs & axes and fs - axes:
        return 'one axis of a 2-D draw: %s picks the cell by the rule\'s axis word +%s and by page word +%s, no axis of the rule' % (
            where(st), '/'.join(str(x) for x in sorted(fs & axes)), '/'.join(str(x) for x in sorted(fs - axes)))
    return None


def rule_axes(rule):
    on = [k for k in ('row', 'col') if rule.get(k) and (rule[k].get('cur') or rule[k].get('fixed'))]
    return {rule['page_off'] + rule[k]['cur'] for k in on if rule[k].get('cur')}, len(on)


def unresolved_hides(stores, rl, aliases):
    """hide stores (value 1) the leads cannot place: on the rule's layout with a run-time index, or on a layout no rule field names"""
    out = []
    for s in stores:
        if s['value'] != '1':
            continue
        on = layout_matches(rl, s.get('layout'), aliases)
        idx = [s['idx']] + ([s['grp']] if 'grp' in s else [])
        if on and any(finite(i) is None and i['kind'] not in ('field',) for i in idx):
            out.append(where(s))
        elif s.get('layout') is None:
            out.append(where(s) + ' (layout ?)')
    return sorted(set(out))


def span_text(ks):
    if ks and isinstance(ks[0], tuple):
        return ', '.join('g%d c%d' % k for k in ks[:8]) + (' ..' if len(ks) > 8 else '')
    runs, i = [], 0
    while i < len(ks):
        j = i
        while j + 1 < len(ks) and ks[j + 1] == ks[j] + 1:
            j += 1
        runs.append(str(ks[i]) if i == j else '%d..%d' % (ks[i], ks[j]))
        i = j + 1
    return ', '.join(runs[:8]) + (' ..' if len(runs) > 8 else '')


def audit_rule(rule, cls, stores, aliases, geometry=None):
    """-> {'name', 'verdict': clean|flag|undecided|skip, 'flags': [(code, text)], 'why': text, 'evidence': [text]}"""
    c, a = rule['cells'], rule.get('adapter') or {}
    res = {'name': rule['name'], 'verdict': 'clean', 'flags': [], 'why': '', 'evidence': []}
    if rule.get('whole_screen'):
        return dict(res, verdict='skip', why='whole_screen: one cell, the whole screen')
    if not c.get('settled') or c.get('first', -1) < 0:
        return dict(res, verdict='skip', why='no element cells (settled = 0 or first < 0): no rect to check')
    if cls is None:
        return dict(res, verdict='undecided', why='no input class for page vt %s (q screens --vt)' % hx(rule['page_vt']))
    rl = rule_layout(rule)
    group_rule = c['group'] >= 0
    if a.get('element') or (group_rule and a.get('group')):
        what = 'Adapter::%s' % ('element' if a.get('element') else 'group')
        if rl is None:
            return dict(res, verdict='undecided', why='%s on a layout held by a child of a global object: no store reads it' % what)
        leads = page_leads(stores, rl, aliases, group_rule)
        axes, n_axes = rule_axes(rule)
        d = next((t for t in (two_d(s, axes, n_axes) for s in stores if layout_matches(rl, s.get('layout'), aliases)) if t), None)
        if d:              # (d) needs no cell numbers: the page's own store names the second word
            return dict(res, verdict='flag', flags=[('d', d)])
        if c.get('placed_record') or c.get('placed_key', -1) not in (-1, None):
            return dict(res, why='%s with placed boxes (Cells::placed_record / placed_key): a cell the page hides takes the box the layout '
                        'places it in, so (a) / (b) do not apply' % what)
        if leads:
            lt = '; '.join('page lead (%s) %s [%s]' % (k, span_text(ks), ', '.join(w)) for k, ks, w in leads)
            return dict(res, verdict='undecided', why='%s: the adapter\'s cells are run-time numbers; %s' % (what, lt), leads=leads)
        un = unresolved_hides(stores, rl, aliases)
        if un:
            return dict(res, verdict='undecided', why='%s: the adapter\'s cells are run-time numbers and the page hides elements it cannot place: %s%s'
                        % (what, ', '.join(un[:4]), ' (+%d)' % (len(un) - 4) if len(un) > 4 else ''))
        if rl[0] == 'via' and not any(layout_matches(rl, s.get('layout'), aliases) for s in stores):
            return dict(res, verdict='undecided', why='%s on the child object [page + %d] (layout_via): the child\'s own functions are not read' % (what, rl[1]))
        return dict(res, why='%s: the page hides no element of its layout for every item (%d functions read), so no answer of the adapter is a '
                    'cursor-only or hidden element' % (what, len({s['func'] for s in stores})))
    if rl is None:
        return dict(res, verdict='undecided', why='the layout is held by a child of a global object (layout_global + layout_via): no store reads it')
    fam = cell_family(rule)
    mine = []
    for st in stores:
        if not layout_matches(rl, st.get('layout'), aliases):
            continue
        hit = store_hits(st, fam, group_rule)
        if hit:
            mine.append((st, hit))
    placed = bool(c.get('placed_record') or (c.get('placed_key', -1) not in (-1, None)))
    # Per cell: the axis counts are run-time words, so the family runs SPAN cells per axis; the verdict is read on the FIRST two cells
    # of the rule (cells 0 and 1 of its one axis, or of its row axis: the cells every page of the rule has), never on the far ones.
    first = [(cc, rr) for cc, rr, _g, _e in fam][:2] if len(fam) > 1 else [(0, 0)]
    if rule.get('row') and rule['row'].get('cur') and rule.get('col') and rule['col'].get('cur'):
        first = [(0, 0), (0, 1)]
    per = {}
    for cell in first:
        on = [s for s, h in mine if cell in h or PLANT == 'all_cells']     # the plant: every store on any SPAN cell, pooled
        per[cell] = ([s for s in on if s['value'] == '1' and not selective(s)], [s for s in on if s['value'] != '1' and not selective(s)],
                     [s for s in on if s['value'] != '1' and selective(s)])
    kinds = set()
    for cell, (ha, sa, ss) in per.items():
        if ha and not sa and ss:
            kinds.add('a')
        elif ha and not sa and not ss:
            kinds.add('b')
        else:
            kinds.add('-')
    hide_all = [s for cell in first for s in per[cell][0]]
    show_sel = [s for cell in first for s in per[cell][2]]
    if not placed and kinds == {'a'}:
        res['flags'].append(('a', 'cursor only: hidden for every item (%s), shown only for the one a page word / argument picks (%s)'
                             % (', '.join(dict.fromkeys(where(s) for s in hide_all)), ', '.join(dict.fromkeys(where(s) for s in show_sel)))))
    elif not placed and kinds == {'b'}:
        res['flags'].append(('b', 'hidden: %s hides the cells and none of the %d page functions read shows them'
                             % (', '.join(dict.fromkeys(where(s) for s in hide_all)), len({s['func'] for s in stores}))))
    axes, n_axes = rule_axes(rule)
    for st in stores:
        d = two_d(st, axes, n_axes) if layout_matches(rl, st.get('layout'), aliases) else None
        if d:
            res['flags'].append(('d', d))
            break
    if geometry is not None:
        lab = geometry(rule, fam)
        if lab:
            res['flags'].append(('c', lab))
    res['evidence'] = ['%s %s=%s %s' % (where(s), 'grp/el' if 'grp' in s else 'el', s['value'], s['idx']['kind']) for s, _h in mine[:6]]
    if res['flags']:
        res['verdict'] = 'flag'
    elif not mine and rl[0] == 'via':
        res['verdict'] = 'undecided'
        res['why'] = 'the layout sits in the child object [page + %d] (layout_via) and no page function stores on it: the child\'s own functions are not read' % rl[1]
    elif not mine:
        res['why'] = 'no store on the cells in %d page functions: drawn as the layout has them' % len({s['func'] for s in stores})
    else:
        res['why'] = '%d store(s) on the cells, none hides them for every item%s' % (len(mine), ' (placed boxes)' if placed and hide_all else '')
    return res


def label_check(lay, boxes, fam, rule, layout_elements_text):
    """(c) on a parsed layout: -> text or None. boxes = element -> (x0, y0, x1, y1); layout_elements_text(i) -> True for a text element"""
    # The axis counts are run-time words (the family runs SPAN cells): the labels tested and the elements that count as the rule's
    # own cells are its first two cells (a far "cell" of a short row would be a picture beside it); every cell's label counts when a
    # picture holds one (that picture is a row band).
    every = {e for _c, _r, _g, e in fam}
    head = fam[:2] if len(fam) > 1 else fam
    cells = {e for _c, _r, _g, e in head}
    band = rule['cells'].get('band_first', -1)
    for _c, _r, _g, e in head:
        if e not in boxes or not layout_elements_text(e):
            continue
        g = lay['elements'][e]['group'] if e < len(lay['elements']) else None
        if g is None:
            continue
        grp = lay['groups'][g]
        lx0, ly0, lx1, ly1 = boxes[e]
        if ly1 - ly0 < TEXT_H:                       # a text line: the layout box has no height
            ly0, ly1 = (ly0 + ly1) / 2 - TEXT_H / 2, (ly0 + ly1) / 2 + TEXT_H / 2
        la = max(1.0, (lx1 - lx0) * (ly1 - ly0))
        if band >= 0:
            continue
        pics = [p for p in range(grp['first'], grp['first'] + grp['count'])
                if p not in cells and p in boxes and not layout_elements_text(p)]

        def holds(p, x0, y0, x1, y1):
            px0, py0, px1, py1 = boxes[p]
            return px0 <= x0 and py0 <= y0 and px1 >= x1 and py1 >= y1
        if any(holds(p, lx0, ly0, lx1, ly1) for p in pics):
            continue                                     # a band / plate behind the label: the row's box (Cells::band_first's case)
        for p in pics:
            px0, py0, px1, py1 = boxes[p]
            pa = (px1 - px0) * (py1 - py0)
            if any(o != e and o in boxes and layout_elements_text(o) and holds(p, *boxes[o]) for o in every):
                continue                                 # the picture holds another cell's label: it is that row's band, not this label's picture
            xo = min(lx1, px1) - max(lx0, px0)
            near = xo >= 0.5 * (lx1 - lx0) and (abs(ly0 - py1) <= TEXT_H * 2 or abs(py0 - ly1) <= TEXT_H * 2)
            if pa >= PICTURE_AREA * la and near:
                return 'label beside a picture: cell element %d (text, %.0fx%.0f) and element %d of its group (%.0fx%.0f) beside it' % (
                    e, lx1 - lx0, ly1 - ly0, p, px1 - px0, py1 - py0)
    return None


# ------------------------------------------------------------------------------------------------ the real index
class RealSource:
    def __init__(self):
        import qscreens_input_src as R
        self.R = R.Real()
        self.table = R.load()
        self._callers = {}

    def classes(self):
        return self.table['classes']

    def table_words(self, vt):
        return self.R.table_words(vt)

    def is_table(self, a):
        return self.R.is_table(a)

    def is_func(self, f):
        return bool(f) and 0x82000000 <= f < 0x84000000

    def slot_count(self, f):
        return self.R.slot_count(f)

    def lines(self, f):
        return self.R.lines(f)

    def callers_of(self, f):
        if f not in self._callers:
            self._callers[f] = self.R.callers_of(f)
        return self._callers[f]


def class_for(classes, page_vt, page_off):
    for c in classes:
        if c.get('object_vt') == page_vt and (page_off == 0 or c['mixin_off'] == page_off):
            return c
    for c in classes:
        if c['vt'] == page_vt or page_vt in [s[1] for s in c['siblings']]:
            return c
    return None


def make_geometry(aliases_of):
    """(c) with the real layouts: the rule's layout slot from the page's `[page+K] = [[0x839294B4]+O]` stores, the layout from q layout"""
    try:
        import qlayslots as L
        img, pacs = L.Image(), L.Pacs()
    except Exception as ex:  # noqa: BLE001 - no pacs / image here: (c) is then undecided for every rule, said so
        return None, 'no layouts (%s)' % ex
    memo = {}

    def lay_of(slot):
        if slot not in memo:
            try:
                lay = L.layout_of(pacs, L.resolve(img, pacs, slot))
                sb = L.screen_boxes(lay)
                boxes = {i: tuple(b) for i, (_r, b) in sb.items()}
                memo[slot] = (lay, boxes)
            except Exception:  # noqa: BLE001
                memo[slot] = (None, {})
        return memo[slot]

    def geometry(rule, fam):
        c = rule['cells']
        if c['group'] >= 0:
            return None
        rl = rule_layout(rule)
        off = None
        if rl and rl[0] == 'global' and rl[1] == MANAGER:
            off = rl[2]
        elif rl and rl[0] == 'page':
            off = aliases_of(rule).get(rl[1])
        if off is None or off % 4:
            return None
        slot = off // 4 - 1
        lay, boxes = lay_of(slot)
        if not lay:
            return None
        recs = lay['records']

        parent = lay_of(0)[0] if slot != 0 else None

        def is_text(i):
            """a text element: its link names a font record (kind 1), in this layout or (a negative link) in its parent, slot 0's"""
            if not (0 <= i < len(lay['elements'])):
                return False
            ln = lay['elements'][i]['link']
            if ln < 0 and parent is not None and -ln < len(parent['records']):
                return parent['records'][-ln]['kind'] == 1
            return 0 <= ln < len(recs) and recs[ln]['kind'] == 1
        return label_check(lay, boxes, fam, rule, is_text)
    return geometry, ''


def load_rules(path=None):
    if path:
        with open(path, encoding='utf-8') as f:
            return parse_rules(f.read())
    exe = os.path.join(REPO, 'out', 'tools', 'rules_dump.exe')
    if not os.path.exists(exe):
        raise SystemExit('cell_audit: no %s: build it (pwsh -NoProfile -File tools\\menus\\rules_dump\\build_rules_dump.ps1) or pass --rules FILE' % exe)
    out = subprocess.run([exe], capture_output=True, text=True, check=True).stdout
    return parse_rules(out)


def run(rules, src, only=None, verbose=False, out=print):
    classes = src.classes()
    page_memo, rows = {}, []
    al_by_rule = {}

    def aliases_of(rule):
        return al_by_rule.get(rule['name'], {})
    geometry, gwhy = make_geometry(aliases_of)
    for rule in rules:
        if only and not re.search(only, rule['name']):
            continue
        cls = class_for(classes, rule['page_vt'], rule['page_off'])
        key = (rule['page_vt'], cls['vt'] if cls else None)
        if cls is not None and key not in page_memo:
            page_memo[key] = page_stores(src, cls, rule['page_vt'])
        stores, aliases, funcs = page_memo.get(key, ([], {}, []))
        al_by_rule[rule['name']] = aliases
        rows.append(audit_rule(rule, cls, stores, aliases, geometry))
    n = collections.Counter(r['verdict'] for r in rows)
    for r in rows:
        if r['verdict'] == 'flag':
            for code, txt in r['flags']:
                out('FAIL %s: (%s) %s' % (r['name'], code, txt))     # the house check line (prove.py's expect-fail reads `FAIL ...`)
        elif verbose:
            out('%s %s: %s' % (r['verdict'], r['name'], r['why']))
    out('cell_audit: %d rules: %d flagged, %d clean, %d undecided, %d skipped (no element cells)%s'
        % (len(rows), n['flag'], n['clean'], n['undecided'], n['skip'], ('; (c) not run: ' + gwhy) if geometry is None else ''))
    return rows


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(prog='cell_audit', description=__doc__.split('\n')[0])
    ap.add_argument('--rules', help='a saved rules_dump output (default: run out\\tools\\rules_dump.exe)')
    ap.add_argument('--rule', help='only rules whose name matches this regex')
    ap.add_argument('--verbose', action='store_true', help='print every rule (clean / undecided / skipped with the reason)')
    ap.add_argument('--report', action='store_true', help='exit 0 even when a rule is flagged')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--plant', choices=('all_cells', 'arg_loop', 'deref_pick', 'setter_end'),
                    help='undo one checker fix (the proof\'s planted fault: --plant arg_loop flags the match type picker again)')
    a = ap.parse_args(argv)
    if a.selftest:
        import cell_audit_selftest
        return cell_audit_selftest.main()
    global PLANT
    PLANT = a.plant or ''
    rows = run(load_rules(a.rules), RealSource(), a.rule, a.verbose)
    return 0 if a.report or not any(r['verdict'] == 'flag' for r in rows) else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
