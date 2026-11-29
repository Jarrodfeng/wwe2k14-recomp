r"""S111 TOOLBATCH1: byte-compile every .py file the diff BASE -> tree touches (committed, staged, unstaged, untracked; a deleted file is not read). No import, no run:
`compile()` only. A SyntaxError FAILS with its file:line (the case: a docstring edit put `docs\formats\unlock_table.md` into the non-raw docstring of
tools\save\unlock_all.py, a `\u` escape that is a SyntaxError on import; route_lint, save_read and q save were broken for an hour). A non-raw string holding a
backslash + letter that is no valid escape (the SyntaxWarning / DeprecationWarning "invalid escape sequence" class) is a WARN line, never a FAIL.

  py -I tools\lint\pycompile_lint.py --root . --base BASE     (check.py's `pycompile` row; exit 1 = a SyntaxError)
  py -I tools\lint\pycompile_lint.py --files A.py B.py        (named files)
  py -I tools\lint\pycompile_lint.py --selftest               (planted twins + the real unlock_all.py before / after 86d3ccd86)
0 game runs."""
import argparse
import os
import subprocess
import sys
import warnings


def git_lines(root, *args):
    r = subprocess.run(['git', '-C', root] + list(args), capture_output=True)
    if r.returncode:
        raise RuntimeError('git %s failed: %s' % (' '.join(args[:3]), r.stderr.decode('utf-8', 'replace').strip()[:200]))
    return r.stdout.decode('utf-8', 'replace').splitlines()


def diff_pys(root, base):
    names = set(git_lines(root, 'diff', '--name-only', '--no-renames', '--diff-filter=AM', base)) | set(git_lines(root, 'ls-files', '--others', '--exclude-standard'))
    return sorted(n.replace('\\', '/') for n in names if n.lower().endswith('.py'))


def check_source(data, label):
    """(fails, warns) of one file's bytes: lines 'LABEL:LINE: text'."""
    fails, warns = [], []
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter('always')
        try:
            compile(data, label, 'exec', dont_inherit=True)
        except SyntaxError as e:
            fails.append('FAIL %s:%s: SyntaxError: %s' % (label, e.lineno or '?', e.msg))
        except ValueError as e:   # a null byte in the source
            fails.append('FAIL %s:?: %s' % (label, e))
    for w in caught:
        if 'invalid escape' in str(w.message):
            warns.append('WARN %s:%s: %s (use a raw string, or double the backslash)' % (label, w.lineno, w.message))
    return fails, warns


def check_files(items):
    """items: [(label, bytes)] -> (fails, warns)."""
    fails, warns = [], []
    for label, data in items:
        f, w = check_source(data, label)
        fails += f
        warns += w
    return fails, warns


def selftest():
    bad = []

    def expect(ok, what):
        if not ok:
            bad.append(what)
    f, w = check_source(b'x = 1\n', 'ok.py')
    expect(not f and not w, 'a clean file must give nothing: %s %s' % (f, w))
    f, w = check_source(b'"""see docs\\formats\\unlock_table.md"""\nx = 1\n', 'twin_u.py')
    expect(len(f) == 1 and 'twin_u.py:1:' in f[0], 'a \\u in a non-raw docstring must FAIL with file:line: %s' % f)
    f, w = check_source(b'x = 1\ny = "a\\dz"\n', 'twin_w.py')
    expect(not f and len(w) == 1 and 'twin_w.py:2:' in w[0], 'an invalid escape must WARN, not FAIL: %s %s' % (f, w))
    f, w = check_source(b'y = r"a\\dz"\n', 'raw.py')
    expect(not f and not w, 'a raw string must give nothing: %s %s' % (f, w))
    f, w = check_source(b'def f(:\n', 'syn.py')
    expect(len(f) == 1 and 'syn.py:1:' in f[0], 'a plain SyntaxError must FAIL: %s' % f)
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.normpath(os.path.join(here, '..', '..'))
    rel = 'tools/save/unlock_all.py'   # the real case, when the fixing commit is in this history (a shallow / foreign clone: skipped, said)
    try:
        before = subprocess.run(['git', '-C', repo, 'show', '86d3ccd86~1:' + rel], capture_output=True)
        after = subprocess.run(['git', '-C', repo, 'show', '86d3ccd86:' + rel], capture_output=True)
        if before.returncode == 0 and after.returncode == 0:
            f, w = check_source(before.stdout, rel)
            expect(len(f) == 1, 'unlock_all.py at 86d3ccd86~1 must FAIL: %s' % f)
            f, w = check_source(after.stdout, rel)
            expect(not f, 'unlock_all.py at 86d3ccd86 must pass: %s' % f)
        else:
            print('pycompile selftest: commit 86d3ccd86 not in this history: the real-file case skipped')
    except OSError as e:
        print('pycompile selftest: git unavailable (%s): the real-file case skipped' % e)
    for b in bad:
        print('FAIL selftest: ' + b)
    print('pycompile selftest: %s' % ('FAIL' if bad else 'ok'))
    return 1 if bad else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default='.')
    ap.add_argument('--base', default=None)
    ap.add_argument('--files', nargs='*')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    root = os.path.abspath(a.root)
    try:
        if a.files:
            names = a.files
        elif a.base:
            names = diff_pys(root, a.base)
        else:
            print('pycompile_lint: could not run: give --base or --files')
            return 2
    except (RuntimeError, OSError) as e:
        print('pycompile_lint: could not run: %s' % e)
        return 2
    items = []
    for n in names:
        try:
            with open(os.path.join(root, n), 'rb') as f:
                items.append((n, f.read()))
        except OSError:
            pass   # deleted / unreadable: not a compile fault
    fails, warns = check_files(items)
    for x in fails + warns:
        print(x)
    print('pycompile_lint: %d .py file(s) compiled, %d SyntaxError, %d invalid-escape WARN' % (len(items), len(fails), len(warns)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
