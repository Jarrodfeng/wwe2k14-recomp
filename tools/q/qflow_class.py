r"""qflow_class (S111 CONSRB lane C FLOWCLASS): the class questions of the flow walk (tools\q\qflow.py) and the hops that need a second walk.

    origins_class(src, targets, vt) -> (facts, info)     every object of the class: the vptr stores of vt and its derived tables (an object is born
                                                          there), the constructor chains above them (a caller that passes X + e as r3 to a constructor:
                                                          X holds OBJ - d - e, up to CTOR_LEVELS), and the slot functions of every such table (this = OBJ).
                                                          FLOWCLASS review: what it cannot start is a ('cut', ...) origin: a static object (a vptr store
                                                          at a constant address), a table address built with no vptr-store row in that function (a
                                                          stack-built object: the pass keeps no frame row; or a table kept / compared)
    origins_field(src, off, funcs) -> facts                the word loaded from field +off (4-byte R rows at +off): the pointer it holds is the origin
    typed_readers(w, func, base, x2, vd, rank, fid)       a hold of the object into a field of ANOTHER object [base + x2]: the readers of +x2 of that
                                                          object's class (the tables stored on base, the class of a slot function's this, fields.s2.db
                                                          objtype of the base's root) get the loaded word as a LEAD (never part of a [C] verdict); the hold
                                                          stays an escape row and its cut stands
    follow_copies(w)                                      the block copies FROM the object (B rows with a constant size): the destination is an alias
                                                          object walked by its own qflow.Walk; its accesses inside the copied window are hits of the
                                                          object's bytes (how 'in the copy made at ...'); a copy into a stack frame whose local loads
                                                          read the window is a cut (the pass keeps no row for a frame load); a copy into a global buffer
                                                          lists its direct readers and cuts its pointer readers; copies of copies to COPY_DEPTH
Lane C rules the walk applies (tools\q\qflow.py Walk): the must bit (a fact reached through a phi or a loaded-back cell MAY be another object, so a store
into its base is also an escape), byte / halfword / wide reads over a held cell and block copies / other-width reads of an escaped stack slot are cuts,
an unborn class narrows a receiver call only as a LEAD next to the cut, --value lists U rows as consumers.
FLOWCLASS review: the born-class exclusion of indirect return sites (site_class / excluded through Targets.receivers) is gone: it dropped a field call
(icall shape F: the target is [r3 + off], not a slot of r3's tables) and an open site whose CTR came from a member pointer (the slot offsets it tested
were every K loaded from r3's vptr before the site), each with a NO READER [C] verdict over a real reader, and it removed no cut on the real index.
"""
import os
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qflow  # noqa: E402
import qflow_targets as qt  # noqa: E402

CTOR_LEVELS = 8
COPY_DEPTH = 4
MAX_COPIES = 256


def _rows_at(src, func, site):
    return [x for ys in src.rows(func)[0].values() for x in ys if x[0] == site]


# ------------------------------------------------------------------ the origins
def origins_class(src, targets, vt):
    """-> (facts [('fact', func, atom, d, text)], info {'tables', 'vrows', 'ctors', 'slots', 'static'})"""
    if src.con is None:
        raise LookupError('--class needs the flow index (the vptr stores of the class)')
    R = targets.resolver()
    tables = {vt} | set(R.derived_vts({vt}))
    if targets.flow_con is None:
        targets.flow_con = src.con
    tables |= set(targets.derived_struct(vt) or ())
    facts, seen = [], set()
    info = {'tables': sorted(tables), 'vrows': 0, 'ctors': 0, 'slots': 0, 'static': []}

    def add(f, a, d, text, how=''):
        if (f, a, d) not in seen:
            seen.add((f, a, d))
            facts.append(('fact', f, a, d, text, how))

    up = []
    for t in sorted(tables):
        vfuncs = set()
        for f, s, a, d in src.con.execute("SELECT func, site, atom, delta FROM ev WHERE kind = 'V' AND x1 = ?", (t,)).fetchall():
            info['vrows'] += 1
            vfuncs.add(f)
            if a == 'K':      # FLOWCLASS review: a static object is no fact the walk can start (its accesses are constant-address rows anywhere): a cut
                info['static'].append((f, s, d, t))
                facts.append(('cut', f, s, 'K', 'a static object of the class (the table 0x%08X stored at the constant address 0x%08X): its accesses are not walked' % (
                    t, d & 0xFFFFFFFF), 'sub_%08X+0x%X' % (f, s - f)))
                continue
            add(f, a, -d, 'the table 0x%08X stored at [%s%+d] in sub_%08X+0x%X (the object born here)' % (t, a, d, f, s - f))
            if a == 'a0':
                up.append((f, -d, 0))
        for fn in R.tables.get(t) or ():
            if fn in R.funcs:
                info['slots'] += 1
                add(fn, 'a0', 0, 'this of sub_%08X, slot function of 0x%08X' % (fn, t), 'slot')
        # FLOWCLASS review: a function that builds the table's address (lis + addi / ori) and stores no vptr row of it: an object built on the stack (a
        # frame store writes no row: q class / qstackrec.py name such builders) or a table kept / compared. Its objects, if any, are not walked: a cut
        for f, s in targets.index_con.execute("SELECT func, site FROM imms WHERE value = ? AND op IN ('lis+addi', 'lis+ori', 'lis+addi?', 'lis+ori?')", (t,)).fetchall():
            if f not in vfuncs:
                info['nov'] = info.get('nov', 0) + 1
                facts.append(('cut', f, s, 'K', 'the table 0x%08X is built here with no vptr-store row (a stack-built object of the class, or the table kept / '
                              'compared): such objects are not walked' % t, 'sub_%08X+0x%X' % (f, s - f)))
    for t in sorted(tables):      # S112 FLOWGAPS: a data word that holds the table (a static object, a table pointer kept in data and loaded by code): not a store, no V row
        ws = targets.image_words(t)
        if ws:
            info['data'] = info.get('data', 0) + len(ws)
            facts.append(('cut', None, ws[0], 'K', 'data word(s) of the image hold the table 0x%08X (a static object of the class, or a table pointer kept in data that code loads '
                          'and stores into an object): %d word(s)%s, the first at 0x%08X; objects built from them are not walked' % (t, len(ws), '+' if len(ws) >= 64 else '', ws[0]),
                          'the image word at 0x%08X' % ws[0]))
    done = set()
    while up:
        f, dd, lv = up.pop()
        if (f, dd) in done or lv >= CTOR_LEVELS:
            continue
        done.add((f, dd))
        info['ctors'] += 1
        for c, site in targets.index_con.execute("SELECT src, site FROM edges WHERE dst = ? AND kind IN ('call', 'tail')", (f,)).fetchall():
            for x in _rows_at(src, c, site):
                if x[1] == 'A' and x[4] == 0 and (x[5] & 3) in (0, 1):
                    add(c, x[2], dd - x[3], 'r3 = %s%+d into the constructor sub_%08X at sub_%08X+0x%X' % (x[2], x[3], f, c, site - c))
                    if x[2] == 'a0':
                        up.append((c, dd - x[3], lv + 1))
    return facts, info


def vptr_origin(info):
    """S112 FLOWGAPS: the origin that makes a walk a --class walk (qflow_vptr: a copied / loaded table pointer is a cut); info = origins_class's"""
    return ('vptr', frozenset(info['tables']))


def origins_field(src, off, funcs=None):
    """-> facts: every 4-byte exact load at +off (of any base the pass names but the stack and the constant base) in funcs (all functions when None)"""
    if src.con is None and funcs is None:
        raise LookupError('--field without --from needs the flow index (the loads at +OFF over the image)')
    out = []
    if funcs:
        rows = [(f, x[0], x[2]) for f in funcs for ys in src.rows(f)[0].values() for x in ys if x[1] == 'R' and x[3] == off and x[4] == 4 and not x[5]]
    else:
        rows = src.con.execute("SELECT func, site, atom FROM ev WHERE kind = 'R' AND delta = ? AND x1 = 4 AND x2 = 0", (off,)).fetchall()
    for f, s, a in sorted(set(rows)):
        if a in ('s', 'K'):
            continue
        out.append(('fact', f, 'l:%X' % s, 0, 'the word loaded from [%s+%d] at sub_%08X+0x%X' % (a, off, f, s - f)))
    return out


def origins_of(src, targets, vt, off, funcs, opts):
    """q consumers --class VT / --field OFF [--from FUNC ... | --class VT] -> (origins, mode, origin text). --field with --class: the class walk's
    exact 4-byte reads at +OFF are the loads whose words are the origin"""
    if vt is not None:
        v = int(vt, 16) if not vt.lower().startswith('0x') else int(vt, 0)
        facts, info = origins_class(src, targets, v)
        what = 'every object of the class 0x%08X: %d table(s) (the derived ones by RTTI and constructor chains), %d vptr store(s), %d constructor(s), ' \
               '%d slot function(s) (%d origin facts%s%s)' % (v, len(info['tables']), info['vrows'], info['ctors'], info['slots'], len(facts),
                                                            '; %d static object(s) not walked (cuts)' % len(info['static']) if info['static'] else '',
                                                            '; %d table builder(s) with no vptr row (cuts)' % info['nov'] if info.get('nov') else '')
        facts = facts + [vptr_origin(info)]
        if off is None:
            return facts, 'class', what
        r = qflow.walk(src, targets, facts, depth=opts.depth, max_facts=opts.max_facts, no_indirect=opts.no_indirect)
        # FLOWCLASS review: the loads are complete only as far as the class walk is: its cuts stand in the field walk, and a read of the word that is
        # not an exact 4-byte load (on a lattice / an index, another width) holds a word the field walk does not start from: a cut each
        loads, cuts = set(), []
        for h in r.hits.values():
            if h['rw'] != 'R' or not qflow.wanted(h, off, 4):
                continue
            if h['width'] == 4 and not h['stride'] and h['d'] == (off, 0):
                loads.add((h['func'], h['site']))
            elif not (h['how'] or '').startswith('block copy'):      # a block copy's alias is walked (follow_copies): its exact loads are listed here
                cuts.append(('cut', h['func'], h['site'], h['atom'], 'the class walk reads the word +%d here as a %d-byte%s read: the word is not walked from it' % (
                    off, h['width'] or 0, ' indexed / lattice' if (h['stride'] or h['d'][1]) else ''), 'OBJ%s' % qflow.dtext(h['d'])))
        for c in r.cuts.values():
            cuts.append(('cut', c['func'], c['site'], c['atom'], 'the class walk (the loads of +%d): %s' % (off, c['reason']), c['detail']))
        loads = sorted(loads)
        return ([('fact', f, 'l:%X' % s, 0, 'the word read at +%d of the class object at sub_%08X+0x%X' % (off, f, s - f)) for f, s in loads] + cuts, 'field',
                'the words read at +%d of %s: %d load(s); %d cut(s) of the class walk carried' % (off, what, len(loads), len(cuts)))
    facts = origins_field(src, off, funcs or None)
    return facts, 'field', 'the word loaded from +%d%s: %d load(s)' % (off, ' in %s' % ', '.join('sub_%08X' % f for f in funcs) if funcs else ' (any base, the whole image)', len(facts))


# ------------------------------------------------------------------ typed-field holds (leads)
def _fields_con():
    import qx7
    p = os.path.join(qx7.IDX, 'fields.s2.db')
    if not os.path.exists(p):
        return None
    try:
        return sqlite3.connect('file:%s?mode=ro' % p.replace('\\', '/'), uri=True)
    except sqlite3.Error:
        return None


def _root_text(src, func, atom, lv=0):
    """the build_fields root text of a flow atom: a0..a7, r:XXXXXXXX, g:ADDR (a word loaded from a global), p(ROOT,OFF) (a word loaded from ROOT + OFF)"""
    if lv > 4:
        return None
    if atom[0] == 'a' and atom[1:].isdigit():
        return atom
    if atom.startswith('r:'):
        return 'r:%08X' % int(atom[2:], 16)
    if atom.startswith('l:'):
        s = int(atom[2:], 16)
        for x in _rows_at(src, func, s):
            if x[1] == 'R' and x[4] == 4 and not x[5]:
                if x[2] == 'K':
                    return 'g:%08X' % (x[3] & 0xFFFFFFFF)
                b = _root_text(src, func, x[2], lv + 1)
                return 'p(%s,%d)' % (b, x[3]) if b else None
    return None


def class_of_base(w, func, base):
    """-> {table: how}: the class of the object `base` points at in func"""
    out = {}
    for x in w.src.by_atom(func, base):
        if x[1] == 'V' and x[3] == 0:
            out[x[4]] = 'its vptr store at sub_%08X+0x%X' % (func, x[0] - func)
    if base == 'a0':
        R = w.t.resolver()
        if func not in R.direct:
            for s, _o in R.member.get(func, ()):
                out.setdefault(s, 'sub_%08X is a slot of 0x%08X' % (func, s))
    fc = w.__dict__.get('_fields_con', False)
    if fc is False:
        fc = w._fields_con = _fields_con()
    if fc is not None:
        rt = _root_text(w.src, func, base)
        if rt:
            r = fc.execute('SELECT id FROM roots WHERE text = ?', (rt,)).fetchone()
            if r:
                for (vt,) in fc.execute('SELECT vt FROM objtype WHERE root = ? AND func IN (?, 0)', (r[0], func)):
                    out.setdefault(vt, 'fields.s2.db objtype of %s' % rt)
    return out


def typed_readers(w, func, base, x2, vd, rank, fid):
    """push the 4-byte readers of +x2 of base's class as LEAD facts (l:SITE = OBJ + vd); -> the count pushed"""
    cls = class_of_base(w, func, base)
    if not cls:
        return 0
    R = w.t.resolver()
    n = 0
    readers = set()
    for t in cls:
        for fn in R.tables.get(t) or ():
            if fn in R.funcs:
                for x in w.src.by_atom(fn, 'a0'):
                    if x[1] == 'R' and x[3] == x2 and x[4] == 4 and not x[5]:
                        readers.add((fn, x[0], 'a slot function of 0x%08X' % t))
    fc = w.__dict__.get('_fields_con')
    if fc is not None:
        for t in cls:
            for f, a in fc.execute("SELECT r.func, r.addr FROM rows r JOIN objtype o ON o.root = r.root AND o.func IN (r.func, 0) "
                                   "WHERE o.vt = ? AND r.off = ? AND r.rw = 'R' AND r.width = 4", (t, x2)).fetchall():
                readers.add((f, a, 'typed 0x%08X in fields.s2.db' % t))
    for f, s, how in sorted(readers):
        n += 1
        w.push(f, 'l:%X' % s, vd, None, min(rank, qt.RANK[qt.LEAD]), fid, 'LEAD: read back from +%d of an object of class %s (the hold at sub_%08X: %s) at sub_%08X+0x%X' % (
            x2, '/'.join('0x%08X' % t for t in sorted(cls)), func, how, f, s - f), s, may=True)
    return n


# ------------------------------------------------------------------ block copies: the destination is an alias object
def _num(t):
    try:
        return int(t, 0)
    except ValueError:
        try:
            return int(t)
        except ValueError:
            return None


def frame_loads(src, func, site, lo, size):
    """-> the load sites of func that may read the stack window [s + lo, s + lo + size) after the copy at site (s = r1 at entry; the frame size read off
    the prologue's stwu r1,-N(r1)), or None when the listing is not at hand or the frame size is in a register (stwux r1,r1,rN). FLOWCLASS review: a load
    above the site counts when a branch below the site goes back above it (a loop), and a load through a register copied from r1 (a frame pointer:
    mr r31,r1 / addi rX,r1,N) or indexed off r1 counts whatever its offset (not tracked here); the window takes a 16-byte load that starts below it"""
    import qx7
    ins = src.insns(func)
    if not ins:
        return None
    frame, fp, back, loads = 0, set(), [], []
    for a, mn, ops, cases in ins:
        m = mn.rstrip('.+-')
        o = [x.strip() for x in ops.split(',')] if ops else []
        if m == 'stwu' and len(o) == 2 and o[0] == 'r1' and o[1].endswith('(r1)'):
            frame = -int(o[1][:-4])
        elif m == 'stwux' and o and o[0] == 'r1':
            return None
        if m in ('mr', 'addi', 'or', 'ori', 'add', 'subf', 'addic') and len(o) >= 2 and o[0] != 'r1' and 'r1' in o[1:]:
            fp.add(o[0])
        if a > site:
            back += [t for t in qx7.branch_info(m, ops, cases)[0] if func <= t <= site]
        if m.startswith(('lw', 'lb', 'lh', 'ld', 'lf', 'lv', 'lm')) and len(o) >= 2:
            loads.append((a, o))
    out = []
    for a, o in loads:
        if a <= site and not any(t <= a for t in back):
            continue
        if len(o) == 2 and o[1].endswith(')') and '(' in o[1]:
            k_s, b = o[1][:-1].split('(')
            if b == 'r1':
                k = _num(k_s)
                if k is None or lo - 16 < k - frame < lo + size:
                    out.append(a)
            elif b in fp:
                out.append(a)
        elif any(x == 'r1' or x in fp for x in o[1:]):
            out.append(a)
    return out


def follow_copies(w, copies=None, depth=0, window=None, budget=None):
    """walk the alias objects of the block copies (w.copies: (func, site, dest atom, dest delta, size, OBJ delta, rank, fid)) and merge their hits /
    cuts into w.res; the copies an alias walk makes are walked in turn (window = the part of OBJ the copy holds)"""
    res = w.res
    budget = budget if budget is not None else [MAX_COPIES]
    for func, site, dest, ddelta, size, d2, rank, fid in list(w.copies if copies is None else copies):
        lo = d2[0]
        if d2[1]:
            w.cut(func, site, 'B', 'block copy FROM the object at a lattice offset: the copy is not walked', 'OBJ%s, %d bytes' % (qflow.dtext(d2), size), fid)
            continue
        hi = lo + size
        if window is not None:
            lo, hi = max(lo, window[0]), min(hi, window[1])
            if lo >= hi:
                continue
        res.copies += 1
        res.__dict__.setdefault('copy_sites', []).append((func, site, dest))
        what = 'the copy of OBJ+%d..+%d made at sub_%08X+0x%X' % (lo, hi - 1, func, site - func)
        if dest == '?':
            w.cut(func, site, '?', 'block copy FROM the object into an address the pass cannot name', what, fid)
            continue
        if depth >= COPY_DEPTH or budget[0] <= 0:
            w.cut(func, site, dest, 'block copy FROM the object: copies of copies beyond %d levels / %d copies are not walked' % (COPY_DEPTH, MAX_COPIES), what, fid)
            continue
        budget[0] -= 1
        if dest == 'K':
            _global_copy(w, func, site, ddelta, lo, hi, d2, rank, fid, what)
            continue
        if dest == 's':
            fl = w.frame_window_loads(func, site, ddelta + (lo - d2[0]), hi - lo)
            if fl is None or fl:
                w.cut(func, site, 's', 'block copy FROM the object into the stack frame: the frame\'s own loads of the copy keep no row',
                      '%s: %s' % (what, 'the listing is not at hand' if fl is None else '%d r1-based load(s) of the window, first at +0x%X' % (len(fl), fl[0] - func)), fid)
        sub = type(w)(w.src, w.t, w.max_facts, w.depth, w.no_indirect, w.gaddr)
        sub.value = w.value
        sub.push(func, dest, (d2[0] - ddelta, 0), None, rank, 0, 'the copy destination %s%+d at sub_%08X+0x%X (%s)' % (dest, ddelta, func, site - func, what), site)
        sub.run()
        base = _merge(w, sub, lo, hi, fid, what)
        if sub.copies:
            follow_copies(w, [c[:7] + (c[7] + base if c[7] else fid,) for c in sub.copies], depth + 1, (lo, hi), budget)


def _merge(w, sub, lo, hi, fid, what):
    """-> the offset added to the alias walk's fact ids (its path ends on the copy's own fact fid)"""
    res = w.res
    base = max((max(res.parents) if res.parents else 0), w.nid) + 1
    for k, p in sub.res.parents.items():
        res.parents[k + base] = ((p[0] + base) if p[0] else fid, p[1], p[2], p[3])
    w.nid = max(w.nid, base + sub.nid)
    res.facts += sub.res.facts
    res.funcs |= sub.res.funcs
    for (f, s, rw, d), h in sub.res.hits.items():
        if not qflow.dmatch(h['d'], h['width'], h['stride'], lo, hi - lo):
            continue
        h = dict(h)
        h['fid'] = h['fid'] + base
        h['how'] = ('%s; ' % h['how'] if h['how'] else '') + 'in ' + what
        k = (f, s, rw, d)
        old = res.hits.get(k)
        if old is None or qt.RANK[old['mark']] < qt.RANK[h['mark']]:
            res.hits[k] = h
    for k, c in sub.res.cuts.items():
        if k not in res.cuts:
            c = dict(c)
            c['fid'] = c['fid'] + base if c['fid'] else fid
            c['detail'] = '%s (in %s)' % (c['detail'], what)
            res.cuts[k] = c
    for k, e in sub.res.escapes.items():
        if k not in res.escapes:
            e = dict(e)
            e['fid'] = e['fid'] + base if e['fid'] else fid
            res.escapes[k] = e
    res.cmp += sub.res.cmp
    res.null_returns += sub.res.null_returns
    return base


def _global_copy(w, func, site, gaddr, lo, hi, d2, rank, fid, what):
    con = w.src.con
    if con is None:
        w.cut(func, site, 'K', 'block copy FROM the object into a global buffer: its readers need the flow index', what, fid)
        return
    start = gaddr + (lo - d2[0])
    for f, s, d, wd, st, kind in con.execute("SELECT func, site, delta, x1, x2, kind FROM ev WHERE kind IN ('R', 'W') AND atom = 'K' AND delta BETWEEN ? AND ?",
                                             (start - 16, start + (hi - lo) - 1)).fetchall():
        if d + max(wd or 1, 1) <= start:
            continue
        o = lo + (d - start)
        w.hit(f, s, kind, qflow.dn(o), d, wd, st, 0, (0, 0), 'K', rank, fid, None, how='in %s (the global buffer 0x%08X)' % (what, start))
    w.cut(func, site, 'K', 'block copy FROM the object into the global buffer 0x%08X: its readers through a pointer to the buffer are not followed' % start, what, fid)
