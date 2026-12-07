r"""out_reader_lint (S111 OUTREAD 2026-11-29): a tool that READS an artefact under out\ must rebuild it when it is missing or stale.

out\ is scratch: tools\harness\tidy.py clears it at every session end except tools\harness\tidy_out.py ALLOW (imported here, never copied), the exact
paths of tools\harness\keep_list.txt, and the paths a check script names (*check* / *selftest* / *oracle* / *gate* modules: tidy rule iii, mirrored by
CHECK_NAME below). A reader of anything else silently loses its data after a tidy or on a fresh checkout (three cases on 2026-11-29: q answer ->
gamediff_leads.txt, qshaderdiff -> shadermap\diff.json, qfieldjoin -> feed\feed_keyed.tsv; docs\LESSONS.md "A tool that reads something under out\ ...").

THE AUDIT (static, ast; no import of the modules). Per tools\**\*.py module:
  path     a string constant (whole value, no space) that holds out/..., an os.path.join(..., 'out', 'a', 'b') / Path / 'out' / 'a' chain of constants, or an
           f-string of those; cut at the first segment with % { *; 'out/x' alone is a folder name and is judged only when it is not the ancestor of a held tree.
  holds    a function (or the module body) HOLDS a path when it contains it, uses the module-level constant / local variable bound to it, calls a function
           of the module that holds it, or uses `othermodule.CONST` / `from othermodule import CONST` of another module's constant.
  read     a function that holds the path AND calls open(read mode) / read_text / read_bytes / .read / json|np|pickle .load / exists / isfile / getmtime /
           stat / listdir / scandir / glob / rglob / iterdir / walk / read_csv / sqlite3 connect / ZipFile.
  make     a function that holds the path AND writes (open w/a/x, write_text, write, dump, to_csv, save, copy, move, rename, replace, makedirs, touch) or runs a
           subprocess (the maker is then the child).
Verdict per (module, path):
  HELD     on ALLOW / keep list / named by a check module, or an ancestor of a held tree: tidy keeps it, nothing to rebuild.
  WRITER   the module only writes it.
  MAKER    the module reads AND writes it (it is its own maker: the one place that makes and reads it).
  REBUILD  a reader with a DECLARED rebuild (below) that names a real function the module also references.
  MEASURE  a reader of a RUN's output (a measurement, read in the session that made it) with a DECLARED measurement resolver (below).
  HAZARD   a reader of a tidied path with none of these: FAIL.
THE MECHANISM (my choice): a module-level literal dict
    OUT_REBUILDS = {'out/feed/feed_keyed.tsv': 'qfeed.run'}       # path (or a folder prefix) -> `module.function` / `module.Class.method`
The lint checks that `module` is one tools\**\module.py (unique), that the function exists in it, that the declaring module references that function's name
(a call, import or attribute outside the dict) and that the key is an out/ path. A declaration with a missing function FAILS even if nothing hazardous
is declared; a declaration keyed on a path the module does not read is not an error (a module may rebuild a folder).
THE MEASUREMENT CLASS (S115 OUTREADER; main session's decision: out\ is scratch, cleared at session end, so a run's output is read in the session that
made it). No Python function can remake a phone run, a watch run or a bench CSV, so OUT_REBUILDS cannot name one. Instead:
    OUT_MEASUREMENTS = {'out/android/runs': 'run_dir'}          # path (or a folder prefix) -> `function` of this module, or `module.function`
The named function is the one that resolves the run's folder or file: it must exist, take a parameter (the run id / folder / file comes FROM THE
CALLER'S ARGUMENTS) and be loud when the folder is missing: a raise / sys.exit anywhere in it, or a branch on the absence (a `not ...` or an
exists / isfile / isdir / glob test) that says so in a message (a call or a return carrying text). A tool that reads a FIXED out\ path by itself (no
parameter) or that silently continues on a missing folder (no message) is a declaration problem: FAIL. A `module.function` resolver of another
module (one tools\**\module.py) is also referenced by the declaring module.
Every HAZARD FAILS (the one-week grace of S111 ended 2026-12-06).
    py -I tools\lint\out_reader_lint.py [--root ROOT] [--table] [--selftest]      exit 1 on a FAIL
"""
import ast
import importlib.util
import os
import re
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
CHECK_NAME = re.compile(r'check|selftest|oracle|gate', re.I)       # tidy rule iii: the out paths a check script names are held
SKIP_DIRS = {'__pycache__', 'node_modules', '.git'}
SKIP_MODULES = {'tidy.py', 'tidy_out.py', 'out_reader_lint.py'}     # the tidy itself walks out\ whole
DECLARATIONS = {'OUT_REBUILDS', 'OUT_MEASUREMENTS'}
EXIST_CALLS = {'exists', 'isfile', 'isdir', 'is_dir', 'is_file', 'glob', 'iglob', 'listdir'}

READ_ATTRS = {'read_text', 'read_bytes', 'read', 'readlines', 'readline', 'load', 'exists', 'isfile', 'isdir', 'getmtime', 'getsize', 'stat', 'listdir',
              'scandir', 'glob', 'iglob', 'rglob', 'iterdir', 'walk', 'read_csv', 'connect', 'DictReader', 'loadtxt', 'fromfile', 'memmap', 'ZipFile', 'read_json'}
WRITE_ATTRS = {'write_text', 'write_bytes', 'write', 'writelines', 'dump', 'to_csv', 'to_json', 'savez', 'save', 'savetxt', 'copy', 'copyfile', 'copy2', 'move',
               'rename', 'makedirs', 'touch', 'copytree'}
QUALIFIED_WRITES = {'subprocess': {'run', 'Popen', 'check_call', 'check_output', 'call'}, 'shutil': {'copy', 'copyfile', 'copy2', 'move', 'copytree'},
                    'os': {'replace', 'rename'}}      # names that str / dict methods share are a write only with their module in front


def _tidy_out(root):
    for base in (root, REPO):
        p = os.path.join(base, 'tools', 'harness', 'tidy_out.py')
        if os.path.isfile(p):
            spec = importlib.util.spec_from_file_location('tidy_out_for_lint', p)
            m = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(m)
            return m, base
    raise SystemExit('out_reader_lint: tools\\harness\\tidy_out.py not found')


# ------------------------------------------------------------------------------------------------------------------------ path extraction
OUT_STR = re.compile(r'(?:^|/)out/([^\s\'"]+)$')


def _clean(rel):
    """'a/b/%s/c' -> 'out/a/b' (cut at the first variable segment); None when nothing stable is left."""
    segs = []
    for s in re.split(r'/+', rel.replace('\\', '/')):
        if not s or any(c in s for c in '%{*?<>$'):
            break
        segs.append(s)
    return ('out/' + '/'.join(segs).lower()) if segs else None


def _const_path(text):
    if not isinstance(text, str) or not text or len(text) > 300 or re.search(r'\s', text):
        return None
    m = OUT_STR.search(text.replace('\\', '/'))
    return _clean(m.group(1)) if m else None


def _fstring_text(node):
    return ''.join(v.value if isinstance(v, ast.Constant) and isinstance(v.value, str) else '{}' for v in node.values)


def _chain_path(items):
    """items = the flattened operands of a join / Div chain: the constants after an exact 'out' operand."""
    for i, it in enumerate(items):
        if isinstance(it, ast.Constant) and it.value == 'out':
            segs = []
            for nxt in items[i + 1:]:
                if isinstance(nxt, ast.Constant) and isinstance(nxt.value, str):
                    segs.append(nxt.value)
                else:
                    break
            return _clean('/'.join(segs)) if segs else None
    return None


def _flatten_div(n):
    if isinstance(n, ast.BinOp) and isinstance(n.op, ast.Div):
        return _flatten_div(n.left) + _flatten_div(n.right)
    return [n]


def paths_in(node):
    """Every out/ path the subtree `node` names (no scope logic)."""
    found = set()
    for n in ast.walk(node):
        p = None
        if isinstance(n, ast.Constant) and isinstance(n.value, str):
            p = _const_path(n.value)
        elif isinstance(n, ast.JoinedStr):
            p = _const_path(_fstring_text(n))
        elif isinstance(n, ast.Call) and ((isinstance(n.func, ast.Attribute) and n.func.attr == 'join') or (isinstance(n.func, ast.Name) and n.func.id == 'join')):
            p = _chain_path(n.args)
        elif isinstance(n, ast.BinOp) and isinstance(n.op, ast.Div):
            p = _chain_path(_flatten_div(n))
        if p:
            found.add(p)
    return found


# ------------------------------------------------------------------------------------------------------------------------ one module
def _mode_writes(call):
    mode = None
    if len(call.args) > 1 and isinstance(call.args[1], ast.Constant):
        mode = call.args[1].value
    for kw in call.keywords:
        if kw.arg == 'mode' and isinstance(kw.value, ast.Constant):
            mode = kw.value.value
    return isinstance(mode, str) and any(c in mode for c in 'wax+')


def ops_of(node):
    """(reads, writes) bools of the calls in the subtree."""
    r = w = False
    for n in ast.walk(node):
        if not isinstance(n, ast.Call):
            continue
        name = n.func.attr if isinstance(n.func, ast.Attribute) else (n.func.id if isinstance(n.func, ast.Name) else '')
        if name == 'open':
            if _mode_writes(n):
                w = True
            else:
                r = True
        elif name in READ_ATTRS:
            r = True
        elif name in WRITE_ATTRS and name not in ('copy', 'move'):
            w = True
        elif isinstance(n.func, ast.Attribute) and isinstance(n.func.value, ast.Name) and name in QUALIFIED_WRITES.get(n.func.value.id, ()):
            w = True
        elif isinstance(n.func, ast.Name) and name == 'Popen':
            w = True
    return r, w


class Mod:
    """One parsed module: its functions' held paths and ops, its declared rebuilds."""

    def __init__(self, path, rel, tree):
        self.path, self.rel, self.tree = path, rel, tree
        self.stem = os.path.splitext(os.path.basename(path))[0]
        self.rebuilds = {}            # key path -> 'module.func'
        self.measures = {}            # key path -> 'func' (this module) or 'module.func': the measurement resolver
        self.rebuild_node_ids = set()
        self.consts = {}              # module-level NAME -> set(paths)
        self.funcs = {}               # qualified name -> [node, held paths, reads, writes, called names, used names]
        self.imports = {}             # local name -> module stem it came from (from m import NAME / import m as x)
        self.attr_uses = {}
        self._scan()

    def _scan(self):
        body = self.tree.body
        for st in body:
            if isinstance(st, (ast.Assign, ast.AnnAssign)):
                tg = st.targets if isinstance(st, ast.Assign) else [st.target]
                names = [t.id for t in tg if isinstance(t, ast.Name)]
                decl = DECLARATIONS.intersection(names)
                if decl and isinstance(st.value, ast.Dict):
                    into = self.rebuilds if 'OUT_REBUILDS' in decl else self.measures
                    for k, v in zip(st.value.keys, st.value.values):
                        if isinstance(k, ast.Constant) and isinstance(v, ast.Constant) and isinstance(k.value, str) and isinstance(v.value, str):
                            into[k.value.replace('\\', '/').strip('/').lower()] = v.value
                    for n in ast.walk(st.value):
                        self.rebuild_node_ids.add(id(n))
                    continue
                if st.value is not None:
                    ps = self._paths(st.value)
                    for nm in names:
                        if ps:
                            self.consts.setdefault(nm, set()).update(ps)
            if isinstance(st, ast.ImportFrom) and st.module:
                for a in st.names:
                    self.imports[a.asname or a.name] = st.module.split('.')[-1]
        for n in ast.walk(self.tree):       # imports anywhere
            if isinstance(n, ast.ImportFrom) and n.module:
                for a in n.names:
                    self.imports[a.asname or a.name] = n.module.split('.')[-1]
        self._collect(body, '')

    def _paths(self, node):
        found = set()
        for n in ast.walk(node):
            if id(n) in self.rebuild_node_ids:
                return set()
        return paths_in(node)

    def _collect(self, body, prefix):
        module_stmts = []
        for st in body:
            if isinstance(st, (ast.FunctionDef, ast.AsyncFunctionDef)):
                self._func(st, prefix + st.name)
            elif isinstance(st, ast.ClassDef):
                self._collect(st.body, prefix + st.name + '.')
            else:
                module_stmts.append(st)
        if not prefix and module_stmts:
            wrapper = ast.Module(body=module_stmts, type_ignores=[])
            self._func(wrapper, '<module>')

    def _func(self, node, qname):
        held, called, used = set(), set(), set()
        for n in ast.walk(node):
            if id(n) in self.rebuild_node_ids:
                continue
            if isinstance(n, ast.Name):
                used.add(n.id)
            elif isinstance(n, ast.Attribute):
                used.add(n.attr)
                if isinstance(n.value, ast.Name):
                    self.attr_uses.setdefault(qname, set()).add((n.value.id, n.attr))
            if isinstance(n, ast.Call):
                called.add(n.func.attr if isinstance(n.func, ast.Attribute) else (n.func.id if isinstance(n.func, ast.Name) else ''))
        if isinstance(node, ast.Module):
            skip = set()
            for st in node.body:
                if isinstance(st, (ast.Assign, ast.AnnAssign)) and any(isinstance(t, ast.Name) and t.id in DECLARATIONS for t in (st.targets if isinstance(st, ast.Assign) else [st.target])):
                    skip.add(id(st))
            parts = [st for st in node.body if id(st) not in skip]
            for st in parts:
                held |= self._paths(st)
            r = w = False
            for st in parts:
                a, b = ops_of(st)
                r, w = r or a, w or b
        else:
            held = self._paths(node)
            r, w = ops_of(node)
        self.funcs[qname] = {'held': held, 'r': r, 'w': w, 'called': called, 'used': used, 'node': node}
        for n in ast.walk(node):         # nested defs are their own functions too (the outer already holds them)
            if n is not node and isinstance(n, (ast.FunctionDef, ast.AsyncFunctionDef)):
                pass


def load_modules(root):
    mods = []
    import warnings
    warnings.simplefilter('ignore')      # old modules hold bad escapes in strings: parse quietly
    for dirpath, dirnames, files in os.walk(os.path.join(root, 'tools')):
        dirnames[:] = sorted(d for d in dirnames if d not in SKIP_DIRS)
        for f in sorted(files):
            if not f.endswith('.py') or f in SKIP_MODULES:
                continue
            p = os.path.join(dirpath, f)
            try:
                with open(p, encoding='utf-8', errors='replace') as fh:
                    tree = ast.parse(fh.read(), p)
            except (SyntaxError, ValueError, OSError):
                continue
            mods.append(Mod(p, os.path.relpath(p, root).replace('\\', '/'), tree))
    return mods


# ------------------------------------------------------------------------------------------------------------------------ the audit
def propagate(mods):
    """held sets grow through calls inside a module and through `othermodule.CONST` / imported CONST."""
    by_stem = {}
    for m in mods:
        by_stem.setdefault(m.stem, []).append(m)
    for m in mods:
        short = {q.split('.')[-1]: q for q in m.funcs}
        for q, fn in m.funcs.items():       # constants of this module and of other modules
            for nm in fn['used']:
                if nm in m.consts:
                    fn['held'] |= m.consts[nm]
                src = m.imports.get(nm)
                if src and src != m.stem:
                    for o in by_stem.get(src, []):
                        fn['held'] |= o.consts.get(nm, set())
            for base, attr in m.attr_uses.get(q, ()):
                for o in by_stem.get(base, []):
                    fn['held'] |= o.consts.get(attr, set())
        for _ in range(4):                  # calls inside the module
            changed = False
            for q, fn in m.funcs.items():
                for c in fn['called']:
                    t = short.get(c)
                    if t and t != q:
                        add = m.funcs[t]['held'] - fn['held']
                        if add:
                            fn['held'] |= add
                            changed = True
            if not changed:
                break


def named_by_checks(mods, tidy_out):
    """tidy rule iii: the exact out paths a check module names are held."""
    out = {}
    for m in mods:
        if CHECK_NAME.search(os.path.basename(m.path)):
            for fn in m.funcs.values():
                for p in fn['held']:
                    if not tidy_out.container_reason(p):      # tidy: a container named by a check protects nothing
                        out[p] = m.rel
    return out


def find_func(mods, spec):
    """'module.func' / 'module.Class.method' -> (Mod, qname) or None."""
    parts = spec.split('.')
    if len(parts) < 2:
        return None
    cands = [m for m in mods if m.stem == parts[0]]
    if len(cands) != 1:
        return None
    q = '.'.join(parts[1:])
    return (cands[0], q) if q in cands[0].funcs else None


# ------------------------------------------------------------------------------------------------------------------------ the measurement class
def _is_message(n):
    """text a person reads: an f-string, a '...' % x, a '...'.format(), or a constant with a space in it."""
    if isinstance(n, ast.JoinedStr):
        return True
    if isinstance(n, ast.BinOp) and isinstance(n.op, ast.Mod) and isinstance(n.left, ast.Constant) and isinstance(n.left.value, str):
        return True
    if isinstance(n, ast.Constant) and isinstance(n.value, str) and ' ' in n.value:
        return True
    return isinstance(n, ast.Call) and isinstance(n.func, ast.Attribute) and n.func.attr == 'format'


def _says(stmts):
    for st in stmts:
        for n in ast.walk(st):
            if isinstance(n, ast.Call) and any(_is_message(x) for x in list(n.args) + [k.value for k in n.keywords]):
                return True
            if isinstance(n, ast.Return) and n.value is not None and _is_message(n.value):
                return True
    return False


def _absence_test(test):
    for n in ast.walk(test):
        if isinstance(n, ast.UnaryOp) and isinstance(n.op, ast.Not):
            return True
        if isinstance(n, ast.Call):
            name = n.func.attr if isinstance(n.func, ast.Attribute) else (n.func.id if isinstance(n.func, ast.Name) else '')
            if name in EXIST_CALLS:
                return True
    return False


def is_loud(node):
    """a raise / sys.exit / SystemExit anywhere, or a branch on the absence that says so."""
    for n in ast.walk(node):
        if isinstance(n, ast.Raise):
            return True
        if isinstance(n, ast.Call):
            f = n.func
            if (isinstance(f, ast.Name) and f.id in ('exit', 'SystemExit')) or (isinstance(f, ast.Attribute) and f.attr == 'exit' and isinstance(f.value, ast.Name) and f.value.id == 'sys'):
                return True
        if isinstance(n, ast.If) and _absence_test(n.test) and (_says(n.body) or _says(n.orelse)):
            return True
    return False


def takes_argument(node):
    if not isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef)):
        return False
    a = node.args
    names = [x.arg for x in list(a.posonlyargs) + list(a.args) + list(a.kwonlyargs)] + ([a.vararg.arg] if a.vararg else [])
    return any(nm not in ('self', 'cls') for nm in names)


def measure_check(mods, m, spec):
    """-> None when `spec` (an OUT_MEASUREMENTS value of module m) names a real, argument-taking, loud resolver; else why not."""
    if spec in m.funcs:
        hit = (m, spec)
    else:
        hit = find_func(mods, spec)
        if hit and hit[0] is not m:
            used = set()
            for fn in m.funcs.values():
                used |= fn['used'] | fn['called']
            if spec.split('.')[-1] not in used:
                return 'names %s, but the module never references it (the resolver must be the one it calls)' % spec
    if not hit:
        return 'names no real function (a function of this module, or module.function of one tools\\**\\module.py)'
    node = hit[0].funcs[hit[1]]['node']
    if not takes_argument(node):
        return '%s takes no parameter: it reads a FIXED out\\ path by itself (a measurement comes from the caller\'s arguments)' % spec
    if not is_loud(node):
        return '%s continues silently when the folder is missing (raise / sys.exit, or say so in a message)' % spec
    return None


def audit(root):
    """-> (rows, problems). row = (module rel, path, verdict, note)."""
    tidy_out, base = _tidy_out(root)
    keep, _kp = tidy_out.load_keep_list(os.path.join(base, 'tools', 'harness', 'keep_list.txt'))
    mods = load_modules(root)
    propagate(mods)
    held = tidy_out.HeldIndex(version='', keep=keep, named=named_by_checks(mods, tidy_out))
    rows, problems = [], []
    for m in mods:
        for key, spec in m.rebuilds.items():
            if not key.startswith('out/'):
                problems.append('%s: OUT_REBUILDS key %r is not an out/ path' % (m.rel, key))
            hit = find_func(mods, spec)
            if not hit:
                problems.append('%s: OUT_REBUILDS %r -> %r names no real function (module.function must be one tools\\**\\module.py def)' % (m.rel, key, spec))
                continue
            tail = spec.split('.')[-1]
            used = set()
            for fn in m.funcs.values():
                used |= fn['used'] | fn['called']
            if tail not in used and hit[0] is not m:
                problems.append('%s: OUT_REBUILDS %r -> %r, but the module never references %s (a declared rebuild must be the one it calls)' % (m.rel, key, spec, tail))
        for key, spec in m.measures.items():
            if not key.startswith('out/'):
                problems.append('%s: OUT_MEASUREMENTS key %r is not an out/ path' % (m.rel, key))
            why = measure_check(mods, m, spec)
            if why:
                problems.append('%s: OUT_MEASUREMENTS %r -> %r %s' % (m.rel, key, spec, why))
        paths = {}
        for q, fn in m.funcs.items():
            for p in fn['held']:
                d = paths.setdefault(p, {'r': False, 'w': False})
                d['r'] |= fn['r']
                d['w'] |= fn['w']
        for p, d in sorted(paths.items()):
            if len(p.split('/')) < 2:
                continue
            if held.why(p) or held.ancestor(p):
                if d['r']:
                    rows.append((m.rel, p, 'HELD', held.why(p) or 'container of a held tree'))
                continue
            if not d['r']:
                rows.append((m.rel, p, 'WRITER', ''))
            elif d['w']:
                rows.append((m.rel, p, 'MAKER', 'reads and writes it'))
            else:
                dec = [spec for k, spec in m.rebuilds.items() if p.startswith(k) or k.startswith(p)]
                mdec = [spec for k, spec in m.measures.items() if p.startswith(k) or k.startswith(p)]
                if dec and find_func(mods, dec[0]):
                    rows.append((m.rel, p, 'REBUILD', dec[0]))
                elif mdec and measure_check(mods, m, mdec[0]) is None:
                    rows.append((m.rel, p, 'MEASURE', mdec[0]))
                else:
                    rows.append((m.rel, p, 'HAZARD', 'reads a tidied path, no rebuild declared (OUT_REBUILDS = {%r: "module.function"}; a run\'s output: '
                                                         'OUT_MEASUREMENTS = {%r: "function"} naming the loud resolver that takes the run from its arguments)' % (p, p)))
    return rows, problems


MEASURE_SRC = ("import os\nOUT_MEASUREMENTS = {'out/android/runs': 'run_dir'}\ndef run_dir(run):\n    d = os.path.join('x', 'out', 'android', 'runs', run)\n"
               "    if not os.path.isdir(d):\n        %s\n    return d\ndef go(run):\n    return open(os.path.join(run_dir(run), 'a.csv')).read()\n")


def selftest():
    fails = []
    base_keep = os.path.join(REPO, 'tools', 'harness', 'keep_list.txt')
    cases = [
        # (label, {relpath: source}, want 'FAIL' or 'PASS')
        ('reader with no rebuild', {'tools/q/qa.py': "import os, json\nP = os.path.join('x', 'out', 'feed', 'a.tsv')\ndef go():\n    return open(P).read()\n"}, 'FAIL'),
        ('reader, declared real rebuild', {'tools/q/qa.py': "import os\nOUT_REBUILDS = {'out/feed/a.tsv': 'qmk.make'}\nimport qmk\nP = os.path.join('x', 'out', 'feed', 'a.tsv')\ndef go():\n    qmk.make()\n    return open(P).read()\n",
                                         'tools/q/qmk.py': "def make():\n    pass\n"}, 'PASS'),
        ('declared rebuild names a function that does not exist', {'tools/q/qa.py': "import os\nOUT_REBUILDS = {'out/feed/a.tsv': 'qmk.nothing'}\nP = os.path.join('x', 'out', 'feed', 'a.tsv')\ndef go():\n    return open(P).read()\n",
                                                                  'tools/q/qmk.py': "def make():\n    pass\n"}, 'FAIL'),
        ('allowlisted path (out/harness/index)', {'tools/q/qa.py': "import os\nP = os.path.join('x', 'out', 'harness', 'index', 'a.db')\ndef go():\n    return open(P).read()\n"}, 'PASS'),
        ('reader through a variable and a helper', {'tools/q/qa.py': "P = 'out/feed/a.tsv'\ndef path():\n    return P\ndef go():\n    return open(path()).read()\n"}, 'FAIL'),
        ('reader through an imported constant', {'tools/q/qa.py': "import qb\ndef go():\n    return open(qb.OUT).read()\n", 'tools/q/qb.py': "OUT = 'out/feed/a.tsv'\n"}, 'FAIL'),
        ('own maker (reads and writes)', {'tools/q/qa.py': "P = 'out/feed/a.tsv'\ndef go():\n    open(P, 'w').write('x')\n    return open(P).read()\n"}, 'PASS'),
        ('writer only', {'tools/q/qa.py': "P = 'out/feed/a.tsv'\ndef go():\n    open(P, 'w').write('x')\n"}, 'PASS'),
        ('path named by a check module is held', {'tools/q/qa.py': "def go():\n    return open('out/feed/a.tsv').read()\n", 'tools/q/qa_check.py': "P = 'out/feed/a.tsv'\n"}, 'PASS'),
        # S115 OUTREADER: the measurement class
        ('fixed-path run reader, nothing declared', {'tools/q/qa.py': "import os\nD = os.path.join('x', 'out', 'android', 'runs', '007')\ndef go():\n    return open(os.path.join(D, 'a.csv')).read()\n"}, 'FAIL'),
        ('measurement: run folder from the argument, loud when missing', {'tools/q/qa.py': MEASURE_SRC % "raise SystemExit('qa: no run folder %s' % d)"}, 'PASS'),
        ('measurement: run folder from the argument, silently continues', {'tools/q/qa.py': MEASURE_SRC % "return None"}, 'FAIL'),
        ('measurement: absence said in the returned text', {'tools/q/qa.py': MEASURE_SRC % "return 'NOT RECORDED (no %s)' % d"}, 'PASS'),
        ('measurement declared on a fixed-path function (no argument)', {'tools/q/qa.py': "import os\nOUT_MEASUREMENTS = {'out/android/runs': 'run_dir'}\ndef run_dir():\n    d = os.path.join('x', 'out', 'android', 'runs', '007')\n"
                                                                                         "    if not os.path.isdir(d):\n        raise SystemExit('no %s' % d)\n    return d\ndef go():\n    return open(run_dir()).read()\n"}, 'FAIL'),
        ('measurement declared on a function that does not exist', {'tools/q/qa.py': (MEASURE_SRC % "return None").replace("'run_dir'}", "'nothing'}")}, 'FAIL'),
        ('measurement resolver of another module (loud), referenced', {'tools/q/qa.py': "import os\nimport qb\nOUT_MEASUREMENTS = {'out/android/runs': 'qb.resolve'}\nD = os.path.join('x', 'out', 'android', 'runs')\n"
                                                                                                    "def go(run):\n    return open(qb.resolve(run, D)).read()\n",
                                                                         'tools/q/qb.py': "import os\ndef resolve(run, d):\n    p = os.path.join(d, run)\n    if not os.path.exists(p):\n        raise SystemExit('no %s' % p)\n    return p\n"}, 'PASS'),
    ]
    for label, files, want in cases:
        with tempfile.TemporaryDirectory() as td:
            for rel, src in files.items():
                p = os.path.join(td, *rel.split('/'))
                os.makedirs(os.path.dirname(p), exist_ok=True)
                with open(p, 'w', encoding='utf-8', newline='\n') as fh:
                    fh.write(src)
            rows, problems = audit(td)
            bad = [r for r in rows if r[2] == 'HAZARD']
            got = 'FAIL' if (bad or problems) else 'PASS'
            if got != want:
                fails.append('%s: got %s wanted %s (%s %s)' % (label, got, want, bad[:1], problems[:1]))
    print('out_reader_lint selftest (%d twins): %s' % (len(cases), 'PASS' if not fails else 'FAIL ' + '; '.join(fails)))
    return 1 if fails else 0


def main(argv):
    if '--selftest' in argv:
        return selftest()
    root = REPO
    if '--root' in argv:
        root = argv[argv.index('--root') + 1]
    rows, problems = audit(root)
    if '--table' in argv:
        for r in rows:
            print('%-8s %-52s %-44s %s' % (r[2], r[0], r[1], r[3]))
    haz = [r for r in rows if r[2] == 'HAZARD']
    for r in haz:
        print('FAIL %s reads %s: %s' % (r[0], r[1], r[3]))
    for p in problems:
        print('FAIL ' + p)
    counts = {}
    for r in rows:
        counts[r[2]] = counts.get(r[2], 0) + 1
    print('out_reader_lint: %s; %d problem(s)' % (', '.join('%d %s' % (v, k) for k, v in sorted(counts.items())), len(problems)))
    return 1 if problems or haz else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
