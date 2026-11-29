#!/usr/bin/env python3
r"""S111 POSTLINT: where each field of a builder struct gets its value inside one function of ours: from live data, or from a literal.

A text analysis (no compiler): the function body is cut into statements, each `target = rhs` is recorded, and the rhs is traced through the function's own locals (and, for the
post lint, through `c.NAME` members assigned in a second function) to its leaves:
  literal   no identifier is left but constants (k...), type words, true / false: the field is a fixed number
  live      some identifier is left that is a parameter / a read of a record / a call result: the field follows the data
  S-backed  (the post lint's word) the trace reaches `Float(r, kName + ...)` / `Word(r, ...)` / `r.member`: a read of the latched settings block; the S offsets it names are
            collected (an `4 * i` term in the offset = a loop over the 4 words of one vec4: the offset stands for base..base+12)
A ternary `a ? b : c` is traced through b and c only (a condition is not a source). Used by tools\lint\post_regs_lint.py and `q ourfields` (tools\q\qourfields.py).
0 game runs."""
import re

KEYWORDS = {'float', 'double', 'int', 'uint32_t', 'uint64_t', 'uint8_t', 'bool', 'unsigned', 'const', 'auto', 'static_cast', 'true', 'false', 'nullptr', 'sizeof', 'constexpr',
            'size_t', 'return', 'size', 'static', 'inline'}
IDENT = re.compile(r'(?<![\w.])[A-Za-z_]\w*(?:::[A-Za-z_]\w*)*')
SREAD = re.compile(r'\b(?:post_settings::)?(?:Float|Word)\s*\(\s*r\s*,')
ENUM_K = re.compile(r'\b(k\w+)\s*=\s*(\d+)\b')


def clean(text):
    """Comments and string / char literal contents replaced by spaces (newlines kept)."""
    def blank(m):
        return re.sub(r'[^\n]', ' ', m.group(0))
    t = re.sub(r'//[^\n]*|/\*.*?\*/', blank, text, flags=re.S)
    return re.sub(r'"(?:\\.|[^"\\\n])*"', lambda m: '"' + ' ' * (len(m.group(0)) - 2) + '"', t)


def match_close(s, i, op, cl):
    """Index of the bracket closing the one at s[i]; len(s) when unbalanced."""
    d = 0
    for j in range(i, len(s)):
        if s[j] == op:
            d += 1
        elif s[j] == cl:
            d -= 1
            if d == 0:
                return j
    return len(s)


def body_of(text, pat):
    """The text between the braces of the function whose definition matches regex `pat` (matching up to its '('); None when absent."""
    for m in re.finditer(pat, text):
        i = text.find('(', m.start())
        j = match_close(text, i, '(', ')')
        k = j + 1
        while k < len(text) and text[k] in ' \t\r\n':
            k += 1
        if k < len(text) and text[k] == '{':
            return text[k + 1:match_close(text, k, '{', '}')]
    return None


def split_top(s, seps):
    """s cut at the characters in `seps` that sit outside () and []."""
    out, cur, d = [], [], 0
    for ch in s:
        if ch in '([{':
            d += 1
        elif ch in ')]}':
            d -= 1
        if d == 0 and ch in seps:
            out.append(''.join(cur))
            cur = []
        else:
            cur.append(ch)
    out.append(''.join(cur))
    return out


def statements(body):
    """The body's statements, one per ; or brace (an `= {...}` initialiser stays whole), then split at top-level commas."""
    raw, cur, d, i = [], [], 0, 0
    while i < len(body):
        ch = body[i]
        if ch in '([':
            d += 1
        elif ch in ')]':
            d -= 1
        if d == 0 and ch == '{':
            if ''.join(cur).rstrip().endswith('=') and not ''.join(cur).rstrip().endswith('=='):
                j = match_close(body, i, '{', '}')
                cur.append(body[i:j + 1])
                i = j + 1
                continue
            raw.append(''.join(cur))
            cur = []
        elif d == 0 and ch in ';}':
            raw.append(''.join(cur))
            cur = []
        else:
            cur.append(ch)
        i += 1
    raw.append(''.join(cur))
    out = []
    for s in raw:
        s = strip_prefix(s)
        for piece in split_top(s, ','):
            if piece.strip():
                out.append(piece.strip())
    return out


def strip_prefix(s):
    """`if (..)`, `for (..)`, `while (..)`, `else`, `do` heads removed from the front of a statement (the first piece only: a comma list is split by the caller)."""
    while True:
        s = s.strip()
        m = re.match(r'(if|for|while|switch)\s*\(', s)
        if m:
            s = s[match_close(s, m.end() - 1, '(', ')') + 1:]
            continue
        m = re.match(r'(else|do)\b', s)
        if m:
            s = s[m.end():]
            continue
        return s


def assign(stmt):
    """(target, rhs, idx) of `target = rhs` (also +=, a declaration `T name = rhs`), else None. The target is `name` or `var.member`, indices dropped; idx = the text of the first
    index (`3`, `i`) or None."""
    s = stmt
    d = 0
    for i, ch in enumerate(s):
        if ch in '([{':
            d += 1
        elif ch in ')]}':
            d -= 1
        elif ch == '=' and d == 0:
            if i + 1 < len(s) and s[i + 1] == '=':
                return None
            if i and s[i - 1] in '=!<>':
                continue
            lhs = s[:i].rstrip()
            if lhs and lhs[-1] in '+-*/%|&^':
                lhs = lhs[:-1].rstrip()
            idx = None
            while lhs.endswith(']'):
                j = len(lhs) - 1
                dd = 0
                while j >= 0:
                    dd += (lhs[j] == ']') - (lhs[j] == '[')
                    if dd == 0:
                        break
                    j -= 1
                idx = lhs[j + 1:-1].strip()
                lhs = lhs[:j].rstrip()
            m = re.search(r'[A-Za-z_]\w*(?:\.[A-Za-z_]\w*)*$', lhs)
            if not m:
                return None
            return m.group(0), s[i + 1:].strip(), idx
    return None


def indexed(body):
    """[(target, idx, rhs)] of the body, in order (every statement that assigns)."""
    return [a for a in (assign(st) for st in statements(body)) if a]


def assignments(body):
    """{target: [rhs, ...]} of the body (every statement that assigns)."""
    out = {}
    for tgt, rhs, _idx in indexed(body):
        out.setdefault(tgt, []).append(rhs)
    return out


class Trace:
    """Traces an expression to its leaves through the locals of `scopes` ({scope name: {target: [rhs]}}): see the module text."""

    def __init__(self, scopes, consts):
        self.scopes, self.consts = scopes, consts

    def offset(self, expr):
        """(set of S offsets, loops?, ok) of the second argument of Float(r, ...): kName / number terms and `4 * i`."""
        e = re.sub(r'\bpost_settings::', '', expr)
        base, loop = 0, False
        for t in e.split('+'):
            t = t.strip()
            if re.fullmatch(r'\d+', t):
                base += int(t)
            elif t in self.consts:
                base += self.consts[t]
            elif re.fullmatch(r'4\s*\*\s*\w+|\w+\s*\*\s*4', t):
                loop = True
            else:
                return set(), False, False
        return ({base, base + 4, base + 8, base + 12} if loop else {base}), loop, True

    def eval(self, expr, scope, seen=None):
        """{'live': bool, 's': bool, 'offs': set, 'bad': [offset texts the trace could not read]} of one expression."""
        seen = set() if seen is None else seen
        res = {'live': False, 's': False, 'offs': set(), 'bad': []}
        depth = [0]
        q = [i for i, ch in enumerate(expr) if ch == '?']
        e = expr
        if q:
            e = expr[q[0] + 1:]   # a condition is not a source
        # reads of S
        while True:
            m = SREAD.search(e)
            if not m:
                break
            i = e.find('(', m.start())
            j = match_close(e, i, '(', ')')
            arg = e[m.end():j]
            offs, _loop, ok = self.offset(arg)
            if ok:
                res['offs'] |= offs
            else:
                res['bad'].append(arg.strip())
            res['s'] = res['live'] = True
            e = e[:m.start()] + ' ' + e[j + 1:]
        if re.search(r'(?<![\w.])r\.\w+', e):
            res['s'] = res['live'] = True
        for m in re.finditer(r'(?<![\w.])c\.(\w+)', e):
            key = 'c.' + m.group(1)
            if (key, scope) in seen:
                continue
            seen.add((key, scope))
            for rhs in self.scopes.get('comb', {}).get(key, []):
                sub = self.eval(rhs, 'comb', seen)
                self.merge(res, sub)
        for m in IDENT.finditer(e):
            name = m.group(0)
            if name.split('::')[0] in ('std', 'post_settings') or name in KEYWORDS or re.match(r'k[A-Z]', name.split('::')[-1]):
                continue
            tail = e[m.end():].lstrip()
            if name == 'r' and not tail.startswith('.'):
                res['live'] = True   # the row handed to a function whole (FlagsOf(r, true)): data, not a source of one offset
                continue
            if tail.startswith('(') or name in ('r', 'c', 'p'):
                continue
            loc = self.scopes.get(scope, {})
            if name in loc and (name, scope) not in seen:
                seen.add((name, scope))
                for rhs in loc[name]:
                    self.merge(res, self.eval(rhs, scope, seen))
            elif name not in loc:
                res['live'] = True   # a parameter / a global / a member: data we do not follow
        return res

    @staticmethod
    def merge(a, b):
        a['live'] |= b['live']
        a['s'] |= b['s']
        a['offs'] |= b['offs']
        a['bad'] += b['bad']


def fields(text, def_pat, var, comb_text=None, comb_pat=None, consts=None):
    """{field: [{'rhs', 'live', 's', 'offs', 'bad'}]} for every `var.field` assigned in the function at `def_pat`; None when the function is absent.
    comb_text / comb_pat: a second function whose `c.NAME` assignments are followed by the rhs's `c.NAME` reads (the post lint: post_settings::CombineFrom)."""
    body = body_of(clean(text), def_pat)
    if body is None:
        return None
    asg = assignments(body)
    comb = {}
    if comb_text is not None:
        cb = body_of(clean(comb_text), comb_pat)
        comb = assignments(cb) if cb is not None else {}
    tr = Trace({'fn': {k: v for k, v in asg.items() if '.' not in k}, 'comb': {k: v for k, v in comb.items() if k.startswith('c.')}}, consts or {})
    out = {}
    pre = var + '.'
    for tgt, rhs, idx in indexed(body):
        if tgt.startswith(pre):
            out.setdefault(tgt[len(pre):], []).append(dict(tr.eval(rhs, 'fn'), rhs=rhs.strip(), idx=idx))
    return out


def struct_fields(text, struct):
    """The member names of `struct NAME { ... }` in a header text (comments blanked; `T a = x, b, c[3] = {}` lists), [] when absent."""
    t = clean(text)
    m = re.search(r'\bstruct\s+' + re.escape(struct) + r'\b[^;{]*\{', t)
    if not m:
        return []
    body = t[m.end():match_close(t, m.end() - 1, '{', '}')]
    names = []
    for st in split_top(body, ';'):
        st = st.strip()
        if not st or '(' in st.split('=')[0] or st.startswith(('using', 'enum', 'typedef', 'struct', 'static')):
            continue
        for piece in split_top(st, ','):
            lhs = piece.split('=')[0].strip()
            mm = re.search(r'([A-Za-z_]\w*)(?:\s*\[[^\]]*\])*\s*$', lhs)
            if mm and not (piece is st and not re.search(r'\s', lhs)):
                names.append(mm.group(1))
    return names
