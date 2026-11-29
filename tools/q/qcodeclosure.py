r"""DIFFKEY: the code stamp of ONE q module and everything it imports, not of every q module (qcodestamp.stamp over a listdir of tools\q made a cache
die at every edit of any q tool: `q gamediff` took 25-60 s to rebuild after an edit of qanswer.py that it never reads).

    import qcodeclosure
    key = ... + qcodeclosure.stamp('qgamediff.py', extra=('../split/read_unit.py',))

closure(name) = the module itself plus, transitively, every module of tools\q it imports (an `import X` / `from X import Y` anywhere in the file, also inside a
function, found with ast; a module that is no file of tools\q is ignored) plus every `*.toml` of tools\q named in a string literal of those modules. A module
that is only imported by a string (importlib / __import__) is NOT followed: such a call in a closure module is listed by dynamic(). Names are relative to
tools\q, as for qcodestamp. The stamp is qcodestamp.stamp over the sorted closure + extra, so a missing file still hashes its name."""
import ast
import hashlib
import os
import re

import qcodestamp

HERE = os.path.dirname(os.path.abspath(__file__))
_TOML = re.compile(r"""['"]([A-Za-z0-9_./-]+\.toml)['"]""")
_MEMO = {}


def _parse(name, qdir):
    """-> (set of imported tools\\q .py names, set of toml names, bool dynamic import)"""
    try:
        with open(os.path.join(qdir, name), 'rb') as f:
            src = f.read().decode('utf-8', 'replace')
        tree = ast.parse(src)
    except (OSError, SyntaxError, ValueError):
        return set(), set(), False
    mods, dyn = set(), False
    for n in ast.walk(tree):
        cands = []
        if isinstance(n, ast.Import):
            cands = [a.name for a in n.names]
        elif isinstance(n, ast.ImportFrom) and n.level == 0 and n.module:
            cands = [n.module] + ['%s.%s' % (n.module, a.name) for a in n.names]
        elif isinstance(n, ast.Call):
            f = n.func
            fn = f.id if isinstance(f, ast.Name) else f.attr if isinstance(f, ast.Attribute) else ''
            if fn in ('import_module', '__import__'):
                dyn = True
        for c in cands:
            if '.' not in c and os.path.isfile(os.path.join(qdir, c + '.py')):
                mods.add(c + '.py')
    tomls = {t for t in _TOML.findall(src) if os.path.isfile(os.path.join(qdir, t))}
    return mods, tomls, dyn


def _walk(name, qdir):
    seen, todo, files, dyn = set(), [name], set(), set()
    while todo:
        m = todo.pop()
        if m in seen:
            continue
        seen.add(m)
        files.add(m)
        mods, tomls, d = _parse(m, qdir)
        if d:
            dyn.add(m)
        files |= tomls
        todo.extend(mods - seen)
    return sorted(files), sorted(dyn)


def _got(name, qdir):
    if qdir != HERE:
        return _walk(name, qdir)      # the selftest's planted folder: read afresh, no memo
    got = _MEMO.get(name)
    if got is None:
        got = _MEMO[name] = _walk(name, qdir)
    return got


def closure(name, qdir=HERE):
    """-> sorted names (tools\\q relative): `name`, the modules it imports transitively, the toml files they name"""
    return _got(name, qdir)[0]


def dynamic(name, qdir=HERE):
    """the closure modules that import by string (the closure cannot follow them)"""
    return _got(name, qdir)[1]


def stamp(name, extra=(), qdir=HERE):
    if qdir == HERE:
        return qcodestamp.stamp(*closure(name), *extra)
    h = hashlib.sha1()
    for n in list(closure(name, qdir)) + list(extra):
        try:
            with open(os.path.join(qdir, n), 'rb') as f:
                h.update(f.read())
        except OSError:
            h.update(n.encode())
    return h.hexdigest()[:12]
