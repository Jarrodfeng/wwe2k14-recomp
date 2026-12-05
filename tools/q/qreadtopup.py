r"""qreadtopup (S112 lane LISTINGTOPUP, part 1; Jarrod: "Definitely should be automatic"): a stored reading that says `listing needed: yes` is followed up by a TOP-UP sheet
with the FULL decomp of what it asked for, and nothing is audited while one is unread.

    py tools\q\q.py topup [SYSTEM_PREFIX ..] [--sheets DIR ..] [--units N,N | @FILE] [--batch NAME,NAME] [--out DIR] [--db PATH]
        no --out: lists the flagged units (state, functions) and writes nothing. --out DIR: one sheet DIR\U.txt per unit to top up, batch.txt, batch_list_NN
        (tools\q\qbatches.py, kind codefirst), records the sheets as issued (deep_issued + deep_issued_func, qreadissued.record; and topup_issued). Read with the
        code-reader (`batch_tool plan NAME --sheets DIR`), store with `q read store ANSWER --batch NAME_NN --model M --deep`.
    Selectors (their union): SYSTEM_PREFIX = the member units of every stored page whose name starts with it (qclaimview.page_units) plus every unit with a reading whose
    `system:` starts with it; --sheets DIR = the units of the sheets in a pick folder (U.txt / U_K.txt); --units; --batch = the units with a reading stored under these batch names.

Why: code-first sheets cut long functions (qreaddeep.BODY_LINES; qbatches keeps a batch readable). When the decisive part was cut the reader stored `listing needed: yes`
and nothing followed it up (S112 music pilot: one reader ran `q decomp` itself for 5 functions, the other left 6 units flagged, e.g. 12532's sub_82ACB340 tail).

State of a unit (its readings in id order, `tool` readings and ROLE readings (batch role_*, qreadbest.is_role: a role sheet never asks for the listing, its reading
stores listing needed: no) left out; L = the latest):
  clear    L says listing needed: no
  pending  L says yes and a top-up was issued at or after it whose sheet is still on disk: the top-up is out, unread
  open     L says yes and no top-up is out (a pending top-up whose sheet was deleted is issued anew: a unit is never pending on a sheet nobody can read), and either no
           top-up was issued before L, or L's `missing:` names a function (sub_X / 0x8XXXXXXX inside the code range, named()) that no top-up issued before L gave in full (S112 PARTOUTLINE: progress,
           a NEW top-up; before, a reading stored after a top-up counted as read even when it still said yes, so music 1276 / 12818 stayed open while `q topup` said 0)
  stuck    L says yes after a top-up and every function it names was already given in full by an earlier top-up of the unit (or it names none): never re-issued (so
           it cannot loop: each new top-up adds a function not given before); `q topup` lists it apart with the functions named, for a settle probe; final-audit
           refuses while it is stuck (a later reading with listing needed: no settles it). The pilot gates do not hold on it (blocking(stuck=False)).
`batch_tool next` passes the open / pending units of its stored batches to the code-first re-pick as --skip-units (tools\harness\batch_topup.waiting): a code-first
re-read of the unit stored before the top-up's reading would answer the top-up unread.
Functions of a sheet: every sub_X the reading's `missing:` names; when none of those is a function of the unit itself, also the functions its last code-first sheet CUT
(deep_issued_func frac < 1, the latest issue at or before L), else the unit's biggest function. Each is shown whole (qreaddeep.func_block, no cut).
Sheet layout (a code-first sheet, qreadissued.split_sheet reads it): line 1 the question, then the `deep read` block of the full decomps, then the CF_FACTS line with the
earlier reading (purpose, confidence, system, because, missing) for context; qreadbest keeps the better of the two readings.
The gates (tools\harness\pilot_gate.py): `batch_tool pilot-verdict` refuses while a unit of the pilot batches is open / pending, `batch_tool final-audit PAGE` while a
member unit of the page is; `batch_tool next` (tools\harness\batch_next.py) picks a top-up folder tuNN for the open units of every stored batch and withholds the
pilot's audit prompt until it is read.
S112 TOPUPNOTREAD: a reading that names a function it did NOT read (`sub_X (not read)` in purpose / because / missing, qnotread.of_reading) is open whatever its
`listing needed` says (RENDER100: 56 of the r100correct units said `listing needed: no` beside such names); those functions go on its sheet marked `named not read`,
with the same round rules (open_names: a later round sends only names no top-up gave, stuck when none is new). The cut / biggest fallback stays for a flagged reading.
S112 TOPUPBOUND (qreadbound.py): a unit's top-up covers only its own MEMBERS (and orphan functions, in no unit): a name that is a member of another unit never
keeps this unit open (open_names, unit_state); the sheet lists it after the block as "read in unit N" (N has a deep reading: cite it) or as an outer name, and
`q topup` prints the outer names of the selection for the coverage report.
Selftest (planted twins): py -I tools\q\qreadtopup_selftest.py; the not-read selection: py -I tools\q\qnotread_selftest.py; the bound: py -I tools\q\qreadbound_selftest.py
"""
import json
import os
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

TABLE = ('create table if not exists topup_issued(unit_id integer, issued_at text, outdir text, funcs text);'
         'create index if not exists topup_issued_u on topup_issued(unit_id);')
SUB = re.compile(r'\b(?:sub_|0x)(8[0-9A-Fa-f]{7})\b')      # a function named in missing: as sub_X or as its address 0x8XXXXXXX (music 1276: "the callback 0x82336310")
CODE = None         # (lo, hi) the image's code range (the q index's meta code_range), read once by code_range(); a selftest plants it
SHEET = re.compile(r'^(\d+)(?:_\d+)?\.txt$')
COLS = ('id', 'unit_id', 'purpose', 'confidence', 'because', 'missing', 'listing_needed', 'batch', 'model', 'when_', 'system')
HEAD = ('code-first sheet (unit %d) TOP-UP: the earlier reading of this unit (below the code) said `listing needed: yes`; here is the FULL decomp of the function(s) it '
        'asked for, nothing cut. Read the code and answer the unit again in the same format: what it DOES, the branch / loop / write that settles what the earlier reading '
        'could not, cited in because: by offset / constant / callee from this code; `listing needed: yes` again only for code outside these functions (name it in missing:).')
PLANT = None        # selftest twins only: 'skip_topup' (no unit is ever flagged: no top-up, no gate), 'drop_unit' (the selection loses its last flagged unit),
                    # 'counts_as_read' (the old rule: a reading stored after a top-up counts as read even if it still says yes)


class TopupError(Exception):
    pass


# ---------------------------------------------------------------------------------------------------------------- state
def readings(c, units):
    """{unit: [row dict]} in id order, `tool` and role readings left out"""
    import qreadbest
    out = {}
    us = sorted(set(int(u) for u in units))
    for k in range(0, len(us), 500):
        part = us[k:k + 500]
        q = 'select %s from unit_read where unit_id in (%s) order by id' % (','.join(COLS), ','.join('?' * len(part)))
        for r in c.execute(q, part):
            d = dict(zip(COLS, r))
            if (d.get('model') or '').strip().lower() == 'tool' or qreadbest.is_role(d):
                continue
            out.setdefault(d['unit_id'], []).append(d)
    return out


def issued(c):
    """{unit: [(issued_at, outdir)]} of the top-up sheets; {} before the first top-up"""
    try:
        out = {}
        for u, at, d in c.execute('select unit_id, issued_at, outdir from topup_issued'):
            out.setdefault(u, []).append((at or '', d or ''))
        return out
    except sqlite3.OperationalError:
        return {}


def issued_funcs(c):
    """{unit: [(issued_at, {addr})]} the functions each top-up sheet gave in full (topup_issued.funcs); {} before the first top-up"""
    try:
        out = {}
        for u, at, fs in c.execute('select unit_id, issued_at, funcs from topup_issued'):
            try:
                got = {int(SUB.search(f).group(1), 16) for f in json.loads(fs or '[]') if SUB.search(f)}
            except ValueError:
                got = set()
            out.setdefault(u, []).append((at or '', got))
        return out
    except sqlite3.OperationalError:
        return {}


def open_names(latest, bound=True):
    """the functions a reading leaves open: what missing: names when it says `listing needed: yes` (named), then what it says it did not read (qnotread);
    bound (S112 TOPUPBOUND, qreadbound.own): only members of the reading's own unit and orphans; bound=False: every name (qreadbound.elsewhere takes the rest)"""
    import qnotread
    import qreadbound
    out = list(named(latest.get('missing'))) if latest.get('listing_needed', 1) else []
    out = out + [a for a in qnotread.of_reading(latest) if a not in out]
    return qreadbound.own(out, latest.get('unit_id')) if bound else out


def new_named(latest, given):
    """the open functions of the reading (open_names) that no top-up in given [(issued_at, {addr})] issued before it gave"""
    last = latest.get('when_') or ''
    gv = set()
    for t, fs in given or []:
        if t < last:
            gv |= fs
    return [a for a in open_names(latest) if a not in gv]


def unit_state(rows, tops, live=None, given=None):
    """-> 'clear' / 'pending' / 'open' / 'stuck' of one unit (module doc). rows: its readings in id order; tops: its top-up issue times; live: those whose sheet is
    still on disk, None = all; given: [(issued_at, {addr})] the functions each top-up gave (issued_funcs). A top-up issued in the same second as the flagged reading
    belongs to it (issued for it)"""
    import qreadbound
    if not rows or not (rows[-1].get('listing_needed') or qreadbound.notread(rows[-1])):
        return 'clear'
    last = rows[-1].get('when_') or ''
    if PLANT == 'counts_as_read':
        prev = rows[-2].get('when_') or '' if len(rows) > 1 else ''
        if len(rows) > 1 and any(prev <= t < last for t in tops):
            return 'clear'
    if any(t >= last for t in (tops if live is None else live)):
        return 'pending'
    if PLANT != 'counts_as_read' and any(t < last for t in tops):
        return 'open' if new_named(rows[-1], given) else 'stuck'
    return 'open'


def blocking(c, units, stuck=False):
    """{unit: (state, latest reading)} of the units that are open or pending (the gates refuse while this is not empty); a pending unit's reading carries
    `topup_dir`, the folder of its newest top-up sheet. stuck=True (final-audit, `q topup`): the stuck units too, their reading carrying `named` (the functions it
    names, all given before)"""
    if PLANT == 'skip_topup':
        return {}
    rs, tops, gv = readings(c, units), issued(c), issued_funcs(c)
    out = {}
    for u in sorted(rs):
        ts = tops.get(u, [])
        live = [(at, d) for at, d in ts if os.path.isfile(os.path.join(d, '%d.txt' % u))]
        st = unit_state(rs[u], [at for at, _d in ts], [at for at, _d in live], gv.get(u, []))
        if st == 'pending':
            out[u] = (st, dict(rs[u][-1], topup_dir=max(live)[1]))
        elif st == 'stuck':
            if stuck:
                out[u] = (st, dict(rs[u][-1], named=open_names(rs[u][-1])))
        elif st != 'clear':
            out[u] = (st, rs[u][-1])
    return out


def blocking_db(db, units):
    """blocking() on a read store path (read-only); {} when there is no store"""
    if not db or not os.path.exists(db) or not units:
        return {}
    c = sqlite3.connect('file:%s?mode=ro' % db.replace('\\', '/'), uri=True)
    try:
        return blocking(c, units)
    except sqlite3.OperationalError:
        return {}
    finally:
        c.close()


def to_top_up(c, units):
    """[(unit, latest reading)] of the OPEN units (pending ones are out already), by unit"""
    sel = [(u, r) for u, (st, r) in sorted(blocking(c, units).items()) if st == 'open']
    if PLANT == 'drop_unit' and sel:
        sel = sel[:-1]
    return sel


def gate_text(blk, what):
    """the refusal line of a gate, or None"""
    if not blk:
        return None
    op = sorted(u for u, (s, _r) in blk.items() if s == 'open')
    pe = sorted(u for u, (s, _r) in blk.items() if s == 'pending')
    dirs = sorted({r.get('topup_dir') or '?' for s, r in blk.values() if s == 'pending'})
    parts = []
    if op:
        parts.append('open: %s: their top-up comes first: `py tools\\q\\q.py topup --units %s --out DIR` (`batch_tool next` picks it as a tuNN folder)'
                     % (' '.join(map(str, op)), ','.join(map(str, op))))
    if pe:
        parts.append('top-up issued, unread: %s: read its sheets in %s with the code-reader' % (' '.join(map(str, pe)), ' '.join(dirs)))
    stk = sorted(u for u, (s, _r) in blk.items() if s == 'stuck')
    if stk:
        parts.append('stuck (every function the reading names was already given in full by a top-up; a settle probe takes it): %s'
                     % ', '.join('%d [%s]' % (u, ' '.join('sub_%08X' % a for a in blk[u][1].get('named') or []) or 'names none') for u in stk))
    return ('%s: %d unit(s) say `listing needed: yes` or name a function they did not read, and are not read at full listing yet; %s; store the answers with --deep.'
            % (what, len(blk), '; '.join(parts)))


# ---------------------------------------------------------------------------------------------------------------- selection
def system_units(c, prefix):
    import qclaimview
    import qreadsys
    us = set()
    for p in qreadsys.stored_names(c):
        if p.startswith(prefix):
            us |= qclaimview.page_units(c, p)
    us |= {u for (u,) in c.execute("select distinct unit_id from unit_read where system like ? escape '\\'", (prefix.replace('_', '\\_') + '%',))}
    return us


def sheet_units(folder):
    if not os.path.isdir(folder):
        raise TopupError('--sheets %s: no such folder' % folder)
    return {int(m.group(1)) for n in os.listdir(folder) for m in [SHEET.match(n)] if m}


def batch_units(c, names):
    out = set()
    for b in names:
        if not b:           # a blind file written before the `batches` key (or by hand) has no batch name
            continue
        out |= {u for (u,) in c.execute('select distinct unit_id from unit_read where batch in (?,?)', (b, 'role_' + b))}
    return out


def parse_units(spec):
    if spec.startswith('@'):
        with open(spec[1:], encoding='utf-8') as fh:
            spec = fh.read()
    return {int(x) for x in re.split(r'[\s,]+', spec) if x.strip()}


# ---------------------------------------------------------------------------------------------------------------- functions of a sheet
def code_range():
    """(lo, hi) of the image's code (the q index's meta code_range, read-only, once); without the index every address counts"""
    global CODE
    if CODE is None:
        try:
            import qnames
            con = sqlite3.connect('file:%s?mode=ro' % qnames.INDEX_DB.replace('\\', '/'), uri=True)
            try:
                lo, hi = json.loads(con.execute("select value from meta where key='code_range'").fetchone()[0])
            finally:
                con.close()
            CODE = (int(lo), int(hi))
        except Exception:       # noqa: BLE001 - no index: the bare form is taken as it is
            CODE = (0, 0xFFFFFFFF)
    return CODE


def named(missing):
    """the functions missing: names: every sub_X, and a bare 0x8XXXXXXX only inside the code range (S112 PARTOUTLINE review: 150 of the 151 bare addresses in the
    stored flagged readings were globals, e.g. "what the global 0x8395C874 is"; taken as functions they opened a top-up of a block with no decomp)"""
    seen = []
    for m in SUB.finditer(missing or ''):
        a = int(m.group(1), 16)
        if m.group(0).startswith('0x'):
            lo, hi = code_range()
            if not lo <= a <= hi:
                continue
        if a not in seen:
            seen.append(a)
    return seen


def trimmed(c, uid, upto):
    """the functions the unit's latest code-first sheet issued at or before `upto` cut (deep_issued_func frac < 1), biggest share cut first"""
    try:
        rows = c.execute('select func, issued_at, frac from deep_issued_func where unit_id=? and issued_at<=?', (uid, upto or '9999')).fetchall()
    except sqlite3.OperationalError:
        return []
    if not rows:
        return []
    at = max(r[1] for r in rows)
    return [f for f, _a, fr in sorted(rows, key=lambda r: (r[2] if r[2] is not None else 1.0, r[0])) if _a == at and fr is not None and 0.0 < fr < 1.0]


def functions(c, uid, latest, unit_of, biggest):
    """-> [(addr, why)] the functions of the unit's top-up sheet. unit_of(addr) -> unit or None; biggest(uid) -> addr or None"""
    # S112 main session: a function an earlier top-up of this unit already gave in full is not given again, and the cut / biggest fallback is for the
    # FIRST top-up only (music 12818's 2nd-4th rounds re-sent its biggest function sub_82AEC4D8 each time: a 141 KB sheet for one new function).
    # S112 TOPUPNOTREAD: a function the reading says it did not read (and missing: does not name) is marked `named not read`; a reading that says
    # `listing needed: no` gets only those (no cut / biggest fallback: it asked for no listing)
    given = issued_funcs(c).get(uid, [])
    nm = new_named(latest, given)
    flagged = latest.get('listing_needed', 1)
    miss = set(named(latest.get('missing'))) if flagged else set()
    out = [(a, 'named in missing:' if a in miss else 'named not read') for a in nm]
    if given or not flagged:
        return out
    nm = [a for a in nm if a in miss]
    if not any(unit_of(a) == uid for a in nm):
        cut = trimmed(c, uid, latest.get('when_'))
        out += [(a, 'cut on the earlier sheet') for a in cut if a not in nm]
        if not cut:
            b = biggest(uid)
            if b is not None and b not in nm:
                out.append((b, 'the unit\'s biggest function (no cut function recorded)'))
    return out


# ---------------------------------------------------------------------------------------------------------------- the sheet
def compose(uid, latest, blocks, others=None):
    """blocks [(addr, size, why, [lines])] -> the top-up sheet text; others: qreadbound.elsewhere of the reading's names (listed after the earlier reading)"""
    out = [HEAD % uid]
    out.append('deep read (TOP-UP, the full q decomp of %d function(s): %s):' % (len(blocks), ', '.join('sub_%08X (%s)' % (a, why) for a, _s, why, _l in blocks)))
    for a, size, _why, lines in blocks:
        out.append('-- sub_%08X (%d B)' % (a, size))
        out += lines
    import qreadissued
    out.append('%s: the earlier reading of unit %d (stored %s, batch %s, %s), the one an answer here replaces when it is better:'
               % (qreadissued.CF_FACTS, uid, latest.get('when_') or '?', latest.get('batch') or '-', latest.get('model') or '?'))
    for k in ('purpose', 'confidence', 'system', 'because', 'missing'):
        out.append('  %s: %s' % (k, re.sub(r'\s+', ' ', str(latest.get(k) or '')).strip()))
    import qreadbound
    ln = qreadbound.sheet_line(others)
    if ln:
        out.append(ln)
    import qcallgloss
    import qsubthis
    import qretgloss      # S112 RETGLOSS: what a constant-return callee returns and when
    import qindexfold      # S112 INDEXFOLD: shifted indexed addresses folded (in_r3+8576 + 4*in_r4)
    return qindexfold.fold(qcallgloss.gloss(qretgloss.annotate(qsubthis.annotate('\n'.join(out) + '\n'))))      # S112 ALLOCGLOSS: the allocator pair glossed; SUBTHIS: where a slot's this points


class Index:
    """the unit / size lookups and the decomp connection (the real index)"""

    def __init__(self):
        import qnames
        import qunits
        self.units = sqlite3.connect('file:%s?mode=ro' % qunits.UNITS_DB.replace('\\', '/'), uri=True)
        self.ix = sqlite3.connect('file:%s?mode=ro' % qnames.INDEX_DB.replace('\\', '/'), uri=True)
        self.con = None

    def unit_of(self, a):
        r = self.units.execute('select unit_id from units where func=?', (a,)).fetchone()
        return r[0] if r else None

    def size(self, a):
        r = self.ix.execute('select size from funcs where addr=?', (a,)).fetchone()
        return r[0] if r else 0

    def biggest(self, uid):
        import qreaddeep
        fs = qreaddeep.top_funcs(self, uid, 1)
        return fs[0][1] if fs else None

    def block(self, a):
        import qreaddeep
        self.con = self.con or qreaddeep.connect()
        return qreaddeep.func_block(self.con, a, body_lines=10 ** 9)


def write(c, sel, outdir, index=None, db=None, record=True):
    """sel [(unit, latest reading)] -> [(unit, bytes, [addr])]; sheets, batch.txt, batch_list_NN; the issue recorded (deep_issued, deep_issued_func, topup_issued)"""
    import qreadbound
    index = index or Index()
    os.makedirs(outdir, exist_ok=True)
    res = []
    deep = qreadbound.deep_units(c) if sel else set()
    for u, latest in sel:
        fs = functions(c, u, latest, index.unit_of, index.biggest)
        blocks = [(a, index.size(a), why, index.block(a)) for a, why in fs]
        text = compose(u, latest, blocks, qreadbound.elsewhere(open_names(latest, bound=False), u, deep))
        with open(os.path.join(outdir, '%d.txt' % u), 'w', encoding='utf-8', newline='\n') as fh:
            fh.write(text)
        res.append((u, len(text.encode('utf-8')), [a for a, _w in fs]))
    with open(os.path.join(outdir, 'batch.txt'), 'w', encoding='utf-8', newline='\n') as fh:
        for u, b, fs in res:
            fh.write('%d.txt\tunit %d\t%d B\ttopup %s\n' % (u, u, b, ' '.join('sub_%08X' % a for a in fs)))
    import qbatches
    qbatches.write_lists(outdir, [('%d.txt\tunit %d\t%d B\ttopup' % (u, u, b), b) for u, b, _f in res], kind='codefirst')
    if record and res:
        record_issue(res, outdir, db)
    return res


def record_issue(res, outdir, db=None):
    """deep_issued / deep_issued_func (the deep rule counts the answer) and topup_issued (the state), one time stamp"""
    import qreadissued
    now = time.strftime('%Y-%m-%d %H:%M:%S')
    qreadissued.record([u for u, _b, _f in res], outdir, db=db, when=now)
    cw = qreadissued._connect(db)
    try:
        cw.executescript(TABLE)
        cw.execute('begin immediate')
        for u, _b, fs in res:
            cw.execute('insert into topup_issued values (?,?,?,?)', (u, now, os.path.abspath(outdir), json.dumps(['sub_%08X' % a for a in fs])))
        cw.commit()
    finally:
        cw.close()


# ---------------------------------------------------------------------------------------------------------------- CLI
def main(argv):
    a = list(argv)

    def take(flag):
        vals = []
        while flag in a:
            i = a.index(flag)
            if i + 1 >= len(a):
                raise TopupError('%s needs a value' % flag)
            vals.append(a[i + 1])
            del a[i:i + 2]
        return vals
    sheets, units, batches, outs, dbs = take('--sheets'), take('--units'), take('--batch'), take('--out'), take('--db')
    prefixes = [x for x in a if not x.startswith('--')]
    if not (sheets or units or batches or prefixes):
        raise TopupError('q topup [SYSTEM_PREFIX ..] [--sheets DIR] [--units N,N|@FILE] [--batch NAME,NAME] [--out DIR] [--db PATH]: give at least one selector')
    import qread
    db = dbs[0] if dbs else None
    c = qread.open_ro(db) if db else qread.open_ro()
    if c is None:
        raise TopupError('no read store')
    try:
        sel = set()
        for p in prefixes:
            sel |= system_units(c, p)
        for s in sheets:
            sel |= sheet_units(s)
        for s in units:
            sel |= parse_units(s)
        for s in batches:
            sel |= batch_units(c, [x for x in s.split(',') if x])
        blk = blocking(c, sel, stuck=True)
        todo = to_top_up(c, sel)
        print('top-up: %d of %d selected units say `listing needed: yes` or name a function `(not read)`, and are not read at full listing (%d open, %d pending: a top-up issued, unread; %d stuck)'
              % (len(blk), len(sel), sum(1 for s, _r in blk.values() if s == 'open'), sum(1 for s, _r in blk.values() if s == 'pending'),
                 sum(1 for s, _r in blk.values() if s == 'stuck')))
        import qreadbound
        deep = qreadbound.deep_units(c)

        def other(r, u):
            e = qreadbound.elsewhere(open_names(r, bound=False), u, deep)
            return ('  | other units: %s' % ' '.join('sub_%08X [%s]' % (a, 'read in %d' % n if k == 'read' else 'outer, unit %d' % n) for a, n, k in e)) if e else ''
        idx = None
        for u, (st, r) in sorted(blk.items()):
            if st == 'stuck':
                continue
            if idx is None:
                idx = Index()
            fs = functions(c, u, r, idx.unit_of, idx.biggest)
            print('  unit %d  %s  (batch %s, %s)  functions: %s  | missing: %s%s' % (u, st, r.get('batch'), r.get('when_'), ' '.join('sub_%08X [%s]' % (x, w) for x, w in fs) or '-',
                                                                               re.sub(r'\s+', ' ', r.get('missing') or '')[:160], other(r, u)))
        stk = [(u, r) for u, (st, r) in sorted(blk.items()) if st == 'stuck']
        if stk:
            print('stuck (never re-issued: every function the reading names was already given in full by a top-up; for a settle probe): %d' % len(stk))
            for u, r in stk:
                print('  unit %d  stuck  (batch %s, %s)  named: %s  | missing: %s%s' % (u, r.get('batch'), r.get('when_'), ' '.join('sub_%08X' % a for a in r.get('named') or []) or '-',
                                                                                    re.sub(r'\s+', ' ', r.get('missing') or '')[:160], other(r, u)))
        for ln in qreadbound.report(c, sel, deep):
            print(ln)
        if not outs:
            print('top-up: no --out: nothing written')
            return 0
        if not todo:
            print('top-up: no open unit: nothing written to %s' % outs[0])
            return 0
        res = write(c, todo, outs[0], index=idx, db=db)
    finally:
        c.close()
    print('sheets: %d top-up sheets, %d B (full decomps of %d functions) -> %s' % (len(res), sum(b for _u, b, _f in res), sum(len(f) for _u, _b, f in res), outs[0]))
    print('read: py -I tools\\harness\\batch_tool.py plan NAME --sheets %s   (code-reader; store each with `q read store ANSWER --batch NAME_NN --model M --deep`)' % outs[0])
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except TopupError as e:
        print('q topup: %s' % e, file=sys.stderr)
        sys.exit(2)
