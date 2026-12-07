r"""S115 UNITOBJS: the units row on a shared-header edit, twice, with the shared objects counted (docs\research\s115\UNITOBJS.md). The heavy arm:
a lane's proof, never a check row (it builds and runs every unit the header reaches, twice).

    py -I tools\compile\unit_objs_prove.py [--header src\renderer_scene\record_io.h]

Run A, the first check of a fresh tree: this tree's unit object cache (out\unit_cache) emptied, then the units row (tools\handback\check_units.py
check, no pass record) on the header AND every unit build script that compiles through tools\compile\unit_cc.py (so each moved unit is built and run).
Run B, a lane's next check: one line appended to the header (restored after), the units row on the header alone.
For each run: seconds, units built and run, failures, objects compiled (from out\unit_cache\compiles.log: one line per real compile), the shared ones
(under src\) by source with the number of flag sets, and any shared object compiled MORE than once in one run (the cache's promise: once per set).
The recorded build seconds of the same units before the move (the main checkout's pass records, out\check_units\pass: median build_s per unit, the
old scripts) are printed beside run A's.
Exit 0 = every unit passed (or was "not run" for absent data) and no shared object was compiled twice in a run; 1 otherwise. 0 game runs.
"""
import argparse
import json
import os
import statistics
import sys
import time
from collections import Counter, defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'handback'))
sys.path.insert(0, HERE)
import check_units   # noqa: E402
import unit_cache    # noqa: E402

CACHE = unit_cache.OBJ_DIR
LOG = os.path.join(CACHE, 'compiles.log')


def log_lines():
    try:
        with open(LOG, encoding='utf-8') as f:
            return [ln.rstrip('\n').split('\t') for ln in f if ln.count('\t') == 2]
    except OSError:
        return []


def moved_scripts(root):
    out = []
    for d, dirs, files in os.walk(os.path.join(root, 'tools')):
        dirs[:] = [x for x in dirs if x not in check_units.SKIP_WALK]
        for f in files:
            if check_units.NAME.match(f):
                p = os.path.join(d, f)
                if 'unit_cc.py' in open(p, encoding='utf-8', errors='replace').read():
                    out.append(os.path.relpath(p, root).replace(os.sep, '/'))
    return sorted(out)


def recorded_build_s(root):
    """{unit: median build_s} from the main checkout's pass records (the scripts as they were when each record was written)."""
    import unit_record
    rdir = unit_record.default_dir(check_units.main_checkout(root))
    got = defaultdict(list)
    try:
        names = os.listdir(rdir)
    except OSError:
        return {}
    for n in names:
        try:
            with open(os.path.join(rdir, n), encoding='utf-8') as f:
                r = json.load(f)
            got[r['unit']].append(float(r.get('build_s', 0)))
        except (OSError, ValueError, KeyError, TypeError):
            continue
    return {u: statistics.median(v) for u, v in got.items() if v}


def one_run(label, root, paths):
    n0 = len(log_lines())
    rep = {}
    t0 = time.time()
    fails, ran, blocked, known = check_units.check(root, paths, record=None, report=rep)
    secs = time.time() - t0
    new = log_lines()[n0:]
    src_dir = os.path.normcase(os.path.join(root, 'src')) + os.sep
    shared = [(k, s) for _t, k, s in new if os.path.normcase(s).startswith(src_dir)]
    per = Counter(shared)
    twice = sorted((s, k, n) for (k, s), n in per.items() if n > 1)
    sets = defaultdict(set)
    for k, s in shared:
        sets[s].add(k)
    build_s = sum(b for b, _r in rep.get('secs', {}).values())
    print('== run %s: %.0f s wall, %d unit(s) built and run (%.0f s of builds summed), %d failed, %d blocked; %d object(s) compiled, %d of them shared'
          % (label, secs, len(rep.get('secs', {})), build_s, len(fails), len(blocked), len(new), len(shared)))
    for s in sorted(sets, key=lambda x: -len(sets[x])):
        print('   shared %-60s compiled under %d flag set(s)' % (os.path.relpath(s, root), len(sets[s])))
    for s, k, n in twice:
        print('   TWICE  %s (set %s) compiled %d times in one run' % (os.path.relpath(s, root), k, n))
    for x in fails + blocked:
        print('   FAIL ' + x)
    not_run = [x for x in ran if '(not run' in x]
    if not_run:
        print('   not run (data absent here): ' + ', '.join(not_run))
    return {'secs': secs, 'units': rep.get('secs', {}), 'fails': fails + blocked, 'twice': twice}


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('--header', default='src/renderer_scene/record_io.h')
    a = ap.parse_args(argv)
    root = ROOT
    hdr_rel = a.header.replace('\\', '/')
    hdr = os.path.join(root, hdr_rel.replace('/', os.sep))
    if not os.path.isfile(hdr):
        print('unit_objs_prove: no %s' % hdr_rel)
        return 2
    scripts = moved_scripts(root)
    print('unit_objs_prove: %s; %d unit build script(s) compile through unit_cc.py; cache %s' % (hdr_rel, len(scripts), CACHE))
    # run A: the cache emptied (a fresh tree's first check)
    if os.path.isdir(CACHE):
        for n in os.listdir(CACHE):
            if n.endswith(('.o', '.d', '.stamp.json', '.lock', '.log', '.tmp')):
                try:
                    os.remove(os.path.join(CACHE, n))
                except OSError:
                    pass
    ra = one_run('A (empty cache, the header + every moved script)', root, [hdr_rel] + scripts)
    rec = recorded_build_s(root)
    both = [u for u in ra['units'] if u in rec]
    if both:
        print('   the same %d unit(s) before the move (median recorded build s, old scripts): %.0f s; run A: %.0f s'
              % (len(both), sum(rec[u] for u in both), sum(ra['units'][u][0] for u in both)))
    # run B: one line changed in the header
    with open(hdr, 'rb') as f:
        orig = f.read()
    try:
        with open(hdr, 'ab') as f:
            f.write(b'// unit_objs_prove: a one-line change (restored after the run)\n')
        rb = one_run('B (one line added to %s)' % hdr_rel, root, [hdr_rel])
    finally:
        with open(hdr, 'wb') as f:
            f.write(orig)
    both = [u for u in rb['units'] if u in rec]
    if both:
        print('   the same %d unit(s) before the move (median recorded build s): %.0f s; run B: %.0f s'
              % (len(both), sum(rec[u] for u in both), sum(rb['units'][u][0] for u in both)))
    bad = ra['fails'] + rb['fails'] + [str(x) for x in ra['twice'] + rb['twice']]
    print('unit_objs_prove: %s (%d failed or compiled twice)' % ('PASS' if not bad else 'FAIL', len(bad)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
