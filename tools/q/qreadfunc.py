r"""qreadfunc (S112 lane FUNCREAD): PER-FUNCTION coverage. A unit counts as read in code by the share of its code that was read, not by one reading of its best three.

    py tools/q/q.py read issued --funcs [--db PATH]        back-fill the per-function rows of the sheets already issued (deep_issued rows whose sheet file is still there)

Jarrod, 2026-11-29: "100% read as token efficient and quickly as possible"; "if flags and such are incorrectly marking our understanding as poor there not ideal".
Two code-first batches measured it: the 6 heaviest units (up to 52 functions) were answered LOW, honestly, because the decomp of 3 functions does not settle a
52-function unit; 78 small units were scripted from their own decomp lines. So the unit of reading is the FUNCTION, and a unit's coverage is a share of instructions.

Rule (SHARE = 0.80). For a unit: its non-trivial functions = every function whose qshape class is not trivial (qreadcode.TRIVIAL: stub / forwarder / getter / setter /
reset need no reading; a function with no decomp is non-trivial). A non-trivial function is READ when
  - it is an accessor (qreadaccessor.py: the decomp states its whole effect; a tool reading of its code), full credit; or
  - a model reading of the unit (not `tool`, medium / high, not refuted by a probe) was stored AFTER a sheet that carried the function's decomp block was issued (table
    deep_issued_func: unit, function, issued_at, the function's decomp-only tokens, frac) AND its `because:` cites a token of THAT function's block. The function's tokens
    = the block's offsets / addresses / callee names / constants of its `constants:` line (qreadissued._tok_common) minus every token the rest of the sheet has and minus
    every token another function's block of the same sheet has: a reading that cites function A's block does not count for function B.
  Credit of a function read through a sheet = frac = the share of its body the sheet showed (a function cut at BODY lines with `... N more body lines (M in all)` is read
  (M-N)/M; a function shown whole is 1).
The unit's share = credited instructions / non-trivial instructions (instructions = function size / 4). The unit counts as read in code (kind `func`) at share >= SHARE
and at least one function read through a reading: 80 % because the rest is small helpers and the tail of the largest function the sheet cut; a unit whose reading saw
fewer than four fifths of its code has not been read, however well the three biggest functions were understood (the 52-function unit answered low).
"""
import json
import os
import re
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qreadissued  # noqa: E402

SHARE = 0.80
FTABLE = ('create table if not exists deep_issued_func(unit_id integer, func integer, issued_at text, outdir text, tokens text, frac real);'
          'create index if not exists deep_issued_func_u on deep_issued_func(unit_id);')
BLOCK_HEAD = re.compile(r'^-- sub_([0-9A-Fa-f]{8}) \(\d+ B\)')
CUT = re.compile(r'\.\.\. (\d+) more body lines \((\d+) in all\)')


# ------------------------------------------------------------------------------------------------------------------ the blocks of a sheet
def split_blocks(deep):
    """the deep block text -> {function address: its lines (header `-- sub_X (N B)` first)}"""
    out, cur = {}, None
    for ln in deep.split('\n'):
        m = BLOCK_HEAD.match(ln)
        if m:
            cur = out.setdefault(int(m.group(1), 16), [])
        if cur is not None:
            cur.append(ln)
    return out


def block_frac(lines):
    """the share of a function's body its block showed: 0 for `no decomp`, (M-N)/M for the cut line, else 1"""
    text = '\n'.join(lines)
    if 'no decomp (' in text:
        return 0.0
    m = CUT.search(text)
    if m and int(m.group(2)) > 0:
        return max(0.0, (int(m.group(2)) - int(m.group(1))) / float(int(m.group(2))))
    return 1.0


def block_tokens(lines):
    """the tokens of one function block, as qreadissued.sheet_tokens reads a deep block (decomp offsets removed, `constants:` numbers >= 16)"""
    raw = [ln for ln in lines if not ln.lstrip().startswith(';') and 'listing generated' not in ln]
    ls = [qreadissued.CODE_OFF.sub('', ln) for ln in raw]
    toks = qreadissued._tok_common('\n'.join(ls)) | qreadissued.positions(raw)
    for ln in ls:
        if ln.strip().startswith('constants:'):
            for m in qreadissued.NUM.finditer(ln.split(':', 1)[1]):
                if qreadissued._int(m.group(1)) >= 16:
                    toks.add('c:%d' % qreadissued._int(m.group(1)))
    return toks


def sheet_func_tokens(text):
    """a sheet text -> {function address: (distinctive tokens sorted, frac)}; {} when it has no deep block. Distinctive = in this function's block and neither in the
    rest of the sheet nor in another function's block."""
    rest, deep = qreadissued.split_sheet(text)
    if not deep:
        return {}
    blocks = split_blocks('\n'.join(deep.split('\n')[1:]))
    toks = {a: block_tokens(ls) for a, ls in blocks.items()}
    base = qreadissued.tokens_of(rest)
    out = {}
    for a, t in toks.items():
        others = set()
        for b, u in toks.items():
            if b != a:
                others |= u
        out[a] = (sorted(t - base - others), block_frac(blocks[a]))
    return out


# ------------------------------------------------------------------------------------------------------------------ the table
def record_funcs(c, uid, text, at, outdir):
    """inside the caller's transaction: one deep_issued_func row per function block of the sheet text (idempotent per unit / function / outdir / issued_at) -> rows written"""
    n = 0
    for a, (tk, fr) in sheet_func_tokens(text).items():
        if c.execute('select 1 from deep_issued_func where unit_id=? and func=? and outdir=? and issued_at=?', (uid, a, outdir, at)).fetchone():
            c.execute('update deep_issued_func set tokens=?, frac=? where unit_id=? and func=? and outdir=? and issued_at=?', (json.dumps(tk, separators=(',', ':')), fr, uid, a, outdir, at))
        else:
            c.execute('insert into deep_issued_func values (?,?,?,?,?,?)', (uid, a, at, outdir, json.dumps(tk, separators=(',', ':')), fr))
            n += 1
    return n


def backfill(db=None):
    """per-function rows for every deep_issued row whose sheet file still holds the same block (its unit tokens are the file's) -> (rows written, sheets read, sheets changed or gone)"""
    c = qreadissued._connect(db)
    w = rd = gone = 0
    try:
        c.executescript(qreadissued.TABLE + FTABLE)
        rows = c.execute('select unit_id, issued_at, outdir, tokens from deep_issued').fetchall()
        c.execute('begin immediate')
        for u, at, outdir, tk in rows:
            texts = []
            for name in sheet_names(outdir, u):
                with open(os.path.join(outdir, name), encoding='utf-8', errors='replace') as fh:
                    texts.append(fh.read())
            if not texts:
                gone += 1
                continue
            if sorted(set().union(*[set(qreadissued.sheet_tokens(t)) for t in texts])) != sorted(json.loads(tk or '[]')):
                gone += 1
                continue
            rd += 1
            for t in texts:
                w += record_funcs(c, u, t, at, outdir)
        c.commit()
    finally:
        c.close()
    return w, rd, gone


def sheet_names(outdir, uid):
    """the sheet files of a unit in a folder: U.txt, or the parts U_1.txt .."""
    if not os.path.isdir(outdir):
        return []
    rx = re.compile(r'^%d(_\d+)?\.txt$' % uid)
    return sorted(n for n in os.listdir(outdir) if rx.match(n))


def load(c):
    """{unit: [(func, issued_at, tokens list, frac)]}; {} when the table is not there yet"""
    try:
        out = {}
        for u, f, at, tk, fr in c.execute('select unit_id, func, issued_at, tokens, frac from deep_issued_func'):
            out.setdefault(u, []).append((f, at or '', json.loads(tk or '[]'), 1.0 if fr is None else fr))
        return out
    except sqlite3.OperationalError:
        return {}


# ------------------------------------------------------------------------------------------------------------------ the evidence rule, per function
def reads_by_unit(c):
    """{unit: [reading rows]} the model readings that can evidence a function: not `tool`, medium / high, not refuted by a probe"""
    import qreadbest
    import qreadcode
    out = {}
    for r in qreadbest.rows(c):
        if r.get('model') == qreadcode.TOOL_MODEL or r.get('confidence') not in qreadissued.CONF or qreadbest.tier(r) < 0:
            continue
        out.setdefault(r['unit_id'], []).append(r)
    return out


def funcs_read(issued_u, readings):
    """{function: frac} read by the readings of one unit (issued_u: load()'s rows of the unit): the reading came at or after the sheet and cites the function's tokens"""
    out = {}
    for f, at, toks, fr in issued_u:
        for r in readings:
            if at <= (r.get('when_') or '') and qreadissued.cited(r.get('because'), toks):
                out[f] = max(out.get(f, 0.0), fr)
                break
    return out


# ------------------------------------------------------------------------------------------------------------------ the unit's functions and its share
def unit_table(shaper, units_con, ix, uid):
    """[(address, instructions, class or None)] of the unit's member functions, address order; instructions = function size / 4"""
    fs = sorted(a for (a,) in units_con.execute('select func from units where unit_id=?', (uid,)))
    sizes = {}
    if fs:
        sizes = dict(ix.execute('select addr, size from funcs where addr in (%s)' % ','.join(str(a) for a in fs)).fetchall())
    out = []
    for a in fs:
        s = shaper.shape(a)
        out.append((a, max(1, (sizes.get(a) or 0) // 4), s.cls if s else None))
    return out


def share_of(table, read):
    """-> dict(total, acc, cited, share) of a unit table [(addr, insns, cls)] and read {function: frac}; instructions of non-trivial functions only"""
    import qreadaccessor
    import qreadcode
    total = acc = 0
    cited = 0.0
    for a, n, cls in table:
        if cls in qreadcode.TRIVIAL:
            continue
        total += n
        if cls in qreadaccessor.ACC:
            acc += n
        elif a in read:
            cited += n * read[a]
    return {'total': total, 'acc': acc, 'cited': cited, 'share': ((acc + cited) / total) if total else 1.0}


def coverage(c, units, shaper, units_con, ix):
    """{unit: dict(total, acc, cited, share, nread, funcs)} for these units from the read store connection c"""
    iss, rb = load(c), reads_by_unit(c)
    out = {}
    for u in units:
        tb = unit_table(shaper, units_con, ix, u)
        rd = funcs_read(iss.get(u, []), rb.get(u, []))
        s = share_of(tb, rd)
        s.update(nread=len(rd), funcs=len(tb), has_rows=u in iss)
        out[u] = s
    return out


def is_func_read(cv, share=SHARE):
    """a unit's coverage dict -> counts as read by function coverage (a model reading read at least one function, and the share is reached)"""
    return cv['nread'] > 0 and cv['share'] >= share and cv['total'] > 0


def func_read_set(c, units, shaper, units_con, ix):
    """-> (set of units read by function coverage, {unit: coverage dict})"""
    cov = coverage(c, units, shaper, units_con, ix)
    return {u for u, cv in cov.items() if is_func_read(cv)}, cov


def real_func_set(c, units):
    """-> (func-read units, coverage dicts) of these units from the real index (accessor shapes, unit table, function sizes)"""
    import qreadaccessor
    import qunits
    sh = qreadaccessor.AccShaper()
    return func_read_set(c, units, sh, qunits.open_units(), sh.con())


def thin_deep(cov, deep):
    """deep-read units (qreadissued rule: a reading cited the sheet's block) whose per-function rows show less than SHARE of their code read: the reading saw only the biggest few"""
    return sorted(u for u in deep if u in cov and cov[u]['has_rows'] and cov[u]['total'] > 0 and cov[u]['share'] < SHARE)


def render(cov, members, kinds, deep=()):
    """coverage lines: the instruction share over the member units. cov {unit: dict}, members the units, kinds {unit: kind}; deep: the deep-read units (thin ones are listed)"""
    tot = sum(cov[u]['total'] for u in members if u in cov)
    acc = sum(cov[u]['acc'] for u in members if u in cov)
    cit = sum(cov[u]['cited'] for u in members if u in cov)
    code = sum(cov[u]['total'] for u in members if u in cov and kinds.get(u) in ('note', 'deep', 'tool', 'func'))
    return ['== function coverage (qreadfunc.py) of the %d member units no note / tool reading settles: a unit counts when its read functions hold >= %d %% of its non-trivial'
            ' instructions (accessors by tool, the rest by a reading citing that function\'s block)' % (len(cov), int(SHARE * 100)),
            '  non-trivial instructions %d: accessor tool readings %d (%.1f %%), model readings of a function\'s block %d (%.1f %%); the units counted as read in code (deep / func) hold %d (%.1f %%) of them'
            % (tot, acc, 100.0 * acc / max(1, tot), cit, 100.0 * cit / max(1, tot), code, 100.0 * code / max(1, tot)),
            '  deep-read units whose per-function rows show < %d %% of their code read (counted as deep-read, shown for the main session): %d' % (int(SHARE * 100), len(thin_deep(cov, set(deep) & set(members))))]
