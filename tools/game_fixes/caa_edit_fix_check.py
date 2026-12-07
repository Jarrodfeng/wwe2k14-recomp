#!/usr/bin/env python3
"""S112 CAARACE check: builds tools\\game_fixes\\caa_edit_fix_unit.cpp against src\\caa_edit_fix_core.h (synthetic guest memory, 0 game runs, no game,
no SDK), runs it, then builds each planted twin (a text-edited copy of the core; each must fail its NAMED check), then the wiring lints.
  py -I tools\\game_fixes\\caa_edit_fix_check.py [--root DIR]
Exit 0 = pass, 1 = fail."""
import argparse
import os
import subprocess
import sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
# twin name: (text in the core, replacement, the check that must fail)
TWINS = {
    # GBF-7: the job left on the worker (the game's own): the view word moves during its encode
    'job_on_worker': ('  p.machine = machine;\n  p.clear_at = desc + kDescFn;\n', '', 'race.record_restored'),
    # GBF-7: run now but the game's queued job keeps its callback: the job runs twice, the second on the worker
    'queued_kept': ('  p.clear_at = desc + kDescFn;\n', '', 'job.queued_runs_nothing'),
    # GBF-7: any job taken for the edit job
    'any_job': ('if (m.U32(desc + kDescFn) != kEditJobFn || m.U32(desc + kDescFn2) != 0) return p;',
                'if (m.U32(desc + kDescFn2) != 0) return p;', 'job.other_fn_untouched'),
    # GBF-8: the host's words kept after a stray press (the game's own)
    'list_words': ('if (page_cat >= kCategories || list_cat == page_cat) return r;', 'return r;', 'confirm.page_category'),
    # GBF-8: a pair written without the game's map naming the page's category
    'unverified': ('if (pair_cat == page_cat) {', 'if (true) {', 'confirm.refuse_unverified'),
}


def build(root, out, core_dir, exe):
    flags = ['-std=c++20', '-Wall', '-Wextra', '-g', '-O1', '-D_CRT_SECURE_NO_WARNINGS', '-fuse-ld=lld', '-I', core_dir]
    src = os.path.join(root, 'tools', 'game_fixes', 'caa_edit_fix_unit.cpp')
    return subprocess.run([CLANG] + flags + [src, '-o', exe], capture_output=True, text=True, cwd=out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    out = os.path.join(root, 'out', 's112', 'caarace')
    os.makedirs(out, exist_ok=True)

    def text(rel):
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'compile'))
        from module_text import part_text   # S115 SPLIT-3: a header's hooks live in <stem>.hooks.cpp; the module = header + part
        with open(os.path.join(root, rel), encoding='utf-8') as f:
            return f.read() + part_text(root, rel)
    exe = os.path.join(out, 'caa_edit_fix_unit.exe')
    b = build(root, out, os.path.join(root, 'src'), exe)
    if b.returncode:
        print('FAIL: did not compile\n' + b.stdout + b.stderr)
        return 1
    r = subprocess.run([exe], capture_output=True, text=True, cwd=out)
    print(r.stdout.strip())
    if r.returncode:
        print('FAIL: the unit test failed')
        return 1
    bad = 0
    core = text('src/caa_edit_fix_core.h')
    for name, (old, new, check) in TWINS.items():
        if core.count(old) != 1:
            print('FAIL: twin %s: the core line to plant is not there exactly once: %s' % (name, old.strip()))
            bad += 1
            continue
        d = os.path.join(out, 'twin_' + name)
        os.makedirs(d, exist_ok=True)
        with open(os.path.join(d, 'caa_edit_fix_core.h'), 'w', encoding='utf-8', newline='\n') as f:
            f.write(core.replace(old, new))
        texe = os.path.join(d, 'unit.exe')
        tb = build(root, d, d, texe)
        if tb.returncode:
            print('FAIL: twin %s did not compile\n%s%s' % (name, tb.stdout, tb.stderr))
            bad += 1
            continue
        p = subprocess.run([texe], capture_output=True, text=True, cwd=d)
        failed = [ln for ln in p.stdout.splitlines() if ln.startswith('FAIL')]
        ok = p.returncode != 0 and any(check in ln for ln in failed)
        print('twin %-14s %s (%s)' % (name, 'caught' if ok else 'NOT CAUGHT', check))
        bad += 0 if ok else 1
    need = [
        ('CMakeLists.txt', 'src/caa_edit_fix.hooks.cpp', 'the hooks are compiled (S115 S3: its part is a unit of the game)'),
        ('src/caa_edit_fix.h', 'REX_HOOK_RAW(sub_82372EE8)', 'the hook on the job constructor (GBF-7)'),
        ('src/caa_edit_fix.h', 'REX_HOOK_RAW(sub_83378DF8)', 'the hook on the part-placement controller (GBF-8)'),
        ('src/caa_edit_fix.h', 'Call(ctx, base, sub_822A5DC8, p.machine);', 'the edit job runs before the game builds its job'),
        ('src/caa_edit_fix.h', 'RealignHost(ctx, base, ctx.r3.u32);\n  __imp__sub_83378DF8(ctx, base);', 'the realign runs before the controller'),
        ('src/caa_edit_fix.h', 'DEPART FROM THE ORIGINAL GAME ON PURPOSE', 'the site says it departs from the game on purpose'),
        ('docs/GAME_BUG_FIXES.md', '| GBF-7 |', 'the edit job fix has its GBF-7 row'),
        ('docs/GAME_BUG_FIXES.md', '| GBF-8 |', 'the confirm fix has its GBF-8 row'),
        ('docs/renderer/360_HABITS.md', 'caa_edit_fix', 'the worker-thread job has its 360 habit row'),
    ]
    for rel, needle, what in need:
        if needle not in text(rel):
            print('FAIL: lint: %s (%s: %s missing)' % (what, rel, needle))
            bad += 1
    if any(x in core for x in ('<rex/', 'ppc/context')):
        print('FAIL: lint: the core includes a game / SDK header')
        bad += 1
    print('RESULT', 'OK' if bad == 0 else 'FAIL')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
