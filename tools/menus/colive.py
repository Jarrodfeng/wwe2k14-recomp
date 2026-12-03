r"""S114 COLIVE: every place the game turns two input mixins on together, joined with our mouse rules: a pair whose two pages BOTH have
main-State rows is flagged (the core keeps one page per State, the last one filled: src\mouse_mixin_page_rules.h NoteFill).

    py -I tools\menus\colive.py [--rules DUMP] [--func sub_X] [--verbose] [--report] [--no-known]
    py -I tools\menus\colive.py --selftest          (the planted twins: tools\menus\colive_selftest.py)
    exit 0 = the known pairs found, no pair flagged, none open; 1 = a pair flagged / open or a known pair missing; 2 = could not run

Why (S114, twice in one day): two mixins the game turns on in one path both had main-State rows, so the State followed the last fill
and every hover on the page the player points at missed: the Universe three-tab container 10050 and its tab page (TABSTRIP), and the
Create-a-Story calendar (planner 0x8205CAF8) with its month carousel 0x8205C990 built inline at P+496, both turned on by the planner's
state setter sub_82A80B28 (CALENDAR2). The core's form for the second page is a SIDE row (`Rule::side`, the side State).

What it reads (0 game runs; the q index, the vcall table of qx7 and the slicer's per-function facts):
  - the ENABLES: every call of mixin slot 6 (byte offset 24: sub_833CDDC0 sets the mixin's +216 to 1; the tick sub_823BD358 fills a
    mixin while it is on) and slot 5 (offset 20: sub_833CC7E0 sets it to 0) whose receiver is an object at a fixed offset of the
    function's `this` (this+X) or of the object a field of `this` points at ([this+Y]+X): the receiver as qx7 tracked it
    (`q vcall 24 --all`).
  - the HOLDER: the class of the function's `this`: a vtable it is a slot of, else (up to DEPTH caller levels) a caller that hands it its
    own `this` (+ a constant), the caller's tables. A slot of a MIXIN table means `this` is the mixin: the holder is its object.
  - the holder's LAYOUT: its own mixins (the input-class table of `q screens --vt`: an object may hold several), the pages its
    constructors build inline (a ctor call on this+K, or a vtable a ctor stores at this+K: q class subobjects) and the input pages its
    ctors and its own (or its mixin's) slot functions build on the heap (a call of an input class's ctor on a non-`this` object: a HELD
    page; a field [this+Y] is TIED to one when every store into it there is the one page built).
  - our rules: every kRules row (src\mouse_rules\*.inc via qscreens_classes.rule_rows, or a rules_dump text with --rules): page_vt,
    page_off, `side`, `gate_off`. A row finds a mixin at holder offset X when (page_vt, page_off) is (the holder, X), (a page at K, X - K)
    or (the mixin's own table, 0).
The pairs (each with the enabling function and sites):
  (a) TOGETHER: one function turns two different mixins on, the two sites on one path (one reaches the other in the function's block
      graph). Two sites in disjoint switch cases are no pair.
  (b) HOLDER: a function of a holder turns one of its pages' mixins on (inline or held) while another of the holder's own mixins is not
      turned off (slot 5) on a path with it. That the other mixin is on then is [L] (not read here).
  (c) LAYOUT: two mixins of one holder that both have main rows and no function pair above: whether the game has them on in one tick
      is not read by this tool; each must be settled from the code (SETTLED below, with its evidence) or fixed.
The verdict per pair: FLAG when both pages have a row and neither page's rows are all side rows (both main) or both are side only;
ok when one page's rows are all side rows; unserved when a page has no row (a fill with no row leaves the State alone: NoteFill clears
only its own page); settled when the pair is in SETTLED; open for a layout pair or a pair through an untied field.
Pure logic in analyse() (planted models in the selftest); gather() reads the index.
"""
import collections
import os
import re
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
for _p in (os.path.join(REPO, 'tools', 'q'), HERE):
    if _p not in sys.path:
        sys.path.insert(0, _p)

SLOT_ON, SLOT_OFF = 24, 20   # mixin slot 6 (sub_833CDDC0: +216 = 1) / slot 5 (sub_833CC7E0: +216 = 0), byte offsets
DEPTH = 3                    # caller levels searched for the class of a function's `this`
HOLDERS_MAX = 16             # a function reached from more tables is a shared base method: its holders are not read (said when it matters)
OWN_MAX = 4                  # a slot function in more table words is a shared base method (qscreens_input.OWN_MAX): no held page read in it
# The pairs known on 2026-12-03 (the twins): the tool must find them in the game, else its reading broke.
KNOWN = (
    # (function, holder object vt, mixin key A, mixin key B, why); a held key's page is not compared
    (0x82A80B28, 0x8205CAF8, ('own', 0x8205CAF8, 28), ('inline', 0x8205C990, 496), 'CALENDAR2: the planner + its month carousel'),
    (0x828D16C0, 0x82042C30, ('own', 0x82042C30, 28), ('held', None, 300), 'TABSTRIP: the container 10050 + its shown tab page'),
)
# Pairs settled from the code as never filling (with rows matching) in one tick: (holder vt, holder offset of mixin A, of mixin B) ->
# the evidence (docs\research\s114\COLIVE.md has the reads).
SETTLED = {
    # S114 COLIVE: the 12265 MATCH CONDITIONS page builds a 12262 participant grid inline at +432 (ctor sub_82A67D80 -> sub_82A5E540)
    # and never turns that grid's mixin (+460) on: the grid's one enabler sub_82A5EAD8 (state 0, +C0) is called only from the grid's
    # own slots 4 / 16 (sub_82A5FD28, sub_82A5FC20 and its sub_82A5ED90 / sub_82A5F600) and its mixin's slot 22 (sub_82A5FEF8, which
    # runs on a fill, so the mixin is on already); the page hands its +432 object only to grid slots 3 / 8 / 9 / 12 / 21 and
    # sub_82A5B448 / sub_82A5BEB8 / sub_82A5E540 / sub_82A92690 / sub_82A926D8 (q struct 0x8205B240 +432 passed_to), none of which
    # reaches sub_82A5EAD8 (q reach, depth 6), and no slot 4 / 16 call has a this+432 receiver of this class (q vcall 16 / 64 --all).
    (0x8205B240, 28, 460): 'never both on: the inline grid at +432 is never turned on (COLIVE)',
}
# The selftest's plants (each undoes one rule of analyse(); its twin must then fail): no_path (sites on disjoint paths pair anyway),
# side_blind (a side row counts as main), no_handoff (a holder that turns its other mixin off still pairs), no_handover (a layout pair
# whose functions hand the input over stays open).
PLANT = ''


def hx(a):
    return '0x%08X' % a


# ------------------------------------------------------------------------------------------------ receivers
_FIELD = re.compile(r'field\+(-?\d+) of (.*)$')
_ADD = re.compile(r'(.*)\+(-?\d+)$')


def parse_expr(s):
    """a qx7 receiver text -> (derefs, off) relative to the function's `this` ([[this+d0]+d1]... + off), or None (a global, an argument, a
    call result, unknown). `field+N of E` is the word at E+N; `E+N` adds N."""
    s = (s or '').strip()
    if s == 'this':
        return (), 0
    m = _FIELD.match(s)
    if m:
        inner = parse_expr(m.group(2))
        if inner is None:
            return None
        d, o = inner
        return d + (o + int(m.group(1)),), 0
    m = _ADD.match(s)
    if m:
        inner = parse_expr(m.group(1))
        if inner is None:
            return None
        return inner[0], inner[1] + int(m.group(2))
    return None


def site_object(recv, via_vt):
    """the object whose table the call read: via_vt (the table is the object's word 0) -> the receiver itself; else the receiver is the
    table word, read at object+N -> that object. -> (derefs, off) or None"""
    e = parse_expr(recv)
    if e is None:
        return None
    if via_vt:
        return e
    d, o = e
    if not d or o:
        return None
    return d[:-1], d[-1]


def shift(obj, c):
    """an object of the function's `this` seen from a `this` c bytes lower (the caller's / the holder's)"""
    d, o = obj
    return ((d[0] + c,) + d[1:], o) if d else ((), o + c)


# ------------------------------------------------------------------------------------------------ the analysis (pure)
# A layout: {'mixins': {X: {'kind': 'own' | 'inline', 'page', 'k', 'at', 'mvt', 'aliases': [(page vt, page_off)]}},
#            'held': [{'vt' (mixin), 'object', 'at'}], 'fields': {Y: held entry}}
# A mixin (as analyse() passes it): (key, mixin vt, page vt, at, aliases); key = ('own', holder, X) | ('inline', page, K) |
# ('held' | 'held?', page, Y).
def mixin_at(layout, obj):
    """the mixins a (shifted) object expression names in the holder's layout: [] when no known mixin; several for an untied field (one
    per held page class with that mixin offset: alternatives, never a pair among themselves)"""
    d, o = obj
    if not d:
        m = layout['mixins'].get(o)
        if m is None:
            return []
        key = ('own', m['page'], o) if m['kind'] == 'own' else ('inline', m['page'], m['k'])
        return [(key, m['mvt'], m['page'], m['at'], tuple(m['aliases']))]
    if len(d) == 1:
        def one(kind, c):
            return ((kind, c['object'], d[0]), c['vt'], c['object'], c['at'], ((c['object'], c['at']), (c['vt'], 0)))
        fc = (layout.get('fields') or {}).get(d[0])
        if fc is not None:      # the field the holder stores a page it built into: that page only
            return [one('held', fc)] if fc['at'] == o else []
        # a field no store ties to one page (a copy of one, set elsewhere): any held page with that mixin offset, each [L]
        return [one('held?', c) for c in layout['held'] if c['at'] == o]
    return []


def reach(blocks, a, b):
    """site b is reached from site a in the function's block graph (blocks: {start: {'end', 'preds'}}); one block counts when a <= b"""
    def blk(x):
        for s, v in blocks.items():
            if s <= x <= v['end']:
                return s
        return None
    ba, bb = blk(a), blk(b)
    if ba is None or bb is None:
        return True          # no block known: assume one path (a pair is then shown, never hidden)
    if ba == bb and a <= b:
        return True
    succ = collections.defaultdict(set)
    for s, v in blocks.items():
        for p, _k in v.get('preds') or []:
            succ[p].add(s)
    seen, todo = set(), list(succ[ba])
    while todo:
        x = todo.pop()
        if x == bb:
            return True
        if x in seen:
            continue
        seen.add(x)
        todo.extend(succ[x])
    return False


def one_path(blocks, a, b):
    if PLANT == 'no_path':
        return True
    return reach(blocks, a, b) or reach(blocks, b, a)


def rules_for(rules, m):
    """the rows that find mixin m: (page_vt, page_off) one of its aliases (page_off None = a named constant: any), or its own table"""
    _key, mvt, _page, _at, aliases = m
    out = []
    for r in rules:
        pv, po = r['page_vt'], r['page_off']
        if pv is None:
            continue
        if any(pv == v and (po is None or po == o) for v, o in aliases) or (mvt is not None and pv == mvt and po in (None, 0)):
            out.append(r)
    return out


def verdict(ra, rb):
    if not ra or not rb:
        return 'unserved'
    side = (lambda r: False) if PLANT == 'side_blind' else (lambda r: bool(r.get('side')))
    ma, mb = [r for r in ra if not side(r)], [r for r in rb if not side(r)]
    if ma and mb:
        return 'FLAG'
    if not ma and not mb:
        return 'FLAG'        # both side only: the side State then holds the two
    return 'ok'


def hold_off(m):
    kind, _page, k = m[0]
    return k if kind == 'own' else (k + m[3] if kind == 'inline' else None)


def settled_key(holder, ma, mb):
    xa, xb = hold_off(ma), hold_off(mb)
    if xa is None or xb is None:
        return None
    return (holder,) + tuple(sorted((xa, xb)))


def analyse(model, rules):
    """model = {'funcs': {f: {'holders': [(vt, shift, how)], 'sites': [(site, slot_off, (derefs, off))], 'blocks': {...}}},
                'layouts': {vt: layout}}
    -> [pair row]: {func, holder, how, kind ('together' / 'holder' / 'layout'), a, b (mixins), sites, rules_a, rules_b, verdict}"""
    rows, seen = [], set()

    def add(f, hvt, how, kind, ma, mb, sites):
        k = (hvt, tuple(sorted([ma[0], mb[0]], key=repr)))
        if k in seen:
            return
        seen.add(k)
        ra, rb = rules_for(rules, ma), rules_for(rules, mb)
        v = verdict(ra, rb)
        sk = settled_key(hvt, ma, mb)
        if v == 'FLAG' and sk in SETTLED:
            v = 'settled'
        elif v == 'FLAG' and (kind == 'layout' or (kind == 'together' and 'held?' in (ma[0][0], mb[0][0]))):
            v = 'open'       # not read here: settle it (SETTLED) or fix it (a holder pair through an untied field stays FLAG: the
            #                  field may hold any of its held pages, each in its turn)
        rows.append({'func': f, 'holder': hvt, 'how': how, 'kind': kind, 'a': ma, 'b': mb, 'sites': sites, 'rules_a': ra, 'rules_b': rb,
                     'verdict': v, 'settled': SETTLED.get(sk) if v == 'settled' else None})
    pend = []
    for f in sorted(model['funcs']):
        F = model['funcs'][f]
        blocks = F.get('blocks') or {}
        for hvt, c, how in F['holders']:
            lay = model['layouts'].get(hvt)
            if lay is None:
                continue
            on, off = [], []
            for site, slot, obj in F['sites']:
                for m in mixin_at(lay, shift(obj, c)):
                    (on if slot == SLOT_ON else off).append((site, m))
            for i, (sa, ma) in enumerate(on):
                for sb, mb in on[i + 1:]:
                    if sa == sb or ma[0][1:] == mb[0][1:] or ma[0] == mb[0]:
                        continue     # one call turns one object on (an untied field's candidate pages are alternatives, not a pair)
                    if one_path(blocks, sa, sb):
                        add(f, hvt, how, 'together', ma, mb, (sa, sb))
            owns = [mixin_at(lay, ((), x))[0] for x, v in sorted(lay['mixins'].items()) if v['kind'] == 'own']
            for sb, mb in on:
                for own in owns:
                    if mb[0] == own[0] or mb[0][0] == 'own':
                        continue
                    if PLANT != 'no_handoff' and any(mo[0] == own[0] and one_path(blocks, so, sb) for so, mo in off):
                        continue     # the holder hands the input over: its other mixin goes off
                    pend.append((f, hvt, how, 'holder', own, mb, (sb,)))
    tog = {(r['holder'], tuple(sorted([r['a'][0], r['b'][0]], key=repr))) for r in rows}
    for f, hvt, how, kind, ma, mb, sites in pend:
        if (hvt, tuple(sorted([ma[0], mb[0]], key=repr))) not in tog:
            add(f, hvt, how, kind, ma, mb, sites)
    # (c) layout pairs: two mixins of one holder, both with main rows, no function pair above; a HAND-OVER (every function that turns
    # one on turns the other off on a path with it, itself or every caller of it) is settled by the code read here
    events = collections.defaultdict(lambda: collections.defaultdict(list))     # holder -> function -> [(site, slot, mixin key)]
    for f, F in model['funcs'].items():
        for hvt, c, _how in F['holders']:
            lay = model['layouts'].get(hvt)
            if lay is None:
                continue
            for site, slot, obj in F['sites']:
                for m in mixin_at(lay, shift(obj, c)):
                    events[hvt][f].append((site, slot, m[0]))
    for hvt in sorted(model['layouts']):
        lay = model['layouts'][hvt]
        ms = [mixin_at(lay, ((), x))[0] for x in sorted(lay['mixins'])]
        for i, ma in enumerate(ms):
            for mb in ms[i + 1:]:
                ra, rb = rules_for(rules, ma), rules_for(rules, mb)
                if verdict(ra, rb) != 'FLAG' or (hvt, tuple(sorted([ma[0], mb[0]], key=repr))) in seen:
                    continue
                how = handover(model, events[hvt], ma[0], mb[0])
                if how:
                    seen.add((hvt, tuple(sorted([ma[0], mb[0]], key=repr))))
                    rows.append({'func': None, 'holder': hvt, 'how': 'its layout', 'kind': 'layout', 'a': ma, 'b': mb, 'sites': (),
                                 'rules_a': ra, 'rules_b': rb, 'verdict': 'settled', 'settled': how})
                    continue
                add(None, hvt, 'its layout', 'layout', ma, mb, ())
    return rows


def handover(model, ev, ka, kb):
    """'hand-over: ...' when every site turning ka on has kb turned off on a path with it (in its function, or in every caller of that
    function on a path with the call) and the same the other way, and both are turned on somewhere; else None"""
    if PLANT == 'no_handover':
        return None
    funcs = model['funcs']

    def offs(f, k):
        return [s for s, slot, key in ev.get(f, []) if slot == SLOT_OFF and key == k]

    def covered(f, s, k, depth=0):
        blocks = (funcs.get(f) or {}).get('blocks') or {}
        if any(one_path(blocks, s, so) for so in offs(f, k)):
            return True
        cs = (funcs.get(f) or {}).get('callers') or []
        return bool(cs) and depth < 2 and all(covered(cf, site, k, depth + 1) for cf, site, _c in cs)
    used = []
    for k_on, k_off in ((ka, kb), (kb, ka)):
        ons = [(f, s) for f, es in ev.items() for s, slot, key in es if slot == SLOT_ON and key == k_on]
        if not ons or not all(covered(f, s, k_off) for f, s in ons):
            return None
        used += ['sub_%08X' % f for f, _s in ons]
    return 'hand-over: every turn-on of one turns the other off (%s)' % ', '.join(sorted(set(used)))


def known_found(rows):
    """[(why, found)] for KNOWN: the pair is listed (any verdict)"""
    out = []
    for f, h, ka, kb, why in KNOWN:
        hit = False
        for r in rows:
            if r['func'] != f or r['holder'] != h:
                continue
            norm = {(k[0].rstrip('?'), None if k[0].startswith('held') else k[1], k[2]) for k in (r['a'][0], r['b'][0])}
            if ka in norm and kb in norm:
                hit = True
        out.append((why, hit))
    return out


# ------------------------------------------------------------------------------------------------ the real index
def load_rules(path=None):
    """[{name, page_vt, page_off (int or None = a named constant: any), side, gate}]"""
    if path:
        import cell_audit
        with open(path, encoding='utf-8') as fh:
            return [{'name': r['name'], 'page_vt': r['page_vt'], 'page_off': r['page_off'], 'side': bool(r.get('side')),
                     'gate': bool(r.get('gate_off'))} for r in cell_audit.parse_rules(fh.read())]
    import qscreens_classes
    out = []
    for r in qscreens_classes.rule_rows():
        try:
            po = int(str(r.get('page_off') or '0').strip().rstrip('uU'), 0)
        except ValueError:
            po = None
        fl = r.get('fields') or ''
        out.append({'name': r['name'], 'page_vt': r['page_vt'], 'page_off': po, 'side': bool(re.search(r'(^|; )side = true\b', fl)),
                    'gate': bool(re.search(r'(^|; )gate_off = ', fl)), 'file': r.get('file')})
    return out


def atoms(T, v, depth=0):
    """the values an expression of the slicer's facts may be: a join (phi) expanded into its inputs, else the expression itself"""
    if v is None:
        return set()
    if v[0] == 'phi' and depth < 4:
        out = set()
        for _p, x in (T.get('phis') or {}).get(v[2], {}).get(v[1], []):
            out |= atoms(T, x, depth + 1)
        return out
    return {v}


class Real:
    def __init__(self):
        import qnames
        import qslice
        import qx7
        import qscreens_classes
        self.qx7 = qx7
        con = qnames.ro(qnames.INDEX_DB)
        self.src = qslice.QSource(con)
        self.sl = qslice.Slicer(self.src)
        store = qscreens_classes.load()
        self.by_object, self.by_mixin, self.by_ctor = collections.defaultdict(list), {}, {}
        for e in store['classes']:
            c = {'vt': int(e['vt'], 16), 'object': int(e['object'], 16) if e.get('object') else None, 'at': e.get('at')}
            self.by_mixin[c['vt']] = c
            if c['object'] is not None and c['at'] is not None:
                self.by_object[c['object']].append(c)
            for fn, role in e.get('ctors') or []:
                if role == 'ctor':
                    self.by_ctor.setdefault(int(fn[4:], 16), c)
        self._lay, self._mix, self._ctors = {}, {}, {}

    def sites(self):
        """{func: [(site, slot_off, (derefs, off))]} of every slot-6 / slot-5 call on a this-relative object"""
        v = self.qx7.open_vdb()
        out = collections.defaultdict(list)
        for r in v.execute('SELECT site, func, off, via_vt, recv FROM vcall WHERE off IN (?, ?)', (SLOT_ON, SLOT_OFF)):
            obj = site_object(r['recv'], r['via_vt'])
            if obj is not None:
                out[r['func']].append((r['site'], r['off'], obj))
        return out

    def this_rel(self, T, e):
        """c when the expression e of T is T's own this + c, else None"""
        c, terms = self.sl.lin(T, e, None)
        if len(terms) == 1 and terms[0][0] == 1 and terms[0][2][2] == ('in', 'r3'):
            return c
        return None

    def this_shift(self, caller, site):
        """the constant c when the call at site hands the callee caller's own this + c as r3, else None"""
        S = self.sl.facts(caller)
        call = S['calls'].get(site - caller) if S else None
        if not call or call['regs'].get('r3') is None:
            return None
        return self.this_rel(S, call['regs']['r3'])

    def holders(self, f):
        """[(holder object vt, shift, how)]: f's offsets + shift are the holder's"""
        out, seen, front = [], set(), [(f, 0, 'sub_%08X' % f)]
        for _lvl in range(DEPTH + 1):
            nxt = []
            for g, c, how in front:
                if (g, c) in seen:
                    continue
                seen.add((g, c))
                vs = self.src.vslots(g)
                if vs:
                    for vt, idx in vs:
                        m = self.by_mixin.get(vt)
                        if m is not None and m['object'] is not None and m['at'] is not None:
                            out.append((m['object'], c + m['at'], '%s = slot %d of mixin %s' % (how, idx, hx(vt))))
                        else:
                            out.append((vt, c, '%s = slot %d of %s' % (how, idx, hx(vt))))
                    continue
                for caller, site, _k in self.src.callers(g):
                    c2 = self.this_shift(caller, site)
                    if c2 is not None:
                        nxt.append((caller, c + c2, 'sub_%08X <- sub_%08X%s' % (g, caller, ('+%d' % c2) if c2 else '')))
            front = nxt
        uniq = {}
        for vt, c, how in out:
            uniq.setdefault((vt, c), how)
        return [(vt, c, how) for (vt, c), how in sorted(uniq.items())]

    def slot_funcs(self, vt):
        """the functions of a vtable's slots (the words up to the first that is no function start)"""
        out, a = [], vt
        for _i in range(400):
            w = self.src.word(a)
            if not w or not self.src.func(w):
                break
            out.append(w)
            a += 4
        return out

    def this_callers(self, f):
        """[(caller, call site, c)]: the direct calls of f that hand it the caller's own this + c"""
        out = []
        for caller, site, _k in self.src.callers(f):
            c = self.this_shift(caller, site)
            if c is not None:
                out.append((caller, site, c))
        return out

    def mixins_of(self, vt):
        """the layout's mixins only (own and inline): {X: mixin entry}"""
        if vt in self._mix:
            return self._mix[vt]
        import qstruct
        mixins = {}
        owns = self.by_object.get(vt, [])
        for own in owns:
            mixins[own['at']] = {'kind': 'own', 'page': vt, 'k': 0, 'at': own['at'], 'mvt': own['vt'], 'aliases': [(vt, own['at'])]}
        try:
            ctors = qstruct.ctors_of(self.sl, self.src, vt)
        except Exception:        # noqa: BLE001 - a class qstruct cannot read: its own mixins only
            ctors = []
        inline = collections.defaultdict(set)     # K -> the vtables of the page at this+K (its ctor's, and any the holder stores over it)
        for f, _role in ctors:
            try:
                for c, v2, _callee, _rel in qstruct.ctor_calls_on_this(self.sl, self.src, f, vt):
                    if c > 0:
                        inline[c].add(v2)
            except Exception:    # noqa: BLE001
                pass
        try:
            for o, v2, _f in qstruct.subobjects(self.sl, self.src, vt, ctors):
                if o > 0 and v2 not in self.by_mixin:
                    inline[o].add(v2)
        except Exception:        # noqa: BLE001
            pass
        for k in sorted(inline):
            for v2 in sorted(inline[k]):
                for e in self.by_object.get(v2, []):
                    x = k + e['at']
                    if x not in mixins:
                        mixins[x] = {'kind': 'inline', 'page': v2, 'k': k, 'at': e['at'], 'mvt': e['vt'], 'aliases': [(vt, x)]}
        for x, m in mixins.items():     # every page sitting below the mixin may name it (the holder stores its own page vtable over it)
            for k in inline:
                if 0 < k < x:
                    m['aliases'] += [(v2, x - k) for v2 in sorted(inline[k]) if (v2, x - k) not in m['aliases']]
        self._mix[vt] = mixins
        self._ctors[vt] = ctors
        return mixins

    def layout(self, vt):
        if vt in self._lay:
            return self._lay[vt]
        mixins, held, fields = self.mixins_of(vt), [], {}
        owns, ctors = self.by_object.get(vt, []), self._ctors[vt]
        # held pages: built (an input class's ctor on a non-`this` object) in the real ctors, the holder's own slot functions and its
        # mixins' (their `this` is the mixin: + its offset); a slot function in more than OWN_MAX table words is a shared base method
        work = [(f, 0) for f, role in ctors if role == 'ctor']
        for tvt, sh in [(vt, 0)] + [(o['vt'], o['at']) for o in owns]:
            for fn in self.slot_funcs(tvt):
                if len(self.src.vslots(fn)) <= OWN_MAX:
                    work.append((fn, sh))
        ties, pages, done = {}, {}, set()
        for f, sh in work:
            if f in done:
                continue
            done.add(f)
            T = self.sl.facts(f)
            if T is None:
                continue
            built = {}       # an atom of the value a ctor call got as r3 (or returned) -> the pages it built
            for rel, call in sorted(T.get('calls', {}).items()):
                e = self.by_ctor.get(call.get('t'))
                if e is None or e['object'] in (vt, None) or call['regs'].get('r3') is None:
                    continue
                if self.this_rel(T, call['regs']['r3']) is None:
                    if e not in held:
                        held.append(e)
                    pages[e['object']] = e
                    for a in atoms(T, call['regs']['r3']) | {('ret', rel, 'r3')}:
                        built.setdefault(a, set()).add(e['object'])
            for s in T.get('stores', []):
                if s.get('stk') is not None or s['val'][0] == 'c':
                    continue
                c = self.this_rel(T, s['af'])
                if c is None:
                    continue
                c += sh
                tie = ties.setdefault(c, [set(), False])
                for a in atoms(T, s['val']):
                    if a[0] == 'c':
                        continue
                    if a in built:
                        tie[0] |= built[a]
                    else:
                        tie[1] = True     # a value no ctor call of this function built (a copy of another field)
        for c, (objs, loose) in ties.items():
            if len(objs) == 1 and not loose:     # every store into this field is the one page built
                fields[c] = pages[next(iter(objs))]
        self._lay[vt] = {'mixins': mixins, 'held': held, 'fields': fields}
        return self._lay[vt]

    def blocks(self, f):
        T = self.sl.facts(f)
        return (T or {}).get('blocks') or {}


def gather(src, only=None):
    """the model analyse() reads, from the real index; also the counts of what it could not place"""
    model = {'funcs': {}, 'layouts': {}, 'shared': [], 'unplaced': []}
    for f, sites in sorted(src.sites().items()):
        if only is not None and f != only:
            continue
        objs = {s[2] for s in sites if s[1] == SLOT_ON}     # a function with turn-offs only is kept: a hand-over may rest on it
        hs = src.holders(f)
        if len(hs) > HOLDERS_MAX:
            if len(objs) > 1:        # one object turned on can pair only with a holder's other mixin: a shared base method has none read
                model['shared'].append(f)
            continue
        good = [h for h in hs if src.layout(h[0])['mixins'] or src.layout(h[0])['held']]
        if not good:
            if len(objs) > 1:
                model['unplaced'].append(f)
            continue
        model['funcs'][f] = {'holders': good, 'sites': sites, 'blocks': src.blocks(f), 'callers': src.this_callers(f)}
        for h in good:
            model['layouts'][h[0]] = src.layout(h[0])
    if only is None:      # every holder with two or more mixins (the layout pairs), whether or not a function above reached it
        for obj in sorted(getattr(src, 'by_object', {})):
            ms = src.mixins_of(obj)
            if len(ms) > 1 and obj not in model['layouts']:
                model['layouts'][obj] = {'mixins': ms, 'held': [], 'fields': {}}
    return model


# ------------------------------------------------------------------------------------------------ report
def mtext(m):
    key, mvt, page, at, _al = m
    kind, _p, k = key
    where = {'own': 'own +%d' % k, 'inline': 'inline at +%d' % k, 'held': 'held [+%d]' % k, 'held?': 'held? [+%d] (field not tied)' % k}[kind]
    return '%s page %s mixin %s (at +%d)' % (where, hx(page) if page else '?', hx(mvt) if mvt else '?', at)


def rtext(rs):
    return ', '.join('%s%s%s' % (r['name'], ' (side)' if r.get('side') else '', ' (gated)' if r.get('gate') else '') for r in rs) or 'no row'


def run(rules, src, only=None, verbose=False, known=True, out=print):
    model = gather(src, only)
    rows = analyse(model, rules)
    n = collections.Counter(r['verdict'] for r in rows)
    for r in rows:
        if r['verdict'] in ('FLAG', 'open') or verbose:
            line = '%s %s holder %s (%s, %s): %s [%s] + %s [%s]%s%s' % (
                'FAIL' if r['verdict'] in ('FLAG', 'open') else r['verdict'], ('sub_%08X' % r['func']) if r['func'] else '-', hx(r['holder']),
                r['kind'], r['how'], mtext(r['a']), rtext(r['rules_a']), mtext(r['b']), rtext(r['rules_b']),
                ('; sites ' + ' '.join(hx(s) for s in r['sites'])) if r['sites'] else '', ('; ' + r['settled']) if r['settled'] else '')
            out(line + ('' if r['verdict'] != 'open' else '  [open: settle it from the code, SETTLED]'))
    missing = []
    if known and only is None:
        for why, hit in known_found(rows):
            if not hit:
                missing.append(why)
                out('FAIL known pair not found: %s' % why)
    if verbose:
        for f in model['shared']:
            out('shared sub_%08X: a base method of more than %d tables turns two objects on (its holders not read)' % (f, HOLDERS_MAX))
        for f in model['unplaced']:
            out('unplaced sub_%08X: turns two objects on, no holder with an input page found (receivers of no known input class)' % f)
    out('colive: %d functions with a holder, %d pairs: %d flagged, %d open, %d settled, %d ok (one side row), %d unserved (a page with no '
        'row); %d shared base functions and %d with no input holder turn two objects on (not placed)%s' % (
            len(model['funcs']), len(rows), n['FLAG'], n['open'], n['settled'], n['ok'], n['unserved'], len(model['shared']),
            len(model['unplaced']), ('; known pairs missing: %d' % len(missing)) if missing else ''))
    return rows, missing


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(prog='colive', description=__doc__.split('\n')[0])
    ap.add_argument('--rules', help='a saved rules_dump output (default: the rows of src\\mouse_rules\\*.inc)')
    ap.add_argument('--func', help='only this function (sub_X)')
    ap.add_argument('--verbose', action='store_true', help='print every pair (ok / unserved too) and what was not placed')
    ap.add_argument('--report', action='store_true', help='exit 0 even when a pair is flagged')
    ap.add_argument('--no-known', action='store_true', help='do not require the known pairs (KNOWN)')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--plant', choices=('no_path', 'side_blind', 'no_handoff', 'no_handover'),
                    help='undo one rule of analyse() (the proof\'s planted fault)')
    a = ap.parse_args(argv)
    if a.selftest:
        import colive_selftest
        return colive_selftest.main()
    global PLANT
    PLANT = a.plant or ''
    only = int(a.func.replace('sub_', '').replace('0x', ''), 16) if a.func else None
    try:
        src = Real()
    except Exception as ex:      # noqa: BLE001
        print('colive: cannot read the index: %s' % ex)
        return 2
    rows, missing = run(load_rules(a.rules), src, only, a.verbose, not a.no_known)
    bad = any(r['verdict'] in ('FLAG', 'open') for r in rows) or bool(missing)
    return 0 if a.report or not bad else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
