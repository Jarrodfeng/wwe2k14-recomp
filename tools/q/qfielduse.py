r"""qfielduse (S111 STRUCTWIDE2): which g: struct an offset constant is used on, read from the USES of the constant in our code (evidence E5 of qfieldstructs.py).

A use is `base + kOff` or `Name(base, kOff ...)` in a function body of src\. The base expression is followed back to a guest global, never guessed:
    * `Read32(kG)` / `U32(kG)` / `mem.u32(kG)` / `load_and_swap<uint32_t>(Guest(kG))` (a read of the word AT a global address, kG a named constant or a 0x83xxxxxx
      literal) = the struct that global points at: root g:G (the same text the game's field index uses). A bare `kG` is the global's own address, not a struct: unknown.
    * a local `x`: every `x = EXPR` / `T x = EXPR` of the function body, each followed the same way (a ternary's 0 / nullptr branch is ignored);
    * a call `Name(...)` of a function of ours that is the only one of that name: the expressions of its `return` statements;
    * a parameter: every call site of the function (it must be the only one of its name) passes an expression that follows the same way; one caller that does
      not resolve, or none, leaves it unknown; depth 4.
    * anything else (a member `a.b`, an index, `Read32(x + kField)`: a pointer loaded out of another struct) is unknown.
use_evidence() -> {id(group): (Counter(root -> uses), unknown uses)}; qfieldstructs.build resolves a group with exactly ONE root and lists a group whose uses
disagree (split per base is not possible: the table is keyed by the bare constant name) as unresolved, with the counts.
"""
import collections
import re

MAX_DEPTH = 4
DEREF = re.compile(r'^(?:U32|u32|Rd|rd|R32|r32|Read|Read32|ReadGuestU32|Word|Load|load_and_swap|LoadGuest|GuestWord|GuestU32)$')
WRAP = re.compile(r'^(?:Guest|GuestPtr|reinterpret_cast|static_cast)$')
CAST_FN = re.compile(r'^(?:u?int(?:8|16|32|64)_t|unsigned|int|size_t|uint32_t)$')
TOK = re.compile(r'\b((?:\w+::)*k[A-Z0-9_]\w*)\b')
NOT_DECL = {'return', 'else', 'case', 'co_return', 'throw', 'new', 'delete', 'and', 'or', 'not', 'sizeof', 'if', 'while'}
G_LO, G_HI = 0x83000000, 0x83FFFFFF


def tail_of(name):
    return re.sub(r'\(.*$', '', name or '').strip().split('::')[-1]


def match_close(text, i, op='(', cl=')'):
    """index of the bracket closing the one at text[i], or -1"""
    d = 0
    for j in range(i, len(text)):
        c = text[j]
        if c == op:
            d += 1
        elif c == cl:
            d -= 1
            if d == 0:
                return j
    return -1


def match_open(text, i, op='(', cl=')'):
    """index of the bracket opening the one closing at text[i], or -1"""
    d = 0
    for j in range(i, -1, -1):
        c = text[j]
        if c == cl:
            d += 1
        elif c == op:
            d -= 1
            if d == 0:
                return j
    return -1


def split_args(s):
    out, d, cur = [], 0, []
    for c in s:
        if c in '([{':
            d += 1
        elif c in ')]}':
            d -= 1
        if c == ',' and d == 0:
            out.append(''.join(cur).strip())
            cur = []
        else:
            cur.append(c)
    if ''.join(cur).strip() or out:
        out.append(''.join(cur).strip())
    return out


def atom_before(text, p):
    """the operand that ends just before text[p] (spaces skipped): an identifier / member chain, a call, or a parenthesised expression -> (atom text, start) or None"""
    while p > 0 and text[p - 1] in ' \t\r\n':
        p -= 1
    if p == 0:
        return None
    if text[p - 1] == ')':
        o = match_open(text, p - 1)
        if o < 0:
            return None
        m = re.search(r'(?:[\w:]+(?:\.|->))*[\w:]+(?:<[^<>()]*>)?\s*$', text[:o])
        st = m.start() if m and not m.group(0).strip() == '' else o
        if m and re.fullmatch(r'(?:if|while|for|switch|return)\s*', m.group(0)):
            st = o
        return text[st:p], st
    m = re.search(r'(?:[\w:]+(?:\.|->))*[\w:]+$', text[:p])
    if m:
        return m.group(0), m.start()
    return None


class Ctx:
    """the code the resolver reads: code {file: stripped lines}, raw {file: text}, fns [(file, name, start, end)], addr(text, file, ns) -> guest address or None,
    ns_of(file, line) -> the namespace scope text at that line"""

    def __init__(self, code, raw, fns, addr, ns_of):
        self.code, self.raw, self.addr, self.ns_of = code, raw, addr, ns_of
        self.fns = fns
        self.by_tail = collections.defaultdict(list)
        self.by_file = collections.defaultdict(list)
        for f in fns:
            self.by_tail[tail_of(f[1])].append(f)
            self.by_file[f[0]].append(f)
        self._text, self._sites, self._memo, self._incl, self._owned = {}, {}, {}, {}, {}
        self.by_base = collections.defaultdict(list)
        for f in raw:
            self.by_base[f.rsplit('/', 1)[-1]].append(f)

    def includes(self, file):
        """the basenames of the headers a file includes, three levels deep"""
        if file not in self._incl:
            seen, front = set(), [file]
            for _ in range(3):
                nxt = []
                for f in front:
                    for b in re.findall(r'#\s*include\s+"([^"]+)"', self.raw.get(f, '')):
                        b = b.rsplit('/', 1)[-1]
                        if b not in seen:
                            seen.add(b)
                            nxt.extend(self.by_base.get(b, ()))
                front = nxt
            self._incl[file] = seen
        return self._incl[file]

    def pick(self, tail, qual, member, file, caller):
        """the ONE function of ours a call `qual::tail(` / `x.tail(` in `file` (inside function `caller`) names, else None: the only one of its name; else one named by
        the qualifier; else one in the file, a header it includes and a namespace the caller sits in"""
        defs = self.by_tail.get(tail, [])
        if len(defs) == 1:
            return defs[0]
        if qual and not member:
            q = [d for d in defs if d[1].rsplit('::', 1)[0] == qual or d[1].rsplit('::', 1)[0].endswith('::' + qual)]
            if len(q) == 1:
                return q[0]
            defs = q or defs
        vis = [d for d in defs if d[0] == file or d[0].rsplit('/', 1)[-1] in self.includes(file)]
        if len(vis) > 1 and caller is not None and not member:
            ns = [d for d in vis if caller[1].startswith(d[1].rsplit('::', 1)[0] + '::')]
            vis = ns or vis
        if len(vis) > 1:
            same = [d for d in vis if d[0] == file]
            vis = same or vis
        return vis[0] if len(vis) == 1 else None

    def owned_sites(self, fn):
        """-> [(file, line, args)] the call sites that name this function of ours (qfielduse.pick)"""
        k = (fn[0], fn[1], fn[2])
        if k not in self._owned:
            out = []
            for file, line, args, qual, member in self.sites(tail_of(fn[1])):
                if self.pick(tail_of(fn[1]), qual, member, file, self.fn_at(file, line)) == fn:
                    out.append((file, line, args))
            self._owned[k] = out
        return self._owned[k]

    def text(self, file):
        if file not in self._text:
            self._text[file] = '\n'.join(self.code.get(file) or [])
        return self._text[file]

    def body(self, fn):
        lines = self.code.get(fn[0]) or []
        return '\n'.join(lines[max(fn[2] - 1, 0):fn[3]])

    def fn_at(self, file, line):
        best = None
        for f in self.by_file.get(file, ()):
            if f[2] <= line <= f[3] and (best is None or f[3] - f[2] < best[3] - best[2]):
                best = f
        return best

    def params(self, fn):
        lines = self.code.get(fn[0]) or []
        t = '\n'.join(lines[max(fn[2] - 1, 0):min(fn[3], fn[2] + 8)])
        m = re.search(r'\b' + re.escape(tail_of(fn[1])) + r'\s*\(', t)
        if not m:
            return []
        c = match_close(t, m.end() - 1)
        if c < 0:
            return []
        out = []
        for a in split_args(t[m.end():c]):
            a = a.split('=')[0].strip()
            mm = re.search(r'(\w+)\s*$', a)
            out.append(mm.group(1) if mm else '')
        return out

    def sites(self, tail):
        """-> [(file, line, [arg text], qualifier, member call)] the call sites of a function called `tail` (declarations / definitions skipped)"""
        if tail in self._sites:
            return self._sites[tail]
        out = []
        pat = re.compile(r'(?<![\w])((?:\w+::)*)' + re.escape(tail) + r'\s*(?:<[^<>()]*>)?\s*\(')
        for file, raw in self.raw.items():
            if tail not in raw:
                continue
            t = self.text(file)
            for m in pat.finditer(t):
                pre = t[:m.start()].rstrip()
                w = re.search(r'(\w+)$', pre)
                if w and w.group(1) not in NOT_DECL:        # `uint32_t Name(` is a declaration / definition, not a call
                    continue
                if pre.endswith('~'):
                    continue
                c = match_close(t, m.end() - 1)
                if c < 0:
                    continue
                qual = m.group(1).rstrip(':')
                member = pre.endswith('.') or pre.endswith('->')
                out.append((file, t.count('\n', 0, m.start()) + 1, split_args(t[m.end():c]), qual, member))
        self._sites[tail] = out
        return out

    # ------------------------------------------------------------------------------------------------------------ resolution
    def resolve(self, expr, fn, depth=0, seen=()):
        """-> set of tokens: 'g:XXXXXXXX' roots, '0' (a null branch), '?' (unknown). Resolved = roots present and no '?'"""
        e = (expr or '').strip()
        if depth > MAX_DEPTH or not e:
            return {'?'}
        for _ in range(4):                                  # outer parentheses and casts
            if e.startswith('(') and match_close(e, 0) == len(e) - 1:
                e = e[1:-1].strip()
                continue
            m = re.fullmatch(r'(?:static_cast|reinterpret_cast)\s*<[^<>]*>\s*\((.*)\)', e, re.S)
            if m:
                e = m.group(1).strip()
                continue
            m = re.fullmatch(r'\(\s*(?:u?int\w*|unsigned)\s*\)\s*(.*)', e, re.S)
            if m:
                e = m.group(1).strip()
                continue
            m = re.fullmatch(r'(\w+)\s*\((.*)\)', e, re.S)
            if m and CAST_FN.match(m.group(1)) and match_close(e, e.index('(')) == len(e) - 1:
                e = m.group(2).strip()
                continue
            break
        if e in ('0', '0u', '0U', 'nullptr', 'NULL', 'false'):
            return {'0'}
        q = self._top(e, '?')
        if q > 0:
            c = self._top(e[q + 1:], ':')
            if c >= 0:
                return self.resolve(e[q + 1:q + 1 + c], fn, depth, seen) | self.resolve(e[q + 2 + c:], fn, depth, seen)
            return {'?'}
        if re.fullmatch(r'[A-Za-z_]\w*', e):
            return self._ident(e, fn, depth, seen)
        m = re.fullmatch(r'([\w:.>\-]+?)\s*(?:<[^<>()]*>)?\s*\((.*)\)', e, re.S)
        if m and match_close(e, e.index('(', len(m.group(1)))) == len(e) - 1:
            tl = re.split(r'::|\.|->', m.group(1))[-1]
            args = split_args(m.group(2))
            if DEREF.match(tl) and args:
                a = args[0].strip()
                for _ in range(3):
                    mm = re.fullmatch(r'(?:[\w:]+::)?(\w+)\s*(?:<[^<>()]*>)?\s*\((.*)\)', a, re.S)
                    if mm and WRAP.match(mm.group(1)):
                        a = split_args(mm.group(2))[0].strip()
                    else:
                        break
                v = self.addr(a, fn[0], self.ns_of(fn[0], fn[2]))
                return {'g:%08X' % v} if v is not None else {'?'}
            d = None if WRAP.match(tl) else self.pick(tl, '::'.join(re.split(r'::', m.group(1))[:-1]) if '.' not in m.group(1) and '->' not in m.group(1) else '',
                                                      '.' in m.group(1) or '->' in m.group(1), fn[0], fn)
            if d is not None:
                key = ('ret', d[0], d[1], d[2])
                if key in seen:
                    return {'?'}
                rets = re.findall(r'\breturn\b\s*([^;]+);', self.body(d))
                if not rets:
                    return {'?'}
                out = set()
                for r in rets:
                    out |= self.resolve(r, d, depth + 1, seen + (key,))
                return out
        return {'?'}

    @staticmethod
    def _top(e, ch):
        d = 0
        for i, c in enumerate(e):
            if c in '([{':
                d += 1
            elif c in ')]}':
                d -= 1
            elif c == ch and d == 0:
                if ch == '?' and (e[i + 1:i + 2] == '?'):
                    continue
                return i
        return -1

    def _ident(self, name, fn, depth, seen):
        key = ('id', fn[0], fn[1], fn[2], name)
        if key in seen:
            return {'?'}
        mk = (key, depth)
        if mk in self._memo:
            return self._memo[mk]
        seen = seen + (key,)
        body = self.body(fn)
        out, found = set(), False
        for m in re.finditer(r'(?<![\w.>])' + re.escape(name) + r'\s*=(?!=)', body):
            found = True
            out |= self.resolve(self._init(body, m.end()), fn, depth + 1, seen)
        ps = self.params(fn)
        if name in ps:
            found = True
            sites = self.owned_sites(fn)
            if not sites:
                out.add('?')
            i = ps.index(name)
            for file, line, args in sites:
                caller = self.fn_at(file, line)
                if caller is None or i >= len(args):
                    out.add('?')
                    continue
                out |= self.resolve(args[i], caller, depth + 1, seen)
        if not found:
            out.add('?')
        self._memo[mk] = out
        return out

    @staticmethod
    def _init(body, i):
        """the initialiser expression that starts at body[i]: up to a top-level `;` / `,` or the unbalanced `)`"""
        d = 0
        for j in range(i, len(body)):
            c = body[j]
            if c in '([{':
                d += 1
            elif c in ')]}':
                d -= 1
                if d < 0:
                    return body[i:j]
            elif c in ';,' and d == 0:
                return body[i:j]
        return body[i:]


def extra_fns(root, raw, known_files):
    """-> [(file, name, start, end)] of the functions of the src files the ours store has no function rows for (most top-level headers: mouse_menu.h), found by the
    text brace scan q ours outline uses (qsym.Src)"""
    import qsym
    out = []
    for rel, text in raw.items():
        if rel in known_files or not rel.endswith(('.h', '.cpp', '.inc')):
            continue
        try:
            for sp in qsym.Src(root, rel, text).spans:
                if sp['kind'] == 'func' and sp.get('name'):
                    out.append((rel, sp['qual'] or sp['name'], sp['start'], sp['end']))
        except Exception:     # noqa: BLE001 - a file the scan cannot read adds no functions
            continue
    return out


def extra_fns_of(root, known_files):
    """extra_fns over the src files of a checkout, read here (qfieldjoin.our_fields: the ours store's functions plus these)"""
    import os
    import qfieldstructs
    raw = {}
    for p in qfieldstructs.src_files(root):
        with open(p, encoding='utf-8', errors='replace') as fh:
            raw[os.path.relpath(p, root).replace('\\', '/')] = fh.read()
    return extra_fns(root, raw, known_files)


def ok_roots(res):
    """the roots of a resolution when it is complete (a root and no unknown), else empty"""
    if '?' in res:
        return set()
    return {t for t in res if t.startswith('g:')}


def base_of(text, start, end):
    """the base expression of the constant at text[start:end]: `base + kX` or `Name(base, kX` -> (atom) else None"""
    pre = text[:start].rstrip()
    if pre.endswith('+') and not pre.endswith('++'):
        a = atom_before(text, len(pre) - 1)
        return a[0] if a else None
    if pre.endswith(','):
        a = atom_before(text, len(pre) - 1)
        if a and text[:a[1]].rstrip().endswith('('):
            return a[0]
    return None


def use_evidence(ctx, groups, wanted, includes_of):
    """-> {id(group): (Counter(root -> uses), unknown uses)} for the groups in `wanted` (a set of id(group)); a use counts for the ONE group of that bare name that is in
    scope in the function's file (its own file, or a file that includes its header)"""
    allg = collections.defaultdict(list)
    for g in groups:
        if id(g) in wanted:
            for n in g['members']:
                allg[n].append(g)
    names = sorted(allg)
    out = {id(g): (collections.Counter(), [0]) for g in groups if id(g) in wanted}
    if not names:
        return {k: (c, u[0]) for k, (c, u) in out.items()}
    pre = re.compile(r'\b(?:' + '|'.join(re.escape(n) for n in names) + r')\b')
    import os
    for file, items in ctx.by_file.items():
        raw = ctx.raw.get(file)
        if not raw or not pre.search(raw):
            continue
        incl = includes_of(raw)
        text_lines = ctx.code.get(file) or []
        for fn in items:
            body = ctx.body(fn)
            if not pre.search(body):
                continue
            for m in TOK.finditer(body):
                bare = m.group(1).split('::')[-1]
                cands = [g for g in allg.get(bare, ()) if g['file'] == file or os.path.basename(g['file']) in incl]
                if len(cands) != 1:
                    continue
                g = cands[0]
                b = base_of(body, m.start(), m.end())
                cnt, unk = out[id(g)]
                if b is None:
                    unk[0] += 1
                    continue
                roots = ok_roots(ctx.resolve(b, fn))
                if len(roots) == 1 or roots:
                    for r in roots:
                        cnt[r] += 1
                else:
                    unk[0] += 1
    return {k: (c, u[0]) for k, (c, u) in out.items()}
