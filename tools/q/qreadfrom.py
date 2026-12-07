r"""q read pick --from (S111 lane SYSPICK): every function unit a game SYSTEM reaches from its entry functions, one fact sheet per unit.

    py tools/q/q.py read pick --from ENTRY[,ENTRY...] [--depth 3] [--k 25] [--out DIR] [--count] [--with-read] [--recall DB.json]

ENTRY = a function address (0x82866D80, sub_82866D80, 82866D80). Mechanical, no model: the point is to hand the whole system to
cheap sheet-readers (.claude/agents/sheet-reader.md) before narrow probes settle the parts.
    --callers-of / --from also take LO-HI (every function starting in [LO, HI): 82CA0000-82D00000) and @FILE (a list of addresses and
    ranges, whitespace / comma separated, `#` comments); --range LO-HI is --callers-of LO-HI. S111 REACHSCALE: 1240 gates, depth 3, count in
    seconds: the call graph and the unit map load once per call, the closure is set-based, the class tables load by one sorted pass.

  seeds     the entry functions; their units are the first units of the batch.
  walk      callees of each reached function, level by level up to --depth: direct edges (index.db call / tail), OBSERVED indirect
            (seen.s1.db) and STATIC indirect (vcall.s*.db icall_target). A reached function adds its unit (units of 1-2 functions too),
            and every function of an added unit joins the walk (--expand all, the default; seed | none are narrower, see reach()).
  classes   (--classes on|off, default on) a reached function that builds the address of a table (a constructed class: imms lis+addi /
            lis+ori of an index `tables` start) brings every code word of that table into the walk at its own depth: page bodies, thumbnail
            and camera objects are reached through vtables, never by a call. The ctor's store to +0 is not checked.
  direction callees only: a unit is never reached because it CALLS a reached function (the report counts those units: cut by direction).
  --match   W1,W2: the precision proxy, how many reached units' stored readings mention one of the words.
  library   a unit is cut (not listed, not walked through) when its functions are called from more than --k (default 25) distinct units
            OUTSIDE the units reached so far: memcpy, the allocator, the draw submit. The cut is a heuristic and is printed by unit name.
  middleware (--middleware on|off, default on) a unit of the Havok LIBRARY is cut like a library unit (S115 HAVOKCUT, havok_blocks):
            in address order, a stretch runs from a qlib Havok unit (how = strings) to the last one before the next unit that names
            something else (a game name, a lua binding, a non-Havok RTTI class, another library); every unit of the stretch is cut,
            evidence or not, when the stretch lies inside the library span: from the first stretch holding a Havok source path
            (hk*.cpp / hcl*.cpp, the library's own file strings) to the last. A unit with no Havok label of its own is cut only between
            the first and the last source-path unit: past it the linker puts every object's initializers and other libraries (the
            game's shader-name registrations, kernel timer wrappers), where an address says nothing. Game code that drives Havok sits
            outside that span (CGameHavokAction 4610, CHavokMotionControlStation 6779) or between game names inside it, and is walked.
            The report prints `cut as middleware: N units`.
  path      every sheet's second line: `reached: depth D from sub_SEED via sub_PARENT (unit U)` (entries: `reached: depth 0 (entry)`); a unit
            first reached through a class slot ends `(unit U; class slot: sub_PARENT builds the table that holds it)`: that parent does not
            call it and sits at the same depth (cae entries: 118 of 305 non-entry units).
  output    sheets for units with no stored reading (DIR/<unit>.txt) and batch.txt in PRIORITY order (S112 BATCHPRIO, qprio.py: entries /
            dispatchers, then units our code touches, then units recent notes / claims cite, then the rest by depth; a `tier N: ...` column
            per line; `--order given` keeps the reach order); with --with-read one line per already-read unit with its stored purpose.
            --count writes nothing. --code-first --decomp N: a code-first sheet (qreadcodefirst.py) for EVERY reached unit, read or not
            (qreadunits.write), the deep mapping pass's sheets in one call.
  --recall  a db/*.json file: how many of its functions the reached set holds, and for each miss the reason.

SOUNDNESS: reached = "the index shows a call path of <= depth edges from an entry"; it is NOT "belongs to the system". An edge the
index cannot see (an indirect call no run observed, no static resolution) is a miss; a library unit is a guess by fan-in.
"""
import bisect
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

DEPTH = 2     # S111 SYSPICK2, CAC title editor, classes on: recall 40 / 68 / 71 of 81 at depth 1 / 2 / 3 (units 247 / 655 / 1362): 2 is where it flattens
LIB_K = 25
SLOT_K = 2


def reach(seeds, out, uof, ucallers, members, depth=DEPTH, k=LIB_K, expand='all', cls=None, mw=None, why=None):
    """seeds [func]; out {func: iterable of callee funcs} (all edge sources merged); uof {func: unit}; ucallers {unit: set(caller units)};
    members {unit: [func]}. k None = no library cut (the twin the selftest must see fail).
    cls {func: [slot func]} (S111 SYSPICK2): a function that builds the address of a table (a constructed class) brings every slot function
    of that table into the reach at the SAME depth as itself; None = off (the twin the selftest must see fail).
    The walk goes along callee edges only: nothing is reached because it CALLS a reached function (ucallers only feeds the library cut).
    expand: 'all' = a unit that joins the reach brings ALL its functions into the walk (a unit is one source file's run of functions: its
    methods, dtor and update are called through vtables the index does not see); 'seed' = only the entry units do; 'none' = only the
    called function walks on (S111 SYSPICK measured on the CAC title editor: recall 41 / 19 / 7 of 51).
    -> dict(units [(unit, depth)] in reach order, funcs {func: depth}, cut [unit] in cut order, via {unit: (parent func, seed func)} the BFS
    parent that first added the unit and the entry its path started at; (None, seed) for an entry unit (S111 PICKPATH), middleware [unit]).
    mw: a set of units that are third-party middleware (Havok: havok_blocks): such a unit is cut like a library unit (not listed, not
    walked through) unless it is an entry; None = no middleware cut (the twin the selftest must see fail).
    why (S111 GATEPICK): {seed func: text} for seeds that are not plain entries (callers of a gate); the first seed of a unit that has a text
    labels the unit in the result's 'why' {unit: text} (reached_line says `reached: TEXT`)."""
    middleware = []
    whyu = {}
    funcs = {}
    seedof = {}                # {func: the entry function its path started at}
    via = {}
    units = []                 # [(unit, depth)]
    inreach = set()
    cut = []
    cutset = set()
    viaclass = []
    partial = set()            # units that entered through a class slot (only that function walks) until a call reaches them
    frontier = []
    clsq = []

    def add(x, d, slot=False, sd=None):
        """slot: x came in as a class slot: its own tables are NOT followed at this depth (that closure would take in every
        class the slot's unit-siblings build); they are followed when the walk reaches the function that builds them by a call"""
        if x not in funcs:
            funcs[x] = d
            seedof[x] = x if sd is None else sd
            frontier.append(x)
            if cls and not slot:
                clsq.append(x)

    def join(u, d, f, slot=False, src=None):
        """unit u enters the reach at depth d through function f (called from src; None for an entry)"""
        inreach.add(u)
        units.append((u, d))
        sd = seedof.get(src, f) if src is not None else f
        via[u] = (src, sd)
        if slot and expand == 'all':
            partial.add(u)
        for x in (sorted(members.get(u, ())) if (not slot and (expand == 'all' or (expand == 'seed' and d == 0))) else [f]):
            add(x, d, slot, sd)

    def visit(c, d, slot=False, src=None):
        u = uof.get(c)
        if u is None or u in cutset:
            return
        sd = seedof.get(src) if src is not None else None
        if u in inreach:
            if not slot and u in partial:        # entered by one slot function only: a call brings the whole unit in
                partial.discard(u)
                for x in sorted(members.get(u, ())):
                    add(x, d, False, sd)
            add(c, d, slot, sd)
            return
        if mw and u in mw:
            cutset.add(u)
            middleware.append(u)
            return
        if k is not None and len(ucallers.get(u, set()) - inreach) > k:
            cutset.add(u)
            cut.append(u)
            return
        if slot:
            viaclass.append(u)
        join(u, d, c, slot, src)

    def drain(d):
        while clsq:
            f = clsq.pop()
            for s in cls.get(f, ()):
                visit(s, d, True, f)
    for f in seeds:
        u = uof.get(f)
        if why and f in why and u is not None and u not in inreach:
            whyu[u] = why[f]
        if u is not None and u not in inreach:
            join(u, 0, f)
        else:
            add(f, 0)
    if cls:
        drain(0)
    for d in range(1, depth + 1):
        cur, frontier[:] = list(frontier), []
        for f in cur:
            for c in sorted(out.get(f, ())):
                visit(c, d, False, f)
        if cls:
            drain(d)
        if not frontier:
            break
    return dict(units=units, funcs=funcs, cut=cut, viaclass=viaclass, via=via, middleware=middleware, why=whyu)


def reached_line(res, uof, u, d):
    """the second line of a sheet: how the unit was reached (S111 PICKPATH). A unit first reached through a class slot (res['viaclass'])
    has as parent the function that BUILDS the table holding the slot, at the same depth, not a caller: the line says so."""
    p, sd = res['via'].get(u, (None, None))
    if p is None:
        return ('reached: ' + res['why'][u]) if u in res.get('why', ()) else 'reached: depth %d (entry)' % d
    return 'reached: depth %d from sub_%08X via sub_%08X (unit %s%s)' % (
        d, sd, p, uof.get(p, '?'), ('; class slot: sub_%08X builds the table that holds it' % p) if u in res.get('viaclass', ()) else '')


def with_reached(text, line):
    """a sheet with the reach line as its second line (line 1 stays byte-identical)"""
    head, _nl, tail = text.partition('\n')
    return head + '\n' + line + '\n' + tail


def via_text(res, u, d):
    """'depth D via sub_PARENT' (a bundle heading) or 'depth 0 (entry)'"""
    p, _sd = res['via'].get(u, (None, None))
    if p is None and u in res.get('why', ()):
        return res['why'][u]
    return 'depth %d (entry)' % d if p is None else 'depth %d via sub_%08X%s' % (d, p, ' (class slot)' if u in res.get('viaclass', ()) else '')


def caller_seeds(g, gates, up=1, k=None, mw=None, stats=None):
    """S111 GATEPICK: -> ([func] seeds, {func: text}): per gate the gate itself, then every function that CALLS it (index.db call / tail, observed
    and static indirect: g.inn holds all three sources), sorted. Not a walk: the callers' own bodies are the seeds.
    S111 REACHUP: up = N levels of callers (callers of callers ...), each level a set built from the level below (up 1 = the seeds above).
    A caller of level 2 and up whose unit is middleware (mw) or whose unit is called from more than k distinct units (a helper with huge fan-in:
    the library cut, here on the caller's OWN fan-in, never on how many gates reach it) is cut: not a seed, not climbed through.
    stats (a dict, optional) gets level {func: level} (gates 0), cut_lib [unit], cut_mw [unit]."""
    seeds, why = [], {}
    level = {}
    cut_lib, cut_mw = [], []
    cutu = set()
    cur = []
    for gt in gates:
        for f in [gt] + sorted(g.inn.get(gt, ())):
            if f not in why:
                why[f] = ('caller of sub_%08X' % gt) if f != gt else ('the gate sub_%08X' % gt)
                level[f] = 0 if f == gt else 1
                seeds.append(f)
                if f != gt:
                    cur.append(f)
    for lv in range(2, up + 1):
        nxt = []
        for f in cur:
            for c in sorted(g.inn.get(f, ())):
                if c in why:
                    continue
                u = g.uof.get(c)
                if u is not None and u in cutu:
                    continue
                if u is not None and mw and u in mw:
                    cutu.add(u)
                    cut_mw.append(u)
                    continue
                if u is not None and k is not None and len(g.ucallers.get(u, ())) > k:
                    cutu.add(u)
                    cut_lib.append(u)
                    continue
                why[c] = 'caller (level %d) of sub_%08X' % (lv, f)
                level[c] = lv
                seeds.append(c)
                nxt.append(c)
        cur = nxt
    if stats is not None:
        stats.update(level=level, cut_lib=cut_lib, cut_mw=cut_mw)
    return seeds, why


def reach_set(entries, depth=DEPTH, k=LIB_K, classes='on', expand='all', slot_k=SLOT_K, ctx=None, middleware='on', callers_of=(), up=1):
    """the real index's reach of entries [func] -> (ctx, graph, entries (owners; with callers_of: + the gates and their callers), result)"""
    import qsheet
    ctx = ctx or qsheet.Ctx()
    g = load_graph(ctx)
    g.expand = expand
    if g.expand not in ('all', 'seed', 'none'):
        raise ValueError('--expand is one of: all seed none')
    entries = list(entries)
    for i, a in enumerate(entries):          # an address inside a function: its owner
        if a not in g.uof:
            import qnames
            o = qnames.owner(ctx.ix, a)
            if o in g.uof:
                entries[i] = o
    g.cls = load_classes(ctx.ix, slot_k)
    if classes not in ('on', 'off'):
        raise ValueError('--classes is on or off')
    g.use_cls = classes != 'off'
    if middleware not in ('on', 'off'):
        raise ValueError('--middleware is on or off')
    g.mw = load_middleware(ctx) if middleware == 'on' else None
    g.why = None
    if callers_of:
        gates = list(callers_of)
        for i, a in enumerate(gates):
            if a not in g.uof and a not in g.inn:
                import qnames
                gates[i] = qnames.owner(ctx.ix, a) or a
        g.upstats = {}
        seeds, g.why = caller_seeds(g, gates, up, k, g.mw, g.upstats)
        entries = entries + [f for f in seeds if f not in entries]
    return ctx, g, entries, run(g, entries, depth, k)


class Graph:
    def __init__(self, out, uof, ucallers, members):
        self.out, self.uof, self.ucallers, self.members = out, uof, ucallers, members
        self.expand = 'all'
        self.cls = {}          # {func: [slot func]} constructed classes (see reach)
        self.use_cls = True
        self.inn = {}          # {func: set(caller func)}, only for the report of units cut by direction
        self.mw = None         # {unit} of middleware (Havok) cut from the walk, see reach
        self.why = None        # {seed func: text} callers of a gate (see reach)
        self.upstats = None    # caller_seeds stats (REACHUP): level / cut_lib / cut_mw


def make_graph(edges, uof):
    """edges [(src, dst)] -> Graph; self-unit edges do not count as callers"""
    out = collections.defaultdict(set)
    inn = collections.defaultdict(set)
    uc = collections.defaultdict(set)
    for s, d in edges:
        if s == d:
            continue
        out[s].add(d)
        inn[d].add(s)
        us, ud = uof.get(s), uof.get(d)
        if us is not None and ud is not None and us != ud:
            uc[ud].add(us)
    members = collections.defaultdict(list)
    for f, u in uof.items():
        members[u].append(f)
    g = Graph(out, uof, uc, members)
    g.inn = inn
    return g


def load_classes(ix, slot_k=SLOT_K):
    """constructed classes of the real index: {func: [slot func]} for every function that builds the address of a table (imms lis+addi /
    lis+ori of a `tables` start of rule rtti or code) -> the code words of that table (ptrs kind func inside it). The ctor's store of the
    table word to +0 of `this` is NOT checked: a function that builds a table address and the table's slots belong together either way.
    A slot function held by more than slot_k distinct tables is a shared base method (no-op, thunk, base dtor), the class analogue of the
    library cut: it is not a slot of any class here (None = keep all)."""
    slots = collections.defaultdict(list)
    held = collections.defaultdict(set)
    # S111 REACHSCALE: the func words are read ONCE in address order and each table takes its run by bisect. The old join
    # (tables t join ptrs p on p.at >= t.start and p.at < t.start + 4*t.len) made sqlite build an automatic index on ptrs.kind and
    # rescan every func word for each of the ~6000 tables: 57 s, and it ran twice per call (load_graph and reach_set).
    pat, pval = [], []
    for at, v in ix.execute("select at,value from ptrs where kind='func' order by at"):
        pat.append(at)
        pval.append(v)
    for st, ln in ix.execute("select start,len from tables where rule in ('rtti','code') order by start"):
        for v in pval[bisect.bisect_left(pat, st):bisect.bisect_left(pat, st + 4 * ln)]:
            slots[st].append(v)
            held[v].add(st)
    if slot_k is not None:
        slots = {st: [v for v in vs if len(held[v]) <= slot_k] for st, vs in slots.items()}
    cls = collections.defaultdict(list)
    for f, v in ix.execute("select distinct i.func,i.value from imms i join tables t on t.start=i.value "
                           "where t.rule in ('rtti','code') and i.op in ('lis+addi','lis+ori','lis+addi?','lis+ori?')"):
        for s in slots.get(v, ()):
            if s != f and s not in cls[f]:
                cls[f].append(s)
    return dict(cls)


def direction_strays(g, res):
    """units cut by direction (rule 2): units not reached that hold a CALLER of a reached function. The walk follows callees only, so
    each of them is out; the count says how much a two-way walk would have added."""
    inr = {u for u, _d in res['units']}
    seen = set()
    for f in res['funcs']:
        for c in g.inn.get(f, ()):
            u = g.uof.get(c)
            if u is not None and u not in inr:
                seen.add(u)
    return len(seen)


def load_graph(ctx):
    """the three call sources of the real index merged (see the module doc)"""
    uof = dict(ctx.units.execute('select func,unit_id from units'))
    edges = list(ctx.ix.execute("select src,dst from edges where kind in ('call','tail')"))
    edges += list(ctx.seen.execute('select func,target from seen'))
    edges += list(ctx.vc.execute('select i.func,t.target from icall_target t join icall i on i.site=t.site'))
    return make_graph(edges, uof)       # the classes are loaded once, by reach_set (with its slot_k)


def run(g, entries, depth=DEPTH, k=LIB_K):
    return reach(entries, g.out, g.uof, g.ucallers, g.members, depth, k, g.expand, g.cls if g.use_cls else None, g.mw, g.why)


# S115 HAVOKCUT: a Havok source path (Dynamics\Inertia\hkpInertiaTensorComputer.cpp, Mesh\hkxMeshSection.cpp): the library's own assert
# file strings. Every unit of the image that references one lies in the library's address range; the game's code holds none.
HK_SRC = re.compile(r'(?i)\b(?:hk|hcl)\w*\.(?:cpp|inl|h)\b')


def havok_kinds(per, lab):
    """per {unit: {'texts': [(kind, text)]}} (qlib.gather: kind str / name / game / rtti); lab {unit: (lib, how)} (lib.s1.db)
    -> ({unit: 'H' | 'G'}, {unit} that reference a Havok source path (HK_SRC)).
    H: qlib labels the unit Havok by its own evidence (how = strings). G: the unit names something that is NOT Havok: another library's
    label or string, a game-carried name (fn_string, lua binding, name table) or an RTTI class that does not match Havok's patterns.
    G wins over H. Every other unit (no evidence, plain strings only, qlib's `range` guess) is neither."""
    import qlib
    kind, src = {}, set()
    for u, d in per.items():
        lb = lab.get(u)
        game = bool(lb and lb[0] != 'Havok')
        for k, t in d.get('texts', ()):
            libs = qlib.libs_of(t)
            if k == 'str' and HK_SRC.search(t or ''):
                src.add(u)
            if libs - {'Havok'} or (k != 'str' and 'Havok' not in libs):
                game = True
        if game:
            kind[u] = 'G'
        elif lb == ('Havok', 'strings'):
            kind[u] = 'H'
    return kind, src


def havok_blocks(order, kind, src):
    """order [unit] in address order; kind / src from havok_kinds -> {unit} of the Havok library (S115 HAVOKCUT).
    A stretch runs from an H unit to the last H unit before the next G unit, every unit between them included: a static library's
    objects sit together, and most of its functions carry no evidence of their own (setters, transform math, qlib's `range` units), so
    the old per-unit test (half the unit's functions named Havok) let ~70 of them into the tron reach (24795, 24069, 18716, 20519 ...).
    The library span runs from the first stretch holding a HK_SRC unit to the last; every stretch inside it is middleware. A stretch
    outside it is game code that drives Havok (4610 CGameHavokAction, 6779 CHavokMotionControlStation, the game's ray collectors
    7153..7164) and is walked; the game's own island inside the range (0x8332AA50..0x8344A540, nCAB readers, lua bindings) carries
    names, so its G units end every stretch at its edge.
    The address says "library" only inside the library's own objects, between the first and the last HK_SRC unit: an H unit of the
    span is cut wherever it sits, any other unit only there. Past the last HK_SRC unit the linker merges every object's initializer
    subsections and the libraries linked after Havok (review: 0x8346DC28..0x83596990 holds the game's shader-name registrations
    26964 / 27046 / 27085 and kernel timer wrappers 26892 / 26893 between Havok's class-descriptor registrations, none naming the
    game), so the last stretch ran 1.2 MB through them."""
    at = [i for i, u in enumerate(order) if u in src]
    if not at:
        return set()
    lo, hi = at[0], at[-1]
    pos = {u: i for i, u in enumerate(order)}
    stretches, run = [], []

    def close():
        hs = [i for i, u in enumerate(run) if kind.get(u) == 'H']
        if hs:
            stretches.append(run[hs[0]:hs[-1] + 1])
    for u in order:
        if kind.get(u) == 'G':
            close()
            run = []
        else:
            run.append(u)
    close()
    marked = [i for i, s in enumerate(stretches) if any(u in src for u in s)]
    if not marked:
        return set()
    return {u for s in stretches[marked[0]:marked[-1] + 1] for u in s if kind.get(u) == 'H' or lo <= pos[u] <= hi}


def load_middleware(ctx):
    """{unit} of Havok middleware for the walk (havok_blocks), from the evidence qlib's own build reads (qlib.gather: index.db strrefs +
    strings, names.s2.db, RTTI vtables with folded slots dropped) and qlib's labels (lib.s1.db), units in address order"""
    import qlib
    import qnames
    c = qlib.open_lib()
    try:
        lab = {u: (lib, how) for u, lib, how in c.execute('select unit_id,lib,how from lib_unit')}
    finally:
        c.close()
    nm = qlib.ro(qnames.NAMES_DB)
    try:
        per, spans = qlib.gather(ctx.ix, ctx.units, nm, {})
    finally:
        nm.close()
    kind, src = havok_kinds(per, lab)
    return havok_blocks(sorted(spans, key=lambda u: spans[u][0]), kind, src)


RANGE_RE = re.compile(r'(?:0x)?([0-9A-Fa-f]{8})-(?:0x)?([0-9A-Fa-f]{8})')


def functions_in(lo, hi, ix=None):
    """S111 REACHSCALE: every function that STARTS in [lo, hi) of the real index (index.db funcs), ascending"""
    if ix is None:
        import qnames
        ix = qnames.ro(qnames.INDEX_DB)
    return [a for (a,) in ix.execute('select addr from funcs where addr>=? and addr<? order by addr', (lo, hi))]


def parse_entries(text, ix=None):
    """a list of function addresses: ENTRY[,ENTRY..] (0x82866D80, sub_82866D80, 82866D80), LO-HI (every function starting in
    [LO, HI), the real index), @FILE (whitespace / comma separated words of the same forms; `#` starts a comment): S111 REACHSCALE,
    1240 addresses do not ride on a command line"""
    ents = []
    words = []
    for w in re.split(r'[,\s]+', text.strip()):
        if w.startswith('@'):
            try:
                with open(w[1:], encoding='utf-8') as fh:
                    body = re.sub(r'#[^\n]*', '', fh.read())
            except OSError as e:
                raise ValueError('cannot read the address list %s: %s' % (w[1:], e))
            words += [x for x in re.split(r'[,\s]+', body) if x]
        else:
            words.append(w)
    import qxdk      # S111 XDKLIB: lib:d3d,xg = every function the XDK labeller (qxdk) gives those libraries
    libs, words = qxdk.take_libs([w for w in words if w])
    if libs:
        ents += qxdk.functions_labelled(libs)
    for w in words:
        if not w:
            continue
        m = re.fullmatch(r'(?:0x|sub_)?([0-9A-Fa-f]{8})', w)
        if m:
            ents.append(int(m.group(1), 16))
            continue
        r = RANGE_RE.fullmatch(w)
        if not r:
            raise ValueError('entry %r is not a function address (0x82866D80), a range (82CA0000-82D00000) or @FILE' % w)
        ents += functions_in(int(r.group(1), 16), int(r.group(2), 16), ix)
    if not ents:
        raise ValueError('--from / --callers-of needs at least one function address')
    return ents


def miss_reason(g, entries, f, depth, k):
    """why a function is not in the reached set: unit cut as library / only reachable deeper / no edge path the index sees"""
    if f not in g.uof:
        return 'no unit holds it'
    deep = run(g, entries, 12, k)
    if f in deep['funcs']:
        return 'depth: reached at depth %d' % deep['funcs'][f]
    if g.uof[f] in deep['cut']:
        return 'library cut: unit %d is called from > %d units outside the reach' % (g.uof[f], k)
    if g.uof[f] in deep.get('middleware', ()):
        return 'middleware cut: unit %d lies in a Havok library block (q lib %d; --middleware off walks it)' % (g.uof[f], g.uof[f])
    if k is not None and f in run(g, entries, 12, None)['funcs']:
        return 'library cut: only reachable through a unit cut as library'
    if g.mw:
        mw, g.mw = g.mw, None
        try:
            behind = f in run(g, entries, 12, k)['funcs']
        finally:
            g.mw = mw
        if behind:
            return 'middleware cut: only reachable through a unit cut as middleware (--middleware off reaches it)'
    if g.expand != 'all':
        return 'not called from a walked function (its unit is not in the reach; try --expand all)'
    return 'no call path in the index (an indirect call neither observed nor resolved)'


def recall(g, entries, res, path, depth, k, names=None):
    """-> (lines, held, total) for the functions of a db/*.json"""
    import json
    ents = json.load(open(path, encoding='utf-8'))
    addrs = []
    for e in ents:
        try:
            a = int(e['address'], 16)
        except (KeyError, ValueError, TypeError):
            continue
        addrs.append((a, e.get('name', '?')))
    held = [(a, n) for a, n in addrs if a in res['funcs']]
    uheld = [(a, n) for a, n in addrs if g.uof.get(a) in {u for u, _ in res['units']}]
    lines = ['recall %s: %d of %d functions reached (%d of %d lie in a listed unit)' % (os.path.basename(path), len(held), len(addrs), len(uheld), len(addrs))]
    for a, n in addrs:
        if a not in res['funcs']:
            lines.append('  miss %08X %s: %s' % (a, n, miss_reason(g, entries, a, depth, k)))
    return lines, len(held), len(addrs)


def read_purposes():
    import qread
    import qreadbest
    c = qread.open_ro(None)
    if c is None:
        return {}
    try:
        return {u: b['purpose'] or '' for u, b in qreadbest.best_rows(c).items()}      # the BEST reading's purpose (qreadbest.py)
    finally:
        c.close()


def read_rows():
    """{unit: [purpose, because, system, missing of every stored reading]} (the text --match looks in)"""
    import qread
    c = qread.open_ro(None)
    if c is None:
        return {}
    try:
        d = collections.defaultdict(list)
        for u, *cols in c.execute('select unit_id,purpose,because,system,missing from unit_read'):
            d[u] += [x or '' for x in cols]
        return d
    finally:
        c.close()


def main(rest):
    import qsheet
    import qreadpick

    def opt(flag, default=None):
        return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else default
    gates = parse_entries(opt('--callers-of')) if '--callers-of' in rest else []
    if '--range' in rest:                    # S111 REACHSCALE: every function starting in LO-HI is a gate
        gates += parse_entries(opt('--range', ''))
    entries = parse_entries(opt('--from')) if '--from' in rest else []
    depth = int(opt('--depth', DEPTH if entries else 1))
    up = int(opt('--up', 1))
    if up < 1:
        raise ValueError('--up is 1 or more (1 = the gates and their direct callers)')
    k = int(opt('--k', LIB_K))
    outdir = opt('--out')
    ctx, g, entries, res = reach_set(entries, depth, k, opt('--classes', 'on'), opt('--expand', 'all'), int(opt('--slot-k', SLOT_K)), qsheet.Ctx(), opt('--middleware', 'on'), gates, up)
    answered, _rs = qreadpick.read_state()
    import qprio                                                    # S112 BATCHPRIO: the reached units in priority order, a tier column per line (qprio.py)
    ranked = qprio.for_reach(g, res, rest)
    tag = {u: t for u, _d, t in ranked}
    code_first = '--code-first' in rest                             # S112 BATCHPRIO: code-first sheets of EVERY reached unit (qreadunits.write)
    purposes = read_purposes() if '--with-read' in rest else {}
    build_sheets = ('--count' not in rest or '--bytes' in rest) and not code_first       # S111 REACHSCALE: a count builds no sheet (its bytes line needs --bytes)
    if build_sheets:
        ctx.hooks()          # the source scan (13 s) feeds the sheets only

    def nm(f):
        return (ctx.game[f][0] if f in ctx.game else (ctx.db[f][0] if f in ctx.db else None))

    def top(u, n=4):
        return ' '.join(x for x in (nm(f) for f in sorted(g.members.get(u, ())) if f in ctx.game or f in ctx.db) if x)[:200] if n else ''
    unread = [(u, d) for u, d, _t in ranked if u not in answered]
    isread = [(u, d) for u, d, _t in ranked if u in answered]
    nreach = collections.Counter(g.uof[f] for f in res['funcs'] if f in g.uof)
    if outdir and '--count' not in rest:
        os.makedirs(outdir, exist_ok=True)
    total = 0
    sizes = {}
    for u, d in (unread if build_sheets else ()):
        text, fl = qsheet.build(ctx, u, earlier=False)
        sizes[u] = fl['bytes']
        total += fl['bytes']
        if outdir and '--count' not in rest:
            text = with_reached(text, reached_line(res, g.uof, u, d))
            with open(os.path.join(outdir, '%d.txt' % u), 'w', encoding='utf-8') as fh:
                fh.write(text)
    if code_first and outdir and '--count' not in rest:
        import qreaddeep
        import qreadunits
        if not qreaddeep.parse(rest):
            raise ValueError('--from ... --code-first needs --decomp N (the deep block of the N biggest functions)')
        wr = qreadunits.write([(u, '%s\tdepth %d\t%d reached of %d funcs\t%s' % (tag[u], d, nreach[u], len(g.members.get(u, ())), top(u))) for u, d, _t in ranked],
                              outdir, ctx, deep=qreaddeep.parse(rest), code_first=True)
        total = sum(b for _u, b in wr)
        print('code-first: %d sheets (every reached unit, read or not; --decomp %d) -> %s' % (len(wr), qreaddeep.parse(rest), outdir))
    batch, sheet_rows = [], []
    for u, d, _t in ([] if code_first else ranked):
        if u in answered:
            if '--with-read' in rest:
                batch.append('read\tunit %d\t%s\tdepth %d\t%d reached of %d funcs\t%s\n' % (u, tag[u], d, nreach[u], len(g.members.get(u, ())), (purposes.get(u) or '(no purpose)').replace('\n', ' ')))
        else:
            batch.append('%d.txt\tunit %d\t%s\tdepth %d\t%d reached of %d funcs\t%d B\t%s\n' % (u, u, tag[u], d, nreach[u], len(g.members.get(u, ())), sizes.get(u, 0), top(u)))
            sheet_rows.append((batch[-1], sizes.get(u, 0)))
    if outdir and '--count' not in rest and not code_first:
        with open(os.path.join(outdir, 'batch.txt'), 'w', encoding='utf-8') as fh:
            fh.writelines(batch)
        import qbatches                                          # S112 BATCHSPLIT: batch_list_NN by count and bytes (sheets only: a `read` row has no sheet)
        qbatches.write_lists(outdir, sheet_rows)
    print('from %s  depth %d  library cut k=%d' % (','.join('%08X' % a for a in entries), depth, k))
    if gates:
        print('callers of %s: %d seed functions in %d units (the gate + every function that calls it; entries at depth 0)' % (
            ','.join('%08X' % a for a in gates), len(g.why or ()), len({g.uof[f] for f in (g.why or ()) if f in g.uof})))
        st = g.upstats or {}
        if st.get('level') is not None:
            first = {}
            for f, lv in st['level'].items():
                u = g.uof.get(f)
                if u is not None and (u not in first or lv < first[u]):
                    first[u] = lv
            cnt = collections.Counter(first.values())
            print('up %d: units per up-level (0 = the gates, first level a unit appears at): %s; cut in the upward walk: %d library units (fan-in > %d), %d middleware units' % (
                up, ' '.join('%d:%d' % kv for kv in sorted(cnt.items())), len(st['cut_lib']), k, len(st['cut_mw'])))
    print('units %d (%d to read, %d already read), functions reached %d, sheet bytes %s' %
          (len(res['units']), len(unread), len(isread), len(res['funcs']), total if build_sheets else 'not built (--count; add --bytes)'))
    bydepth = collections.Counter(d for _u, d in res['units'])
    print('units by depth: %s' % ' '.join('%d:%d' % kv for kv in sorted(bydepth.items())))
    print('cut as library (%d): %s%s' % (len(res['cut']), '; '.join('unit %d %s' % (u, top(u)[:60] or '(unnamed)') for u in res['cut'][:40]),
                                       ' ... (+%d more)' % (len(res['cut']) - 40) if len(res['cut']) > 40 else ''))
    print('classes %s: %d units first reached through a constructed class\'s slot; cut by direction (callers only, never walked): %d units; '
          'cut as library: %d units' % ('on' if g.use_cls else 'off', len(res['viaclass']), direction_strays(g, res), len(res['cut'])))
    print('cut as middleware: %d units%s' % (len(res['middleware']), (' (Havok library blocks: the stretches of Havok units inside the span its hk*.cpp source paths mark): ' + '; '.join(
        'unit %d %s' % (u, top(u)[:60] or '(unnamed)') for u in res['middleware'][:40]) + (' ... (+%d more)' % (len(res['middleware']) - 40) if len(res['middleware']) > 40 else '')) if res['middleware'] else ''))
    if '--match' in rest:                    # precision proxy: reached units with a stored reading that mentions the system's words
        words = [w.lower() for w in opt('--match', '').split(',') if w]
        hit = 0
        c = read_rows()
        for u, _d in res['units']:
            txt = ' '.join(c.get(u, ())).lower()
            hit += 1 if txt and any(w in txt for w in words) else 0
        print('stored readings: %d of %d reached units have one; %d mention %s' % (sum(1 for u, _d in res['units'] if u in c), len(res['units']), hit, '/'.join(words)))
    if isread:
        print('already read: %s' % ' '.join(str(u) for u, _d in isread))
    if '--recall' in rest:
        lines, _h, _t = recall(g, entries, res, opt('--recall'), depth, k)
        print('\n'.join(lines))
    if outdir and '--count' not in rest:
        print('wrote %d sheets + batch.txt -> %s' % (len(unread), outdir))
    print('reached = an index call path from an entry, not proof of membership; a library cut is a fan-in guess (see the module doc)')
    return 0
