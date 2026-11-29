r"""Selftest of q ours map / batch (S111 OURSYMS): py -I tools\q\qoursmap_selftest.py   (exit 0 = every case held; 0 game runs)

A fixture tree in a temp folder: a header with a commented function that cites a game address, a user file in another area, a header that
declares (and cites) a function its .cpp defines. The cases, each of which must hold:
  5  the map JSON holds the file's summary, the function's comment, its game address, the user file of the other area
  6  batch: the def site, the comment, the game address, the user count; a name that is not in the map says so; `@FILE` reads names
  6b batch: an address cited at the declaration in the header is shown for the definition in the .cpp (the file pair's pairs rows)
  7  `q multi "ours batch Foo" ...` runs the batch like any verb
  8  the cache: a record planted under the current code stamp IS served (the cache is used); PLANTED TWIN: the same record under another
     code stamp (qoursmap.py / qsym.py edited) is NOT served; a deleted file leaves the map; a failed replace leaves no temp file behind
"""
import contextlib
import io
import json
import os
import pickle
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qoursmap

HEADER = '''// A fixture header for the renderer map. Its second sentence is not the summary.
#pragma once
namespace rdr {
// Adds one to the value. Mirrors sub_82C30A10 in the game.
inline int Foo(int x) {
  int y = x + 1;
  return y;
}
}  // namespace rdr
'''
USER = '''#include "../renderer/a.h"
int UseIt() {
  return rdr::Foo(2) + rdr::Foo(3);
}
'''
DECL_H = '''// A fixture header that only declares.
#pragma once
namespace rdr {
// Doubles the value: the game's sub_82C30B20 does the same.
int Baz(int x);
}  // namespace rdr
'''
DECL_CPP = '''#include "c.h"
namespace rdr {
int Baz(int x) {
  return 2 * x;
}
}  // namespace rdr
'''


def put(root, rel, text):
    p = os.path.join(root, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)


def call(argv, root):
    """-> (exit, stdout) of qoursmap.main"""
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
        rc = qoursmap.main(argv + ['--root', root], root)
    return rc, buf.getvalue()


def plant(root, rel, summary, code=None):
    """rewrite the syms cache: `rel`'s record gets `summary`; `code` replaces the cache's code stamp (None = keep it)"""
    p = qoursmap.cache_path(root, 'syms')
    with open(p, 'rb') as f:
        d = pickle.load(f)
    st, rec = d['files'][rel]
    rec = dict(rec, summary=summary)
    d['files'][rel] = (st, rec)
    if code is not None:
        d['code'] = code
    with open(p, 'wb') as f:
        pickle.dump(d, f)


def summary_of(root, rel):
    rc, out = call(['map', '--json', '--no-game'], root)
    ents = json.loads(out)['files']
    hit = [e for e in ents if e['file'] == rel]
    return hit[0]['summary'] if hit else None


def run():
    fails = []

    def expect(ok, what):
        if not ok:
            fails.append(what)
    root = tempfile.mkdtemp(prefix='oursmap_fx_')
    try:
        put(root, 'src/renderer/a.h', HEADER)
        put(root, 'src/renderer_scene/b.cpp', USER)
        put(root, 'src/renderer/c.h', DECL_H)
        put(root, 'src/renderer/c.cpp', DECL_CPP)
        # 5: the map JSON
        rc, out = call(['map', '--json'], root)
        try:
            ents = json.loads(out)['files']
            a = [e for e in ents if e['file'] == 'src/renderer/a.h'][0]
            s = [x for x in a['syms'] if x['name'] == 'rdr::Foo'][0]
            expect(a['summary'].startswith('A fixture header for the renderer map.') and not a['summary'].endswith('summary.'), '5: summary %r' % a['summary'])
            expect(s['doc'] == 'Adds one to the value.', '5: doc %r' % s['doc'])
            expect('sub_82C30A10' in s['game'], '5: game address %r' % (s['game'],))
            expect(s['users'] == ['src/renderer_scene/b.cpp'] and a['used_by'] == ['src/renderer_scene/b.cpp'], '5: users %r / %r' % (s['users'], a['used_by']))
        except (ValueError, KeyError, IndexError) as e:
            fails.append('5: the map JSON did not parse / lacks the fixture file: %r in %s' % (e, out[:300]))
        # 6: batch
        put(root, 'names.txt', 'Foo   # a comment\nNoSuchThing\n')
        rc, out = call(['batch', '@' + os.path.join(root, 'names.txt')], root)
        expect(rc == 0 and 'src/renderer/a.h:5-8' in out and 'Adds one to the value.' in out and 'sub_82C30A10' in out and '2 refs in 1 other files' in out,
               '6: batch text of Foo:\n' + out)
        expect('NoSuchThing' in out and 'not defined in the renderer map' in out, '6: an unknown name is not reported')
        # 6b: the header's citation reaches the .cpp definition
        rc, out = call(['batch', 'Baz'], root)
        expect(rc == 0 and 'src/renderer/c.cpp:3-5' in out and 'sub_82C30B20' in out,
               '6b: the address cited at the declaration in c.h is not shown for the definition in c.cpp:\n' + out)
        # 7: q multi takes it
        import qmulti
        import q as qmod
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            rc = qmulti.main(['ours batch Foo --root ' + root.replace('\\', '/'), 'ours batch Foo --no-game --root ' + root.replace('\\', '/')], qmod.main)
        expect(rc == 0 and buf.getvalue().count('src/renderer/a.h:5-8') == 2 and 'multi: 2 questions' in buf.getvalue(), '7: q multi did not run ours batch twice: ' + buf.getvalue()[:400])
        # 8: the cache
        rel = 'src/renderer/a.h'
        plant(root, rel, 'PLANTED-SAME-CODE')
        got = summary_of(root, rel)
        expect(got == 'PLANTED-SAME-CODE', '8: a record planted under the current code stamp was not served (the cache is not used, so the twin below proves nothing): %r' % got)
        plant(root, rel, 'PLANTED-OTHER-CODE', code='another qoursmap.py / qsym.py')
        got = summary_of(root, rel)
        expect(got is not None and got.startswith('A fixture header'), '8: PLANTED TWIN: a cache written by other code was served (the cache key ignores the parser): %r' % got)
        os.remove(os.path.join(root, 'src/renderer_scene/b.cpp'))
        rc, out = call(['map', '--json', '--no-game'], root)
        ents = json.loads(out)['files']
        a = [e for e in ents if e['file'] == rel]
        expect(not [e for e in ents if e['file'] == 'src/renderer_scene/b.cpp'] and a and a[0]['used_by'] == [],
               '8: a deleted file is still in the map or still a user: %r' % [(e['file'], e['used_by']) for e in ents])
        real = qoursmap.os.replace

        def refuse(_a, _b):
            raise PermissionError('planted: the cache file is held open by another process')
        qoursmap.os.replace = refuse
        try:
            qoursmap.save_cache(root, 'syms', {})
        finally:
            qoursmap.os.replace = real
        idx = os.path.dirname(qoursmap.cache_path(root, 'syms'))
        left = [n for n in os.listdir(idx) if '.tmp' in n]
        expect(not left, '8: a failed replace left its temp file behind: %r' % left)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    return fails


def main():
    fails = run()
    for f in fails:
        print('FAIL ' + f)
    print('qoursmap_selftest: %s' % ('%d case(s) failed' % len(fails) if fails else 'every case held (map JSON, batch, header citation, multi, cache)'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
