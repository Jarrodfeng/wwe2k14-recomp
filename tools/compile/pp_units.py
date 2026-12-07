#!/usr/bin/env python3
r"""pp_units (S115 SPLIT-1, docs\research\s115\SPLITPROBE.md section 6.2 and danger 4): one header, one text, in every unit that includes it.

  py -I tools\compile\pp_units.py --same-headers [--root DIR] [--units src/a.cpp,src/b.cpp] [--headers GLOB ...] [--build off] [--diff N]
  py -I tools\compile\pp_units.py --bodies --base REV [--root DIR] [--headers GLOB ...] [--build off] [--diff N]
  py -I tools\compile\pp_units.py --selftest
--bodies (S115 SPLIT-2): each chunk a part gained since REV preprocesses in the part to the same text it did in main.cpp at REV (tools\compile\pp_bodies.py).

A header whose text depends on a macro an EARLIER header (or the unit) defined preprocesses differently in a hook part (src\<stem>.hooks.cpp) than in
main.cpp: silent, and an ODR violation for its inline functions. --same-headers runs `clang -E` (line markers kept) on each unit with its own flags (the
tree's configure-only build through tools\compile\game_syntax.py: flags_for / tree_args / with_pch, so a main-group unit parses src\pch_main.h first as the
real build's PCH does) and attributes every non-blank output line to the file of src\ it came from, with its line number. Per file: the sequence must be
identical in every unit that includes it.
  --units     default: the main group (src/main.cpp + `set(WWE2K14_MAIN_SOURCES ...)` of the tree's CMakeLists.txt) that exists on disk.
  --headers   compare only these files of src\ (globs on the path or the file name); default every file two or more units include.
A unit the configured build does not compile borrows src/main.cpp's flags when it is of the main group (a new part), else src/start_settings.cpp's.
Exit 0 = every compared file identical; 1 = a file differs (its unit groups and first differing line printed); 2 = a unit could not be preprocessed.
Last line: `pp_units --same-headers: N file(s) compared across U unit(s): K identical, M differ (T s)`.
"""
import argparse
import fnmatch
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
T_PP = 900
MARKER = re.compile(r'^#\s+(\d+)\s+"((?:[^"\\]|\\.)*)"')
# S115 SPLIT-2: __FILE__ spells the header's path the way the includer named it (src/nf/../native_fn.h from a part in src\nf, src/native_fn.h from
# main.cpp): the same header, the same text but that string (a REXLOG_* call's source location). One value for every unit.
SAME_FILE = ['-Wno-builtin-macro-redefined', '-D__FILE__="F"']


def norm_path(p):
    return os.path.normcase(os.path.normpath(p.replace('\\\\', '\\')))


def attribute(out_path, src_dir):
    """{rel file of src: [(line, text)]} of one `clang -E` output (line markers kept); blank lines carry no text; every file the unit enters is a key."""
    src_n = norm_path(src_dir) + os.sep
    res = {}
    cur, line = None, 0
    cache = {}
    with open(out_path, encoding='utf-8', errors='surrogateescape') as f:
        for ln in f:
            if ln.startswith('#'):
                m = MARKER.match(ln)
                if m:
                    fn = m.group(2)
                    if fn not in cache:
                        p = norm_path(fn)
                        cache[fn] = p[len(src_n):].replace('\\', '/') if p.startswith(src_n) else None
                    cur = cache[fn]
                    line = int(m.group(1))
                    if cur is not None:
                        res.setdefault(cur, [])   # (a file entered whose text is all #if'd out is an EMPTY text, compared like any other)
                    continue
                if ln.startswith('#pragma') or ln.startswith('# pragma'):
                    pass
            if cur is not None and ln.strip():
                res.setdefault(cur, []).append((line, ln.rstrip()))
            line += 1
    return res


def preprocess(clang, args, unit_path, out_path):
    r = subprocess.run([clang] + list(args) + ['-E', '-w', '-o', out_path, unit_path], capture_output=True, text=True, timeout=T_PP)
    return r.returncode, (r.stderr or '')[-1500:]


def selected(rel, globs):
    return not globs or any(fnmatch.fnmatch(rel, g) or fnmatch.fnmatch(os.path.basename(rel), g) for g in globs)


def same_headers(jobs, src_dir, headers=(), diff_n=6, say=print, clang=CLANG, workers=3):
    """jobs = [(label, args, unit path)]. -> (exit code, compared, differ)."""
    tmp = tempfile.mkdtemp(prefix='pp_units_')
    try:
        def one(i_job):
            i, (label, args, path) = i_job
            out = os.path.join(tmp, '%d.i' % i)
            rc, err = preprocess(clang, list(args) + SAME_FILE, path, out)
            if rc:
                return label, None, err
            res = attribute(out, src_dir)
            os.remove(out)
            return label, res, ''
        with ThreadPoolExecutor(max_workers=max(1, workers)) as ex:
            got = list(ex.map(one, enumerate(jobs)))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    bad = [(label, err) for label, res, err in got if res is None]
    for label, err in bad:
        say('ERROR %s: clang -E failed:\n%s' % (label, err))
    if bad:
        return 2, 0, 0
    per_file = {}
    for label, res, _e in got:
        for f, seq in res.items():
            if selected(f, headers):
                per_file.setdefault(f, []).append((label, seq))
    compared = differ = 0
    for f in sorted(per_file):
        units = per_file[f]
        if len(units) < 2:
            continue
        own = [(label, seq) for label, seq in units if not f.endswith(('.cpp', '.cc', '.c'))]
        if len(own) < 2:
            continue
        compared += 1
        groups = {}
        for label, seq in own:
            k = hashlib.sha1('\n'.join('%d\t%s' % x for x in seq).encode('utf-8', 'surrogateescape')).hexdigest()
            groups.setdefault(k, []).append((label, seq))
        if len(groups) == 1:
            continue
        differ += 1
        gl = sorted(groups.values(), key=len, reverse=True)
        say('DIFFER %s: %d texts: %s' % (f, len(gl), ' | '.join(', '.join(lb for lb, _s in g) for g in gl)))
        a, b = gl[0][0][1], gl[1][0][1]
        shown = 0
        for k in range(max(len(a), len(b))):
            x = a[k] if k < len(a) else None
            y = b[k] if k < len(b) else None
            if x != y:
                say('  %s: %s' % (gl[0][0][0], ('line %d: %s' % (x[0], x[1][:160])) if x else '<end>'))
                say('  %s: %s' % (gl[1][0][0], ('line %d: %s' % (y[0], y[1][:160])) if y else '<end>'))
                shown += 1
                if shown >= diff_n:
                    break
    return (1 if differ else 0), compared, differ


def tree_jobs(root, units, build):
    """[(label, args, unit path)] of the tree's units with their configured flags (game_syntax's rules)."""
    import game_syntax as gs
    main_dir = gs.main_checkout(root)
    main = main_dir.replace('\\', '/')
    lines = gs.build_lines_for(root, main_dir, build)
    mg = gs.main_group(root)
    jobs = []
    for u in units:
        try:
            fl = gs.flags_for(lines, main, u)
            note = ''
        except RuntimeError:
            borrow = 'src/main.cpp' if u in mg else 'src/start_settings.cpp'
            fl = gs.flags_for(lines, main, borrow)
            note = ' (not in the configured build: %s\'s flags)' % borrow
        args = gs.with_pch(root, u, gs.tree_args(root, main, fl))
        if u not in mg:
            h = os.path.join(root, 'src', 'pch_units.h')
            if os.path.isfile(h) and '-include' not in args:
                args = args + ['-include', h.replace('\\', '/')]   # the plain units' force-include / PCH header
        jobs.append((u + note, args, os.path.join(root, u)))
    return jobs


def selftest():
    fails = []

    def ok(c, what):
        print('%s  %s' % ('ok  ' if c else 'FAIL', what))
        if not c:
            fails.append(what)
    if not os.path.isfile(CLANG):
        print('pp_units selftest: FAIL (no clang at %s)' % CLANG)
        return 1
    root = tempfile.mkdtemp(prefix='pp_units_st_')
    try:
        src = os.path.join(root, 'src')
        os.makedirs(src)
        files = {
            'h.h': '#pragma once\ninline int f() { return VAL; }\n#ifdef X\nint g();\n#endif\n',
            'k.h': '#pragma once\n#include "h.h"\ninline int k() { return f() + 1; }\n',
            'a.cpp': '#define VAL 1\n#include "k.h"\n',
            'b.cpp': '#define VAL 1\n\n\n#include "h.h"\n#include "k.h"\n',
            'c.cpp': '#define VAL 2\n#include "h.h"\n',
            'd.cpp': '#define X\n#define VAL 1\n#include "h.h"\n',
            'g.h': '#pragma once\n#ifdef X\nint g2();\n#endif\n',
            'a2.cpp': '#include "g.h"\n',
            'd2.cpp': '#define X\n#include "g.h"\n',
            'w.h': '#pragma once\ninline const char* where() { return __FILE__; }\n',
            'w1.cpp': '#include "w.h"\n',
            'sub/w2.cpp': '#include "../w.h"\n',
        }
        os.makedirs(os.path.join(src, 'sub'))
        for n, t in files.items():
            with open(os.path.join(src, n), 'w', newline='\n') as f:
                f.write(t)
        args = ['-std=c++20', '-I' + src]
        job = lambda n: (n, args, os.path.join(src, n))   # noqa: E731
        out = []
        rc, cmp_, dif = same_headers([job('a.cpp'), job('b.cpp')], src, say=out.append)
        ok(rc == 0 and cmp_ == 2 and dif == 0, '1 one text in both units (blank lines and include order around it do not count): PASS')
        out = []
        rc, cmp_, dif = same_headers([job('a.cpp'), job('b.cpp'), job('c.cpp')], src, say=out.append)
        ok(rc == 1 and any(x.startswith('DIFFER h.h') for x in out) and 'c.cpp' in '\n'.join(out), '2 a macro defined before the include with another value: FAILS on h.h')
        out = []
        rc, cmp_, dif = same_headers([job('a.cpp'), job('d.cpp')], src, say=out.append)
        ok(rc == 1 and any('int g();' in x for x in out), '3 a macro only one unit defines turns on an #ifdef arm: FAILS, the line shown')
        out = []
        rc, cmp_, dif = same_headers([job('a.cpp'), job('c.cpp')], src, headers=['k.h'], say=out.append)
        ok(rc == 0 and cmp_ == 0, '4 --headers limits the comparison (k.h is in one unit only: nothing compared)')
        out = []
        rc, cmp_, dif = same_headers([job('a2.cpp'), job('d2.cpp')], src, say=out.append)
        ok(rc == 1 and any(x.startswith('DIFFER g.h') for x in out), '6 a header whose whole text is under a macro one unit defines (empty in the other): FAILS')
        out = []
        rc, cmp_, dif = same_headers([job('w1.cpp'), job('sub/w2.cpp')], src, say=out.append)
        ok(rc == 0 and cmp_ == 1, '7 one header named by two include spellings (__FILE__ differs, nothing else): PASS')
        with open(os.path.join(src, 'e.cpp'), 'w') as f:
            f.write('#include "nope.h"\n')
        out = []
        rc, _c, _d = same_headers([job('a.cpp'), job('e.cpp')], src, say=out.append)
        ok(rc == 2 and any('ERROR e.cpp' in x for x in out), '5 a unit that does not preprocess: exit 2')
    finally:
        shutil.rmtree(root, ignore_errors=True)
    print('pp_units selftest: %s (%d failed)' % ('PASS' if not fails else 'FAIL', len(fails)))
    return 1 if fails else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default=os.path.dirname(os.path.dirname(HERE)))
    ap.add_argument('--same-headers', action='store_true')
    ap.add_argument('--units', default='')
    ap.add_argument('--headers', nargs='+', default=[])
    ap.add_argument('--build', default='off', choices=('off', 'on', 'cov'))
    ap.add_argument('--diff', type=int, default=6)
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--bodies', action='store_true')
    ap.add_argument('--base', default='')
    a = ap.parse_args()
    if a.selftest:
        import pp_bodies
        return selftest() | pp_bodies.selftest()
    if a.bodies:
        if not a.base:
            ap.error('--bodies needs --base REV')
        import pp_bodies
        return pp_bodies.main_cli(os.path.abspath(a.root), a.base, a.headers, a.build, a.diff)
    if not a.same_headers:
        ap.print_help()
        return 2
    root = os.path.abspath(a.root)
    import game_syntax as gs
    if a.units:
        units = [u.strip().replace('\\', '/') for u in a.units.split(',') if u.strip()]
    else:
        units = sorted(u for u in gs.main_group(root) if os.path.isfile(os.path.join(root, u)))
    t0 = time.time()
    jobs = tree_jobs(root, units, a.build)
    rc, compared, differ = same_headers(jobs, os.path.join(root, 'src'), a.headers, a.diff)
    print('pp_units --same-headers: %d file(s) compared across %d unit(s): %d identical, %d differ (%.0f s)' % (compared, len(jobs), compared - differ, differ, time.time() - t0))
    return rc


if __name__ == '__main__':
    sys.exit(main())
