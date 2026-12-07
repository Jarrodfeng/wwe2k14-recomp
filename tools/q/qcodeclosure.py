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


def _scan(src):
    """-> (sorted import names without a dot, sorted toml names in string literals, bool dynamic import) of one module's text; ((), (), False)
    when it does not parse. Depends on the text only (the tools\\q file filter is applied by _parse, live)."""
    try:
        tree = ast.parse(src)
    except (SyntaxError, ValueError):
        return (), (), False
    cands, dyn = set(), False
    for n in ast.walk(tree):
        cs = []
        if isinstance(n, ast.Import):
            cs = [a.name for a in n.names]
        elif isinstance(n, ast.ImportFrom) and n.level == 0 and n.module:
            cs = [n.module] + ['%s.%s' % (n.module, a.name) for a in n.names]
        elif isinstance(n, ast.Call):
            f = n.func
            fn = f.id if isinstance(f, ast.Name) else f.attr if isinstance(f, ast.Attribute) else ''
            if fn in ('import_module', '__import__'):
                dyn = True
        cands.update(c for c in cs if '.' not in c)
    return tuple(sorted(cands)), tuple(sorted(set(_TOML.findall(src)))), dyn


# S115 QTAIL: the ast walk of every module in a closure (~460 for qfieldjoin / qfieldstructs) ran twice in every `q look` / `q ours for` /
# `q read show`: ~3 s of a 4.5 s call. A module's scan depends only on its bytes and this code, so it is kept per sha1 of the bytes in
# out\harness\index\qcodeclosure.s1.pkl of this checkout (keyed on qcodestamp.stamp('qcodeclosure.py'): an edit here starts it empty).
_SCANS = {'memo': None, 'dirty': False}


def _scan_memo():
    if _SCANS['memo'] is None:
        memo = {}
        try:
            import pickle
            if not os.path.exists(_scan_path()):     # S115 QTAIL2: keyed on bytes, so a fresh worktree starts from main's memo (6.7 s of ast scans)
                import qcontent
                qcontent.seed(qcontent.REPO, _scan_path())
            with open(_scan_path(), 'rb') as f:
                blob = pickle.load(f)
            if isinstance(blob, dict) and blob.get('code') == qcodestamp.stamp('qcodeclosure.py'):
                memo = blob['scans']
        except Exception:       # noqa: BLE001 - no memo = scan afresh
            memo = {}
        _SCANS['memo'] = memo
    return _SCANS['memo']


def _scan_path():
    return os.path.join(os.path.dirname(os.path.dirname(HERE)), 'out', 'harness', 'index', 'qcodeclosure.s1.pkl')


def _scan_save():
    if not _SCANS['dirty']:
        return
    import pickle
    p = _scan_path()
    tmp = '%s.%d.tmp' % (p, os.getpid())
    try:
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(tmp, 'wb') as f:
            pickle.dump({'code': qcodestamp.stamp('qcodeclosure.py'), 'scans': _SCANS['memo']}, f, protocol=pickle.HIGHEST_PROTOCOL)
        os.replace(tmp, p)
        _SCANS['dirty'] = False
    except OSError:
        try:
            os.remove(tmp)
        except OSError:
            pass


def _parse(name, qdir):
    """-> (set of imported tools\\q .py names, set of toml names, bool dynamic import)"""
    try:
        with open(os.path.join(qdir, name), 'rb') as f:
            raw = f.read()
    except OSError:
        return set(), set(), False
    memo = _scan_memo() if qdir == HERE else None      # the selftest's planted folder: scanned afresh
    key = hashlib.sha1(raw).hexdigest() if memo is not None else None
    got = memo.get(key) if memo is not None else None
    if got is None:
        got = _scan(raw.decode('utf-8', 'replace'))
        if memo is not None:
            memo[key] = got
            _SCANS['dirty'] = True
    cands, tomls, dyn = got
    mods = {c + '.py' for c in cands if os.path.isfile(os.path.join(qdir, c + '.py'))}
    return mods, {t for t in tomls if os.path.isfile(os.path.join(qdir, t))}, dyn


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
    if qdir == HERE:
        _scan_save()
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
