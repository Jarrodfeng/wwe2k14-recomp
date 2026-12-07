r"""self_reg_gate (S115 S3, docs\research\s115\SPLIT3PROBE.md sections 4 and 7.4): every header that works by being INCLUDED is compiled.

A header of src\ whose namespace scope holds `inline const bool NAME = (...)`, `inline const bool NAME = [...] {...}()` or `inline const bool NAME = F(...)` registers itself
(a slot, a handler push, a cvar reader) when some unit of the game includes it. Before S3 every such header was reached through
src\wwe2k14_app.h's module list; after it, a header that loses its last includer is compiled NOWHERE and its registration stops with no
error (`!caw`, `!director`, the 30 Years direct start, ...). src\app\app_registrations.cpp is the one unit that includes the ones nothing
else includes.

Rule: every such header is reached (by the include walk, every condition taken) from a unit of the game target (CMakeLists.txt's
WWE2K14_MAIN_SOURCES + WWE2K14_SOURCES, the hook parts among them). A header reached only under a platform condition counts as reached
(the walk takes both arms): the Android syntax check judges the arms.

  py -I tools\compile\self_reg_gate.py [--root DIR]     the rule (exit 1 and one line per header nothing compiles)
  py -I tools\compile\self_reg_gate.py --selftest
`app_units.py --check` runs the same rule.
"""
import argparse
import os
import re
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cvar_shard as cs   # the include walk of the game target (Tree.reach)

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# `= (...)`, `= [...] {...}()` and a call `= Register(...)` (S115 S3 review: cas_goto.h, cas_pick.h, cas_row.h, finisher_pick.h, mode_pick.h, omg_wish.h,
# table_fire.h register with `= AddHostStateSource(...)`); `\s*` spans a line break (menu_goto.h g_home_registered).
SELF_REG = re.compile(r'^[ \t]*inline\s+const\s+bool\s+(\w+)\s*=\s*(?:[(\[]|[A-Za-z_][\w:]*\s*\()', re.M)
HEADER_EXT = ('.h', '.hpp', '.inc', '.inl')


def self_registering(root):
    """{header rel: [names]} of the headers of src that register by being included."""
    out = {}
    for dp, dn, fn in os.walk(os.path.join(root, 'src')):
        dn.sort()
        for f in sorted(fn):
            if not f.endswith(HEADER_EXT):
                continue
            p = os.path.join(dp, f)
            try:
                with open(p, encoding='utf-8', errors='replace') as fh:
                    text = fh.read()
            except OSError:
                continue
            names = SELF_REG.findall(text)
            if names:
                out[os.path.relpath(p, root).replace('\\', '/')] = names
    return out


def unreached(root):
    """[(header, names)] of the self-registering headers no unit of the game reaches."""
    tree = cs.Tree(root)
    reach = set(tree.reach())
    for rel in list(reach):   # a split part (`// split:` include, e.g. reader/*.inc) is a run of its parent's text: reached with it
        reach.update(f for _s, _e, f, _o in tree.rd_unit(rel)[1])
    return [(h, n) for h, n in sorted(self_registering(root).items()) if h not in reach]


def check(root, say=print):
    bad = unreached(root)
    for h, names in bad:
        say('FAIL %s: registers by being included (%s) and no unit of the game includes it: its registration never runs '
            '(include it from src/app/app_registrations.cpp, or from the unit that needs it)' % (h, ', '.join(names)))
    return bad


def selftest():
    fails = []
    tmp = tempfile.mkdtemp(prefix='self_reg_gate_')
    try:
        def w(rel, text):
            p = os.path.join(tmp, rel)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, 'w', encoding='utf-8') as f:
                f.write(text)
        w('CMakeLists.txt', 'set(WWE2K14_MAIN_SOURCES\n    src/main.cpp\n    src/app/app_registrations.cpp\n)\nset(WWE2K14_SOURCES\n    src/plain.cpp\n)\n')
        w('src/main.cpp', '#include "a.h"\n')
        w('src/plain.cpp', '#include "sub/b.h"\n')
        w('src/app/app_registrations.cpp', '#include "../c.h"\n')
        w('src/a.h', '#pragma once\nnamespace x {\ninline const bool g_registered = (slot = &F, true);\n}\n')
        w('src/sub/b.h', '#pragma once\n#if defined(__ANDROID__)\n#include "d.h"\n#endif\n')
        w('src/sub/d.h', 'inline const bool kRegistered = [] {\n  return true;\n}();\n')
        w('src/c.h', 'inline const bool g_live = (q = 1, true);\n')
        w('src/lost.h', '#pragma once\ninline const bool g_registered = (slot = &G, true);\n')
        # S115 S3 review: the call form (cas_goto.h ... table_fire.h: `= AddHostStateSource(&LookupState, &ReadState);`) registers too
        w('src/lost_call.h', '#pragma once\ninline const bool g_states_registered = AddHostStateSource(&Lookup, &Read);\n')
        w('src/plainvar.h', 'inline const bool kOn = true;\n')
        sr = self_registering(tmp)
        if sorted(sr) != ['src/a.h', 'src/c.h', 'src/lost.h', 'src/lost_call.h', 'src/sub/d.h']:
            fails.append('the pattern finds the (...), [...] and call forms only, not a plain constant: %s' % sorted(sr))
        got = [h for h, _n in unreached(tmp)]
        if got != ['src/lost.h', 'src/lost_call.h']:
            fails.append('only the headers no unit includes fail (a conditional include counts, the registrations unit counts): %s' % got)
        w('src/app/app_registrations.cpp', '#include "../c.h"\n#include "../lost.h"\n#include "../lost_call.h"\n')
        if unreached(tmp):
            fails.append('the header passes once a unit includes it')
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print('self_reg_gate selftest: %s' % ('OK (3 cases)' if not fails else 'FAIL: ' + '; '.join(fails)))
    return 1 if fails else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default=REPO)
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    bad = check(a.root)
    n = len(self_registering(a.root))
    print('self_reg_gate: %s (%d self-registering header(s))' % ('PASS' if not bad else 'FAIL, %d compiled nowhere' % len(bad), n))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
