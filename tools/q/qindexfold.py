r"""qindexfold (S112 lane INDEXFOLD): an indexed address in the shifted form the PowerPC code computes gets its folded form written once next to it,
wherever q shows it to a reader.

Why: q decomp prints the address the way the code builds it, `[((in_r4+2144 << 2) + in_r3)]`, which is byte in_r3 + 8576 + 4*in_r4. Readers of the
RENDER100 deep pass took 2144 / 2191 / 216 / 267 for byte offsets (an Opus checker caught it in unit 2427: the real offsets are +8576 / +8764 /
+3456 / +4272). So each such expression gets ` {= BASE+D + S*INDEX}` appended:

    [((in_r4+2144 << 2) + in_r3)] {= in_r3+8576 + 4*in_r4}
    [((in_r4+250 << 4) + in_r3)+8] {= in_r3+4008 + 16*in_r4}
    [(((in_r4 + (in_r4 << 2)) << 3) + in_r3)+48] {= in_r3+48 + 40*in_r4}
    r3=(((in_r4 + (in_r4 << 2)) << 3) + in_r3)+48 {= in_r3+48 + 40*in_r4}      (a call argument: after the expression)

What folds (exact, nothing else): a parenthesised group built only of names (in_r3, r9, sp), integers, `+`, `-`, `<< K` (K an integer) and
parentheses, with an optional trailing `+D` / `-D`, read with C precedence (`+` binds tighter than `<<`). Such a group is a linear sum with integer
coefficients, so the fold is exact. It is written only when the group holds a `<<` and has a base (a name with coefficient 1) and an index (a name
with any other coefficient). Left bare: anything with `>>`, `*`, `&`, a call (`mulhw(...)`, `extsh(...)`), a load inside (`[[in_r4]+3]`), a
register-amount shift (`<< in_r5`), a token like `r9@+88` / `L80@+17C`, a group with one name only (`((r10 + (r10 << 1)) << 1)` is a value, not an
address with a base), and a group next to `-` `*` `/` `%` `~` `!` (its value is then not a subexpression of what is printed).

Once: the first occurrence of each distinct expression on a line gets the fold. Idempotent: a folded expression (followed by ` {= `) is left as it is.

Applied at the reader-facing points only (the pattern of qcallgloss.py / qsubthis.py / qretgloss.py), each the last step of that point:
  qreadcodefirst.compose   every code-first sheet
  qreadtopup.compose       the top-up sheets
  qdecomp.main             `q decomp` (printed text, not --json)
  q.py print_fn            `q fn`: its printed decomp lines
qdecomp.run, qsheet.build, qreaddeep.deep_block and qbranches stay bare (other tools parse them).

Selftest: py -I tools\q\qindexfold_selftest.py
"""
import re

TOK = re.compile(r'\s*(?:(0x[0-9A-Fa-f]+|\d+)|([A-Za-z_]\w*)|(<<|[()+\-]))')
TRAIL = re.compile(r'[+-](?:0x[0-9A-Fa-f]+|\d+)(?![\w@.#])')
MARK = ' {= '
NO_BEFORE = set('-*/%~!')
NO_AFTER = set('*/%')


def _tokens(s):
    out, i = [], 0
    while i < len(s):
        if s[i].isspace():
            i += 1
            continue
        m = TOK.match(s, i)
        if not m or m.end() == i:
            return None
        if m.group(1):
            out.append(('n', int(m.group(1), 16 if m.group(1).startswith('0x') else 10)))
        elif m.group(2):
            if m.end() < len(s) and s[m.end()] in '@#.(':      # r9@+88, ret#4F8.f1, mulhw(: not a plain name
                return None
            out.append(('v', m.group(2)))
        else:
            out.append(('o', m.group(3)))
        i = m.end()
    return out


class _P:
    """shift := add ('<<' INT)* ; add := ['-'] atom (('+'|'-') atom)* ; atom := INT | NAME | '(' shift ')'.  A value is {name: coef, '': const}."""

    def __init__(self, toks):
        self.t, self.i, self.shift = toks, 0, False

    def peek(self):
        return self.t[self.i] if self.i < len(self.t) else (None, None)

    def take(self):
        x = self.peek()
        self.i += 1
        return x

    def shift_expr(self):
        v = self.add()
        while self.peek() == ('o', '<<'):
            self.take()
            k, n = self.take()
            if k != 'n' or not 0 <= n < 32:
                raise ValueError('shift amount')
            v = {a: c << n for a, c in v.items()}
            self.shift = True
        return v

    def add(self):
        neg = False
        if self.peek() == ('o', '-'):
            self.take()
            neg = True
        v = _scale(self.atom(), -1 if neg else 1)
        while self.peek() in (('o', '+'), ('o', '-')):
            _, op = self.take()
            v = _plus(v, _scale(self.atom(), 1 if op == '+' else -1))
        return v

    def atom(self):
        k, x = self.take()
        if k == 'n':
            return {'': x}
        if k == 'v':
            return {x: 1}
        if (k, x) == ('o', '('):
            v = self.shift_expr()
            if self.take() != ('o', ')'):
                raise ValueError('unbalanced')
            return v
        raise ValueError('unexpected %r' % (x,))


def _scale(v, s):
    return {a: c * s for a, c in v.items()}


def _plus(a, b):
    out = dict(a)
    for k, c in b.items():
        out[k] = out.get(k, 0) + c
    return out


def linear(text):
    """-> ({name: coef, '': const}, had_shift) of an expression text, or None when it is not exactly a linear sum of the allowed shape"""
    toks = _tokens(text)
    if not toks:
        return None
    p = _P(toks)
    try:
        v = p.shift_expr()
    except (ValueError, TypeError):
        return None
    if p.i != len(toks):
        return None
    return v, p.shift


def folded(text):
    """the fold of one expression text (`in_r3+8576 + 4*in_r4`), or None when it does not qualify"""
    r = linear(text)
    if not r:
        return None
    v, had_shift = r
    names = [(a, c) for a, c in v.items() if a and c]
    bases = [a for a, c in names if c == 1]
    index = [(a, c) for a, c in names if c != 1]
    if not had_shift or not bases or not index:
        return None
    d = v.get('', 0)
    head = ' + '.join(bases) + ('' if d == 0 else '%+d' % d)
    return head + ''.join((' - %d*%s' % (-c, a)) if c < 0 else (' + %d*%s' % (c, a)) for a, c in index)


def _close(s, i):
    depth = 0
    for j in range(i, len(s)):
        if s[j] == '(':
            depth += 1
        elif s[j] == ')':
            depth -= 1
            if depth == 0:
                return j + 1
    return None


def fold_line(ln):
    if '<<' not in ln:
        return ln
    out, i, last, done = [], 0, 0, set()
    while i < len(ln):
        if ln[i] != '(':
            i += 1
            continue
        prev = ln[:i].rstrip()
        if (i and (ln[i - 1].isalnum() or ln[i - 1] in '_.@#')) or (prev and prev[-1] in NO_BEFORE):
            i += 1
            continue
        e = _close(ln, i)
        if e is None:
            break
        m = TRAIL.match(ln, e)
        end = m.end() if m else e
        rest = ln[end:].lstrip()
        f = None if rest[:1] in NO_AFTER else folded(ln[i:end])
        if f is None:
            i += 1
            continue
        at = end + 1 if (end < len(ln) and ln[end] == ']' and i and ln[i - 1] == '[') else end
        key = ln[i:end]
        if key not in done:
            done.add(key)
            if not ln.startswith(MARK, at):
                out.append(ln[last:at] + MARK + f + '}')
                last = at
        i = end
    out.append(ln[last:])
    return ''.join(out)


def fold(text):
    """a reader-facing text with every qualifying indexed address folded once per line. Idempotent."""
    if '<<' not in text:
        return text
    return '\n'.join(fold_line(ln) for ln in text.split('\n'))
