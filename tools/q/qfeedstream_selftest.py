r"""Selftest of tools\q\qfeedstream.py (S111 FEEDLOC2): the stream-only set from the preprocessor guards, planted trees in memory (0 game runs).
Each case has its twin: the same file reached through an unguarded include is NOT marked.   py -I tools\q\qfeedstream_selftest.py"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qfeedstream as S   # noqa: E402

FAILS = []


def check(name, ok, extra=''):
    print('%s  %s' % ('ok  ' if ok else 'FAIL', name))
    if not ok:
        FAILS.append(name)
        if extra:
            print('      ' + extra)


def so(files, roots, off=None):
    return S.stream_only(files, set(roots), set(roots if off is None else off))


def main():
    # guard parsing
    check('guard: WWE2K14_STREAM() is on, !WWE2K14_STREAM() is off, && keeps it, || and other macros are none',
          [S.guard_of(x) for x in ('WWE2K14_STREAM()', '!WWE2K14_STREAM()', 'WWE2K14_STREAM() && X', '!WWE2K14_STREAM() && !defined(Y)', 'WWE2K14_STREAM() || X', 'FOO')]
          == ['on', 'off', 'on', 'off', None, None])
    base = {'src/main.cpp': '#include "a.h"\n#if WWE2K14_STREAM()\n#include "g.h"\n#endif\n',
            'src/a.h': '#include "b.h"\n', 'src/b.h': '', 'src/g.h': '#include "h.h"\n', 'src/h.h': '', 'src/orphan.h': '#include "b.h"\n'}
    got = so(base, ['src/main.cpp'])
    check('a header included only inside #if WWE2K14_STREAM() is marked, and what only it includes (transitive)', got == {'src/g.h', 'src/h.h'}, str(sorted(got)))
    check('twin: an unguarded file (a.h, b.h) and an orphan nobody includes are not marked', not ({'src/a.h', 'src/b.h', 'src/orphan.h'} & got))
    both = dict(base, **{'src/a.h': '#include "b.h"\n#include "g.h"\n'})
    check('twin: g.h also included unguarded by a.h -> not marked, nor h.h', so(both, ['src/main.cpp']) == set())
    neg = {'src/main.cpp': '#if !WWE2K14_STREAM()\n#include "x.h"\n#else\n#include "y.h"\n#endif\n#include "z.h"\n', 'src/x.h': '', 'src/y.h': '', 'src/z.h': ''}
    check('#if !STREAM: x.h reached, its #else y.h stream-only, z.h after #endif reached', so(neg, ['src/main.cpp']) == {'src/y.h'}, str(so(neg, ['src/main.cpp'])))
    nest = {'src/main.cpp': '#if WWE2K14_STREAM()\n#if FOO\n#include "n.h"\n#endif\n#endif\n#if FOO || WWE2K14_STREAM()\n#include "o.h"\n#endif\n', 'src/n.h': '', 'src/o.h': ''}
    check('a nested ordinary #if inside a stream block stays stream-only; a `||` condition is an ordinary block (reached)', so(nest, ['src/main.cpp']) == {'src/n.h'})
    cm = {'src/main.cpp': '', 'src/so.cpp': '#include "q.h"\n', 'src/q.h': ''}
    check('a .cpp in the stream-only list (a root of `all`, not of `off`) is marked, with what it includes',
          so(cm, ['src/main.cpp', 'src/so.cpp'], ['src/main.cpp']) == {'src/so.cpp', 'src/q.h'})
    check('twin: the same .cpp compiled by the off build too is not marked', so(cm, ['src/main.cpp', 'src/so.cpp']) == set())
    cmt = {'src/main.cpp': '// #include "c.h"\n/* #include "c.h" */\n#if WWE2K14_STREAM()\n#include "c.h"\n#endif\n', 'src/c.h': ''}
    check('an include in a comment is no include (the stream one decides)', so(cmt, ['src/main.cpp']) == {'src/c.h'})
    rel = {'src/main.cpp': '#include "sub/a.h"\n', 'src/sub/a.h': '#if WWE2K14_STREAM()\n#include "../sub2/g.h"\n#endif\n', 'src/sub2/g.h': ''}
    check('an include spelt relative to the includer (../sub2/g.h from src\\sub\\a.h) resolves', so(rel, ['src/main.cpp']) == {'src/sub2/g.h'})
    # the real tree: reader.h and d3_guest_core.h are stream-only, a plain renderer file is not (when the tree is here)
    root = os.path.abspath(os.path.join(HERE, '..', '..'))
    if os.path.isdir(os.path.join(root, 'src', 'renderer_adapter')):
        real = S.stream_only_files(root)
        check('real tree: renderer_adapter/reader.h and d3_guest_core.h are stream-only; scene_live/arena_hooks.h is not',
              {'src/renderer_adapter/reader.h', 'src/renderer_adapter/d3_guest_core.h'} <= real and 'src/scene_live/arena_hooks.h' not in real, str(len(real)))
    print('qfeedstream_selftest: %s' % ('FAIL (%d)' % len(FAILS) if FAILS else 'PASS'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
