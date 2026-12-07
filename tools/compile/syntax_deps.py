"""The result store's key from the files a parse READ (S115 CHECKBUILD), used by game_syntax.py instead of `clang -E -P` of every unit.

Why: with every main-group unit parsed through the pch_main.h PCH (S110 SYNTAXPCH, S115 SPLIT), the old key was the costly part of a check.
pp_key preprocessed the WHOLE pch_main.h closure as text for every unit, and _finish did it a second time after the parse (the race guard), so a
miss cost two full preprocesses plus a parse that the PCH made small. The merged-tip check ran 162 parses in 791 s, 4.9 s a unit, while the real
build compiles a hook part (codegen included) in 1.6 s median (.ninja_log of out\\build\\win-amd64-release).

The key now (the scheme of ninja's deps and ccache's direct mode, plus what direct mode lacked):
  unit key  = sha256(the flags with every tree root as ONE placeholder, the unit's placeholder path, clang id, game_syntax.KEY_SALT, SALT, a part's
              diagnostics, the PCH header's placeholder path + its build-only flags). Under it the store keeps a MANIFEST: the files the last
              stored parse read (clang's own -MD list of that parse, PCH closure included), each as a placeholder path.
  content key = sha256(unit key, for every manifest file: its path, the sha256 of its CURRENT bytes and its INCLUDE PROBES). The verdict is stored under it.
  include probes (CHECKBUILD review; the S95 sccache direct-mode poison: a recorded header list re-hashed path by path never sees a header added
              on an earlier include path, nor a file a __has_include looked for and did not find): every `#include` / `#include_next` / `#import`
              / `__has_include(_next)` spelling written in the file (a text scan of the bytes already read, taken or not), and for each the
              existence of every place clang can look for it: the file's own folder (a quoted spelling) and every -I / -isystem / -iquote /
              -idirafter / -imsvc folder of the flags, in order. A file created or removed at ANY such place changes the key, wherever the folder
              is (src, the tree root, generated, thirdparty, the SDK include folders); only existence is recorded, never a path, so trees share.
A lookup reads the manifest, hashes and scans the listed files and checks the probe places (each once per snapshot): no clang runs on a hit.
Sound: when every file a parse read has the same bytes and every place any spelling in them could resolve to holds the same files, the
parse reads the same text again and gives the same verdict; a different manifest list cannot match a verdict stored for another list (the
list is in the content key). Not covered [L]: clang's own implicit system folders (MSVC, the Windows SDK, its resource folder), which come
after every flag folder and change only with an install that rewrites listed headers (or clang itself: CLANG_ID); a spelling made by a
macro (`#include MACRO`: none in src; imgui.h / toml++ / vk_mem_alloc.h hold optional ones), whose resolved file is still listed and hashed.
A parse whose .d file is missing (clang writes none on a fatal missing-include) is not stored. The race guard: a listed file, or the nearest
existing folder of a probe place, whose mtime is not older than the parse's / snapshot's start is not stored (game_syntax.NOT_STORED).
"""
import hashlib
import os
import re
import threading
import time

SALT = 'syntax-deps-v2'   # v2 (review): the include probes joined the content key; no verdict keyed without them is served
PH = '<TREE>'
INC_RX = re.compile(rb'^[ \t]*#[ \t]*(?:include_next|include|import)[ \t]*([<"])([^>"\r\n]+)[>"]', re.M)
HAS_RX = re.compile(rb'__has_include(?:_next)?[ \t]*\([ \t]*([<"])([^>"\r\n]+)[>"]')
DIR_FLAGS = ('-isystem', '-iquote', '-idirafter', '-imsvc', '-I')   # longest first: -isystem is not -I + "system"

_LOCK = threading.Lock()
_SHA = {}    # normcased real path -> sha256 hex ('' = unreadable), for one snapshot
_SPELL = {}  # normcased real path -> ((quoted, spelling), ...) of its include directives and probes, for one snapshot
_EXIST = {}  # normcased path -> exists, for one snapshot
_PROBE = {}  # (search folders, spelling) -> (bits, nearest existing folders), for one snapshot
T_SNAP = [0]   # time.time_ns() when the current snapshot began: a file written after it may have been hashed before its new bytes
_GEN = [0]   # the snapshot's number: a value begun under an older snapshot is not kept in this one's cache (CHECKBUILD review)


def snapshot():
    """Start a new reading of the trees: forget every file hash, scan and probe (a check run is one snapshot). game_syntax.syntax_check
    calls it per unit and the fixed-list pool runs those in threads, so a value in flight when another thread starts a snapshot is dropped (_GEN):
    every cached value was read after T_SNAP, which is what changed_since relies on. T_SNAP is the first clock tick AFTER the call (a wait of at
    most one 15.6 ms tick): a file written before the snapshot then has an older mtime and is stored, one written after it has mtime >= T_SNAP."""
    t = time.time_ns()
    while time.time_ns() == t:
        time.sleep(0.001)
    with _LOCK:
        _SHA.clear()
        _SPELL.clear()
        _EXIST.clear()
        _PROBE.clear()
        _GEN[0] += 1
        T_SNAP[0] = time.time_ns()


def _keep(cache, k, v, g):
    with _LOCK:
        if _GEN[0] == g:
            cache[k] = v


def _roots_sorted(roots):
    out = []
    for p, _ph in roots:
        if p:
            n = os.path.normcase(os.path.abspath(p))
            if n not in out:
                out.append(n)
    return out


def ph(path, roots):
    """A real path -> its placeholder spelling: normcased, forward slashes, the longest tree root that holds it replaced by PH (a worktree lives inside
    the main checkout). A path under no root stays absolute."""
    n = os.path.normcase(os.path.abspath(path))
    for r in sorted(_roots_sorted(roots), key=len, reverse=True):
        if n == r or n.startswith(r.rstrip('\\/') + os.sep):
            n = PH + n[len(r.rstrip('\\/')):]
            break
    return n.replace('\\', '/')


def unph(p, roots):
    """A placeholder path -> the real file in this tree: each root in the order given (the checked tree first, then main), the first that exists;
    the first candidate when none does (its hash is then '' and the lookup misses). None when the path holds PH and there are no roots."""
    if not p.startswith(PH):
        return p
    rs = _roots_sorted(roots)
    if not rs:
        return None
    rest = p[len(PH):].lstrip('/')
    cands = [os.path.join(r, rest) for r in rs]
    for c in cands:
        if os.path.isfile(c):
            return c
    return cands[0]


def spellings(data):
    """((quoted, spelling), ...) of every include directive and __has_include probe written in `data` (bytes), taken or not, sorted."""
    out = set()
    for q, s in INC_RX.findall(data) + HAS_RX.findall(data):
        s = s.decode('utf-8', 'replace').strip()
        if s:
            out.add((q == b'"', s))
    return tuple(sorted(out))


def file_sha(path):
    k = os.path.normcase(os.path.abspath(path))
    v = _SHA.get(k)
    if v is not None:
        return v
    g = _GEN[0]
    sp = ()
    try:
        with open(k, 'rb') as f:
            data = f.read()
        v = hashlib.sha256(data).hexdigest()
        sp = spellings(data)
    except OSError:
        v = ''
    with _LOCK:
        if _GEN[0] == g:
            _SHA[k] = v
            _SPELL[k] = sp
    return v


def _spell(path):
    k = os.path.normcase(os.path.abspath(path))
    sp = _SPELL.get(k)
    if sp is None:
        try:
            with open(k, 'rb') as f:
                sp = spellings(f.read())
        except OSError:
            sp = ()
    return sp


def search_dirs(args):
    """Every include folder the flags name (-I / -isystem / -iquote / -idirafter / -imsvc, joined or as the next argument), in order, as absolute paths."""
    out, i = [], 0
    while i < len(args):
        a = args[i]
        for f in DIR_FLAGS:
            if a.startswith(f):
                v = a[len(f):]
                if not v and i + 1 < len(args):
                    i += 1
                    v = args[i]
                if v:
                    out.append(os.path.normcase(os.path.abspath(v)))
                break
        i += 1
    return out


def _exists(p):
    v = _EXIST.get(p)
    if v is None:
        g = _GEN[0]
        v = os.path.exists(p)
        _keep(_EXIST, p, v, g)
    return v


def _nearest(p):
    """The nearest existing folder above `p`: creating p (or its missing folders) writes that folder's mtime."""
    d = os.path.dirname(p)
    while not _exists(d) and os.path.dirname(d) != d:
        d = os.path.dirname(d)
    return d


def _place(folder, s):
    return os.path.normcase(os.path.normpath(os.path.join(folder, s)))


def _probe(dirs_key, dirs, s):
    """(bits, nearest folders) of spelling s over the flag folders: one '1' / '0' per folder, whether a file or folder exists there."""
    k = (dirs_key, s)
    v = _PROBE.get(k)
    if v is None:
        g = _GEN[0]
        places = [_place(d, s) for d in dirs]
        v = (''.join('1' if _exists(p) else '0' for p in places), frozenset(_nearest(p) for p in places))
        _keep(_PROBE, k, v, g)
    return v


def unit_key(norm_flags, unit_ph, clang_id, salt, extra=()):
    """The unit key: the parse's identity without any file content (the flags and paths already in placeholder form)."""
    d = hashlib.sha256()
    for part in ['\0'.join(norm_flags), unit_ph, clang_id, salt, SALT] + list(extra):
        d.update(part.encode('utf-8', 'replace') + b'\x01')
    return d.hexdigest()


def content_key(ukey, deps_ph, roots, dirs, guard=None):
    """The content key of a manifest in THIS tree (bytes + include probes of every listed file; `dirs` = search_dirs of the parse's flags), or None
    when a listed file is missing / unreadable or a path cannot be placed. `guard` (a set) receives the nearest existing folder of every probe place."""
    d = hashlib.sha256((ukey + '\0').encode())
    dirs = list(dirs)
    dk = '\0'.join(dirs)
    for p in deps_ph:
        real = unph(p, roots)
        if real is None:
            return None
        h = file_sha(real)
        if not h:
            return None
        d.update((p + '\0' + h + '\n').encode('utf-8', 'replace'))
        own = os.path.dirname(os.path.normcase(os.path.abspath(real)))
        for quoted, s in _spell(real):
            bits, near = _probe(dk, dirs, s)
            if quoted:
                here = _place(own, s)
                bits = ('1' if _exists(here) else '0') + bits
                if guard is not None:
                    guard.add(_nearest(here))
            if guard is not None:
                guard.update(near)
            d.update(('\1' + ('"' if quoted else '<') + s + '\1' + bits + '\n').encode('utf-8', 'replace'))
    return d.hexdigest()


def read_deps(dfile, unit_path):
    """The files of clang's `-MD -MF dfile -MT gsdeps` output (Make syntax: `\\ ` is a space, a backslash-newline continues; relative paths are
    relative to this process's cwd, which the clang child inherits), the unit itself always first. None when the file is missing or empty."""
    try:
        with open(dfile, encoding='utf-8', errors='replace') as f:
            text = f.read()
    except OSError:
        return None
    i = text.find(':', text.find('gsdeps') if 'gsdeps' in text else 0)
    if i < 0:
        return None
    body = text[i + 1:].replace('\\\r\n', ' ').replace('\\\n', ' ')
    out, cur, j = [], [], 0
    while j < len(body):
        c = body[j]
        if c == '\\' and j + 1 < len(body) and body[j + 1] == ' ':
            cur.append(' ')
            j += 2
            continue
        if c == '$' and j + 1 < len(body) and body[j + 1] == '$':
            cur.append('$')
            j += 2
            continue
        if c.isspace():
            if cur:
                out.append(''.join(cur))
                cur = []
        else:
            cur.append(c)
        j += 1
    if cur:
        out.append(''.join(cur))
    if not out:
        return None
    seen, res = set(), []
    for p in [unit_path] + out:
        a = os.path.abspath(p)
        k = os.path.normcase(a)
        if k not in seen:
            seen.add(k)
            res.append(a)
    return res


def changed_since(deps, t0_ns):
    """True when a listed file (or probe folder) is gone or was written at or after t0 or the snapshot start (whichever is earlier: a hash from the
    snapshot's cache may then be of other bytes than the parse read, or the parse read a mix of old and new bytes): the verdict is not stored. AT
    counts: Python 3.12's time_ns is GetSystemTimeAsFileTime (15.6 ms) and a file's mtime ticks with it, so a write right after t0 mostly gets
    mtime == t0 (CHECKBUILD review: 375 of 400 writes made after t0)."""
    if T_SNAP[0]:
        t0_ns = min(t0_ns, T_SNAP[0])
    for p in deps:
        try:
            if os.stat(p).st_mtime_ns >= t0_ns:   # integers of the one clock; an equal time is the same tick, so it may be after t0
                return True
        except OSError:
            return True
    return False
