r"""S115 UNITOBJS: a unit build script's clang++ line, through tools\compile\unit_cache.py (docs\research\s115\UNITOBJS.md).

    py -I tools\compile\unit_cc.py cc <the clang++ arguments>      e.g. cc -O1 -g -std=c++20 -DRDR_DEV a_unit.cpp src\x.cpp -I src -fuse-ld=lld -o out\tools\a_unit.exe
    py -I tools\compile\unit_cc.py --selftest                       temp folder, tiny compiles; each case's planted twin is seen to fail

The arguments are the ones the script gave `clang++` for one compile + link. Each source becomes its own cached object (unit_cache: compiled again
only when the source, a file its depfile names, its flags or clang changed) and the exe is relinked only when an object or the link line changed.
`-c` without `-o` = compile only (a script's compile check of sources it does not link).

A SHARED source (a file under this tree's src\) is compiled with the SHARED flag set, the same text for every unit, so the units that link
src\renderer_scene\record_io.cpp compile it once per set instead of once each:
  - always: -std=c++20 -O1 -g, the four defines below, -Wno-unused-command-line-argument, and the include folders the unit scripts use (src, stb, the
    SDK's thirdparty folder, xxHash, vulkan-headers, src\launcher, the newest C:\VulkanSDK\*\Include; a worktree's thirdparty is the main checkout's),
    then any other -I folder the script gave;
  - KEPT from the script (they change the object, so a set that has them stays apart, for that reason): every other -D / -U (RDR_DEV, RDR_Q2D_PLANTS,
    WWE_XEX_RETAIL_KEY ...), -O2 / -O3 / -Os / -Oz, -m / -f codegen flags (cpu1's -mavx2 -mfma -ffp-contract=off), -Werror..., a -std= other than c++20,
    -Xclang / -include pairs;
  - MERGED (no effect on the object's code; a warning switch at most): -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS
    -D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING (always on), -O0 / -O1 (-> -O1), -g (always on), warning flags -W... and -w (dropped; -Werror... kept).
The unit's own sources (anything outside src\) keep the script's flags exactly. Link flags (-l, -L, -Wl,..., -fuse-ld=) go to the link only.

When CC_PRINT_HEADERS_FILE is set (tools\handback\check_units.py run_unit: the units row's pass record lists the headers the build read), every file the
objects read is appended to it, also for an object taken from the cache, which ran no compile and so named nothing.
One line on stdout: `unit_cc: NAME: N object(s), C compiled (S shared): ..., linked | up to date | compile only`. Exit 0 = built, 1 = a compile or the
link failed (clang's output printed), 2 = a usage error.
"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import unit_cache   # noqa: E402

JOBS = 8   # objects of one unit compiled at once (unit_cache's pool; each compile admitted as it starts by the machine-wide ledger, S115 ADMITLEDGER)
APPEND_HEADERS = True   # (the selftest's twin turns it off)
ALWAYS_DEFS = ['-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_CRT_SECURE_NO_WARNINGS', '-D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING']
PAIR = {'-I', '-D', '-U', '-Xclang', '-include', '-isystem', '-iquote', '-x'}
LINK = ('-l', '-L', '-Wl,', '-fuse-ld=')
SRC_EXT = ('.cpp', '.cc', '.cxx', '.c')


def split(args):
    """clang++ arguments -> (sources, compile flags, link flags, exe or None, compile only). ValueError on a line this front end does not take."""
    srcs, cflags, lflags, exe, conly = [], [], [], None, False
    i = 0
    while i < len(args):
        a = args[i]
        if a == '-o':
            if i + 1 >= len(args):
                raise ValueError('-o without a file')
            exe, i = args[i + 1], i + 2
            continue
        if a in PAIR:
            if i + 1 >= len(args):
                raise ValueError('%s without its value' % a)
            cflags += [a, args[i + 1]]
            i += 2
            continue
        i += 1
        if a == '-c':
            conly = True
        elif a.startswith(LINK):
            lflags.append(a)
        elif not a.startswith('-') and a.lower().endswith(SRC_EXT):
            srcs.append(a)
        else:
            cflags.append(a)
    if not srcs:
        raise ValueError('no source file (.cpp / .cc / .cxx / .c)')
    if conly and exe:
        raise ValueError('-c with -o (one named object) is not taken: give -c alone (objects go to the cache) or -o EXE')
    if not conly and not exe:
        raise ValueError('no -o EXE and no -c')
    return srcs, cflags, lflags, exe, conly


def third_party(root):
    """The SDK's thirdparty folder (a worktree has none: the main checkout's, three levels up), as the unit scripts find it."""
    t = os.path.join(root, 'thirdparty', 'rexglue-sdk-src', 'thirdparty')
    if not os.path.isfile(os.path.join(t, 'stb', 'stb_image.h')):
        t = os.path.join(os.path.normpath(os.path.join(root, '..', '..', '..')), 'thirdparty', 'rexglue-sdk-src', 'thirdparty')
    return t


def shared_includes(root):
    t = third_party(root)
    dirs = [os.path.join(root, 'src'), os.path.join(t, 'stb'), t, os.path.join(t, 'xxHash'), os.path.join(t, 'vulkan-headers', 'include'),
            os.path.join(root, 'src', 'launcher')]
    sdk = sorted((d for d in glob.glob(r'C:\VulkanSDK\*') if os.path.isdir(d)), key=lambda d: os.path.basename(d).lower())
    if sdk:
        dirs.append(os.path.join(sdk[-1], 'Include'))
    return [os.path.abspath(d) for d in dirs if os.path.isdir(d)]


def _macro(a):
    return a[2:].split('=', 1)[0]


def shared_flags(cflags, root=ROOT):
    """The flags a shared source is compiled with, from the script's compile flags (the module doc's rules)."""
    opt, std, defs, other, inc = '-O1', '-std=c++20', {}, [], []
    i = 0
    while i < len(cflags):
        a = cflags[i]
        if a in PAIR:
            v = cflags[i + 1]
            i += 2
            if a == '-I':
                inc.append(v)
            elif a in ('-D', '-U'):
                if a + v not in ALWAYS_DEFS:
                    defs[_macro(a + v)] = a + v
            else:
                other += [a, v]
            continue
        i += 1
        if a.startswith('-I'):
            inc.append(a[2:])
        elif a.startswith(('-D', '-U')):
            if a not in ALWAYS_DEFS:
                defs[_macro(a)] = a   # (the last one of a name wins, as on clang's line)
        elif re.fullmatch(r'-O\w*', a):
            opt = '-O1' if a in ('-O', '-O0', '-O1') else a
        elif a.startswith('-g'):
            pass
        elif a.startswith('-std='):
            std = a
        elif a == '-w' or (a.startswith('-W') and not a.startswith('-Werror')):   # (-w: no warnings; the asset units' lines carry it)
            pass
        else:
            other.append(a)
    canon = shared_includes(root)
    seen = {os.path.normcase(d) for d in canon}
    extra = []
    for d in inc:
        k = os.path.normcase(os.path.abspath(d))
        if k not in seen:
            seen.add(k)
            extra.append(os.path.abspath(d))
    out = [std, opt, '-g'] + ALWAYS_DEFS + [defs[k] for k in sorted(defs)] + other + ['-Wno-unused-command-line-argument']
    for d in canon + extra:
        out += ['-I', d]
    return out


def _under(p, folder):
    return os.path.normcase(os.path.abspath(p)).startswith(os.path.normcase(os.path.abspath(folder)).rstrip('\\/') + os.sep)


def cc(args, root=ROOT, obj_dir=None, out=print, jobs=JOBS):
    """One unit script's clang++ line through the cache. -> exit code (0 built, 1 failed, 2 usage)."""
    try:
        srcs, cflags, lflags, exe, conly = split(args)
    except ValueError as e:
        out('unit_cc: usage: %s' % e)
        return 2
    shared = shared_flags(cflags, root)
    src_dir = os.path.join(root, 'src')
    pairs, n_shared = [], 0
    for s in srcs:
        a = os.path.abspath(s)
        if _under(a, src_dir):
            pairs.append((a, shared))
            n_shared += 1
        else:
            pairs.append((a, cflags))
    link_base = ['-g'] if any(f.startswith('-g') for f in cflags) else []   # (the link's -g: lld writes the exe's debug info)
    r = unit_cache.build(None if conly else exe, pairs, link_base, link_flags=lflags, obj_dir=obj_dir, jobs=jobs)
    hdr = os.environ.get('CC_PRINT_HEADERS_FILE')
    if hdr and r.deps and APPEND_HEADERS:
        try:
            with open(hdr, 'a', encoding='utf-8') as f:
                f.write(''.join(p + '\n' for p in sorted(r.deps)))
        except OSError:
            pass   # (no list: the units row then records nothing for this unit and builds it again next time)
    if r.log:
        out(r.log)
    name = os.path.basename(exe) if exe else 'compile only'
    built = [os.path.basename(p) + (' [shared]' if _under(p, src_dir) else '') for p in r.built]
    out('unit_cc: %s: %d object(s), %d compiled (%d shared)%s, %s' % (
        name, len(pairs), r.compiled, sum(1 for p in r.built if _under(p, src_dir)), (': ' + ' '.join(built)) if built else '',
        'FAILED' if not r.ok else 'compile only' if conly else 'linked' if r.linked else 'up to date'))
    return 0 if r.ok else 1


def _selftest():
    import shutil
    import subprocess
    import tempfile
    d = tempfile.mkdtemp(prefix='unit_cc_')
    os.environ['WWE_OBJ_STORE_DIR'] = os.path.join(d, 'store')   # S115 TREEOBJS: the selftest's own object store, never the user's
    os.environ['WWE_ADMIT_PEAKS'] = os.path.join(d, 'peaks.jsonl')   # S115 ADMITLEDGER: its own price record and ledger (d\ledger), never the PC's
    bad = 0

    def check(ok, what):
        nonlocal bad
        print('%s  %s' % ('PASS' if ok else 'FAIL', what))
        bad += 0 if ok else 1

    def put(rel, text):
        p = os.path.join(d, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'w') as f:
            f.write(text)
        return p

    objs = os.path.join(d, 'objs')
    log = os.path.join(objs, 'compiles.log')

    def compiles(name):
        try:
            return sum(1 for ln in open(log, encoding='utf-8') if ln.rstrip().endswith(os.sep + name))
        except OSError:
            return 0

    def run(exe):
        return subprocess.run([exe]).returncode if os.path.isfile(exe) else -1

    def go(args, where=None):
        lines = []
        rc = cc(args, root=d, obj_dir=where or objs, out=lines.append)
        return rc, '\n'.join(lines)
    try:
        put(os.path.join('src', 'k.h'), 'inline int K() { return 1; }\n')
        shared = put(os.path.join('src', 's.cpp'), '#include "k.h"\nint S() {\n#ifdef PLANT\n  return 100;\n#endif\n  return K();\n}\n')
        ua = put(os.path.join('tools', 'a_unit.cpp'), 'int S();\nint main() { return S(); }\n')
        ub = put(os.path.join('tools', 'b_unit.cpp'), 'int S();\nint main() { return S() + 1; }\n')
        ea, eb, ec = (os.path.join(d, 'out', n) for n in ('a.exe', 'b.exe', 'c.exe'))
        # 1. two units whose lines differ only in merged flags take ONE object of the shared source
        rc1, o1 = go(['-O1', '-g', '-std=c++20', '-DNOMINMAX', '-Wall', ua, shared, '-o', ea])
        rc2, o2 = go(['-O0', '-std=c++20', '-D_CRT_SECURE_NO_WARNINGS', '-Wextra', ub, shared, '-o', eb])
        check(rc1 == 0 and rc2 == 0 and run(ea) == 1 and run(eb) == 2 and compiles('s.cpp') == 1,
              'two units, lines differing in -O0/-O1, -g, -W..., NOMINMAX / _CRT_SECURE_NO_WARNINGS: s.cpp compiled once, both exes right (exits %d %d, s.cpp '
              'compiled %d x) | %s | %s' % (run(ea), run(eb), compiles('s.cpp'), o1.splitlines()[-1:], o2.splitlines()[-1:]))
        # 2. a define that changes the code keeps its own object: the planted twin (a rule that merged every -D) gives the wrong answer
        rc3, _ = go(['-O1', '-g', '-std=c++20', '-DPLANT', ua, shared, '-o', ec])
        check(rc3 == 0 and run(ec) == 100 and compiles('s.cpp') == 2, 'a -DPLANT line compiles s.cpp under its own set: exit 100 (got %d), s.cpp compiled %d x'
              % (run(ec), compiles('s.cpp')))
        real = globals()['shared_flags']
        globals()['shared_flags'] = lambda cf, root=ROOT: real([f for f in cf if not f.startswith(('-D', '-U'))], root)   # the twin: every -D merged
        try:
            o2dir = os.path.join(d, 'objs_twin')
            go(['-O1', '-g', '-std=c++20', ua, shared, '-o', os.path.join(d, 'out', 'ta.exe')], o2dir)
            go(['-O1', '-g', '-std=c++20', '-DPLANT', ua, shared, '-o', os.path.join(d, 'out', 'tc.exe')], o2dir)
            tw = run(os.path.join(d, 'out', 'tc.exe'))
        finally:
            globals()['shared_flags'] = real
        check(tw != 100, 'its twin (a rule that merges every -D) is caught: the -DPLANT unit then links the plain object (exit %d, not 100)' % tw)
        # 3. a header edit seen only through the depfile rebuilds the shared object ONCE for both units
        put(os.path.join('src', 'k.h'), 'inline int K() { return 5; }\n')
        before = compiles('s.cpp')
        go(['-O1', '-g', '-std=c++20', '-DNOMINMAX', '-Wall', ua, shared, '-o', ea])
        go(['-O0', '-std=c++20', '-D_CRT_SECURE_NO_WARNINGS', '-Wextra', ub, shared, '-o', eb])
        check(run(ea) == 5 and run(eb) == 6 and compiles('s.cpp') == before + 1, 'k.h edited: both exes see it (exits %d %d), s.cpp compiled once more (%d -> %d)'
              % (run(ea), run(eb), before, compiles('s.cpp')))
        # 4. the header list (CC_PRINT_HEADERS_FILE) names k.h on a build that compiled nothing; the twin (no append) leaves it empty
        hl = os.path.join(d, 'hdrs.txt')
        open(hl, 'w').close()
        os.environ['CC_PRINT_HEADERS_FILE'] = hl
        try:
            rc4, o4 = go(['-O1', '-g', '-std=c++20', '-DNOMINMAX', '-Wall', ua, shared, '-o', ea])
        finally:
            del os.environ['CC_PRINT_HEADERS_FILE']
        names = [os.path.basename(x.strip()).lower() for x in open(hl, encoding='utf-8') if x.strip()]
        check(rc4 == 0 and ', 0 compiled' in o4 and 'k.h' in names and 's.cpp' in names,
              'a fully cached build still lists the headers its objects read (k.h, s.cpp) for the pass record: %s' % names[:6])
        global APPEND_HEADERS
        APPEND_HEADERS = False   # the twin: no append (clang named nothing, it compiled nothing)
        open(hl, 'w').close()
        os.environ['CC_PRINT_HEADERS_FILE'] = hl
        try:
            go(['-O1', '-g', '-std=c++20', '-DNOMINMAX', '-Wall', ua, shared, '-o', ea])
        finally:
            del os.environ['CC_PRINT_HEADERS_FILE']
            APPEND_HEADERS = True
        tnames = [x for x in open(hl, encoding='utf-8') if x.strip()]
        check(not tnames, 'its twin (no append) leaves the list empty, so the row could record nothing (%d lines)' % len(tnames))
        # 5. compile only (-c, no -o) and the usage errors
        rc5, o5 = go(['-c', '-O1', '-std=c++20', shared])
        check(rc5 == 0 and 'compile only' in o5, 'cc -c: objects only, no link: %s' % o5.splitlines()[-1:])
        check(go(['-O1', ua])[0] == 2 and go(['-c', ua, '-o', ea])[0] == 2 and go(['-o', ea, '-O1'])[0] == 2, 'no -o / -c with -o / no source: usage (exit 2)')
        s, cf, lf, ex, co = split(['-O1', '-I', 'x', '-Iy', 'a.cpp', '-fuse-ld=lld', '-lole32', '-Wl,/force:unresolved', '-o', 'u.exe', '-Xclang', '-foo'])
        check(s == ['a.cpp'] and cf == ['-O1', '-I', 'x', '-Iy', '-Xclang', '-foo'] and lf == ['-fuse-ld=lld', '-lole32', '-Wl,/force:unresolved'] and ex == 'u.exe' and not co,
              'split: sources, compile flags (-I pairs, -Xclang pairs), link flags, the exe')
        # 6. a compile error is a failure with clang's message
        put(os.path.join('tools', 'bad_unit.cpp'), 'int main() { return nope; }\n')
        rc6, o6 = go(['-O1', '-std=c++20', os.path.join(d, 'tools', 'bad_unit.cpp'), '-o', os.path.join(d, 'out', 'bad.exe')])
        check(rc6 == 1 and 'nope' in o6 and 'FAILED' in o6, 'a compile error: exit 1 with clang\'s message')
        sf = shared_flags(['-O2', '-mavx2', '-ffp-contract=off', '-DRDR_DEV', '-Wall', '-w', '-Werror=switch', '-O0'], d)
        check(sf[:3] == ['-std=c++20', '-O1', '-g'] and '-mavx2' in sf and '-ffp-contract=off' in sf and '-DRDR_DEV' in sf and '-Werror=switch' in sf
              and '-Wall' not in sf and '-w' not in sf, 'shared_flags: codegen / code defines / -Werror kept, warnings (-W..., -w) dropped, the last -O wins (-O0 -> -O1): %s' % sf[:12])
        sf2 = shared_flags(['-O2', '-mavx2'], d)
        check(sf2[1] == '-O2', 'an -O2 line keeps -O2 for its shared objects (cpu1): %s' % sf2[:3])
    finally:
        shutil.rmtree(d, ignore_errors=True)
    print('unit_cc selftest: %s' % ('PASS' if not bad else 'FAIL'))
    return 1 if bad else 0


if __name__ == '__main__':
    a = sys.argv[1:]
    if a[:1] == ['--selftest']:
        sys.exit(_selftest())
    if a[:1] == ['cc']:
        sys.exit(cc(a[1:]))
    print(__doc__)
    sys.exit(2)
