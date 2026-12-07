"""S111 EVENTID review: the check of src/event_bus_msgbox.h (the identity keys of the bus's `msgbox` line). No game, no game data.

    py -I tools/bus/msgbox_selftest.py

Compiles tools/bus/msgbox_test.cpp against src/ (clang++ -std=c++17) and runs it: a taken post's keys in order, a refused post (state 2)
and a post on another object leave the noted box alone, the box keys only while it is up (1..4), the body joins the game's wrapped lines,
is cut at 60 characters, escaped, and ends at a byte outside printable ASCII.
TEXT CHECKS pin the wiring: the hook notes the post before the original with the manager and the event (src/msgbox_post_hook.h), Tick
appends the keys to the msgbox line (src/event_bus.h), and kernel_overrides.h includes the hook once.
Exit 0 = all passed.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
problems = []

TEXT = [
    ('src/msgbox_post_hook.h', 'ev::msgbox::NotePost(mem, mgr, event, lr, ev::g_frame_now.load(std::memory_order_relaxed));',
     'the hook notes the manager and the event'),
    ('src/msgbox_post_hook.h', 'REX_HOOK_RAW(sub_8291FCA0) { wwe2k14::msgbox_post::OnPost(ctx, base); }', 'the hook sits on the post'),
    ('src/msgbox_post_hook.h', '__imp__sub_8291FCA0(ctx, base);', 'the original is called once'),
    ('src/event_bus.h', 'msgbox::Fields(mem, boxp, box)', 'Tick appends the keys to the msgbox line'),
    ('src/kernel_overrides.h', '#include "msgbox_post_hook.h"', 'the hook is included once'),
]


def check(ok, msg):
    if not ok:
        problems.append(msg)
        print('FAIL: ' + msg)


def clang():
    for c in (shutil.which('clang++'), r'C:\Program Files\LLVM\bin\clang++.exe', '/usr/bin/clang++'):
        if c and os.path.exists(c):
            return c
    raise RuntimeError('no clang++ found (tools\\env.ps1 puts the project\'s LLVM on PATH)')


def read(rel):
    sys.path.insert(0, os.path.join(REPO, 'tools', 'compile'))
    from module_text import part_text   # S115 SPLIT-3: a header's hooks live in <stem>.hooks.cpp; the module = header + part
    with open(os.path.join(REPO, *rel.split('/')), encoding='utf-8') as f:
        return f.read() + part_text(REPO, rel)


def main():
    tmp = tempfile.mkdtemp(prefix='msgbox_unit_')
    try:
        exe = os.path.join(tmp, 'msgbox_test.exe')
        r = subprocess.run([clang(), '-std=c++17', '-O0', '-I', os.path.join(REPO, 'src'), os.path.join(HERE, 'msgbox_test.cpp'),
                            '-o', exe], capture_output=True, text=True, timeout=240)
        check(r.returncode == 0, 'compile failed: ' + r.stderr[-1500:])
        if r.returncode == 0:
            r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
            out = r.stdout.replace('\r\n', '\n').strip()
            print(out if r.returncode else (out.splitlines()[-1] if out else '(no output)'))
            check(r.returncode == 0, 'the unit failed')
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for rel, text, what in TEXT:
        check(read(rel).count(text) == 1, 'text check: %s (%r once in %s)' % (what, text, rel))
    print('msgbox selftest: %d problems' % len(problems))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
