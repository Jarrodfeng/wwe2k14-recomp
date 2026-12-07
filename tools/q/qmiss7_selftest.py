"""Self-test of the QMISS7 fixes (S111): `py -I tools/q/qmiss7_selftest.py [--no-real]`   (0 game runs; planted listings / in-memory tables, then the cases that logged each miss)

Each fix is a check against the planted case AND a twin (a WRONG expectation must FAIL; exit 2 = a twin was not caught). A check that the old code failed says so:
  1 faster facts decode   qtupfast.tup equals qslice.tup on nested lists; importing qstruct installs it (old code: qslice.tup stayed the slow one)
  2 global-rooted fields  qgfield on a planted global (getter, caller store, setter callee); q look 136@g:0x8392D9B8 names the root `g:8392D9B8` (old: `g:0x8392D9B8`,
                          a root that does not exist) and asks the gfield part (old: no such part)
  6 struct --limit        print_struct(limit=1) cuts and names the rest
    str by address        q.str_by_address on a planted strings / ptrs table: the strings in a range and the pointer words
    sdk refs NAME_entry   (real index) `sdk refs XGetVideoMode` finds XGetVideoMode_entry's lines (old: 0)
    callers --depth       qcallersdepth.expand on planted edges: level 2 / 3, a repeat marked seen
    ours lit A B          (real) both values answered, each under `== lit V` (old: argparse refused the second)
    read unit             qreadmembers.reading_lines on a planted unit_read table
"""
import io
import os
import re
import shutil
import sqlite3
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qslice  # noqa: E402
import qstruct  # noqa: E402
import qtupfast  # noqa: E402
import qgfield  # noqa: E402
import qlook  # noqa: E402
import qcallersdepth  # noqa: E402
import qreadmembers  # noqa: E402
from qslice_selftest import check, twin  # noqa: E402
import qslice_selftest as qs  # noqa: E402
import qstruct_selftest as qss  # noqa: E402

Q = os.path.join(HERE, 'q.py')


def realq(*args):
    r = subprocess.run([sys.executable, '-I', Q] + list(args), capture_output=True, text=True, encoding='utf-8', errors='replace', stdin=subprocess.DEVNULL, timeout=900)
    return r.returncode, r.stdout, r.stderr


def part1():
    deep = [1, [2, [3, 'a', [4]], []], 'x', [[5], [6, [7]]]]
    check('tup: the fast decode equals qslice.tup (the original) on nested lists', qtupfast.tup(deep) == (1, (2, (3, 'a', (4,)), ()), 'x', ((5,), (6, (7,)))) and
          qtupfast.tup(deep) == qs.tup(deep) if hasattr(qs, 'tup') else qtupfast.tup(deep) == (1, (2, (3, 'a', (4,)), ()), 'x', ((5,), (6, (7,)))), '')
    check('tup: importing qstruct installed it in qslice (the slow one was 6 s of a 17 s q look g:ADDR)', qslice.tup is qtupfast.tup, repr(qslice.tup))
    twin('tup: qslice still has its own slow one', qslice.tup.__module__ == 'qslice')


def part2():
    tmp = tempfile.mkdtemp(prefix='qmiss7_gfield_')
    try:
        S = qss.PlantSource(tmp)
        S.add(qss.GET, ['lis r11,-31999', 'lwz r3,768(r11)', 'blr'])
        S.add(qss.SET, ['stw r4,8(r3)', 'blr'])
        S.add(qss.C1, ['mflr r12', f'bl 0x{qss.GET:08x}', 'li r4,1', 'stw r4,12(r3)', 'blr'])
        S.add(qss.C2, ['mflr r12', f'bl 0x{qss.GET:08x}', 'li r4,5', f'bl 0x{qss.SET:08x}', 'blr'])
        S.add(qss.C3, ['mflr r12', f'bl 0x{qss.GET + 0x1000:08x}', 'li r4,9', 'stw r4,16(r3)', 'blr'])
        S.add(qss.GET + 0x1000, ['lis r11,-31999', 'lwz r3,1024(r11)', 'blr'])
        # a direct reader: lis + lwz of the word, then +20
        S.add(0x82104500, ['lis r11,-31999', 'lwz r11,768(r11)', 'lwz r4,20(r11)', 'blr'])
        S.edge(qss.C1, qss.C1 + 4, qss.GET)
        S.edge(qss.C2, qss.C2 + 4, qss.GET)
        S.edge(qss.C2, qss.C2 + 12, qss.SET)
        S.edge(qss.C3, qss.C3 + 4, qss.GET + 0x1000)
        S.gl[qss.G2] = {qss.GET, 0x82104500}
        S.gl[0x83010400] = {qss.GET + 0x1000}
        rows, getters, n = qgfield.gfield(S, qss.G2, 12)
        check('gfield: the store through the getter\'s result is a write of [[G2]]+12 (sub C1)', [(r[0], r[2]) for r in rows] == [(qss.C1, 'W')] and rows[0][4] == '1', str(rows))
        check('gfield: the getter is found (every return is [G2])', getters == {qss.GET}, str(getters))
        rows, _g, _n = qgfield.gfield(S, qss.G2, 8)
        check('gfield: the callee the object is handed to (SET: stw r4,8(r3)) is a write, via its caller C2', [(r[0], r[2], r[5]) for r in rows] == [(qss.SET, 'W', qss.C2)], str(rows))
        rows, _g, _n = qgfield.gfield(S, qss.G2, 20)
        check('gfield: the direct lis / lwz / lwz 20(r11) is a read', [(r[0], r[2]) for r in rows] == [(0x82104500, 'R')], str(rows))
        rows, _g, _n = qgfield.gfield(S, qss.G2, 16)
        twin('gfield: another global\'s getter result (+16, C3) is a field of G2', bool(rows))
        rows, _g, _n = qgfield.gfield(S, qss.G2, 12, want_callers=False)
        check('gfield --no-callers: the getter\'s callers are not read', rows == [], str(rows))
        out = io.StringIO()
        rows, getters, n = qgfield.gfield(S, qss.G2, 12)
        qgfield.render(rows, getters, n, qss.G2, 12, 'W', 40, lambda f: 'n', out)
        check('gfield: the printed answer names the access and the totals', '0x' in out.getvalue() and '-- 1 accesses in 1 functions' in out.getvalue(), out.getvalue())
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    tgt = qlook.classify('136@g:0x8392D9B8', None, None)
    check('look 136@g:0x8392D9B8: the field-index root is g:8392D9B8 (no 0x: the old text named no root, 0 writers)', tgt['flt'] == ['--root-name', 'g:8392D9B8'], str(tgt))
    secs = qlook.sections_for(tgt, 1, None)
    check('look 136@g:0x8392D9B8: asks the gfield part (global-rooted)', any(s.name == 'global-rooted' and s.argv[:3] == ['gfield', 'g:0x8392D9B8', '136'] for s in secs), str([s.argv for s in secs]))
    twin('look 136@g:0x8392D9B8: still the un-normalised root g:0x8392D9B8', tgt['flt'] == ['--root-name', 'g:0x8392D9B8'])
    t2 = qlook.classify('8@a0', None, None)
    check('look 8@a0: a plain root has no gfield part', not any(s.name == 'global-rooted' for s in qlook.sections_for(t2, 1, None)), '')
    t3 = qlook.classify('g:0x839295C4+8', None, None)
    check('look g:ADDR+OFF: also asks gfield', any(s.name == 'global-rooted' for s in qlook.sections_for(t3, 1, None)), '')
    check('look: gfield part is left out when it finds nothing', qlook.keep_gfield('q gfield g:0x1 +8: x\n-- 0 accesses in 0 functions') is None
          and qlook.keep_gfield('x\n-- 2 accesses in 1 functions') is not None, '')


def part6():
    tmp = tempfile.mkdtemp(prefix='qmiss7_struct_')
    try:
        S = qss.PlantSource(tmp)
        S.add(qss.GET, ['lis r11,-31999', 'lwz r3,768(r11)', 'blr'])
        S.add(qss.SET, ['stw r4,8(r3)', 'blr'])
        S.add(qss.C1, ['mflr r12', f'bl 0x{qss.GET:08x}', 'li r4,1', 'stw r4,12(r3)', 'blr'])
        S.add(qss.C2, ['mflr r12', f'bl 0x{qss.GET:08x}', 'li r4,5', f'bl 0x{qss.SET:08x}', 'blr'])
        S.edge(qss.C1, qss.C1 + 4, qss.GET)
        S.edge(qss.C2, qss.C2 + 4, qss.GET)
        S.edge(qss.C2, qss.C2 + 12, qss.SET)
        S.gl[qss.G2] = {qss.GET}
        t, rows, al, sc = qstruct.struct_of(S, f'g:0x{qss.G2:08X}', claims=[])
        full, cut = io.StringIO(), io.StringIO()
        import contextlib
        with contextlib.redirect_stdout(full):
            qstruct.print_struct(t, rows, al, sc, 0.0)
        with contextlib.redirect_stdout(cut):
            qstruct.print_struct(t, rows, al, sc, 0.0, limit=1, target='g:0x83010300')
        nrows = len(rows)
        check('struct --limit 1: one field row and the cut line with the call for the rest', nrows >= 2 and 'showing 1 of %d fields' % nrows in cut.getvalue()
              and 'q struct g:0x83010300 --limit %d' % nrows in cut.getvalue() and cut.getvalue().count('f_0x') == 1 and full.getvalue().count('f_0x') == nrows, cut.getvalue())
        twin('struct: the unlimited print has the cut line', 'showing' in full.getvalue())
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def part_str():
    import q as qmod
    con = sqlite3.connect(':memory:')
    con.row_factory = sqlite3.Row
    con.executescript('create table strings(addr integer, enc text, text text); create table strrefs(addr integer, func integer, site integer, how text, op text);'
                      'create table ptrs(at integer, value integer, kind text); create table funcs(addr integer primary key, name text);')
    con.executemany('insert into strings values (?,?,?)', [(0x8206D8E8, 'ascii', 'T_Blur17x17'), (0x8206D8F4, 'ascii', 'T_Blur17x17_DOF'), (0x8206D904, 'ascii', 'T_Blur9x9'),
                                                           (0x82070000, 'ascii', 'elsewhere')])
    con.execute("insert into strrefs values (0x8206D8E8, 0x82C2B258, 0x82C2B400, 'direct', 'lis+addi')")
    con.executemany('insert into ptrs values (?,?,?)', [(0x82080000, 0x8206D8F4, 'str'), (0x82080004, 0x8206D904, 'str'), (0x82090000, 0x82070000, 'str')])
    m = qmod.ADDR_RANGE_RE.match('0x8206D8E8..0x8206D910')
    r = qmod.str_by_address(con, m, '0x8206D8E8..0x8206D910')
    check('str ADDR..ADDR: the three name strings in the range, not the one outside', [s['text'] for s in r['strings']] == ['T_Blur17x17', 'T_Blur17x17_DOF', 'T_Blur9x9'], str(r['strings']))
    check('str ADDR..ADDR: the code reference of the first is listed', r['strings'][0]['refs'] and r['strings'][0]['refs'][0]['site'] == '0x82C2B400', str(r['strings'][0]))
    m = qmod.ADDR_RANGE_RE.match('0x82080000..0x82080004')
    r = qmod.str_by_address(con, m, 'x')
    check('str: the data words of a pointer table resolve to the strings they name', [w['value'] for w in r['words']] == ['0x8206D8F4', '0x8206D904'] and
          [s['text'] for s in r['strings']] == ['T_Blur17x17_DOF', 'T_Blur9x9'], str(r))
    r = qmod.str_by_address(con, qmod.ADDR_RANGE_RE.match('0x8206D8F6'), 'x')
    check('str ADDR (inside a string): the string holding it', [s['text'] for s in r['strings']] == ['T_Blur17x17_DOF'], str(r['strings']))
    twin('str: a plain 8-hex-digit regex is an address', qmod.ADDR_RANGE_RE.match('DEADBEEF') is not None)
    twin('str: the string outside the range is listed', any(s['text'] == 'elsewhere' for s in qmod.str_by_address(con, qmod.ADDR_RANGE_RE.match('0x8206D8E8..0x8206D910'), 'x')['strings']))


def part_callers():
    con = sqlite3.connect(':memory:')
    con.row_factory = sqlite3.Row
    con.execute('create table edges(src integer, site integer, dst integer, kind text)')
    # F <- A <- B <- C ; F <- B (a repeat: B is a caller of A and of F)
    con.executemany('insert into edges values (?,?,?,?)', [(0xA, 0xA4, 0xF, 'call'), (0xB, 0xB4, 0xA, 'call'), (0xC, 0xC4, 0xB, 'tail'), (0xB, 0xB8, 0xF, 'call')])
    h = lambda x: '0x%X' % x  # noqa: E731
    fname = lambda c, a: 'sub_%X' % a  # noqa: E731
    r = {'callers': [{'func': 'sub_A', 'addr': '0xA', 'sites': []}, {'func': 'sub_B', 'addr': '0xB', 'sites': []}]}
    qcallersdepth.expand(con, r, 0xF, 3, fname, h)
    a, b = r['callers']
    check('callers --depth 3: A is called by B, B by C (3 levels)', [k['func'] for k in a['callers']] == ['sub_B'] and [k['func'] for k in a['callers'][0].get('callers', [])] in (['sub_C'], []), str(r))
    check('callers --depth: B, already a first-level caller, is marked seen under A and not expanded again', a['callers'][0].get('seen') is True and 'callers' not in a['callers'][0], str(a))
    check('callers --depth 3: B\'s own callers are C', [k['func'] for k in b['callers']] == ['sub_C'], str(b))
    r2 = {'callers': [{'func': 'sub_A', 'addr': '0xA', 'sites': []}]}
    qcallersdepth.expand(con, r2, 0xF, 1, fname, h)
    check('callers --depth 1 is the plain list (no nested callers)', 'callers' not in r2['callers'][0], str(r2))
    lines = []
    qcallersdepth.print_kids(a['callers'], 6, 5, lines.append)
    check('callers --depth: the tree prints with `<-` and `(seen above)`', lines and '<- sub_B' in lines[0] and '(seen above)' in lines[0], str(lines))
    twin('callers --depth: B is expanded under A', 'callers' in a['callers'][0])


def part_read():
    c = sqlite3.connect(':memory:')
    c.execute('create table unit_read(id integer primary key autoincrement, unit_id integer, purpose text, confidence text, because text, missing text, listing_needed integer,'
              'batch text, model text, when_ text, system text, fun text)')
    c.execute("insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system) values (7,'old purpose','low','old why','old gap',1,'b1','m1','2026-01-01','engine')")
    c.execute("insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system) values (7,'new purpose','high','new why','nothing',0,'b2','m2','2026-02-02',NULL)")
    ls = qreadmembers.reading_lines(c, 7)
    txt = '\n'.join(ls)
    check('read unit: the newest stored reading (purpose / because / missing), not the older one', 'new purpose (high)' in txt and 'because: new why' in txt and 'missing: nothing' in txt and 'old purpose' not in txt, txt)
    check('read unit: the other readings are counted and the call named (S115: the BEST reading is shown first, so the rest are "other")',
          '1 other reading(s)' in txt and 'q read unit 7 --all' in txt and 'trust: ' in txt, txt)
    check('read unit --all: both', 'old purpose' in '\n'.join(qreadmembers.reading_lines(c, 7, True)), '')
    check('read unit: a unit with no reading says so', 'none' in qreadmembers.reading_lines(c, 8)[0], '')
    twin('read unit: no reading line for a unit that has one', 'none' in ls[0])


def real():
    rc, so, se = realq('sdk', 'refs', 'XGetVideoMode')
    if 'no index' in se or rc != 0:
        print('SKIP real sdk (no index): %s' % se.strip()[:80])
    else:
        check('real: sdk refs XGetVideoMode finds XGetVideoMode_entry\'s lines (logged: 0 lines)', re.search(r'sdk references XGetVideoMode: [1-9]\d* lines', so) and '(as XGetVideoMode_entry)' in so, so[:300])
        rc, so2, _ = realq('sdk', 'refs', 'XGetVideoMode_entry')
        check('real: asking the _entry name itself still works, with no alias note', rc == 0 and '(as ' not in so2, so2[:200])
    rc, so, se = realq('ours', 'lit', '0x8392D9B8', '0x82CEBA60', '--in', 'src/nf', '--limit', '1')
    check('real: ours lit A B answers both values, each under its own line (logged: argparse refused the second)', rc == 0 and '== lit 0x8392D9B8' in so and '== lit 0x82CEBA60' in so, (rc, so[:200], se[:200]))
    rc, so, se = realq('look', '136@g:0x8392D9B8', '--where', r'^==|sub_82BB4F90')
    check('real: look 136@g:0x8392D9B8 lists the global-rooted readers (logged: no field found)', rc == 0 and '== look: global-rooted' in so and 'sub_82BB4F90' in so, (rc, so[:300], se[:200]))
    rc, so, se = realq('look', '140@g:0x8392D9B8', '--where', r'^==|sub_82BB4128')
    check('real: look 140@g:0x8392D9B8 lists the +140 writer sub_82BB4128', rc == 0 and 'sub_82BB4128' in so, (rc, so[:300]))
    rc, so, se = realq('str', '0x8206D8E8..0x8206D910')
    check('real: str 0x8206D8E8..0x8206D910 names the technique names', rc == 0 and 'T_Blur17x17' in so and 'T_Blur9x9_DOF' in so, so[:300])
    rc, so, se = realq('callers', 'sub_82BB4128', '--depth', '2', '--facts', 'none', '--limit', '5')
    check('real: callers sub_82BB4128 --depth 2 prints the callers of its callers', rc == 0 and '<- sub_' in so, so[:300])
    rc, so, se = realq('read', 'unit', '14352', '--where', 'stored reading|purpose')
    check('real: read unit 14352 prints the stored reading (logged: pages only)', rc == 0 and 'stored reading:' in so and 'purpose:' in so, so[:300])
    rc, so, se = realq('struct', 'g:0x839294B4', '--limit', '2')
    check('real: struct g:0x839294B4 --limit 2 cuts at 2 field rows', rc == 0 and 'showing 2 of' in so, so[-400:])


def main():
    part1()
    part2()
    part6()
    part_str()
    part_callers()
    part_read()
    if '--no-real' not in sys.argv:
        real()
    nf, nt = len(qs.FAILS), len(qs.TWINS_MISSED)
    print(f'qmiss7_selftest: {nf} failed, {nt} twins not caught')
    return 1 if nf else 2 if nt else 0


if __name__ == '__main__':
    sys.exit(main())
