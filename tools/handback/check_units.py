r"""S111 UNITROW: every offline unit runs somewhere. check.py's row `units` builds and runs the units whose sources the diff touches.

  py -I tools\handback\check_units.py --list        the units this tool knows (name, build script, source, skip reason)
  py -I tools\handback\check_units.py --selftest    planted unit pairs: a pass, a failing exe, a failing build, a twin whose touched header the unit does not include (not run)

A unit is found by convention: a build script `tools\**\build_X_unit.ps1` and the source `X_unit.cpp` beside it (else a `*_unit.cpp` the script names). Its exe is the first
`NAME.exe` the script names, in the folder the script sets as `$out` / `$outDir = Join-Path $repo 'out\...'` (tools\shadow: out\shadow), else out\tools. The unit's inputs are the script, the source and every file those reach: the quoted #include closure of the source
(resolved against the including file's folder, then src\, then the repo root, as the unit's own -I would) and every .cpp / .h / .inc path the script names (a unit that
lists more sources), and every .py a code line of it names with the sibling modules that .py imports (S115 UNITOBJS: tools\compile\unit_cc.py and unit_cache.py
build the unit).
A unit is run when the diff touches one of its inputs (a changed or deleted path): `pwsh -File build_X_unit.ps1` (timeout 600 s), then its exe from the repo root (timeout 300 s)
with the arguments the unit DECLARES in its own source (S111 UNITARGS), as comment lines of X_unit.cpp (the value is the whole rest of the line: put remarks on another line):
  // check-args: selftest            the arguments of the check run (no line = no arguments; the line with nothing after it = deliberately none)
  // check-cmd: py -I tools\x\y.py   instead of the exe: a driver command (it runs the exe itself; the exe is still built first)
  // check-needs: {main}\out\a\b     inputs that must exist (; separated); {game} / {dlc} used in the args are needed too. A missing one: the unit is listed "not run: <why>", not a FAIL
  placeholders: {game} = the main checkout's game_data\extracted, {dlc} = its game_data\dlc, {main} = the main checkout (a worktree sits under it), {root} = this tree
A unit with NO declaration whose bare run exits 2 or 3 (the usage codes) is BLOCKED "declare its check args" naming the unit: never a FAIL, never a PASS.
A build script that fails, a missing exe or a non-zero exit is a FAIL. A script that names the effects' 86 MB data unit (fx_spv_data.cpp) is
listed and never built here. check.py gates the row by the same inputs (check_gates.units). 0 game runs.
S115 FASTTESTS-C: the row prints each unit's build and run seconds, and a unit that passed on the same inputs before (tools\handback\unit_record.py: a record
keyed by the hash of its inputs, the clang and the row's code, in the main checkout's out\check_units\pass) is not rebuilt nor rerun. The full arm:
  py -I tools\handback\check_units.py --all         every runnable unit built and run, no record read (the slowest first in its table)"""
import os
import posixpath
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
T_BUILD, T_RUN = 600, 300
JOBS = 2   # a compile each: never more than two at once
NAME = re.compile(r'^build_(\w+_unit)\.ps1$')
QUOTED = re.compile(r'^[ \t]*#[ \t]*include[ \t]+"([^"]+)"', re.M)
PATHISH = re.compile(r'[\w.\\/-]+\.(?:cpp|h|inc)\b')
PYNAMED = re.compile(r'[\w.\\/-]+\.py\b')   # S115 UNITOBJS review: a .py a code line of the script runs (the unit_cc.py front end holds the shared flag rules)
PYIMPORT = re.compile(r'^[ \t]*(?:import|from)[ \t]+(\w+)', re.M)   # a .py input's own modules: an `import X` / `from X import` of a sibling X.py
EXE = re.compile(r'([\w.-]+)\.exe\b')
OUTDIR = re.compile(r"^[ \t]*\$(?:out|outDir)[ \t]*=[ \t]*Join-Path[ \t]+\$repo[ \t]+'(out[\\/][^']*)'", re.M)   # S111 POSTDEFAULTS: the folder a build script writes its exe into (tools\shadow: out\shadow)
SHADER_UNIT = 'fx_spv_data.cpp'
SKIP_WALK = {'out', '.git', 'game_data', 'thirdparty', 'node_modules', '.claude'}
# S115 CPROOF: a unit build script whose ONLY step runs one shared build script (build_pvr_unit.ps1 / build_model_slot_unit.ps1 -> build_rig.ps1, which compiles
# the whole rig and links every rig unit) is grouped with the other units of that script: the row runs the shared script ONCE (check: _run_group). A script that
# passes the shared one arguments (build_viewer_rdr_unit.ps1: -Backend rdr) or does anything else is built on its own, as before.
DELEGATE = re.compile(r"^[ \t]*&[ \t]*pwsh[ \t]+-NoProfile[ \t]+-File[ \t]+\(Join-Path[ \t]+\$PSScriptRoot[ \t]+'(build_\w+\.ps1)'\)[ \t]*$")
GUARD = re.compile(r"^[ \t]*(\$ErrorActionPreference[ \t]*=.*|if[ \t]*\(\$LASTEXITCODE[ \t]+-ne[ \t]+0\)[ \t]*\{[ \t]*throw\b.*\})[ \t]*$")
GROUP_SHARED = True     # (the selftest's twin turns it off: each unit then runs the shared script itself)
DEFAULT_SECS = 60.0     # the longest-first order: a unit with no pass record yet ranks ahead of the usual few-second unit


DECL = re.compile(r'^[ \t]*//[ \t]*check-(args|cmd|needs):(.*)$', re.M)
PLACE = re.compile(r'\{(game|dlc|main|root)\}')


class Unit:
    def __init__(self, name, ps1, cpp, exe, seeds, skip):
        self.name, self.ps1, self.cpp, self.exe, self.seeds, self.skip = name, ps1, cpp, exe, seeds, skip
        self.inputs = set()
        self.decl = None   # {'args': str, 'cmd': str, 'needs': str} of the check-* lines of the source (only the keys declared), None = no declaration
        self.shared = None   # S115 CPROOF: the shared build script this unit's script only runs ('tools/scene/build_rig.ps1'), None = its own build


def parse_decl(text):
    d = {k: v.strip() for k, v in DECL.findall(text or '')}
    return d or None


_MAIN = {}


def main_checkout(root):
    """The checkout that holds game_data / out\\captures: a worktree sits under .claude\\worktrees of it (git's common dir), else the tree itself."""
    if root not in _MAIN:
        m = root
        try:
            c = subprocess.run(['git', '-C', root, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True, timeout=20).stdout.strip()
            if c and os.path.isdir(c):
                m = os.path.dirname(os.path.normpath(c))
        except Exception:
            pass
        _MAIN[root] = m
    return _MAIN[root]


def fill(root, s):
    m = main_checkout(root)
    sub = {'game': os.path.join(m, 'game_data', 'extracted'), 'dlc': os.path.join(m, 'game_data', 'dlc'), 'main': m, 'root': root}
    return PLACE.sub(lambda x: sub[x.group(1)], s)


def missing_needs(root, decl):
    """[path] the declaration needs that do not exist: the check-needs paths and the {game} / {dlc} the args or the command use."""
    raw = [x for x in decl.get('needs', '').split(';') if x.strip()]
    for k in ('args', 'cmd'):
        raw += ['{%s}' % p for p in ('game', 'dlc') if '{%s}' % p in decl.get(k, '')]
    return [p for p in (fill(root, x.strip()) for x in raw) if not os.path.exists(p)]


def _read(root, rel):
    try:
        return open(os.path.join(root, rel.replace('/', os.sep)), encoding='utf-8', errors='replace').read()
    except OSError:
        return None


def closure(root, seeds, read=None):
    """Every path reached from the seeds through quoted #include lines (named even when absent: a deleted header is still an input)."""
    read = read or (lambda p: _read(root, p))
    seen, todo = set(), list(seeds)
    while todo:
        p = todo.pop()
        if p in seen:
            continue
        seen.add(p)
        if p.endswith('.py'):   # a front end's sibling modules (unit_cc.py -> unit_cache.py): what it builds with is the unit's input too
            for name in PYIMPORT.findall(read(p) or ''):
                sib = posixpath.join(posixpath.dirname(p), name + '.py')
                if os.path.isfile(os.path.join(root, sib.replace('/', os.sep))):
                    todo.append(sib)
            continue
        if not p.endswith(('.cpp', '.h', '.hpp', '.inc')):
            continue
        txt = read(p)
        if not txt:
            continue
        for inc in QUOTED.findall(txt):
            inc = inc.replace('\\', '/')
            cands = [posixpath.normpath(posixpath.join(posixpath.dirname(p), inc)), posixpath.normpath('src/' + inc), posixpath.normpath(inc)]
            hit = next((c for c in cands if os.path.isfile(os.path.join(root, c.replace('/', os.sep)))), cands[0])
            todo.append(hit)
    return seen


def discover(root, read=None):
    """[Unit] of the tree (sorted by name). `read(rel)` = the text of a tree file (None = absent), default: the files under root."""
    units = []
    for d, dirs, files in os.walk(os.path.join(root, 'tools')):
        dirs[:] = [x for x in dirs if x not in SKIP_WALK]
        for f in sorted(files):
            m = NAME.match(f)
            if not m:
                continue
            rel_dir = os.path.relpath(d, root).replace(os.sep, '/')
            ps1 = rel_dir + '/' + f
            txt = (read or (lambda p: _read(root, p)))(ps1) or ''
            name = m.group(1)
            cpp = rel_dir + '/' + name + '.cpp'
            code = '\n'.join(ln for ln in txt.splitlines() if not ln.lstrip().startswith('#'))   # (a comment that names a tool does not run it)
            named = [x.replace('\\', '/') for x in PATHISH.findall(txt) + PYNAMED.findall(code)]
            if not os.path.isfile(os.path.join(root, cpp.replace('/', os.sep))):
                own = [x for x in named if x.endswith('_unit.cpp')]
                cpp = rel_dir + '/' + posixpath.basename(own[0]) if own else None
            seeds = [ps1] + ([cpp] if cpp else [])
            for x in named:   # a source the script lists: beside the script, else from the repo root
                for c in (posixpath.join(rel_dir, posixpath.basename(x)) if '/' not in x else None, x):
                    if c and os.path.isfile(os.path.join(root, c.replace('/', os.sep))):
                        seeds.append(c)
                        break
            shared = _shared_script(rel_dir, code)   # S115 CPROOF: the one shared build script this unit's script only runs, else None
            if shared and os.path.isfile(os.path.join(root, shared.replace('/', os.sep))):
                seeds.append(shared)   # (an edit to it changes what the unit is built from)
            else:
                shared = None
            em = EXE.search(txt)
            skip = None
            if SHADER_UNIT in txt:
                skip = 'names the 86 MB shader data unit (%s): never built here' % SHADER_UNIT
            elif not cpp:
                skip = 'no %s.cpp beside the script and none named in it' % name
            elif not em:
                skip = 'the script names no exe'
            od = OUTDIR.search(txt)
            exe_dir = od.group(1).replace('\\', '/').rstrip('/') if od else 'out/tools'
            u = Unit(name, ps1, cpp, '%s/%s.exe' % (exe_dir, em.group(1) if em else name), seeds, skip)
            u.inputs = closure(root, seeds, read)
            u.shared = shared
            u.decl = parse_decl((read or (lambda p: _read(root, p)))(cpp)) if cpp else None
            units.append(u)
    if HERE not in sys.path:
        sys.path.insert(0, HERE)
    import py_units      # S111 FLOWWALK: the Python units (a selftest with a fixed input list: tools\handback\py_units.py)
    units += py_units.discover(root, Unit)
    return sorted(units, key=lambda u: u.name)


def _shared_script(rel_dir, code):
    """S115 CPROOF: 'DIR/build_X.ps1' when every code line of a unit's build script is the one argument-less call of that script beside it (DELEGATE) or a
    guard (GUARD), and X is not itself a unit's script; else None."""
    lines = [ln for ln in code.splitlines() if ln.strip()]
    calls = [m.group(1) for m in (DELEGATE.match(ln) for ln in lines) if m]
    if len(calls) != 1 or NAME.match(calls[0]) or not all(DELEGATE.match(ln) or GUARD.match(ln) for ln in lines):
        return None
    return rel_dir + '/' + calls[0]


def touched(units, paths):
    """[(unit, first touched input)] of the runnable units whose inputs hold a path of the diff."""
    out = []
    for u in units:
        if u.skip:
            continue
        hit = next((p for p in sorted(paths) if p in u.inputs), None)
        if hit:
            out.append((u, hit))
    return out


PS_TAB = re.compile(r'(?<=\S)[\t\r\f\v](?=\S)')          # a control character wedged between two non-blank characters: "out\tools" typed through a string that took \t for a tab
PY_ESC = re.compile(r'[\w.]\\[tnrfv][A-Za-z_]\w*')       # a path word followed by backslash-t / -n ...: "out\tools" in a non-raw python string
BUILD_SCRIPT = re.compile(r'^build_.*\.(ps1|py)$')


def script_path_escapes(text, name):
    """[(line, what)] where a build script's path got an escape: a TAB (or other control char) between two non-blank characters in a .ps1, a backslash-t / -n between path words in a .py
    (S111 UNITARGS: build_wrk_unit.ps1 wrote `out<TAB>oolswrk_unit.exe`: the unit's exe was never where the row looked). A .ps1 comment is flagged too (the exe name is read from it). In a
    .py only a NON-raw string literal counts (an r-string and a comment keep the backslash)."""
    if name.endswith('.ps1'):
        return [(i, 'tab / control character inside a path') for i, ln in enumerate(text.splitlines(), 1) if PS_TAB.search(ln)]
    import io
    import tokenize
    out = []
    try:
        for t in tokenize.generate_tokens(io.StringIO(text).readline):
            if t.type == tokenize.STRING and 'r' not in re.match(r'[A-Za-z]*', t.string).group(0).lower():
                for k, ln in enumerate(t.string.splitlines()):
                    if PY_ESC.search(ln):
                        out.append((t.start[0] + k, 'backslash-escape inside a path in a non-raw string: use a raw string or "/"'))
    except (tokenize.TokenError, IndentationError, SyntaxError):
        pass
    return out


def lint_scripts(root=REPO):
    """[(path, line, what)] over tools\\**\\build_*.ps1 / build_*.py."""
    out = []
    for d, dirs, files in os.walk(os.path.join(root, 'tools')):
        dirs[:] = [x for x in dirs if x not in SKIP_WALK]
        for f in sorted(files):
            if BUILD_SCRIPT.match(f):
                p = os.path.join(d, f)
                try:
                    txt = open(p, encoding='utf-8', errors='replace').read()
                except OSError:
                    continue
                out += [(os.path.relpath(p, root).replace(os.sep, '/'), n, w) for n, w in script_path_escapes(txt, f)]
    return out


def _shell():
    return shutil.which('pwsh') or shutil.which('powershell')


def run_unit(root, u, prebuilt=None):
    """(ok, reason, log tail): build script, then the exe from the repo root (a Python unit: its script, tools\\handback\\py_units.py).
    prebuilt = the unit of the same shared build script whose build already ran it (S115 CPROOF, _run_group): no build here; its header list is this unit's."""
    if getattr(u, 'py', False):
        import py_units
        return py_units.run(root, u)
    u.built = False
    exe = os.path.join(root, u.exe.replace('/', os.sep))
    if prebuilt is not None:
        u.secs = (0.0, 0.0)
        if not getattr(prebuilt, 'built', False):
            return False, 'the shared build %s failed (run for %s)' % (u.shared, prebuilt.name), ''
        if not os.path.isfile(exe):
            return False, 'the shared build %s wrote no %s' % (u.shared, u.exe), ''
        u.headers, u.built = getattr(prebuilt, 'headers', None), True
        return _run_built(root, u, exe)
    sh = _shell()
    if not sh:
        return None, 'no pwsh / powershell on PATH', ''
    ps1 = os.path.join(root, u.ps1.replace('/', os.sep))
    try:
        bad = script_path_escapes(open(ps1, encoding='utf-8', errors='replace').read(), os.path.basename(ps1))
    except OSError:
        bad = []
    if bad:
        return False, 'the build script %s line %d: %s' % (u.ps1, bad[0][0], bad[0][1]), ''
    try:
        if os.path.exists(exe):
            os.remove(exe)   # a stale exe is never run after a build that wrote none
    except OSError:
        pass
    t0 = time.time()
    u.secs = (0.0, 0.0)
    # S115 FASTTESTS-C review: the headers the compiler READ (clang appends each one to CC_PRINT_HEADERS_FILE): the pass record carries them, so a header
    # outside the quoted closure (an angle include in a -I folder: the mouse units' <rex/...> stubs, thirdparty) edited later voids the record
    import tempfile
    import unit_record
    fd, hdr_list = tempfile.mkstemp(prefix='hdrs_%s_' % u.name, suffix='.txt')
    os.close(fd)
    env = dict(os.environ, CC_PRINT_HEADERS='1', CC_PRINT_HEADERS_FILE=hdr_list)
    try:
        try:
            b = subprocess.run([sh, '-NoProfile', '-File', ps1], capture_output=True, timeout=T_BUILD, cwd=root, env=env)
        except subprocess.TimeoutExpired:
            u.secs = (time.time() - t0, 0.0)
            return False, 'build timed out after %d s' % T_BUILD, ''
        u.headers = unit_record.read_headers(hdr_list, root, root) if b.returncode == 0 else None
    finally:
        try:
            os.remove(hdr_list)
        except OSError:
            pass
    u.secs = (time.time() - t0, 0.0)
    out = (b.stdout + b.stderr).decode('utf-8', 'replace')
    tail = '\n'.join([x for x in out.splitlines() if x.strip()][-6:])
    if b.returncode != 0:
        return False, 'build failed (exit %d)' % b.returncode, tail
    if not os.path.isfile(exe):
        return False, 'the build wrote no %s' % u.exe, tail
    u.built = True
    return _run_built(root, u, exe)


def _run_built(root, u, exe):
    """The built unit run from the repo root: its exe with its declared args, or its declared driver. (ok, reason, log tail)."""
    cmd, d = [exe], u.decl
    if d:
        miss = missing_needs(root, d)   # (after the build: a unit whose data is absent here is still compiled; a broken build FAILs)
        if miss:
            return 'skip', 'needs ' + ', '.join(miss), ''
        if d.get('cmd'):
            cmd = fill(root, d['cmd']).split()
            if cmd and cmd[0] == 'py':
                cmd = [sys.executable] + cmd[1:]
        else:
            cmd = [exe] + fill(root, d.get('args', '')).split()
    t1 = time.time()
    try:
        r = subprocess.run(cmd, capture_output=True, timeout=T_RUN, cwd=root)
    except subprocess.TimeoutExpired:
        u.secs = (u.secs[0], time.time() - t1)
        return False, 'run timed out after %d s' % T_RUN, ''
    except OSError as e:
        return False, 'could not run %s: %s' % (' '.join(cmd[:2]), e), ''
    u.secs = (u.secs[0], time.time() - t1)
    out = (r.stdout + r.stderr).decode('utf-8', 'replace')
    tail = '\n'.join([x for x in out.splitlines() if x.strip()][-6:])
    if r.returncode in (2, 3) and not d:   # the units' usage exit codes, run bare: it needs arguments the unit never declared
        return None, ('%s: BLOCKED, declare its check args: its bare run exits %d (usage?%s); add a `// check-args: ...` (or `// check-cmd:`) line to %s' %
                      (u.name, r.returncode, (' "%s"' % tail.splitlines()[0][:100]) if tail else '', u.cpp)), ''
    if r.returncode != 0:
        return False, 'exit %d' % r.returncode, tail
    return True, 'exit 0', tail


def _timed(root, u):
    """run_unit with its seconds on u.secs (build, run); a Python unit's whole run is its run seconds."""
    t0 = time.time()
    u.secs = (0.0, 0.0)
    res = run_unit(root, u)
    if getattr(u, 'py', False):
        u.secs = (0.0, time.time() - t0)
    return res


def _groups(run):
    """[[(unit, hit)]] in the order of run: the units of one shared build script (Unit.shared) are one list, every other unit a list of its own (S115 CPROOF)."""
    tasks, by = [], {}
    for t in run:
        s = getattr(t[0], 'shared', None) if GROUP_SHARED else None
        if s and s in by:
            by[s].append(t)
            continue
        tasks.append([t])
        if s:
            by[s] = tasks[-1]
    return tasks


def _run_group(root, group):
    """{id(unit): (ok, why, tail)} (keyed by the unit object, not its name: two units of one name in two folders each keep their own verdict): the first unit's build
    runs the shared script once; the others run their exe after it, with its header list. A leader BLOCKED before any build (no shell) blocks them too."""
    lead = group[0][0]
    for u, _h in group[1:]:   # (a member's stale exe is never run: the shared build writes each one again)
        try:
            os.remove(os.path.join(root, u.exe.replace('/', os.sep)))
        except OSError:
            pass
    first = _timed(root, lead)
    out = {id(lead): first}
    for u, _h in group[1:]:
        if first[0] is None and not getattr(lead, 'built', False):
            out[id(u)] = (None, '%s: BLOCKED with the shared build %s (run for %s): %s' % (u.name, u.shared, lead.name, first[1]), '')
        else:
            out[id(u)] = run_unit(root, u, prebuilt=lead)
    return out


def _last_secs(rdir):
    """{unit name: build + run seconds of its newest pass record} (tools\\handback\\unit_record.py's files); {} without the folder."""
    import json
    newest = {}
    try:
        names = os.listdir(rdir)
    except OSError:
        return {}
    for f in names:
        if not f.endswith('.json') or '-' not in f:
            continue
        p = os.path.join(rdir, f)
        try:
            mt = os.path.getmtime(p)
        except OSError:
            continue
        n = f.rsplit('-', 1)[0]
        if n not in newest or mt > newest[n][0]:
            newest[n] = (mt, p)
    out = {}
    for n, (_mt, p) in newest.items():
        try:
            with open(p, encoding='utf-8') as fh:
                r = json.load(fh)
            out[n] = float(r.get('build_s') or 0) + float(r.get('run_s') or 0)
        except (OSError, ValueError, TypeError, AttributeError):
            pass
    return out


def check(root, paths, read=None, record=None, full=False, report=None):
    """(fails [str], ran [str], blocked [str], known) for a diff's paths: the touched units built and run (JOBS at once); full = every runnable unit.
    record = the pass-record folder (unit_record.py; None = no record read or written): a unit whose key has a record is not built nor run, a PASS is
    recorded. report (a dict) gets 'secs' {name: (build s, run s)} of the units run and 'cached' [name] of the units a record answered."""
    import unit_record
    units = discover(root, read)
    todo = [(u, '(the full arm)') for u in units if not u.skip] if full else touched(units, paths)
    keys, cached, run = {}, [], []
    for u, hit in todo:
        if record and unit_record.cacheable(u):
            keys[u.name] = unit_record.key(root, u)
            if not full and unit_record.passed(record, u.name, keys[u.name], root):
                cached.append(u.name)
                continue
        run.append((u, hit))
    tasks = _groups(run)   # S115 CPROOF: the units of one shared build script are one task (the rig is built once, not once per rig unit)
    if record:   # the longest first (two workers: a slow unit started last is the row's tail); a group by its slowest member
        prev = _last_secs(record)
        tasks.sort(key=lambda g: -max(prev.get(u.name, DEFAULT_SECS) for u, _h in g))
    got = {}
    with ThreadPoolExecutor(max_workers=max(1, min(JOBS, len(tasks)))) as ex:
        for part in ex.map(lambda g: _run_group(root, g), tasks):
            got.update(part)
    res = [got[id(u)] for u, _h in run]
    fails, ran, blocked = [], [], []
    for (u, hit), (ok, why, tail) in zip(run, res):
        if ok is None:
            blocked.append(why)
        elif ok == 'skip':
            ran.append('%s (not run: %s)' % (u.name, why))
        elif ok:
            ran.append(u.name)
            hdrs = {} if getattr(u, 'py', False) else getattr(u, 'headers', None)   # a C++ unit without a header list (no clang ran, a path it could not place) is never recorded
            if record and u.name in keys and hdrs is not None:
                unit_record.store(record, u.name, keys[u.name], *u.secs, headers=hdrs)
        else:
            fails.append('%s (%s, input %s): %s%s' % (u.name, u.ps1, hit, why, (' | ' + tail.replace('\n', ' | ')) if tail else ''))
    if report is not None:
        report['secs'] = {u.name: getattr(u, 'secs', (0.0, 0.0)) for u, _ in run}
        report['cached'] = cached
    return fails, ran, blocked, len(units)


def secs_text(report):
    """'name b+r s' of the units run, the slowest first; then the ones a pass record answered."""
    rows = sorted(report.get('secs', {}).items(), key=lambda kv: -(kv[1][0] + kv[1][1]))
    s = ', '.join('%s %.1f+%.1f s' % (n, b, r) for n, (b, r) in rows)
    c = report.get('cached', [])
    return (s or 'none run') + ('; passed before on the same inputs (not rebuilt): %d: %s' % (len(c), ', '.join(c)) if c else '')


def print_list(root=REPO, out=print):
    units = discover(root)
    run = [u for u in units if not u.skip]
    out('units: %d known (%d runnable, %d not built here)' % (len(units), len(run), len(units) - len(run)))
    for u in units:
        out('  %-28s %s  <- %s%s' % (u.name, u.ps1, u.cpp or '?', ('   [SKIP: %s]' % u.skip) if u.skip else ''))


def selftest():
    import tempfile
    ok = True

    def expect(label, good, extra=''):
        nonlocal ok
        print('  %s %s%s' % ('ok  ' if good else 'FAIL', label, ('' if good else ': ' + extra)))
        ok &= bool(good)
    sysdir = os.environ.get('SystemRoot', r'C:\Windows') + r'\System32'
    with tempfile.TemporaryDirectory() as d:
        t = os.path.join(d, 'tools', 'u')
        os.makedirs(t)
        os.makedirs(os.path.join(d, 'src'))

        def put(rel, text):
            p = os.path.join(d, rel.replace('/', os.sep))
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, 'w').write(text)

        def build(name, ok_exe, throw=False):   # a build script that writes an exe that exits 0 (whoami), or one that exits 2 with no argument (where; `where /?` exits 0, `where /Z` exits 2), or throws
            src = 'whoami.exe' if ok_exe else 'where.exe'
            body = "throw 'planted build failure'\n" if throw else ("$o = Join-Path $PSScriptRoot '..\\..\\out\\tools'\nNew-Item -ItemType Directory -Force $o | Out-Null\n"
                                                                    "Copy-Item '%s\\%s' (Join-Path $o '%s.exe')\n" % (sysdir, src, name))
            put('tools/u/build_%s.ps1' % name, '# planted: %s.exe\n$ErrorActionPreference = "Stop"\n%s' % (name, body))
        put('src/used.h', '// a header\n')
        put('src/other.h', '// a header the units do not include\n')
        decls = {'bad_unit': '// check-args: /bogus\n',   # whoami /bogus exits 1: a declared run that fails is a FAIL
                 'need_unit': '',                          # where.exe bare exits 2 and declares nothing: BLOCKED
                 'needok_unit': '// check-args: /?\n',     # declared: where /? exits 0
                 'needbad_unit': '// check-args: /Z\n',    # declared and exits 2: a FAIL, not BLOCKED (the declaration says it is run so)
                 'needdata_unit': '// check-args: /?\n// check-needs: {root}\\nope\\missing.dat\n'}   # needs a file that is absent: "not run"
        for n in ('ok_unit', 'bad_unit', 'nobuild_unit', 'need_unit', 'needok_unit', 'needbad_unit', 'needdata_unit'):
            put('tools/u/%s.cpp' % n, '#include "used.h"\n' + decls.get(n, '') + 'int main() { return 0; }\n')
        build('ok_unit', True)
        build('bad_unit', True)
        build('nobuild_unit', True, throw=True)
        for n in ('need_unit', 'needok_unit', 'needbad_unit', 'needdata_unit'):
            build(n, False)
        put('tools/u/build_shader_unit.ps1', '# planted: shader_unit.exe\n& clang++ %s -o x\n' % SHADER_UNIT)
        put('tools/u/shader_unit.cpp', 'int main() { return 0; }\n')
        # S111 POSTDEFAULTS review: a script that writes its exe into its own $out folder (tools\shadow's scripts: out\shadow), not out\tools
        put('src/odir.h', '// a header only odir_unit includes\n')
        put('tools/u/odir_unit.cpp', '#include "odir.h"\nint main() { return 0; }\n')
        put('tools/u/build_odir_unit.ps1', "# planted: odir_unit.exe\n$ErrorActionPreference = \"Stop\"\n$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)\n"
                                           "$out = Join-Path $repo 'out\\shadow'\nNew-Item -ItemType Directory -Force $out | Out-Null\n"
                                           "Copy-Item '%s\\whoami.exe' (Join-Path $out 'odir_unit.exe')\n" % sysdir)
        units = discover(d)
        expect('discovery finds the units', [u.name for u in units] == ['bad_unit', 'need_unit', 'needbad_unit', 'needdata_unit', 'needok_unit', 'nobuild_unit', 'odir_unit', 'ok_unit', 'shader_unit'], str([u.name for u in units]))
        expect('the exe is looked for in the folder the script writes it to ($out = Join-Path $repo \'out\\shadow\')', next(u for u in units if u.name == 'odir_unit').exe == 'out/shadow/odir_unit.exe',
               next(u for u in units if u.name == 'odir_unit').exe)
        expect('the shader-unit script is listed and skipped', next(u for u in units if u.name == 'shader_unit').skip is not None)
        expect('src/used.h is an input of ok_unit (found through #include "used.h")', 'src/used.h' in next(u for u in units if u.name == 'ok_unit').inputs)
        fails, ran, blocked, _n = check(d, ['src/used.h'])
        expect('a touched header runs the units that include it: ok_unit and the declared needok_unit pass', sorted(r for r in ran if ' (not run' not in r) == ['needok_unit', 'ok_unit'], str(ran))
        expect('a failing exe is a FAIL (bad_unit: declared args, exit 1)', any(f.startswith('bad_unit') and 'exit 1' in f for f in fails), str(fails))
        expect('the twin: an UNDECLARED unit whose bare run exits 2 is BLOCKED naming the unit and "declare its check args", not a FAIL',
               any(b.startswith('need_unit') and 'declare its check args' in b for b in blocked) and not any(f.startswith('need_unit') for f in fails), str((blocked, fails)))
        expect('a DECLARED unit that exits 2 is a FAIL (needbad_unit), not BLOCKED', any(f.startswith('needbad_unit') and 'exit 2' in f for f in fails) and not any('needbad_unit' in b for b in blocked), str((blocked, fails)))
        expect('a declared need that is absent: listed "not run: needs ...", no FAIL (needdata_unit)', any(r.startswith('needdata_unit (not run: needs') for r in ran) and not any('needdata_unit' in f for f in fails), str((ran, fails)))
        expect('a failing build is a FAIL (nobuild_unit)', any(f.startswith('nobuild_unit') and 'build failed' in f for f in fails), str(fails))
        expect('the shader unit is never run', not any('shader_unit' in f for f in fails) and 'shader_unit' not in ran)
        expect('the only blocked unit is need_unit (a shell is here)', len(blocked) == 1 and blocked[0].startswith('need_unit'), str(blocked))
        fails, ran, blocked, _n = check(d, ['src/other.h'])
        expect('a twin: a touched header no unit includes runs nothing', not fails and not ran, str((fails, ran)))
        fails, ran, blocked, _n = check(d, ['tools/u/ok_unit.cpp'])
        expect('the unit\'s own source runs it', ran == ['ok_unit'] and not fails, str((fails, ran)))
        fails, ran, blocked, _n = check(d, ['src/odir.h'])
        expect('a unit whose script writes out\\shadow runs and passes (its exe found there)', ran == ['odir_unit'] and not fails and not blocked, str((fails, ran, blocked)))
        # S115 UNITOBJS review: a script that builds through a Python front end (tools\compile\unit_cc.py, which holds the shared flag rules, and the
        # unit_cache.py it imports) has both as inputs: an edit to either runs the unit and voids its pass record
        put('tools/fe/front.py', 'import os\nimport fecore   # noqa\n')
        put('tools/fe/fecore.py', '# the cache the front end imports\n')
        put('tools/fe/other.py', '# beside it, imported by nothing\n')
        put('tools/u/front_unit.cpp', 'int main() { return 0; }\n')
        put('tools/u/build_front_unit.ps1', "# planted: front_unit.exe (tools\\fe\\other.py is only named in this comment)\n& py -I (Join-Path $repo 'tools\\fe\\front.py') cc x -o front_unit.exe\n")
        fu = discover(d)
        expect('a front end the script runs and the module it imports are inputs (tools/fe/front.py, tools/fe/fecore.py)',
               any(u.name == 'front_unit' and {'tools/fe/front.py', 'tools/fe/fecore.py'} <= u.inputs for u in fu), str([sorted(u.inputs) for u in fu if u.name == 'front_unit']))
        expect('an edit to the imported module reaches the unit', [u.name for u, _h in touched(fu, ['tools/fe/fecore.py'])] == ['front_unit'])
        expect('a twin: a module beside it that nothing imports, named only in a comment of the script, reaches nothing', not touched(fu, ['tools/fe/other.py']))
        # S115 CPROOF: two units whose scripts only run one shared build script (as build_pvr_unit / build_model_slot_unit run build_rig.ps1): the row runs it ONCE
        put('src/sh.h', '// the header both shared-build units include\n')
        put('tools/u/build_shared.ps1', "# planted: the shared build (writes sh1_unit.exe and sh2_unit.exe, counts its runs)\n$ErrorActionPreference = 'Stop'\n"
                                        "$o = Join-Path $PSScriptRoot '..\\..\\out\\tools'\nNew-Item -ItemType Directory -Force $o | Out-Null\n"
                                        "Copy-Item '%s\\whoami.exe' (Join-Path $o 'sh1_unit.exe')\nCopy-Item '%s\\whoami.exe' (Join-Path $o 'sh2_unit.exe')\n"
                                        "Add-Content (Join-Path $o 'shared.builds') 'x'\n" % (sysdir, sysdir))
        for n in ('sh1_unit', 'sh2_unit'):
            put('tools/u/%s.cpp' % n, '#include "sh.h"\nint main() { return 0; }\n')
            put('tools/u/build_%s.ps1' % n, "# planted: %s.exe (the shared build writes it)\n$ErrorActionPreference = 'Stop'\n"
                                            "& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'build_shared.ps1')\n"
                                            "if ($LASTEXITCODE -ne 0) { throw 'the shared build failed' }\n" % n)
        put('tools/u/sh3_unit.cpp', 'int main() { return 0; }\n')
        put('tools/u/build_sh3_unit.ps1', "# planted: sh3_unit.exe (passes the shared script an argument: built on its own)\n"
                                          "& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'build_shared.ps1') -Extra 1\n")
        shu = {u.name: u for u in discover(d)}
        expect('a script whose one step runs a shared build script names it (sh1 / sh2: tools/u/build_shared.ps1, an input of each); one that passes it an argument does not (sh3)',
               shu['sh1_unit'].shared == shu['sh2_unit'].shared == 'tools/u/build_shared.ps1' and 'tools/u/build_shared.ps1' in shu['sh1_unit'].inputs and shu['sh3_unit'].shared is None,
               str([(n, shu[n].shared) for n in ('sh1_unit', 'sh2_unit', 'sh3_unit')]))
        cnt = os.path.join(d, 'out', 'tools', 'shared.builds')

        def shared_runs():
            try:
                with open(cnt) as f:
                    return sum(1 for ln in f if ln.strip())
            except OSError:
                return 0
        fails, ran, blocked, _n = check(d, ['src/sh.h'])
        expect('the two units of one shared build both pass and the shared script ran ONCE', sorted(ran) == ['sh1_unit', 'sh2_unit'] and not fails and shared_runs() == 1,
               str((ran, fails, shared_runs())))
        global GROUP_SHARED, JOBS
        GROUP_SHARED, JOBS = False, 1   # the twin, one at a time (two copies onto one exe at once would make the count flaky): each unit runs the shared script itself
        try:
            os.remove(cnt)
            fails, ran, blocked, _n = check(d, ['src/sh.h'])
        finally:
            GROUP_SHARED, JOBS = True, 2
        expect('twin: without the grouping the shared script runs twice (the count above sees it)', shared_runs() == 2, str((ran, fails, shared_runs())))
        # S115 CPROOF review: no shell = the leader is BLOCKED (its build never ran); its members are BLOCKED with it, never FAILed for a build that did not run
        real_shell = globals()['_shell']
        globals()['_shell'] = lambda: None
        try:
            fails, ran, blocked, _n = check(d, ['src/sh.h'])
        finally:
            globals()['_shell'] = real_shell
        expect('no shell: both units of the shared build are BLOCKED, none FAILed', len(blocked) == 2 and not fails and not ran, str((blocked, fails, ran)))
        # S115 CPROOF review: the results are the unit's own, not its name's: two units of one name (two folders) each get their own verdict
        put('src/dup.h', '// the header both dup units include\n')
        for k, line in (('d1', "Copy-Item '%s\\whoami.exe' (Join-Path $out 'dup_unit.exe')\n" % sysdir), ('d2', "throw 'planted build failure'\n")):
            put('tools/%s/dup_unit.cpp' % k, '#include "dup.h"\nint main() { return 0; }\n')
            put('tools/%s/build_dup_unit.ps1' % k, "# planted: dup_unit.exe\n$ErrorActionPreference = 'Stop'\n$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)\n"
                                                    "$out = Join-Path $repo 'out\\%s'\nNew-Item -ItemType Directory -Force $out | Out-Null\n%s" % (k, line))
        fails, ran, blocked, _n = check(d, ['src/dup.h'])
        expect('two units of one name: the one whose build throws FAILs (tools/d2), the other passes', ran == ['dup_unit'] and len(fails) == 1 and 'tools/d2/' in fails[0] and not blocked,
               str((ran, fails, blocked)))
    expect('lint twin: a tab inside a .ps1 path is flagged', bool(script_path_escapes('# Builds out\tools\\x_unit.exe now\n', 'build_x_unit.ps1')))
    expect('lint twin: backslash-t inside a .py path is flagged', bool(script_path_escapes("exe = 'out\\tools\\x_unit.exe'\n", 'build_x.py')))
    expect('lint: a plain path and an indent tab are clean', not script_path_escapes('\t$o = Join-Path $r \'out\\tools\'\n# out\\tools\\x.exe\n', 'build_x_unit.ps1') and not script_path_escapes("p = r'out\\tools'\n", 'build_x.py'))
    expect('lint: the real tree\'s build scripts are clean', not lint_scripts(REPO), str(lint_scripts(REPO)[:3]))
    real = discover(REPO)
    expect('the real tree: circles_unit / plane_unit are looked for in out/shadow (their scripts\' $out)',
           all(u.exe == 'out/shadow/%s.exe' % u.name for u in real if u.name in ('circles_unit', 'plane_unit')) and sum(u.name in ('circles_unit', 'plane_unit') for u in real) == 2,
           str([(u.name, u.exe) for u in real if u.name in ('circles_unit', 'plane_unit')]))
    expect('the ten units that need arguments declare them', all(u.decl for u in real if u.name in ('a7_unit', 'arm2_unit', 'arm_unit', 'ban3_unit', 'coltable_unit', 'dlw_unit', 'rfl_unit', 'shadow_casters_unit', 'texdirorder_unit', 'weapon_draw_unit')), str([u.name for u in real if not u.decl]))
    expect('the real tree knows box_answer_unit with its core header',
           any(u.name == 'box_answer_unit' and 'src/box_answer_core.h' in u.inputs and not u.skip for u in real))
    expect('the real tree knows the Python unit qflow_selftest with the walk as its input (S111 FLOWWALK)',
           any(u.name == 'qflow_selftest' and 'tools/q/qflow.py' in u.inputs and getattr(u, 'py', False) for u in real))
    expect('a twin: a path no Python unit reads runs none of them', not [t for t in touched(real, ['tools/q/qasm.py']) if getattr(t[0], 'py', False)])
    fe = [u for u in real if not getattr(u, 'py', False) and 'unit_cc.py' in (_read(REPO, u.ps1) or '')]
    expect('the real tree: every unit built through tools\\compile\\unit_cc.py has it and unit_cache.py as inputs (%d units)' % len(fe),
           fe and all({'tools/compile/unit_cc.py', 'tools/compile/unit_cache.py'} <= u.inputs for u in fe), str([u.name for u in fe if 'tools/compile/unit_cc.py' not in u.inputs][:5]))
    rig = ('model_slot_unit', 'pvr_unit', 'sign_pictures_unit')
    expect('the real tree: pvr_unit, model_slot_unit and sign_pictures_unit share tools/scene/build_rig.ps1 (one rig build per check, S115 CPROOF), and no other unit does',
           sorted(u.name for u in real if getattr(u, 'shared', None) == 'tools/scene/build_rig.ps1') == list(rig) and
           sorted(u.name for u in real if getattr(u, 'shared', None)) == list(rig),
           str([(u.name, u.shared) for u in real if getattr(u, 'shared', None)]))
    sp = next((u for u in real if u.name == 'sign_pictures_unit'), None)
    expect('the real tree: sign_pictures_unit (a rig unit since the S115 CPROOF review) runs out/tools/sign_pictures_unit.exe with its declared args, and an edit to the '
           'loader its cases run through (src/assets/crowd_prop_game_space.cpp) runs it',
           sp is not None and sp.exe == 'out/tools/sign_pictures_unit.exe' and (sp.decl or {}).get('args', '').strip() == '{game}' and
           'src/assets/crowd_prop_game_space.cpp' in sp.inputs, str(sp and (sp.exe, sp.decl, sorted(sp.inputs)[:8])))
    expect('the real tree: unit names are unique (the pass records and the row\'s seconds are keyed by name)', len({u.name for u in real}) == len(real),
           str(sorted(n for n in {u.name for u in real} if sum(1 for u in real if u.name == n) > 1)))
    import unit_record_cases   # S115 FASTTESTS-C: the pass record and the seconds (planted units)
    ok &= unit_record_cases.run(expect, check, secs_text)
    print('selftest ' + ('PASSED' if ok else 'FAILED'))
    return ok


def main(argv=None):
    a = sys.argv[1:] if argv is None else argv
    for s in (sys.stdout, sys.stderr):
        try:
            s.reconfigure(errors='replace')
        except (AttributeError, ValueError):
            pass
    if '--lint-scripts' in a:
        bad = lint_scripts(REPO)
        for p, n, w in bad:
            print('%s:%d: %s' % (p, n, w))
        print('build scripts: %s' % ('%d path escapes' % len(bad) if bad else 'clean'))
        return 1 if bad else 0
    if '--selftest' in a:
        return 0 if selftest() else 1
    if '--all' in a:   # S115 FASTTESTS-C: the full arm
        sys.path.insert(0, HERE)
        import unit_record
        rep = {}
        fails, ran, blocked, known = check(REPO, [], record=unit_record.default_dir(main_checkout(REPO)), full=True, report=rep)   # reads no record, writes the passes
        for name, (b, r) in sorted(rep['secs'].items(), key=lambda kv: -(kv[1][0] + kv[1][1])):
            print('  %-28s build %6.1f s  run %6.1f s' % (name, b, r))
        for x in fails + blocked:
            print('  FAIL ' + x if x in fails else '  BLOCKED ' + x)
        print('units --all: %d known, %d run, %d failed, %d blocked' % (known, len(rep['secs']), len(fails), len(blocked)))
        return 1 if fails or blocked else 0
    print_list(REPO)
    return 0


if __name__ == '__main__':
    sys.exit(main())
