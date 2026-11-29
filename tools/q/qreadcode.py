r"""qreadcode (S112 lane READ100): which units count as READ IN CODE, and the tool reading of an all-trivial unit.

Jarrod, 2026-11-29: "I want 100% read as token efficient and quickly as possible". `q read coverage` counted a unit as read only when a probe note's
`What I read` section names one of its functions. A deep-read labeller's reading (a sheet that carried the `q decomp` block of the biggest functions,
qreaddeep.py) is code-backed too, and a unit whose every function has a trivial shape needs no model at all. Three kinds, never mixed:

  note-read  a probe note's `What I read` (or its claims' evidence) names a function of the unit (qreadcoverage.collect, unchanged)
  deep-read  the unit's BEST stored reading (qreadbest) is a model reading at medium or high, no probe refuted it, it was stored after the tool issued a deep sheet for
             the unit (table deep_issued, written by the pickers) AND its `because:` cites a token only that sheet's decomp block has (qreadissued.py: the rule; the
             `--deep` flag is no longer what counts)
  tool-read  a `tool` reading of batch `unit_tool` at medium confidence is stored (this module's tool_reading: every function of the unit has a trivial shape)

TRIVIAL shapes (qshape classes whose function needs no reading of its body): stub (empty / constant return / returns an argument or this), forwarder (one callee, a
thunk or a this-adjust), getter, setter (a field copy, also several), reset (constant stores: the memset / clear thunk). NOT trivial: jump-table, predicate, map (they
decide something), logic, and a function with no decomp (no shape = not settled). A unit is all-trivial when it has at least one function and every one is trivial.
S112 FUNCREAD adds two things. ACCESSOR shapes (qreadaccessor.py: a loop-free, call-free function with at most one condition whose whole effect the decomp states: field reads /
writes, masks, shifts, dirty-bit sets, float pack) count as trivial for the all-trivial unit, so the unit gets a tool reading; and a fifth kind, `func` (qreadfunc.py): a unit
none of the others settles whose read functions (accessors by tool, the rest by a reading citing that function's decomp block) hold >= SHARE of its non-trivial instructions.
The tool reading: model `tool`, batch `unit_tool`, confidence medium (never above), `because:` = the shape line of every function, purpose = the class counts and the
fields moved, system = the unit's page when it is on exactly one stored page, else `unknown`. It states shapes, never a purpose in the game (`missing:` says so).
The D3D device pages get no extra table: q holds none that states a unit's functions mechanically, so a D3D unit is tool-read only through its shapes.
S112 TOOLREAD2: FLOW shapes (qreadflow.py: a loop-free function of a few conditions and at most two calls rendered whole from its decomp) count like accessors;
a tool reading of a unit with one says so in its purpose and, for a flow-call, leaves what each callee does open in `missing:`. `|` in a reading is the answer
format's separator, so a bit-or is written `bitor` and a logical or `or` (it was `/`, which reads as a division).
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

TOOL_BATCH = 'unit_tool'
TOOL_MODEL = 'tool'
TRIVIAL = ('stub', 'forwarder', 'getter', 'setter', 'reset')
CONF_CODE = ('medium', 'high')
BECAUSE_CAP = 40            # functions named in `because:` (a unit of more says how many were left out)
FLOW = ('flow-ret', 'flow-set', 'flow-call')                               # qreadflow.FLOW (S112 TOOLREAD2)
ACCESSOR = ('acc-get', 'acc-get-guard', 'acc-set', 'acc-set-guard') + FLOW      # qreadaccessor.ACC (not imported: that module needs the decomp index)
KINDS = ('note', 'deep', 'tool', 'func', 'unread')


# ------------------------------------------------------------------------------------------------------------------ which units count
def code_read_sets(c):
    """-> (deep units, tool units) from the read store connection c (the rules: qreadissued.py; the flag `--deep` is no longer what counts)"""
    import qreadissued
    d = qreadissued.classify(c)
    return d['deep'], d['tool']

def note_units(notes):
    """the units some note read, from qreadcoverage.collect's rows"""
    return {u for n in notes for u in n['reads'].values()}


def kind_of(u, notes_u, deep_u, tool_u, func_u=()):
    if u in notes_u:
        return 'note'
    if u in deep_u:
        return 'deep'
    if u in tool_u:
        return 'tool'
    if u in func_u:
        return 'func'
    return 'unread'


def kind_counts(units, notes_u, deep_u, tool_u, func_u=()):
    out = dict.fromkeys(KINDS, 0)
    for u in units:
        out[kind_of(u, notes_u, deep_u, tool_u, func_u)] += 1
    return out


def page_kind_rows(page_units, notes_u, deep_u, tool_u, func_u=()):
    """[(page, members, {kind: n})] for {page: set(units)}, plus the total over the distinct units"""
    rows = [(p, len(us), kind_counts(us, notes_u, deep_u, tool_u, func_u)) for p, us in sorted(page_units.items())]
    allu = set().union(*page_units.values()) if page_units else set()
    return rows, (len(allu), kind_counts(allu, notes_u, deep_u, tool_u, func_u))


def render_kinds(rows, total):
    o = ['== read in code, by kind (note-read: a probe note named a function; deep-read: the best reading came after a sheet with the decomp block and cites it, medium / high;'
         ' tool-read: all-trivial unit, tool reading; func-read: the functions read hold >= 80 % of the non-trivial instructions (qreadfunc.py); unread: none of these)']
    o.append('  %-34s %7s %6s %6s %6s %6s %7s' % ('page', 'members', 'note', 'deep', 'tool', 'func', 'unread'))
    for p, n, k in rows:
        o.append('  %-34s %7d %6d %6d %6d %6d %7d' % (p, n, k['note'], k['deep'], k['tool'], k['func'], k['unread']))
    n, k = total
    o.append('  %-34s %7d %6d %6d %6d %6d %7d   (distinct units; a unit on two pages counts once)' % ('all pages', n, k['note'], k['deep'], k['tool'], k['func'], k['unread']))
    return o


def render_deep_rule():
    """the small lines under the kinds table: deep readings stored without the flag, sheets whose reading does not cite the code, flags with no sheet"""
    import qread
    import qreadissued
    c = qread.open_ro()
    try:
        return qreadissued.render(qreadissued.classify(c))
    finally:
        c.close()


# ------------------------------------------------------------------------------------------------------------------ trivial units and the tool reading
def unit_funcs(units_con, uid):
    return sorted(a for (a,) in units_con.execute('select func from units where unit_id=?', (uid,)))


def unit_shapes(shaper, units_con, uid):
    return {a: shaper.shape(a) for a in unit_funcs(units_con, uid)}


def is_trivial(shapes):
    """shapes {addr: Shape or None}"""
    return bool(shapes) and all(s is not None and s.cls in TRIVIAL + ACCESSOR for s in shapes.values())


def _clean(t):
    """one line; `|` is the answer format's separator: a logical or is written `or`, a bit-or `bitor` (S112 TOOLREAD2: it was `/`, a division to a reader)"""
    return re.sub(r'\s+', ' ', t.replace('||', ' or ').replace('|', ' bitor ')).strip()


def _short(s):
    """`shape: getter (load r3+16 u32; returns it)` -> `getter (load r3+16 u32; returns it)`"""
    return s.line()[len('shape: '):]


def tool_reading(shapes, page_names, names=None):
    """-> dict(purpose, confidence, because, missing, system) of an all-trivial unit (shapes {addr: Shape}); names {addr: name} optional"""
    names = names or {}
    cls = {}
    for s in shapes.values():
        cls[s.cls] = cls.get(s.cls, 0) + 1
    order = sorted(shapes)
    n = len(order)
    summary = ', '.join('%d %s' % (k, c) for c, k in sorted(cls.items(), key=lambda kv: (-kv[1], kv[0])))
    first = ['%s %s' % (names.get(a) or 'sub_%08X' % a, _short(shapes[a])) for a in order[:3]]
    how = 'every one a trivial shape or read whole from its decomp (flow: its steps in order)' if any(c in FLOW for c in cls) else 'every one a trivial shape'
    purpose = 'mechanical: %d function%s, %s (%s): %s%s' % (n, '' if n == 1 else 's', how, summary, '; '.join(first), '; +%d more' % (n - 3) if n > 3 else '')
    because = 'tool reading from the shape (qshape) of each function: ' + '; '.join('sub_%08X %s' % (a, _short(shapes[a])) for a in order[:BECAUSE_CAP])
    if n > BECAUSE_CAP:
        because += '; +%d more functions of the same trivial kinds' % (n - BECAUSE_CAP)
    return {'purpose': _clean(purpose), 'confidence': 'medium', 'because': _clean(because),
            'system': page_names[0] if len(page_names) == 1 else 'unknown',
            'missing': 'what the unit is for in the game: the shapes say how each function moves data, not why' +
                       ('; what each called function does (its own reading)' if 'flow-call' in cls else '')}


def answer_text(readings):
    """{unit: tool_reading dict} -> the answer text qread.store parses (the shape of a sheet-reader answer)"""
    out = []
    for u in sorted(readings):
        r = readings[u]
        out.append('## U%d\nunit: %d\npurpose: %s | confidence: %s | because: %s\nsystem: %s\nmissing: %s\nlisting needed: no\n' % (
            u, u, r['purpose'], r['confidence'], r['because'], r['system'], r['missing']))
    return '\n'.join(out)


def store_tool(readings, db=None):
    """replace the unit_tool rows of these units and store the new ones through qread.store -> number of readings stored (idempotent)"""
    import qread
    c = qread.open_rw(db)
    c.executemany('delete from unit_read where model=? and batch=? and unit_id=?', [(TOOL_MODEL, TOOL_BATCH, u) for u in readings])
    c.commit()
    c.close()
    if not readings:
        return 0
    r = qread.store(answer_text(readings), TOOL_BATCH, TOOL_MODEL, db)
    if r['skipped']:
        raise ValueError('tool readings skipped: %r' % (r['skipped'][:3],))
    return r['parsed']
