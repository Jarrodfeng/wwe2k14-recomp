r"""qfeedstream (S111 FEEDLOC2): which source files the STREAM-FREE build cannot reach, derived from the preprocessor guards (no hand list).

`q feed`'s coverage "reached" ratio is taken in the stream-free build (the coverage build is stream-free). A file that compiles only under
`#if WWE2K14_STREAM()` (renderer_adapter\reader.h, d3_guest_core.h and what only they include) can never be reached there: 223 of the 394 d3d_state
rows sat in such files and showed as "unreached" for ever. This module marks them.

Rule (a graph over src\**\*.h *.inc *.hpp *.cpp; includes by name, no preprocessor):
  roots   = the .cpp files CMakeLists.txt names (comments dropped) + the stream units only the frame viewer compiles now (S115 STREAMDEL: the src .cpp of
            tools\fview\session_deps.txt and of src\renderer_adapter\ (not *_test.cpp) that CMakeLists.txt does not name; the keep_stream lists are gone)
  all     = every file reached from a root along every #include, plus every file under src\renderer_adapter\ (the stream's own folder: since S115 some of
            its headers, reader.h among them, are reached by no unit at all)
  off     = every file reached from an off root (a .cpp CMakeLists.txt names) along the includes that do NOT
            sit inside a stream-only block: `#if WWE2K14_STREAM()` (also `WWE2K14_KEEP_STREAM`, `&&` with more), or the `#else` of `#if !WWE2K14_STREAM()`
            (any enclosing block counts, so the rule is transitive through headers)
  stream_only = all - off.
A file nobody includes (an orphan header, a tool-only .cpp) is in neither set and is NOT marked. A `#if` whose condition is anything else
(`||`, a plain macro) is an ordinary block: an include in it is reached (the answer errs towards "reachable", never towards hiding a row).
Whole-file rule only: a row inside a guarded block of a file the off build also compiles is not marked.

  py -I tools\q\qfeedstream.py [--root DIR] [--list]
"""
import os
import re
import sys

EXTS = ('.h', '.inc', '.hpp', '.cpp')
INC = re.compile(r'^\s*#\s*include\s*"([^"]+)"')
IF = re.compile(r'^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)$')
STREAM = re.compile(r'^(!?)\s*(?:WWE2K14_STREAM\s*\(\s*\)|WWE2K14_KEEP_STREAM)$')


def blank_comments(text):
    def blank(m):
        return re.sub(r'[^\n]', ' ', m.group(0))
    return re.sub(r'//[^\n]*|/\*.*?\*/', blank, text, flags=re.S)


def guard_of(cond):
    """'on' = the block is live only when the stream is built, 'off' = only when it is not, None = any other condition"""
    cond = cond.strip()
    if '||' in cond:
        return None
    kinds = set()
    for part in cond.split('&&'):
        m = STREAM.match(part.strip())
        if m:
            kinds.add('off' if m.group(1) else 'on')
    if kinds == {'on'}:
        return 'on'
    if kinds == {'off'}:
        return 'off'
    return None


def includes(text):
    """[(spelling, guarded)] of every quoted include; guarded = it sits in a block that exists only in the stream build"""
    out, stack = [], []
    for ln in blank_comments(text).split('\n'):
        m = IF.match(ln)
        if m:
            d, rest = m.group(1), m.group(2)
            if d in ('if', 'ifdef', 'ifndef'):
                stack.append(guard_of(rest) if d == 'if' else None)
            elif d == 'elif':
                if stack:
                    stack[-1] = None
            elif d == 'else':
                if stack:
                    stack[-1] = {'on': 'off', 'off': 'on'}.get(stack[-1])
            elif d == 'endif' and stack:
                stack.pop()
            continue
        m = INC.match(ln)
        if m:
            out.append((m.group(1), 'on' in stack))
    return out


def resolve(frm, spelling, files, bybase):
    """the src file an include names: next to the includer, then from src\\, then a base name unique in src"""
    spelling = spelling.replace('\\', '/')
    for cand in (os.path.normpath(os.path.join(os.path.dirname(frm), spelling)).replace('\\', '/'), 'src/' + spelling):
        if cand in files:
            return cand
    hits = bybase.get(os.path.basename(spelling), [])
    return hits[0] if len(hits) == 1 and '/' not in spelling else None


def stream_only(files, roots_all, roots_off):
    """{rel: text} + the two root sets -> the set of rel paths only the stream build reaches"""
    bybase = {}
    for p in files:
        bybase.setdefault(os.path.basename(p), []).append(p)
    edges = {}
    for p, t in files.items():
        edges[p] = [(resolve(p, s, files, bybase), g) for s, g in includes(t)]

    def reach(roots, skip_guarded):
        seen, todo = set(), [r for r in roots if r in files]
        while todo:
            p = todo.pop()
            if p in seen:
                continue
            seen.add(p)
            todo += [q for q, g in edges[p] if q and not (g and skip_guarded)]
        return seen
    return reach(roots_all, False) - reach(roots_off, True)


def lines_of(path):
    try:
        with open(path, encoding='utf-8', errors='replace') as fh:
            return [x.strip().replace('\\', '/') for x in fh if x.strip().replace('\\', '/').startswith('src/')]
    except OSError:
        return []


def load(root):
    files = {}
    for d, _, fs in os.walk(os.path.join(root, 'src')):
        for f in fs:
            if f.endswith(EXTS):
                p = os.path.join(d, f)
                with open(p, encoding='utf-8', errors='replace') as fh:
                    files[os.path.relpath(p, root).replace('\\', '/')] = fh.read()
    return files


def roots(root):
    """(roots_all, roots_off) from CMakeLists.txt and the frame viewer's stream units (S115 STREAMDEL: the keep_stream lists are gone)"""
    cm = set()
    try:
        with open(os.path.join(root, 'CMakeLists.txt'), encoding='utf-8', errors='replace') as fh:
            for ln in fh:
                cm.update(re.findall(r'\bsrc/[\w./+-]+\.cpp', ln.split('#')[0]))
    except OSError:
        pass
    only = set(lines_of(os.path.join(root, 'tools', 'fview', 'session_deps.txt')))
    ad = os.path.join(root, 'src', 'renderer_adapter')
    if os.path.isdir(ad):
        only |= {'src/renderer_adapter/' + f for f in os.listdir(ad) if f.endswith('.cpp') and not f.endswith('_test.cpp')}
    only = {x for x in only if x.endswith('.cpp')} - cm
    return cm | only, cm


_CACHE = {}


def stream_only_files(root):
    """the stream-only set of the tree at root (one scan per process)"""
    root = os.path.abspath(root)
    if root not in _CACHE:
        ra, ro = roots(root)
        files = load(root)
        ra = set(ra) | {p for p in files if p.startswith('src/renderer_adapter/') and not p.endswith('_test.cpp')}   # S115: the stream's folder, reached or not
        _CACHE[root] = frozenset(stream_only(files, ra, ro))
    return _CACHE[root]


def main(argv):
    root = '.'
    if '--root' in argv:
        root = argv[argv.index('--root') + 1]
    s = sorted(stream_only_files(root))
    if '--list' in argv:
        print('\n'.join(s))
    print('qfeedstream: %d files only the stream build reaches' % len(s))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
