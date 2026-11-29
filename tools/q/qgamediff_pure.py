r"""qgamediff_pure (S111 DIFFSHAPE): the PURE-FUNCTION comparer of `q gamediff`: a small integer function of ours (a predicate / a code -> value map over one or two
integer parameters: `return a >= 200 && a <= 249;`, an if-chain of returns, a switch of returns) against the game function that `q decomp` prints as a pure guard tree
(`if (in_r3 != 30) {` ... `return r3=K`, no load, no store, no call). Both sides are EVALUATED, on the same set of inputs, and the return values compared:
SAME = equal on every tested input, DIFFERS = a counterexample (the input and both values are the row's values). Anything either side does that the two small
interpreters do not model (a call, a float, a member, a reference parameter, a name that is not a literal / parameter / local / one unique constexpr integer of
ours, a load or store or phi line in the listing, an arithmetic result that wraps on a side that does not model the wrap) = no verdict (`Unsupported`, with the
reason): never a guess.

THE INPUTS: every integer from 0 to 255, the powers of two and their neighbours, and for every constant of either side the constant and its two neighbours; for a
second parameter the same list cut to ~60 points. A parameter type limits its range (bool 0..1, uint8_t 0..255, uint16_t 0..65535, the 32-bit types 0..2^31-1: a
negative input is not tested, the two engines' signed / unsigned compare differ only there and the caller of such a function passes a non-negative id).
THE GAME SIDE (the `lines` of qdecomp.decompile): `@ADDR [...]` labels, `if (COND) {   // +N, skips to @X` (the block runs when COND holds, else the walk goes to
label X), `}`, `+N  if (COND) return r3=V`, `+N  return r3=V`, `;` annotation lines; COND / V are C expressions over `in_rN`, integers and the unsigned compares
`<u <=u >u >=u`. Registers are 32-bit; `+` `-` `*` wrap there.
THE OURS SIDE: the function's body (comments out) as `return E;`, `if (E) S [else S]`, `{ ... }`, `[const] T name = E;`, `switch (E) { case N: ... default: ... }`
(returns only; a `break` is not modelled); E = integer / bool operators with the C precedence, `?:`, casts to the integer types, `true` / `false`, literals,
parameters, locals and the unique `constexpr` integers of ours (`consts`, found by the caller). The parameter list gives the register order (r3, r4, ...); a function
of a class (an upper-case segment before the name) is not compared: `this` is r3 on the game side.
The unit is tools\q\qgamediff_selftest.py (planted twins: same, one constant off, an unreadable side).
"""
import re

MAX_STEPS = 2000
INT_TYPES = {'int': (0, 2 ** 31 - 1), 'unsigned': (0, 2 ** 31 - 1), 'uint32_t': (0, 2 ** 31 - 1), 'int32_t': (0, 2 ** 31 - 1), 'size_t': (0, 2 ** 31 - 1),
             'uint8_t': (0, 255), 'uint16_t': (0, 65535), 'int8_t': (0, 127), 'int16_t': (0, 32767), 'bool': (0, 1), 'char': (0, 127), 'long': (0, 2 ** 31 - 1)}
UNSIGNED = {'unsigned', 'uint32_t', 'size_t', 'uint8_t', 'uint16_t'}
CAST_BITS = {'uint8_t': (8, False), 'int8_t': (8, True), 'uint16_t': (16, False), 'int16_t': (16, True), 'uint32_t': (32, False), 'int32_t': (32, True),
             'int': (32, True), 'unsigned': (32, False), 'size_t': (32, False), 'bool': (1, False), 'char': (8, True), 'long': (32, True)}


class Unsupported(Exception):
    pass


TOK = re.compile(r'\s*(?:(0[xX][0-9a-fA-F]+|\d+)[uUlL]*(?![\w.])|(<=u|>=u|<u|>u)(?!\w)|(<<|>>|<=|>=|==|!=|&&|\|\||::)|([A-Za-z_]\w*)|(\'(?:\\.|[^\'])\')|(.))')


def tokenize(s, game):
    out, i = [], 0
    s = s.strip()
    while i < len(s):
        m = TOK.match(s, i)
        if not m or m.end() == i:
            raise Unsupported('cannot tokenize %r' % s[i:i + 12])
        i = m.end()
        num, un, op2, ident, ch, one = m.groups()
        if num is not None:
            out.append(('n', int(num, 0)))
        elif un is not None:
            if not game:
                raise Unsupported('unsigned compare in ours')
            out.append(('o', un))
        elif op2 is not None:
            out.append(('o', op2))
        elif ident is not None:
            while i < len(s) and s.startswith('::', i) and re.match(r'::\s*[A-Za-z_]', s[i:]):     # a qualified name = its last segment
                m2 = re.compile(r'::\s*([A-Za-z_]\w*)').match(s, i)
                ident, i = m2.group(1), m2.end()
            out.append(('i', ident))
        elif ch is not None:
            body = ch[1:-1]
            out.append(('n', ord(body[-1]) if len(body) == 1 or body.startswith('\\') else ord(body[0])))
        else:
            if one in '.[]"@$#`\\;{}' and one not in ';{}':
                raise Unsupported('unmodelled token %r' % one)
            out.append(('o', one))
    return out


# --------------------------------------------------------------------------------------------------------------------------- the expression parser
LEVELS = [['||'], ['&&'], ['|'], ['^'], ['&'], ['==', '!='], ['<', '<=', '>', '>=', '<u', '<=u', '>u', '>=u'], ['<<', '>>'], ['+', '-'], ['*', '/', '%']]


class P:
    def __init__(self, toks):
        self.t, self.i = toks, 0

    def peek(self):
        return self.t[self.i] if self.i < len(self.t) else ('e', '')

    def eat(self, v=None):
        k = self.peek()
        if v is not None and k[1] != v:
            raise Unsupported('expected %s, saw %s' % (v, k[1]))
        self.i += 1
        return k

    def expr(self):
        c = self.level(0)
        if self.peek() == ('o', '?'):
            self.eat()
            a = self.expr()
            self.eat(':')
            b = self.expr()
            return ('t', c, a, b)
        return c

    def level(self, k):
        if k == len(LEVELS):
            return self.unary()
        a = self.level(k + 1)
        while self.peek()[0] == 'o' and self.peek()[1] in LEVELS[k]:
            op = self.eat()[1]
            a = ('b', op, a, self.level(k + 1))
        return a

    def unary(self):
        k = self.peek()
        if k[0] == 'o' and k[1] in ('!', '~', '-', '+'):
            self.eat()
            return ('u', k[1], self.unary())
        if k[0] == 'o' and k[1] == '(':
            self.eat()
            # a C cast (T) x
            if self.peek()[0] == 'i' and self.peek()[1] in CAST_BITS and self.i + 1 < len(self.t) and self.t[self.i + 1] == ('o', ')'):
                ty = self.eat()[1]
                self.eat(')')
                return ('cast', ty, self.unary())
            e = self.expr()
            self.eat(')')
            return e
        if k[0] == 'n':
            self.eat()
            return ('n', k[1])
        if k[0] == 'i':
            self.eat()
            name = k[1]
            if name in ('true', 'false'):
                return ('n', int(name == 'true'))
            if name == 'static_cast' and self.peek() == ('o', '<'):
                self.eat()
                ty = self.eat()[1]
                while self.peek() != ('o', '>'):
                    self.eat()
                self.eat('>')
                self.eat('(')
                e = self.expr()
                self.eat(')')
                if ty not in CAST_BITS:
                    raise Unsupported('cast to %s' % ty)
                return ('cast', ty, e)
            if self.peek() == ('o', '('):
                if name not in CAST_BITS:
                    raise Unsupported('call of %s' % name)
                self.eat()
                e = self.expr()
                self.eat(')')
                return ('cast', name, e)
            return ('v', name)
        raise Unsupported('unexpected %s' % (k[1] or 'end'))


def parse_expr(text, game=False):
    p = P(tokenize(text, game))
    e = p.expr()
    if p.i != len(p.t):
        raise Unsupported('trailing %s' % p.peek()[1])
    return e


def consts_of(ast, out):
    if isinstance(ast, tuple):
        if ast[0] == 'n':
            out.add(ast[1])
        for x in ast[1:]:
            consts_of(x, out)
    return out


class Env:
    """game: 32-bit registers, signed compare unless the u form; ours: python ints, a negative arithmetic result with an unsigned parameter, or one beyond 32
    bits, is Unsupported (the C++ wrap is not modelled)"""

    def __init__(self, vals, game, consts=None, unsigned=False):
        self.vals, self.game, self.consts, self.unsigned = vals, game, consts or {}, unsigned

    def var(self, name):
        if name in self.vals:
            return self.vals[name]
        if not self.game and name in self.consts:
            return self.consts[name]
        raise Unsupported('name %s is not a parameter, local or constant' % name)

    def fit(self, v):
        if self.game:
            return v & 0xFFFFFFFF
        if v < -(2 ** 31) or v >= 2 ** 32 or (v < 0 and self.unsigned):
            raise Unsupported('arithmetic leaves the modelled range')
        return v


def s32(v):
    v &= 0xFFFFFFFF
    return v - 2 ** 32 if v & 0x80000000 else v


def ev(a, env):
    k = a[0]
    if k == 'n':
        return a[1]
    if k == 'v':
        return env.var(a[1])
    if k == 'u':
        x = ev(a[2], env)
        if a[1] == '!':
            return int(not x)
        if a[1] == '~':
            return (~x) & 0xFFFFFFFF if env.game else ~x & 0xFFFFFFFF
        return env.fit(-x if a[1] == '-' else x)
    if k == 't':
        return ev(a[2], env) if ev(a[1], env) else ev(a[3], env)
    if k == 'cast':
        bits, signed = CAST_BITS[a[1]]
        x = ev(a[2], env)
        if bits == 1:
            return int(bool(x))
        x &= (1 << bits) - 1
        return x - (1 << bits) if signed and x >> (bits - 1) else x
    op, x, y = a[1], ev(a[2], env), None
    if op == '&&':
        return int(bool(x) and bool(ev(a[3], env)))
    if op == '||':
        return int(bool(x) or bool(ev(a[3], env)))
    y = ev(a[3], env)
    if env.game:
        if op in ('<u', '<=u', '>u', '>=u'):
            x, y, op = x & 0xFFFFFFFF, y & 0xFFFFFFFF, op[:-1]
        elif op in ('<', '<=', '>', '>='):
            x, y = s32(x), s32(y)
    if op == '==':
        return int(x == y)
    if op == '!=':
        return int(x != y)
    if op == '<':
        return int(x < y)
    if op == '<=':
        return int(x <= y)
    if op == '>':
        return int(x > y)
    if op == '>=':
        return int(x >= y)
    if op == '&':
        return x & y
    if op == '|':
        return x | y
    if op == '^':
        return x ^ y
    if op == '+':
        return env.fit(x + y)
    if op == '-':
        return env.fit(x - y)
    if op == '*':
        return env.fit(x * y)
    if op in ('/', '%'):
        if y == 0 or x < 0 or y < 0:
            raise Unsupported('division outside the modelled range')
        return x // y if op == '/' else x % y
    if op == '<<':
        if not 0 <= y < 32:
            raise Unsupported('shift count')
        return env.fit(x << y)
    if op == '>>':
        if not 0 <= y < 32 or x < 0:
            raise Unsupported('shift count')
        return x >> y
    raise Unsupported('operator %s' % op)


# --------------------------------------------------------------------------------------------------------------------------- the game side
def game_program(lines):
    """-> [(kind, ...)]: ('label', addr) | ('if', ast, addr) | ('cret', ast, ast) | ('ret', ast) | ('nop',)"""
    prog = []
    for ln in lines:
        s = ln.strip()
        if not s or s.startswith(';') or s == '}':
            prog.append(('nop',))
            continue
        m = re.match(r'^@([0-9A-Fa-f]{8})\b', s)
        if m:
            prog.append(('label', m.group(1).upper()))
            continue
        m = re.match(r'^if \((.*)\) \{\s*//.*skips to @([0-9A-Fa-f]{8})\s*$', s)
        if m:
            prog.append(('if', parse_expr(m.group(1), True), m.group(2).upper()))
            continue
        m = re.match(r'^\+[0-9A-Fa-f]+\s+if \((.*)\) return r3=([^,]+)$', s)
        if m:
            prog.append(('cret', parse_expr(m.group(1), True), parse_expr(m.group(2), True)))
            continue
        m = re.match(r'^(?:\+[0-9A-Fa-f]+\s+)?return r3=([^,]+)$', s)
        if m:
            prog.append(('ret', parse_expr(m.group(1), True)))
            continue
        m = re.match(r'^(?:\+[0-9A-Fa-f]+\s+)?tail sub_([0-9A-Fa-f]{8})\((.*)\)$', s)
        if m and all(a.strip() == 'r%d=in_r%d' % (i + 3, i + 3) for i, a in enumerate(m.group(2).split(','))):
            prog.append(('tail', int(m.group(1), 16)))          # a plain forwarder: every argument register passed through unchanged
            continue
        raise Unsupported('listing line not modelled: %s' % s[:60])
    if not any(p[0] in ('ret', 'cret', 'tail') for p in prog):
        raise Unsupported('no r3 return in the listing')
    return prog


def follow_tails(lines, decomp):
    """a listing that is only `tail sub_X(r3=in_r3, ...)` (a forwarder) stands for the listing of sub_X (at most 3 hops)"""
    for _ in range(3):
        prog = game_program(lines)
        eff = [p for p in prog if p[0] not in ('nop', 'label')]
        if len(eff) != 1 or eff[0][0] != 'tail':
            return lines
        lines = decomp(eff[0][1])
        if lines is None:
            raise Unsupported('the forwarded-to game function has no decomp')
    return lines


def run_game(prog, regs):
    at = {p[1]: i for i, p in enumerate(prog) if p[0] == 'label'}
    env, pc, steps = Env(regs, True), 0, 0
    while pc < len(prog):
        steps += 1
        if steps > MAX_STEPS:
            raise Unsupported('listing loops')
        p = prog[pc]
        if p[0] == 'if':
            if p[2] not in at:
                raise Unsupported('skip target outside the listing')
            pc = pc + 1 if ev(p[1], env) else at[p[2]]
            continue
        if p[0] == 'cret' and ev(p[1], env):
            return ev(p[2], env) & 0xFFFFFFFF
        if p[0] == 'ret':
            return ev(p[1], env) & 0xFFFFFFFF
        pc += 1
    raise Unsupported('the listing walk falls off its end')


# --------------------------------------------------------------------------------------------------------------------------- the ours side
def strip_comments(s):
    s = re.sub(r'/\*.*?\*/', ' ', s, flags=re.S)
    return re.sub(r'//[^\n]*', '', s)


def signature(text):
    """(return type, [(type, name)]) of a function whose text starts at its signature; Unsupported when a type is not an integer / bool"""
    text = strip_comments(text)
    h = text.split('{', 1)[0]
    m = re.search(r'\(([^()]*)\)\s*(?:const|noexcept|\s)*$', h.strip())
    if not m:
        raise Unsupported('no parameter list')
    pre = h[:h.rfind('(', 0, m.end())]
    words = re.sub(r'\b(?:inline|static|constexpr|\[\[nodiscard\]\])\b', ' ', pre).split()
    if len(words) < 2:
        raise Unsupported('no return type')
    rt, name = words[-2], words[-1]
    if rt not in INT_TYPES:
        raise Unsupported('return type %s' % rt)
    if re.match(r'^[A-Za-z_]\w*::', name) or name.count('::'):
        parts = name.split('::')
        if len(parts) > 1 and parts[-2][:1].isupper():
            raise Unsupported('a member of a class')
    ps = []
    for p in [x for x in m.group(1).split(',') if x.strip()]:
        p = re.sub(r'=.*$', '', p).replace('const', ' ').strip().split()
        if len(p) != 2 or p[0] not in INT_TYPES:
            raise Unsupported('parameter %s is not an integer / bool' % ' '.join(p))
        ps.append((p[0], p[1]))
    if not ps or len(ps) > 2:
        raise Unsupported('%d parameters (1 or 2 are compared)' % len(ps))
    return rt, ps


class S:
    """statement parser of the ours body (inside the outer braces) -> a list of nodes"""

    def __init__(self, toks):
        self.t, self.i = toks, 0

    def pk(self, d=0):
        return self.t[self.i + d] if self.i + d < len(self.t) else ('e', '')

    def eat(self, v=None):
        k = self.pk()
        if v is not None and k[1] != v:
            raise Unsupported('expected %s, saw %s' % (v, k[1] or 'end'))
        self.i += 1
        return k

    def until(self, stop):
        """tokens up to (not including) the top-level token `stop`"""
        depth, j = 0, self.i
        while j < len(self.t):
            k = self.t[j]
            if depth == 0 and k == ('o', stop):
                break
            if k[0] == 'o' and k[1] in ('(', '['):
                depth += 1
            if k[0] == 'o' and k[1] in (')', ']'):
                depth -= 1
            j += 1
        seg = self.t[self.i:j]
        self.i = j
        return seg

    def block(self):
        out = []
        while self.pk()[0] != 'e' and self.pk() != ('o', '}'):
            out.append(self.stmt())
        return out

    def stmt(self):
        k = self.pk()
        if k == ('o', '{'):
            self.eat()
            b = self.block()
            self.eat('}')
            return ('blk', b)
        if k == ('o', ';'):
            self.eat()
            return ('blk', [])
        if k == ('i', 'return'):
            self.eat()
            seg = self.until(';')
            self.eat(';')
            return ('ret', P(seg).expr_all())
        if k == ('i', 'if'):
            self.eat()
            self.eat('(')
            seg = self.until(')')
            self.eat(')')
            a = self.stmt()
            b = None
            if self.pk() == ('i', 'else'):
                self.eat()
                b = self.stmt()
            return ('if', P(seg).expr_all(), a, b)
        if k == ('i', 'switch'):
            self.eat()
            self.eat('(')
            seg = self.until(')')
            self.eat(')')
            self.eat('{')
            arms, cur = [], None
            while self.pk() != ('o', '}'):
                if self.pk() == ('i', 'case'):
                    self.eat()
                    lab = P(self.until(':')).expr_all()
                    self.eat(':')
                    if cur is None or cur[1]:
                        cur = ([], [])
                        arms.append(cur)
                    cur[0].append(lab)
                elif self.pk() == ('i', 'default'):
                    self.eat()
                    self.eat(':')
                    if cur is None or cur[1]:
                        cur = ([], [])
                        arms.append(cur)
                    cur[0].append(None)
                elif cur is None:
                    raise Unsupported('switch body before a case')
                else:
                    cur[1].append(self.stmt())
            self.eat('}')
            return ('sw', P(seg).expr_all(), arms)
        # a local: [const] type name = expr ;
        j = 0
        while self.pk(j) == ('i', 'const') or self.pk(j) == ('i', 'constexpr') or self.pk(j) == ('i', 'static'):
            j += 1
        if self.pk(j)[0] == 'i' and (self.pk(j)[1] in INT_TYPES or self.pk(j)[1] == 'auto') and self.pk(j + 1)[0] == 'i' and self.pk(j + 2) == ('o', '='):
            ty, name = self.pk(j)[1], self.pk(j + 1)[1]
            self.i += j + 3
            seg = self.until(';')
            self.eat(';')
            return ('let', name, P(seg).expr_all(), ty)
        raise Unsupported('statement not modelled: %s' % ' '.join(str(x[1]) for x in self.t[self.i:self.i + 4]))


def _expr_all(self):
    e = self.expr()
    if self.i != len(self.t):
        raise Unsupported('trailing %s' % self.peek()[1])
    return e


P.expr_all = _expr_all


def ours_program(body_text):
    """body_text = the function from its signature to the closing brace"""
    t = strip_comments(body_text)
    t = t[t.index('{'):] if '{' in t else t
    toks = tokenize(t.replace('{', ' { ').replace('}', ' } ').replace(';', ' ; '), False)
    # tokenize treats { } ; as separators: keep them as tokens
    toks = [x for x in toks]
    s = S(toks)
    s.eat('{')
    b = s.block()
    s.eat('}')
    return b


def run_ours(stmts, env):
    """-> ('ret', v) or None (fell off)"""
    for st in stmts:
        r = run_stmt(st, env)
        if r is not None:
            return r
    return None


def run_stmt(st, env):
    k = st[0]
    if k == 'ret':
        return ('ret', int(ev(st[1], env)))
    if k == 'blk':
        return run_ours(st[1], env)
    if k == 'let':
        v = ev(st[2], env)
        if st[3] in CAST_BITS:
            v = ev(('cast', st[3], ('n', v)), env)
        env.vals[st[1]] = v
        return None
    if k == 'if':
        if ev(st[1], env):
            return run_stmt(st[2], env)
        return run_stmt(st[3], env) if st[3] else None
    if k == 'sw':
        v = ev(st[1], env)
        hit = None
        for i, (labs, _b) in enumerate(st[2]):
            if any(l is not None and ev(l, env) == v for l in labs):
                hit = i
                break
        if hit is None:
            for i, (labs, _b) in enumerate(st[2]):
                if None in labs:
                    hit = i
        if hit is None:
            return None
        for _labs, b in st[2][hit:]:
            r = run_ours(b, env)
            if r is not None:
                return r
        return None
    raise Unsupported('node %s' % k)


# --------------------------------------------------------------------------------------------------------------------------- the comparison
def points(lo_hi, consts, limit):
    lo, hi = lo_hi
    s = set(range(lo, min(hi, 255) + 1))
    for k in range(8, 32):
        for d in (-1, 0, 1):
            s.add((1 << k) + d)
    for c in consts:
        for d in (-1, 0, 1):
            s.add(c + d)
    s = sorted(v for v in s if lo <= v <= hi)
    if len(s) > limit:                     # keep every constant's neighbourhood, thin the rest
        keep = set()
        for c in consts:
            keep.update(c + d for d in (-1, 0, 1))
        rest = [v for v in s if v not in keep]
        s = sorted(set(v for v in s if v in keep) | set(rest[:: max(1, len(rest) // max(1, limit - len(keep)))]))
    return s


def compare(ours_text, game_lines, consts=None, decomp=None):
    """-> {'verdict': 'SAME' | 'DIFFERS', 'points': n, 'detail', 'game_val', 'ours_val'}; raises Unsupported(why) when either side cannot be evaluated exactly"""
    rt, params = signature(ours_text)
    stmts = ours_program(ours_text)
    if decomp:
        game_lines = follow_tails(game_lines, decomp)
    prog = game_program(game_lines)
    consts = consts or {}
    cs = set()
    for st in stmts:
        _walk_consts(st, cs, consts)
    for p in prog:
        for x in p[1:]:
            if isinstance(x, tuple):
                consts_of(x, cs)
    uns = any(t in UNSIGNED for t, _n in params)
    names = [n for _t, n in params]
    ranges = [INT_TYPES[t] for t, _n in params]
    lim = 400 if len(params) == 1 else 40
    grids = [points(r, cs, lim) for r in ranges]
    import itertools
    n = 0
    for combo in itertools.product(*grids):
        regs = {'in_r%d' % (3 + i): v for i, v in enumerate(combo)}
        g = run_game(prog, regs)
        env = Env(dict(zip(names, combo)), False, consts, uns)
        r = run_ours(stmts, env)
        if r is None:
            raise Unsupported('ours falls off the end of its body for %s' % (combo,))
        o = r[1] & 0xFFFFFFFF
        n += 1
        if o != g:
            at = ', '.join('%s=%d' % (nm, v) for nm, v in zip(names, combo))
            return {'verdict': 'DIFFERS', 'points': n, 'detail': 'at %s the game returns %d, ours %d' % (at, g, o), 'game_val': '%d at %s' % (g, at),
                    'ours_val': '%d at %s' % (o, at), 'label': 'return value'}
    return {'verdict': 'SAME', 'points': n, 'detail': 'return value equal on %d inputs (%s)' % (n, ', '.join(names)), 'game_val': '', 'ours_val': '',
            'label': 'return value'}


def _walk_consts(node, out, consts):
    if isinstance(node, tuple):
        if node and node[0] == 'n':
            out.add(node[1])
        elif node and node[0] == 'v' and node[1] in consts:
            out.add(consts[node[1]])
        for x in node[1:]:
            _walk_consts(x, out, consts)
    elif isinstance(node, list):
        for x in node:
            _walk_consts(x, out, consts)
