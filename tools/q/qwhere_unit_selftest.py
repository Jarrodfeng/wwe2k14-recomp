"""qwhere_unit_selftest: the QMISS6 cases of --where that need no index (S111). 0 game runs.
 1. the "(+44 more)" tail of a data row is not a totals line (field --values: --where filtered nothing).
 2. q multi splits a question typed with shell-escaped quotes (`--where \\"a b\\"`) into the same words as `--where "a b"`; a Windows path that ends in a
    backslash inside quotes is left alone.
 3. decomp --where: a hit keeps the `if (...) {` / `@block` lines it sits under and the call line of a `ret#N` it names.
 4. decomp --where with few hits names the callees whose own decomp matches.
 5. q find WORD finds a game-image string by substring (needs the local index: skipped with a line when absent).
 Review (S111 QMISS6):
 6. a numbered source listing line (`357\\tfiles = load(sdk)` from ours body, `131      lines = ...` from q show) is not a totals line; a column-0
    cut note `(+3 more tables ...: --all)` (q text ID) is one.
 7. decomp --where reads callees within a time budget (the 8 largest functions decompile in 5-11 s each: 8 of them was ~70 s) and names the unread ones.
 8. --where lifts every row cap named `limit` / `*_limit` (q obj --claims-limit / --pages-limit), and leaves one the caller typed, abbreviated too (`--lim 5`).
 9. q ours text WORD --where R: the filter sees every line of a file (the 4-lines-per-file cut ran first: the 7th hit of a file was never shown).
Old behaviour (seen before the fix): case 1 kept 194 of 333 rows, case 2 gave the word `\\a b\\` (stray backslashes), case 3 printed the hit with no
branch line, case 4 printed `where: shown 1 of 34` and nothing about the callee. Exit 1 = a check failed."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qmulti  # noqa: E402
import qwhere  # noqa: E402

fails = []


def check(what, ok, detail=''):
    print('%s %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else '  ' + str(detail)[:400]))
    if not ok:
        fails.append(what)


def main():
    rows = '\n'.join(['-- 3 accesses in 3 functions', 'sub_AAA  W +268  co: +260=0, (+44 more)', 'sub_BBB  W +268  co: +264=0, (+7 more)', 'sub_8283  W +268  co: +8=0'])
    out = qwhere.filter_text(rows + '\n', 'sub_8283', 0, 'q x')
    check('a row ending (+44 more) is not a totals line: only the matching row + header + where line',
          'sub_AAA' not in out and 'sub_BBB' not in out and 'sub_8283' in out and '-- 3 accesses' in out and 'shown 2 of 4' in out, out)
    out = qwhere.filter_text('322 accesses in 266 functions\n12 more\nrow\n', 'zzz', 0, 'q x')
    check('a real totals line (`322 accesses in 266 functions`, `12 more`) is still kept', '322 accesses' in out and '12 more' in out, out)

    a = qmulti.split_question(r'decomp sub_X --where \"bl sub_8\"')
    b = qmulti.split_question('decomp sub_X --where "bl sub_8"')
    check('multi: shell-escaped quotes give the same words as plain quotes', a == b == ['decomp', 'sub_X', '--where', 'bl sub_8'], (a, b))
    c = qmulti.split_question(r'show "C:\dir\" x')
    check('multi: a quoted Windows path ending in a backslash is left as typed', c == ['show', 'C:\\dir\\', 'x'], c)

    # S111 QMISS7: an unquoted --where regex with spaces and parentheses is one word (the logged '(seq == 75|== 81)', '(bctrl|bl )', '(row k|scroll \+ k)')
    for rx in ('(seq == 75|== 81)', '(bctrl|bl )', r'(row k|scroll \+ k)', '[a b]x'):
        w = qmulti.split_question('ours text X --where ' + rx + ' --in src')
        check('multi: unquoted --where %s is one word' % rx, w == ['ours', 'text', 'X', '--where', rx, '--in', 'src'], w)
    check('multi twin: a balanced plain word keeps the next option apart', qmulti.split_question('ours text X --where sub_8 --in src') == ['ours', 'text', 'X', '--where', 'sub_8', '--in', 'src'], '')
    check('multi twin: an escaped paren opens nothing', qmulti.split_question(r'ours text X --where \( --in src') == ['ours', 'text', 'X', '--where', r'\(', '--in', 'src'], '')
    check('multi twin: a quoted value with spaces is unchanged', qmulti.split_question("ours text X --where 'a b|(c d)' --in src") == ['ours', 'text', 'X', '--where', 'a b|(c d)', '--in', 'src'], '')
    # S114 LODGE: unquoted words with spaces, `|` and `#` after --where are one regex up to the next option; a `#` is no comment
    for q_, rx in (('decomp sub_X --where stw r3 +56 --context 2', 'stw r3 +56'), ('decomp sub_X --where a b|c #3 --context 2', 'a b|c #3'),
                   ('show F:1-9 --where slot #3', 'slot #3'), ("decomp sub_X --where 'x # y'", 'x # y')):
        w = qmulti.split_question(q_)
        check('multi: unquoted --where %r is one word' % rx, rx in w and w[w.index('--where') + 1] == rx and (w[-1] == '2' or w[-1] == rx), w)
    check('multi twin: the next option still ends the regex', qmulti.split_question('decomp sub_X --where a b --context 2')[-2:] == ['--context', '2'], '')

    dec = '\n'.join(['sub_X  0x1  size 8', 'calls:          sub_82808938, sub_82809999', '', '@100  [listing :1]', '  +10  call#10 sub_Q(r3=in_r3)',
                     'if (ret#10 != 0) {   // +14', '  @120  [listing :2]', '    +20  [in_r3+36] = ret#10  (u32)', '}', '@140  [listing :3]', '  +30  return'])
    out = qwhere.filter_text(dec + '\n', r'\+36\]', 0, 'q decomp sub_X', structure=True)
    check('decomp --where: the hit keeps its `if (...) {` line, its @block header and the call#10 line of the ret#10 it names',
          'if (ret#10 != 0) {' in out and '@120' in out and 'call#10' in out and 'return' not in out, out)
    plain = qwhere.filter_text(dec + '\n', r'\+36\]', 0, 'q decomp sub_X')
    check('...and the plain filter (old behaviour) did not', 'if (ret#10' not in plain, plain)

    def fake(av):
        print('sub_82808938  0x1\n  +10  call#10 sub_RULE (the_rule_word)' if av[1] == 'sub_82808938' else 'sub_82809999  0x2\n  +4 return')
        return 0
    extra = qwhere.callee_hits(dec, 'the_rule_word', ['decomp', 'sub_X'], fake)
    check('decomp --where with no hit in the function names the callee whose decomp matches', 'sub_82808938 (1 lines)' in extra and 'sub_82809999' not in extra, extra)
    check('...and says nothing when the function itself has more than two hits', qwhere.callee_hits(dec, r'\+', ['decomp', 'sub_X'], fake) == '')

    c2 = qmulti.split_question(r'show \"C:\my dir\\" x')
    check('multi: shell-escaped quotes around a path that ends in a backslash give the path', c2 == ['show', 'C:\\my dir\\', 'x'], c2)

    lst = '\n'.join(['== tools/q/qsdkx.py:352-366', '357\tfiles = load(sdk)', '131      lines = text.split(x)', '1302  total = 0', '322 accesses in 266 functions',
                     '(+3 more tables of lang 1 hold this id: --all)', 'sub_A  W +268  co: +260=0, (+44 more)'])
    out = qwhere.filter_text(lst + '\n', 'zzz', 0, 'q x')
    check('a numbered listing line (ours body tab / q show spaces) is not a totals line, even when its code starts with files / lines / total',
          'files = load' not in out and 'lines = text' not in out and 'total = 0' not in out, out)
    check('...a real total and a column-0 `(+N more ...)` cut note are kept, a row tail `(+44 more)` is not',
          '322 accesses' in out and '(+3 more tables' in out and 'sub_A' not in out, out)

    tick = [0.0]

    def clock():
        tick[0] += 2.0
        return tick[0]

    def fake4(av):
        print('%s  0x1\n  +10  the_rule_word' % av[1])
        return 0
    dec4 = 'sub_X  0x1  size 8\ncalls:          sub_82800001, sub_82800002, sub_82800003, sub_82800004\n'
    try:
        extra = qwhere.callee_hits(dec4, 'the_rule_word', ['decomp', 'sub_X'], fake4, budget=5.0, clock=clock)
    except TypeError as e:
        extra = 'no budget: %s' % e
    check('decomp --where: the callee read stops at its time budget and names the callees it did not read',
          'sub_82800001 (1 lines)' in extra and 'sub_82800002 (1 lines)' in extra and 'sub_82800003 (' not in extra and 'not read' in extra
          and 'sub_82800003' in extra and 'sub_82800004' in extra, extra)

    import argparse
    real = argparse.ArgumentParser.parse_known_args

    def parse_under(user, argv):
        p = argparse.ArgumentParser(prog='q fakeobj')
        p.add_argument('--limit', type=int, default=60)
        p.add_argument('--claims-limit', type=int, default=25)
        orig = qwhere._lift_limits(user)
        try:
            return p.parse_args(argv)
        finally:
            if orig is not None:
                argparse.ArgumentParser.parse_known_args = orig
    ns = parse_under(['obj', 'X'], [])
    check('--where lifts every row cap: limit and claims_limit', ns.limit >= 1 << 30 and ns.claims_limit >= 1 << 30, vars(ns))
    ns = parse_under(['obj', 'X', '--lim', '5'], ['--lim', '5'])
    check('...but not a limit the caller typed abbreviated (--lim 5)', ns.limit == 5 and ns.claims_limit >= 1 << 30, vars(ns))
    ns = parse_under(['obj', 'X', '--claims-limit=3'], ['--claims-limit=3'])
    check('...nor a *_limit the caller typed (--claims-limit=3); the other is still lifted', ns.claims_limit == 3 and ns.limit >= 1 << 30, vars(ns))
    check('...and argparse is restored after each call', argparse.ArgumentParser.parse_known_args is real)

    import q as qmain_mod
    b = qwhere._Buf()
    import contextlib as _cl
    with _cl.redirect_stdout(b):
        qmain_mod.main(['ours', 'text', 'QM6PERFILE', '--in', 'tools/q/qwhere_unit_selftest.py', '--where', 'QM6' + 'TAIL'])
    check('q ours text WORD --where R: the 7th hit of one file is filtered, not cut first by the 4-per-file default', 'row 6 QM6' + 'TAIL' in b.getvalue(), b.getvalue()[:400])

    try:
        import q as qmod
        qmod.connect(qmod.DB).execute('SELECT 1 FROM strings LIMIT 1')
    except Exception as e:      # noqa: BLE001
        print('skip q find substring case: no index (%s)' % str(e)[:60])
    else:
        import io
        import contextlib
        import qfind
        buf = io.StringIO()
        row = qmod.connect(qmod.DB).execute("SELECT text FROM strings WHERE length(text) BETWEEN 8 AND 30 AND text LIKE '/%/%' LIMIT 1").fetchone()
        if row is None:
            print('skip q find substring case: no /X/Y string in the index')
        else:
            word = row['text'].split('/')[1]
            with contextlib.redirect_stdout(buf):
                qfind.main([word, '--in', 'tools/q/qwhere.py'], qmod)
            check('q find %s finds the image string %s by substring' % (word, row['text']), 'image string' in buf.getvalue() and row['text'] in buf.getvalue(), buf.getvalue()[:300])
    print('qwhere unit selftest: %d problems' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())

# the ours text per-file case (9) searches these rows: the 6th is the 7th hit of the word in this file
# QM6PERFILE row 1
# QM6PERFILE row 2
# QM6PERFILE row 3
# QM6PERFILE row 4
# QM6PERFILE row 5
# QM6PERFILE row 6 QM6TAIL
