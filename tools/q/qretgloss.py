r"""qretgloss (S112 lane RETGLOSS): what a yes/no helper RETURNS and when, written once per callee wherever q shows a call to it to a reader.

Why: Opus checkers of the RENDER100 deep pass found five readings with a yes/no helper's return direction backwards (unit 507 sub_822BBFA8 /
sub_822BC480, 8619 sub_827AB1A8 returns 1 when a slot is NOT ready, 9538 sub_82823FC8 returns 1 on FAILURE, 9380 sub_82C45F10). The readers saw a
call and its `ret#X != 0` test in the caller and guessed what 1 means. So a function whose EVERY return is a constant (or a 0/1 test) gets one line,
under the first line of each decompiled function's block that names it:

    [sub_827AB1A8 returns: 1 at +B0 when (+2 earlier exits); one of {0, 1, ...} at +9C when ([in_r3+20] == 0); +1 more: q branches sub_827AB1A8]
    [sub_82823FC8 returns: 1 if ret#2C == 0 else 0 at +44 when ([in_r3+12] == -1); ... (ret#H = its own call at +H)]

The facts are the `q branches` store's [C tool] return rows (qbranches.py, out\harness\index\branches.s1.json: this checkout's, else the main
checkout's index folder), each value and `when` path as the store gives it (the when clipped at WHEN_MAX). A function qualifies only when it has a
return row, every return row's r3 matches one of RULES, and the code index shows no exit the rows cannot: no tail / conditional-branch edge to
another function, no more indirect jumps (bctr) than its switch rows. At most MAX_ROWS rows, then `+k more: q branches sub_X`.

RULES (the one table; each is exact, read off the row text):
  constant          r3=K
  constant select   r3=rN@BLK{K1 | K2 | ...}: every value the row shows is a constant (the row's own ` | ...` cut is kept as `...`)
  0/1 test          r3=(rotl32(cntlzw(X),27) & 1): cntlzw(X) is 0..32 and is 32 only when X == 0; rotl 27 & 1 takes its bit 5 -> 1 if X == 0 else 0

Applied at the reader-facing points only (the pattern of qcallgloss.py / qsubthis.py):
  qreadcodefirst.compose   every code-first sheet: a new section starts at each `-- sub_X (N B)` decomp block line and each facts-block header line
  qreadtopup.compose       the top-up sheets
  qdecomp.main             `q decomp` (printed text, not --json): the whole text is the function's one section
  q.py print_fn            `q fn`: under the callees line, one line per glossed callee shown
A section's own function is never glossed in it; the code-first sheet's index-of-every-function and objects blocks (qsheetmap.INDEX_HEAD / OBJ_HEAD,
up to the next decomp block or facts header line) are no function's code and get none. qdecomp.run, qbranches.row_line, qsheet.build and
qreaddeep.deep_block stay bare (other tools parse
them). annotate() is idempotent (a text that holds a gloss line is left as it is).

Selftest: py -I tools\q\qretgloss_selftest.py
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

MAX_ROWS = 3
WHEN_MAX = 70
HEAD = '[sub_%08X returns: '
MARK = re.compile(r'^\s*\[sub_[0-9A-F]{8} returns: ', re.M)
BLOCK = re.compile(r'^-- sub_([0-9A-F]{8}) \(')
HDR = re.compile(r'^([0-9A-F]{8}) \d+B \d+i')
NAME = re.compile(r'\bsub_([0-9A-F]{8})\b')
K = r'-?(?:0x[0-9A-Fa-f]+|\d+)'


def _select(m):
    vals = list(dict.fromkeys(v.strip() for v in m.group(1).split(' | ')))
    if len(vals) == 1 and not m.group(2):
        return vals[0]
    return 'one of {%s%s}' % (', '.join(vals), ', ...' if m.group(2) else '')


# (rule, the r3 text it matches, what the gloss says)
RULES = (
    ('constant', re.compile(r'^(%s)$' % K), lambda m: m.group(1)),
    ('constant select', re.compile(r'^[rf]\d+@[0-9A-F]+\{(%s(?: \| %s)*)( \| \.\.\.)?\}$' % (K, K)), _select),
    ('0/1 test', re.compile(r'^\(rotl32\(cntlzw\((.+)\),27\) & 1\)$'), lambda m: '1 if %s == 0 else 0' % m.group(1)),
)


def split_top(s):
    """a return row's text split at its top-level commas"""
    out, depth, cur = [], 0, ''
    for ch in s:
        if ch in '([{':
            depth += 1
        elif ch in ')]}':
            depth -= 1
        if ch == ',' and depth == 0:
            out.append(cur.strip())
            cur = ''
        else:
            cur += ch
    if cur.strip():
        out.append(cur.strip())
    return out


def value_text(row_text):
    """-> what the r3 of one return row is, in gloss words; None when no rule matches (or the row has no r3)"""
    r3 = next((p[3:] for p in split_top(row_text) if p.startswith('r3=')), None)
    if r3 is None:
        return None
    for _name, rx, say in RULES:
        m = rx.match(r3)
        if m:
            return say(m)
    return None


def clip(s, n=WHEN_MAX):
    return s if len(s) <= n else s[:n - 3] + '...'


def gloss_of(func, src=None):
    """-> the gloss line of function func (no indent), None when it does not qualify"""
    src = src if src is not None else _src()
    if not src:
        return None
    rows = src.rows(func)
    if not rows:
        return None
    rets = [r for r in rows if r.get('kind') == 'return']
    if not rets or not src.exits_ok(func, sum(1 for r in rows if r.get('kind') == 'switch')):
        return None
    parts = []
    for r in rets:
        v = value_text(r.get('text') or '')
        if v is None:
            return None
        parts.append('%s at %s%s' % (v, r.get('at') or '?', ' when %s' % clip(r['when']) if r.get('when') else ''))
    shown = parts[:MAX_ROWS]
    if len(parts) > MAX_ROWS:
        shown.append('+%d more: q branches sub_%08X' % (len(parts) - MAX_ROWS, func))
    tail = ' (ret#H = its own call at +H)' if 'ret#' in ' '.join(shown) else ''
    return HEAD % func + '; '.join(shown) + tail + ']'


class StoreSrc:
    """the real facts: the branches store's rows and the code index's exits; read-only, loaded once"""

    def __init__(self):
        import qbranches
        d = None
        for p in (qbranches.store_path(), os.path.join(qbranches.idx_dir(), qbranches.STORE_NAME)):
            try:
                with open(p, encoding='utf-8') as f:
                    d = json.load(f)
            except (OSError, ValueError):
                continue
            if d.get('version') == qbranches.VERSION:
                break
            d = None
        if d is None:
            raise OSError('no branches store')
        self.funcs = d.get('funcs', {})
        import q
        self.con = q.connect(q.DB)

    def rows(self, func):
        fd = self.funcs.get('sub_%08X' % func)
        return fd.get('rows') if fd else None

    def exits_ok(self, func, n_switch):
        """no tail / conditional branch to another function, no indirect jump beyond the switch rows"""
        if self.con.execute("select count(*) from edges where src=? and kind!='call'", (func,)).fetchone()[0]:
            return False
        r = self.con.execute('select n_bctr from funcs where addr=?', (func,)).fetchone()
        return r is not None and (r[0] or 0) <= n_switch


SRC = None       # the source gloss_of uses when none is given; the selftest plants its own


def _src():
    global SRC
    if SRC is None:
        try:
            SRC = StoreSrc()
        except Exception:  # noqa: BLE001 - no branches store / code index on this machine: nothing is known, so nothing is written
            SRC = False
    return SRC


def annotate(text, own=None, src=None):
    """a reader-facing text with the gloss lines: a section starts at each `-- sub_X (N B)` decomp block line and each facts header line (its own
    function = that one; before the first, `own`); under the first line of a section that names a callee which qualifies, its gloss, indented two
    more than that line. Idempotent."""
    if MARK.search(text):
        return text
    if not NAME.search(text):
        return text
    src = src if src is not None else _src()
    if not src:
        return text
    import qsheetmap
    quiet_heads = (qsheetmap.INDEX_HEAD, qsheetmap.OBJ_HEAD + ' (')
    out, cur, seen, quiet = [], own, set(), False
    for ln in text.split('\n'):
        out.append(ln)
        m = BLOCK.match(ln) or HDR.match(ln)
        if m:
            cur, seen, quiet = int(m.group(1), 16), set(), False
        elif ln.startswith(quiet_heads):
            quiet = True
        if quiet:
            continue
        ind = ' ' * (len(ln) - len(ln.lstrip(' '))) + '  '
        for h in dict.fromkeys(NAME.findall(ln)):
            a = int(h, 16)
            if a == cur or a in seen:
                continue
            seen.add(a)
            g = gloss_of(a, src)
            if g:
                out.append(ind + g)
    return '\n'.join(out)


def callee_lines(names, src=None):
    """`q fn`: the gloss lines of the callees shown (their names as q fn prints them; a name that is no sub_X is skipped)"""
    out = []
    for n in names:
        m = re.match(r'^sub_([0-9A-F]{8})$', n)
        g = gloss_of(int(m.group(1), 16), src) if m else None
        if g:
            out.append(g)
    return out
