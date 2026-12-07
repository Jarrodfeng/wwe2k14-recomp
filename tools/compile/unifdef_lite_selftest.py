#!/usr/bin/env python3
r"""Selftest of tools\compile\unifdef_lite.py (S115 STREAMDEL): planted forms, each with its expected text, and (when clang is installed) a preprocessor
cross-check: `clang -E -P` of the ORIGINAL with the known macros defined equals `clang -E -P` of the FOLDED text with none of them, for every case and for
the unknown symbols (X, Y, FOO, RDR_DEV) both defined and undefined (blank lines ignored).

  py -I tools\compile\unifdef_lite_selftest.py
"""
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unifdef_lite as U  # noqa: E402

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
KO, KF, UN = {'WWE2K14_KEEP_STREAM': 0}, {'WWE2K14_STREAM': 0}, {'WWE2K14_KEEP_STREAM_LINK_TEST'}
SUBST = {'WWE2K14_STREAM()': '(0)'}
KNOWN_D = ['-DWWE2K14_KEEP_STREAM=0', '-DWWE2K14_STREAM()=(WWE2K14_KEEP_STREAM)']
UNKNOWN = ('X', 'Y', 'FOO', 'RDR_DEV')

CASES = [
    ('#if: the stream side goes, the #else stays', '#if WWE2K14_STREAM()\nA\n#else\nB\n#endif\n', 'B\n'),
    ('#if !: the body stays, no directive', 'a\n#if !WWE2K14_STREAM()\nA\n#endif\nb\n', 'a\nA\nb\n'),
    ('#if alone: all of it goes', 'a\n#if WWE2K14_STREAM()  // c\nA\n#endif  // WWE2K14_STREAM()\nb\n', 'a\nb\n'),
    ('#if ! with #else: the #else goes', '#if !WWE2K14_STREAM()\nA\n#else\nB\n#endif\n', 'A\n'),
    ('#elif known false between unknowns', '#if X\nA\n#elif WWE2K14_STREAM()\nB\n#else\nC\n#endif\n', '#if X\nA\n#else\nC\n#endif\n'),
    ('#elif known true after an unknown becomes #else', '#if X\nA\n#elif !WWE2K14_STREAM()\nB\n#else\nC\n#endif\n', '#if X\nA\n#else\nB\n#endif\n'),
    ('first branch false: the #elif becomes the #if', '#if WWE2K14_STREAM()\nA\n#elif Y  // why\nB\n#endif\n', '#if Y  // why\nB\n#endif\n'),
    ('&& mix keeps the unknown part and the comment', '#if !WWE2K14_STREAM() && !defined(X)  // c\nA\n#endif\n', '#if !defined(X)  // c\nA\n#endif\n'),
    ('&& with a false part goes', '#if WWE2K14_STREAM() && defined(X)\nA\n#endif\nB\n', 'B\n'),
    ('|| keeps the unknown part', '#if WWE2K14_STREAM() || defined(RDR_DEV)   // rig\nA\n#endif\n', '#if defined(RDR_DEV)   // rig\nA\n#endif\n'),
    ('|| with a true part is the body', '#if !WWE2K14_STREAM() || defined(X)\nA\n#endif\n', 'A\n'),
    ('parentheses', '#if (WWE2K14_STREAM())\nA\n#else\nB\n#endif\n#if !(WWE2K14_STREAM() || X)\nC\n#endif\n', 'B\n#if !X\nC\n#endif\n'),
    ('parenthesised mix keeps its parentheses', '#if (X || Y) && !WWE2K14_STREAM()\nA\n#endif\n#if (X || WWE2K14_STREAM()) && Y\nB\n#endif\n',
     '#if (X || Y)\nA\n#endif\n#if X && Y\nB\n#endif\n'),
    ('nested: inner unknown chain kept, inner stream chain folded', '#if !WWE2K14_STREAM()\n#ifdef FOO\nA\n#else\nB\n#endif\n#if WWE2K14_STREAM()\nC\n#endif\nD\n#endif\n',
     '#ifdef FOO\nA\n#else\nB\n#endif\nD\n'),
    ('nested chains inside a dropped branch go', '#if WWE2K14_STREAM()\n#if X\nA\n#elif Y\nB\n#endif\n#else\nE\n#endif\n', 'E\n'),
    ('#ifndef of a -D name', '#ifndef WWE2K14_KEEP_STREAM\n#define WWE2K14_KEEP_STREAM 1\n#endif\nA\n', 'A\n'),
    ('#ifdef / defined() of a -U name', '#ifdef WWE2K14_KEEP_STREAM_LINK_TEST\nA\n#endif\n#if defined WWE2K14_KEEP_STREAM_LINK_TEST\nB\n#else\nC\n#endif\n', 'C\n'),
    ('raw #if WWE2K14_KEEP_STREAM', '#if WWE2K14_KEEP_STREAM\nA\n#else\nB\n#endif\n#if !WWE2K14_KEEP_STREAM\nC\n#endif\n', 'B\nC\n'),
    ('an untouched chain stays byte for byte', '#  if FOO   // x\n  A\n#  elif defined( Y )\nB\n#  endif // FOO\n', '#  if FOO   // x\n  A\n#  elif defined( Y )\nB\n#  endif // FOO\n'),
    ('line continuation', '#if !WWE2K14_STREAM() && \\\n    defined(X)\nA\n#endif\n', '#if defined(X)\nA\n#endif\n'),
    ('raw string holding a directive is text', 'const char* s = R"(\n#if WWE2K14_STREAM()\nX WWE2K14_STREAM()\n#endif\n)";\nint z;\n',
     'const char* s = R"(\n#if WWE2K14_STREAM()\nX WWE2K14_STREAM()\n#endif\n)";\nint z;\n'),
    ('block comment holding a directive is text', '/*\n#if WWE2K14_STREAM()\n*/\nint z;\n', '/*\n#if WWE2K14_STREAM()\n*/\nint z;\n'),
    ('code use replaced, comment and string left', 'bool b = !WWE2K14_STREAM() || x;  // WWE2K14_STREAM() here\nconst char* t = "WWE2K14_STREAM()";\n',
     'bool b = !(0) || x;  // WWE2K14_STREAM() here\nconst char* t = "WWE2K14_STREAM()";\n'),
    ('a #define body is code', '#define M(n) \\\n  if (WWE2K14_STREAM() || n) {}\n', '#define M(n) \\\n  if ((0) || n) {}\n'),
    ('__has_include conditions are read (untouched)', '#if __has_include("a/b.h") && __has_include(<rex/c.h>)\nA\n#endif\n', '#if __has_include("a/b.h") && __has_include(<rex/c.h>)\nA\n#endif\n'),
    ('__has_include next to a known symbol', '#if !WWE2K14_STREAM() && __has_include(<rex/c.h>)\nA\n#endif\n', '#if __has_include(<rex/c.h>)\nA\n#endif\n'),
    ('the macro header include is dropped', '#include "../keep_stream.h"  // c\n#include "keep_stream_x.h"\nint a;\n', '#include "keep_stream_x.h"\nint a;\n'),
    ('digit separator does not open a char literal', "int n = 1'000;\n#if WWE2K14_STREAM()\nA\n#endif\n", "int n = 1'000;\n"),
    ('CRLF kept', '#if !WWE2K14_STREAM()\r\nA\r\n#else\r\nB\r\n#endif\r\nC\r\n', 'A\r\nC\r\n'),
    ('else of an unknown chain around a folded one', '#if X\n#if WWE2K14_STREAM()\nA\n#endif\n#else\nB\n#endif\n', '#if X\n#else\nB\n#endif\n'),
]

REFUSE = [
    ('a known symbol compared with an unknown', '#if WWE2K14_STREAM() == X\nA\n#endif\n'),
    ('a known function-like macro with arguments', '#if WWE2K14_STREAM(1)\nA\n#endif\n'),
    ('#else without #if', '#else\n#endif\n'),
]


def pp(text, defs):
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, 'u.cpp')
        open(p, 'w', newline='').write(text + '\n')
        r = subprocess.run([CLANG, '-E', '-P', '-x', 'c++', '-std=c++20'] + defs + [p], capture_output=True, text=True)
        if r.returncode:
            return 'ERROR ' + r.stderr[:300]
        return '\n'.join(ln.rstrip() for ln in r.stdout.splitlines() if ln.strip())


def main():
    fails = 0
    have_clang = os.path.isfile(CLANG)
    for name, src, want in CASES:
        try:
            got, _rep = U.fold_text(src, KO, KF, UN, SUBST, ['keep_stream.h'], 'case')
        except U.Refused as e:
            got = 'REFUSED %s' % e
        ok = got == want
        why = '' if ok else '\n      want %r\n      got  %r' % (want, got)
        if ok and have_clang and 'R"(' not in src and '#include' not in src:   # (no headers to include in the scratch folder)
            for on in (True, False):
                ud = ['-D%s=1' % s for s in UNKNOWN] if on else []
                a, b = pp(src, KNOWN_D + ud), pp(got, ud)
                if a != b:
                    ok, why = False, '\n      clang -E differs (unknowns %s):\n      original %r\n      folded   %r' % ('defined' if on else 'undefined', a, b)
                    break
        print('%s %s%s' % ('ok  ' if ok else 'FAIL', name, why))
        fails += not ok
    for name, src in REFUSE:
        try:
            U.fold_text(src, KO, KF, UN, SUBST, [], 'case')
            print('FAIL refused: %s (it was folded)' % name)
            fails += 1
        except U.Refused as e:
            print('ok   refused: %s (%s)' % (name, str(e)[:80]))
    # the planted fault: a resolver that keeps the stream side must be seen by the cross-check
    if have_clang:
        src = '#if WWE2K14_STREAM()\nA\n#else\nB\n#endif\n'
        bad = 'A\n'
        seen = pp(src, KNOWN_D) != pp(bad, [])
        print('%s planted: the stream side kept is seen by the clang cross-check' % ('ok  ' if seen else 'FAIL'))
        fails += not seen
    else:
        print('note: clang not found: the preprocessor cross-check did not run')
    print('unifdef_lite_selftest: %s (%d cases, %d refusals, %d failed)' % ('PASS' if not fails else 'FAIL', len(CASES), len(REFUSE), fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
