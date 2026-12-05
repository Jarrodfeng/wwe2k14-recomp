r"""qreadcheck (S112 lane READCHECK, RENDER100 deep pass): the NUMBERS a stored reading states, looked up mechanically in its unit's [C tool] facts,
before anyone spends a verifier on it.

    py tools\q\q.py read check UNIT[,UNIT..] [--batch NAME | --id N] [--rows-only] [--json]
    py tools\q\q.py read check --all-pages PREFIX [--top N] [--out FILE] [--rows-only]

Why: the code readers store readings whose numbers are sometimes wrong (RENDER100 deep pass, settled by Opus verifiers: unit 14270 said a sampler
loop runs 0..3 where the code compares with 22; 14347 left out stores; 2427 gave the word indexes 2144 / 2191 as byte offsets, the bytes are
+8576 / +8764; 9377 named the wrong global). A verifier group costs ~450k tokens; the ~500 small units had no check. This one costs none.

The reading: the unit's best reading (qreadbest.best_row; its own purpose when a role reading lent it one), or --batch NAME (the newest reading of
the unit stored under that batch; a batch prefix when no exact name) / --id N. Its `purpose:` and `because:` are read (`missing:` asks, it states nothing).

What a reading states (tokens, left to right; READ_TOKEN):
  sub      sub_XXXXXXXX                                   a function
  addr     0x82xxxxxx / 0x83xxxxxx, vtXXXXXXXX, a bare 8-hex 82xxxxxx / 83xxxxxx
  off      +N (decimal): a byte offset, or an instruction position +HEX when it reads as one (`+20` is either)
  at       +HEX with a letter (+4C, +1B4): an instruction position only
  const    a bare integer (-1, 22, 65535), a hex value 0xFFFFE3FF, a stride `16i` / `40*i` / `+40*i`
  float    9.58738e-05, 0.01; a fraction 1/255 is its float, else its two integers
  range    a..b (+8960..+8976, 16..19, +E8..+168): each end is a token of its own kind, and the end is marked (rule A4); an end without + is
           decimal or 0x hex (c4..c7 is no range of numbers)
  Not read: a digit inside a word (r29, u64, in_r3, device_set_flag_31, D3D), `ret#24`, a block `@82BB7F64`, and the integer after `unit` /
  `units` / `cluster` / `batch` / `listing` (a unit id or a sheet's own numbering is no code fact).

The unit's facts (Facts / unit_facts), every member function of the unit (units.s1.db):
  rows      the `q branches` store rows (qbranches.py, out\harness\index\branches.s1.json): each row's at, text and when (stores, call arguments,
            compares of the if blocks, switch cases, return values) and its tables
  listing   the cached blind `q decomp` of the member (qdecomp.decompile: body lines + the summary lines, incl. `constants:`): the text the rows are
            read off; it also holds what no row carries (a loop's `while (r29+1 < 22)`, a phi start `@82BB7EC0 48`). --rows-only leaves it out.
  fold      every rows / listing text passed through qindexfold.fold first: `[((in_r4+2144 << 2) + in_r3)]` gives the byte offset +8576
  fields    fields.s2.db rows(func, off): the offsets the field index has for the member
  names     the db names (qreadclaim.load_db) of the member and of its direct callees: their numbers (store_byte_10499 -> 10499)
  graph     index.db edges: the members' direct callees and callers; fields.s2.db vstores -> slots: the functions of the vtables a member stores
  named     NAMED NEIGHBOURS (add_named): a direct callee / caller of a member that the reading names by sub_ gets its rows / listing / fields /
            name read the same way, into a set of its own (a wrapper's reading cites the wrapped callee's code); one ring, never a callee's
            callee's code. A number is looked up in the members' sets and in the set of the neighbour in SCOPE (scopes(): the last sub_ named
            in the same clause), never in every neighbour at once
Sets taken off those texts (HARVEST): OFFS = every `+N` / `-N` right after a name or bracket that is no shift operand (`in_r4+2144 << 2` gives no
offset 2144), plus fields offs; ATS = the instruction positions (`  +HEX ` line heads, `// +HEX` comments, row at); CONSTS = every free integer,
hex value and float; ADDRS = every image address 0x82.. / 0x83.. (hex or its decimal form); SUBS = every sub_ in the texts, the members, callees,
callers, vtable slot functions.

Lookup of one token:
  sub     in SUBS, else FOREIGN (the reading names a function that is not in its code, its callees or callers)
  addr    in ADDRS or SUBS or the vtables a member stores, or inside a member's code (an instruction address 0x82BB7F50 of sub_82BB7EC0)
  off     N in OFFS, or 0xN in ATS (an instruction position), or N in the names' numbers
  at      in ATS
  const   in CONSTS or OFFS or the names' numbers (a reader writes an offset bare: "the 10548 fields")
  float   within 1e-3 (relative) of a float or an integer of CONSTS
ALLOW (a number that is legitimately absent; the whole rule set, nothing else; for const tokens only, except A4):
  A1  -1, 0, 1 (a flag, a sign, a step)
  A2  a power of two below 64 (a size, a stride, a bit number)
  A3  the sum or product of two numbers of the SAME reading that were found (17 slots of 40 bytes: 680)
  A4  a range end b (const / off) whose b+1 a compare of the code tests against (BOUNDS: the number after < <= > >= != == in the rows / listing):
      an inclusive end of an exclusive bound, 0..21 for `< 22` (a first form took any found b+1: 19 passed on a 20 from `+20`; dropped)
  A5  N after the word `slot` whose 4*N is in OFFS (vtable slot 33 = +132)
Score: ratio = found / (found + suspect) (allowed counts in neither). FLAGGED when the reading names a FOREIGN sub, or holds at least
FLAG_MIN_SUSPECT suspect numbers, or its ratio is below LOW_RATIO. One unfound number can be a slip of the harvest; two are two claims nobody can
back, however many other numbers were found (a first rule also asked a ratio below 0.9: a reading of ~50 numbers then needed 5 wrong ones, and
14270's wrong loop bounds passed at 0.94; dropped). A suspect is a FLAG for a verifier, never a verdict: the reading may cite a callee's code.
Two source rules learnt on the re-find units: fields.s2.db rows of rw 'A' (an addi, address arithmetic) are no byte offset (2427: the field
index holds 2144 / 2191 / 216 as 'A' rows: the word index before the shift), so only R / W rows count; a db name's number counts only from
NAME_MIN (64) up (14270: words_12_16 / bits17_19 made a wrong loop range 16..19 look found).

--all-pages PREFIX: every member unit of the stored pages named PREFIX* and every unit whose reading's system starts with it (qreadtopup.system_units);
prints the flagged units ranked (most suspect numbers first, then lowest ratio), --top N of them (30), and writes the JSON of every unit (--out
FILE, default out\readcheck\PREFIX.json) for a later verifier batch.
Selftest (planted facts and readings): py -I tools\q\qreadcheck_selftest.py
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

FLAG_MIN_SUSPECT = 2
LOW_RATIO = 0.6
FLOAT_TOL = 1e-3
PLANT = None        # selftest twins only: 'offset_as_const' (an +N offset is looked up among every number of the code, so a word index passes as a byte offset)


class CheckError(Exception):
    pass


# ---------------------------------------------------------------------------------------------------------------- the reading's numbers
READ_TOKEN = re.compile(r'''
    (?P<sub>\bsub_[0-9A-Fa-f]{8}\b)
  | (?P<vt>\bvt(?:0x)?(?P<vth>8[23][0-9A-Fa-f]{6})\b)
  | (?P<range>(?<![\w.#@$])(?P<r1>\+[0-9A-Fa-f]+|-?0x[0-9A-Fa-f]+|-?\d+)\.\.(?P<r2>\+[0-9A-Fa-f]+|-?0x[0-9A-Fa-f]+|-?\d+)(?![\w.]))
  | (?P<float>(?<![\w.#@$])-?(?:\d+\.\d+(?:[eE][-+]?\d+)?|\d+[eE]-\d+)(?![\w.]))
  | (?P<frac>(?<![\w.#@$/])(?P<fa>\d+)/(?P<fb>\d+)(?![\w./]))
  | (?P<hex>(?<![\w.#@$])0x(?P<hx>[0-9A-Fa-f]+)\b)
  | (?P<bare>(?<![\w.#@$+])(?P<bh>8[23][0-9A-Fa-f]{6})(?![\w.]))
  | (?P<stride>(?<![\w.#@$])\+?(?P<sv>\d+)\*?i\b)
  | (?P<off>\+(?P<ov>[0-9A-Fa-f]+)(?P<ostar>\*)?(?![\w.]))
  | (?P<int>(?<![\w.#@$+])-?\d+(?![\w.]))
''', re.X)
SKIP_AFTER = re.compile(r'\b(?:unit|units|cluster|batch|listing|S1\d\d)\s*$', re.I)


def _end(s):
    """one end of a range -> (kind, value, text)"""
    t = s.lstrip('+-')
    plus = s.startswith('+')
    if t.lower().startswith('0x'):
        return ('const', int(t, 16), s)
    if re.fullmatch(r'\d+', t):
        v = int(t) * (-1 if s.startswith('-') else 1)
        return ('off' if plus else 'const', v, s)
    if re.fullmatch(r'[0-9A-Fa-f]+', t):
        return ('at', int(t, 16), s)
    return None


def tokens(text):
    """-> [(kind, value, text, mark)] the numbers a reading's text states; mark: 'end' (a range end), 'slot' (after the word slot), '' """
    out = []
    for m in READ_TOKEN.finditer(text or ''):
        g = m.lastgroup
        before = text[:m.start()]
        if g == 'sub':
            out.append(('sub', int(m.group('sub')[4:], 16), m.group(0), ''))
        elif g == 'vt':
            out.append(('addr', int(m.group('vth'), 16), m.group(0), ''))
        elif g == 'range':
            e1, e2 = _end(m.group('r1')), _end(m.group('r2'))
            if e1 is None or e2 is None:
                continue
            if e1[0] == 'at' or e2[0] == 'at':      # +E8..+168: both ends are instruction positions
                e1 = ('at', int(m.group('r1').lstrip('+-'), 16), e1[2])
                e2 = ('at', int(m.group('r2').lstrip('+-'), 16), e2[2])
            elif e1[0] == 'off' and e2[0] == 'const':       # +8960..8976: the second end inherits the +
                e2 = ('off', e2[1], e2[2])
            out.append(e1 + ('',))
            out.append(e2 + ('end',))
        elif g == 'float':
            out.append(('float', float(m.group(0)), m.group(0), ''))
        elif g == 'frac':
            a, b = int(m.group('fa')), int(m.group('fb'))
            out.append(('float', a / b if b else 0.0, m.group(0), 'frac'))
        elif g == 'hex':
            v = int(m.group('hx'), 16)
            out.append(('addr' if 0x82000000 <= v < 0x84000000 else 'const', v, m.group(0), ''))
        elif g == 'bare':
            out.append(('addr', int(m.group('bh'), 16), m.group(0), ''))
        elif g == 'stride':
            out.append(('const', int(m.group('sv')), m.group(0), ''))
        elif g == 'off':
            t = m.group('ov')
            if m.group('ostar'):
                out.append(('const', int(t), m.group(0), ''))
            elif re.fullmatch(r'\d+', t):
                out.append(('off', int(t), m.group(0), ''))
            else:
                out.append(('at', int(t, 16), m.group(0), ''))
        elif g == 'int':
            if SKIP_AFTER.search(before):
                continue
            out.append(('const', int(m.group(0)), m.group(0), 'slot' if re.search(r'\bslot\s*$', before, re.I) else ''))
    return out


# ---------------------------------------------------------------------------------------------------------------- the code's numbers
H_AT = re.compile(r'^\s*\+([0-9A-F]+)\s|//\s*\+([0-9A-F]+)\b', re.M)
H_OFF = re.compile(r'(?<=[\w\])@#])([+-])(\d+)(?![\w.]|\s*<<)')
H_HEX = re.compile(r'(?<![\w.])0x([0-9A-Fa-f]+)\b')
H_FLOAT = re.compile(r'(?<![\w.#@])-?(?:\d+\.\d+(?:[eE][-+]?\d+)?|\d+[eE][-+]?\d+)(?![\w.])')
H_INT = re.compile(r'(?<![\w.#@:$])-?\d+(?![\w.])')
H_SUB = re.compile(r'\bsub_([0-9A-Fa-f]{8})\b')
H_CMP = re.compile(r'(?:<=?|>=?|!=|==)\s*(-?(?:0x[0-9A-Fa-f]+|\d+))(?![\w.])')
H_DEC_ADDR = re.compile(r'(?<![\w.])(2[12]\d{8})(?![\w.])')
NAME_NUM = re.compile(r'(?:^|_)(0x[0-9A-Fa-f]+|\d+)(?=_|$)')
NAME_MIN = 64


class UnitFacts:
    """the number sets of one unit; src: {(set, value): source} the first source that gave it"""

    def __init__(self):
        self.offs, self.ats, self.consts, self.floats, self.addrs, self.subs, self.namenums = set(), set(), set(), set(), set(), set(), set()
        self.bounds = set()     # the numbers a compare of the code tests against (`< 22`, `!= 0`): rule A4
        self.vts = set()
        self.members = []
        self.spans = []         # (lo, hi) the members' code: an address inside is an instruction of the unit
        self.callees, self.callers = set(), set()       # the members' direct neighbours (index edges): add_named reads the named ones
        self.no_listing = []
        self.no_rows = []
        self.src = {}

    def _put(self, kind, v, src):
        getattr(self, kind).add(v)
        self.src.setdefault((kind, v), src)

    def harvest(self, text, src):
        import qindexfold
        text = qindexfold.fold(text)
        for m in H_AT.finditer(text):
            self._put('ats', int(m.group(1) or m.group(2), 16), src)
        for m in H_OFF.finditer(text):
            self._put('offs', int(m.group(2)) * (-1 if m.group(1) == '-' else 1), src)
        for m in H_HEX.finditer(text):
            v = int(m.group(1), 16)
            self._put('addrs' if 0x82000000 <= v < 0x84000000 else 'consts', v, src)
        for m in H_DEC_ADDR.finditer(text):
            v = int(m.group(1))
            if 0x82000000 <= v < 0x84000000:
                self._put('addrs', v, src)
        for m in H_FLOAT.finditer(text):
            self._put('floats', float(m.group(0)), src)
        for m in H_INT.finditer(text):
            self._put('consts', int(m.group(0)), src)
        for m in H_SUB.finditer(text):
            self._put('subs', int(m.group(1), 16), src)
        for m in H_CMP.finditer(text):
            t = m.group(1)
            self._put('bounds', int(t, 16) if '0x' in t else int(t), src)

    def name_numbers(self, name, src):
        for m in NAME_NUM.finditer(name or ''):
            t = m.group(1)
            v = int(t, 16) if t.lower().startswith('0x') else int(t)
            if v >= NAME_MIN:       # a smaller number in a name is a bit position or a count (bits17_19, words_12_16), not a field or a value
                self._put('namenums', v, src)


class Facts:
    """the real sources, read-only, loaded once. A selftest gives its own object with the same methods."""

    def __init__(self):
        import qbranches
        import qnames
        import qreaddeep
        import qreadclaim
        import qunits
        self.store = None
        for p in (qbranches.store_path(), os.path.join(qbranches.idx_dir(), qbranches.STORE_NAME)):
            try:
                with open(p, encoding='utf-8') as f:
                    d = json.load(f)
            except (OSError, ValueError):
                continue
            if d.get('version') == qbranches.VERSION:
                self.store = d.get('funcs', {})
                self.store_built = d.get('built')
                break
        if self.store is None:
            raise CheckError('no branches store (py -I tools\\q\\qbranches.py --pass render100, ~2 min)')
        self.con = qreaddeep.connect()
        self.units = sqlite3.connect('file:%s?mode=ro' % qunits.UNITS_DB.replace('\\', '/'), uri=True)
        self.fd = sqlite3.connect('file:%s?mode=ro' % os.path.join(qnames.IDX, 'fields.s2.db').replace('\\', '/'), uri=True)
        self.db = qreadclaim.load_db()[0]

    def members(self, uid):
        return [f for (f,) in self.units.execute('select func from units where unit_id=? order by func', (uid,))]

    def rows(self, a):
        fd = self.store.get('sub_%08X' % a)
        return fd if fd else None

    def listing(self, a):
        import qdecomp
        try:
            r = qdecomp.decompile(self.con, a)
        except qdecomp.DecompError:
            return None
        return list(r.get('lines') or []) + qdecomp.summary_lines(r['summary'])

    def size(self, a):
        r = self.con.execute('select size from funcs where addr=?', (a,)).fetchone()
        return (r[0] or 0) if r else 0

    def field_offs(self, a):
        return {o for (o,) in self.fd.execute('select distinct off from rows where func=? and off is not null and rw in (?, ?)', (a, 'R', 'W'))}

    def callees(self, a):
        return {d for (d,) in self.con.execute("select dst from edges where src=? and kind in ('call','tail')", (a,))}

    def callers(self, a):
        return {s for (s,) in self.con.execute("select src from edges where dst=? and kind in ('call','tail')", (a,))}

    def vtables(self, a):
        """{vt: {slot functions}} of the vtables the member stores"""
        out = {}
        for (vt,) in self.fd.execute('select distinct vt from vstores where func=?', (a,)):
            out[vt] = {f for (f,) in self.fd.execute('select func from slots where vt=?', (vt,))}
        return out

    def name(self, a):
        e = self.db.get(a)
        return e[0] if e else None


def add_code(facts, u, a, tag, rows_only=False):
    """one function's code facts into u: its rows, its listing (unless rows_only), its fields R/W offsets, its db name's numbers; tag says
    whose ('member' / 'named callee' / 'named caller'), the source of each value"""
    fn = '%s sub_%08X' % (tag, a) if tag != 'member' else 'sub_%08X' % a
    u.spans.append((a, a + facts.size(a)))
    fd = facts.rows(a)
    if fd is None:
        u.no_rows.append(a)
    else:
        for r in fd.get('rows') or []:
            if r.get('at'):
                u._put('ats', int(r['at'].lstrip('+'), 16), 'rows %s' % fn)
            u.harvest('%s %s' % (r.get('text') or '', r.get('when') or ''), 'rows %s' % fn)
        for t in fd.get('tables') or []:
            u.harvest('%s %s' % (t.get('addr') or '', t.get('words') or ''), 'rows %s table' % fn)
    if not rows_only:
        ls = facts.listing(a)
        if ls is None:
            u.no_listing.append(a)
        else:
            u.harvest('\n'.join(ls), 'listing %s' % fn)
    for o in facts.field_offs(a):
        u._put('offs', o, 'fields %s' % fn)
    u.name_numbers(facts.name(a), 'name %s' % fn)


def add_named(facts, u, subs, rows_only=False):
    """NAMED NEIGHBOURS -> {addr: UnitFacts}: the code facts of each direct callee / caller of a member that the reading names by sub_, each
    in its own set (a reading of a wrapper cites the code of the callee it wraps: 14358 `sub_82C1B1C0 +24 [in_r3]=1`). One ring: a function a
    neighbour's code names is a known sub (no FOREIGN), its code is not read."""
    out = {}
    for a in subs:
        if a in u.members or a in out or not (a in u.callees or a in u.callers):
            continue
        nf = UnitFacts()
        add_code(facts, nf, a, 'named callee' if a in u.callees else 'named caller', rows_only)
        out[a] = nf
    return out


CLAUSE = re.compile(r';|\n|\.(?=\s|$)')


def scopes(text, toks, nbs=(), members=()):
    """per token: the neighbour in scope, or None. A named neighbour's sub_ (nbs) opens its scope; it lasts to the end of the clause (`;`, a
    line end, a sentence's `. `), the next neighbour's name or a member's name (back to the members only); any other sub_ (a callee of the
    neighbour, 14358 `+78 sub_82BAF2E8(in_r3+8, r5)` inside sub_82C1B1C0's clause) leaves the scope as it is. A number is looked up in the
    members' facts and in the scope's neighbour only (a callee's own small numbers never back a loop range of the member: 14270)."""
    ends = [m.start() for m in CLAUSE.finditer(text)]
    out, cur, cur_clause, last = [], None, -1, 0
    for kind, v, t, _mark in toks:
        p = text.find(t, last)
        p = last if p < 0 else p
        last = p + len(t) if p >= last else last
        clause = sum(1 for e in ends if e < p)
        if clause != cur_clause:
            cur, cur_clause = None, clause
        if kind == 'sub' and v in nbs:
            cur = v
        elif kind == 'sub' and v in members:
            cur = None
        out.append(cur)
    return out


def unit_facts(facts, uid, rows_only=False):
    u = UnitFacts()
    u.members = facts.members(uid)
    for a in u.members:
        fn = 'sub_%08X' % a
        u._put('subs', a, 'member')
        add_code(facts, u, a, 'member', rows_only)
        for c in facts.callees(a):
            u.callees.add(c)
            u._put('subs', c, 'callee of %s' % fn)
            u.name_numbers(facts.name(c), 'name of callee sub_%08X' % c)
        for c in facts.callers(a):
            u.callers.add(c)
            u._put('subs', c, 'caller of %s' % fn)
        for vt, fs in facts.vtables(a).items():
            u._put('vts', vt, 'vtable stored by %s' % fn)
            for f in fs:
                u._put('subs', f, 'slot of vt%08X' % vt)
    return u


# ---------------------------------------------------------------------------------------------------------------- the lookup
def _float_found(u, v):
    for x in list(u.floats) + [float(c) for c in u.consts]:
        if x == v or (x and abs(x - v) <= FLOAT_TOL * abs(x)):
            return True
    return False


def found_in(u, kind, v):
    """-> the source that holds the number, or None"""
    if kind == 'sub':
        return u.src.get(('subs', v))
    if kind == 'addr':
        hit = u.src.get(('addrs', v)) or u.src.get(('subs', v)) or u.src.get(('vts', v))
        if hit is None:
            hit = next(('inside sub_%08X' % lo for lo, hi in u.spans if lo <= v < hi), None)
        return hit
    if kind == 'off':
        if PLANT == 'offset_as_const':
            return u.src.get(('offs', v)) or u.src.get(('consts', v)) or u.src.get(('namenums', v))
        return u.src.get(('offs', v)) or u.src.get(('ats', int(str(v), 16))) or u.src.get(('namenums', v))
    if kind == 'at':
        return u.src.get(('ats', v))
    if kind == 'const':
        return u.src.get(('consts', v)) or u.src.get(('offs', v)) or u.src.get(('namenums', v))
    if kind == 'float':
        return 'code float' if _float_found(u, v) else None
    return None


def check(u, text, nbf=None):
    """-> dict found / allowed / suspect / foreign of one reading's text against one unit's facts u and its named neighbours nbf {addr: UnitFacts}
    (scopes())"""
    nbf = nbf or {}
    toks = tokens(text)
    sc = scopes(text, toks, set(nbf), set(u.members))
    found, allowed, suspect, foreign, pend = [], [], [], [], []
    vals = []
    for (kind, v, t, mark), cur in zip(toks, sc):
        nf = nbf.get(cur)

        def look(k, x):
            return found_in(u, k, x) or (found_in(nf, k, x) if nf is not None else None)
        s = look(kind, v)
        if s is None and kind == 'sub':
            s = next((found_in(f, 'sub', v) for f in nbf.values() if found_in(f, 'sub', v)), None)
        if s is None and mark == 'frac':        # not the float: two integers ("states 4/5"), each looked up (and allowed) on its own
            a, b = re.match(r'(\d+)/(\d+)', t).groups()
            for x in (a, b):
                sx = look('const', int(x))
                if sx is not None:
                    found.append((x, sx))
                    vals.append(int(x))
                else:
                    pend.append(('const', int(x), x, ''))
            continue
        if s is not None:
            found.append((t, s))
            if kind in ('const', 'off'):
                vals.append(v)
            continue
        if kind == 'sub':
            foreign.append(t)
            continue
        pend.append((kind, v, t, mark))
    fv = set(vals)
    for kind, v, t, mark in pend:
        why = None
        if mark == 'end' and kind != 'at' and (v + 1) in u.bounds:
            why = 'A4 end of an exclusive bound: the code compares with %d' % (v + 1)
        elif kind == 'const':
            if v in (-1, 0, 1):
                why = 'A1'
            elif 0 < v < 64 and v & (v - 1) == 0:
                why = 'A2 power of two'
            elif any((a + b == v or a * b == v) for a in fv for b in fv if a > 1 and b > 1):
                why = 'A3 sum / product of found numbers'
            elif mark == 'slot' and (4 * v) in u.offs:
                why = 'A5 slot %d = +%d' % (v, 4 * v)
        if why:
            allowed.append((t, why))
        else:
            suspect.append(t)
    n = len(found) + len(suspect)
    ratio = len(found) / n if n else 1.0
    suspect = list(dict.fromkeys(suspect))      # a number repeated is one claim (741: `+56 ... +56` flagged on one number); the ratio keeps every token
    foreign = list(dict.fromkeys(foreign))
    why = []
    if foreign:
        why.append('names %d function(s) not in its code, callees or callers' % len(foreign))
    if len(suspect) >= FLAG_MIN_SUSPECT:
        why.append('%d suspect numbers' % len(suspect))
    elif ratio < LOW_RATIO:
        why.append('ratio %.2f < %.2f' % (ratio, LOW_RATIO))
    return {'found': found, 'allowed': allowed, 'suspect': suspect, 'foreign': foreign, 'ratio': round(ratio, 3), 'flagged': bool(why), 'why': why}


# ---------------------------------------------------------------------------------------------------------------- readings
def reading_of(c, uid, batch=None, rid=None):
    import qreadbest
    rs = qreadbest.rows(c, uid)
    if rid is not None:
        r = next((x for x in rs if x['id'] == rid), None)
        if r is None:
            raise CheckError('unit %d has no reading id %d' % (uid, rid))
        return r
    if batch:
        pick = [x for x in rs if (x.get('batch') or '') == batch] or [x for x in rs if (x.get('batch') or '').startswith(batch)]
        if not pick:
            raise CheckError('unit %d has no reading of batch %s' % (uid, batch))
        return pick[-1]
    if not rs:
        return None
    b = qreadbest.best_row(c, uid)
    if b.get('purpose_part') is not None:       # a role reading lent the purpose: check the part reading's own words
        b = dict(b, purpose=b['purpose_part'])
    return b


def check_unit(facts, c, uid, batch=None, rid=None, rows_only=False):
    r = reading_of(c, uid, batch, rid)
    if r is None:
        return None
    u = unit_facts(facts, uid, rows_only)
    text = '%s\n%s' % (r.get('purpose') or '', r.get('because') or '')
    nb = add_named(facts, u, [v for k, v, _t, _m in tokens(text) if k == 'sub'], rows_only)
    res = check(u, text, nb)
    res.update({'unit': uid, 'reading': r.get('id'), 'batch': r.get('batch'), 'model': r.get('model'), 'when': r.get('when_'),
                'members': len(u.members), 'neighbours': ['sub_%08X' % a for a in nb], 'no_rows': len(u.no_rows), 'no_listing': len(u.no_listing)})
    return res


def unit_lines(res, full=True):
    out = ['unit %d  reading %s (%s, %s)  found %d  allowed %d  suspect %d  ratio %.2f  %s%s' % (
        res['unit'], res['reading'], res['batch'], res['model'], len(res['found']), len(res['allowed']), len(res['suspect']), res['ratio'],
        'FLAGGED: ' + '; '.join(res['why']) if res['flagged'] else 'not flagged',
        '  (%d of %d members not in the branches store, %d without a listing)' % (res['no_rows'], res['members'], res['no_listing'])
        if res['no_rows'] or res['no_listing'] else '')]
    if res['foreign']:
        out.append('  FOREIGN functions: %s' % ' '.join(res['foreign']))
    out.append('  suspect (not in the code facts): %s' % (' '.join(res['suspect']) or '-'))
    if full:
        out.append('  allowed: %s' % (', '.join('%s [%s]' % x for x in res['allowed']) or '-'))
        out.append('  found: %s' % (', '.join('%s [%s]' % x for x in res['found']) or '-'))
    return out


# ---------------------------------------------------------------------------------------------------------------- CLI
def main(argv):
    a = list(argv)

    def take(flag):
        if flag in a:
            i = a.index(flag)
            if i + 1 >= len(a):
                raise CheckError('%s needs a value' % flag)
            v = a[i + 1]
            del a[i:i + 2]
            return v
        return None
    prefix, out, top, batch, rid = take('--all-pages'), take('--out'), take('--top'), take('--batch'), take('--id')
    rows_only, as_json = '--rows-only' in a, '--json' in a
    pos = [x for x in a if not x.startswith('--')]
    if not prefix and not pos:
        raise CheckError('q read check UNIT[,UNIT..] [--batch NAME | --id N] [--rows-only] [--json] | --all-pages PREFIX [--top N] [--out FILE]')
    import qread
    c = qread.open_ro()
    if c is None:
        raise CheckError('no read store')
    facts = Facts()
    try:
        if not prefix:
            uids = [int(x) for p in pos for x in p.split(',') if x]
            res = [check_unit(facts, c, u, batch, int(rid) if rid else None, rows_only) for u in uids]
            if as_json:
                print(json.dumps([r for r in res if r], indent=1))
                return 0
            for u, r in zip(uids, res):
                print('\n'.join(unit_lines(r)) if r else 'unit %d: no reading' % u)
            return 1 if any(r and r['flagged'] for r in res) else 0
        import qreadtopup
        uids = sorted(qreadtopup.system_units(c, prefix))
        t0 = time.time()
        res = [r for r in (check_unit(facts, c, u, rows_only=rows_only) for u in uids) if r]
    finally:
        c.close()
    fl = sorted((r for r in res if r['flagged']), key=lambda r: (-len(r['foreign']) - len(r['suspect']), r['ratio'], r['unit']))
    out = out or os.path.join(os.path.dirname(os.path.dirname(HERE)), 'out', 'readcheck', '%s%s.json' % (prefix, '_rows' if rows_only else ''))
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, 'w', encoding='utf-8') as f:
        json.dump({'built': time.strftime('%Y-%m-%d %H:%M:%S'), 'prefix': prefix, 'rows_only': rows_only,
                   'rule': {'FLAG_MIN_SUSPECT': FLAG_MIN_SUSPECT, 'LOW_RATIO': LOW_RATIO, 'NAME_MIN': NAME_MIN},
                   'flagged': [r['unit'] for r in fl], 'units': res}, f, indent=1)
    n = int(top or 30)
    print('read check %s: %d units with a reading, %d FLAGGED (%d name a foreign function), %.0f s%s' % (
        prefix, len(res), len(fl), sum(1 for r in fl if r['foreign']), time.time() - t0, ' (rows only: no listing)' if rows_only else ''))
    print('most suspect first (the first %d):' % min(n, len(fl)))
    for r in fl[:n]:
        print('  unit %d  reading %s (%s)  suspect %d  ratio %.2f  %s%s' % (r['unit'], r['reading'], r['batch'], len(r['suspect']), r['ratio'],
                                                                     ' '.join(r['suspect'][:14]) + (' ...' if len(r['suspect']) > 14 else ''),
                                                                     ('  FOREIGN ' + ' '.join(r['foreign'])) if r['foreign'] else ''))
    print('json: %s (every unit; flagged list under "flagged")' % out)
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except CheckError as e:
        print('q read check: %s' % e, file=sys.stderr)
        sys.exit(2)
