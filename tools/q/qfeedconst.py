"""qfeedconst: the constant table of `q feed`, keyed by SCOPE (S111 CONSTNS).

The old table keyed every constant by its bare name, first file wins, so `mgr::kMgrGlobal` (crowd_mgr_reader.h, 0x836F4DC0) read as the weapon
rows header's `kMgrGlobal` (0x837635B4). Now:
  - every constant is recorded with its enclosing namespace / struct / class scope (brace-depth tracker over the comment-stripped text) and
    stored under its QUALIFIED name (`mgr::kMgrGlobal`, nested scopes joined with ::);
  - it is also stored under its bare name ONLY when every definition of that bare name has the same value; a conflicting bare name is dropped
    (unresolved is honest, a wrong address is not).
`Consts` is a dict (qualified + agreed bare names), so plain users (qfeed.eval_int / parse_addr) work unchanged. A use site resolves through
`Consts.view(file, namespace)`: a dict whose lookups apply the site's own scope: qualified name (exact in the enclosing namespaces, then a
unique suffix match), or an unqualified name: this file's constant in the enclosing namespaces, any enclosing-namespace constant, this file's
constant of that name, then the agreed bare name.
"""
import re
from collections import defaultdict

SCOPE_RE = re.compile(r'\b(namespace|struct|class|union)\s+((?:\w+::)*\w+)?\s*(?:final\s*)?(?::[^{;]*)?\{')
TOKEN_RE = re.compile(r'[{}]|\b(?:namespace|struct|class|union)\s+(?:(?:\w+::)*\w+)?\s*(?:final\s*)?(?::[^{;]*)?\{')


ALIAS_RE = re.compile(r'\bnamespace\s+(\w+)\s*=\s*((?:\w+::)*\w+)\s*;')


def scope_marks(text):
    """-> [(offset, scope string at that offset)] after every brace of `text`; the scope = enclosing namespace / struct / class names joined by ::"""
    stack, marks, pos = [], [(0, '')], 0
    for m in TOKEN_RE.finditer(text):
        t = m.group(0)
        if t == '}':
            if stack:
                stack.pop()
        elif t == '{':
            stack.append('')
        else:
            sm = SCOPE_RE.match(t)
            stack.append((sm.group(2) or '') if sm else '')
        marks.append((m.end(), '::'.join(s for s in stack if s)))
    return marks


def scope_at(marks, off):
    lo, hi = 0, len(marks) - 1
    while lo < hi:
        mid = (lo + hi + 1) // 2
        if marks[mid][0] <= off:
            lo = mid
        else:
            hi = mid - 1
    return marks[lo][1]


def scope_lines(code):
    """code = the stripped lines of one file -> the scope at the START of every line (a use site's enclosing namespace)"""
    text = '\n'.join(code)
    marks = scope_marks(text)
    out, off = [], 0
    for ln in code:
        out.append(scope_at(marks, off))
        off += len(ln) + 1
    return out


def prefixes(ns):
    """'a::b' -> ['a::b', 'a', ''] (innermost first)"""
    parts = ns.split('::') if ns else []
    return ['::'.join(parts[:n]) for n in range(len(parts), -1, -1)]


def qual(ns, name):
    return ns + '::' + name if ns else name


class Consts(dict):
    """qualified names (and agreed bare names) -> value; `.view(file, ns)` resolves a name from a use site"""

    def __init__(self, entries):
        """entries = [(file, scope, name, value)]"""
        super().__init__()
        byq, byb = defaultdict(set), defaultdict(set)
        fileq = defaultdict(lambda: defaultdict(set))
        self.suffix = defaultdict(set)
        for f, ns, name, v in entries:
            q = qual(ns, name)
            byq[q].add(v)
            byb[name].add(v)
            fileq[f][q].add(v)
            parts = q.split('::')
            for k in range(1, len(parts)):
                self.suffix['::'.join(parts[k:])].add(v)
        self.qual = {q: next(iter(vs)) for q, vs in byq.items() if len(vs) == 1}
        self.fileq = {f: {q: next(iter(vs)) for q, vs in d.items() if len(vs) == 1} for f, d in fileq.items()}
        self.bare = {n: next(iter(vs)) for n, vs in byb.items() if len(vs) == 1}
        self.dropped = sorted(n for n, vs in byb.items() if len(vs) > 1)
        for q, v in self.qual.items():
            if '::' in q:
                self[q] = v
        self.update(self.bare)

    def lookup(self, name, f='', ns='', aliases=None):
        """the value of `name` used in file f inside namespace ns, or None (unknown or conflicting); aliases = the `namespace x = a::b;` in force"""
        fq = self.fileq.get(f, {})
        if '::' in name:
            head, _s, rest = name.partition('::')
            if aliases and head in aliases:
                name = aliases[head] + '::' + rest
            for p in prefixes(ns):
                q = qual(p, name)
                if q in self.qual:
                    return self.qual[q]
            vs = self.suffix.get(name)
            if vs and len(vs) == 1:
                return next(iter(vs))
            return self.qual.get(name)
        for src in (fq, self.qual):
            for p in prefixes(ns):
                q = qual(p, name)
                if q in src:
                    return src[q]
        for q, v in fq.items():
            if q == name or q.endswith('::' + name):
                return v
        return self.bare.get(name)

    def view(self, f='', ns='', aliases=None):
        return View(self, f, ns, aliases)


class View(dict):
    """a Consts seen from one use site: `n in view` / `view[n]` resolve in the site's file and namespace"""

    def __init__(self, base, f, ns, aliases=None):
        super().__init__()
        self.base, self.f, self.ns, self.aliases = base, f, ns, aliases

    def __contains__(self, n):
        return self.base.lookup(n, self.f, self.ns, self.aliases) is not None

    def __getitem__(self, n):
        v = self.base.lookup(n, self.f, self.ns, self.aliases)
        if v is None:
            raise KeyError(n)
        return v

    def get(self, n, d=None):
        v = self.base.lookup(n, self.f, self.ns, self.aliases)
        return d if v is None else v


class ByLine:
    """the views of one file, one per source line (the scope the line sits in); `at(j)` -> View"""

    def __init__(self, consts, rel, code):
        self.consts, self.rel, self.ns = consts, rel, scope_lines(code)
        self.alias_defs = [(i, m.group(1), m.group(2)) for i, ln in enumerate(code) for m in ALIAS_RE.finditer(ln)]
        self.cache = {}

    def at(self, j):
        """the view of line j: its namespace, and the `namespace x = a::b;` lines at or above it (a later one re-binds the name)"""
        ns = self.ns[j] if 0 <= j < len(self.ns) else ''
        n = sum(1 for d in self.alias_defs if d[0] <= j)
        v = self.cache.get((ns, n))
        if v is None:
            v = self.cache[(ns, n)] = self.consts.view(self.rel, ns, {a: t for _i, a, t in self.alias_defs[:n]})
        return v


def at_line(consts, j):
    """consts may be a plain dict (selftests), a Consts, or a ByLine"""
    return consts.at(j) if isinstance(consts, ByLine) else consts
