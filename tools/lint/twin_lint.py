r"""S111 RULE1LINT: a selftest's "planted twin" check that cannot fail because the code under test never runs on the planted input.

    py -I tools\lint\twin_lint.py [--root R] [--base REF] [--tree REV] [--staged] [--all] [--blob REV:PATH ...] [--allow FILE]
    exit 0 = none; 1 = a twin that cannot fail (file:line, what its expression reads); 2 = could not run

  The case it came from (MC_FILES, tools\menus\help_data_selftest.py): `be = struct.unpack_from('>H', ents[H.BOTTOM_KEY], 16)[0]` then `ok(be != 40, 'twin: reading the id
  big-endian ...')`: the twin only reads the test's own bytes with struct, the reader (H) is not run on the planted input, so the check holds whatever H does. The fix
  (`be = [r['id'] for r in H.bottom_rows(swapped)]`) runs the reader on the planted bytes.

  A check is `ok(...)` / `check(...)` / `chk(...)` / `must(...)` (a local one that itself runs the tool is a runner: skipped) or an `assert` whose message (a string in its
  arguments) or whose argument names say twin / plant / planted. Its condition arguments (the non-string ones) are followed through the assignments of the enclosing function
  and the module. They REACH the module under test when a call on the way is a call of
    - a name imported from a repo module (`import help_data as H`, `from x import f`, an importlib load / ModuleType / exec), `subprocess` (the tool run as a process), a local
      function whose body does, or a method of a value produced by one; an argument the module is handed counts as the module's (it may fill it: `lib.collect(rows, ...)`);
      `x.append(v)` / `x[k] = v` make x hold v; or
    - the check sits in a `try` / `with` whose body calls one (`except Err: ok(True, 'twin')`), or in an `if` / `while` / `for` whose test / iterable reaches (the branch is the
      module's verdict); an assignment inside such a `try` counts the same.
  A condition is FLAGGED only when it ends in constants, the test's own data and byte-level reads of its own bytes (struct.*, int.from_bytes, .decode / .encode ...: the
  endianness shape of the MC_FILES twin). Any other call on the way (re, os.path, json, a local helper that does not call the module) or a name the walk cannot resolve (a
  parameter, a star import) is UNKNOWN: not flagged (report, do not guess). A check whose message says the plant did not take (anchor / did not change / exactly once) is a check
  of the plant, not of the module: skipped. A file that imports no repo module and no subprocess tests itself (its functions are the module under test): skipped, counted.
  Scope: .py files of the lines a change adds (like game_copy_lint.py); --all = every tracked .py. Allow: tools\lint\twin_allow.txt, `path-glob | text in the message or * | reason`.
0 game runs."""
import argparse
import ast
import builtins
import fnmatch
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import diff_scope as ds   # noqa: E402

ALLOW_FILE = os.path.join(HERE, 'twin_allow.txt')
WORD = re.compile(r'twin|plant', re.I)
CHECKERS = {'ok', 'check', 'chk', 'must'}   # an assertion helper; `expect(name, input, ...)` / a local `chk` that runs the tool are RUNNERS (skipped: see twin_checks)
TRANSPARENT = {'len', 'sorted', 'list', 'tuple', 'set', 'dict', 'all', 'any', 'str', 'int', 'float', 'bool', 'repr', 'abs', 'min', 'max', 'sum', 'round', 'isinstance',
               'enumerate', 'zip', 'range', 'reversed', 'frozenset', 'bytes', 'bytearray', 'hex', 'format', 'type', 'map', 'filter', 'next', 'iter', 'divmod', 'ord', 'chr'}
DYNAMIC = {'importlib', '__import__', 'import_module', 'spec_from_file_location', 'exec_module', 'ModuleType', 'exec', 'compile'}
BYTE_MODS = {'struct', 'binascii', 'base64', 'zlib', 'codecs', 'array'}
BYTE_OPS = {'from_bytes', 'to_bytes', 'fromhex', 'unpack', 'unpack_from', 'pack', 'decode', 'encode', 'hex'}
MUTATORS ={'append', 'extend', 'add', 'update', 'insert', 'setdefault', 'appendleft', 'put', 'push'}
PRECONDITION = re.compile(r'did not change|lost its anchor|exactly once|could not be planted|anchor|matches %d times|not found', re.I)   # a check of the PLANT itself (it took), by design not the module's
STD = set(sys.stdlib_module_names)
_REPO_MODS = None


def repo_modules():
    """the stems of every .py of tools\\ and src\\ (a module a selftest imports by name; the selftest's own folder is on its path)."""
    global _REPO_MODS
    if _REPO_MODS is None:
        _REPO_MODS = set()
        for top in ('tools', 'src', 'android', 'probes'):
            for dp, dn, fn in os.walk(os.path.join(REPO, top)):
                dn[:] = [d for d in dn if d not in ('__pycache__', '.git', 'node_modules')]
                _REPO_MODS.update(os.path.splitext(f)[0] for f in fn if f.endswith('.py'))
    return _REPO_MODS


def is_str(n):
    return (isinstance(n, ast.Constant) and isinstance(n.value, str)) or isinstance(n, ast.JoinedStr) or \
        (isinstance(n, ast.BinOp) and isinstance(n.op, (ast.Mod, ast.Add)) and is_str(n.left))


def text_of(n):
    return ''.join(x.value for x in ast.walk(n) if isinstance(x, ast.Constant) and isinstance(x.value, str))


def receiver(f):
    """the node at the root of a call / attribute / subscript chain: a Name, or an expression with no name (a comprehension, a literal, a parenthesised call ...)"""
    while isinstance(f, (ast.Attribute, ast.Subscript, ast.Call)):
        f = f.value if not isinstance(f, ast.Call) else f.func
    return f


def root_name(f):
    f = receiver(f)
    return f.id if isinstance(f, ast.Name) else None


class Module:
    """one parsed file: the names that are the module under test, the local functions, the assignments of every scope"""

    def __init__(self, tree):
        self.tree = tree
        self.parent = {}
        for n in ast.walk(tree):
            for c in ast.iter_child_nodes(n):
                self.parent[c] = n
        self.mods = set()      # names bound to a repo module / a name imported from one / a dynamic load
        self.stdlib = set()    # names bound to a stdlib / third-party module
        for n in ast.walk(tree):
            if isinstance(n, ast.Import):
                for a in n.names:
                    top = a.name.split('.')[0]
                    nm = a.asname or top
                    (self.mods if (top in repo_modules() and top not in STD) or top == 'subprocess' else self.stdlib).add(nm)   # subprocess: the tool is run as a process
            elif isinstance(n, ast.ImportFrom):
                top = (n.module or '').split('.')[0]
                rel = n.level > 0 or (top in repo_modules() and top not in STD) or top == 'subprocess'
                for a in n.names:
                    (self.mods if rel else self.stdlib).add(a.asname or a.name)
            elif isinstance(n, ast.Assign) and any(isinstance(x, ast.Name) and x.id in DYNAMIC or isinstance(x, ast.Attribute) and x.attr in DYNAMIC for x in ast.walk(n.value)):
                for t in n.targets:
                    if isinstance(t, ast.Name):
                        self.mods.add(t.id)
        self.funcs = {}   # name -> FunctionDef
        for n in ast.walk(tree):
            if isinstance(n, (ast.FunctionDef, ast.AsyncFunctionDef)):
                self.funcs.setdefault(n.name, n)
        self.scope_cache = {}
        self.reach_funcs = set()
        self._reaching_functions()

    def self_contained(self):
        return not self.mods

    # ---- the assignments of a scope: {name: [expr | None (unknown)]}
    def binds(self, scope):
        if scope in self.scope_cache:
            return self.scope_cache[scope]
        d = {}

        def put(t, v):
            if isinstance(t, ast.Name):
                d.setdefault(t.id, []).append(v)
            elif isinstance(t, (ast.Tuple, ast.List)):
                for e in t.elts:
                    put(e, v)
            elif isinstance(t, ast.Starred):
                put(t.value, v)
            elif isinstance(t, (ast.Subscript, ast.Attribute)):   # x[k] = v / x.f = v: x now holds v
                r = root_name(t)
                if r:
                    d.setdefault(r, []).append(v)

        if isinstance(scope, (ast.FunctionDef, ast.AsyncFunctionDef)):
            a = scope.args
            for x in a.posonlyargs + a.args + a.kwonlyargs + ([a.vararg] if a.vararg else []) + ([a.kwarg] if a.kwarg else []):
                d.setdefault(x.arg, []).append(None)
        todo = list(ast.iter_child_nodes(scope))
        while todo:
            n = todo.pop()
            if isinstance(n, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef, ast.Lambda)):
                if not isinstance(n, ast.Lambda):
                    d.setdefault(n.name, []).append(None if isinstance(n, ast.ClassDef) else ('def', n))
                continue
            if isinstance(n, ast.Assign):
                for t in n.targets:
                    put(t, ('guarded',) if self.in_module_try(n) else n.value)   # `try: lib.f(x); r = False  except Err: r = True`: r is the module's verdict
            elif isinstance(n, ast.AnnAssign) and n.value is not None:
                put(n.target, n.value)
            elif isinstance(n, ast.AugAssign):
                put(n.target, n.value)
                put(n.target, None)
            elif isinstance(n, (ast.For, ast.AsyncFor)):
                put(n.target, n.iter)
            elif isinstance(n, ast.comprehension):
                put(n.target, n.iter)
            elif isinstance(n, ast.With):
                for it in n.items:
                    if it.optional_vars is not None:
                        put(it.optional_vars, it.context_expr)
            elif isinstance(n, ast.NamedExpr):
                put(n.target, n.value)
            elif isinstance(n, ast.Call):
                f = n.func
                if isinstance(f, ast.Attribute) and f.attr in MUTATORS and root_name(f.value):   # x.append(v): x now holds v
                    for a in n.args:
                        d.setdefault(root_name(f.value), []).append(a)
                r = root_name(f)
                if r in self.mods or r in self.reach_funcs:   # lib.collect(x, ...): the module may fill / change its arguments
                    for a in n.args:
                        for x in ast.walk(a):
                            if isinstance(x, ast.Name):
                                d.setdefault(x.id, []).append(n)
            elif isinstance(n, ast.ExceptHandler) and n.name:
                d.setdefault(n.name, []).append(None)
            elif isinstance(n, (ast.Import, ast.ImportFrom)):
                for a in n.names:
                    d.setdefault((a.asname or a.name).split('.')[0], []).append(('import',))
            todo.extend(ast.iter_child_nodes(n))
        self.scope_cache[scope] = d
        return d

    def scopes_of(self, node):
        out, n = [], node
        while n in self.parent:
            n = self.parent[n]
            if isinstance(n, (ast.FunctionDef, ast.AsyncFunctionDef)):
                out.append(n)
        out.append(self.tree)
        return out

    # ---- reach: True (the module under test runs), False (only the test's own data / stdlib), None (unknown)
    def name_reach(self, name, scopes, seen):
        if name in self.mods:
            return True
        if name in self.stdlib:
            return False
        for sc in scopes:
            rhs = self.binds(sc).get(name)
            if rhs is None:
                continue
            key = (name, id(sc))
            if key in seen:
                return None
            seen = seen | {key}
            res = False
            for v in rhs:
                if v is None:
                    r = None
                elif isinstance(v, tuple):
                    r = True if v[0] == 'guarded' else (True if name in self.reach_funcs else None) if v[0] == 'def' else False   # a local helper that does not call the module: unknown (it may BE the code under test)
                else:
                    r = self.reach(v, scopes, seen)
                if r is True:
                    return True
                if r is None:
                    res = None
            return res
        if name in self.funcs:
            return True if name in self.reach_funcs else None
        if hasattr(builtins, name):
            return False
        return None

    def reach(self, expr, scopes, seen=frozenset()):
        unknown = plain = False
        for c in (n for n in ast.walk(expr) if isinstance(n, ast.Call)):
            f = c.func
            root = root_name(f)
            if root is None:   # S115 LINTBLIND: `{r['k']: r for r in used[...]}.get(k)`: a method of the value its receiver expression makes; judged by what that reaches
                rcv = receiver(f)
                r = self.reach(rcv, scopes, seen) if rcv is not f else False
                if r is True:
                    return True
                if r is None:
                    unknown = True
                else:
                    plain = True
                continue
            if isinstance(f, ast.Name) and root in TRANSPARENT and not any(root in self.binds(s) for s in scopes):
                continue
            r = self.name_reach(root, scopes, seen)
            if r is True:
                return True
            if r is None:
                unknown = True
            elif root in BYTE_MODS or (isinstance(f, ast.Attribute) and f.attr in BYTE_OPS):
                plain = True   # the test's own byte-level reading (struct, int.from_bytes, .decode ...): the planted input never meets the module
            else:
                unknown = True   # another stdlib call (re, os.path, json ...): it may parse the module's own output, which is the module's behaviour
        if unknown:
            return None
        if plain:
            return False
        res = False
        for n in ast.walk(expr):
            if isinstance(n, ast.Name) and isinstance(n.ctx, ast.Load) and n.id not in TRANSPARENT:
                r = self.name_reach(n.id, scopes, seen)
                if r is True:
                    return True
                if r is None:
                    res = None
        return res

    def _reaching_functions(self):
        """local functions whose body calls the module under test (fixpoint: a helper that calls such a helper counts)."""
        changed = True
        while changed:
            changed = False
            for name, fn in self.funcs.items():
                if name in self.reach_funcs:
                    continue
                for c in (n for n in ast.walk(fn) if isinstance(n, ast.Call)):
                    r = root_name(c.func)
                    if r is not None and (r in self.mods or r in self.reach_funcs or r == 'subprocess'):
                        self.reach_funcs.add(name)
                        changed = True
                        break

    def body_calls_module(self, stmts):
        for s in stmts:
            for c in (n for n in ast.walk(s) if isinstance(n, ast.Call)):
                r = root_name(c.func)
                if r is not None and (r in self.mods or r in self.reach_funcs or r == 'subprocess'):
                    return True
        return False

    def in_module_try(self, node):
        n = node
        while n in self.parent:
            p = self.parent[n]
            if isinstance(p, ast.Try) and (n in p.body or n in p.handlers or n in p.orelse or n in p.finalbody) and self.body_calls_module(p.body):
                return True
            if isinstance(p, (ast.FunctionDef, ast.AsyncFunctionDef)):
                return False
            n = p
        return False

    def guarded(self, node):
        """the check sits in the body or a handler of a try / with whose body calls the module (`except Err: ok(True, 'twin')`)."""
        n = node
        while n in self.parent:
            p = self.parent[n]
            if isinstance(p, ast.Try) and (n in p.body or n in p.handlers or n in p.orelse or n in p.finalbody):
                if self.body_calls_module(p.body):
                    return True
            if isinstance(p, ast.ExceptHandler) and isinstance(self.parent.get(p), ast.Try) and self.body_calls_module(self.parent[p].body):
                return True
            if isinstance(p, (ast.With, ast.AsyncWith)) and n in p.body and self.body_calls_module(p.body):
                return True
            if isinstance(p, (ast.If, ast.While)) and n is not p.test and self.reach(p.test, self.scopes_of(node)) is not False:   # control dependence: the branch is chosen by the module
                return True
            if isinstance(p, (ast.For, ast.AsyncFor)) and n is not p.iter and self.reach(p.iter, self.scopes_of(node)) is not False:
                return True
            n = p
        return False


def twin_checks(mod):
    """[(node, message text, [condition exprs])] of the checks that say twin / plant."""
    out = []
    for n in ast.walk(mod.tree):
        if isinstance(n, ast.Call):
            f = n.func
            nm = f.id if isinstance(f, ast.Name) else (f.attr if isinstance(f, ast.Attribute) else None)
            if nm not in CHECKERS or nm in mod.reach_funcs:
                continue
            args = list(n.args) + [k.value for k in n.keywords]
            msg = ' '.join(text_of(a) for a in args if is_str(a))
            names = ' '.join(x.id for a in args for x in ast.walk(a) if isinstance(x, ast.Name))
            conds = [a for a in n.args if not is_str(a)]
        elif isinstance(n, ast.Assert):
            msg = text_of(n.msg) if n.msg is not None else ''
            names = ' '.join(x.id for x in ast.walk(n.test) if isinstance(x, ast.Name))
            conds = [n.test]
        else:
            continue
        if conds and (WORD.search(msg) or WORD.search(names)):
            out.append((n, msg, conds))
    return out


def judge(path, text, added, allow, stats):
    """-> [(line, message)] for one file."""
    if not WORD.search(text):
        return []
    try:
        tree = ast.parse(text)
    except SyntaxError:
        return []
    mod = Module(tree)
    if mod.self_contained():
        stats['self_contained'] = stats.get('self_contained', 0) + 1
        return []
    hits = []
    for node, msg, conds in twin_checks(mod):
        lo, hi = node.lineno, getattr(node, 'end_lineno', node.lineno)
        if added is not None and not any(lo <= x <= hi for x in added):
            continue
        stats['checks'] = stats.get('checks', 0) + 1
        if any(fnmatch.fnmatch(path, g) and (s == '*' or s in msg) for g, s, _r in allow) or PRECONDITION.search(msg):
            continue
        scopes = mod.scopes_of(node)
        if mod.guarded(node):
            continue
        res = [mod.reach(c, scopes) for c in conds]
        if all(r is False for r in res):
            reads = sorted({x.id for c in conds for x in ast.walk(c) if isinstance(x, ast.Name)})
            hits.append((lo, '"%s" never reaches the module under test (%s): its condition reads only the test\'s own data and stdlib calls (reads: %s)'
                         % (re.sub(r'\s+', ' ', msg)[:70], ', '.join(sorted(mod.mods)) or 'subprocess', ', '.join(reads)[:80])))
    return hits


def load_allow(path=ALLOW_FILE):
    rows = []
    if os.path.exists(path):
        for i, raw in enumerate(open(path, encoding='utf-8'), 1):
            s = raw.strip()
            if not s or s.startswith('#'):
                continue
            p = [x.strip() for x in s.split('|')]
            if len(p) < 3 or not p[2]:
                raise SystemExit('%s:%d: an allow row is `path-glob | text in the message or * | reason` (the reason is mandatory)' % (path, i))
            rows.append((p[0], p[1], p[2]))
    return rows


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default=REPO)
    ap.add_argument('--base', default=None)
    ap.add_argument('--tree', default=None)
    ap.add_argument('--staged', action='store_true')
    ap.add_argument('--all', action='store_true')
    ap.add_argument('--blob', action='append', default=[])
    ap.add_argument('--allow', default=ALLOW_FILE)
    a = ap.parse_args(argv)
    root = os.path.abspath(a.root)
    blobs = [tuple(b.split(':', 1)) for b in a.blob]
    scope = ds.Scope(root, a.base, a.tree, a.staged, blobs)
    allow = load_allow(a.allow)
    try:
        added = scope.added()
        if a.all:
            paths = [p for p in scope.tracked(('tools/', 'src/', 'android/', 'probes/'))]
        elif blobs:
            paths = [p for _r, p in blobs]
        else:
            paths = sorted(added)
        stats, hits, n = {}, [], 0
        for p in paths:
            if not p.endswith('.py'):
                continue
            rev = next((r for r, q in blobs if q == p), None)
            text = scope.text(p, rev) if rev else scope.text(p)
            if text is None:
                continue
            n += 1
            only = None if (a.all or blobs) else set(added.get(p, []))
            for line, msg in judge(p, text, only, allow, stats):
                hits.append('%s:%d: %s' % (p, line, msg))
    except ds.ScopeError as e:
        print('twin_lint: could not run: %s' % e)
        return 2
    for h in hits:
        print(h)
    note = '%d .py file(s), %d twin check(s) judged, %d self-testing file(s) skipped' % (n, stats.get('checks', 0), stats.get('self_contained', 0))
    if hits:
        print('twin_lint: %d twin(s) that cannot fail (the planted input must go through the code under test); %s' % (len(hits), note))
        return 1
    print('twin_lint: none; %s' % note)
    return 0


if __name__ == '__main__':
    sys.exit(main())
