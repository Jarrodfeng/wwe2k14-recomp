r"""qscreens_input (lane SCREENINPUT): `q screens --input`: the live INPUT MIXIN each menu screen's widgets use, and where the widget's element rects come from.

    py tools\q\q.py screens --input [SCREEN_RX] [--unit U] [--vt 0xVT] [--all] [--json]

Every mouse probe re-derived two facts by hand: (1) which input mixin the widgets of a screen use (the CAS list page mixin at P+28, the host mixin at H+28, the
story-base object's mixin at O+28 across 78 vtables, the SmartMenu list and the UI list step with their own cursors) and (2) where the widget's element rects come from.
This view builds both from the index, with no per-class table:
  classes   a vtable that holds the input tick sub_823BD358, the per-pad fill sub_823BD788 or the generic move sub_823BC968 (the shared mixin), or the SmartMenu list step
            sub_82842C08; the UI list step sub_82B49A70 is a plain function: a class per CALLER. The slot a role sits in is the one most vtables put it in (modal slot).
  ctor      a function that stores the vtable address (imms lis+addi / lis+ori) and is in no vtable slot (a function in a slot is the destructor); its decomp store lines
            `[base+off] = 0xVT` give the mixin's offset in the owning object (this+28) and the sibling vtables of the same object (+0 task table, +248 draw node ...).
  cursor    read from the class's move function (slot of sub_823BC968; an override is read as itself): the press word is the field ANDed with the mask table, the row / column
            are the fields it steps by +-1, the count is the field the stepped field is compared with, the wrap flag the first `!= 0` / `== 0` test after the step.
            All offsets are in the mixin; `obj` adds the mixin's offset in the object.
  rects     the sibling tables' slot functions that call the layout update sub_823C6668 (itself, or one call below): its r3 / r4 arguments are the layout pointer and
            the record id, as fields of the draw's this (+ the table's offset in the object). The element the draw records as highlighted: the callers of
            sub_82A1B948 (the story cursor recorder) in those tables, at base + 4 * slot from its own store. A rect source this does not read says `unknown`.
  row rule  per class, which element row (or column) k draws: the loops of its ctors and own slot functions (and one this-passing call below) that call the
            element getter sub_823BF6B8 or a thin wrapper of it (r4 passed through). `base + k` only when the loop is tied to the cursor (it compares k with the
            row / column field, or it is bounded by the count field / by the constant it stores into the count field AND the class also names the
            element [row / column field] + base: a count-sized loop alone can be a decoration, e.g. dividers); a field base prints `unknown: run-time
            base`, an in-order run of 3+ element numbers prints as an untied lead, every other shape `unknown (reason)`.
  screens   `q screens`' screens and their units; a class belongs to a screen when one of the class's units is one of the screen's units (default its best 6, `--all` = every
            one). The class's units: its ctor's unit and the units of its own slot functions (a function in 4 or fewer table words; shared base functions do not count).
The class table is cached (out\harness\index\screens_input.s1.json, keyed on the index, the units db and the code of this module). Pure logic here; the readers of the real
index are qscreens_input_src.py, the planted ones are in qscreens_input_selftest.py.
"""
import collections
import re

TICK, FILL, MOVE = 0x823BD358, 0x823BD788, 0x823BC968
ROLES = (('tick', TICK), ('fill', FILL), ('move', MOVE))
STEPS = (('smartmenu list step', 0x82842C08), ('ui list step', 0x82B49A70))
LAYOUT = 0x823C6668
RECORDERS = (0x82A1B948,)
GROUP_SHOW = 12      # the vtables of a group of identical classes named in a screen's text before `--all`
HUB_MAX = 3         # a ctor called by more ctors than this is a shared base: no link
OWN_MAX = 4         # a slot function in at most this many table words belongs to its class (not to a base shared by many)
SLOT_CAP = 700       # slots read per table, at most

STORE = re.compile(r'\[(?P<base>[^\[\]]+?)(?:\+(?P<off>\d+))?\]\s*=\s*0x(?P<val>[0-9A-Fa-f]{8})\b')
STEPPED = re.compile(r'\[in_r3\+(\d+)\]\s*=\s*\[in_r3\+\1\]\s*([+-])\s*1\b')
PRESS = re.compile(r'&\s*\[in_r3\+(\d+)\]')
BOUND = re.compile(r'\[in_r3\+(\d+)\]\s*\+\s*1\s*>=\s*\[in_r3\+(\d+)\]')
FLAGTEST = re.compile(r'if\s*\(\s*\[in_r3\+(\d+)\]\s*(?:!=|==)\s*0\s*\)')
MOVED = re.compile(r'\[in_r3\+(\d+)\]\s*=\s*\(\[in_r3\+\1\]\s*\|\s*\d+\)')
ARG = re.compile(r'\b(r\d+)=\[in_r3(?:\+(\d+))?\]')
THIS = re.compile(r'\bsub_%08X(?:\s*\([^)]*\))?\((?P<args>[^)]*)\)')
SHIFTED = re.compile(r'\[\(\(in_r5\+(\d+)\s*<<\s*2\)\s*\+\s*in_r3\)\]')


def hx(a):
    return '0x%08X' % a if a is not None else '?'


# ---------------------------------------------------------------- reading decomp text
def parse_stores(lines, is_table):
    """-> [(base, off, vt)]: the stores of a table address (a vtable the index knows) in a function's decomp lines"""
    out = []
    for ln in lines:
        m = STORE.search(ln)
        if m and is_table(int(m.group('val'), 16)):
            out.append((m.group('base'), int(m.group('off') or 0), int(m.group('val'), 16)))
    return out


def cursor_of(lines):
    """the cursor fields of a generic-move-shaped function, all offsets in the mixin; {} when the text has none of the pattern.
    press = the field ANDed with the mask table; axes = [{field, count, wrap}] for the fields it steps by +-1 (row first); moved = the flag word it ORs; gates = the fields
    tested before the first step"""
    if not lines:
        return {}
    press = collections.Counter(int(m.group(1)) for ln in lines for m in PRESS.finditer(ln))
    steps = []
    for i, ln in enumerate(lines):
        m = STEPPED.search(ln)
        if m and int(m.group(1)) not in [s[0] for s in steps]:
            steps.append((int(m.group(1)), i))
    if not steps:
        return {}
    pw = press.most_common(1)[0][0] if press else None
    axes = []
    for fld, i in steps:
        cnt = None
        for ln in lines:
            m = BOUND.search(ln)
            if m and int(m.group(1)) == fld:
                cnt = int(m.group(2))
                break
        wrap = None
        for ln in lines[i + 1:]:
            m = FLAGTEST.search(ln)
            if m and int(m.group(1)) not in (fld, cnt, pw):
                wrap = int(m.group(1))
                break
        axes.append({'field': fld, 'count': cnt, 'wrap': wrap})
    gates = []
    for ln in lines[:steps[0][1]]:
        m = FLAGTEST.search(ln)
        if m and int(m.group(1)) not in gates and int(m.group(1)) != pw:
            gates.append(int(m.group(1)))
    moved = next((int(m.group(1)) for ln in lines for m in [MOVED.search(ln)] if m), None)
    return {'press': pw, 'axes': axes, 'gates': gates, 'moved': moved}


def layout_args(lines):
    """-> [{layout, record, arg6}] one per call of the layout update in a draw's lines: the `[this+N]` field each argument reads (None = not a plain field)"""
    out = []
    rx = re.compile(r'\bsub_%08X\b[^(]*\((?P<args>.*)\)\s*$' % LAYOUT)
    for ln in lines or ():
        m = rx.search(ln)
        if not m:
            continue
        got = {r: int(o or 0) for r, o in ARG.findall(m.group('args'))}
        row = {'layout': got.get('r3'), 'record': got.get('r4'), 'arg6': got.get('r6')}
        if row not in out:
            out.append(row)
    return out


def this_shift(lines, callee):
    """the offset added to this when F's lines call `callee` (r3=in_r3 -> 0, r3=in_r3+K -> K, r3=in_r3-K -> -K); None when r3 is something else"""
    rx = re.compile(r'\bsub_%08X\b[^(]*\((?P<args>.*)\)\s*$' % callee)
    for ln in lines or ():
        m = rx.search(ln)
        if m:
            a = re.search(r'\br3=in_r3(?:([+-])(\d+))?(?=[,)]|$)', m.group('args'))
            return (-1 if a.group(1) == '-' else 1) * int(a.group(2) or 0) if a else None
    return None


def recorder_base(lines):
    """the offset of the element table a recorder writes: `[((in_r5+K << 2) + in_r3)]` -> 4 * K"""
    for ln in lines or ():
        m = SHIFTED.search(ln)
        if m:
            return 4 * int(m.group(1))
    return None


# ---------------------------------------------------------------- the row rule (lane ROWRULE): which element row k of the class draws
GETTER = 0x823BF6B8      # the layout's element getter: r3 = layout, r4 = element number
VAR = r'r\d+@[0-9A-F]{8}'
LOOPVAR = re.compile(r'\b(%s) = one of: @[0-9A-F]{8} (-?\d+), @[0-9A-F]{8} \1\+(\d+) \(previous iteration\)\s*$' % VAR)
WHILE = re.compile(r'\}\s*while \((%s)([+-]\d+)? < (?:(\d+)|\[in_r3\+(\d+)\])\);' % VAR)
CALLED = re.compile(r'\bsub_([0-9A-F]{8})\b[^(]*\((?P<args>.*)\)\s*$')
COUNT_STORE = re.compile(r'\[in_r3\+(\d+)\] = (\d+)\s+\(u32\)')


def call_r4(ln):
    """(callee, r4 text) of a call line; r4 None = the caller's own r4 passes through; (None, None) = no call"""
    m = CALLED.search(ln)
    if not m:
        return None, None
    for p in re.split(r', (?=[rf]\d+=)', m.group('args').split(')(')[-1]):
        if p.startswith('r4='):
            return int(m.group(1), 16), p[3:].strip()
    return int(m.group(1), 16), None


def wrapper_of(lines):
    """True when every call of a function is the getter with the function's own r4 (a thin getter wrapper)"""
    cs = [c for c in (call_r4(ln) for ln in lines or ()) if c[0] is not None]
    return bool(cs) and all(c == GETTER and r is None for c, r in cs)


def loop_rules(lines, frame, is_getter):
    """-> [rule] from one function's decomp lines: per counted loop whose var names getter elements, {kind static | field | stride | mixed, base, field, start,
    count (int | ['f', off, add]), tie, axis}; a loop-free function naming 3+ consecutive element numbers in call order is one rule with tie 'order'.
    frame = {'row', 'count', 'col', 'cols'}: the cursor fields as in_r3 offsets (absent = not known). Offsets in a rule are in_r3 offsets."""
    starts = {m.group(1): (int(m.group(2)), int(m.group(3))) for m in (LOOPVAR.search(ln) for ln in lines) if m}
    elems, imms, txt = collections.defaultdict(set), [], '\n'.join(lines)
    for ln in lines:
        c, r4 = call_r4(ln)
        if c is None or r4 is None or not is_getter(c):
            continue
        m = re.fullmatch(r'(%s)([+-]\d+)?' % VAR, r4)
        f = re.fullmatch(r'\((%s) \+ \[in_r3\+(\d+)\]\)|\(\[in_r3\+(\d+)\] \+ (%s)\)' % (VAR, VAR), r4)
        if re.fullmatch(r'-?\d+', r4):
            imms.append(int(r4))
        elif m and m.group(1) in starts:
            elems[m.group(1)].add(('k', None, int(m.group(2) or 0)))
        elif f and (f.group(1) or f.group(4)) in starts:
            elems[f.group(1) or f.group(4)].add(('f', int(f.group(2) or f.group(3)), 0))
    out = []
    for v, es in elems.items():
        s0, step = starts[v]
        b = next((m for m in (WHILE.search(ln) for ln in lines) if m and m.group(1) == v), None)
        d = int(b.group(2) or 0) if b else 0
        count = None if not b else int(b.group(3)) - s0 - d + 1 if b.group(3) else ['f', int(b.group(4)), 1 - s0 - d]
        k = re.escape(v) + ('' if s0 == 0 else '-%d' % s0 if s0 > 0 else r'\+%d' % -s0)
        tie = axis = None
        for ax, cur, n in (('row', frame.get('row'), frame.get('count')), ('col', frame.get('col'), frame.get('cols'))):
            if cur is not None and re.search(r'%s == \[in_r3\+%d\]|\[in_r3\+%d\] == %s(?![-+\d])' % (k, cur, cur, k), txt):
                tie, axis = 'cursor ==', ax
            elif n is not None and count == ['f', n, 0]:
                tie, axis = 'count bound', ax
            elif n is not None and isinstance(count, int) and any(int(a) == n and int(x) == count for a, x in COUNT_STORE.findall(txt)):
                tie, axis = 'count store', ax
            if tie:
                break
        e = min(es)
        kind = 'stride' if step != 1 else 'mixed' if len(es) != 1 else 'static' if e[0] == 'k' else 'field'
        out.append({'kind': kind, 'base': s0 + e[2], 'field': e[1], 'start': s0, 'count': count, 'tie': tie, 'axis': axis})
    if not elems and len(imms) >= 3 and imms == list(range(imms[0], imms[0] + len(imms))):
        out.append({'kind': 'static', 'base': imms[0], 'field': None, 'start': 0, 'count': len(imms), 'tie': 'order', 'axis': 'row'})
    return out


def cursor_elements(lines, frame, is_getter):
    """{(axis, base)}: the elements a function names AT the cursor, a getter call with r4 = [row / column field] + base (frame as in loop_rules)"""
    out = set()
    for ln in lines:
        c, r4 = call_r4(ln)
        m = re.fullmatch(r'\[in_r3\+(\d+)\]([+-]\d+)?', r4) if c is not None and r4 is not None and is_getter(c) else None
        for ax in ('row', 'col') if m else ():
            if frame.get(ax) == int(m.group(1)):
                out.add((ax, int(m.group(2) or 0)))
    return out


def row_rule(src, ctors, tables, mix_off, cursor, wmemo):
    """the class's row rule: the loops of its ctors and own slot functions (and one this-passing call below) that name getter elements; one rule when the
    cursor-tied ones agree (else the one in-order run), else kind 'unknown' with the reason. Offsets in the result are object offsets.
    A count tie (bound or store) counts only when one of the scanned functions also names the element [cursor field] + the same base
    (cursor_elements): a visibility pass over count elements fits a count tie too (sub_833B4A68 shows 68..68+count, one more than the rows)."""
    def is_getter(c):
        if c not in wmemo:
            wmemo[c] = c == GETTER or (set(src.callees_of(c)) == {GETTER} and wrapper_of(src.lines(c)))
        return wmemo[c]
    ax = (cursor or {}).get('axes') or []
    cur = {}
    for i, (cn, nn) in enumerate((('row', 'count'), ('col', 'cols'))[:len(ax)]):
        cur.update({n: mix_off + ax[i][f] for n, f in ((cn, 'field'), (nn, 'count')) if ax[i][f] is not None})
    cands, seen, named = [], set(), set()

    def scan(f, fr, depth):
        if fr is None or (f, fr) in seen:
            return
        seen.add((f, fr))
        cs = sorted(src.callees_of(f))
        below = [g for g in cs if depth and not is_getter(g) and any(is_getter(x) for x in src.callees_of(g))]
        if not any(is_getter(c) for c in cs) and not below:
            return
        ls = src.lines(f) or []
        named.update(cursor_elements(ls, {n: o - fr for n, o in cur.items()}, is_getter))
        for r in loop_rules(ls, {n: o - fr for n, o in cur.items()}, is_getter):
            r.update(func=f, field=r['field'] + fr if r['field'] is not None else None,
                     count=['f', r['count'][1] + fr, r['count'][2]] if isinstance(r['count'], list) else r['count'])
            cands.append(r)
        for g in below:
            sh = this_shift(ls, g)
            scan(g, fr + sh if sh is not None else None, depth - 1)
    for c in ctors:
        if c['base'] == 'in_r3':
            scan(c['func'], 0, 1)
    for toff, vt, words in tables:
        for f in words:
            if f not in (TICK, FILL, MOVE) and src.slot_count(f) <= OWN_MAX:
                scan(f, toff, 1)
    for r in cands:
        if r['tie'] in ('count bound', 'count store'):
            if r['kind'] == 'static' and (r['axis'], r['base']) in named:
                r['tie'] += ' + element at the cursor'
            else:
                r['untie'], r['tie'] = r['tie'], None
    tied = [r for r in cands if r['tie'] not in (None, 'order')]
    loose = [r for r in cands if r.get('untie')]
    if not tied and loose:
        r = loose[0]
        el = '%d' % r['base'] if r['field'] is None else '[obj+%d]' % r['field']
        return {'kind': 'unknown', 'func': r['func'],
                'why': 'a %s loop %s + k in sub_%08X, but no element at the cursor field is named: a count-sized decoration fits it too' % (r['untie'], el, r['func'])}
    tied = tied or [r for r in cands if r['tie'] == 'order']
    keys = {json_key({k: r[k] for k in ('kind', 'base', 'field', 'count', 'axis')}) for r in tied}
    if len(keys) != 1:
        return {'kind': 'unknown', 'why': '%d tied rules disagree' % len(keys) if keys else '%d element loops read, none tied to the cursor' % len(cands)}
    r = dict(tied[0])
    if r['kind'] in ('stride', 'mixed'):
        return {'kind': 'unknown', 'why': '%s loop in sub_%08X' % (r['kind'], r['func']), 'func': r['func']}
    return r


def rule_text(c):
    """the printed row rule: a ready row (static base + k), `unknown: run-time base` (a field + k), or `unknown (reason)`"""
    r = c.get('row_rule') or {}
    if r.get('kind') not in ('static', 'field'):
        return 'row rule: unknown (%s)' % r.get('why', 'not read')
    if r['tie'] == 'order':
        return 'row rule: unknown: an untied run %d + k, k < %d in call order (sub_%08X; no cursor field read: confirm it)' % (r['base'], r['count'], r['func'])
    n = r['count']
    ct = 'k < %d' % n if isinstance(n, int) else 'k < [obj+%d]%s' % (n[1], ' %+d' % n[2] if n[2] else '') if n else 'count not read'
    el = '%d + k' % r['base'] if r['kind'] == 'static' else 'unknown: run-time base [obj+%d]%s + k' % (r['field'], ' %+d' % r['start'] if r['start'] else '')
    return 'row rule: %s k -> element %s, %s (sub_%08X; tie: %s)' % (r['axis'], el, ct, r['func'], r['tie'])


# ---------------------------------------------------------------- the class table
def modal_slots(src):
    """({role: modal slot}, {role: [vtables]}) over the data words that point at each role function"""
    slot, holders = {}, {}
    for role, fn in ROLES + tuple((n, f) for n, f in STEPS):
        hs = src.holders(fn)
        holders[role] = sorted({t for t, _ in hs})
        if hs:
            slot[role] = collections.Counter(s for _, s in hs).most_common(1)[0][0]
    return slot, holders


def word_at(words, slot):
    return words[slot] if slot is not None and 0 <= slot < len(words) else None


def ctor_rows(src, vt):
    """-> [{func, unit, base, off, siblings [(off, vt)]}] the ctors of a vtable (functions that store it and sit in no table word), with the object-relative stores from their decomp"""
    rows = []
    for f in src.stores_of(vt):
        if src.slot_count(f):
            continue          # a destructor / a slot function resets its own table: not the maker
        st = parse_stores(src.lines(f) or [], src.is_table)
        mine = next(((b, o) for b, o, v in st if v == vt), None)
        row = {'func': f, 'unit': src.unit_of(f), 'base': mine[0] if mine else None, 'off': mine[1] if mine else None, 'siblings': []}
        if mine:
            row['siblings'] = sorted({(o, v) for b, o, v in st if b == mine[0] and v != vt})
        rows.append(row)
    return rows


def rect_sources(src, ctor_this, tables, draws, rec_callers):
    """-> (draws [{table, toff, slot, func, layout_fn, layout, record, arg6, this_ok}], highlight [{table, toff, slot, func, recorder, base}]) from the object's tables.
    tables = [(toff, vt, [slot functions])]; draws = {F: [G]} (layout update callers and their callers); rec_callers = {recorder: set of its callers}"""
    out, hi, seen = [], [], set()
    for toff, vt, words in tables:
        for k, f in enumerate(words):
            for g in draws.get(f, ()):
                a = layout_args(src.lines(g))
                sh = 0 if g == f else this_shift(src.lines(f), g)
                for r in a or [{'layout': None, 'record': None, 'arg6': None}]:
                    key = (f, g, r['layout'], r['record'], toff)
                    if key in seen:
                        continue
                    seen.add(key)
                    fix = (lambda v: v + toff + sh if v is not None and sh is not None else None)
                    out.append({'table': vt, 'toff': toff, 'slot': k, 'func': f, 'layout_fn': g, 'layout': fix(r['layout']), 'record': fix(r['record']),
                                'arg6': fix(r['arg6']), 'this_ok': sh is not None})
            for rc, callers in rec_callers.items():
                if f in callers:
                    rb = recorder_base(src.lines(rc))
                    sh = this_shift(src.lines(f), rc)
                    key = ('hi', f, rc, toff)
                    if key not in seen:
                        seen.add(key)
                        hi.append({'table': vt, 'toff': toff, 'slot': k, 'func': f, 'recorder': rc,
                                   'base': rb + toff + sh if rb is not None and sh is not None else None})
    return out, hi


def build(src):
    """-> {'slots': {role: slot}, 'classes': [class dict], 'steps': [...]}: the whole class table of the index (see the module docstring)"""
    slot, holders = modal_slots(src)
    vts = sorted(set(sum(holders.values(), [])))
    draws = src.layout_draws()
    rec_callers = {r: src.callers_of(r) for r in RECORDERS}
    cur_memo, wmemo = {}, {}
    classes = []
    for vt in vts:
        words = src.table_words(vt)
        kinds = [n for n, _ in ROLES + STEPS if vt in holders.get(n, ())]
        fns = {r: word_at(words, slot.get(r)) for r, _ in ROLES}
        mv = fns['move']
        if mv is not None and mv not in cur_memo:
            cur_memo[mv] = cursor_of(src.lines(mv) or [])
        ctors = ctor_rows(src, vt)
        mix = next((c for c in ctors if c['off'] is not None), None)
        tables = [(mix['off'], vt, words)] if mix else []
        for off, v in (mix['siblings'] if mix else ()):
            tables.append((off, v, src.table_words(v)))
        dr, hi = rect_sources(src, mix, tables, draws, rec_callers) if mix else ([], [])
        rr = row_rule(src, ctors, tables, mix['off'], cur_memo.get(mv, {}), wmemo) if mix else {'kind': 'unknown', 'why': 'no ctor store read'}
        own = sorted({u for toff, v, ws in tables for f in ws if src.slot_count(f) <= OWN_MAX for u in [src.unit_of(f)] if u is not None})
        units = sorted({c['unit'] for c in ctors if c['unit'] is not None} | set(own))
        classes.append({'vt': vt, 'kinds': kinds, 'rtti': src.rtti(vt), 'generic': all(fns[r] == fn for r, fn in ROLES),
                        'tick': fns['tick'], 'fill': fns['fill'], 'move': mv,
                        'ctors': [{'func': c['func'], 'unit': c['unit'], 'base': c['base'], 'off': c['off']} for c in ctors],
                        'mixin_off': mix['off'] if mix else None, 'object_vt': next((v for o, v in (mix['siblings'] if mix else ()) if o == 0), None),
                        'siblings': [list(s) for s in (mix['siblings'] if mix else [])],
                        'cursor': cur_memo.get(mv, {}), 'draws': dr, 'highlight': hi, 'row_rule': rr, 'units': units, 'ctor_units': sorted({c['unit'] for c in ctors if c['unit'] is not None})})
    by_ctor = collections.defaultdict(set)
    for c in classes:
        for ct in c['ctors']:
            by_ctor[ct['func']].add(c['vt'])
    links = collections.defaultdict(set)         # vt -> vts whose ctor this class's ctor calls, or whose ctor calls it (the host builds its tab bar)
    calls = {f: {g for g in src.callees_of(f) if g in by_ctor and g != f} for f in by_ctor}
    nbuilders = collections.Counter(g for gs in calls.values() for g in gs)
    for f, gs in calls.items():
        for g in gs:
            if nbuilders[g] > HUB_MAX:       # a base class every derived ctor calls (the mixin's own ctor, the page base): it joins nothing to its derived classes
                continue
            for v in by_ctor[f]:
                for w in by_ctor[g]:
                    if w != v:
                        links[v].add(w)
                        links[w].add(v)
    for c in classes:
        c['links'] = sorted(links.get(c['vt'], ()))
    steps = []
    for name, fn in STEPS:
        if holders.get(name):
            continue
        cs = sorted(src.callers_of(fn))
        if cs:
            steps.append({'step': fn, 'kind': name, 'callers': cs, 'units': sorted({src.unit_of(c) for c in cs if src.unit_of(c) is not None}),
                          'own_fields': src.written_fields(fn)})
    return {'slots': slot, 'classes': classes, 'steps': steps, 'counts': {r: len(holders.get(r, ())) for r, _ in ROLES + STEPS}}


# ---------------------------------------------------------------- selection
def classes_for(table, joined, show_all=False, top=6, unit=None, vt=None):
    """-> [(label, [(class or step, unit, how)])]: per screen the classes whose units meet the screen's; with unit / vt: that unit / vtable as the one entry"""
    cl, st = table['classes'], table['steps']
    if vt is not None:
        hit = [c for c in cl if vt == c['vt'] or vt in [s[1] for s in c['siblings']]]
        return [('vtable %s' % hx(vt), [(c, None, 'vtable', None) for c in hit])]
    if unit is not None:
        hit = [(c, unit, 'ctor' if unit in c.get('ctor_units', ()) else 'slot', None) for c in cl + st if unit in c['units']]
        return [('unit %d' % unit, hit)]
    by_unit = collections.defaultdict(list)
    for c in cl + st:
        for u in c['units']:
            by_unit[u].append(c)
    by_vt = {c['vt']: c for c in cl}
    by_cu = collections.defaultdict(list)
    for c in cl:
        for u in c['ctor_units']:
            by_cu[u].append(c)
    out = []
    for s in joined:
        us = s['units'] if show_all else s['units'][:top]
        rows, seen = [], set()
        for e in us:                                         # tier 1: a unit of the screen holds the class's ctor or one of its own slot functions
            for c in by_unit.get(e['unit'], ()):
                key = c['vt'] if 'vt' in c else ('step', c['step'])
                if key not in seen:
                    seen.add(key)
                    rows.append((c, e['unit'], 'ctor' if e['unit'] in c.get('ctor_units', ()) else 'slot', None))
        t1 = [r for r in rows if r[2] == 'ctor' and 'vt' in r[0]]
        for c0, u0, _, _ in t1:                              # tier 2: a ctor of the screen's class calls / is called by the ctor of another class (the host builds its tab bar)
            for w in c0.get('links', ()):
                if w in seen or w not in by_vt:
                    continue
                seen.add(w)
                rows.append((by_vt[w], u0, 'link', c0['vt']))
        for c0, u0, how, ref in [r for r in rows if r[2] == 'link']:     # tier 3: the other classes whose ctors sit in the linked class's unit
            for u in c0['ctor_units']:
                for c in by_cu.get(u, ()):
                    if c['vt'] not in seen:
                        seen.add(c['vt'])
                        rows.append((c, u, 'co-unit', c0['vt']))
        out.append((s['name'], rows))
    return out


# ---------------------------------------------------------------- text
def off(a):
    return 'this+%d' % a if a is not None else '?'


def cursor_text(c):
    cu = c.get('cursor') or {}
    if not cu:
        return 'cursor: own (%s)' % (('move override sub_%08X: no standard step pattern' % c['move']) if c.get('move') and c['move'] != MOVE else 'none read')
    mo = c.get('mixin_off')
    abs_ = (lambda f: ' (obj +%d)' % (f + mo)) if mo is not None else (lambda f: '')
    ax = []
    for name, a in zip(('row', 'col'), cu['axes']):
        ax.append('%s +%d%s%s%s' % (name, a['field'], abs_(a['field']), ' of +%s' % a['count'] if a['count'] is not None else '', ' wrap +%d' % a['wrap'] if a['wrap'] is not None else ''))
    return 'press +%s; %s' % (cu['press'], '; '.join(ax))


def rect_text(c):
    ds = c.get('draws') or []
    if not ds:
        return 'rects: unknown (no slot of the object reads a layout through sub_823C6668)'
    parts = []
    for d in ds[:2]:
        parts.append('layout %s record %s%s (draw sub_%08X%s, table %s at +%d)' % (
            off(d['layout']), off(d['record']), ' arg6 %s' % off(d['arg6']) if d['arg6'] is not None else '', d['func'],
            '' if d['func'] == d['layout_fn'] else ' -> sub_%08X' % d['layout_fn'], hx(d['table']), d['toff']))
    t = 'rects: ' + '; '.join(parts) + (' (+%d draws)' % (len(ds) - 2) if len(ds) > 2 else '')
    hi = c.get('highlight') or []
    t += '; highlight: ' + ('; '.join('element table %s (+4 * slot) recorded by sub_%08X from sub_%08X' % (off(h['base']), h['recorder'], h['func']) for h in hi[:2]) if hi else 'not read (group / record fields are set per class)')
    return t


def via_text(unit, how, ref):
    if how in ('vtable', None):
        return ''
    if how == 'link':
        return ' via unit %s ctor of vt %s (its ctor calls / is called by this one)' % (unit, hx(ref))
    if how == 'co-unit':
        return ' via unit %s, the ctor unit of the linked class vt %s' % (unit, hx(ref))
    return ' via unit %s %s' % (unit, how)


def class_lines(c, unit=None, how=None, ref=None, indent='  '):
    if 'vt' not in c:
        return [indent + '%s sub_%08X called from %s (unit %s): its own cursor; writes %s' % (c['kind'], c['step'], ', '.join('sub_%08X' % x for x in c['callers'][:4]),
                                                                       ', '.join(str(u) for u in c['units'][:4]), ', '.join(c['own_fields'][:8]) or '-')]
    ct = c['ctors'][0] if c['ctors'] else None
    head = '%s%s %s  [%s]%s' % (indent, 'mixin vt' if 'tick' in c['kinds'] or 'fill' in c['kinds'] else 'table vt', hx(c['vt']), ', '.join(c['kinds']), ('  class ' + c['rtti']) if c.get('rtti') else '')
    mix = ('mixin at %s' % off(c['mixin_off'])) if c['mixin_off'] is not None else 'mixin offset unknown (no ctor store read)'
    obj = ' object vt %s' % hx(c['object_vt']) if c['object_vt'] else ''
    tail = '  ctor %s unit %s%s' % ('sub_%08X' % ct['func'], ct['unit'], ' (+%d more)' % (len(c['ctors']) - 1) if len(c['ctors']) > 1 else '') if ct else '  no ctor found'
    gen = '' if c['generic'] else '  NOT generic: tick %s fill %s move %s' % (hx(c['tick']), hx(c['fill']), hx(c['move']))
    return [head + tail + via_text(unit, how, ref), '%s    %s;%s %s%s' % (indent, mix, obj, cursor_text(c), gen), '%s    %s' % (indent, rect_text(c)),
            '%s    %s' % (indent, rule_text(c))]


def group_key(c, how=None):
    if 'vt' not in c:
        return ('step', c['step'])
    d = c['draws'][0] if c['draws'] else {}
    return (how, c['mixin_off'], json_key(c['cursor']), d.get('layout'), d.get('record'), c['generic'], rule_text(c))


def json_key(x):
    import json
    return json.dumps(x, sort_keys=True)


def render(label, rows, show_all=False):
    lines = [label]
    if not rows:
        return lines + ['  no input class: no ctor / slot unit of any class is among its units']
    groups = collections.OrderedDict()
    for c, u, how, ref in rows:
        groups.setdefault(group_key(c, how), []).append((c, u, how, ref))
    for g in groups.values():
        c, u, how, ref = g[0]
        ls = class_lines(c, u, how, ref)
        lines += ls
        if len(g) > 1:
            more = g[1:] if show_all else g[1:GROUP_SHOW + 1]
            lines.append('      + %d more classes with the same mixin offset, cursor and rects: %s%s' % (
                len(g) - 1, ', '.join(hx(x[0].get('vt', x[0].get('step'))) for x in more), '' if show_all or len(g) <= GROUP_SHOW + 1 else ' ... (--all lists every one)'))
    return lines


def totals_line(table, shown, nscreens):
    n = collections.Counter(k for c in table['classes'] for k in c['kinds'])
    return ('input totals: %d classes (%s), %d call-only steps; %d with a ctor store read, %d with a rect source; %d of %d screens reach a class'
            % (len(table['classes']), ', '.join('%s %d' % kv for kv in sorted(n.items())), len(table['steps']), sum(1 for c in table['classes'] if c['mixin_off'] is not None),
               sum(1 for c in table['classes'] if c['draws']), shown, nscreens))


def run(joined, units, c, rx, a, table=None):
    """the `screens --input` verb: prints; returns 0. a = parsed args (input, unit, vt, all, json)"""
    import json
    if table is None:
        import qscreens_input_src as R
        table = R.load()
    uq = int(a.unit) if a.unit is not None else None
    vq = int(a.vt, 0) if a.vt else None
    view = [s for s in joined if not rx or rx.search(' | '.join([s['name']] + [h[0] for h in s['hits']]))]
    sel = classes_for(table, view, a.all, unit=uq, vt=vq)
    reach = sum(1 for _, r in sel if r)
    if a.json:
        print(json.dumps({'selection': [{'label': lab, 'classes': [{'class': c_, 'unit': u, 'how': h, 'ref': r_} for c_, u, h, r_ in rows]} for lab, rows in sel], 'slots': table['slots'],
                          'totals': {'classes': len(table['classes']), 'steps': len(table['steps']), 'counts': table['counts']}}, default=list))
        return 0
    for lab, rows in sel:
        if uq is None and vq is None and not rows and not rx:
            continue
        print('\n'.join(render(lab, rows, a.all)))
    print('shown %d of %d screens' % (len(sel), len(joined)) if uq is None and vq is None else 'shown %d entries' % len(sel))
    print(totals_line(table, reach, len(view)))
    print('(a class is joined to a screen by units, a heuristic cluster by link order: see q unit; `unknown` = nothing in the object reads it; modal slots %s)'
          % ', '.join('%s %s' % kv for kv in sorted(table['slots'].items())))
    return 0
