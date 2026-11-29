r"""Selftest of tools/q/qreadopen.py (S111 R100OPEN), by path, on a temp store (never the real read.s2.db):
parse of the stored open list, unit / address extraction, kind tags, dedup (a planted twin folded; seen NOT folded by the exact-text rule it replaces),
status round-trip (answered / unreachable / reopen through main), numbers global under --page, the done / total footer.
    py -I tools\q\qreadopen_selftest.py
"""
import contextlib
import io
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadopen  # noqa: E402
import qreadsys  # noqa: E402

FAILS = []


def check(name, ok, detail=''):
    print('%s %s%s' % ('PASS' if ok else 'FAIL', name, (' -- ' + detail) if detail and not ok else ''))
    if not ok:
        FAILS.append(name)


def page(path, system, items, body='The page text.'):
    ex = body + '\n\n' + qreadsys.OPEN_HEAD + '\n' + '\n'.join('- ' + x for x in items)
    c = qread.open_rw(path)
    c.execute('insert into system_read(system,explain,model,when_) values (?,?,?,?)', (system, ex, 'selftest', '2026-11-28 00:00:00'))
    c.commit()
    c.close()


def run(path, *args):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = qreadopen.main(list(args), path)
    return rc, buf.getvalue()


def main():
    d = tempfile.mkdtemp(prefix='qreadopen_')
    path = os.path.join(d, 'read.s2.db')
    twin_a = 'What the global at 0x8392DD84 is, possibly the post module itself (unit 14347).'
    twin_b = 'What the global at 8392DD84 is (unit 14347), possibly the post module singleton.'
    page(path, 'render100_a', [twin_a, 'The size of the render target of unit 26276 at run time.', 'A feed bar row for this family.'])
    page(path, 'render100_b', [twin_b, 'The member layout of CLightSceneManager (+72 state).'])
    page(path, 'menus_c', ['Who calls unit 5000 (82C230A8)?'])
    qread.open_rw(path).close()
    c = qread.open_ro(path)
    try:
        # parse
        ex = c.execute("select explain from system_read where system='render100_a'").fetchone()[0]
        check('parse: three bullets after the head', len(qreadopen.parse_open(ex)) == 3)
        check('parse: a page with no head has none', qreadopen.parse_open('just text') == [])
        check('units: list after the word unit(s)', qreadopen.units_of('units 14168, 14169 and 5') == [5, 14168, 14169])
        check('addrs: 0x, vt, sub_ and bare forms alike', qreadopen.addrs_of('0x8392DD88 vt8206D968 sub_82C230A8 827EEAE0 12345678') ==
              ['8206D968', '827EEAE0', '82C230A8', '8392DD88'])
        check('kinds', [qreadopen.kind_of(t) for t in ('Is it in our build?', 'a recorded run shows', 'the member layout of X', 'Who calls sub_X', 'blah')] ==
              ['ours', 'runtime', 'layout', 'owner', 'other'])
        # dedup: the planted twin
        rows = qreadopen.collect(c)
        check('collect: 6 items fold to 5 rows (the twin)', len(rows) == 5, str(len(rows)))
        tw = [r for r in rows if '8392DD84' in r['addrs']]
        check('the twin row names both pages', len(tw) == 1 and tw[0]['pages'] == ['render100_a', 'render100_b'])
        items = []
        for nm in ('render100_a', 'render100_b'):
            for pos, t in enumerate(qreadopen.parse_open(c.execute('select explain from system_read where system=?', (nm,)).fetchone()[0])):
                items.append({'page': nm, 'pos': pos, 'text': t, 'units': qreadopen.units_of(t), 'addrs': qreadopen.addrs_of(t)})
        check('PLANT: an exact-text dedup finds no duplicate in the twin pair (it keeps every item: the case fails on that rule)',
              len({it['text'] for it in items}) == len(items))
        check('PLANT: the real rule folds it', len(qreadopen.dedup(items)) == len(items) - 1)
        check('a different item is not folded', any('CLightSceneManager' in r['text'] for r in rows))
        nums = [r['n'] for r in rows]
        check('numbers 1..N in page order', nums == list(range(1, len(rows) + 1)) and [r['page'] for r in rows] == sorted(r['page'] for r in rows))
    finally:
        c.close()
    # status round-trip through main
    rc, out = run(path)
    check('default: all rows open, footer done 0 / total 5', rc == 0 and 'done 0 / total 5' in out, out)
    key = [r for r in qreadopen.collect(qread.open_ro(path)) if 'CLightSceneManager' in r['text']][0]
    rc, out = run(path, 'done', str(key['n']), '--note', 'docs/research/x.md', '--claim', 'C1 the layout is 272 bytes')
    check('mark answered', rc == 0 and 'answered' in out, out)
    rc, out = run(path)
    check('answered row is hidden, footer done 1 / total 5', 'CLightSceneManager' not in out and 'done 1 / total 5' in out, out)
    rc, out = run(path, '--all')
    check('--all shows it with the note + claim', 'docs/research/x.md / C1 the layout is 272 bytes' in out, out)
    rc, out = run(path, 'unreachable', key['key'], '--why', 'never runs in a recorded session')
    rc, out = run(path, '--all')
    check('unreachable by key with its why, counted done', 'never runs in a recorded session' in out and 'done 1 / total 5' in out and 'unreachable 1' in out, out)
    rc, out = run(path, 'reopen', str(key['n']))
    rc, out = run(path)
    check('reopen brings it back', 'CLightSceneManager' in out and 'done 0 / total 5' in out, out)
    # numbers stay global under --page; the footer counts the scope
    rc, out = run(path, '--page', 'menus')
    check('--page scopes rows and footer, number stays global', '#1 ' in out and 'render100' not in out and 'done 0 / total 1' in out, out)
    rc, out = run(path, '--page', 'render100_b')
    check('--page matches a folded row by any of its pages; numbers are the global ones', '#1 ' not in out and 'total 2' in out and out.count('\n#') + out.startswith('#') == 2, out)
    try:
        run(path, 'done', '1', '--note', 'n')
        check('done without a claim is refused', False)
    except qread.ReadError:
        check('done without a claim is refused', True)
    try:
        run(path, 'done', '99', '--note', 'n', '--claim', 'c')
        check('an unknown number is refused', False)
    except qread.ReadError:
        check('an unknown number is refused', True)
    print('qreadopen selftest: %s' % ('all passed' if not FAILS else '%d FAILED: %s' % (len(FAILS), ', '.join(FAILS))))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
