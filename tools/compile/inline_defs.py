r"""inline_defs (S115 SPLIT-4): the defining headers a hook part must include for the inline functions its closure only DECLARES.

Why (S115 SPLIT-3 review, layer 0 did not link): d3d_layer.h only declares `inline bool d3d_noring::TakeRecord(...)` (defined in d3d_noring.h) and calls it;
d3d_noring.h only declares the four `owner_timing::` inlines (defined in owner_timing.h). Those forward declarations break include cycles. main.cpp used to
include the defining headers later, so every caller had a body; a part (`<stem>.hooks.cpp`) includes only its own header, clang only warns
(-Wundefined-inline) and emits an external reference nothing defines: an undefined symbol at the link. The fix is on the PART side (the declaring header keeps
its forward declarations): the part includes each defining header after its own, which reproduces main.cpp's context for that body. Once every header is
converted those defining headers hold no strong definition, so including them is safe.

The rule (text only, namespace aware):
  - an ITEM is an `inline` function at namespace scope (not a template, not inside a class / function body): a DECLARATION (`...);`) or a DEFINITION (`...) {`),
    named by its qualified name (the namespaces around it + its own qualifiers);
  - for a part P of header H: C = closure(H); a name declared in C and defined in no file of C is NEEDED when its short name is called (`name(`) in the code of
    C or of P more often than C declares it; each needed name's defining header(s) (src\ .h / .hpp holding its definition) join C with their closures, to a
    fixpoint;
  - the part gets, right after its `#include "<stem>.h"` line, one line per defining header:
        #include "<path relative to the part>"  // hook_units: defines <name> (declared only in <header>)
    written and checked by tools\compile\hook_units.py (apply / --check), stripped by its --restore-check.
A needed name defined nowhere, or in several headers, is listed (`notes`): the part is left as it is for that name and hook_units --check names it.
game_syntax parses every part with -Werror=undefined-inline (PART_DIAG): the compiler's own judgement of the same rule.
"""
import os
import re

DEFS_RE = re.compile(r'^#include "([^"]+)"  // hook_units: defines (\S+) \(declared only in (\S+)\)[ \t]*\r?\n?$')
_DIRECTIVE_LINE = re.compile(r'^[ \t]*#(?:[^\n]*\\\r?\n)*[^\n]*', re.M)
_NS_HEAD = re.compile(r'^(?:inline\s+)?namespace\b\s*([\w:]*)\s*$')
_EXTERN_C = re.compile(r'^extern\s+"\s*"$')
_CALL = re.compile(r'\b([A-Za-z_]\w*)\s*\(')


def strip_managed(text):
    """the part text without the lines this module writes."""
    return ''.join(ln for ln in text.splitlines(keepends=True) if not DEFS_RE.match(ln))


def managed_lines(text):
    return [ln.rstrip('\r\n') for ln in text.splitlines(keepends=True) if DEFS_RE.match(ln)]


def _masked(hu, text):
    code = hu.fast_blank(text)
    return _DIRECTIVE_LINE.sub(lambda m: re.sub(r'[^\r\n]', ' ', m.group(0)), code)


def _fn_item(hu, head):
    """(qualified-name tail, is a candidate) of a namespace-scope head that is an inline non-template function, else None."""
    h = ' '.join(head.split())
    if not re.search(r'\binline\b', h) or re.search(r'\btemplate\b|\boperator\b|\bfriend\b', h):
        return None
    if re.search(r'(?<![=!<>])=(?!=)', re.sub(r'\([^()]*\)', '', re.sub(r'\([^()]*\)', '', h))):
        return None   # a variable with an initializer
    fh = hu.m4_head(head)
    if fh is None:
        return None
    name, _params, pre, _end = fh
    if not re.search(r'\binline\b', pre):
        return None
    return name


def scan_items(hu, text):
    """-> (decls {qname: count}, defs set(qname), calls {short: count}, masked) of one file text."""
    m = _masked(hu, text)
    n = len(m)
    decls, defs = {}, set()
    stack = []
    i = head_start = 0
    while i < n:
        ch = m[i]
        if ch == '(':
            j = hu.cs.match_paren(m, i)
            if j < 0:
                break
            i = j
            continue
        if ch == ';':
            if all(k == 'ns' or k == 'x' for k, _v in stack):
                nm = _fn_item(hu, m[head_start:i])
                if nm:
                    q = '::'.join([v for k, v in stack if k == 'ns' and v] + [nm.lstrip(':')])
                    decls[q] = decls.get(q, 0) + 1
            head_start = i + 1
            i += 1
            continue
        if ch == '}':
            if stack:
                stack.pop()
            head_start = i + 1
            i += 1
            continue
        if ch == '{':
            head = m[head_start:i]
            h = ' '.join(head.split())
            nm_ = _NS_HEAD.match(h)
            if nm_:
                stack.append(('ns', nm_.group(1)))
                head_start = i + 1
                i += 1
                continue
            if _EXTERN_C.match(h):
                stack.append(('x', ''))
                head_start = i + 1
                i += 1
                continue
            j = hu.cs.match_paren(m, i)
            if j < 0:
                break
            if all(k == 'ns' or k == 'x' for k, _v in stack):
                nm = _fn_item(hu, head)
                if nm:
                    defs.add('::'.join([v for k, v in stack if k == 'ns' and v] + [nm.lstrip(':')]))
            i = j
            head_start = j
            continue
        i += 1
    calls = {}
    for c in _CALL.finditer(m):
        calls[c.group(1)] = calls.get(c.group(1), 0) + 1
    return decls, defs, calls, m


class Index:
    """the items of every src\\ file of a tree (cached per file) and the defining headers of each qualified name."""

    def __init__(self, hu, tree):
        self.hu, self.tree = hu, tree
        self._items = {}
        self._def_index = None

    def items(self, rel, text=None):
        if text is not None:
            return scan_items(self.hu, text)
        if rel not in self._items:
            self._items[rel] = scan_items(self.hu, self.tree.rd(rel) or '')
        return self._items[rel]

    def definers(self, q):
        if self._def_index is None:
            idx = {}
            for rel in self.tree.src_files():
                if not rel.endswith(('.h', '.hpp')):
                    continue
                t = self.tree.rd(rel) or ''
                if 'inline' not in t:
                    continue
                for d in self.items(rel)[1]:
                    idx.setdefault(d, set()).add(rel)
            self._def_index = idx
        return sorted(self._def_index.get(q, ()))


def needed(hu, tree, index, part, header):
    """-> (wanted [(definer, qname, declared in)], notes [(qname, why)]) for one part."""
    ptext = strip_managed(tree.rd(part) or '')
    _pd, pdefs, pcalls, _m = index.items(part, ptext)
    C = set(hu.closure(tree, header))
    wanted, notes, done = [], [], set()
    while True:
        decl_in, decl_n, defined, calls = {}, {}, set(pdefs), dict(pcalls)
        for f in sorted(C):
            if not f.endswith(('.h', '.hpp', '.inl', '.inc')):
                continue
            dd, df, cl, _m = index.items(f)
            for q, k in dd.items():
                decl_in.setdefault(q, f)
                decl_n[q] = decl_n.get(q, 0) + k
            defined |= df
            for w, k in cl.items():
                calls[w] = calls.get(w, 0) + k
        new = []
        for q in sorted(decl_in):
            if q in defined or q in done:
                continue
            short = q.split('::')[-1]
            if calls.get(short, 0) <= decl_n[q]:
                continue   # declared, never called
            done.add(q)
            ds = [d for d in index.definers(q) if d not in C]
            if not ds:
                notes.append((q, 'declared only in %s, called, and defined in no src header' % decl_in[q]))
                continue
            if len(ds) > 1:
                notes.append((q, 'declared only in %s and defined in several headers: %s' % (decl_in[q], ', '.join(ds))))
                continue
            new.append((ds[0], q, decl_in[q]))
        if not new:
            return wanted, notes
        for d, q, f in new:
            if d not in C:
                C |= set(hu.closure(tree, d))
            wanted.append((d, q, f))


def include_lines(part, wanted, eolch='\n'):
    """the managed lines for `wanted` (one per defining header: its first name), paths relative to the part's folder."""
    out, seen = [], set()
    for d, q, f in wanted:
        if d in seen:
            continue
        seen.add(d)
        rel = os.path.relpath(d, os.path.dirname(part)).replace('\\', '/')
        out.append('#include "%s"  // hook_units: defines %s (declared only in %s)%s' % (rel, q, os.path.basename(f), eolch))
    return out


def with_lines(part_text, header_base, lines):
    """the part text with its managed lines replaced by `lines`, put right after its own `#include "<stem>.h"` line. None when that line is missing."""
    L = [ln for ln in part_text.splitlines(keepends=True) if not DEFS_RE.match(ln)]
    own = re.compile(r'^\s*#\s*include\s+"%s"' % re.escape(header_base))
    k = next((i for i, ln in enumerate(L) if own.match(ln)), None)
    if k is None:
        return None
    return ''.join(L[:k + 1] + lines + L[k + 1:])
