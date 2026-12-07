r"""qincl_names: the names a unit loses with the headers it stops reaching (`q incl whatif`; S115 QINCL, from HUBSPLIT's scratch b5.py).

A name is declared by a file when a namespace-scope declaration at column 0 names it (a #define, class / struct / enum / union, a REXCVAR_DECLARE /
REXCVAR_DEFINE_*, a function / variable, a `using X =` alias) or it opens `namespace X {` (kept as `X::`, matched by a use `X::`). Names shorter than 4
characters, keywords and the shared namespaces (COMMON) are not names. A unit LOSES name N when some header it no longer reaches declares N, no file it
still reaches declares N, and a file it still reaches (its own text or its remaining closure; comments and string contents blanked) uses the word N.
A text scan: an upper bound on the uses (a member or local of the same spelling counts), blind to a forward declaration that hides an incomplete use.
"""
import re

COMMON = {'wwe2k14', 'rdr', 'rex', 'std', 'rdr_scene', 'live', 'detail', 'perf', 'cvar', 'fmt', 'kernel', 'internal', 'impl'}
IDENT = re.compile(r'[A-Za-z_]\w*')
DECL = [
    re.compile(r'^#\s*define\s+(\w+)', re.M),
    re.compile(r'^(?:class|struct|enum(?:\s+class)?|union)\s+(\w+)\s*(?:final\s*)?[:{;]', re.M),
    re.compile(r'\bREXCVAR_(?:DECLARE|DEFINE_\w+)\s*\(\s*(?:[\w:]+\s*,\s*)?(\w+)'),
    re.compile(r'^(?:template\s*<[^>]*>\s*)?(?:(?:inline|static|constexpr|extern|const|unsigned|thread_local)\s+)*[\w:<>]+[\s\*&]+(\w+)\s*(?:\(|=|\{|;|\[)', re.M),
    re.compile(r'^using\s+(\w+)\s*=', re.M),
]
NSDECL = re.compile(r'\bnamespace\s+([\w:]+)\s*\{')
NSUSE = re.compile(r'\b(\w+)::')
KW = {'return', 'if', 'else', 'for', 'while', 'switch', 'case', 'default', 'const', 'int', 'bool', 'void', 'auto', 'operator', 'sizeof',
      'static_assert', 'noexcept', 'true', 'false', 'nullptr', 'main', 'new', 'delete', 'char', 'float', 'double'}
STRONG = re.compile(r'(NS:|g_|k[A-Z]|[A-Z][A-Z0-9_]{4,}$)')


def strip_comments(t):
    t = re.sub(r'/\*.*?\*/', ' ', t, flags=re.S)
    t = re.sub(r'//[^\n]*', '', t)
    return re.sub(r'"(?:\\.|[^"\\\n])*"', '""', t)


def decl_names(text):
    t = strip_comments(text)
    names = set()
    for rx in DECL:
        for m in rx.finditer(t):
            n = m.group(1).split('::')[-1]
            if len(n) >= 4 and n not in KW and n not in COMMON:
                names.add(n)
    for m in NSDECL.finditer(t):
        names |= {'NS:' + p for p in m.group(1).split('::') if p not in COMMON}
    return names


def used_words(text):
    t = strip_comments(text)
    return set(IDENT.findall(t)) | {'NS:' + n for n in NSUSE.findall(t)}


def show(name):
    return name[3:] + '::' if name.startswith('NS:') else name


class Index:
    """declared / used names per file, read once (texts from the graph's source: the working tree or the commit)"""

    def __init__(self, source):
        self.source = source
        self._d, self._u = {}, {}

    def prefetch(self, rels):
        need = [r for r in rels if r not in self._d]
        if need:
            for r, t in self.source.texts(need).items():
                self._d[r], self._u[r] = decl_names(t), used_words(t)
            for r in need:
                self._d.setdefault(r, set())
                self._u.setdefault(r, set())

    def decl(self, r):
        self.prefetch([r])
        return self._d[r]

    def used(self, r):
        self.prefetch([r])
        return self._u[r]


def lost(before, after, unit, index):
    """(headers unit no longer reaches, {name: (sorted lost headers declaring it, sorted still-reached files using it)})"""
    b, a = before.closure(unit), after.closure(unit)
    gone = b - a
    if not gone:
        return set(), {}
    index.prefetch(sorted(b | a))
    have = set()
    for f in a:
        have |= index.decl(f)
    want = {}
    for x in sorted(gone):
        for n in index.decl(x) - have:
            want.setdefault(n, set()).add(x)
    hits = {}
    for f in sorted(a):
        for n in index.used(f) & want.keys():
            hits.setdefault(n, set()).add(f)
    return gone, {n: (sorted(want[n]), sorted(fs)) for n, fs in hits.items()}


def order(names):
    """qualified / global / macro names first (b5's 'strong'), then by name"""
    return sorted(names, key=lambda n: (0 if STRONG.match(n) else 1, n.lower()))
