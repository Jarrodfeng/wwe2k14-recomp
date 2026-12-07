"""qdecomp_lines (S111 QMISS6): `q decomp`'s text body read back as data: events (loads, stores, calls, tail calls, returns) each with the `if` conditions that
guard it, the `NAME@LOC = EXPR` definitions, the `one of:` joins, and a small linear-form evaluator for the address expressions it prints.

Used by qslots.py (the table slot extractor) and qrcmd_thread.py (the render thread's direct callees with their guards). It reads the SAME text a person reads
(qdecomp.decompile(...)['lines']); it adds no analysis of the listing. A text it cannot reduce is OPAQUE: the whole expression becomes one key `?TEXT` and the
caller counts it as a cut, never as a value.

Linear form  Lin = {key: coefficient}; the key '' is the constant. Keys: 'T' (the load of the table global the Eval was given), 'in_r3' (an entry register),
`[inner]` (any other load, the canonical text), a variable name, `?TEXT` (opaque). Alts = [(labels, Lin)]: a join (`r3@X = one of: @A e1, @B e2`) gives one
alternative per label; `labels` names the blocks the alternative came from (their guards: Fx.bguards).
"""
import functools
import re

EV_RE = re.compile(r'^\s*\+([0-9A-F]+)\s+(.*)$')
LBL_RE = re.compile(r'^\s*@([0-9A-F]{8})\b')
IF_RE = re.compile(r'^\s*if \((.*)\) \{\s*//\s*\+[0-9A-F]+,\s*(skips to|else) @([0-9A-F]{8})')
PHI_RE = re.compile(r'^\s*([A-Za-z]\w*@[0-9A-F+\-]+)\s*=\s*one of:\s*(.*)$')
PHI_ITEM_RE = re.compile(r'@([0-9A-F]{8}) (.*?)(?=, @[0-9A-F]{8} |$)')
DEF_RE = re.compile(r'^([A-Za-z]\w*@[0-9A-F+\-]+) = (.+)$')
READ_RE = re.compile(r'^([rf]\d+) = (\w+) \[')
CALL_RE = re.compile(r'^call#([0-9A-F]+) ([A-Za-z_]\w*)\((.*)\)$')
TAIL_RE = re.compile(r'^(?:if \((.*?)\) )?tail ([A-Za-z_]\w*)\((.*)\)$')
RET_RE = re.compile(r'^(?:if \((.*?)\) )?return(?: (.*))?$')
SUB_RE = re.compile(r'^sub_([0-9A-Fa-f]{8})$')
COND_RE = re.compile(r'^\s*in_r(\d+)\s*(==|!=|<=|>=|<|>)\s*(-?0x[0-9A-Fa-f]+|-?\d+)\s*$')
TOK_RE = re.compile(r'\s*(?:(0x[0-9A-Fa-f]+|\d+)|([A-Za-z_]\w*(?:@[+\-]?[0-9A-Fa-f]+)?(?:#[0-9A-Fa-f]+)?(?:\.\w+)?)|(<<|>>|&&|\|\||==|!=|<=|>=|[-+*/&|^~!<>()\[\],]))')
MAX_ALTS = 16


class Opaque(Exception):
    pass


def match_bracket(s, i):
    """index of the `]` that closes the `[` at s[i] (nested brackets / parentheses counted); -1 when it does not close"""
    d = 0
    for j in range(i, len(s)):
        if s[j] == '[':
            d += 1
        elif s[j] == ']':
            d -= 1
            if d == 0:
                return j
    return -1


def split_top(s, sep=','):
    out, d, cur = [], 0, []
    for ch in s:
        if ch in '([':
            d += 1
        elif ch in ')]':
            d -= 1
        if ch == sep and d == 0:
            out.append(''.join(cur).strip())
            cur = []
        else:
            cur.append(ch)
    if ''.join(cur).strip():
        out.append(''.join(cur).strip())
    return out


def reg_args(s):
    """'r3=[x], r4=1' -> {'r3': '[x]', 'r4': '1'}"""
    out = {}
    for a in split_top(s):
        m = re.match(r'^([rf]\d+)=(.*)$', a)
        if m:
            out[m.group(1)] = m.group(2).strip()
    return out


class Fx:
    """one function's decomp body as data"""

    def __init__(self, addr):
        self.addr = addr
        self.events = []      # dicts: k (R W C TAIL RET V), off, guards ((cond, polarity) ...), block
        self.defs = {}        # 'r11@+4C' -> expression text
        self.phis = {}        # 'r31@82C16BDC' -> [(block label, expression text)]
        self.bguards = {}     # block label -> guards


# S111 PARSEFX: the reach condition of the current point, followed along every edge the decomp text prints. A reach is a tuple of terms (an OR); a term is a
# tuple of literals (cond, polarity) (an AND); None = no path reaches the point (after a return, a tail, a goto, a switch). A join (the label after a closed
# `if`, the `} // join` of an if / else, a goto or switch target) is the OR of the paths that arrive there; a path that returned brings nothing. A path that
# leaves a `do { } while` loop (its exit, or a goto out of it) carries the reach the loop was entered with: the conditions inside the loop are one iteration's.
TRUE = ((),)
MAX_TERMS = 8
GOTO_RE = re.compile(r'^(?:if \((.*)\) )?goto @([0-9A-F]{8})')
SWITCH_RE = re.compile(r'^switch \(.*\) -> ((?:@[0-9A-F]{8} ?)+)$')
CMP_SPLIT_RE = re.compile(r' (==|!=|<=|>=|<|>)(u?) ')
NEG_OP = {'==': '!=', '!=': '==', '<': '>=', '>': '<=', '<=': '>', '>=': '<'}      # the decomp's own negation table (qdecomp.NEG)


@functools.lru_cache(maxsize=1 << 16)
def _key(lit):
    """a literal's meaning: `A OP B` true and `A NEG(OP) B` false are one key (the decomp prints both forms); any other text is its own key.
    Cached: the same literal is keyed again for every term and every event below it (sub_8264FAB0: 11 M calls, 16 s uncached)"""
    c, p = lit
    if isinstance(c, str):
        top = []
        for m in CMP_SPLIT_RE.finditer(c):
            pre = c[:m.start()]
            if pre.count('(') + pre.count('[') == pre.count(')') + pre.count(']'):
                top.append(m)
        if len(top) == 1:
            m = top[0]
            return (c[:m.start()], (m.group(1) if p else NEG_OP[m.group(1)]) + m.group(2), c[m.end():])
    return ('?', c, p)


def _knot(k):
    return (k[0], NEG_OP[k[1].rstrip('u')] + ('u' if k[1].endswith('u') else ''), k[2]) if k[0] != '?' else ('?', k[1], not k[2])


def _simplify(terms):
    """drop a term whose literals include another term's; P | (Q & l) with P <= Q plus !l becomes P | Q (x | (!x & y) -> x | y, (x & y) | (x & !y) -> x)"""
    rep = {}
    ks = []
    for t in terms:
        kt = []
        for lit in t:
            k = _key(lit)
            rep.setdefault(k, lit)
            if k not in kt:
                kt.append(k)
        ks.append(kt)
    changed = True
    while changed:
        changed = False
        uniq, seen = [], set()
        for kt in ks:
            fk = frozenset(kt)
            if fk not in seen:
                seen.add(fk)
                uniq.append(kt)
        ks = uniq
        sets = [frozenset(kt) for kt in ks]                 # each term's keys, once per round (not per comparison)
        for i, q in enumerate(ks):
            qs = sets[i]
            if any(j != i and p <= qs for j, p in enumerate(sets)):
                del ks[i]
                changed = True
                break
            for k in q:
                nk, rest = _knot(k), qs - {k}
                if any(j != i and nk in p and p - {nk} <= rest for j, p in enumerate(sets)):
                    ks[i] = [x for x in q if x != k]
                    changed = True
                    break
            if changed:
                break
    out = tuple(tuple(rep[k] for k in kt) for kt in ks)
    if () in out:
        return TRUE
    if len(out) > MAX_TERMS:                             # too many paths to keep apart: only what holds on all of them (weaker, never wrong)
        return (common(out),)
    return out


def r_or(a, b):
    if a is None:
        return b
    if b is None:
        return a
    return _simplify(list(a) + list(b))


def r_and(r, lit):
    return None if r is None else _simplify([t + (lit,) for t in r])


def common(terms):
    """the literals every term holds, in the first term's order"""
    if not terms:
        return ()
    others = [{_key(y) for y in t} for t in terms[1:]]
    return tuple(x for x in terms[0] if all(_key(x) in ks for ks in others))


def as_guards(r):
    """a reach -> the guard tuple the consumers read: the literals every path holds, then (when the paths differ) ONE literal (((term), (term) ...), True)
    whose cond is the OR of the rest of each term (eval_guard / guard_params / guard_text read it)"""
    if r is None:
        return ()
    c = common(r)
    ck = {_key(x) for x in c}
    rest = tuple(tuple(x for x in t if _key(x) not in ck) for t in r)
    return c + ((rest, True),) if len(r) > 1 else c


def parse_fx(addr, lines):
    fx = Fx(addr)
    stack = []            # open frames: kind if / else / do; cond; before = the reach at the `if`; entry = the reach at the body's start; out = the then-part's end
    into = {}             # label -> the reach of the jumps (goto, if-goto, switch) that arrive there
    state = {'block': None, 'r': TRUE, 'do_head': False}

    def fallback():
        return stack[-1]['entry'] if stack else TRUE

    for raw in lines:
        s = raw.strip()
        if not s or s.startswith(';'):
            continue
        m = IF_RE.match(raw)
        if m:
            before = state['r'] if state['r'] is not None else fallback()
            state['r'] = r_and(before, (m.group(1), True))
            stack.append({'kind': 'if', 'cond': m.group(1), 'before': before, 'entry': state['r'], 'out': None})
            continue
        if s == 'do {':
            stack.append({'kind': 'do', 'entry': state['r'] if state['r'] is not None else fallback(), 'into': dict(into)})
            state['do_head'] = True
            continue
        if s.startswith('} else {'):
            if stack and stack[-1]['kind'] == 'if':
                f = stack[-1]
                f['kind'], f['out'] = 'else', state['r']
                state['r'] = f['entry'] = r_and(f['before'], (f['cond'], False))
            continue
        if s.startswith('}'):
            if stack:
                f = stack.pop()
                if f['kind'] == 'if':                        # `if (C) { body }`: the body's end, or C false
                    state['r'] = r_or(state['r'], r_and(f['before'], (f['cond'], False)))
                elif f['kind'] == 'else':                    # `} // join`: the then-part's end, or the else-part's end
                    state['r'] = r_or(f['out'], state['r'])
                else:                                        # `} while (C);`: the exit and the jumps out of the loop carry the loop's entry reach
                    state['r'] = f['entry']
                    for lab in [lab for lab in into if into[lab] != f['into'].get(lab)]:
                        into[lab] = r_or(f['into'].get(lab), f['entry'])
            continue
        m = LBL_RE.match(raw)
        if m:
            lab = m.group(1)
            state['block'] = lab
            state['r'] = r_or(state['r'], into.pop(lab, None))
            if state['r'] is None or ('(loop head;' in raw and not state['do_head']):
                # no printed edge reaches it, or a backward jump does (read after this label: not known here): the enclosing block's reach
                state['r'] = fallback()
            if state['do_head'] and stack and stack[-1]['kind'] == 'do':
                # the loop is entered at its head: the fall-through into `do {` OR a jump to the head from above it (the decomp's do-while test leaves the
                # head's own predecessors free), so the loop's entry reach (its exit, the jumps out, an in-loop fallback) is the head's
                stack[-1]['entry'] = state['r']
            state['do_head'] = False                         # a `do {` head: its back edges come from inside the loop (the decomp's single-entry test)
            fx.bguards[lab] = as_guards(state['r'])
            continue
        m = PHI_RE.match(raw)
        if m:
            fx.phis[m.group(1)] = [(a, b.strip()) for a, b in PHI_ITEM_RE.findall(m.group(2))]
            continue
        m = EV_RE.match(raw)
        if not m:
            continue
        off, rest = int(m.group(1), 16), m.group(2).strip()
        ev = {'off': off, 'guards': as_guards(state['r']), 'block': state['block'], 'k': 'O', 'text': rest}
        d = DEF_RE.match(rest)
        if d:
            fx.defs[d.group(1)] = d.group(2).strip()
            continue
        c = CALL_RE.match(rest)
        t = TAIL_RE.match(rest)
        r = RET_RE.match(rest)
        rd = READ_RE.match(rest)
        if c:
            ev.update(k='C', name=c.group(2), args=reg_args(c.group(3)), target=_target(c.group(2)))
        elif t:
            ev.update(k='TAIL', name=t.group(2), args=reg_args(t.group(3)), target=_target(t.group(2)), cond=t.group(1))
        elif r and not rest.startswith('if'):
            ev.update(k='RET', vals=reg_args(r.group(2) or ''))
        elif r and r.group(1) is not None:
            ev.update(k='RET', vals=reg_args(r.group(2) or ''), cond=r.group(1))
        elif rd:
            i = rest.index('[', rd.end() - 1)
            j = match_bracket(rest, i)
            if j > 0:
                ev.update(k='R', addr=rest[i + 1:j], w=rd.group(2), dest=rd.group(1))
        elif rest.startswith('['):
            j = match_bracket(rest, 0)
            mm = re.match(r'^ = (.*?)  \((\w+)\)$', rest[j + 1:]) if j > 0 else None
            if mm:
                ev.update(k='W', addr=rest[1:j], val=mm.group(1), w=mm.group(2))
        elif rest.startswith('vcall#') or rest.startswith('tail *'):
            ev['k'] = 'V'
        fx.events.append(ev)
        # the edges this event prints: a return / tail ends the path (a conditional one: the path goes on when its condition is false), a goto sends it to
        # its label (a loop-back goto adds nothing: the loop head was reached already), a switch sends it to every case label
        g = GOTO_RE.match(rest)
        sw = SWITCH_RE.match(rest)
        if ev['k'] in ('RET', 'TAIL'):
            state['r'] = r_and(state['r'], (ev['cond'], False)) if ev.get('cond') else None
        elif rest.startswith('tail *'):
            state['r'] = None
        elif g:
            if not rest.endswith('(loop back)'):
                taken = r_and(state['r'], (g.group(1), True)) if g.group(1) else state['r']
                into[g.group(2)] = r_or(into.get(g.group(2)), taken)
            state['r'] = r_and(state['r'], (g.group(1), False)) if g.group(1) else None
        elif sw:
            for lab in re.findall(r'@([0-9A-F]{8})', sw.group(1)):
                into[lab] = r_or(into.get(lab), state['r'])
            state['r'] = None
    return fx


def _target(name):
    m = SUB_RE.match(name)
    return int(m.group(1), 16) if m else None


def eval_guard(cond, pol, env):
    """True = the guard holds, False = it is false for this env, None = not decidable here (an unknown register or a condition not of the form in_rN CMP const).
    A cond that is a tuple of terms (as_guards' OR literal) is false when every term holds a guard that is decidably false, true when some term's all hold"""
    if isinstance(cond, tuple):
        vals = [[eval_guard(c, p, env) for c, p in t] for t in cond]
        if all(False in v for v in vals):
            return not pol
        if any(all(x is True for x in v) for v in vals):
            return pol
        return None
    m = COND_RE.match(cond)
    if not m:
        return None
    v = env.get('in_r' + m.group(1))
    if v is None:
        return None
    k = int(m.group(3), 0)
    op = m.group(2)
    res = {'==': v == k, '!=': v != k, '<': v < k, '>': v > k, '<=': v <= k, '>=': v >= k}[op]
    return res == pol


def guards_hold(guards, env):
    """False when some guard is decidably false under env"""
    return all(eval_guard(c, p, env) is not False for c, p in guards)


def guard_params(guards):
    out = set()
    for c, _p in guards:
        if isinstance(c, tuple):
            for t in c:
                out |= guard_params(t)
        else:
            m = COND_RE.match(c)
            if m:
                out.add('in_r' + m.group(1))
    return out


def guard_text(cond, pol):
    """one guard as text: `C`, `!C`, and for an OR literal `(A && !B || C)`"""
    if isinstance(cond, tuple):
        return ('' if pol else '!') + '(' + ' || '.join(' && '.join(guard_text(c, p) for c, p in t) or 'true' for t in cond) + ')'
    return ('' if pol else '!') + cond

# ------------------------------------------------------------------ linear forms
def l_add(a, b, sign=1):
    out = dict(a)
    for k, v in b.items():
        out[k] = out.get(k, 0) + sign * v
        if out[k] == 0:
            del out[k]
    return out


def l_scale(a, k):
    return {x: v * k for x, v in a.items() if v * k}


def l_const(a):
    return a.get('', 0)


def is_const(a):
    return all(k == '' for k in a)


def l_subst(a, key, repl):
    """replace the key by the linear form repl (coefficient taken from a)"""
    if key not in a:
        return a
    c = a[key]
    rest = {k: v for k, v in a.items() if k != key}
    return l_add(rest, l_scale(repl, c))


def _comb(A, B, f):
    out = []
    for la, xa in A:
        for lb, xb in B:
            out.append((la + lb, f(xa, xb)))
    if len(out) > MAX_ALTS:
        raise Opaque('too many alternatives')
    return out


class Eval:
    """linearises the expression texts of one Fx. G = the table global (its load is the key 'T'); passthru(target) -> (reg, K) | None: the callee returns
    in_reg + K (so `ret#SITE` of a call to it is the argument + K)"""

    def __init__(self, fx, G=None, passthru=None):
        self.fx, self.G, self.passthru = fx, G, passthru or (lambda t: None)
        self.busy = set()
        self.memo = {}      # resolve(): (name, the busy names it can reach) -> alternatives
        self.calls = {e['off']: e for e in fx.events if e['k'] in ('C', 'TAIL')}

    def alts(self, text):
        text = text.strip()
        try:
            toks = [m.group(0).strip() for m in _iter_tokens(text)]
            p = _Parser(toks, self)
            res = p.shift()
            if p.i != len(toks):
                raise Opaque('trailing')
            return res
        except (Opaque, RecursionError):
            return [((), {'?' + text: 1})]

    def resolve(self, name):
        """S115 QTAIL2: memoised. Without it every use of a variable re-expanded its whole definition chain (`q slots g:0x835E4CD8`: 948k
        alts calls for 1,184 asked, past q's 120 s watchdog; `look g:` runs it as a part). The expansion of `name` tests busy-ness only of the
        names it can reach (_reach), so its result is a function of (name, the busy names among them): that is the key. A name on no cycle
        meets no busy name (one would close a cycle through it), so its key is (name, {}) for every caller. QTAIL2 review: a result kept by name
        alone after "no cut met" was wrong when an Opaque (MAX_ALTS) stopped the expansion before its cut: the cut is not met, yet it depends."""
        if name in self.busy:
            return None
        ctx = (name, frozenset(self.busy & self._reach(name)) if self.busy else frozenset())
        got = self.memo.get(ctx)
        if got is not None:
            return got
        out = self._resolve(name)
        if out is not None:
            self.memo[ctx] = out
        return out

    def _texts(self, name):
        """the expression texts resolve(name) reads: its definition, its phi arms, a call result's arguments"""
        fx = self.fx
        if name in fx.defs:
            return [fx.defs[name]]
        if name in fx.phis:
            return [e for _l, e in fx.phis[name]]
        if name.startswith('ret#') and '.' not in name:
            try:
                ev = self.calls.get(int(name[4:], 16))
            except ValueError:
                ev = None
            return list(ev['args'].values()) + ['in_r%d' % i for i in range(3, 11)] if ev and ev.get('args') else (['in_r%d' % i for i in range(3, 11)] if ev else [])
        return []

    def _reach(self, name):
        """every name resolve(name) can come to (identifiers of its texts, transitively), itself included when it is on a cycle"""
        if not hasattr(self, '_reach_memo'):
            self._reach_memo = {}
        got = self._reach_memo.get(name)
        if got is None:
            seen, todo = set(), [name]
            while todo:
                n = todo.pop()
                for t in self._texts(n):
                    try:        # the parser's own tokens (a findall from inside a number such as 0x1Fr3 would read `x1Fr3`); a text that does not tokenise resolves nothing
                        ws = [m.group(2) for m in _iter_tokens(t.strip()) if m.group(2)]
                    except Opaque:
                        ws = []
                    for w in ws:
                        if w not in seen:
                            seen.add(w)
                            todo.append(w)
            got = self._reach_memo[name] = frozenset(seen)
        return got

    def _resolve(self, name):
        fx = self.fx
        self.busy.add(name)
        try:
            if name in fx.defs:
                return self.alts(fx.defs[name])
            if name in fx.phis:
                out = []
                for label, expr in fx.phis[name]:
                    out += [((label,) + l, x) for l, x in self.alts(expr)]
                return out[:MAX_ALTS]
            if name.startswith('ret#') and '.' not in name:
                ev = self.calls.get(int(name[4:], 16))
                pt = self.passthru(ev['target']) if ev and ev.get('target') else None
                if pt:
                    reg, k = pt
                    return _comb(self.alts(ev['args'].get(reg, 'in_' + reg)), [((), {'': k})], l_add)
            return None
        finally:
            self.busy.discard(name)


def _iter_tokens(text):
    pos = 0
    while pos < len(text):
        m = TOK_RE.match(text, pos)
        if not m or m.end() == pos:
            raise Opaque('token at %d' % pos)
        yield m
        pos = m.end()


class _Parser:
    def __init__(self, toks, ev):
        self.t, self.i, self.ev = toks, 0, ev

    def peek(self):
        return self.t[self.i] if self.i < len(self.t) else None

    def take(self, want=None):
        v = self.peek()
        if v is None or (want is not None and v != want):
            raise Opaque('expected %s' % want)
        self.i += 1
        return v

    def shift(self):
        a = self.add()
        while self.peek() == '<<':
            self.take()
            b = self.add()
            a = _comb(a, b, _shl)
        return a

    def add(self):
        a = self.mul()
        while self.peek() in ('+', '-'):
            op = self.take()
            b = self.mul()
            a = _comb(a, b, (lambda x, y: l_add(x, y)) if op == '+' else (lambda x, y: l_add(x, y, -1)))
        return a

    def mul(self):
        a = self.atom()
        while self.peek() == '*':
            self.take()
            b = self.atom()
            a = _comb(a, b, _mul)
        return a

    def atom(self):
        v = self.peek()
        if v is None:
            raise Opaque('end')
        if v == '-':
            self.take()
            return _comb(self.atom(), [((), {})], lambda x, y: l_scale(x, -1))
        if v == '(':
            self.take()
            r = self.shift()
            self.take(')')
            return r
        if v == '[':
            self.take()
            i0 = self.i
            r = self.shift()
            self.take(']')
            if len(r) == 1 and is_const(r[0][1]) and self.ev.G is not None and l_const(r[0][1]) == self.ev.G:
                return [((), {'T': 1})]
            return [((), {'[' + ''.join(self.t[i0:self.i - 1]) + ']': 1})]
        self.take()
        if re.match(r'^(0x[0-9A-Fa-f]+|\d+)$', v):
            return [((), {'': int(v, 0)} if int(v, 0) else {})]
        if re.match(r'^[A-Za-z_]', v):
            if self.peek() == '(':                       # a function-call-like text: opaque as a whole
                raise Opaque('call')
            r = self.ev.resolve(v)
            return r if r is not None else [((), {v: 1})]
        raise Opaque('atom %s' % v)


def _shl(x, y):
    if not is_const(y):
        raise Opaque('shift by a non-constant')
    return l_scale(x, 1 << l_const(y))


def _mul(x, y):
    if is_const(y):
        return l_scale(x, l_const(y))
    if is_const(x):
        return l_scale(y, l_const(x))
    raise Opaque('product')
