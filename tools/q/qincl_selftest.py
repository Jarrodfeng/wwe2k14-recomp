r"""qincl_selftest (S115 QINCL): `q incl` on a planted tree (never the real one).

  py -I tools\q\qincl_selftest.py

Twins: a whatif dropping an include whose name a unit still uses lists that name (UsedCounter); the twin dropping an unused include lists none. `hubs`
ranks the planted heavy header first and counts what a carrier header carries. Also: kinds (game / viewer / host), every #if branch taken, the forced
PCH header as a node, a + edge, a drop of an edge that is not there refused, the cache re-reading a changed file, --rev equal to the working tree, and
the CLI end to end (--churn, --root, --json).
"""
import contextlib
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qincl  # noqa: E402
import qincl_graph as g  # noqa: E402

CMAKE = '''set(WWE2K14_SOURCES
    src/a.cpp
    src/b.cpp
    src/c.cpp
    src/d.cpp
    src/e.cpp
)
set(WWE2K14_MAIN_SOURCES
    src/main.cpp
)
'''
FILES = {
    'CMakeLists.txt': CMAKE,
    'src/pch_units.h': '#pragma once\n#include <vector>\n',
    'src/pch_main.h': '#pragma once\n#include "core.h"\n',
    'src/core.h': '#pragma once\nint CoreThing();\n',
    'src/used.h': '#pragma once\nint UsedCounter();\n',
    'src/unused.h': '#pragma once\nint UnusedHelper();\n',
    'src/cond.h': '#pragma once\nint CondOnly();\n',
    'src/hub.h': '#pragma once\n#include "used.h"\n#include "unused.h"\n#if defined(NEVER_DEFINED)\n#include "cond.h"\n#endif\n',
    'src/heavy.h': '#pragma once\nint HeavyFn();\n',
    'src/light.h': '#pragma once\nint LightFn();\n',
    'src/hot.h': '#pragma once\nint HotFn();\n',
    'src/carrier.h': '#pragma once\n#include "hot.h"\n',
    'src/a.cpp': '#include "hub.h"\n#include "light.h"\nint f() { return UsedCounter(); }  // UnusedHelper named only in a comment\n',
    'src/b.cpp': '#include "hub.h"\n#include "light.h"\nint g() { return 0; }\n',
    'src/c.cpp': '#include "heavy.h"\n#include "light.h"\n#include "carrier.h"\n',
    'src/d.cpp': '#include "heavy.h"\n#include "light.h"\n#include "carrier.h"\n',
    'src/e.cpp': '#include "heavy.h"\n#include "light.h"\n',
    'src/main.cpp': '#include "light.h"\n',
    'src/view/viewer_x.cpp': '#include "../hub.h"\n',
    'tools/rig/rig_test.cpp': '#include "../../src/hub.h"\n',
}
CHURN = {'src/heavy.h': 50, 'src/light.h': 1, 'src/hot.h': 20, 'src/used.h': 3, 'src/unused.h': 2}

FAILS = []
N = [0]


def check(ok, what, got=None):
    N[0] += 1
    if not ok:
        FAILS.append(what)
        print('FAIL %s%s' % (what, '' if got is None else ': got %r' % (got,)))


def plant(root):
    for rel, text in FILES.items():
        p = os.path.join(root, *rel.split('/'))
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)


def cli(argv):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = qincl.main(argv)
    return rc, buf.getvalue()


def names_of(res, unit):
    for u in res['units']:
        if u['unit'] == unit:
            return [n['name'] for n in u['names']]
    return None


def run(root):
    gr = g.load(root, None, CHURN)
    # kinds, chains, #if, forced include
    m = gr.masks()
    hub = set(gr.units_of(m['src/hub.h']))
    check(hub == {'src/a.cpp', 'src/b.cpp', 'src/view/viewer_x.cpp', 'tools/rig/rig_test.cpp'}, 'reach hub.h: the units', sorted(hub))
    check({k: gr.reach_count('src/hub.h', k) for k in g.KINDS} == {'game': 2, 'viewer': 1, 'host': 1}, 'reach hub.h: kinds')
    check(gr.chain('tools/rig/rig_test.cpp', 'src/hub.h') == ['tools/rig/rig_test.cpp', 'src/hub.h'], 'a host rig chain')
    check('src/a.cpp' in gr.units_of(m['src/cond.h']), 'every #if branch taken (cond.h under #if defined(NEVER_DEFINED))')
    check(gr.units_of(m['src/core.h']) == ['src/main.cpp'], 'the main group forced include pch_main.h is a node (core.h through it)', gr.units_of(m['src/core.h']))
    check(gr.forced.get('src/a.cpp') == 'src/pch_units.h' and gr.forced.get('src/main.cpp') == 'src/pch_main.h', 'forced includes per group', gr.forced)
    check(gr.kind.get('src/view/viewer_x.cpp') == 'viewer' and gr.kind.get('tools/rig/rig_test.cpp') == 'host', 'kinds viewer / host')

    # the twins: a used name lost / an unused include dropped
    used = qincl.whatif(gr, [('-', 'src/hub.h', 'src/used.h')])
    check(names_of(used, 'src/a.cpp') == ['UsedCounter'], 'twin 1: drop used.h -> a.cpp lists UsedCounter', names_of(used, 'src/a.cpp'))
    check(names_of(used, 'src/b.cpp') == [], 'twin 1: b.cpp loses used.h and names nothing of it', names_of(used, 'src/b.cpp'))
    row = next((r for r in used['headers'] if r['header'] == 'src/used.h'), None)   # read straight off qincl's answer
    check(row is not None and (row['before'], row['after'], row['before_all'], row['after_all'], row['cut30']) == (2, 0, 4, 0, 6), 'twin 1: used.h reach 2 -> 0, cut 6', row)
    unused = qincl.whatif(gr, [('-', 'src/hub.h', 'src/unused.h')])
    check(len(unused['units']) == 4 and all(u['names'] == [] for u in unused['units']), 'twin 2: drop unused.h -> 4 units lose it, no name listed',
          [(u['unit'], u['names']) for u in unused['units']])
    # a + edge and a refused drop
    plus = qincl.whatif(gr, [('+', 'src/b.cpp', 'src/heavy.h')])
    row = {r['header']: r for r in plus['headers']}.get('src/heavy.h')
    check(row is not None and (row['before'], row['after'], row['cut30']) == (3, 4, -50), 'a + edge: heavy.h 3 -> 4, cut -50', row)
    try:
        qincl.whatif(gr, [('-', 'src/a.cpp', 'src/heavy.h')])
        check(False, 'a drop of an edge that is not there is refused')
    except g.InclError:
        check(True, '')

    # hubs: the planted heavy header first; the carrier carries hot.h
    rows = qincl.hub_rows(gr)
    check(rows and rows[0]['header'] == 'src/heavy.h' and rows[0]['own'] == 150, 'hubs: heavy.h first (50 commits x 3 units)', rows[:2])
    car = {r['header']: r for r in rows}.get('src/carrier.h')
    check(car is not None and car['carried'] == 40 and car['own'] == 0, 'hubs: carrier.h carries hot.h (2 units x 20)', car)
    hubr = {r['header']: r for r in rows}.get('src/hub.h')
    check(hubr is not None and hubr['carried'] == 2 * 3 + 2 * 2, 'hubs: hub.h carries used.h + unused.h (2 units x 3, 2 units x 2)', hubr)

    # the CLI end to end
    cf = os.path.join(root, 'churn.json')
    with open(cf, 'w', encoding='utf-8') as f:
        json.dump(CHURN, f)
    rc, out = cli(['whatif', '-hub.h:used.h', '--root', root, '--churn', cf])
    check(rc == 0 and 'UsedCounter (used.h; used in a.cpp)' in out, 'CLI whatif names the lost name', out)
    rc2, out2 = cli(['whatif', '--drop', 'hub.h:used.h', '--add', 'b.cpp:heavy.h', '--root', root, '--churn', cf])
    check(rc2 == 0 and 'UsedCounter (used.h; used in a.cpp)' in out2 and '| src/heavy.h | 3 | 4 |' in out2, 'CLI whatif --drop / --add (the PowerShell-safe form)', out2)
    rc, out = cli(['reach', 'hub.h', '--root', root, '--churn', cf])
    check(rc == 0 and 'game 2' in out and 'tools/rig/rig_test.cpp > src/hub.h' in out, 'CLI reach', out)
    rc, out = cli(['hubs', '--top', '3', '--root', root, '--churn', cf])
    check(rc == 0 and out.split('\n')[3].startswith('| src/heavy.h |'), 'CLI hubs: heavy.h on the first row', out)
    rc, out = cli(['unit', 'src/a.cpp', '--root', root, '--churn', cf, '--json'])
    u = json.loads(out)
    check(u['forced'] == 'src/pch_units.h' and u['headers'] == 6 and u['admit_mb'] is not None, 'CLI unit: forced PCH, 6 headers (pch_units hub used unused cond light), admit_estimate MB', u)

    # the cache: a changed file is re-read
    p = os.path.join(root, 'src', 'b.cpp')
    with open(p, 'w', encoding='utf-8', newline='\n') as f:
        f.write('#include "hub.h"\n#include "light.h"\n#include "heavy.h"\n')
    st = os.stat(p)
    os.utime(p, ns=(st.st_atime_ns, st.st_mtime_ns + 2_000_000_000))
    check(os.path.isfile(os.path.join(root, *g.CACHE_REL.split('/'))), 'the cache file is written')
    gr2 = g.load(root, None, CHURN)
    check(gr2.reach_count('src/heavy.h') == 4, 'the cache re-reads a changed file (b.cpp now includes heavy.h)', gr2.reach_count('src/heavy.h'))

    # --rev: the committed tree equals the working tree it was committed from
    git = ['git', '-C', root, '-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'commit.gpgsign=false', '-c', 'core.autocrlf=false']
    ok = subprocess.run(git + ['init', '-q'], capture_output=True).returncode == 0
    ok = ok and subprocess.run(git + ['add', 'CMakeLists.txt', 'src', 'tools'], capture_output=True).returncode == 0
    ok = ok and subprocess.run(git + ['commit', '-q', '-m', 'plant'], capture_output=True).returncode == 0
    check(ok, 'git commit of the planted tree')
    if ok:
        gr3 = g.load(root, 'HEAD', CHURN)
        check({f: gr3.reach_count(f, None) for f in gr2.files} == {f: gr2.reach_count(f, None) for f in gr2.files}, '--rev HEAD == the working tree')
        gr4 = g.load(root, 'HEAD')
        check(gr4.churn.get('src/heavy.h') == 1, 'churn from git log at the commit (heavy.h: 1 commit)', gr4.churn.get('src/heavy.h'))


def main():
    t0 = time.time()
    root = tempfile.mkdtemp(prefix='qincl_')
    try:
        plant(root)
        run(root)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    print('qincl_selftest: %d checks, %d failed (%.1f s)' % (N[0], len(FAILS), time.time() - t0))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
