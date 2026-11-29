r"""qreadrole_extra (S112 lane ROLESHEET2): the three facts a role sheet lacked, from the index and the string tables (no model, no body of code).

A blind audit of 20 role readings found every PARTLY one short of the same facts (the role sheet showed only what earlier part readings saw):
  not seen   the unit's biggest functions that NO reading cites (the unit's real subject can sit there): their `q decomp` header (qreaddeep.func_block, body omitted) + strings
  text ids   the localised text ids the unit's code PASSES to a text consumer (qreadrole_ids.passed_ids: the immediate reaches the call of GetString or a function seen calling it), with
             their text as `q text` gives it; when no consumer is known the old rule (any immediate equal to an id) stays, marked as chance-prone
  classes    `Class::member` tokens of the unit's strings (qreadrole_ids.classes_of_strings) plus the RTTI class names of the vtables its functions are slots of or build (Havok only)
qreadrole.compose stays pure: it prints the dict keys unseen / text_ids / classes that the loaders here fill. Lookups (the string table, the vtable map)
are built ONCE per pick (Lookups), never per unit.
"""
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

SHARE = 0.20            # an uncited function holding this share of the unit's non-trivial instructions is shown ...
TOP = 3                 # ... and so are the unit's TOP biggest non-trivial functions when no reading cites them
MAX_UNSEEN = 6          # functions in the section (the rest are counted)
HEAD_LINE_CHARS = 500   # one header line (the calls line of a big function runs to 5 KB) is cut here
HEAD_LINES = 24       # decomp header lines kept per function
MAX_STRINGS_EACH = 6
SECTION_BYTES = 9000    # byte cap of the whole `not seen` section
MAX_TEXT_IDS = 12
MIN_TEXT_ID = 1000
MAX_CLASSES = 12
TEXT_OPS = ('li', 'lis+ori')


# ---------------------------------------------------------------- pure picks
def unseen_pick(table, cited, trivial=(), accessor=(), share=SHARE, top=TOP):
    """-> [(addr, insns)] biggest first: the unit's non-trivial, non-accessor functions that `cited` (a set of addresses) does not hold, kept when they hold
    >= share of the unit's non-trivial instructions or are among the `top` biggest of the unit"""
    live = [(a, n) for a, n, cls in table if cls not in trivial and cls not in accessor]
    total = sum(n for _a, n in live) or 1
    big = {a for a, _n in sorted(live, key=lambda x: (-x[1], x[0]))[:top]}
    return sorted([(a, n) for a, n in live if a not in cited and (n >= share * total or a in big)], key=lambda x: (-x[1], x[0]))


def text_ids_chance(imm_rows, members, texts, min_id=MIN_TEXT_ID, ops=TEXT_OPS):
    """FALLBACK when no text consumer is known: [(id, sites, text)] most used first: imm_rows (func, site, value, op) of the unit's range; a value counts when its op loads an
    immediate, the function is a member and the value is an id of `texts` ({id: text}). A number can equal an id by chance."""
    sites = {(v, f, s) for f, s, v, op in imm_rows if f in members and op in ops and v >= min_id and v in texts}
    uses = collections.Counter(v for v, _f, _s in sites)
    return [(v, c, texts[v]) for v, c in sorted(uses.items(), key=lambda kv: (-kv[1], kv[0]))]


def classes_of(imm_rows, slot_rows, members, vtmap):
    """[(class, slots, builds)] most used first: slot_rows (vt, func) of the unit's functions (the function IS a virtual of the class); imm_rows (func, site, value, op) whose value is
    a vtable address of vtmap {vt: class name} (the function builds the vtable into an object)"""
    slots, builds = collections.Counter(), collections.Counter()
    for vt, f in slot_rows:
        if f in members and vt in vtmap:
            slots[vtmap[vt]] += 1
    for f, _s, v, op in imm_rows:
        if f in members and v in vtmap and op.startswith('lis'):
            builds[vtmap[v]] += 1
    names = set(slots) | set(builds)
    return [(c, slots[c], builds[c]) for c in sorted(names, key=lambda c: (-(slots[c] + builds[c]), c))]


# ---------------------------------------------------------------- the section texts (compose calls these)
def unseen_lines(unseen, n_left, n_funcs_cited_total=None):
    """lines of the `== not seen by any reading` section from unseen [(addr, insns, name, header_lines, strings)]"""
    out = ['== not seen by any reading (%d function%s of the unit that no reading cites, biggest first, header only: fields, calls, constants, shape; no body; '
           'q decomp ADDR for the code)' % (len(unseen) + n_left, '' if len(unseen) + n_left == 1 else 's')]
    for a, n, name, head, strs in unseen:
        out.append('-- %08X %dB %di %s' % (a, n * 4, n, name or '-'))
        out += ['   ' + h for h in head]
        out.append('   strings: ' + (' | '.join('"%s"' % s for s in strs) if strs else 'none'))
    if n_left:
        out.append('(%d more uncited function%s left out: each holds under %d%% of the unit and is not among its %d biggest, or the section cap was reached)' %
                   (n_left, '' if n_left == 1 else 's', int(SHARE * 100), TOP))
    return out


def text_lines(text_ids, n_more, chance=False):
    if chance:
        out = ['== text ids (%d shown: immediates equal to an id of the string tables, resolved as `q text ID` does; NO text consumer was found in the index, so a number can match an id by chance)' % len(text_ids)]
    else:
        out = ['== text ids (%d shown: ids the unit\'s code passes to GetString or to a function seen calling it, resolved as `q text ID` does; an id stored in a record and looked up later is not found)' % len(text_ids)]
    out += ['  %d x%d "%s"' % (i, n, re.sub(r'\s+', ' ', t)[:100]) for i, n, t in text_ids]
    if n_more:
        out.append('  (%d more ids not shown)' % n_more)
    return out


def class_lines(classes, n_more):
    """classes [(name, detail)]"""
    out = ['== classes (`Class::member` names in the unit\'s own strings, and the RTTI classes of its vtables where the index has them: Havok only)']
    out += ['  %s: %s' % (c, d) for c, d in classes]
    if n_more:
        out.append('  (%d more classes not shown)' % n_more)
    return out


# ---------------------------------------------------------------- the real lookups, built once per pick
class Lookups:
    """the string table (lang 0, `q text`'s tables, loaded on first use) and the vtable -> RTTI class map; ix = the index connection"""

    def __init__(self, ix):
        self.ix = ix
        self._texts = None
        self._vt = None
        self._cons = {}

    def vtmap(self):
        if self._vt is None:
            self._vt = dict(self.ix.execute('select v.vt, c.name from rtti_vtable v join rtti_class c on c.td=v.td'))
        return self._vt

    def texts(self):
        if self._texts is None:
            self._texts = load_texts()
        return self._texts

    def consumers(self, static=True):
        """(text consumer addresses, GetString call sites: observed, and with static those the vcall index names GetString a target of), built once per mode; ({}, {})
        when the seen db is not there. static=False: the observed sites only (q screens' `seen` tier is the observed one, its slot24 tier the inferred one: S111
        GLOBCLASS review)"""
        if static not in self._cons:
            import qreadrole_cons
            import qreadrole_ids
            import qseen
            try:      # CONSUMERCLOSE: the fixpoint set, cached per index / seen / vcall stamp (consumers.s1.<mode>.json)
                self._cons[static] = qreadrole_cons.cached(self.ix, static, lambda: qreadrole_ids.consumers_of(
                    self.ix, qseen.callers_of(qreadrole_ids.GETSTRING), static_sites(qreadrole_ids.GETSTRING) if static else (), self.listing))
            except (qseen.SeenError, OSError):
                self._cons[static] = (set(), set())
        return self._cons[static]

    def listing(self, addr):
        """the instructions of one function from the generated listing (qdecomp.read_listing), [] when it cannot be read"""
        import qdecomp
        r = self.ix.execute('select name, file, line from funcs where addr=?', (addr,)).fetchone()
        if not r or not r[1]:
            return []
        try:
            return qdecomp.read_listing(os.path.join(qdecomp.GEN, r[1]), r[2], r[0], addr)[0]
        except (qdecomp.DecompError, OSError):
            return []


def static_sites(target):
    """S111 GLOBCLASS: the indirect call sites the vcall index (vcall.s<N>.db icall_target: exact, narrow or a candidate set) names `target` a target of; an empty set
    when the table is not there (read only, never built here: qseen.vdb_file)"""
    import sqlite3
    import qseen
    p = qseen.vdb_file()
    if not p or not os.path.exists(p):
        return set()
    try:
        c = sqlite3.connect(f'file:{p}?mode=ro', uri=True)
        try:
            return {s for (s,) in c.execute('SELECT DISTINCT site FROM icall_target WHERE target = ?', (target,))}
        finally:
            c.close()
    except sqlite3.Error:
        return set()


def load_texts(lang=0):
    """{text id: string} of the English tables of every string pack, base pack first (an id the base pack holds is never overridden: qgx.cmd_text stops at the first pack with a hit);
    {} when the game files are not there"""
    import qgx
    out = {}
    try:
        pac = qgx._wm30_pac()
        for _label, path in qgx.string_pacs():
            if not os.path.exists(path):
                continue
            data = pac.load(path)
            for nm, st, sz in qgx.epac_dir(data):
                if nm[2:] != '%02d' % lang:
                    continue
                for _p, leaf in pac.walk(qgx.epac_entry(data, st, sz)):
                    for tid, t in qgx.parse_text_table(leaf).items():
                        out.setdefault(tid, t)
    except (qgx.GxError, OSError):
        return out
    return out


def unit_extra(ctx, uid, table, cited, lk, con, trivial, accessor):
    """-> dict(unseen, n_unseen_left, text_ids, n_text_more, classes, n_class_more) of one unit from the real index; con = qreaddeep.connect() (opened once per pick)"""
    import qreaddeep
    lo, hi = ctx.units.execute('select lo,hi from unit where unit_id=?', (uid,)).fetchone()
    members = {a for a, _n, _c in table}
    names = {a: ctx.label(a) for a, _n, _c in table}
    pick = unseen_pick(table, cited, trivial, accessor)
    shown, size = [], 0
    for a, n in pick[:MAX_UNSEEN]:
        strs, seen = [], set()
        for (t,) in ctx.ix.execute('select s.text from strrefs r left join strings s on s.addr=r.addr where r.func=? order by r.addr', (a,)):
            t = re.sub(r'\s+', ' ', t or '')[:60]
            if t and t not in seen:
                seen.add(t)
                strs.append(t)
        head = [h.strip('\n') for h in qreaddeep.func_block(con, a, omit_body=True)]       # S111: the 6000-byte skip that stood in for DECOMPBLOW is removed (q decomp walks each join once)
        head = [h for h in head if not h.strip().startswith('body omitted')]
        head = [h if len(h) <= HEAD_LINE_CHARS else h[:HEAD_LINE_CHARS] + ' ... (+%d chars: q decomp sub_%08X --fields)' % (len(h) - HEAD_LINE_CHARS, a) for h in head]
        if len(head) > HEAD_LINES:
            head = head[:HEAD_LINES] + ['  ... %d more header lines: py tools\\q\\q.py decomp sub_%08X --fields' % (len(head) - HEAD_LINES, a)]
        item = (a, n, names.get(a), head, strs[:MAX_STRINGS_EACH])
        cost = sum(len(x) + 1 for x in head) + sum(len(x) + 4 for x in item[4]) + 60
        if shown and size + cost > SECTION_BYTES:
            break
        shown.append(item)
        size += cost
    imms = ctx.ix.execute('select func, site, value, op from imms where func between ? and ?', (lo, hi)).fetchall()
    slots = ctx.ix.execute('select vt, func from rtti_slot where func between ? and ?', (lo, hi)).fetchall()
    import qreadrole_ids
    texts = lk.texts()
    cons, sites = lk.consumers()
    cand = {f for f, _s, v, op in imms if f in members and op in TEXT_OPS and v in texts}      # only a function holding an immediate that is an id is read from the listing
    if cons and len(cons) > len(qreadrole_ids.WRAPPERS) + 1:
        passed = [p for f in sorted(cand) for p in qreadrole_ids.passed_ids(lk.listing(f), cons, sites, texts)]
        tids, chance = text_ids_of_passed(passed, texts), False
    else:
        tids, chance = (text_ids_chance(imms, members, texts) if cand else []), True
    strs = [t for f, t in ctx.ix.execute('select r.func, s.text from strrefs r left join strings s on s.addr=r.addr where r.func between ? and ?', (lo, hi)) if f in members and t]
    cls = merge_classes(qreadrole_ids.classes_of_strings(strs), classes_of(imms, slots, members, lk.vtmap()))
    return {'unseen': shown, 'n_unseen_left': len(pick) - len(shown), 'text_ids': tids[:MAX_TEXT_IDS], 'n_text_more': max(0, len(tids) - MAX_TEXT_IDS), 'text_chance': chance,
            'classes': cls[:MAX_CLASSES], 'n_class_more': max(0, len(cls) - MAX_CLASSES)}


def text_ids_of_passed(passed, texts):
    import qreadrole_ids
    return qreadrole_ids.text_ids_of(passed, texts)


def merge_classes(from_strings, rtti):
    """[(name, detail)] most used first: from_strings Counter {class: strings naming it}, rtti [(class, virtuals, builds)] (classes_of)"""
    d = collections.defaultdict(list)
    for c, n in from_strings.items():
        d[c].append(('%d string%s name it (`%s::`)' % (n, '' if n == 1 else 's', c), n))
    for c, s, b in rtti:
        d[c].append(('RTTI: %d virtual function%s of the unit, %d site%s that build its vtable' % (s, '' if s == 1 else 's', b, '' if b == 1 else 's'), s + b))
    rows = [(c, '; '.join(t for t, _w in parts), sum(w for _t, w in parts)) for c, parts in d.items()]
    return [(c, t) for c, t, _w in sorted(rows, key=lambda r: (-r[2], r[0]))]
