r"""S111 STRUCTCUT: the rows of check.py live one per file in tools\handback\rows\NAME.toml (the shape of tools\q\verbs\*.toml), never in a list: a lane that adds a row
adds a NEW file and touches no line another lane touches (LINT_ROWS and GATES conflicted on three merges in one day).

A row file (TOML, name = the file's stem):
  name         the row's name (the --only / --list / HANDBACK name); must equal the file stem
  reads        the one line `check.py --list` prints (what the row looks at)
  order        sort key (default 1000): rows run / print in (order, name) order; the S111 rows hold 10, 20 ... in their old list order, a new row needs none
  -- a lint script row: --
  script       the lint's path in the repo, run as `py -I SCRIPT --root ROOT` (exit 0 PASS, 1 FAIL, 2 / crash / usage / timeout BLOCKED)
  rooted       false = no --root argument, cwd = the tree (default true)
  timeout      seconds (default 120)
  with_base    true = also `--base BASE` (a lint that reads the diff; default false)
  -- or an in-process row: --
  func         the row's function, `check.py` function name, or `module:function` for a function in a module of tools\handback; it takes the Change, returns a Result
  arg          optional: func(arg) returns the row's function (check_cdf)
  -- the gate (optional; no gate = the row runs on every invocation): --
  gate         a function of check_gates.py (or `module:function`): gate(change) = the first input path in the diff, None = SKIP; `coarse` = any path outside
               docs\, .claude\, db\, out\ and *.md; `cdf` = a code-diff extractor (gate_arg = its name, gate_any_src = every src code file is an input)
A change to the row's own file runs that row even if its gate holds no input in the diff. 0 game runs."""
import os
import sys
import tomllib

ROWS_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'rows')
KEYS = {'name', 'reads', 'order', 'script', 'rooted', 'timeout', 'with_base', 'func', 'arg', 'gate', 'gate_arg', 'gate_any_src'}


def load(rows_dir=ROWS_DIR):
    """[spec dict] of every rows\\*.toml, sorted by (order, name). A malformed file raises ValueError naming it (a bad row is never a silently missing row)."""
    out, seen = [], set()
    for fn in sorted(os.listdir(rows_dir)):
        if not fn.endswith('.toml'):
            continue
        path = os.path.join(rows_dir, fn)
        try:
            with open(path, 'rb') as f:
                d = tomllib.load(f)
        except (OSError, tomllib.TOMLDecodeError) as e:
            raise ValueError('%s: %s' % (fn, e))
        stem = fn[:-5]
        bad = sorted(set(d) - KEYS)
        if bad:
            raise ValueError('%s: unknown key(s) %s' % (fn, ', '.join(bad)))
        if d.get('name') != stem:
            raise ValueError('%s: name = %r must equal the file stem %r' % (fn, d.get('name'), stem))
        if not isinstance(d.get('reads'), str) or not d['reads']:
            raise ValueError('%s: reads (the --list line) is missing' % fn)
        if ('script' in d) == ('func' in d):
            raise ValueError('%s: exactly one of script / func' % fn)
        if stem in seen:
            raise ValueError('%s: duplicate row' % fn)
        seen.add(stem)
        d.setdefault('order', 1000)
        out.append(d)
    out.sort(key=lambda d: (d['order'], d['name']))
    return out


def resolve(ref, ns):
    """A function named `name` (in ns, a module's globals) or `module:name` (a module on sys.path, tools\\handback first)."""
    if ':' in ref:
        mod, fn = ref.split(':', 1)
        if os.path.dirname(os.path.abspath(__file__)) not in sys.path:
            sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        return getattr(__import__(mod), fn)
    return ns[ref]
