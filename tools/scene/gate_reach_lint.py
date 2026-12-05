#!/usr/bin/env python3
r"""S112 GATELINT: a gate that one build variant reads must have a reporter compiled into that same variant.

  py -I tools\scene\gate_reach_lint.py [--root DIR] [--verbose]
  py -I tools\scene\gate_reach_lint.py --selftest

Why: the crowd skin skip (P2c, --wwe2k14_rdr_crowd_skip_skin) asked crowd_skip::g_gate (src\scene_live\crowd_skip_core.h Gate) in both builds, but
the gate's only reporter (the binder: src\renderer_adapter\binder\bind.inc, `g_gate.Report`) is reached only through renderer_adapter\live.cpp, a unit
of tools\scene\keep_stream_sources.txt. The player (stream-free) build drops that unit, so its gate never opened and the optimisation died silently
(lanes CPUGPUFIT / CROWDSKIP, docs\research\s112).

The shape it covers (found in src, S112): a namespace-scope global `inline T g_name;` whose struct T (defined in src, or in a header it includes) has a
REPORTER method, a non-const member function named Report* (a `Report(...) const` prints a census: a read), and that some code reports into (at least
one `g_name.Report*(` site, or `&g_name` kept as a pointer, anywhere in src). On the S112 tree: crowd_skip::g_gate, card_thin::g_gate,
member_thin::g_gate, member_thin::g_stamp, d3::g_gate / g_cgate / g_rgate / g_wgate (d3_arena.h), lzx_probe::g_corpus (`--verbose` prints the list).
Not covered: Report* types only their own methods call (decode_probe's Corpus, sampling_profiler, slow_frame, perf_hint), and gates with no
Report* method (particle_lite's Gate, caw_portrait's TickGate, replay_fx_skip's SkipGate, shot_policy's WriteGate, gsf_latch's Latcher): those are
written and read through the same calls in one file, so they cannot split across the variants this way.

What it does (reads the tree, compiles nothing, runs nothing):
  1. the variants: STREAM = CMakeLists.txt's `set(WWE2K14_SOURCES ...)` units (+ `target_sources(wwe2k14 PRIVATE src/...)`); PLAYER = STREAM minus
     tools\scene\keep_stream_sources.txt plus tools\scene\keep_stream_off_sources.txt (what CMakeLists.txt does with WWE2K14_KEEP_STREAM OFF).
  2. each variant's files: the quoted-#include closure of its units (and src\pch_units.h, force-included), resolved against the including file's
     folder, then src\. A `#if WWE2K14_STREAM()` branch is followed only in STREAM, a `#if !WWE2K14_STREAM()` branch only in PLAYER (#else flips).
  3. each covered gate's sites in each variant (comments and string literals blanked; branches of the other variant left out): a REPORT site is
     `NAME.Report*(` / `NAME->Report*(` (the type's reporter methods) or `&NAME`; any other use of the name is a READ. A name resolves by C++ lookup: qualified
     (`a::b::g_gate`, namespace aliases followed) = the gate whose namespace ends with the qualifier; unqualified = the gate of the innermost
     enclosing namespace that holds one (so d3_arena's / particle_lite's own g_gate never count for crowd_skip's).
  4. FAIL: a variant holds a READ of a gate and no REPORT of it. A gate on tools\scene\gate_reach_known_open.txt (`<gate> <variant> <reason>`) is
     printed as KNOWN OPEN instead; a listed pair that no longer fails FAILS (remove the line).
--selftest: planted trees in a temp folder: the reporter only in a dropped unit's .inc must FAIL; the same with a reporter in a kept unit must PASS;
that kept reporter inside `#if WWE2K14_STREAM()` must FAIL; a same-named gate of another namespace reported in a kept unit must not hide the FAIL.
Exit 0 = clean, 1 = a finding, 2 = could not run. 0 game runs."""
import argparse
import os
import posixpath
import re
import shutil
import sys
import tempfile

CODE_EXT = ('.h', '.hpp', '.inc', '.cpp', '.cc')
STREAM_LIST = 'tools/scene/keep_stream_sources.txt'
OFF_LIST = 'tools/scene/keep_stream_off_sources.txt'
KNOWN = 'tools/scene/gate_reach_known_open.txt'
FORCED = ('src/pch_units.h',)
VARIANTS = ('STREAM', 'PLAYER')
REPORTER = re.compile(r'^Report\w*$')
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*"([^"]+)"')
DIRECTIVE = re.compile(r'^[ \t]*#[ \t]*(if|ifdef|ifndef|elif|else|endif)\b(.*)$')
GLOBAL = re.compile(r'^[ \t]*inline[ \t]+(?:static[ \t]+)?([A-Za-z_][\w:]*)[ \t]+(g_\w+)[ \t]*(?:\{[^;]*\})?[ \t]*;', re.M)
NS_TOKEN = re.compile(r'\bnamespace\s+([A-Za-z_][\w:]*)?\s*\{|\{|\}')
ALIAS = re.compile(r'\bnamespace\s+(\w+)\s*=\s*(?:::)?([\w:]+)\s*;')


# ----------------------------------------------------------------------------------------------------------------------------- reading
def read(root, rel):
    try:
        with open(os.path.join(root, rel), encoding='utf-8', errors='replace') as f:
            return f.read()
    except OSError:
        return None


def list_lines(text):
    return [ln.split('#', 1)[0].strip().replace('\\', '/') for ln in (text or '').splitlines() if ln.split('#', 1)[0].strip()]


def blank(text):
    """The text with comments removed and string / char literals emptied; every newline kept (line numbers hold)."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if c == '/' and i + 1 < n and text[i + 1] == '/':
            j = text.find('\n', i)
            i = n if j < 0 else j
        elif c == '/' and i + 1 < n and text[i + 1] == '*':
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append('\n' * text.count('\n', i, j))
            i = j
        elif c == 'R' and text.startswith('R"', i) and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == '_')):
            k = text.find('(', i + 2)
            end = text.find(')' + text[i + 2:k] + '"', k) if k >= 0 else -1
            j = n if end < 0 else end + len(text[i + 2:k]) + 2
            out.append('""' + '\n' * text.count('\n', i, j))
            i = j
        elif c in '"\'':
            j = i + 1
            while j < n and text[j] != c and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            out.append(c + c)
            i = j + 1
        else:
            j = i
            while j < n and text[j] not in '/"\'R':
                j += 1
            if j == i:
                j = i + 1
            out.append(text[i:j])
            i = j
    return ''.join(out)


def active_mask(lines, variant):
    """[bool] per line: compiled in `variant` as far as the stream switch decides (other #if conditions count as compiled)."""
    keep = variant == 'STREAM'
    stack, mask = [], []   # entry: None = not a stream condition, else [on_now, taken_so_far]
    for ln in lines:
        m = DIRECTIVE.match(ln)
        if m:
            d, cond = m.group(1), re.sub(r'\s|//.*|/\*.*', '', m.group(2))
            if d in ('if', 'ifdef', 'ifndef'):
                s = re.fullmatch(r'(!?)(?:WWE2K14_STREAM\(\)|WWE2K14_KEEP_STREAM|defined\(?WWE2K14_KEEP_STREAM\)?)', cond) if d == 'if' else None
                if s:
                    on = keep if not s.group(1) else not keep
                    stack.append([on, on])
                else:
                    stack.append(None)
            elif d in ('else', 'elif') and stack and stack[-1] is not None:
                e = stack[-1]
                e[0] = not e[1]
                e[1] = e[1] or e[0]
            elif d == 'endif' and stack:
                stack.pop()
            mask.append(False)
            continue
        mask.append(all(e is None or e[0] for e in stack))
    return mask


class Tree:
    def __init__(self, root):
        self.root = root
        self.files = []
        for top in ('src',):
            for dp, dn, fn in os.walk(os.path.join(root, top)):
                dn.sort()
                for f in sorted(fn):
                    if f.endswith(CODE_EXT):
                        self.files.append(os.path.relpath(os.path.join(dp, f), root).replace('\\', '/'))
        self.fileset = set(self.files)
        self._raw, self._blank, self._mask, self._inc = {}, {}, {}, {}

    def raw(self, p):
        if p not in self._raw:
            self._raw[p] = read(self.root, p) or ''
        return self._raw[p]

    def blanked(self, p):
        if p not in self._blank:
            self._blank[p] = blank(self.raw(p))
        return self._blank[p]

    def mask(self, p, variant):
        k = (p, variant)
        if k not in self._mask:
            self._mask[k] = active_mask(self.raw(p).splitlines(), variant)
        return self._mask[k]

    def includes(self, p, variant):
        """The quoted includes of p compiled in `variant` (an #include is not a mask directive: its mask entry is its branch state)."""
        k = (p, variant)
        if k not in self._inc:
            out, d, mask = [], posixpath.dirname(p), self.mask(p, variant)
            for i, ln in enumerate(self.raw(p).splitlines()):
                m = INCLUDE.match(ln)
                if not m or (i < len(mask) and not mask[i]):
                    continue
                inc = m.group(1).replace('\\', '/')
                for base in (d, 'src', ''):
                    c = posixpath.normpath(posixpath.join(base, inc))
                    if c in self.fileset:
                        out.append(c)
                        break
            self._inc[k] = out
        return self._inc[k]

    def closure(self, units, variant):
        seen, todo = set(), [u for u in list(units) + list(FORCED) if u in self.fileset]
        while todo:
            p = todo.pop()
            if p in seen:
                continue
            seen.add(p)
            todo.extend(self.includes(p, variant))
        return seen


# ----------------------------------------------------------------------------------------------------------------------------- the variants
def variant_units(root):
    """{variant: set of src units}, or raises ValueError (could not run)."""
    cm = read(root, 'CMakeLists.txt')
    if cm is None:
        raise ValueError('CMakeLists.txt not found under %s' % root)
    m = re.search(r'set\(\s*WWE2K14_SOURCES\b(.*?)\)', re.sub(r'#[^\n]*', '', cm), re.S)
    if not m:
        raise ValueError('CMakeLists.txt has no set(WWE2K14_SOURCES ...) block')
    base = set(re.findall(r'(src/[\w/.\-]+\.(?:cpp|cc|c))\b', m.group(1)))
    for t in re.findall(r'target_sources\(\s*wwe2k14\s+PRIVATE\s+([^)]*)\)', cm):
        base |= set(re.findall(r'(src/[\w/.\-]+\.(?:cpp|cc|c))\b', t))
    stream_only = read(root, STREAM_LIST)
    if stream_only is None:
        raise ValueError('%s not found' % STREAM_LIST)
    drop = {x for x in list_lines(stream_only) if x.startswith('src/')}
    add = {x for x in list_lines(read(root, OFF_LIST)) if x.startswith('src/')}
    return {'STREAM': base, 'PLAYER': (base - drop) | add}, drop


# ----------------------------------------------------------------------------------------------------------------------------- the gates
def namespaces_at(btext):
    """[(offset, namespace path tuple)] change points: the namespace in force from each offset on."""
    stack, points = [], [(0, ())]
    for m in NS_TOKEN.finditer(btext):
        tok = m.group(0)
        if tok.startswith('namespace'):
            stack.append(tuple((m.group(1) or '').split('::')) if m.group(1) else ('',))
        elif tok == '{':
            stack.append(None)
        elif stack:
            stack.pop()
        else:
            continue
        points.append((m.end(), tuple(c for e in stack if e for c in e if c)))
    return points


def ns_at(points, off):
    lo, hi = 0, len(points) - 1
    while lo < hi:
        mid = (lo + hi + 1) // 2
        if points[mid][0] <= off:
            lo = mid
        else:
            hi = mid - 1
    return points[lo][1]


def struct_body(btext, typename):
    m = re.search(r'\b(?:struct|class)\s+%s\b[^;{]*\{' % re.escape(typename), btext)
    if not m:
        return None
    depth, i = 1, m.end()
    while i < len(btext) and depth:
        if btext[i] == '{':
            depth += 1
        elif btext[i] == '}':
            depth -= 1
        i += 1
    return btext[m.end():i - 1]


def reporter_methods(body):
    """Non-const member functions named Report* declared at the body's own level (a `... ) const` Report is a census printer: it reads)."""
    flat, depth = [], 0
    for ch in body:
        if ch == '{':
            depth += 1
            flat.append(' ' if depth > 1 else ch)
            continue
        if ch == '}':
            depth -= 1
            flat.append(' ' if depth > 0 else ch)
            continue
        flat.append(ch if depth == 0 else ' ')
    top = ''.join(flat)
    out = set()
    for m in re.finditer(r'[\w:&*>]\s+(\w+)\s*\(', top):
        if not REPORTER.match(m.group(1)):
            continue
        depth, i = 1, m.end()
        while i < len(top) and depth:
            depth += {'(': 1, ')': -1}.get(top[i], 0)
            i += 1
        if not re.match(r'\s*const\b', top[i:]):
            out.add(m.group(1))
    return sorted(out)


class Gate:
    def __init__(self, ns, name, typename, file, line, methods):
        self.ns, self.name, self.typename, self.file, self.line, self.methods = ns, name, typename, file, line, methods

    @property
    def full(self):
        return '::'.join(self.ns + (self.name,))


def find_gates(tree):
    gates = []
    for p in tree.files:
        if 'g_' not in tree.raw(p) or 'inline' not in tree.raw(p):
            continue
        b = tree.blanked(p)
        pts = None
        for m in GLOBAL.finditer(b):
            typename = m.group(1).split('::')[-1]
            body = struct_body(b, typename)
            if body is None and re.search(r'\b(?:struct|class)\s+%s\b' % re.escape(typename), ''.join(tree.raw(q) for q in tree.closure([p], 'STREAM'))):
                # the type comes from an included header (member_thin_core.h's Gate is card_thin_core.h's): the first included file that defines it
                body = next((x for x in (struct_body(tree.blanked(q), typename) for q in sorted(tree.closure([p], 'STREAM')) if q != p) if x is not None), None)
            if body is None:
                continue
            methods = reporter_methods(body)
            if not methods:
                continue
            pts = pts or namespaces_at(b)
            gates.append(Gate(ns_at(pts, m.start(2)), m.group(2), typename, p, b.count('\n', 0, m.start(2)) + 1, methods))
    return gates


def resolve(gates_by_name, name, qual, cur_ns, aliases):
    cands = gates_by_name.get(name, [])
    if qual:
        q = [c for c in qual.split('::') if c]
        if q and q[0] in aliases:
            q = aliases[q[0]].split('::') + q[1:]
        q = tuple(c for c in q if c)
        hits = [g for g in cands if g.ns[len(g.ns) - len(q):] == q] if q else [g for g in cands if not g.ns]
        return hits[0] if len(hits) == 1 else None
    best = None
    for g in cands:   # unqualified: the innermost enclosing namespace that holds one
        if cur_ns[:len(g.ns)] == g.ns and (best is None or len(g.ns) > len(best.ns)):
            best = g
    return best


def sites(tree, gates, files, variant):
    """{gate.full: {'report': set(file:line), 'read': set(file:line)}} over `files`, lines of the other variant's branches left out."""
    by_name = {}
    for g in gates:
        by_name.setdefault(g.name, []).append(g)
    if not by_name:
        return {}
    pat = re.compile(r'((?:::)?(?:\w+\s*::\s*)*)\b(%s)\b' % '|'.join(sorted(map(re.escape, by_name))))
    out = {g.full: {'report': set(), 'read': set()} for g in gates}
    defs = {(g.file, g.line) for g in gates}
    for p in sorted(files):
        raw = tree.raw(p)
        if not any(n in raw for n in by_name):
            continue
        b = tree.blanked(p)
        mask = tree.mask(p, variant)
        pts = namespaces_at(b)
        aliases = {a: t for a, t in ALIAS.findall(b)}
        for m in pat.finditer(b):
            line = b.count('\n', 0, m.start(2)) + 1
            if line - 1 < len(mask) and not mask[line - 1]:
                continue
            if (p, line) in defs and re.match(r'\s*(?:\{[^;]*\})?\s*;', b[m.end(2):]) and re.search(r'\binline\b[^;\n]*$', b[:m.start(2)].rsplit('\n', 1)[-1]):
                continue   # the definition itself
            qual = re.sub(r'\s', '', m.group(1))
            g = resolve(by_name, m.group(2), qual, ns_at(pts, m.start(2)), aliases)
            if g is None:
                continue
            call = re.match(r'\s*(?:\.|->)\s*(\w+)\s*\(', b[m.end(2):])
            # `&NAME` (its address kept: d3_binder.h's `Gate* gate = &g_gate`, then gate->Report) reports through the pointer: counted as a report site
            took_address = re.search(r'(?<![&\w)\]])&\s*$', b[max(0, m.start(1) - 4):m.start(1)]) is not None
            kind = 'report' if (call and call.group(1) in g.methods) or took_address else 'read'
            out[g.full][kind].add('%s:%d' % (p, line))
    return out


# ----------------------------------------------------------------------------------------------------------------------------- the verdict
def judge(root, verbose=False):
    """(exit code, lines)."""
    try:
        units, dropped = variant_units(root)
    except ValueError as e:
        return 2, ['gate_reach: could not run: %s' % e]
    tree = Tree(root)
    shaped = find_gates(tree)
    # covered = a gate some code REPORTS INTO: a Report site anywhere in src (either variant's branches). A type whose Report only its own methods call
    # (decode_probe's Corpus, sampling_profiler, slow_frame, perf_hint) is not reported into: no site, not covered.
    anywhere = [sites(tree, shaped, tree.files, v) for v in VARIANTS]
    gates = [g for g in shaped if any(a[g.full]['report'] for a in anywhere)]
    internal = sorted(g.full for g in shaped if g not in gates)
    known = {}
    for ln in (read(root, KNOWN) or '').splitlines():
        ln = ln.strip()
        if ln and not ln.startswith('#'):
            parts = ln.split(None, 2)
            if len(parts) >= 2:
                known[(parts[0], parts[1].upper())] = parts[2] if len(parts) > 2 else ''
    per = {}
    for v in VARIANTS:
        files = tree.closure(units[v], v)
        per[v] = (files, sites(tree, gates, files, v))
    lines, fails, opened = [], [], []
    for g in sorted(gates, key=lambda g: g.full):
        cells, bad = [], []
        for v in VARIANTS:
            s = per[v][1][g.full]
            cells.append('%s read %d / report %d' % (v, len(s['read']), len(s['report'])))
            if s['read'] and not s['report']:
                bad.append(v)
        lines.append('gate %s (%s %s, reporter %s): %s' % (g.full, g.file, g.typename, '/'.join(g.methods), '; '.join(cells)))
        for v in bad:
            s = per[v][1][g.full]
            all_rep = sorted(set().union(*(per[w][1][g.full]['report'] for w in VARIANTS)))
            why = ('its reporters (%s) are compiled only into the other variant' % ', '.join(all_rep[:3])) if all_rep else 'no reporter anywhere in src'
            msg = 'FAIL %s: the %s build reads it (%s) but compiles no reporter of it: %s' % (g.full, v, ', '.join(sorted(s['read'])[:3]), why)
            if (g.full, v) in known:
                opened.append('KNOWN OPEN %s %s: %s' % (g.full, v, known[(g.full, v)]))
            else:
                fails.append(msg)
        for (kg, kv) in known:
            if kg == g.full and kv not in bad:
                fails.append('FAIL %s %s is on %s but no longer fails there: remove the line' % (kg, kv, KNOWN))
    for (kg, kv) in known:
        if kg not in {g.full for g in gates}:
            fails.append('FAIL %s %s is on %s but no such gate is found: remove the line' % (kg, kv, KNOWN))
    head = 'gate_reach: %d gate(s) covered; STREAM %d units / %d files, PLAYER %d units / %d files (%d dropped by %s)' % (
        len(gates), len(units['STREAM']), len(per['STREAM'][0]), len(units['PLAYER']), len(per['PLAYER'][0]), len(dropped), STREAM_LIST)
    out = fails + opened + [head] + (lines if (verbose or fails) else [])
    if verbose:
        out.append('not covered (a Report* type that no code reports into from outside): %s' % (', '.join(internal) or '-'))
        for g in gates:
            for v in VARIANTS:
                s = per[v][1][g.full]
                out.append('  %s %s report: %s' % (g.full, v, ', '.join(sorted(s['report'])) or '-'))
                out.append('  %s %s read:   %s' % (g.full, v, ', '.join(sorted(s['read'])) or '-'))
    if not gates:
        return 1, ['FAIL gate_reach: no gate found in src (the shape scan is broken, or the gates moved)'] + out
    return (1 if fails else 0), out


# ----------------------------------------------------------------------------------------------------------------------------- selftest
CORE = '''#pragma once
namespace t::gate {
struct Gate {
  int n = 0;
  void Report(int k) { n += k; }
  bool Proven() const { return n > 2; }
};
inline Gate g_gate;
}  // namespace t::gate
namespace t::other {
struct Gate {
  int n = 0;
  void Report(int k) { n += k; }
};
inline Gate g_gate;
}  // namespace t::other
'''
HOOK = '''#pragma once
#include "core.h"
namespace t::gate {
inline bool Skip() { return g_gate.Proven(); }  // asked in both builds
}
'''
CMAKE = '''set(WWE2K14_SOURCES
    src/a.cpp
    src/live.cpp
    src/b.cpp
)
'''


def _plant(root, b_cpp):
    os.makedirs(os.path.join(root, 'src', 'binder'))
    os.makedirs(os.path.join(root, 'tools', 'scene'))
    files = {
        'CMakeLists.txt': CMAKE,
        STREAM_LIST: '# planted\nsrc/live.cpp\n',
        'src/core.h': CORE,
        'src/hook.h': HOOK,
        'src/a.cpp': '#include "hook.h"\nint A() { return t::gate::Skip(); }\n',
        'src/live.cpp': '#include "binder/bind.inc"\n',
        'src/binder/bind.inc': '#include "../core.h"\nvoid Bind() { t::gate::g_gate.Report(1); }  // the only reporter, in a dropped unit\n',
        'src/b.cpp': b_cpp,
    }
    for rel, text in files.items():
        with open(os.path.join(root, rel), 'w', encoding='utf-8') as f:
            f.write(text)


def selftest():
    cases = [
        ('reporter only in a dropped unit', '#include "core.h"\nint B() { return 0; }\n', 1, 'PLAYER'),
        ('a reporter in a kept unit', '#include "core.h"\nvoid B() { t::gate::g_gate.Report(1); }\n', 0, None),
        ('the kept reporter inside #if WWE2K14_STREAM()', '#include "core.h"\n#if WWE2K14_STREAM()\nvoid B() { t::gate::g_gate.Report(1); }\n#endif\n', 1, 'PLAYER'),
        ('another namespace\'s same-named gate reported in a kept unit', '#include "core.h"\nvoid B() { t::other::g_gate.Report(1); }\n', 1, 'PLAYER'),
        ('a commented-out reporter in a kept unit', '#include "core.h"\n// void B() { t::gate::g_gate.Report(1); }\n', 1, 'PLAYER'),
    ]
    bad = 0
    for what, b_cpp, want, variant in cases:
        d = tempfile.mkdtemp(prefix='gate_reach_')
        try:
            _plant(d, b_cpp)
            rc, out = judge(d)
        finally:
            shutil.rmtree(d, ignore_errors=True)
        ok = rc == want and (variant is None or any(x.startswith('FAIL t::gate::g_gate: the %s build' % variant) for x in out))
        ok = ok and not any(x.startswith('FAIL t::other::') for x in out)
        print('%s %s: exit %d (want %d)%s' % ('ok  ' if ok else 'BAD ', what, rc, want, '' if ok else '\n    ' + '\n    '.join(out)))
        bad += not ok
    print('gate_reach selftest: %d of %d planted cases as expected' % (len(cases) - bad, len(cases)))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--root', default=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
    ap.add_argument('--verbose', action='store_true')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args()
    if a.selftest:
        return selftest()
    rc, out = judge(os.path.abspath(a.root), a.verbose)
    print('\n'.join(out))
    return rc


if __name__ == '__main__':
    sys.exit(main())
