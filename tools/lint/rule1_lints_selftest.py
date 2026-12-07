r"""S111 RULE1LINT selftest: tools\lint\game_copy_lint.py (+ game_copy_index.py, diff_scope.py) and tools\lint\twin_lint.py, on planted cases.

    py -I tools\lint\rule1_lints_selftest.py [--no-real]

1. game_copy_lint on a SYNTHETIC image written here (a pointer table, a string pool, a planted bank: made-up words, no game data): a run of 9 entries (spaced, in a
   markdown table row, in a code span) is flagged, 8 entries and a reversed run pass, a single string passes, a hit on an untouched line is not reported, an allow row
   (with its mandatory reason) lets a path through; a pasted listing of 7 lines (q asm / `0x82..: lwz` / q decomp shapes) is flagged, 6 pass.
2. twin_lint on planted selftest sources: the MC_FILES shape (a twin that only reads the test's own bytes with struct) is flagged, the shape of its fix, a twin through the
   module, a try / except twin, a mutated argument, a runner, a plant-took check and an unknown call pass.
3. diff_scope on a temp git repo: only the added lines are in scope.
4. The real cases (skipped with --no-real or when the player's index / the git objects are missing): MC_FILES.md at c6271c8f52 is flagged and at d63ab6384 passes;
   help_data_selftest.py at c6271c8f52 is flagged and at d63ab6384 passes.
0 game runs."""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import diff_scope as ds   # noqa: E402
import game_copy_index as gi   # noqa: E402
import game_copy_lint as gl   # noqa: E402
import twin_lint as tl   # noqa: E402

FAILS = []


def ok(cond, what):
    print('  %s %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        FAILS.append(what)


KEYS = ['qa', 'wb', 'ec', 'rd', 'tf', 'yg', 'uh', 'ij', 'ok', 'pl', 'mz', 'nx']   # made-up 2-letter entries of the planted pointer table
POOL = ['zeta', 'omega', 'sigma', 'kappa', 'delta', 'gamma', 'theta', 'lambda', 'rho', 'tau']   # the planted string pool
BANK = ['Push', 'Pull', 'Lift', 'Drop', 'Spin', 'Flip', 'Grab', 'Slam', 'Kick', 'Roll', 'Jump']   # the planted text bank (short labels)


def synthetic_image():
    img = bytearray(0x3000)
    for i, k in enumerate(KEYS):   # strings at 0x1000 + 12 * i: junk, NUL, the string, NUL, junk (no two strings follow each other: not a pool)
        o = 0x1000 + 12 * i
        img[o:o + 12] = b'\x01\x01\x01\0' + k.encode() + b'\0\x01\x01\x01\x01\x01'
        img[0x100 + 4 * i:0x104 + 4 * i] = (gi.BASE + o + 4).to_bytes(4, 'big')
    o = 0x2000
    img[o] = 0
    o += 1
    for w in POOL:   # one NUL between the strings: a pool
        img[o:o + len(w) + 1] = w.encode() + b'\0'
        o += len(w) + 1
    return bytes(img)


def hits_of(index, text, allow=(), path='docs/x.md', added=None):
    rows = len(text.splitlines())
    return gl.scan(path, text, set(range(1, rows + 1)) if added is None else added, index, list(allow))


def part1():
    print('1. game_copy_lint, planted tables')
    index = gi.build(synthetic_image(), packs=False, extra=[('planted bank', BANK)])
    tabs = [l for l, _e in gi.image_tables(synthetic_image())]
    ok(any('pointer table' in t for t in tabs) and any('string pool' in t for t in tabs), 'the synthetic image yields a pointer table and a string pool (%s)' % tabs)
    k = lambda n, s=0: ' '.join(KEYS[s:s + n])   # noqa: E731
    ok(any(h[1] == 'table' for h in hits_of(index, 'row: `%s`' % k(12))), '12 entries of the pointer table in a code span are flagged')
    ok(any(h[1] == 'table' for h in hits_of(index, '| 0 | ' + ' | '.join(KEYS[2:11]) + ' |')), '9 entries in a markdown table row are flagged')
    ok(any(h[1] == 'table' for h in hits_of(index, k(9).upper())), 'case does not hide a copy')
    ok(not hits_of(index, k(8)), '8 entries in a row pass (a short quote)')
    ok(not hits_of(index, 'the key %s and the key %s' % (KEYS[0], KEYS[11])), 'a name or two passes')
    ok(not hits_of(index, ' '.join(reversed(KEYS))), 'the same entries in the other order pass')
    ok(not hits_of(index, ' '.join(KEYS[0:4] + ['x'] + KEYS[5:12])), 'a run broken by another word passes')
    ok(any(h[1] == 'table' for h in hits_of(index, ', '.join(POOL[0:9]))), '9 strings that follow each other in the image are flagged')
    ok(not hits_of(index, ', '.join(POOL[0:8])), '8 of them pass')
    ok(any(h[1] == 'table' for h in hits_of(index, '\n'.join('- ' + b for b in BANK[0:9]))), '9 consecutive entries of a text bank are flagged (one per line)')
    ok(not hits_of(index, '\n'.join('- ' + b for b in BANK[0:8])), '8 entries of a text bank pass')
    ok(not hits_of(index, 'the label "%s" is entry 3' % BANK[3]), 'one string of the bank, discussed, passes')
    text = 'old line\n' + k(12) + '\nnew line\n'
    ok(not hits_of(index, text, added={3}), 'a copy on an UNTOUCHED line is not reported (only added lines)')
    ok(hits_of(index, text, added={2}), 'the same copy on an added line is')
    ok(not hits_of(index, k(12), allow=[('docs/*.md', 'table', 'a planted allow row')]), 'an allow row lets a path through')
    ok(hits_of(index, k(12), allow=[('docs/*.md', 'listing', 'only listings')]), 'an allow row for another kind does not')
    with tempfile.TemporaryDirectory() as d:
        af = os.path.join(d, 'allow.txt')
        open(af, 'w').write('docs/*.md | table |\n')
        try:
            gl.load_allow(af)
            ok(False, 'an allow row with no reason is refused')
        except SystemExit:
            ok(True, 'an allow row with no reason is refused')
    print('1b. pasted listings')
    asm = ['%08X  %s r3,%d(r4)%s[:%d]' % (0x82001000 + 4 * i, 'lwz', 4 * i, ' ' * 20, 100 + 2 * i) for i in range(7)]
    ok(any(h[1] == 'listing' for h in hits_of(index, '\n'.join(asm))), '7 lines of q asm are flagged')
    ok(not hits_of(index, '\n'.join(asm[:6])), '6 lines pass')
    ok(any(h[1] == 'listing' for h in hits_of(index, '```\n' + '\n'.join('0x%08X: li r%d,%d' % (0x82001000 + 4 * i, i, i) for i in range(8)) + '\n```')), '8 lines of the `0x82..: li` shape are flagged')
    dec = ['  +%X  call#%X sub_%08X(r3=r%d)' % (0x38 + 8 * i, 0x38 + 8 * i, 0x82C31CB0 + 16 * i, i) for i in range(7)]
    ok(any(h[1] == 'listing' for h in hits_of(index, '\n'.join(dec))), '7 lines of q decomp are flagged')
    ok(not hits_of(index, '\n'.join(dec[:6])), '6 lines of q decomp pass')
    ok(any(h[1] == 'listing' for h in hits_of(index, '\n'.join(asm[:4] + ['(the call)'] + asm[4:7]))), 'one caption line between listing lines does not end the block')
    ok(not hits_of(index, '\n'.join(asm[:4] + ['some words', 'more words'] + asm[:4])), 'two prose lines end it (4 + 4 pass)')
    ok(not hits_of(index, 'the lines `%s` and `%s` show the store' % (asm[0], asm[1])), 'two quoted lines pass')
    ok(not hits_of(index, '\n'.join(asm), allow=[('docs/*', 'listing', 'planted')]), 'a listing allow row lets it through')


TWIN_OLD = '''
import struct
import help_data as H

def ok(c, w):
    print(w)

def part1():
    b = H.make()
    ents = H.pach_entries(b)
    ok(sorted(ents) == [0, 1], 'keys')
    be = struct.unpack_from('>H', ents[H.BOTTOM_KEY], 16)[0]
    ok(be != 40, 'twin: reading the id big-endian gives %d, not 40' % be)
'''
TWIN_FIX = '''
import struct
import help_data as H

def ok(c, w):
    print(w)

def part1():
    b = H.make()
    swapped = b''.join(struct.pack('>9H', *struct.unpack_from('<9H', r, 0)) + r[18:] for r in H.records(b, 24))
    be = [r['id'] for r in H.bottom_rows(swapped)]
    ok(be == [0x2800], 'twin: the same records written big-endian read back through the reader as ids %s' % be)
'''
TWIN_CONST = "import help_data as H\ndef ok(c, w): pass\ndef t():\n    H.run()\n    ok(True, 'planted twin: nothing')\n"
TWIN_TRY = ("import help_data as H\ndef ok(c, w): pass\ndef t():\n    try:\n        H.read(b'x')\n        ok(False, 'twin: refused')\n"
            "    except H.HelpError:\n        ok(True, 'twin: refused')\n")
TWIN_DIRECT = "import help_data as H\ndef ok(c, w): pass\ndef t(x):\n    ok(H.f(x) == 3, 'planted twin gives 3')\n"
TWIN_MUT = "import qstores\ndef check(c, w): pass\ndef t():\n    rows = []\n    qstores.collect(rows, 1)\n    check(rows == [1], 'stores twin: one row')\n"
TWIN_UNKNOWN = "import re\nimport help_data as H\ndef ok(c, w): pass\ndef t(out):\n    m = re.search('x', out)\n    ok(bool(m), 'planted twin: the line')\n"
TWIN_PARAM = "import help_data as H\ndef ok(c, w): pass\ndef t(got):\n    ok(got == 3, 'planted twin: got 3')\n"
TWIN_SELF = "import struct\ndef ok(c, w): pass\ndef t():\n    be = struct.unpack('>H', b'ab')[0]\n    ok(be != 40, 'twin: be')\n"
TWIN_PLANT_TOOK = "import help_data as H\ndef ok(c, w): pass\ndef t():\n    s = 'a'\n    ok(s != 'b', 'planted twin did not change the file (the test lost its anchor)')\n"
TWIN_PLAIN = "import struct\nimport help_data as H\ndef ok(c, w): pass\ndef t():\n    be = struct.unpack('>H', b'ab')[0]\n    ok(be != 40, 'reads it big-endian')\n"
TWIN_RUNNER = ("import subprocess\nimport help_data as H\ndef chk(name, args):\n    return subprocess.run(args).returncode\n"
               "def t():\n    chk('plant bg_wrong_source', ['x'])\n")
TWIN_PROC = ("import subprocess\nimport help_data as H\ndef ok(c, w): pass\ndef t():\n    rc = subprocess.run(['tool', '--plant']).returncode\n"
             "    ok(rc == 1, 'plant: exit 1')\n")
TWIN_IF = ("import help_data as H\ndef ok(c, w): pass\ndef t(x):\n    if H.accepts(x):\n        ok(False, 'planted twin was accepted')\n    else:\n"
           "        ok(True, 'planted twin refused')\n")
# S115 LINTBLIND: a method call whose receiver is a comprehension (no root name): qincl_selftest.py twin 1 before TIPGREEN115 (14f443915) reworded it
TWIN_COMP = ("import qincl\ndef check(c, w, *a): pass\ndef t(gr):\n    used = qincl.whatif(gr, [])\n"
             "    row = {r['header']: r for r in used['headers']}.get('src/used.h')\n"
             "    check(row is not None and row['before'] == 2, 'twin 1: used.h reach 2 -> 0', row)\n")
TWIN_COMP_SELF = ("import help_data as H\ndef ok(c, w): pass\ndef t():\n    H.run()\n    rows = [{'header': 'a', 'n': 2}]\n"
                  "    row = {r['header']: r for r in rows}.get('a')\n    ok(row['n'] == 2, 'planted twin: the row')\n")


def judge(src, allow=(), added=None):
    stats = {}
    return tl.judge('tools/x/x_selftest.py', src, added, list(allow), stats), stats


def part2():
    print('2. twin_lint, planted sources')
    ok(len(judge(TWIN_OLD)[0]) == 1 and judge(TWIN_OLD)[0][0][0] == 13, 'the MC_FILES twin (struct on the test\'s own bytes, then ok(be != 40)) is flagged at its line')
    ok(not judge(TWIN_FIX)[0], 'its fix (the planted bytes go through H.bottom_rows) passes')
    ok(len(judge(TWIN_CONST)[0]) == 1, 'ok(True, "planted twin") with no module call on its path is flagged')
    ok(not judge(TWIN_TRY)[0], 'a twin inside try / except whose body calls the module passes')
    ok(not judge(TWIN_DIRECT)[0], 'a condition that calls the module passes')
    ok(not judge(TWIN_MUT)[0], 'rows the module filled (collect(rows, ...)) pass')
    ok(not judge(TWIN_UNKNOWN)[0], 'a re.search on something else is UNKNOWN: not flagged')
    ok(not judge(TWIN_PARAM)[0], 'a parameter is UNKNOWN: not flagged')
    s, st = judge(TWIN_SELF)
    ok(not s and st.get('self_contained') == 1, 'a file that imports no repo module tests itself: skipped and counted')
    ok(not judge(TWIN_PLANT_TOOK)[0], 'a check that the plant took (did not change / anchor) is not a twin of the module')
    ok(not judge(TWIN_PLAIN)[0], 'a check whose message says nothing of twin / plant is not judged')
    ok(not judge(TWIN_RUNNER)[0], 'a local chk that runs the tool is a runner, not an assertion')
    ok(not judge(TWIN_PROC)[0], 'a twin on the exit code of the tool run as a process passes')
    ok(not judge(TWIN_IF)[0], 'a twin in a branch the module chose passes')
    ok(not judge(TWIN_COMP)[0], 'a method of a comprehension over the module\'s answer ({..}.get) reaches the module: passes')
    ok(len(judge(TWIN_COMP_SELF)[0]) == 1, 'the same comprehension over the test\'s own rows is flagged')
    ok(not judge(TWIN_OLD, added={1, 2})[0], 'a flagged twin on lines the change did not add is not reported')
    ok(len(judge(TWIN_OLD, added={13})[0]) == 1, 'and is reported when the change adds its line')
    ok(not judge(TWIN_OLD, allow=[('tools/x/*', 'twin: reading', 'planted allow row')])[0], 'an allow row (path + text of the message) lets it through')
    with tempfile.TemporaryDirectory() as d:
        af = os.path.join(d, 'a.txt')
        open(af, 'w').write('tools/* | * |\n')
        try:
            tl.load_allow(af)
            ok(False, 'an allow row with no reason is refused')
        except SystemExit:
            ok(True, 'an allow row with no reason is refused')


def git(d, *a):
    return subprocess.run(['git', '-C', d] + list(a), capture_output=True, text=True, check=True).stdout


def part3():
    print('3. diff_scope on a temp repo')
    with tempfile.TemporaryDirectory() as d:
        git(d, 'init', '-q')
        git(d, 'config', 'user.email', 'a@b')
        git(d, 'config', 'user.name', 'a')
        open(os.path.join(d, 'n.md'), 'w').write('one\ntwo\nthree\n')
        git(d, 'add', 'n.md')
        git(d, 'commit', '-q', '-m', 'a')
        open(os.path.join(d, 'n.md'), 'w').write('one\ntwo\nthree\nfour\nfive\n')
        open(os.path.join(d, 'u.md'), 'w').write('x\ny\n')
        sc = ds.Scope(d, 'HEAD')
        ok(sc.added() == {'n.md': [4, 5], 'u.md': [1, 2]}, 'added lines: the two appended lines of a tracked file, every line of an untracked one (%s)' % sc.added())
        ok(sc.text('n.md').startswith('one'), 'text() reads the working tree')
        os.makedirs(os.path.join(d, 'docs'))
        open(os.path.join(d, 'docs', 'a.md'), 'w').write('a note with no game data\n')
        old, gi.sources = gi.sources, (lambda: (None, []))
        try:
            ok(gl.main(['--root', d, '--base', 'HEAD']) == 2, 'game_copy_lint with the player\'s index missing is BLOCKED (exit 2), never a pass')
            asm = '\n'.join('%08X  lwz r3,%d(r4)' % (0x82001000 + 4 * i, 4 * i) for i in range(7))
            open(os.path.join(d, 'docs', 'b.md'), 'w').write(asm + '\n')
            ok(gl.main(['--root', d, '--base', 'HEAD']) == 1, 'a pasted listing is a FAIL even with the index missing (the listing check needs no game data)')
        finally:
            gi.sources = old


def part4(real):
    print('4. the real cases')
    if not real:
        print('  SKIP (--no-real)')
        return
    try:
        a = subprocess.run(['git', '-C', REPO, 'cat-file', '-t', 'c6271c8f52'], capture_output=True, text=True).stdout.strip()
        b = subprocess.run(['git', '-C', REPO, 'cat-file', '-t', 'd63ab6384'], capture_output=True, text=True).stdout.strip()
        index = gi.load()
    except Exception as e:   # noqa: BLE001
        print('  SKIP (the player\'s index or the commits are missing: %s)' % e)
        return
    if a != 'commit' or b != 'commit':
        print('  SKIP (commits c6271c8f52 / d63ab6384 not in this repository)')
        return
    allow = gl.load_allow()
    note = 'docs/research/s111/MC_FILES.md'
    for rev, want in (('c6271c8f52', True), ('d63ab6384', False)):
        sc = ds.Scope(REPO, blobs=[(rev, note)])
        hits, _n = gl.run(sc, index, allow, [note])
        ok(bool(hits) == want, 'game_copy_lint: MC_FILES.md at %s %s (%d hit(s))' % (rev, 'is flagged' if want else 'passes', len(hits)))
    st = 'tools/menus/help_data_selftest.py'
    for rev, want in (('c6271c8f52', True), ('d63ab6384', False)):
        text = ds.Scope(REPO).text(st, rev)
        res = tl.judge(st, text, None, tl.load_allow(), {})
        ok(bool(res) == want, 'twin_lint: help_data_selftest.py at %s %s' % (rev, 'is flagged (line %s)' % (res[0][0] if res else '?') if want else 'passes'))


def main():
    part1()
    part2()
    part3()
    part4('--no-real' not in sys.argv)
    print('rule1_lints_selftest: %s' % ('%d FAIL' % len(FAILS) if FAILS else 'all ok'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
