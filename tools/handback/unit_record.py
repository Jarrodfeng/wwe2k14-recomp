r"""S115 FASTTESTS-C: the pass record of check.py's `units` row (tools\handback\check_units.py).

A unit that PASSED is recorded under a key over everything the row knows it reads: the unit's inputs (its build script, its source, the quoted #include
closure, the files the script names; a Python unit's input list and its arguments) by content, tools\env.ps1 (it puts the compiler on PATH), the clang
(LLVM_BIN and the PATH's: path, size, mtime), the Python that runs a Python unit, and KEY_VERSION (bumped by hand when the row's judging changes: not the
row's bytes, so an edit to its printing does not rebuild every unit). A unit whose key has a record is not built nor run again.
S115 review: the key is NOT enough on its own. The diff gate re-ran a touched unit against every current file, so a header outside the quoted closure (an
angle include through a -I folder: the mouse units' <rex/...> stubs, stb / xxhash) or a driver script was caught whenever the unit ran; a record keyed by
the closure alone would answer for them. So the record also carries the headers the compiler READ (clang's CC_PRINT_HEADERS_FILE, set by check_units
for every build: a file in the tree by content, one outside by size + mtime), and is believed only while each is unchanged; a C++ unit whose build gives
no such list is never recorded. A unit with a `check-cmd` driver (its script, and what it runs: circles / plane run fview over the whole renderer) is
never answered from a record (cacheable). A FAIL, a BLOCKED or a "not run" is never recorded: a broken unit fails on every check.

The records sit in the MAIN checkout's out\check_units\pass\ (every worktree shares them: a unit one lane proved is not rebuilt by the merged tip's check),
one small file per (unit, key), written whole through a rename. `py -I tools\handback\check_units.py --all` is the full arm: every runnable unit built and
run, no record read.
"""
import hashlib
import json
import os
import re
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
KEY_VERSION = 2   # bump when the way the row judges a unit changes (its args, its needs, what counts as a pass): every record is then void (2: the header list)
LLVM_BIN = r'C:\Program Files\LLVM\bin'   # tools\env.ps1's $LlvmBin: the build scripts put it on PATH themselves (check.py's own PATH has no clang)


def default_dir(main_root):
    return os.path.join(main_root, 'out', 'check_units', 'pass')


def _file_id(path):
    try:
        h = hashlib.sha256()
        with open(path, 'rb') as f:
            for chunk in iter(lambda: f.read(1 << 20), b''):
                h.update(chunk)
        return h.hexdigest()
    except OSError:
        return 'absent'


def _tool_id():
    parts = []
    for exe in ('clang++', 'clang'):
        for p in (shutil.which(exe), os.path.join(LLVM_BIN, exe + '.exe')):
            if p and os.path.isfile(p):
                st = os.stat(p)
                parts.append('%s|%d|%d' % (os.path.normcase(p), st.st_size, st.st_mtime_ns))
    parts.append(sys.version)
    parts.append('key version %d' % KEY_VERSION)
    return '\n'.join(parts)


_TOOL = []


def key(root, u):
    """The unit's key: its name, its inputs by content, the tools and KEY_VERSION."""
    if not _TOOL:
        _TOOL.append(_tool_id())
    h = hashlib.sha256()
    h.update(('%s\n%s\n' % (u.name, _TOOL[0])).encode())
    if getattr(u, 'py', False):
        import py_units
        h.update(('args %r\n' % (py_units.ARGS.get(u.name, []),)).encode())
    for p in sorted(set(u.inputs) | {'tools/env.ps1'}):
        h.update(('%s|%s\n' % (p, _file_id(os.path.join(root, p.replace('/', os.sep))))).encode())
    return h.hexdigest()[:40]


def cacheable(u):
    """False for a unit with a `check-cmd` driver: the driver script and what it runs (circles / plane: fview over the whole renderer) are in no key."""
    return not (u.decl or {}).get('cmd')


def _inside(p, root):
    r = os.path.normcase(os.path.abspath(root)).rstrip('\\/') + os.sep
    return os.path.normcase(p).startswith(r)


def _dep_id(p, root):
    """A header's id: its content inside the tree, size + mtime outside it (the compiler's and the SDK's own headers)."""
    if _inside(p, root):
        return _file_id(p)
    try:
        st = os.stat(p)
        return 'stat|%d|%d' % (st.st_size, st.st_mtime_ns)
    except OSError:
        return 'absent'


def _place(p, root):
    return os.path.relpath(p, root).replace(os.sep, '/') if _inside(p, root) else os.path.normcase(p)


def read_headers(list_path, cwd, root):
    """{path: id} of the headers the compiler read (clang's CC_PRINT_HEADERS_FILE: one path a line, each backslash doubled, relative to the build's folder
    or absolute; tree paths repo-relative), or None when the list is absent or empty or a line names no file (the row cannot tell what the unit read)."""
    try:
        with open(list_path, encoding='utf-8', errors='replace') as f:
            lines = [x.strip() for x in f if x.strip()]
    except OSError:
        return None
    out = {}
    for ln in lines:
        p = re.sub(r'\\{2,}', lambda m: '\\', ln)
        p = os.path.normpath(p if os.path.isabs(p) else os.path.join(cwd, p))
        if not os.path.isfile(p):
            return None
        out[_place(p, root)] = _dep_id(p, root)
    return out or None


def _path(rdir, name, k):
    return os.path.join(rdir, '%s-%s.json' % (name, k))


def passed(rdir, name, k, root):
    """The record of a pass on this key (dict) while every header it lists is unchanged, else None."""
    try:
        with open(_path(rdir, name, k), encoding='utf-8') as f:
            rec = json.load(f)
    except (OSError, ValueError):
        return None
    hd = rec.get('headers') if isinstance(rec, dict) else None
    if not isinstance(hd, dict):
        return None
    for p, want in hd.items():
        full = p if os.path.isabs(p) else os.path.join(root, p.replace('/', os.sep))
        if _dep_id(full, root) != want:
            return None
    return rec


def store(rdir, name, k, build_s, run_s, headers):
    try:
        os.makedirs(rdir, exist_ok=True)
        p = _path(rdir, name, k)
        tmp = '%s.%d.tmp' % (p, os.getpid())
        with open(tmp, 'w', encoding='utf-8') as f:
            json.dump({'unit': name, 'key': k, 'build_s': round(build_s, 1), 'run_s': round(run_s, 1), 'when': time.strftime('%Y-%m-%d %H:%M:%S'),
                       'headers': headers}, f)
        os.replace(tmp, p)
    except OSError:
        pass   # a record that cannot be written only costs a rebuild next time
