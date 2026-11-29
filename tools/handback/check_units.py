r"""S111 UNITROW: every offline unit runs somewhere. check.py's row `units` builds and runs the units whose sources the diff touches.

  py -I tools\handback\check_units.py --list        the units this tool knows (name, build script, source, skip reason)
  py -I tools\handback\check_units.py --selftest    planted unit pairs: a pass, a failing exe, a failing build, a twin whose touched header the unit does not include (not run)

A unit is found by convention: a build script `tools\**\build_X_unit.ps1` and the source `X_unit.cpp` beside it (else a `*_unit.cpp` the script names). Its exe is the first
`NAME.exe` the script names, in the folder the script sets as `$out` / `$outDir = Join-Path $repo 'out\...'` (tools\shadow: out\shadow), else out\tools. The unit's inputs are the script, the source and every file those reach: the quoted #include closure of the source
(resolved against the including file's folder, then src\, then the repo root, as the unit's own -I would) and every .cpp / .h / .inc path the script names (a unit that
lists more sources).
A unit is run when the diff touches one of its inputs (a changed or deleted path): `pwsh -File build_X_unit.ps1` (timeout 600 s), then its exe from the repo root (timeout 300 s)
with the arguments the unit DECLARES in its own source (S111 UNITARGS), as comment lines of X_unit.cpp (the value is the whole rest of the line: put remarks on another line):
  // check-args: selftest            the arguments of the check run (no line = no arguments; the line with nothing after it = deliberately none)
  // check-cmd: py -I tools\x\y.py   instead of the exe: a driver command (it runs the exe itself; the exe is still built first)
  // check-needs: {main}\out\a\b     inputs that must exist (; separated); {game} / {dlc} used in the args are needed too. A missing one: the unit is listed "not run: <why>", not a FAIL
  placeholders: {game} = the main checkout's game_data\extracted, {dlc} = its game_data\dlc, {main} = the main checkout (a worktree sits under it), {root} = this tree
A unit with NO declaration whose bare run exits 2 or 3 (the usage codes) is BLOCKED "declare its check args" naming the unit: never a FAIL, never a PASS.
A build script that fails, a missing exe or a non-zero exit is a FAIL. A script that names the effects' 86 MB data unit (fx_spv_data.cpp) is
listed and never built here. check.py gates the row by the same inputs (check_gates.units). 0 game runs."""
import os
import posixpath
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
T_BUILD, T_RUN = 600, 300
JOBS = 2   # a compile each: never more than two at once
NAME = re.compile(r'^build_(\w+_unit)\.ps1$')
QUOTED = re.compile(r'^[ \t]*#[ \t]*include[ \t]+"([^"]+)"', re.M)
PATHISH = re.compile(r'[\w.\\/-]+\.(?:cpp|h|inc)\b')
EXE = re.compile(r'([\w.-]+)\.exe\b')
OUTDIR = re.compile(r"^[ \t]*\$(?:out|outDir)[ \t]*=[ \t]*Join-Path[ \t]+\$repo[ \t]+'(out[\\/][^']*)'", re.M)   # S111 POSTDEFAULTS: the folder a build script writes its exe into (tools\shadow: out\shadow)
SHADER_UNIT = 'fx_spv_data.cpp'
SKIP_WALK = {'out', '.git', 'game_data', 'thirdparty', 'node_modules', '.claude'}


DECL = re.compile(r'^[ \t]*//[ \t]*check-(args|cmd|needs):(.*)$', re.M)
PLACE = re.compile(r'\{(game|dlc|main|root)\}')


class Unit:
    def __init__(self, name, ps1, cpp, exe, seeds, skip):
        self.name, self.ps1, self.cpp, self.exe, self.seeds, self.skip = name, ps1, cpp, exe, seeds, skip
        self.inputs = set()
        self.decl = None   # {'args': str, 'cmd': str, 'needs': str} of the check-* lines of the source (only the keys declared), None = no declaration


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
            named = [x.replace('\\', '/') for x in PATHISH.findall(txt)]
            if not os.path.isfile(os.path.join(root, cpp.replace('/', os.sep))):
                own = [x for x in named if x.endswith('_unit.cpp')]
                cpp = rel_dir + '/' + posixpath.basename(own[0]) if own else None
            seeds = [ps1] + ([cpp] if cpp else [])
            for x in named:   # a source the script lists: beside the script, else from the repo root
                for c in (posixpath.join(rel_dir, posixpath.basename(x)) if '/' not in x else None, x):
                    if c and os.path.isfile(os.path.join(root, c.replace('/', os.sep))):
                        seeds.append(c)
                        break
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
            u.decl = parse_decl((read or (lambda p: _read(root, p)))(cpp)) if cpp else None
            units.append(u)
    if HERE not in sys.path:
        sys.path.insert(0, HERE)
    import py_units      # S111 FLOWWALK: the Python units (a selftest with a fixed input list: tools\handback\py_units.py)
    units += py_units.discover(root, Unit)
    return sorted(units, key=lambda u: u.name)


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


def run_unit(root, u):
    """(ok, reason, log tail): build script, then the exe from the repo root (a Python unit: its script, tools\\handback\\py_units.py)."""
    if getattr(u, 'py', False):
        import py_units
        return py_units.run(root, u)
    sh = _shell()
    if not sh:
        return None, 'no pwsh / powershell on PATH', ''
    ps1 = os.path.join(root, u.ps1.replace('/', os.sep))
    exe = os.path.join(root, u.exe.replace('/', os.sep))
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
    try:
        b = subprocess.run([sh, '-NoProfile', '-File', ps1], capture_output=True, timeout=T_BUILD, cwd=root)
    except subprocess.TimeoutExpired:
        return False, 'build timed out after %d s' % T_BUILD, ''
    out = (b.stdout + b.stderr).decode('utf-8', 'replace')
    tail = '\n'.join([x for x in out.splitlines() if x.strip()][-6:])
    if b.returncode != 0:
        return False, 'build failed (exit %d)' % b.returncode, tail
    if not os.path.isfile(exe):
        return False, 'the build wrote no %s' % u.exe, tail
    cmd, d = [exe], u.decl
    if d:
        miss = missing_needs(root, d)
        if miss:
            return 'skip', 'needs ' + ', '.join(miss), ''
        if d.get('cmd'):
            cmd = fill(root, d['cmd']).split()
            if cmd and cmd[0] == 'py':
                cmd = [sys.executable] + cmd[1:]
        else:
            cmd = [exe] + fill(root, d.get('args', '')).split()
    try:
        r = subprocess.run(cmd, capture_output=True, timeout=T_RUN, cwd=root)
    except subprocess.TimeoutExpired:
        return False, 'run timed out after %d s' % T_RUN, ''
    except OSError as e:
        return False, 'could not run %s: %s' % (' '.join(cmd[:2]), e), ''
    out = (r.stdout + r.stderr).decode('utf-8', 'replace')
    tail = '\n'.join([x for x in out.splitlines() if x.strip()][-6:])
    if r.returncode in (2, 3) and not d:   # the units' usage exit codes, run bare: it needs arguments the unit never declared
        return None, ('%s: BLOCKED, declare its check args: its bare run exits %d (usage?%s); add a `// check-args: ...` (or `// check-cmd:`) line to %s' %
                      (u.name, r.returncode, (' "%s"' % tail.splitlines()[0][:100]) if tail else '', u.cpp)), ''
    if r.returncode != 0:
        return False, 'exit %d' % r.returncode, tail
    return True, 'exit 0', tail


def check(root, paths, read=None):
    """(fails [str], ran [str], skipped_note) for a diff's paths: the touched units built and run (JOBS at once)."""
    units = discover(root, read)
    todo = touched(units, paths)
    with ThreadPoolExecutor(max_workers=max(1, min(JOBS, len(todo)))) as ex:
        res = list(ex.map(lambda t: run_unit(root, t[0]), todo))
    fails, ran, blocked = [], [], []
    for (u, hit), (ok, why, tail) in zip(todo, res):
        if ok is None:
            blocked.append(why)
        elif ok == 'skip':
            ran.append('%s (not run: %s)' % (u.name, why))
        elif ok:
            ran.append(u.name)
        else:
            fails.append('%s (%s, input %s): %s%s' % (u.name, u.ps1, hit, why, (' | ' + tail.replace('\n', ' | ')) if tail else ''))
    return fails, ran, blocked, len(units)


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
    print_list(REPO)
    return 0


if __name__ == '__main__':
    sys.exit(main())
