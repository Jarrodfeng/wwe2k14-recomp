#!/usr/bin/env python3
r"""hook_units_selftest (S115 SPLIT-1): tools\compile\hook_units.py on planted trees (never the real one).

  py -I tools\compile\hook_units_selftest.py      (also `py -I tools\compile\hook_units.py --selftest`)

Cases: M1 (REX_HOOK_RAW with a lint marker, REX_HOOK, a REX_FUNC declaration that stays), M2 (a hook macro of ours, and one made of it), M3 (a REX_EXTERN
directly above that moves, a shared one that stays), M4 (a mid-asm function in a namespace, one whose name another header uses: its prototype stays; a
JNI export under an Android include route), #if / #else arms, every refusal, --check before / after, the CMake block, idempotence, append on a newer
header, --restore-check PASS and a planted one-character change FAIL, and the objects: clang compiles the tree before and after (with and without the
#if's macro) and the defined symbol set is equal, each hook now defined by its part's object. S115 review: a route and an #if with a string literal
(`__has_include("hi.h")`) keep the file name in the part (25, 26); nested namespace blocks, a static helper, a using alias / directive (27).
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hook_units as hu  # noqa: E402

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
NM = r'C:\Program Files\LLVM\bin\llvm-nm.exe'

CMAKE = '''set(WWE2K14_SOURCES
    src/plain.cpp
)
set(WWE2K14_MAIN_SOURCES
    src/main.cpp
    # BEGIN hook units (tools/compile/hook_units.py)
    # END hook units
)
'''

STUB = '''#pragma once
struct PPCContext { int r; };
struct PPCRegister { unsigned u32; unsigned long long u64; };
#define REX_FUNC(name) void name(PPCContext& ctx, unsigned char* base)
#define REX_HOOK_RAW(name) extern "C" REX_FUNC(name)
#define REX_EXTERN(name) extern "C" REX_FUNC(name)
#define REX_HOOK(sub, fn) extern "C" REX_FUNC(sub) { (void)ctx; (void)base; (void)fn; }
typedef int JNIEnv;
typedef int jclass;
#define JNIEXPORT __attribute__((visibility("default")))
#define JNICALL
'''

HOOKMAC = '''#pragma once
#define MY_HOOK(n) REX_HOOK_RAW(n) { (void)ctx; (void)base; }
#define MY_HOOKS(n) MY_HOOK(n##_a) MY_HOOK(n##_b)
'''

A_H = '''#pragma once
#include "rex_stub.h"
#include "hookmac.h"

REX_EXTERN(__imp__sub_1);  // the original of sub_1
REX_EXTERN(__imp__sub_8);

namespace wwe2k14::a {
inline int Helper() { return 1; }
inline void Call8(PPCContext& ctx, unsigned char* base) { __imp__sub_8(ctx, base); }
}  // namespace wwe2k14::a

// SKIP-ORIGINAL: planted marker for sub_1
// (a second comment line)
REX_HOOK_RAW(sub_1) {
  __imp__sub_1(ctx, base);
}

#if defined(FEATURE_X)
REX_EXTERN(__imp__sub_3);
// marker for sub_3
REX_HOOK_RAW(sub_3) {
#if 1
  __imp__sub_3(ctx, base);
#endif
}
#else
REX_HOOK(sub_4, 0);
#endif

REX_EXTERN(__imp__sub_8);
REX_HOOK_RAW(sub_8) {
  wwe2k14::a::Call8(ctx, base);
}

namespace wwe2k14::a {

struct Kept { int v = 0; };

// mid-asm (config\\x.toml)
bool wwe2k14_mid(PPCRegister& r3) {
  return r3.u32 != 0;
}

int Used(int x) {
  return x + Helper();
}

}  // namespace wwe2k14::a

MY_HOOKS(sub_5)
MY_HOOK(sub_6);
REX_FUNC(sub_7);
'''

REF_H = '''#pragma once
namespace wwe2k14::a { inline int Twice(int x) { return Used(x) * 2; } }
'''

JNI_H = '''#pragma once
#include "rex_stub.h"
extern "C" JNIEXPORT void JNICALL Java_x_y(JNIEnv*, jclass) {
}
'''

SHARED_H = '''#pragma once
#include "rex_stub.h"
REX_HOOK_RAW(sub_20) {
  (void)ctx; (void)base;
}
'''

BAD_H = '''#pragma once
struct S {
  REX_HOOK_RAW(sub_9) { }
};
#define LOCAL_M 1
REX_HOOK_RAW(sub_10) { int v = LOCAL_M; (void)v; }
#undef LOCAL_M
int DefArgs(int a = 1) { return a; }
#if C
int z;
REX_HOOK_RAW(sub_12) {
#endif
}
REX_HOOK_RAW(sub_13) { } int after_it;
UNKNOWN_DEF(foo) {
}
namespace {
REX_HOOK_RAW(sub_14) { }
}
'''

# S115 SPLIT-1 review: a header reached only under `#if __has_include("...")` (mouse_creation.h's route to store_watch.h / icall_observe.h) and a hook
# under such an #if: the part's #if must keep the file name (cvar_shard.directives reads the BLANKED text: `__has_include("     ")` is silently 0)
HI_H = '''#pragma once
#include "rex_stub.h"
REX_HOOK_RAW(sub_40) {
  (void)ctx; (void)base;
}
#if __has_include("rex_stub.h")
REX_HOOK_RAW(sub_41) {
  (void)ctx; (void)base;
}
#endif
'''

# nested namespace blocks, a `static` helper, a `using` alias and a using-directive of the header that the moved bodies name (the part includes its header first)
NEST_H = '''#pragma once
namespace outer {
namespace inner {
static int StaticHelp() { return 3; }
using Alias = int;
}  // namespace inner
using namespace inner;
namespace inner {

Alias NestFn(Alias v) {
  return v + StaticHelp();
}

}  // namespace inner

int OuterFn() {
  Alias a = StaticHelp();
  return a;
}
}  // namespace outer
'''

INC = '''REX_HOOK_RAW(sub_15) {
}
'''

MAIN = '''#include "rex_stub.h"
#include "a.h"
#ifdef __ANDROID__
#include "jni_x.h"
#endif
#include "ref.h"
#include "shared.h"
#if __has_include("hi.h")
#include "hi.h"
#endif
#include "nest.h"
#ifdef PLANT_BAD
#include "bad.h"
#include "defs.inc"
int k = DefArgs();
#endif
int main() { return wwe2k14::a::Twice(1); }
'''

PLAIN = '''#include "rex_stub.h"
#include "shared.h"
'''


def put(root, rel, text):
    p = os.path.join(root, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'w', encoding='utf-8', newline='') as f:
        f.write(text)


def rd(root, rel):
    try:
        with open(os.path.join(root, rel), encoding='utf-8', newline='') as f:
            return f.read()
    except OSError:
        return None


def git(root, *a):
    return subprocess.run(['git', '-C', root] + list(a), capture_output=True, text=True)


def plant(root):
    put(root, 'CMakeLists.txt', CMAKE)
    for rel, t in (('src/rex_stub.h', STUB), ('src/hookmac.h', HOOKMAC), ('src/a.h', A_H), ('src/ref.h', REF_H), ('src/jni_x.h', JNI_H),
                   ('src/shared.h', SHARED_H), ('src/bad.h', BAD_H), ('src/defs.inc', INC), ('src/main.cpp', MAIN), ('src/plain.cpp', PLAIN),
                   ('src/hi.h', HI_H), ('src/nest.h', NEST_H)):
        put(root, rel, t)
    git(root, 'init', '-q')
    git(root, 'add', '-A')
    git(root, '-c', 'user.name=t', '-c', 'user.email=t@t', 'commit', '-q', '-m', 'base')


def run(fn, *a):
    out = []
    rc = fn(*a, say=out.append)
    return rc, '\n'.join(out)


def symbols(root, units, defines):
    """{symbol: object basename} of the defined external symbols of `units` compiled with `defines` (None when clang is missing)."""
    if not (os.path.isfile(CLANG) and os.path.isfile(NM)):
        return None
    out = {}
    od = os.path.join(root, 'obj')
    os.makedirs(od, exist_ok=True)
    for u in units:
        o = os.path.join(od, os.path.basename(u) + '.o')
        r = subprocess.run([CLANG, '-std=c++20', '-c', '-w', '-target', 'x86_64-pc-linux-gnu', '-I' + os.path.join(root, 'src')] + ['-D' + d for d in defines]
                           + [os.path.join(root, u), '-o', o], capture_output=True, text=True)
        if r.returncode:
            raise RuntimeError('%s did not compile: %s' % (u, r.stderr[-800:]))
        r = subprocess.run([NM, '--defined-only', '--extern-only', o], capture_output=True, text=True)
        for ln in r.stdout.splitlines():
            parts = ln.split()
            if len(parts) == 3 and parts[1] in 'TDBR' and not parts[2].startswith('_GLOBAL__sub_I'):
                out.setdefault(parts[2], set()).add(os.path.basename(u))
    return out


def main():
    fails = []

    def ok(cond, what):
        print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
        if not cond:
            fails.append(what)

    root = tempfile.mkdtemp(prefix='hook_units_st_')
    try:
        plant(root)
        units0 = ['src/main.cpp', 'src/plain.cpp']
        before = {d: symbols(root, units0, d) for d in ((), ('FEATURE_X',), ('__ANDROID__',))}
        rc, out = run(hu.run_list, root, [])
        ok('src/a.h' in out and re.search(r'src/a\.h\s+4\s+2\s+2\s+0', out) is not None, '1 --list: a.h holds 4 hooks (sub_1, sub_3, sub_4, sub_8), 2 macro calls, 2 functions')
        rc, out = run(hu.run_list, root, ['src/a.h'])
        ok('function wwe2k14::a::wwe2k14_mid' in out or 'function wwe2k14_mid' in out, '2 --list a.h: what pins it names the mid-asm function')
        rc, out = run(hu.run_check, root, [])
        ok(rc == 1 and 'a strong definition in a header' in out and 'a plain unit' in out, '3 --check before the move FAILS (definitions in headers; shared.h reached by a plain unit)')
        rc, out = run(hu.run_apply, root, [])
        for why in ('inside a class / function body', 'which the header #undefs further down', 'default arguments, and its prototype must stay',
                    'an #if / #else crosses the definition', 'does not end its own line', 'a definition made by a macro that is not a hook macro',
                    'inside an anonymous namespace', 'a strong definition in a inc'):
            ok(why in out, '4 refused: %s' % why)
        ok(rc == 1, '4 apply exits 1 while refusals stand')
        a = rd(root, 'src/a.h')
        part = rd(root, 'src/a.hooks.cpp') or ''
        ok('// hooks: a.hooks.cpp' in a and 'REX_HOOK_RAW(sub_1)' not in a and 'REX_HOOK(sub_4' not in a and 'MY_HOOKS(sub_5)' not in a, '5 a.h: the mark line, no hook left')
        ok(re.search(r'^int Used\(int x\);$', a, re.M) is not None and 'bool wwe2k14_mid' not in a, '6 M4: Used keeps a prototype (ref.h names it); the mid-asm function moved whole')
        ok('REX_FUNC(sub_7);' in a and 'MY_HOOK(sub_6)' not in a, '7 a REX_FUNC declaration stays; a call of a hook macro of ours moved')
        ok(a.count('REX_EXTERN(__imp__sub_8);') == 2 and 'REX_EXTERN(__imp__sub_3);' not in a and 'REX_EXTERN(__imp__sub_1);' in a,
           '8 M3: sub_3\'s REX_EXTERN moved; sub_8\'s (named by an inline helper) and the top block stay')
        ok('struct Kept' in a and 'inline int Helper' in a, '9 types and inline helpers stay')
        ok(part.startswith('// a.hooks.cpp') and '#include "a.h"' in part and '// SKIP-ORIGINAL: planted marker for sub_1' in part, '10 the part: head, include, the lint marker moved with its hook')
        ok(re.search(r'#if defined\(FEATURE_X\)\n(?://.*\n)*REX_EXTERN\(__imp__sub_3\);', part) is not None and '#if !defined(FEATURE_X)\nREX_HOOK(sub_4, 0);' in part,
           '11 #if / #else arms re-opened in the part')
        ok(re.search(r'namespace wwe2k14::a \{\n\n?(?://.*\n)?bool wwe2k14_mid', part) is not None and '}  // namespace wwe2k14::a' in part, '12 the namespace re-opened around M4')
        j = rd(root, 'src/jni_x.hooks.cpp') or ''
        ok('#if defined(__ANDROID__)\n#include "jni_x.h"\n#endif' in j and 'Java_x_y' in j, '13 the include route (an Android #ifdef) wraps the JNI part')
        cm = rd(root, 'CMakeLists.txt')
        ok('    # BEGIN hook units (tools/compile/hook_units.py)\n    src/a.hooks.cpp\n    src/hi.hooks.cpp\n    src/jni_x.hooks.cpp\n    src/nest.hooks.cpp\n'
           '    src/shared.hooks.cpp\n    # END hook units' in cm,
           '14 the CMake block lists the parts, sorted')
        hp = rd(root, 'src/hi.hooks.cpp') or ''
        ok(re.search(r'#if \(?__has_include\("hi\.h"\)\)?\n#include "hi\.h"\n#endif', hp) is not None and '__has_include("rex_stub.h")' in hp,
           '25 a route / an #if with a string literal (__has_include("...")) keeps its file name in the part (%r)' % hp[:400])
        rc, out = run(hu.run_check, root, ['src/a.h', 'src/jni_x.h', 'src/shared.h', 'src/hi.h', 'src/nest.h'])
        ok(rc == 0, '15 --check --only the converted headers PASSES after the move' + ('' if rc == 0 else ': ' + out[-400:]))
        rc, out = run(hu.run_check, root, [])
        ok(rc == 1 and 'refused' in out, '16 --check of the whole tree still FAILS on the refusals')
        rc, out = run(hu.run_restore_check, root, 'HEAD', [])
        ok(rc == 0, '17 --restore-check HEAD: every header restored byte for byte' + ('' if rc == 0 else ': ' + out[-600:]))
        snap = {r: rd(root, r) for r in ('src/a.h', 'src/a.hooks.cpp', 'CMakeLists.txt')}
        run(hu.run_apply, root, [])
        ok(all(rd(root, r) == t for r, t in snap.items()), '18 a second run changes nothing')
        after = {d: symbols(root, units0 + ['src/a.hooks.cpp', 'src/jni_x.hooks.cpp', 'src/shared.hooks.cpp', 'src/hi.hooks.cpp', 'src/nest.hooks.cpp'], d)
                 for d in before}
        if before[()] is None:
            print('note: clang / llvm-nm not found: the object cases are not run')
        else:
            for d in before:
                ok(set(before[d]) == set(after[d]), '19 objects (%s): the defined symbol set is equal before and after' % (' '.join(d) or 'no macro'))
            ok(after[('FEATURE_X',)].get('sub_3') == {'a.hooks.cpp'} and after[()].get('sub_4') == {'a.hooks.cpp'} and after[()].get('sub_1') == {'a.hooks.cpp'}
               and after[('__ANDROID__',)].get('Java_x_y') == {'jni_x.hooks.cpp'} and after[()].get('sub_20') == {'shared.hooks.cpp'},
               '20 each hook / JNI export is defined by its part\'s object only')
            ok(after[()].get('sub_40') == {'hi.hooks.cpp'} and after[()].get('sub_41') == {'hi.hooks.cpp'},
               '26 the hooks under the __has_include route / #if are defined by their part (not compiled away)')
            nest = {s: o for s, o in after[()].items() if 'NestFn' in s or 'OuterFn' in s}
            ok(len(nest) == 2 and all(o == {'nest.hooks.cpp'} for o in nest.values()),
               '27 nested namespaces, a static helper, a using alias / directive of the header: the moved functions compile in their part (%s)' % nest)
        # 21 restore-check catches a changed character
        put(root, 'src/a.hooks.cpp', part.replace('__imp__sub_1(ctx, base);', '__imp__sub_1(ctx, base) ;'))
        rc, out = run(hu.run_restore_check, root, 'HEAD', [])
        ok(rc == 1 and 'src/a.h' in out, '21 --restore-check FAILS on a one-character change in a part')
        put(root, 'src/a.hooks.cpp', part)
        # 22 append: a merged lane writes a new hook into the converted header
        git(root, 'add', '-A')
        git(root, '-c', 'user.name=t', '-c', 'user.email=t@t', 'commit', '-q', '-m', 'converted')
        put(root, 'src/a.h', rd(root, 'src/a.h') + '\n// a new hook of a later lane\nREX_HOOK_RAW(sub_30) {\n  (void)ctx; (void)base;\n}\n')
        git(root, 'add', '-A')
        git(root, '-c', 'user.name=t', '-c', 'user.email=t@t', 'commit', '-q', '-m', 'a lane merged a hook into the header')
        rc, out = run(hu.run_apply, root, ['src/a.h'])
        p2 = rd(root, 'src/a.hooks.cpp')
        ok(p2.startswith(part) and 'REX_HOOK_RAW(sub_30)' in p2[len(part):] and 'REX_HOOK_RAW(sub_30)' not in rd(root, 'src/a.h') and 'appended' in out,
           '22 a new hook in a converted header is APPENDED; the existing part text is untouched')
        rc, out = run(hu.run_restore_check, root, 'HEAD', ['src/a.h'])
        ok(rc == 0, '23 --restore-check of the appended chunk against the commit before it' + ('' if rc == 0 else ': ' + out[-400:]))
        # 24 a part the CMake block does not list
        put(root, 'src/z.hooks.cpp', '#include "z.h"\n')
        put(root, 'src/z.h', '#pragma once\n')
        rc, out = run(hu.run_check, root, ['src/a.h'])
        ok(rc == 1 and 'src/z.hooks.cpp is not in the CMake hook-units block' in out, '24 --check FAILS on a part the CMake block does not list')
        # 28 (S115 SPLIT-2 review B): a part compiles its header's whole closure. w.h is converted, m.h (in w.h's closure) still holds a mid-asm
        # function: it is compiled in main.cpp AND in w.hooks.cpp (crowd_wide.h through nf/frustum_cull.hooks.cpp: a duplicate symbol at the link).
        # --check --only the converted header must see it (the closure is judged whatever --only says); converting m.h clears it.
        r2 = tempfile.mkdtemp(prefix='hook_units_st2_')
        try:
            put(r2, 'CMakeLists.txt', CMAKE)
            put(r2, 'src/rex_stub.h', STUB)
            put(r2, 'src/m.h', '#pragma once\n#include "rex_stub.h"\nbool wwe2k14_m(PPCRegister& r3) {\n  return r3.u32 != 0;\n}\n')
            put(r2, 'src/w.h', '#pragma once\n#include "rex_stub.h"\n#include "m.h"\nREX_HOOK_RAW(sub_50) {\n  (void)ctx; (void)base;\n}\n')
            put(r2, 'src/main.cpp', '#include "w.h"\nint main() { return 0; }\n')
            put(r2, 'src/plain.cpp', '#include "rex_stub.h"\n')
            run(hu.run_apply, r2, ['src/w.h'])
            rc, out = run(hu.run_check, r2, ['src/w.h'])
            ok(rc == 1 and 'src/m.h' in out and 'src/w.hooks.cpp' in out,
               '28 --check --only w.h FAILS: m.h, in the part w.hooks.cpp\'s closure, still holds a strong definition (%s)' % out[-300:])
            run(hu.run_apply, r2, ['src/m.h'])
            rc, out = run(hu.run_check, r2, ['src/w.h'])
            ok(rc == 0, '28 converting m.h clears it' + ('' if rc == 0 else ': ' + out[-300:]))
            # 29 (S115 SPLIT-4, the SPLIT-3 review's link failure): l.h only DECLARES the inline o::Sub (o.h defines it; main.cpp includes o.h later) and
            # calls it. The part l.hooks.cpp must include o.h after l.h; --check FAILS without that line; restore-check ignores it.
            put(r2, 'src/o.h', '#pragma once\nnamespace o {\ninline int Sub(int x) { return x + 1; }\n}  // namespace o\n')
            put(r2, 'src/l.h', '#pragma once\n#include "rex_stub.h"\nnamespace o {\ninline int Sub(int x);   // (defined in o.h: a cycle breaker)\n}\n'
                'inline int UseSub(int x) { return o::Sub(x); }\nREX_HOOK_RAW(sub_60) {\n  (void)UseSub(1); (void)ctx; (void)base;\n}\n')
            put(r2, 'src/main.cpp', '#include "w.h"\n#include "l.h"\n#include "o.h"\nint main() { return 0; }\n')
            git(r2, 'init', '-q')
            git(r2, 'add', '-A')
            git(r2, '-c', 'user.name=t', '-c', 'user.email=t@t', 'commit', '-q', '-m', 'base')
            run(hu.run_apply, r2, ['src/l.h'])
            lp = rd(r2, 'src/l.hooks.cpp') or ''
            ok('#include "l.h"\n#include "o.h"  // hook_units: defines o::Sub (declared only in l.h)\n' in lp,
               '29 the part includes the defining header o.h right after l.h (%r)' % lp[:400])
            rc, out = run(hu.run_check, r2, [])
            ok(rc == 0, '29 --check PASSES with the line' + ('' if rc == 0 else ': ' + out[-300:]))
            rc, out = run(hu.run_restore_check, r2, 'HEAD', [])
            ok(rc == 0, '29 --restore-check ignores the defining-header line' + ('' if rc == 0 else ': ' + out[-300:]))
            put(r2, 'src/l.hooks.cpp', lp.replace('#include "o.h"  // hook_units: defines o::Sub (declared only in l.h)\n', ''))
            rc, out = run(hu.run_check, r2, [])
            ok(rc == 1 and 'src/l.hooks.cpp: its defining-header lines differ' in out, '29 --check FAILS when the part lacks the line (%s)' % out[-300:])
            run(hu.run_apply, r2, [])
            ok(rd(r2, 'src/l.hooks.cpp') == lp, '29 apply puts it back (also in a part converted earlier)')
            # 30 (S115 SPLIT-4 review): a header of OURS outside src\ in a part's closure (probes\probe_api.h is in 27) is judged as src\'s are; a vendored
            # third_party\ header is not (its linkage is its own macros' business: stb_image_write.h under diag_jpeg.h's STB_IMAGE_WRITE_STATIC)
            put(r2, 'probes/pr.h', '#pragma once\nint ProbeStrong(int x) { return x; }\n')
            put(r2, 'third_party/v/v.h', '#pragma once\nint VendorFn(int x) { return x; }\n')
            lh = rd(r2, 'src/l.h') or ''
            put(r2, 'src/l.h', lh.replace('#include "rex_stub.h"\n', '#include "rex_stub.h"\n#include "../probes/pr.h"\n#include "../third_party/v/v.h"\n', 1))
            rc, out = run(hu.run_check, r2, [])
            ok(rc == 1 and 'probes/pr.h: holds 1 strong definition(s) and the part src/l.hooks.cpp includes it' in out and 'third_party/v/v.h' not in out,
               '30 --check judges our probes/ header in a part closure, not a third_party/ one (%s)' % out[-400:])
            put(r2, 'src/l.h', lh)
            # 31 (S115 HOOKCHECK, the planted twin of the reach rewrite): --check takes WHICH units reach a header from a walk of the files (every #if branch
            # taken), not from cvar_shard's (header, route) walk. A hook in a header reached ONLY through an #ifdef'd include, by main.cpp and by a plain
            # unit, must still FAIL both ways; the tree without it passes again.
            put(r2, 'src/q.h', '#pragma once\n#include "rex_stub.h"\nREX_HOOK_RAW(sub_70) {\n  (void)ctx; (void)base;\n}\n')
            put(r2, 'src/p.h', '#pragma once\n#ifdef FEATURE_Q\n#include "q.h"\n#endif\n')
            mc, pc = rd(r2, 'src/main.cpp'), rd(r2, 'src/plain.cpp')
            put(r2, 'src/main.cpp', '#include "p.h"\n' + mc)
            put(r2, 'src/plain.cpp', pc + '#include "p.h"\n')
            rc, out = run(hu.run_check, r2, [])
            ok(rc == 1 and 'src/q.h:3  hook sub_70: a strong definition in a header' in out and 'src/q.h: holds 1 strong definition(s) and a plain unit' in out,
               '31 --check FAILS on a hook in a header reached only through an #ifdef\'d include, by main.cpp and by a plain unit (%s)' % out[-400:])
            put(r2, 'src/main.cpp', mc)
            put(r2, 'src/plain.cpp', pc)
            os.remove(os.path.join(r2, 'src/q.h'))
            os.remove(os.path.join(r2, 'src/p.h'))
            rc, out = run(hu.run_check, r2, [])
            ok(rc == 0, '31 the tree without the planted header passes again' + ('' if rc == 0 else ': ' + out[-300:]))
        finally:
            shutil.rmtree(r2, ignore_errors=True)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    print('hook_units selftest: %s (%d failed)' % ('PASS' if not fails else 'FAIL', len(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
