#!/usr/bin/env python3
r"""unifdef_lite: fold the preprocessor conditionals of C / C++ sources over a set of KNOWN symbols (S115 STREAMDEL, docs\research\s115\STREAMDEL.md).

  py -I tools\compile\unifdef_lite.py -D NAME=VAL -D "FN()=VAL" -U NAME [--subst "TEXT=REPL"] [--drop-include NAME.h] [--write] PATH ...

PATH is a file or a folder (recursed: .h .hpp .hh .c .cc .cpp .cxx .inc .inl). Without --write it only reports what would change.

Rules (the classic unifdef ones):
  * a chain `#if / #ifdef / #ifndef ... #elif ... #else ... #endif` whose conditions name NO known symbol is left byte for byte (its bodies are still folded);
  * a branch whose condition is known FALSE goes, with everything in it (nested chains included);
  * the first branch known TRUE ends the chain: when no branch before it was kept, its body stays with no directive around it; else it becomes the `#else`;
  * a condition that names a known symbol but stays unknown is rewritten with the known parts folded out (`!FN() && !defined(X)` with FN()=0 -> `!defined(X)`);
    the first kept branch is an `#if`, a later one an `#elif`. A directive's trailing comment stays with it.
  * `defined(NAME)` / `defined NAME` is known for every -D (true) and -U (false) name; `FN()` is known only for a -D "FN()=VAL".
  * an operator other than `!`, `&&`, `||` and parentheses (==, <, +, ?: ...) next to a known symbol is evaluated only when every operand is known; else the file
    is refused (exit 2): the tool never guesses.
  * --subst "FN()=(0)": a CODE use of the text (not in a comment, string or raw string, not on a directive line) is replaced by REPL, the text the preprocessor would
    have made of it, so the preprocessed text does not change.
  * --drop-include NAME.h: an `#include "<any path>/NAME.h"` line (a header that only defines the folded macros) is dropped.
A small lexer keeps comments, strings, character literals and raw strings out of all of it (a `#if` inside a raw string is text).
Selftest: tools\compile\unifdef_lite_selftest.py.
"""
import argparse
import os
import re
import sys

EXTS = ('.h', '.hpp', '.hh', '.c', '.cc', '.cpp', '.cxx', '.inc', '.inl')


class Refused(Exception):
    pass


# ---------------------------------------------------------------- lexer: which characters are code

def code_mask(text):
    """A list of booleans, one per character: True = the character is code (not a comment, string, char literal or raw string body)."""
    n = len(text)
    mask = [True] * n
    i = 0
    while i < n:
        c = text[i]
        if c == '/' and i + 1 < n and text[i + 1] == '/':
            j = i
            while j < n and text[j] != '\n':
                if text[j] == '\\' and j + 1 < n and text[j + 1] == '\n':
                    j += 2
                    continue
                if text[j] == '\\' and text[j + 1:j + 3] == '\r\n':
                    j += 3
                    continue
                j += 1
            for k in range(i, j):
                mask[k] = False
            i = j
            continue
        if c == '/' and i + 1 < n and text[i + 1] == '*':
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            for k in range(i, j):
                if text[k] != '\n':
                    mask[k] = False
            i = j
            continue
        if c == '"':
            # raw string?  R"delim( ... )delim"   (prefixes u8R, uR, UR, LR, R)
            k = i - 1
            if k >= 0 and text[k] == 'R' and (k == 0 or not _ident(text[k - 1]) or text[max(0, k - 2):k] == 'u8' or text[k - 1] in 'uUL'):
                m = re.match(r'"([^()\\\s]{0,16})\(', text[i:])
                if m:
                    end = text.find(')' + m.group(1) + '"', i + m.end())
                    end = n if end < 0 else end + len(m.group(1)) + 2
                    for q in range(i, end):
                        if text[q] != '\n':
                            mask[q] = False
                    i = end
                    continue
            j = i + 1
            while j < n and text[j] != '"' and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            j = min(n, j + 1)
            for k in range(i, j):
                mask[k] = False
            i = j
            continue
        if c == "'":
            # a digit separator (1'000, 0xFF'FF) when the token holding it starts with a digit
            k = i - 1
            while k >= 0 and (_ident(text[k]) or text[k] in ".'"):
                k -= 1
            tok = text[k + 1:i]
            if tok and tok[0].isdigit():
                i += 1
                continue
            j = i + 1
            while j < n and text[j] != "'" and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            j = min(n, j + 1)
            for k in range(i, j):
                mask[k] = False
            i = j
            continue
        i += 1
    return mask


def _ident(ch):
    return ch.isalnum() or ch == '_'


# ---------------------------------------------------------------- logical lines

class Line:
    __slots__ = ('text', 'start', 'directive', 'kw', 'rest')

    def __init__(self, text, start, directive=False, kw='', rest=''):
        self.text, self.start, self.directive, self.kw, self.rest = text, start, directive, kw, rest


DIR_RE = re.compile(r'^([ \t]*#[ \t]*)([A-Za-z_]+)(.*)$', re.S)


def logical_lines(text, mask):
    """Split into physical lines (keeping their endings); a directive line that ends in a backslash takes the next lines with it (one Line)."""
    phys = text.splitlines(keepends=True)
    out, pos, i = [], 0, 0
    while i < len(phys):
        ln = phys[i]
        stripped = ln.lstrip(' \t')
        hashpos = pos + (len(ln) - len(stripped))
        if stripped.startswith('#') and mask[hashpos]:
            whole, j, p2 = ln, i, pos + len(ln)
            while whole.rstrip('\r\n').endswith('\\') and j + 1 < len(phys):
                j += 1
                whole += phys[j]
                p2 += len(phys[j])
            m = DIR_RE.match(whole.rstrip('\r\n'))
            kw = m.group(2) if m else ''
            out.append(Line(whole, pos, True, kw, m.group(3) if m else ''))
            pos, i = p2, j + 1
            continue
        out.append(Line(ln, pos))
        pos += len(ln)
        i += 1
    return out


# ---------------------------------------------------------------- conditional tree

class Chain:
    def __init__(self):
        self.branches = []   # [ [Line, [items]] ]
        self.endif = None


def build_tree(lines, path):
    root, stack = [], []
    cur = root
    for ln in lines:
        kw = ln.kw if ln.directive else ''
        if kw in ('if', 'ifdef', 'ifndef'):
            ch = Chain()
            ch.branches.append([ln, []])
            cur.append(ch)
            stack.append((ch, cur))
            cur = ch.branches[-1][1]
        elif kw in ('elif', 'else', 'elifdef', 'elifndef'):
            if not stack:
                raise Refused('%s: #%s without #if' % (path, kw))
            ch = stack[-1][0]
            ch.branches.append([ln, []])
            cur = ch.branches[-1][1]
        elif kw == 'endif':
            if not stack:
                raise Refused('%s: #endif without #if' % path)
            ch, parent = stack.pop()
            ch.endif = ln
            cur = parent
        else:
            cur.append(ln)
    if stack:
        raise Refused('%s: unterminated #if' % path)
    return root


# ---------------------------------------------------------------- expressions

TOK_RE = re.compile(r'\s*(?:(?P<num>(?:0[xX][0-9A-Fa-f]+|\d+)[uUlL]*)|(?P<id>[A-Za-z_]\w*)|(?P<str>"[^"]*")|(?P<op>\|\||&&|==|!=|<=|>=|<<|>>|[!()<>+\-*/%&|^~?:,.]))')


def strip_comments(s):
    s = re.sub(r'/\*.*?\*/', ' ', s, flags=re.S)
    i = s.find('//')
    return s if i < 0 else s[:i]


def tokens(s):
    out, pos = [], 0
    s2 = s.rstrip()
    while pos < len(s2):
        m = TOK_RE.match(s2, pos)
        if not m or m.end() == pos:
            raise Refused('cannot read the condition %r at %r' % (s, s2[pos:pos + 20]))
        kind = 'num' if m.group('num') else 'id' if m.group('id') else 'str' if m.group('str') else 'op'   # (a string / <path> only inside __has_include(...))
        val = m.group(kind)
        out.append((kind, val, m.start(kind), m.end(kind)))
        pos = m.end()
    return out


class Expr:
    """A recursive-descent reader over `!`, `&&`, `||`, parentheses; anything else is an opaque run. eval() -> (value or None, text, touched)."""

    def __init__(self, src, known_obj, known_fn, undef):
        self.src, self.toks, self.i = src, tokens(src), 0
        self.known_obj, self.known_fn, self.undef = known_obj, known_fn, undef

    def peek(self, k=0):
        j = self.i + k
        return self.toks[j] if j < len(self.toks) else (None, None, len(self.src), len(self.src))

    def take(self):
        t = self.peek()
        self.i += 1
        return t

    def parse(self):
        node = self.p_or()
        if self.i != len(self.toks):
            node = self._opaque_tail(node)
            if self.i != len(self.toks):
                raise Refused('unread text in the condition %r' % self.src)
        return node

    def _opaque_tail(self, node):
        raise Refused('the condition %r has text after its expression' % self.src)

    def p_or(self):
        start = self.peek()[2]
        parts = [self.p_and()]
        while self.peek()[1] == '||':
            self.take()
            parts.append(self.p_and())
        return parts[0] if len(parts) == 1 else ('or', parts, start, self.toks[self.i - 1][3])

    def p_and(self):
        start = self.peek()[2]
        parts = [self.p_rel()]
        while self.peek()[1] == '&&':
            self.take()
            parts.append(self.p_rel())
        return parts[0] if len(parts) == 1 else ('and', parts, start, self.toks[self.i - 1][3])

    def p_rel(self):
        start = self.peek()[2]
        parts = [self.p_unary()]
        ops = []
        while self.peek()[0] == 'op' and self.peek()[1] not in ('||', '&&', ')', ',') and self.peek()[1] is not None:
            ops.append(self.take()[1])
            parts.append(self.p_unary())
        if not ops:
            return parts[0]
        return ('opaque', parts, start, self.toks[self.i - 1][3], ops)

    def p_unary(self):
        k, v, s, e = self.peek()
        if v == '!':
            self.take()
            child = self.p_unary()
            return ('not', child, s, child[3])
        if v in ('-', '+', '~'):
            self.take()
            child = self.p_unary()
            return ('neg', child, s, child[3], v)
        if v == '(':
            self.take()
            inner = self.p_or()
            if self.peek()[1] != ')':
                raise Refused('unbalanced parentheses in %r' % self.src)
            end = self.take()[3]
            return ('paren', inner, s, end)
        if k == 'num':
            self.take()
            return ('num', int(re.sub(r'[uUlL]+$', '', v), 0), s, e)
        if k == 'id' and v == 'defined':
            self.take()
            if self.peek()[1] == '(':
                self.take()
                name = self.take()
                if name[0] != 'id' or self.peek()[1] != ')':
                    raise Refused('bad defined() in %r' % self.src)
                end = self.take()[3]
            else:
                name = self.take()
                if name[0] != 'id':
                    raise Refused('bad defined in %r' % self.src)
                end = name[3]
            return ('defined', name[1], s, end)
        if k == 'id':
            self.take()
            if self.peek()[1] == '(':
                depth, j = 0, self.i
                while j < len(self.toks):
                    if self.toks[j][1] == '(':
                        depth += 1
                    elif self.toks[j][1] == ')':
                        depth -= 1
                        if depth == 0:
                            break
                    j += 1
                if j >= len(self.toks):
                    raise Refused('unbalanced call in %r' % self.src)
                args = self.src[self.toks[self.i][3]:self.toks[j][2]].strip()
                self.i = j + 1
                return ('call', v, s, self.toks[j][3], args)
            return ('id', v, s, e)
        raise Refused('cannot read the condition %r' % self.src)

    # -- evaluation: (value or None, text, touched)
    def ev(self, n):
        kind = n[0]
        text = self.src[n[2]:n[3]]
        if kind == 'num':
            return n[1], text, False
        if kind == 'id':
            if n[1] in self.known_obj:
                return self.known_obj[n[1]], text, True
            if n[1] in self.undef:
                return 0, text, True
            return None, text, False
        if kind == 'defined':
            if n[1] in self.known_obj or n[1] in self.known_fn:
                return 1, text, True
            if n[1] in self.undef:
                return 0, text, True
            return None, text, False
        if kind == 'call':
            if n[1] in self.known_fn and n[4] == '':
                return self.known_fn[n[1]], text, True
            if n[1] in self.known_fn or n[1] in self.known_obj or n[1] in self.undef:
                raise Refused('the known macro %s is called with arguments in %r' % (n[1], self.src))
            return None, text, False
        if kind == 'not':
            v, t, tc = self.ev(n[1])
            if v is not None:
                return int(not v), text, tc
            return None, (text if not tc else '!' + t), tc
        if kind == 'neg':
            v, t, tc = self.ev(n[1])
            if tc and v is None:
                raise Refused('a known symbol under a unary %s with unknown parts in %r' % (n[4], self.src))
            if v is not None and tc:
                return {'-': -v, '+': v, '~': ~v}[n[4]], text, tc
            return None, text, tc
        if kind == 'paren':
            v, t, tc = self.ev(n[1])
            if not tc:
                return v, text, False
            if v is not None:
                return v, text, tc
            compound = n[1][0] in ('and', 'or', 'opaque') and (' ' in t or '&&' in t or '||' in t)
            return None, ('(' + t + ')' if compound else t), tc
        if kind == 'opaque':
            vals = [self.ev(p) for p in n[1]]
            if not any(tc for _v, _t, tc in vals):
                return None, text, False
            if any(v is None for v, _t, _tc in vals):
                raise Refused('a known symbol next to an operator with unknown operands in %r' % self.src)
            expr = str(vals[0][0])
            for op, (v, _t, _tc) in zip(n[4], vals[1:]):
                pyop = {'/': '//'}.get(op, op)
                if op in ('?', ':'):
                    raise Refused('?: with a known symbol in %r' % self.src)
                expr += ' %s %s' % (pyop, v)
            return int(eval(expr, {'__builtins__': {}}, {})), text, True
        if kind in ('and', 'or'):
            vals = [self.ev(p) for p in n[1]]
            touched = any(tc for _v, _t, tc in vals)
            if not touched:
                return None, text, False
            stop = 0 if kind == 'and' else 1
            if any(v is not None and bool(v) == bool(stop) for v, _t, _tc in vals):
                return stop, text, True
            rest = [t for v, t, _tc in vals if v is None]
            if not rest:
                return 1 - stop, text, True
            return None, (' && ' if kind == 'and' else ' || ').join(rest), True
        raise Refused('internal: node %r' % (kind,))


def evaluate(cond, known_obj, known_fn, undef):
    """(value or None, rewritten text or None when untouched)."""
    e = Expr(cond, known_obj, known_fn, undef)
    node = e.parse()
    v, t, tc = e.ev(node)
    if not tc:
        return None, None
    return v, (None if v is not None else t)


# ---------------------------------------------------------------- folding

def branch_cond(ln):
    """(kind, condition text, trailing comment) of a branch directive line."""
    body = ln.rest.rstrip('\r\n')
    body = re.sub(r'\\\r?\n', ' ', body)
    m = re.search(r'(//.*|/\*.*\*/\s*)$', body)
    comment = ''
    cond = strip_comments(body).strip()
    if m and strip_comments(body[:m.start()]).strip() == cond:
        comment = body[m.start():]
    return ln.kw, cond, comment


def line_end(ln):
    m = re.search(r'\r?\n$', ln.text)
    return m.group(0) if m else ''


def directive_text(ln, kw, cond, comment):
    m = DIR_RE.match(ln.text.split('\n')[0].rstrip('\r'))
    prefix = m.group(1) if m else '#'
    gap = ''
    if comment:
        g = re.search(r'(\s*)(?://|/\*)', ln.rest)
        gap = g.group(1) if g else '  '
    return prefix + kw + ((' ' + cond) if cond else '') + (gap + comment if comment else '') + line_end(ln)


class Folder:
    def __init__(self, known_obj, known_fn, undef, drop_includes, path):
        self.known_obj, self.known_fn, self.undef = known_obj, known_fn, undef
        self.drop_includes, self.path = drop_includes, path
        self.folded = 0
        self.dropped_includes = 0

    def items(self, items):
        out = []
        for it in items:
            if isinstance(it, Chain):
                out.extend(self.chain(it))
            elif it.directive and it.kw == 'include' and self.drop_includes and re.match(r'\s*"(?:[^"]*/)?(%s)"' % '|'.join(map(re.escape, self.drop_includes)), it.rest):
                self.dropped_includes += 1
            else:
                out.append(it.text)
        return out

    def eval_branch(self, ln):
        kind, cond, comment = branch_cond(ln)
        if kind == 'else':
            return 1, None, comment, False
        if kind in ('ifdef', 'ifndef', 'elifdef', 'elifndef'):
            name = cond.split()[0] if cond else ''
            known = name in self.known_obj or name in self.known_fn or name in self.undef
            if not known:
                return None, None, comment, False
            d = 0 if name in self.undef else 1
            return (d if kind in ('ifdef', 'elifdef') else 1 - d), None, comment, True
        try:
            v, t = evaluate(cond, self.known_obj, self.known_fn, self.undef)
        except Refused as e:
            raise Refused('%s:%d: %s' % (self.path, ln.start, e))
        if v is None and t is None:
            return None, None, comment, False
        return v, t, comment, True

    def chain(self, ch):
        evals = [self.eval_branch(b[0]) for b in ch.branches]
        if not any(e[3] for e in evals):
            out = []
            for (ln, body) in ch.branches:
                out.append(ln.text)
                out.extend(self.items(body))
            out.append(ch.endif.text)
            return out
        self.folded += 1
        out, kept = [], False
        for (ln, body), (v, t, comment, touched) in zip(ch.branches, evals):
            kind = ln.kw
            if v is not None and not v:
                continue
            if v is not None and v:
                if not kept:
                    out.extend(self.items(body))
                    return out
                out.append(ln.text if kind == 'else' else directive_text(ln, 'else', '', ''))
                out.extend(self.items(body))
                out.append(ch.endif.text)
                return out
            # unknown: kept as #if (first) / #elif (later)
            want = 'elif' if kept else 'if'
            if not touched and (kind == want or (kind in ('ifdef', 'ifndef') and want == 'if') or (kind in ('elifdef', 'elifndef') and want == 'elif')):
                out.append(ln.text)
            elif not touched:
                _k, cond, cmt = branch_cond(ln)
                if kind in ('ifdef', 'elifdef'):
                    cond = 'defined(%s)' % cond.split()[0]
                elif kind in ('ifndef', 'elifndef'):
                    cond = '!defined(%s)' % cond.split()[0]
                out.append(directive_text(ln, want, cond, cmt))
            else:
                out.append(directive_text(ln, want, t, comment))
            kept = True
            out.extend(self.items(body))
        if kept:
            out.append(ch.endif.text)
        return out


def subst_code(text, mask, substs):
    """Replace each code occurrence (all its characters code, not on a conditional / include directive line; a #define body counts as code) of every --subst text."""
    if not substs:
        return text, 0
    count = 0
    lines_dir = set()
    for ln in logical_lines(text, mask):
        if ln.directive and ln.kw != 'define':
            lines_dir.update(range(ln.start, ln.start + len(ln.text)))
    out, i = [], 0
    pat = re.compile('|'.join('(?<![\\w])' + re.escape(s) for s in sorted(substs, key=len, reverse=True)))
    for m in pat.finditer(text):
        if all(mask[k] for k in range(m.start(), m.end())) and m.start() not in lines_dir:
            out.append(text[i:m.start()])
            out.append(substs[m.group(0)])
            i = m.end()
            count += 1
    out.append(text[i:])
    return ''.join(out), count


def fold_text(text, known_obj, known_fn, undef, substs=None, drop_includes=(), path='<text>'):
    """(new text, report dict). Raises Refused."""
    mask = code_mask(text)
    lines = logical_lines(text, mask)
    tree = build_tree(lines, path)
    f = Folder(known_obj, known_fn, undef, list(drop_includes), path)
    new = ''.join(f.items(tree))
    new, ns = subst_code(new, code_mask(new), substs or {})
    return new, {'chains': f.folded, 'subst': ns, 'includes': f.dropped_includes}


def parse_defs(defs, undefs):
    known_obj, known_fn = {}, {}
    for d in defs:
        name, _, val = d.partition('=')
        val = int(val, 0) if val else 1
        if name.endswith('()'):
            known_fn[name[:-2]] = val
        else:
            known_obj[name] = val
    return known_obj, known_fn, set(undefs)


def files_of(paths):
    for p in paths:
        if os.path.isdir(p):
            for d, dirs, fs in os.walk(p):
                dirs[:] = [x for x in dirs if x not in ('.git', 'out')]
                for f in sorted(fs):
                    if f.lower().endswith(EXTS):
                        yield os.path.join(d, f)
        else:
            yield p


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('-D', dest='defs', action='append', default=[], help='NAME=VAL (object macro) or "FN()=VAL" (function-like, no arguments)')
    ap.add_argument('-U', dest='undefs', action='append', default=[], help='NAME is known to be undefined')
    ap.add_argument('--subst', action='append', default=[], help='"TEXT=REPL": a code use of TEXT becomes REPL')
    ap.add_argument('--drop-include', action='append', default=[], help='an #include of this file name (any folder) is dropped')
    ap.add_argument('--write', action='store_true')
    ap.add_argument('paths', nargs='+')
    a = ap.parse_args(argv)
    known_obj, known_fn, undef = parse_defs(a.defs, a.undefs)
    substs = dict(s.split('=', 1) for s in a.subst)
    changed, refused, totals = 0, 0, {'chains': 0, 'subst': 0, 'includes': 0}
    for p in files_of(a.paths):
        raw = open(p, 'rb').read()
        try:
            text = raw.decode('utf-8')
        except UnicodeDecodeError:
            text = raw.decode('latin-1')
        try:
            new, rep = fold_text(text, known_obj, known_fn, undef, substs, a.drop_include, p)
        except Refused as e:
            print('REFUSED %s' % e)
            refused += 1
            continue
        if new != text:
            changed += 1
            for k in totals:
                totals[k] += rep[k]
            print('%s %s: %d chains folded, %d code uses replaced, %d includes dropped' % ('wrote' if a.write else 'would change', p, rep['chains'], rep['subst'], rep['includes']))
            if a.write:
                enc = 'utf-8'
                try:
                    raw.decode('utf-8')
                except UnicodeDecodeError:
                    enc = 'latin-1'
                with open(p, 'wb') as fh:
                    fh.write(new.encode(enc))
    print('unifdef_lite: %d files %s (%d chains folded, %d code uses replaced, %d includes dropped), %d refused' % (
        changed, 'written' if a.write else 'would change', totals['chains'], totals['subst'], totals['includes'], refused))
    return 2 if refused else 0


if __name__ == '__main__':
    sys.exit(main())
