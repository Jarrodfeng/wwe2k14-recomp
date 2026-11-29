r"""Selftest of tools\harness\land_lane.py on a temp repo: py -I tools\harness\land_lane_selftest.py   (exit 0 = every case held; 0 game runs).
Cases: a clean merge with an untracked copy of the note in the checkout and a passing selftest (exit 0, copy moved aside, row appended, log written);
a conflict (exit 2, head and tree unchanged, the file named); a failing selftest (exit 1, the merge stays, FAIL row)."""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import land_lane  # noqa: E402

ok = True


def expect(name, cond, detail=''):
    global ok
    print('%s  %s%s' % ('ok  ' if cond else 'FAIL', name, '' if cond else '   <- ' + str(detail)))
    ok = ok and bool(cond)


def git(d, *a):
    r = subprocess.run(['git', '-C', d, '-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'commit.gpgsign=false'] + list(a), capture_output=True, text=True)
    assert r.returncode == 0, (a, r.stderr)
    return r.stdout.strip()


def put(d, rel, text):
    p = os.path.join(d, *rel.split('/'))
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)


def land(d, branch, *extra):
    r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'land_lane.py'), branch, '--repo', d, '--msg', 'Merge ' + branch] + list(extra),
                       capture_output=True, text=True, encoding='utf-8', errors='replace')
    return r.returncode, r.stdout + r.stderr


def selftest():
    with tempfile.TemporaryDirectory() as d:
        git(d, 'init', '-q', '-b', 'sess')
        git(d, 'config', 'user.name', 't')            # this temp repo only: land_lane's own merge commit needs an identity
        git(d, 'config', 'user.email', 't@t')
        git(d, 'config', 'commit.gpgsign', 'false')
        put(d, 'tools/shared.txt', 'base\n')
        put(d, 'tools/a.py', 'x = 1\n')
        git(d, 'add', '.')
        git(d, 'commit', '-q', '-m', 'base')
        for br in ('lane_ok', 'lane_conf', 'lane_fail'):
            git(d, 'branch', br)
        git(d, 'checkout', '-q', 'lane_ok')
        put(d, 'tools/b.py', 'x = 2\n')
        put(d, 'tools/b_selftest.py', 'import sys\nsys.exit(0)\n')
        put(d, 'docs/note.md', '# a note, no claims block\n')
        git(d, 'add', '.')
        git(d, 'commit', '-q', '-m', 'ok lane')
        git(d, 'checkout', '-q', 'lane_conf')
        put(d, 'tools/shared.txt', 'lane side\n')
        git(d, 'commit', '-q', '-am', 'conf lane')
        git(d, 'checkout', '-q', 'lane_fail')
        put(d, 'tools/c.py', 'x = 3\n')
        put(d, 'tools/c_selftest.py', 'import sys\nprint("planted failure")\nsys.exit(1)\n')
        git(d, 'add', '.')
        git(d, 'commit', '-q', '-m', 'fail lane')
        git(d, 'checkout', '-q', 'sess')
        put(d, 'tools/shared.txt', 'session side\n')
        git(d, 'commit', '-q', '-am', 'session edit')

        put(d, 'docs/note.md', '# the main\'s untracked copy\n')       # case 1: untracked copy of the note the branch adds
        code, out = land(d, 'lane_ok', '--note', 'docs/note.md', '--status', 'OK row')
        expect('clean merge, passing selftest: exit 0', code == 0, out)
        expect('the untracked copy was moved aside, the branch\'s note is in place',
               os.path.isfile(os.path.join(d, 'docs', 'note.md.untracked_bak')) and 'a note, no claims' in open(os.path.join(d, 'docs', 'note.md'), encoding='utf-8').read(), out)
        expect('the merge is a --no-ff merge commit', len(git(d, 'rev-list', '--parents', '-n', '1', 'HEAD').split()) == 3)
        expect('the selftest of the changed tools\\b.py ran by its sibling path', 'b_selftest.py' in out and 'PASS' in out, out)
        log = os.path.join(d, 'out', 'harness', 'land', 'lane_ok.log')
        expect('the log is written', os.path.isfile(log) and 'b_selftest.py: exit 0' in open(log, encoding='utf-8').read())
        rows = open(os.path.join(d, 'out', 'harness', 'land', 'landed.tsv'), encoding='utf-8').read().splitlines()
        expect('one row appended: branch, head, PASS, the --status text', len(rows) == 1 and rows[0].split('\t')[1] == 'lane_ok' and rows[0].split('\t')[3].startswith('PASS') and rows[0].endswith('OK row'), rows)

        head = git(d, 'rev-parse', 'HEAD')
        code, out = land(d, 'lane_conf')
        expect('conflict: exit 2 and the file is named', code == 2 and 'tools/shared.txt' in out, out)
        expect('conflict: head and tree unchanged', git(d, 'rev-parse', 'HEAD') == head and not git(d, 'status', '--porcelain', '--untracked-files=no'), git(d, 'status', '--porcelain'))
        expect('conflict: no row appended', len(open(os.path.join(d, 'out', 'harness', 'land', 'landed.tsv'), encoding='utf-8').read().splitlines()) == 1)

        code, out = land(d, 'lane_fail')
        expect('failing selftest: exit 1, the merge stays', code == 1 and 'c_selftest.py' in out and 'FAIL' in out and os.path.isfile(os.path.join(d, 'tools', 'c.py')), out)
        rows = open(os.path.join(d, 'out', 'harness', 'land', 'landed.tsv'), encoding='utf-8').read().splitlines()
        expect('failing selftest: the row says FAIL', len(rows) == 2 and rows[1].split('\t')[3].startswith('FAIL'), rows)
        expect('failing selftest: its output is in the log', 'planted failure' in open(os.path.join(d, 'out', 'harness', 'land', 'lane_fail.log'), encoding='utf-8').read())
    expect('pick_tests: a changed X.py with no sibling selftest picks nothing', land_lane.pick_tests(HERE, ['tools/harness/no_such_file.py']) == [])
    print('selftest ' + ('PASSED' if ok else 'FAILED'))
    return ok


if __name__ == '__main__':
    sys.exit(0 if selftest() else 1)
