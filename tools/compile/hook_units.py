#!/usr/bin/env python3
r"""hook_units (S115 SPLIT-1, docs\research\s115\SPLITPROBE.md section 7): no header of src\ holds a strong definition; each lives in <stem>.hooks.cpp beside it.

A header src\<dir>\<stem>.h keeps its inline helpers, inline state, types and declarations. Its STRONG definitions (one program-wide copy each) move verbatim,
inside their namespace and #if, into src\<dir>\<stem>.hooks.cpp, a unit of the main group (`set(WWE2K14_MAIN_SOURCES ...)` of CMakeLists.txt, compiled with
main.cpp's precompiled header). After that any unit may include the header.

  py -I tools\compile\hook_units.py [--only GLOB ...]           apply (idempotent; rerun after a merge: a new definition is APPENDED to the existing part)
  py -I tools\compile\hook_units.py --check [--only GLOB ...]   exit 1: a strong definition or a refusal left in a header a game unit reaches, or the CMake
                                                                marker block and the *.hooks.cpp files disagree, or a part does not include its header
  py -I tools\compile\hook_units.py --list [HEADER ...]         the table (header, definitions per kind, refusals); with HEADER: what pins it (its own
                                                                definitions, those of its include closure, and which units reach it)
  py -I tools\compile\hook_units.py --restore-check REV         each part's chunks put back at their marks == the header at REV, byte for byte (the relocation
                                                                proof; REV = the commit before the conversion run, no hand edit of the header since)
  py -I tools\compile\hook_units.py --selftest                  tools\compile\hook_units_selftest.py (planted trees)

What moves (namespace scope only):
  M1 a call of an SDK hook macro: REX_HOOK_RAW(name) { ... } / REX_FUNC(name) { ... } (without a body they are declarations and stay), REX_HOOK(a, b),
     REX_STUB*, REX_EXPORT* (with their `;`).
  M2 a call of a hook macro of OURS: a function-like #define of src\ whose body names an SDK hook macro or another such macro (the #define stays).
  M3 with each definition: the contiguous `//` lines directly above it (the hook_original_lint markers live there) and a `REX_EXTERN(sym);` line directly
     above it when nothing else of the header names sym.
  M4 a non-inline, non-template, non-static, non-constexpr function definition (mid-asm functions, extern "C" / JNIEXPORT functions). When its name is
     used anywhere else in src\ (comments aside), its prototype (the text up to the `)` + `;`) stays at the spot.
Refused (listed; --check fails until a person converts them): a hook macro inside a class / function / extern "C" { } block / anonymous namespace, a
definition that does not start or end its own line, an #if / #else that crosses the definition, a body that names a macro the header #undefs further down,
an M4 with default arguments whose prototype must stay, a definition made by a macro that is not a known hook macro, a strong definition in a .inc.

The part: a two-line head comment, `#include "<stem>.h"` (under the header's include route when that is not "always"), then per moved chunk a record line
`//@ hook_units: <anchor> replaces=K wrap=W lines=L`, W re-opened lines (`#if <route && own #if stack>`, `namespace a::b {`), the L lines verbatim, the
closers. The anchor: `mark` (the header's one `// hooks: <stem>.hooks.cpp` line, left by the first removal), `start`, or `after=<sha1-12 of the header
line above>#<occurrence>`; K = the header lines at the anchor the chunk replaces (the mark and the prototypes kept). The CMake block between
`# BEGIN hook units (tools/compile/hook_units.py)` and `# END hook units` lists every part, sorted. Existing part text is never rewritten, except the
managed lines below.

Defining headers (S115 SPLIT-4, tools\compile\inline_defs.py): an inline function the part's closure only DECLARES and calls (d3d_layer.h's
d3d_noring::TakeRecord) has its body in a header main.cpp included later; the part includes that defining header right after its own, one line each:
`#include "<path>"  // hook_units: defines <name> (declared only in <header>)`. Apply writes them for every part (old ones too), --check fails while a
part's lines differ from the rule, --restore-check ignores them.
"""
import argparse
import fnmatch
import hashlib
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cvar_shard as cs  # noqa: E402
import inline_defs as idf  # noqa: E402

CMAKE_BEGIN = '# BEGIN hook units (tools/compile/hook_units.py)'
CMAKE_END = '# END hook units'
NOT_OURS = ('third_party/', 'thirdparty/', 'generated/')   # run_check's closure rule: vendored and generated headers are not judged (S115 SPLIT-4 review)
MARK_RE = re.compile(r'^[ \t]*// hooks: (\S+\.hooks\.cpp)[ \t]*\r?\n?$')
REC_RE = re.compile(r'^//@ hook_units: (\S+) replaces=(\d+) wrap=(\d+) lines=(\d+)( eol=0)?[ \t]*\r?$')
SDK_BODY = ('REX_HOOK_RAW', 'REX_FUNC')                      # a definition only with a body
SDK_DEF = ('REX_HOOK', 'REX_STUB', 'REX_STUB_LOG', 'REX_STUB_RETURN', 'REX_EXPORT', 'REX_EXPORT_STUB', 'REX_EXPORT_STUB_RETURN')
SDK_ALL = SDK_BODY + SDK_DEF
NOT_STRONG = re.compile(r'\b(?:inline|__forceinline|\w*FORCE_?INLINE\w*|static|constexpr|consteval|template|typedef|using|friend|class|struct|enum|union|'
                        r'namespace|concept|requires|thread_local)\b')
EXTERN_LINE = re.compile(r'^[ \t]*REX_EXTERN\(\s*(\w+)\s*\)\s*;[ \t]*(?://.*)?\r?\n?$')
SRC_EXT = ('.h', '.hpp', '.cpp', '.inc', '.inl', '.cc', '.c')


_LEX = re.compile(r'//[^\n]*|/\*.*?(?:\*/|\Z)|(?<![A-Za-z0-9_])R"([^()\\ ]{0,16})\((.*?)(?:\)\1"|\Z)|"(?:[^"\\\n]|\\.)*(?:"|(?=\n)|\Z)|(?<![A-Za-z0-9])\'(?:[^\'\\\n]|\\.)*(?:\'|(?=\n)|\Z)', re.S)


def _blank_match(m):
    s = m.group(0)
    if s.startswith('/'):
        return re.sub(r'[^\r\n]', ' ', s)
    if s.startswith('R'):
        a = 3 + len(m.group(1))
        b = a + len(m.group(2))
        return s[:a] + re.sub(r'[^\r\n]', ' ', s[a:b]) + s[b:]
    q = s[0]
    tail = len(s[1:-1]) - len(s[1:-1].rstrip('\\')) if len(s) > 1 else 0
    closed = len(s) > 1 and s[-1] == q and tail % 2 == 0
    end = len(s) - 1 if closed else len(s)
    return q + re.sub(r'[^\r\n]', ' ', s[1:end]) + s[end:]


def fast_blank(text):
    """cvar_shard.blank's result (comments and literal insides as spaces, offsets and newlines kept) by one regex pass (the per-character loop costs ~30 s
    over every header of src\\)."""
    return _LEX.sub(_blank_match, text)


cs.blank = fast_blank   # cvar_shard's scan (the include walk) in this process too


def _comment_blank(text):
    """the text with only its comments blanked (string literals kept), offsets and newlines kept."""
    return _LEX.sub(lambda m: re.sub(r'[^\r\n]', ' ', m.group(0)) if m.group(0).startswith('/') else m.group(0), text)


_cs_directives = cs.directives


def directives_kept(text, code):
    """cvar_shard.directives with each directive's TEXT read from the text with only comments blanked: a condition keeps its string literals. cvar_shard reads
    the blanked text, so `#if __has_include("mouse_rules/core_sdk.h")` became `__has_include("                      ")`, which clang takes as 0 without a word:
    written into a part's #if it compiled the part away (S115 SPLIT-1 review: the routes of store_watch.h and icall_observe.h). Which lines ARE directives
    is still decided on the blanked text (a `#ifdef` inside a raw-string shader source is no directive)."""
    out, cb = [], None
    for s0, e, d in _cs_directives(text, code):
        if '"' in d or "'" in d:
            cb = _comment_blank(text) if cb is None else cb
            ls = [x.rstrip('\r') for x in cb[s0:e].split('\n')]
            d = ' '.join((x[:-1] if k < len(ls) - 1 and x.endswith('\\') else x).strip() for k, x in enumerate(ls)).lstrip('#').strip()
        out.append((s0, e, d))
    return out


cs.directives = directives_kept   # the routes (cvar_shard's scan_text, the include walk) and cond_map below


def rel_of(root, p):
    return os.path.relpath(p, root).replace('\\', '/')


def part_rel(header_rel):
    return os.path.splitext(header_rel)[0] + '.hooks.cpp'


def sha12(line):
    return hashlib.sha1(line.rstrip('\r\n').encode('utf-8', 'surrogateescape')).hexdigest()[:12]


# ------------------------------------------------------------------------------------------------------------------------------ the tree
class Tree(cs.Tree):
    """cvar_shard's tree; the unit roots without the parts (a part's own include would add its route twice) and, for `plain`, without the main group."""

    def __init__(self, root, roots_filter=None):
        cs.Tree.__init__(self, root)
        self.roots_filter = roots_filter
        self._src = None

    def unit_roots(self):
        out = [(u, c) for u, c in cs.Tree.unit_roots(self) if not u.endswith('.hooks.cpp')]
        return [(u, c) for u, c in out if self.roots_filter(u)] if self.roots_filter else out

    def main_group(self):
        return main_group(self.rd('CMakeLists.txt') or '')

    def resolve(self, includer, target):
        """cvar_shard's resolve, cached per (folder, target): the include walk asks millions of times (each route repeats a header's includes)."""
        cache = self.__dict__.setdefault('_resolved', {})
        k = (os.path.dirname(includer), target)
        if k not in cache:
            cache[k] = cs.Tree.resolve(self, includer, target)
        return cache[k]

    def src_files(self):
        if self._src is None:
            out = []
            for dp, dn, fn in os.walk(os.path.join(self.root, 'src')):
                dn.sort()
                out += [rel_of(self.root, os.path.join(dp, f)) for f in sorted(fn) if f.endswith(SRC_EXT)]
            self._src = out
        return self._src


def main_group(cmake_text):
    """{src/main.cpp} + the paths of `set(WWE2K14_MAIN_SOURCES ...)` (code only)."""
    code = '\n'.join(ln.split('#', 1)[0] for ln in cmake_text.replace('\\', '/').splitlines())
    out = {'src/main.cpp'}
    for m in re.finditer(r'\bset\s*\(\s*WWE2K14_MAIN_SOURCES(?=[\s)])', code):
        depth, i = 1, code.index('(', m.start()) + 1
        start = i
        while i < len(code) and depth:
            depth += {'(': 1, ')': -1}.get(code[i], 0)
            i += 1
        out.update(re.findall(r'(?<![\w/.-])src/[\w/.-]+\.(?:cpp|cc)(?![\w.])', code[start:i]))
    return out


def hook_macros(tree):
    """the names of our function-like #defines (src\\ headers) whose body names an SDK hook macro or another such macro (fixpoint)."""
    defs = {}
    for rel in tree.src_files():
        if not rel.endswith(('.h', '.hpp', '.inc', '.inl')):
            continue
        t = tree.rd(rel) or ''
        if '#' not in t or 'define' not in t:
            continue
        code = cs.blank(t)
        for _s, _e, d in _cs_directives(t, code):   # (blanked: a word inside a string of the body is no hook macro)
            m = re.match(r'define\s+(\w+)\((.*)$', d, re.S)
            if m and not m.group(1).startswith('REX_'):   # (the SDK's own macros are M1; REX_EXTERN is a declaration)
                words = set(re.findall(r'\b[A-Za-z_]\w*\b', m.group(2)))
                if '{' not in m.group(2):
                    words -= set(SDK_BODY)   # REX_FUNC / REX_HOOK_RAW without a body: a declaration
                defs.setdefault(m.group(1), set()).update(words)
    names = set()
    while True:
        new = {n for n, words in defs.items() if n not in names and words & (set(SDK_ALL) | names)}
        if not new:
            return names
        names |= new


# ------------------------------------------------------------------------------------------------------------------------------ one header
class Def:
    def __init__(self, **kw):
        self.__dict__.update(kw)


def cond_map(text, dirs):
    """(conds_at(offset), undefs [(offset, name)], dir_lines [(first line, last line, keyword)]) of one text (cvar_shard.scan_text's stack rule)."""
    import bisect
    changes, stack, undefs, dir_lines = [], [], [], []
    for idx, (s0, e, d) in enumerate(dirs):
        m = re.match(r'(\w+)\s*(.*)$', d, re.S)
        kw, rest = (m.group(1), m.group(2).strip()) if m else ('', '')
        dir_lines.append((text.count('\n', 0, s0), text.count('\n', 0, e), kw))
        if kw in ('if', 'ifdef', 'ifndef'):
            cond = rest if kw == 'if' else ('defined(%s)' % rest if kw == 'ifdef' else '!defined(%s)' % rest)
            if kw == 'ifndef' and idx + 1 < len(dirs) and re.match(r'define\s+%s\b' % re.escape(rest), dirs[idx + 1][2]) and not stack:
                stack.append([[cond], None])
            else:
                stack.append([[cond], cond])
        elif kw in ('elif', 'else') and stack:
            prev = stack[-1][0]
            cond = ' && '.join(['!(%s)' % p for p in prev] + (['(%s)' % rest] if kw == 'elif' else []))
            if kw == 'elif':
                prev.append(rest)
            if stack[-1][1] is not None:
                stack[-1][1] = cond
        elif kw == 'endif' and stack:
            stack.pop()
        elif kw == 'undef':
            undefs.append((s0, rest.split()[0] if rest.split() else ''))
        changes.append((e, tuple(c for c in (x[1] for x in stack) if c)))
    offs = [c[0] for c in changes]

    def conds_at(off):
        i = bisect.bisect_left(offs, off) - 1
        return changes[i][1] if i >= 0 else ()
    return conds_at, undefs, dir_lines


def skip_ws(s, i):
    n = len(s)
    while i < n and s[i] in ' \t\r\n':
        i += 1
    return i


def m4_head(head):
    """(name, params text, pre text, head end offset in `head`) of a function definition head (masked, up to the `{`), or None."""
    h = head.rstrip()
    t = re.sub(r'(?:\s*(?:const|noexcept(?:\s*\([^()]*\))?|override|final))*\s*(?:->[^(){}]*)?$', '', h)
    if not t.endswith(')'):
        return None
    depth, i = 0, len(t) - 1
    while i >= 0:
        depth += {')': 1, '(': -1}.get(t[i], 0)
        if depth == 0:
            break
        i -= 1
    if i < 0:
        return None
    m = re.search(r'([A-Za-z_~][\w:~]*)\s*$', t[:i])
    if not m:
        return None
    return m.group(1), t[i + 1:-1], t[:m.start()], len(t)


def scan_header(text, m2):
    """-> (defs [Def], refusals [(line, why)]) of one header text. Def: kind, name, start, end (offsets), ns, conds, proto_end (M4 head end) or None."""
    code = cs.blank(text)
    dirs = cs.directives(text, code)
    masked = list(code)
    for s0, e, _d in dirs:
        for k in range(s0, e):
            if masked[k] not in '\r\n':
                masked[k] = ' '
    masked = ''.join(masked)
    conds_at, undefs, dir_lines = cond_map(text, dirs)
    hookset = set(SDK_ALL) | set(m2)
    defs, refusals, inner = [], [], []   # inner = (start, end) of brace bodies of items that are not definitions (class / function / lambda / initializer)
    line_of = lambda off: text.count('\n', 0, off)   # noqa: E731
    stack = []
    pos, n = 0, len(masked)
    call = re.compile(r'([A-Za-z_]\w*)\s*\(')
    while True:
        pos = skip_ws(masked, pos)
        if pos >= n:
            break
        c = masked[pos]
        if c == '}':
            if stack:
                stack.pop()
            pos += 1
            continue
        if c == ';':
            pos += 1
            continue
        scope_bad = None
        if any(k == 'externC' for k, _v in stack):
            scope_bad = 'inside an extern "C" { } block'
        elif any(k == 'ns' and v == '' for k, v in stack):
            scope_bad = 'inside an anonymous namespace'
        ns = '::'.join(v for k, v in stack if k == 'ns')
        m = call.match(masked, pos)
        if m and m.group(1) in hookset:
            j = cs.match_paren(masked, m.end() - 1)
            if j < 0:
                refusals.append((line_of(pos) + 1, 'unbalanced call of %s' % m.group(1)))
                break
            k = skip_ws(masked, j)
            body = k < n and masked[k] == '{'
            if body:
                end = cs.match_paren(masked, k)
                if end < 0:
                    refusals.append((line_of(pos) + 1, 'unbalanced body of %s' % m.group(1)))
                    break
                k2 = end
                while k2 < n and masked[k2] in ' \t':
                    k2 += 1
                if k2 < n and masked[k2] == ';':
                    end = k2 + 1
            elif k < n and masked[k] == ';':
                end = k + 1
            else:
                end = j
            is_def = body or m.group(1) not in SDK_BODY
            if is_def:
                name = re.split(r'[,)]', masked[m.end():j])[0].strip()
                d = Def(kind='macro' if m.group(1) in m2 else 'hook', macro=m.group(1), name=name, start=pos, end=end, ns=ns, conds=conds_at(pos),
                        proto_end=None, params='')
                if scope_bad:
                    refusals.append((line_of(pos) + 1, '%s %s %s' % (m.group(1), name, scope_bad)))
                else:
                    defs.append(d)
            pos = end
            continue
        # a generic item: its head runs to the first { ; } at bracket depth 0
        i, depth = pos, 0
        while i < n:
            ch = masked[i]
            if ch in '([':
                depth += 1
            elif ch in ')]':
                depth -= 1
            elif depth <= 0 and ch in '{;}':
                break
            i += 1
        if i >= n:
            break
        if masked[i] != '{':
            pos = i + (1 if masked[i] == ';' else 0)
            continue
        head = masked[pos:i]
        h = ' '.join(head.split())
        nm = re.match(r'^(?:inline\s+)?namespace\b\s*([\w:]*)\s*$', h)
        if nm:
            stack.append(('ns', nm.group(1)))
            pos = i + 1
            continue
        if re.match(r'^extern\s+"\s*"$', h):
            stack.append(('externC', ''))
            pos = i + 1
            continue
        j = cs.match_paren(masked, i)
        if j < 0:   # (an #if / #else pair that opens a brace in each arm, as in the App class): judged only when hook text follows
            if re.search(r'\b(%s)\s*\(' % '|'.join(sorted(hookset, key=len, reverse=True)), masked[pos:]):
                refusals.append((line_of(pos) + 1, 'unbalanced braces (an #if / #else that opens a brace in each arm?): the rest of the header is not judged'))
            break
        fh = None if re.search(r'(?<![=!<>])=(?!=)', re.sub(r'\([^()]*\)', '', re.sub(r'\([^()]*\)', '', h))) else m4_head(head)
        if fh is not None and not NOT_STRONG.search(h) and 'operator' not in h:
            name, params, pre, hend = fh
            if not pre.strip() and '::' not in name:
                refusals.append((line_of(pos) + 1, 'a definition made by a macro that is not a hook macro: %s' % h[:60]))
            elif scope_bad == 'inside an anonymous namespace':
                pass   # internal linkage: not a strong definition
            elif scope_bad:
                refusals.append((line_of(pos) + 1, 'function %s %s' % (name, scope_bad)))
            else:
                defs.append(Def(kind='function', macro='', name=name, start=pos, end=j, ns=ns, conds=conds_at(pos), proto_end=pos + hend, params=params))
            pos = j
            continue
        inner.append((i, j))
        # not a definition: a class / enum / variable with an initializer runs on to its `;`
        k = j
        if fh is None:
            while k < n and masked[k] != ';':
                if masked[k] in '([{':
                    k2 = cs.match_paren(masked, k)
                    if k2 < 0:
                        break
                    k = k2
                    continue
                if masked[k] == '}':
                    break
                k += 1
        pos = k
    for s, e in inner:   # a hook macro inside a class / function body
        for m in re.finditer(r'\b(%s)\s*\(' % '|'.join(sorted(hookset, key=len, reverse=True)), masked[s:e]):
            if m.group(1) in SDK_BODY:
                k = cs.match_paren(masked, s + m.end() - 1)
                if k < 0 or masked[skip_ws(masked, k):skip_ws(masked, k) + 1] != '{':
                    continue   # a REX_FUNC / REX_HOOK_RAW declaration
            refusals.append((line_of(s + m.start()) + 1, '%s inside a class / function body' % m.group(1)))
    # per definition: own line, #if balance, #undef'd macros
    keep = []
    for d in defs:
        ls, le = line_of(d.start), line_of(max(d.start, d.end - 1))
        bol = text.rfind('\n', 0, d.start) + 1
        eol = text.find('\n', d.end)
        eol = len(text) if eol < 0 else eol
        why = None
        if masked[bol:d.start].strip():
            why = 'does not start its own line'
        elif masked[d.end:eol].strip():
            why = 'does not end its own line'
        else:
            dep = 0
            for a, _b, kw in dir_lines:
                if ls <= a <= le:
                    if kw in ('if', 'ifdef', 'ifndef'):
                        dep += 1
                    elif kw == 'endif':
                        dep -= 1
                    elif kw in ('else', 'elif') and dep == 0:
                        dep = -1
                    if dep < 0:
                        why = 'an #if / #else crosses the definition'
                        break
            if why is None and dep != 0:
                why = 'an #if / #else crosses the definition'
        if why is None:
            words = set(re.findall(r'\b[A-Za-z_]\w*\b', masked[d.start:d.end]))
            bad = sorted({nm for off, nm in undefs if off > d.end and nm in words})
            if bad:
                why = 'names %s, which the header #undefs further down' % ', '.join(bad)
        if why:
            refusals.append((ls + 1, '%s %s: %s' % (d.kind, d.name, why)))
        else:
            d.line0, d.line1 = ls, le
            keep.append(d)
    return keep, sorted(refusals), masked


# ------------------------------------------------------------------------------------------------------------------------------ the move
def lines_of(text):
    return text.splitlines(keepends=True)


def name_users(tree, names):
    """{name: set of src files whose code (comments / strings aside) names it as a word}."""
    out = {nm: set() for nm in names}
    if not names:
        return out
    rx = re.compile(r'\b(%s)\b' % '|'.join(re.escape(x) for x in sorted(names, key=len, reverse=True)))
    for rel in tree.src_files():
        t = tree.rd(rel) or ''
        if not rx.search(t):
            continue
        for m in rx.finditer(cs.blank(t)):
            out[m.group(1)].add(rel)
    return out


class Plan:
    def __init__(self, header, part, new_header, part_add, chunks, refusals, defs):
        self.header, self.part, self.new_header, self.part_add, self.chunks, self.refusals, self.defs = header, part, new_header, part_add, chunks, refusals, defs


def plan_header(tree, rel, m2, routes, users):
    """Plan for one header: the new header text and the text appended to (or making) its part. None when nothing moves."""
    text = tree.rd(rel)
    defs, refusals, masked = scan_header(text, m2)
    if not defs:
        return Plan(rel, part_rel(rel), None, '', [], refusals, defs)
    L = lines_of(text)
    eolch = '\r\n' if '\r\n' in text else '\n'
    stem_part = part_rel(rel)
    part_text = tree.rd(stem_part)
    code_lines = lines_of(masked)
    # extents with M3
    ext = []
    for d in defs:
        a, b = d.line0, d.line1
        span_words = set(re.findall(r'\b\w+\b', masked[d.start:d.end]))
        while a > 0:
            ln = L[a - 1]
            s = ln.strip()
            if s.startswith('//') and not MARK_RE.match(ln):
                a -= 1
                continue
            em = EXTERN_LINE.match(ln)
            if em:
                sym = em.group(1)
                other = sum(1 for k, cl in enumerate(code_lines) if k != a - 1 and not (d.line0 <= k <= d.line1) and re.search(r'\b%s\b' % re.escape(sym), cl))
                if other == 0 and sym in span_words:
                    a -= 1
                    continue
            break
        d.ext = (a, b)
        short = d.name.split('::')[-1]
        d.proto = None
        if d.kind == 'function':
            elsewhere = [f for f in users.get(short, ()) if f != rel]
            own = [k for k, cl in enumerate(code_lines) if not (d.line0 <= k <= d.line1) and re.search(r'\b%s\b' % re.escape(short), cl)]
            if elsewhere or own:
                if re.search(r'(?<![=!<>])=(?!=)', re.sub(r'\([^()]*\)', '', d.params)):
                    refusals.append((d.line0 + 1, 'function %s: default arguments, and its prototype must stay (named by %s)' % (d.name, ', '.join((elsewhere + [rel])[:3]))))
                    d.ext = None
                    continue
                head = text[d.start:d.proto_end].rstrip()
                ind = text[text.rfind('\n', 0, d.start) + 1:d.start]
                d.proto = [x + ('' if x.endswith('\n') else eolch) for x in lines_of(ind + head + ';')]
        ext.append(d)
    ext = [d for d in ext if d.ext is not None]
    if not ext:
        return Plan(rel, stem_part, None, '', [], refusals, defs)
    # chunks: extents separated by blank lines only
    chunks = []
    for d in sorted(ext, key=lambda x: x.ext[0]):
        if chunks and all(not L[k].strip() for k in range(chunks[-1]['b'] + 1, d.ext[0])) and chunks[-1]['ns'] == d.ns and chunks[-1]['conds'] == d.conds:
            chunks[-1]['b'] = d.ext[1]
            chunks[-1]['defs'].append(d)
        else:
            chunks.append({'a': d.ext[0], 'b': d.ext[1], 'ns': d.ns, 'conds': d.conds, 'defs': [d]})
    for c in chunks:
        before_blank = c['a'] == 0 or not L[c['a'] - 1].strip()
        if before_blank and c['b'] + 1 < len(L) and not L[c['b'] + 1].strip():
            c['b'] += 1
    has_mark = any(MARK_RE.match(x) for x in L)
    first = part_text is None and not has_mark
    # the new header
    new, reps = [], []
    k = 0
    for ci, c in enumerate(chunks):
        new += L[k:c['a']]
        rep = []
        if ci == 0 and first:
            ind = re.match(r'[ \t]*', L[c['a']]).group(0)
            rep.append('%s// hooks: %s%s' % (ind, os.path.basename(stem_part), eolch))
        for d in c['defs']:
            if d.proto:
                rep += d.proto
        reps.append((len(new), len(rep)))
        new += rep
        k = c['b'] + 1
    new += L[k:]
    # the part text
    route = cs.cond_expr(routes, ()) if routes else ''
    out = []
    if part_text is None:
        out.append('// %s: the strong definitions of %s (hooks, mid-asm and JNI functions), moved here by tools\\compile\\hook_units.py.%s'
                   % (os.path.basename(stem_part), os.path.basename(rel), eolch))
        out.append('// Hooks of %s are written here, not in the header; after the move this file is ordinary source (edit it by hand).%s' % (os.path.basename(rel), eolch))
        if route:
            out.append('#if %s%s' % (route, eolch))
        out.append('#include "%s"%s' % (os.path.basename(rel), eolch))
        if route:
            out.append('#endif%s' % eolch)
    elif not part_text.endswith('\n'):
        out.append(eolch)
    for ci, c in enumerate(chunks):
        p, kk = reps[ci]
        if ci == 0 and first:
            anchor = 'mark'
        elif p == 0:
            anchor = 'start'
        else:
            h = sha12(new[p - 1])
            occ = sum(1 for x in new[:p] if sha12(x) == h)
            anchor = 'after=%s#%d' % (h, occ)
        body = L[c['a']:c['b'] + 1]
        noeol = not body[-1].endswith('\n')
        if noeol:
            body = body[:-1] + [body[-1] + eolch]
        cond = cs.cond_expr(routes or {()}, c['conds'])
        wrap = (['#if %s%s' % (cond, eolch)] if cond else []) + (['namespace %s {%s' % (c['ns'], eolch)] if c['ns'] else [])
        close = (['}  // namespace %s%s' % (c['ns'], eolch)] if c['ns'] else []) + (['#endif%s' % eolch] if cond else [])
        out.append(eolch)
        out.append('//@ hook_units: %s replaces=%d wrap=%d lines=%d%s%s' % (anchor, kk, len(wrap), len(body), ' eol=0' if noeol else '', eolch))
        out += wrap + body + close
    return Plan(rel, stem_part, ''.join(new), ''.join(out), chunks, refusals, defs)


def restore(header_text, part_text):
    """the header with the part's chunks put back at their anchors (None, why) when an anchor is missing."""
    H = lines_of(header_text)
    P = lines_of(part_text)
    recs = []
    i = 0
    while i < len(P):
        m = REC_RE.match(P[i].rstrip('\n'))
        if not m:
            i += 1
            continue
        anchor, kk, w, ln, noeol = m.group(1), int(m.group(2)), int(m.group(3)), int(m.group(4)), bool(m.group(5))
        body = P[i + 1 + w:i + 1 + w + ln]
        if noeol and body:
            body[-1] = body[-1].rstrip('\r\n')
        if anchor == 'mark':
            ps = [k for k, x in enumerate(H) if MARK_RE.match(x)]
            if len(ps) != 1:
                return None, 'the header holds %d mark lines' % len(ps)
            p = ps[0]
        elif anchor == 'start':
            p = 0
        else:
            am = re.match(r'after=([0-9a-f]{12})#(\d+)$', anchor)
            hits = [k for k, x in enumerate(H) if sha12(x) == am.group(1)] if am else []
            if not am or len(hits) < int(am.group(2)):
                return None, 'anchor %s not found' % anchor
            p = hits[int(am.group(2)) - 1] + 1
        recs.append((p, kk, body))
        i += 1 + w + ln
    for p, kk, body in sorted(recs, key=lambda r: r[0], reverse=True):
        H[p:p + kk] = body
    return ''.join(H), None


def write(root, rel, text):
    with open(os.path.join(root, rel), 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
        f.write(text)


def cmake_parts(cm):
    """(list of part paths inside the marker block, (start, end) offsets of the block's inside) or (None, None)."""
    a = cm.find(CMAKE_BEGIN)
    if a < 0:
        return None, None
    s = cm.find('\n', a) + 1
    e = cm.find(CMAKE_END, s)
    if e < 0:
        return None, None
    e = cm.rfind('\n', 0, e) + 1
    return [x.strip() for x in cm[s:e].splitlines() if x.strip() and not x.strip().startswith('#')], (s, e)


def disk_parts(tree):
    return sorted(f for f in tree.src_files() if f.endswith('.hooks.cpp'))


def update_cmake(tree):
    cm = tree.rd('CMakeLists.txt') or ''
    have, span = cmake_parts(cm)
    if have is None:
        return False
    a = cm.find(CMAKE_BEGIN)
    ind = cm[cm.rfind('\n', 0, a) + 1:a]
    eolch = '\r\n' if '\r\n' in cm else '\n'
    body = ''.join('%s%s%s' % (ind, p, eolch) for p in disk_parts(tree))
    if cm[span[0]:span[1]] != body:
        write(tree.root, 'CMakeLists.txt', cm[:span[0]] + body + cm[span[1]:])
    return True


# ------------------------------------------------------------------------------------------------------------------------------ modes
def selected(rel, only):
    return not only or any(fnmatch.fnmatch(rel, g) or fnmatch.fnmatch(os.path.basename(rel), g) for g in only)


def headers_reached(tree, reach):
    return sorted(h for h in reach if h.startswith('src/') and h.endswith(('.h', '.hpp', '.inc', '.inl')))


def main_reach(tree):
    """{header: routes} of the headers a unit of the MAIN GROUP reaches (main.cpp today): the headers whose strong definitions are compiled there. A header
    only plain units reach is that unit's own text (front_end.cpp's FrontEnd member parts): not moved. With the routes: apply writes them into a part's #if
    (--check and --list read only WHICH headers are reached: `reached`)."""
    mg = tree.main_group()
    return Tree(tree.root, roots_filter=lambda u: u in mg).reach()


def files_reached(tree, roots):
    """the files the units `roots` reach by #include (the units included), every #if branch taken: the keys of cvar_shard.Tree.reach() without its routes,
    on `tree`'s own scan / resolve caches. S115 HOOKCHECK: reach() walks every distinct (header, route) pair, about 15 million over the main group's include
    graph (265 of the 293 s of one profiled --check); a walk of the files visits each file once."""
    seen, work = set(), list(roots)
    while work:
        f = work.pop()
        if f in seen:
            continue
        seen.add(f)
        for target, _c in tree.scan(f)[0]:
            r = tree.resolve(f, target)
            if r and r not in seen:
                work.append(r)
    return seen


def reached(tree):
    """(the files a unit of the main group reaches, the files a plain unit reaches): files_reached over Tree.unit_roots (the parts left out), one tree."""
    mg = tree.main_group()
    units = [u for u, _c in tree.unit_roots()]
    return files_reached(tree, [u for u in units if u in mg]), files_reached(tree, [u for u in units if u not in mg])


def plans(tree, only, reach=None):
    """reach: {header: routes} of the main group; main_reach when None (apply). --check passes {header: {()}}: it writes no part, so it needs no route."""
    reach = main_reach(tree) if reach is None else reach
    m2 = hook_macros(tree)
    hs = [h for h in headers_reached(tree, reach) if selected(h, only)]
    scans = {}
    names = set()
    for h in hs:
        defs, refs, _m = scan_header(tree.rd(h) or '', m2)
        scans[h] = (defs, refs)
        names |= {d.name.split('::')[-1] for d in defs if d.kind == 'function'}
    users = name_users(tree, names)
    out = []
    for h in hs:
        defs, refs = scans[h]
        if h.endswith(('.inc', '.inl')):
            if defs:
                out.append(Plan(h, '', None, '', [], [(d.line0 + 1, '%s %s: a strong definition in a %s (its parent decides the unit)' % (d.kind, d.name, h.rsplit('.', 1)[1])) for d in defs] + refs, defs))
            elif refs:
                out.append(Plan(h, '', None, '', [], refs, []))
            continue
        if not defs and not refs:
            continue
        out.append(plan_header(tree, h, m2, reach.get(h, {()}), users))
    return out, reach, m2


def def_includes(tree, say, write_it):
    """inline_defs over every part on disk: the managed `#include "<definer>"` lines each part must carry. write_it: rewrite the parts whose lines differ
    (apply); else report them (--check). -> the number of parts that differ (or were rewritten) + the names it could not place."""
    ix = idf.Index(sys.modules[__name__], tree)
    bad = 0
    for x in disk_parts(tree):
        h = x[:-len('.hooks.cpp')] + '.h'
        text = tree.rd(x) or ''
        wanted, notes = idf.needed(sys.modules[__name__], tree, ix, x, h)
        for q, why in notes:
            say('%s %s: %s %s' % ('NOTE' if write_it else 'FAIL', x, q, why))
            bad += 0 if write_it else 1
        eolch = '\r\n' if '\r\n' in text else '\n'
        lines = idf.include_lines(x, wanted, eolch)
        if [ln.rstrip('\r\n') for ln in lines] == idf.managed_lines(text):
            continue
        bad += 1
        if write_it:
            new = idf.with_lines(text, os.path.basename(h), lines)
            if new is None:
                say('NOTE %s: no `#include "%s"` line to put its defining headers after' % (x, os.path.basename(h)))
                continue
            write(tree.root, x, new)
            say('defining headers: %s <- %s' % (x, ', '.join(sorted({w[0] for w in wanted})) or '(none: lines removed)'))
        else:
            say('FAIL %s: its defining-header lines differ from the rule (want %s; run `py -I tools\\compile\\hook_units.py`)'
                % (x, ', '.join(sorted({w[0] for w in wanted})) or 'none'))
    return bad


def run_apply(root, only, say=print):
    tree = Tree(root)
    cm = tree.rd('CMakeLists.txt') or ''
    if cmake_parts(cm)[0] is None:
        say('hook_units: CMakeLists.txt has no `%s` ... `%s` block inside set(WWE2K14_MAIN_SOURCES ...) (step T adds it): nothing written' % (CMAKE_BEGIN, CMAKE_END))
        return 2
    ps, reach, _m2 = plans(tree, only)
    moved = files = 0
    for p in ps:
        for ln, why in p.refusals:
            say('REFUSED %s:%d  %s' % (p.header, ln, why))
        if p.new_header is None:
            continue
        old_part = tree.rd(p.part)
        write(root, p.header, p.new_header)
        write(root, p.part, (old_part or '') + p.part_add)
        n = sum(len(c['defs']) for c in p.chunks)
        moved += n
        files += 1
        say('moved %3d definition(s): %s -> %s%s' % (n, p.header, p.part, ' (appended)' if old_part is not None else ''))
    tree._src = None
    update_cmake(tree)
    def_includes(Tree(root), say, True)   # (a fresh tree: the headers and parts were just rewritten)
    refused = sum(len(p.refusals) for p in ps)
    say('hook_units: %d definition(s) moved from %d header(s); %d refused' % (moved, files, refused))
    return 1 if refused else 0


def run_check(root, only, say=print):
    tree = Tree(root)
    main_files, plain = reached(tree)   # (one tree and its caches for every pass: S115 HOOKCHECK)
    ps, reach, m2 = plans(tree, only, {f: {()} for f in main_files})
    bad = 0
    for p in ps:
        for d in p.defs:
            if p.new_header is not None and any(d in c['defs'] for c in p.chunks):
                say('FAIL %s:%d  %s %s: a strong definition in a header (run `py -I tools\\compile\\hook_units.py`)' % (p.header, d.line0 + 1, d.kind, d.name))
                bad += 1
        for ln, why in p.refusals:
            say('FAIL %s:%d  refused: %s' % (p.header, ln, why))
            bad += 1
    mg = tree.main_group()
    for p in ps:
        if p.defs and p.header in plain:
            say('FAIL %s: holds %d strong definition(s) and a plain unit (not of the main group) includes it' % (p.header, len(p.defs)))
            bad += 1
    cm = tree.rd('CMakeLists.txt') or ''
    listed, _span = cmake_parts(cm)
    disk = disk_parts(tree)
    # S115 SPLIT-2 review B: a part is a unit too and compiles its header's whole include closure. A header there that still holds a strong definition is
    # compiled twice (main.cpp + the part): a duplicate symbol at the link (crowd_wide.h's mid-asm functions through nf/frustum_cull.hooks.cpp), or two
    # copies of one hook. Judged over every part whatever --only says (the header at fault is usually of a later family); one_definition_lint judges hooks only.
    held = {}
    for x in disk:
        for h in sorted(closure(tree, x)):
            if h == x or not h.endswith(('.h', '.hpp', '.inc', '.inl')) or h.startswith(NOT_OURS):
                continue   # (S115 SPLIT-4: a vendored / generated header's linkage is its own macros' business, e.g. diag_jpeg.h's
                           # STB_IMAGE_WRITE_STATIC makes stb_image_write.h's functions static: no strong definition. Our headers outside
                           # src\ stay judged: probes\probe_api.h sits in 27 parts' closures. The text scan cannot expand a linkage macro;
                           # judging the part's preprocessed text instead would need no path rule at all.)
            if h not in held:
                held[h] = len(scan_header(tree.rd(h) or '', m2)[0])
            if held[h]:
                say('FAIL %s: holds %d strong definition(s) and the part %s includes it (compiled twice: convert %s first)' % (h, held[h], x, h))
                bad += 1
    if listed is None:
        if disk:
            say('FAIL CMakeLists.txt has no hook-units marker block but %d part(s) exist' % len(disk))
            bad += 1
    elif sorted(listed) != disk:
        for x in sorted(set(listed) - set(disk)):
            say('FAIL CMakeLists.txt lists %s, which does not exist' % x)
        for x in sorted(set(disk) - set(listed)):
            say('FAIL %s is not in the CMake hook-units block (run the tool)' % x)
        bad += 1
    for x in disk:
        h = x[:-len('.hooks.cpp')] + '.h'
        if not re.search(r'^\s*#\s*include\s+"%s"' % re.escape(os.path.basename(h)), tree.rd(x) or '', re.M):
            say('FAIL %s does not include %s' % (x, os.path.basename(h)))
            bad += 1
        if listed is not None and x not in mg:
            say('FAIL %s is not a unit of set(WWE2K14_MAIN_SOURCES ...)' % x)
            bad += 1
    bad += def_includes(tree, say, False)
    say('hook_units --check: %s (%d header(s) judged, %d part(s))' % ('PASS' if not bad else 'FAIL, %d finding(s)' % bad,
                                                                    len([h for h in headers_reached(tree, reach) if selected(h, only)]), len(disk)))
    return 1 if bad else 0


def closure(tree, rel):
    """the files `rel` reaches by #include (itself included), every condition taken; cached on the tree."""
    cache = tree.__dict__.setdefault('_closure', {})
    if rel in cache:
        return cache[rel]
    seen, work = set(), [rel]
    while work:
        f = work.pop()
        if f in seen:
            continue
        seen.add(f)
        for target, _c in tree.scan(f)[0]:
            r = tree.resolve(f, target)
            if r and r not in seen:
                work.append(r)
    cache[rel] = seen
    return seen


def run_list(root, heads, say=print):
    tree = Tree(root)
    reach = reached(tree)[0]   # (which headers the main group reaches; --list prints no route)
    m2 = hook_macros(tree)
    rows = []
    for h in headers_reached(tree, reach):
        defs, refs, _m = scan_header(tree.rd(h) or '', m2)
        if defs or refs:
            rows.append((h, defs, refs))
    by = {h: (d, r) for h, d, r in rows}
    if not heads:
        say('%-58s %5s %5s %5s %7s' % ('header', 'hook', 'macro', 'func', 'refused'))
        for h, d, r in rows:
            say('%-58s %5d %5d %5d %7d' % (h, sum(x.kind == 'hook' for x in d), sum(x.kind == 'macro' for x in d), sum(x.kind == 'function' for x in d), len(r)))
        say('hook_units --list: %d strong definition(s) in %d header(s), %d refused; hook macros of ours: %s'
            % (sum(len(d) for _h, d, _r in rows), sum(1 for _h, d, _r in rows if d), sum(len(r) for _h, _d, r in rows), ', '.join(sorted(m2)) or '-'))
        return 0
    mg = tree.main_group()
    units = [u for u, _c in tree.unit_roots()]
    for h in heads:
        h = h.replace('\\', '/')
        if h not in reach and not os.path.isfile(os.path.join(root, h)):
            say('%s: no such header' % h)
            continue
        say('== %s' % h)
        for f in [h] + sorted(closure(tree, h) - {h}):
            d, r = by.get(f, ([], []))
            for x in d:
                say('  %s:%d  %s %s' % (f, x.line0 + 1, x.kind, x.name))
            for ln, why in r:
                say('  %s:%d  refused: %s' % (f, ln, why))
        reachers = [u for u in units if h in closure(tree, u)]
        say('  reached by %d unit(s): %d of the main group, %d plain%s' % (len(reachers), sum(u in mg for u in reachers), sum(u not in mg for u in reachers),
                                                                        (' (' + ', '.join(u for u in reachers if u not in mg)[:300] + ')') if any(u not in mg for u in reachers) else ''))
    return 0


def git_show(root, rev, rel):
    r = subprocess.run(['git', '-C', root, 'show', '%s:%s' % (rev, rel)], capture_output=True)
    return r.stdout.decode('utf-8', 'surrogateescape') if r.returncode == 0 else None


def run_restore_check(root, rev, only, say=print):
    tree = Tree(root)
    bad = n = 0
    for part in disk_parts(tree):
        h = part[:-len('.hooks.cpp')] + '.h'
        if not selected(h, only):
            continue
        base = git_show(root, rev, h)
        if base is None:
            say('FAIL %s: not in %s' % (h, rev))
            bad += 1
            continue
        now = idf.strip_managed(tree.rd(part) or '')
        old = git_show(root, rev, part)
        old = idf.strip_managed(old) if old is not None else None   # (the defining-header lines are not relocated text)
        if old is not None:   # converted before REV: only the chunks appended since are this run's relocation
            # (S115 SPLIT-2: `git show` gives the LF blob, the work tree may hold CRLF through core.autocrlf: compare line endings aside)
            old, now = old.replace('\r\n', '\n'), now.replace('\r\n', '\n')
            if not now.startswith(old):
                say('FAIL %s: its text at %s is not a prefix of today\'s (a hand edit: restore-check judges a run against the commit before it)' % (part, rev))
                bad += 1
                continue
            now = now[len(old):]
            if not any(REC_RE.match(x.rstrip('\n')) for x in lines_of(now)):
                continue
        got, why = restore(tree.rd(h) or '', now)
        n += 1
        # (line endings aside: `git show` gives the blob, the work tree may hold CRLF through core.autocrlf)
        base = base.replace('\r\n', '\n')
        got = got.replace('\r\n', '\n') if got is not None else None
        if got != base:
            bad += 1
            if why:
                say('FAIL %s: %s' % (h, why))
            else:
                a, b = lines_of(base), lines_of(got)
                k = next((i for i in range(min(len(a), len(b))) if a[i] != b[i]), min(len(a), len(b)))
                say('FAIL %s: restored text differs from %s at line %d: %r / %r' % (h, rev, k + 1, a[k][:80] if k < len(a) else '<end>', b[k][:80] if k < len(b) else '<end>'))
    say('hook_units --restore-check %s: %s (%d header(s) restored)' % (rev, 'FAIL, %d' % bad if bad else 'PASS' if n else 'FAIL: no part was converted since %s' % rev, n))
    return 1 if bad or not n else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default=os.path.dirname(os.path.dirname(HERE)))
    ap.add_argument('--only', nargs='+', default=[], metavar='GLOB')
    g = ap.add_mutually_exclusive_group()
    g.add_argument('--check', action='store_true')
    g.add_argument('--list', nargs='*', default=None, metavar='HEADER')
    g.add_argument('--restore-check', metavar='REV')
    g.add_argument('--selftest', action='store_true')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    if a.selftest:
        import hook_units_selftest
        return hook_units_selftest.main()
    if a.check:
        return run_check(root, a.only)
    if a.list is not None:
        return run_list(root, a.list)
    if a.restore_check:
        return run_restore_check(root, a.restore_check, a.only)
    return run_apply(root, a.only)


if __name__ == '__main__':
    sys.exit(main())
