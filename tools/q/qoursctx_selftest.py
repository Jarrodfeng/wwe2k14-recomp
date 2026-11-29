"""Selftest for `q ours text --ctx / --defs / --bare` (S111 OURSCTX). 0 game runs. Planted source on a throwaway git repo; through the real q.py (also `multi`
and `--where`). Exit 1 = a check failed."""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
Q = os.path.join(HERE, 'q.py')
fails = []


def check(what, ok, detail=''):
    print('%s %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else '  ' + str(detail)[:500]))
    if not ok:
        fails.append(what)


def q(*args, verb=('ours', 'text')):
    r = subprocess.run([sys.executable, '-I', Q] + list(verb) + list(args), capture_output=True, text=True, encoding='utf-8', errors='replace')
    return r.returncode, r.stdout, r.stderr


def write(root, rel, text):
    p = os.path.join(root, *rel.split('/'))
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'w', encoding='utf-8', newline='') as f:
        f.write(text)


def git(root, *a):
    r = subprocess.run(['git', '-C', root, '-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'commit.gpgsign=false'] + list(a), capture_output=True, text=True)
    if r.returncode:
        raise RuntimeError('git %s: %s' % (a, r.stderr))


A = '''#include <cstdint>
namespace ns {
constexpr int kPlanted = 5;
int Planted(int a);
struct Box {
  int v = 0;
  void Use(int x) {
    int y = x;
    y += 1;
    v = Planted(y);
    int z = kPlanted;
    z += 2;
    v += z + Planted(z);
  }
  void Other() {
    // Planted in a comment
    v = 0;
  }
};
int Planted(int a) {
  return a * 2;
}
}  // namespace ns
'''
PY = 'def planted(x):\n    return x\n\n\nclass K:\n    def go(self):\n        return planted(3)\n'


def main():
    with tempfile.TemporaryDirectory(prefix='qoursctx_', ignore_cleanup_errors=True) as tmp:
        write(tmp, 'src/a.cpp', A)
        write(tmp, 'tools/p.py', PY)
        write(tmp, 'src/big.cpp', 'void Big() {\n' + ''.join('  int v%d = 0;\n' % i for i in range(200)) + '  int hitword = 1;\n  int tail = 2;\n}\n')
        write(tmp, 'src/small.cpp', 'int Small(int a) {\n  int b = a;\n  int c = b;\n  int d = c;\n  int e = d;\n  int f = e;\n  int g = f;\n  int smallword = g;\n  int h = 0;\n  int i2 = h;\n  int j = i2;\n  int k = j;\n  int l = k;\n  return l;\n}\n')
        for i in range(20):      # a many-hit word (over the auto limit)
            write(tmp, 'src/many/m%d.cpp' % i, 'void F%d() {\n  int q = many;\n}\n' % i)
        git(tmp, 'init', '-q')
        git(tmp, 'add', '-A')
        git(tmp, 'commit', '-q', '-m', 'x')
        R = ['--root', tmp]
        rc, out, err = q('Planted', '--ctx', '--in', 'src/a.cpp', *R)
        check('--ctx: exits 0 and groups by function', rc == 0 and 'src/a.cpp  ns::Box::Use' in out, (rc, out, err))
        check('--ctx: two hits in Use are ONE group (header once)', out.count('src/a.cpp  ns::Box::Use') == 1 and 'a.cpp:10' in out and 'a.cpp:13' in out, out)
        check('--ctx: the signature line is shown and the lines between the hits are merged (11, 12)', '  void Use(int x) {' in out and ' 9  ' in out and ' 12  ' in out, out)
        check('--ctx: the other function (Planted body) is its own group', 'src/a.cpp  ns::Planted' in out and 'a.cpp:21' not in out or 'ns::Planted' in out, out)
        check('--ctx: the hit lines keep the plain form file:line [kind]  text', 'src/a.cpp:10 [' in out and 'v = Planted(y);' in out, out)
        rc, ow, err = q('smallword', '--fn', *R)
        check('--fn: hits in <= 3 functions print the WHOLE function (first and last line, far from the hit)', rc == 0 and '  int smallword = g;' in ow and '  return l;' in ow and 'int Small(int a) {' in ow, ow)
        rc, ow, err = q('smallword', *R)
        check('twin: the default is the one-line form (no function around the hit)', rc == 0 and 'return l;' not in ow and 'src/small.cpp:8' in ow and '1 lines in 1 files' in ow, ow)
        rc, ow, err = q('smallword', '--ctx', '2', *R)
        check('twin: --ctx 2 forces windows (the last line is not shown)', rc == 0 and 'return l;' not in ow and 'int smallword' in ow, ow)
        rc, ow, err = q('hitword', '--fn', *R)
        check('whole function capped at 150 lines: the cap message names the q show call for the rest',
              rc == 0 and 'past the 150-line cap: q show src/big.cpp:151-204' in ow and 'hitword' in ow and 'int v148 = 0;' in ow and 'int v149 = 0;' not in ow, ow[-600:])
        rc, out1, err = q('Planted', '--ctx', '1', '--in', 'src/a.cpp', *R)
        check('--ctx 1: fewer context lines than the default 4', rc == 0 and len(out1.splitlines()) < len(out.splitlines()), (len(out1.splitlines()), len(out.splitlines())))
        rc, outb, err = q('Planted', '--bare', '--in', 'src/a.cpp', *R)
        check('--bare is accepted and is the one-line form (no signature, no group header)', rc == 0 and 'src/a.cpp:10' in outb and 'ns::Box::Use' not in outb, outb)
        rc, outd, err = q('Planted', '--in', 'src/a.cpp', *R)
        check('twin: the default is the one-line form, same as --bare', rc == 0 and outd == outb, outd)
        rc, outm, err = q('many', *R)
        check('twin: 20 hits, no flag: the plain form, no groups', rc == 0 and '20 lines in 20 files' in outm and '  void F0' not in outm, outm)
        rc, outm2, err = q('many', '--ctx', '--limit', '3', *R)
        check('--ctx on many hits is cut with the total and the exact call for the rest', rc == 0 and 'showing 3 of 20' in outm2 and '--all' in outm2 and '--ctx 4' in outm2, outm2)
        rc, outd, err = q('Planted', '--defs', '--in', 'src/a.cpp', *R)
        check('--defs: only the declaration (line 4) and the definition (line 20), not the uses or the comment',
              rc == 0 and 'a.cpp:4 [function decl]' in outd and 'a.cpp:20 [function]' in outd and 'a.cpp:10' not in outd and 'a.cpp:16' not in outd and '2 of ' in outd, outd)
        rc, outd, err = q('kPlanted', '--defs', *R)
        check('--defs: a constant', rc == 0 and 'a.cpp:3 [variable]' in outd and 'a.cpp:11' not in outd, outd)
        rc, outd, err = q('Box', '--defs', *R)
        check('--defs: a struct', rc == 0 and 'a.cpp:5 [struct]' in outd, outd)
        rc, outd, err = q('planted', '--defs', '--in', 'tools', *R)
        check('--defs: a python def (not the call)', rc == 0 and 'p.py:1 [def]' in outd and 'p.py:7' not in outd, outd)
        rc, outd, err = q('planted', '--ctx', '--in', 'tools/p.py', *R)
        check('--ctx on python: the enclosing def by the ast', rc == 0 and 'tools/p.py  K.go' in outd or 'tools/p.py  go' in outd, outd)
        rc, outd, err = q('-E', 'Plan\\w+', '--defs', *R)
        check('--defs refuses -E', rc == 2, (rc, outd, err))
        rc, outd, err = q('Planted', '--ctx', '--json', '--in', 'src/a.cpp', *R)
        check('--json carries the groups', rc == 0 and '"groups"' in outd, outd)
        rc, outw, err = q('Planted', '--ctx', '--in', 'src/a.cpp', '--where', 'Planted\\(', *R)
        check('--where works on the context form', rc == 0 and 'a.cpp:10' in outw, (rc, outw, err))
        rc, outq, err = q('multi', 'ours text Planted --ctx 1 --in src/a.cpp --root ' + tmp.replace('\\', '/'), verb=())
        check('inside q multi', rc == 0 and 'ns::Box::Use' in outq, (rc, outq, err))
        rc, outw, err = q('--ctx', 'Planted', '--in', 'src/a.cpp', *R)
        check('--ctx before the word: the word is still the search word', rc == 0 and 'ns::Box::Use' in outw, (rc, outw, err))
    print('FAILED: ' + ', '.join(fails) if fails else 'all ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
