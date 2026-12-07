#!/usr/bin/env python3
r"""pp_bodies (S115 SPLIT-2, docs\research\s115\SPLITPROBE.md section 6.2; SPLIT1_plan.md's review, open [L]): a moved body preprocesses to the same text.

  py -I tools\compile\pp_units.py --bodies --base REV [--headers GLOB ...] [--build off] [--diff N]     (pp_units' --bodies mode; this module is its logic)
  py -I tools\compile\pp_units.py --selftest                                                           (runs this module's selftest too)

tools\compile\hook_units.py moves a header's strong definitions VERBATIM into <stem>.hooks.cpp. Before the move each body was compiled inside src/main.cpp,
after every header main.cpp included earlier; after it, inside its part, after only the part's own include. A body that tests a macro an earlier header
defined (an `#ifdef` inside the body, a macro it expands) keeps its symbol, so the symbol-set and map proofs do not see it flip. Per part converted since REV
(or the chunks APPENDED to it since REV): the chunks are put back at their marks in the header (hook_units' restore rule; the result must be the header at
REV, else exit 2: run hook_units --restore-check), which gives each body's line range in the header at REV. Then `clang -E` (line markers kept) of
  - src/main.cpp of the tree at REV (`git archive REV src CMakeLists.txt` in a temp folder; main.cpp's flags of the configured build, its roots pointed there),
  - each part of today's tree (its own flags: pp_units.tree_jobs),
and per chunk (with __FILE__ / __LINE__ fixed on both sides: a log call's source location moves by construction) the non-blank output lines attributed to the body's lines must be the same sequence (line numbers aside) in both.
Exit 0 = every chunk the same; 1 = a chunk differs (header, first body line, first differing line printed); 2 = could not run (no part, a unit failed to
preprocess, a restore that is not the header at REV). Last line: `pp_units --bodies REV: N chunk(s) in P part(s): K same, M differ (T s)`.
"""
import io
import re
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

sys.path.append(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'admit'))
import admit_py as _admit  # noqa: E402  the machine-wide build share (nothing runs at import)

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hook_units as hu  # noqa: E402
import pp_units as pu  # noqa: E402


# __FILE__ / __LINE__ name where a body sits: they differ by construction (the spdlog source_loc of a REXLOG_* call), so both sides see one value.
SAME_PLACE = ['-Wno-builtin-macro-redefined', '-D__FILE__="F"', '-D__LINE__=0']


def chunk_map(header_text, part_text):
    """The part's records put back into the header (hook_units.restore's rule, every line tagged). -> (restored text, [(part line 1-based, header-at-REV
    line 1-based, lines)]) or (None, why)."""
    H = [(x, None) for x in hu.lines_of(header_text)]
    P = hu.lines_of(part_text)
    recs = []
    i = 0
    while i < len(P):
        m = hu.REC_RE.match(P[i].rstrip('\n'))
        if not m:
            i += 1
            continue
        anchor, kk, w, ln, noeol = m.group(1), int(m.group(2)), int(m.group(3)), int(m.group(4)), bool(m.group(5))
        body = P[i + 1 + w:i + 1 + w + ln]
        if noeol and body:
            body[-1] = body[-1].rstrip('\r\n')
        if anchor == 'mark':
            ps = [k for k, (x, _t) in enumerate(H) if x is not None and hu.MARK_RE.match(x)]
            if len(ps) != 1:
                return None, 'the header holds %d mark lines' % len(ps)
            p = ps[0]
        elif anchor == 'start':
            p = 0
        else:
            am = re.match(r'after=([0-9a-f]{12})#(\d+)$', anchor)
            hits = [k for k, (x, _t) in enumerate(H) if hu.sha12(x) == am.group(1)] if am else []
            if not am or len(hits) < int(am.group(2)):
                return None, 'anchor %s not found' % anchor
            p = hits[int(am.group(2)) - 1] + 1
        recs.append((p, kk, body, len(recs), i + 2 + w, ln))
        i += 1 + w + ln
    for p, kk, body, ri, _pl, _ln in sorted(recs, key=lambda r: r[0], reverse=True):
        H[p:p + kk] = [(x, (ri, j)) for j, x in enumerate(body)]
    first = {}
    for k, (_x, t) in enumerate(H):
        if t is not None and t[1] == 0:
            first.setdefault(t[0], k + 1)
    out = [(pl, first.get(ri, 0), ln) for _p, _kk, _b, ri, pl, ln in recs if ln]
    return ''.join(x for x, _t in H), out


def plan(root, rev, only, say):
    """[(part, header, [(part line, base line, lines)])] of the parts converted (or appended to) since REV; None when one could not be mapped."""
    tree = hu.Tree(root)
    items, bad = [], 0
    for part in hu.disk_parts(tree):
        h = part[:-len('.hooks.cpp')] + '.h'
        if not hu.selected(h, only):
            continue
        base_h = hu.git_show(root, rev, h)
        if base_h is None:
            say('ERROR %s: not in %s' % (h, rev))
            bad += 1
            continue
        # S115 SPLIT-4: the defining-header lines (hu.idf, tools/compile/inline_defs.py) are no relocated text: stripped from both sides; they sit
        # right after the part's own include, ahead of every chunk, so the chunks' part line numbers move down by their count
        real = tree.rd(part) or ''
        now = hu.idf.strip_managed(real)
        old = hu.git_show(root, rev, part)
        off = len(hu.idf.managed_lines(real))
        if old is not None:
            old = hu.idf.strip_managed(old).replace('\r\n', '\n')
            now = now.replace('\r\n', '\n')
            if not now.startswith(old):
                say('ERROR %s: its text at %s is not a prefix of today\'s (a hand edit since REV)' % (part, rev))
                bad += 1
                continue
            off += len(hu.lines_of(old))
            now = now[len(old):]
        got, chunks = chunk_map(tree.rd(h) or '', now)
        if got is None:
            say('ERROR %s: %s' % (h, chunks))
            bad += 1
            continue
        if not chunks:
            continue
        if got.replace('\r\n', '\n') != base_h.replace('\r\n', '\n'):
            say('ERROR %s: the part\'s chunks put back are not the header at %s (run hook_units --restore-check %s)' % (h, rev, rev))
            bad += 1
            continue
        items.append((part, h, [(pl + off, bl, ln) for pl, bl, ln in chunks]))
    return None if bad else items


def compare(items, base_out, part_outs, say, diff_n=6):
    """base_out = attribute() of main.cpp at REV; part_outs = {part: attribute() of the part}. -> (chunks, differ)."""
    n = differ = empty = 0
    for part, h, chunks in items:
        hk, pk = h[len('src/'):], part[len('src/'):]
        for pl, bl, ln in chunks:
            n += 1
            a = [t for (k, t) in base_out.get(hk, []) if bl <= k < bl + ln]
            b = [t for (k, t) in part_outs[part].get(pk, []) if pl <= k < pl + ln]
            empty += not a
            if a == b:
                continue
            differ += 1
            j = next((i for i in range(min(len(a), len(b))) if a[i] != b[i]), min(len(a), len(b)))
            if differ <= diff_n:
                say('DIFFER %s line %d (part %s line %d, %d lines): main.cpp at REV %d / the part %d output lines; first difference:' % (h, bl, part, pl, ln, len(a), len(b)))
                x, y = (a[j] if j < len(a) else None), (b[j] if j < len(b) else None)
                c = next((i for i in range(min(len(x), len(y))) if x[i] != y[i]), min(len(x), len(y))) if x is not None and y is not None else 0
                c = max(0, c - 60)   # the window around the first differing character (a long macro expansion differs deep in the line)
                say('  main.cpp at REV (col %d): %s' % (c, x[c:c + 160] if x is not None else '<end>'))
                say('  %s (col %d): %s' % (os.path.basename(part), c, y[c:c + 160] if y is not None else '<end>'))
    if empty:
        say('note: %d chunk(s) preprocess to nothing in main.cpp at REV (a route not taken in this build): compared as empty' % empty)
    return n, differ


def run_jobs(jobs, src_dirs, workers=3):
    """jobs [(label, args, path)], src_dirs [src dir per job] -> [attribute() or (None, err)]."""
    tmp = tempfile.mkdtemp(prefix='pp_bodies_')
    try:
        def one(i_job):
            i, (label, args, path) = i_job
            out = os.path.join(tmp, '%d.i' % i)
            rc, err = pu.preprocess(pu.CLANG, list(args) + SAME_PLACE, path, out)
            if rc:
                return None, '%s: %s' % (label, err)
            res = pu.attribute(out, src_dirs[i])
            os.remove(out)
            return res, ''
        # S115 SPLIT-3 (wiring_lint rule 2): the clang -E pool holds the machine-wide build share, as pp_same's pool does.
        with _admit.hold('syntax.worker', max(1, workers)) as nw, ThreadPoolExecutor(max_workers=max(1, nw)) as ex:
            return list(ex.map(one, enumerate(jobs)))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def bodies(root, rev, items, args_for, base_dir, say=print, diff_n=6):
    """args_for(tree root, unit) -> clang args. -> exit code."""
    parts = [p for p, _h, _c in items]
    jobs = [('src/main.cpp at REV', args_for(base_dir, 'src/main.cpp'), os.path.join(base_dir, 'src', 'main.cpp'))]
    jobs += [(p, args_for(root, p), os.path.join(root, p)) for p in parts]
    dirs = [os.path.join(base_dir, 'src')] + [os.path.join(root, 'src')] * len(parts)
    got = run_jobs(jobs, dirs)
    errs = [e for r, e in got if r is None]
    for e in errs:
        say('ERROR clang -E failed: %s' % e)
    if errs:
        return 2, 0, 0
    n, differ = compare(items, got[0][0], {p: got[1 + i][0] for i, p in enumerate(parts)}, say, diff_n)
    return (1 if differ else 0), n, differ


def extract(root, rev, dest):
    r = subprocess.run(['git', '-C', root, 'archive', rev, 'src', 'CMakeLists.txt'], capture_output=True)
    if r.returncode or not r.stdout:
        raise RuntimeError('git archive %s failed: %s' % (rev, r.stderr.decode('utf-8', 'replace')[-300:]))
    tarfile.open(fileobj=io.BytesIO(r.stdout)).extractall(dest, filter='data')


def main_cli(root, rev, only, build, diff_n=6, say=print):
    t0 = time.time()
    items = plan(root, rev, only, say)
    if items is None:
        say('pp_units --bodies %s: could not map the parts (above)' % rev)
        return 2
    if not items:
        say('pp_units --bodies %s: FAIL: no part was converted (or appended to) since %s' % (rev, rev))
        return 2
    jobs = pu.tree_jobs(root, ['src/main.cpp'] + [p for p, _h, _c in items], build)
    by_unit = {}
    for (label, args, _path), u in zip(jobs, ['src/main.cpp'] + [p for p, _h, _c in items]):
        by_unit[u] = args
    rf = os.path.abspath(root).replace('\\', '/')

    def args_for(tree, unit):
        if tree == root:
            return by_unit[unit]
        bf = os.path.abspath(tree).replace('\\', '/')
        out, done = [], set()
        for a in by_unit['src/main.cpp']:   # main.cpp's own roots point at the tree at REV (the first of each; main's fallback roots stay)
            for old, new in (('-I' + rf, '-I' + bf), ('-I' + rf + '/src', '-I' + bf + '/src'), (rf + '/src/pch_main.h', bf + '/src/pch_main.h')):
                if a == old and old not in done:
                    done.add(old)
                    a = new
                    break
            out.append(a)
        return out
    base_dir = tempfile.mkdtemp(prefix='pp_bodies_base_')
    try:
        extract(root, rev, base_dir)
        rc, n, differ = bodies(root, rev, items, args_for, base_dir, say, diff_n)
    finally:
        shutil.rmtree(base_dir, ignore_errors=True)
    say('pp_units --bodies %s: %d chunk(s) in %d part(s): %d same, %d differ (%.0f s)' % (rev, n, len(items), n - differ, differ, time.time() - t0))
    return rc


# ------------------------------------------------------------------------------------------------------------------------------ selftest
def selftest():
    fails = []

    def ok(c, what):
        print('%s  bodies %s' % ('ok  ' if c else 'FAIL', what))
        if not c:
            fails.append(what)
    if not os.path.isfile(pu.CLANG):
        print('pp_bodies selftest: FAIL (no clang at %s)' % pu.CLANG)
        return 1
    root = tempfile.mkdtemp(prefix='pp_bodies_st_')

    def put(rel, text):
        p = os.path.join(root, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'w', newline='\n') as f:
            f.write(text)

    def git(*a):
        return subprocess.run(['git', '-C', root] + list(a), capture_output=True, text=True)
    try:
        # the base: main.cpp defines FLAG before it includes h.h (as an earlier header of ours would); h.h holds the body
        put('CMakeLists.txt', 'set(WWE2K14_MAIN_SOURCES\n    src/main.cpp\n)\n')
        put('src/flag.h', '#pragma once\n#define FLAG 1\n')
        put('src/main.cpp', '#include "flag.h"\n#include "h.h"\nint main() { return 0; }\n')
        hdr = ('#pragma once\nnamespace t {\ninline int helper() { return 1; }\n// a marker comment\nint hook_a() {\n#ifdef FLAG\n  return 7;\n#else\n'
               '  return 8;\n#endif\n}\nint hook_b() { return helper(); }\n}  // namespace t\n')
        put('src/h.h', hdr)
        git('init', '-q')
        git('-c', 'user.email=a@b', '-c', 'user.name=t', 'add', '-A')
        git('-c', 'user.email=a@b', '-c', 'user.name=t', 'commit', '-q', '-m', 'base')
        rev = git('rev-parse', 'HEAD').stdout.strip()
        args_for = lambda tree, unit: ['-std=c++20', '-I' + os.path.join(tree, 'src')]   # noqa: E731
        new_h = '#pragma once\nnamespace t {\ninline int helper() { return 1; }\n// hooks: h.hooks.cpp\n}  // namespace t\n'
        part = ('// h.hooks.cpp: planted\n// planted\n#include "h.h"\n\n//@ hook_units: mark replaces=1 wrap=1 lines=9\nnamespace t {\n'
                '// a marker comment\nint hook_a() {\n#ifdef FLAG\n  return 7;\n#else\n  return 8;\n#endif\n}\nint hook_b() { return helper(); }\n'
                '}  // namespace t\n')

        def case(h_text, p_text, flag_in_h):
            put('src/h.h', ('#include "flag.h"\n' if flag_in_h else '') + h_text)
            put('src/h.hooks.cpp', p_text)
            out = []
            items = plan(root, rev, [], out.append)
            if not items:
                return None, out
            base_dir = tempfile.mkdtemp(prefix='pp_bodies_stb_')
            try:
                extract(root, rev, base_dir)
                rc, n, d = bodies(root, rev, items, args_for, base_dir, out.append)
            finally:
                shutil.rmtree(base_dir, ignore_errors=True)
            return (rc, n, d), out
        # 1 the part does not see flag.h: the #ifdef arm flips (return 7 in main.cpp, return 8 in the part): FAILS
        r, out = case(new_h, part, False)
        ok(r is not None and r[0] == 1 and r[2] == 1 and any('return 7;' in x for x in out) and any('return 8;' in x for x in out),
           '1 a body whose #ifdef flips in the part (the macro came from an earlier header of main.cpp): FAILS, both lines shown (%s)' % (r,))
        # 2 the restore does not give the header at REV (the planted header kept an extra line): exit 2
        r, out = case(new_h.replace('inline int helper', 'inline int helper2() { return 2; }\ninline int helper'), part, False)
        ok(r is None and any('restore-check' in x for x in out), '2 chunks that do not restore to the header at REV: could not run (exit 2)')
        # 3 same body text when the base header itself includes flag.h first: PASS (the base gets the same include, so restore holds)
        put('src/h.h', '#include "flag.h"\n' + hdr)
        git('-c', 'user.email=a@b', '-c', 'user.name=t', 'commit', '-q', '-am', 'base2')
        rev = git('rev-parse', 'HEAD').stdout.strip()
        r, out = case(new_h, part, True)
        ok(r is not None and r[0] == 0 and r[1] == 1, '3 the header includes what the body tests: the same text in the part: PASS (%s; %s)' % (r, out[:2]))
    finally:
        shutil.rmtree(root, ignore_errors=True)
    print('pp_bodies selftest: %s (%d failed)' % ('PASS' if not fails else 'FAIL', len(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(selftest())
