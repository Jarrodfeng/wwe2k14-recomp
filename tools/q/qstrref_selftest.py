"""Self-test of `q strref` (S111 STRXREF): `py -I tools/q/qstrref_selftest.py [--no-real]`   (0 game runs)

A. A planted in-memory index (our own invented addresses and strings, no game data): a string loaded directly, a string only reachable through a data
   word (the word loaded by a `lis`+`lwz`, taken by a `lis`+`addi`, sitting in a run of string pointers whose first word another function takes
   and with a table base inside the run below it; bases above a word and a guessed `lis`+`lfs?` are not listed), an
   address inside a string, an address that is neither, a regex; each with a twin (the same check against a WRONG expectation must FAIL).
B. The two real cases of the MC_PAGES miss on the local index: the data word 0x8362946C -> sub_82B3AF40 at 0x82B3B0A8, and Cont4P -> sub_82B220A0 at
   0x82B22180. A machine without the q index SKIPs part B.
Exit 0 = all pass, 1 = a check failed, 2 = a planted twin was NOT caught.
"""
import os
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qstrref  # noqa: E402
from qslice_selftest import check, twin  # noqa: E402
import qslice_selftest as qs  # noqa: E402


def planted_index():
    con = sqlite3.connect(':memory:')
    con.row_factory = sqlite3.Row
    con.executescript('''
        CREATE TABLE funcs(addr INTEGER PRIMARY KEY, name TEXT, size INTEGER, insns INTEGER, file TEXT, line INTEGER, has_body INTEGER);
        CREATE TABLE strings(addr INTEGER PRIMARY KEY, enc TEXT, text TEXT);
        CREATE TABLE strrefs(func INTEGER, site INTEGER, addr INTEGER, how TEXT, op TEXT);
        CREATE TABLE ptrs(at INTEGER, value INTEGER, kind TEXT);
        CREATE TABLE imms(func INTEGER, site INTEGER, value INTEGER, op TEXT);
    ''')
    for a in (0x82300000, 0x82300400, 0x82300800):
        con.execute('INSERT INTO funcs VALUES (?,?,0x400,0,NULL,NULL,1)', (a, f'sub_{a:08X}'))
    con.execute("INSERT INTO strings VALUES (0x82001000,'ascii','Alpha')")
    con.execute("INSERT INTO strings VALUES (0x82001100,'ascii','Beta')")
    con.execute("INSERT INTO strings VALUES (0x82001200,'ascii','Gamma')")
    con.execute("INSERT INTO strrefs VALUES (0x82300000,0x82300020,0x82001000,'direct','lis+addi')")
    con.execute("INSERT INTO strrefs VALUES (0x82300400,0x82300450,0x82001100,'ptr@83000010','lis+lwz')")
    for i, v in enumerate((0x82001000, 0x82001200, 0x82001200, 0x82001200, 0x82001100)):       # the run: words 0x83000000..0x83000010
        con.execute("INSERT INTO ptrs VALUES (?,?,'str')", (0x83000000 + 4 * i, v))
    con.execute("INSERT INTO imms VALUES (0x82300800,0x82300830,0x83000010,'lis+addi')")        # takes the word's address
    con.execute("INSERT INTO imms VALUES (0x82300400,0x82300470,0x83000000,'lis+addi')")        # takes the run's first word
    con.execute("INSERT INTO imms VALUES (0x82300400,0x82300480,0x83000008,'lis+addi')")        # a table base inside the run, below the word
    con.execute("INSERT INTO imms VALUES (0x82300800,0x82300840,0x83000010,'lis+lfs?')")        # a guessed float load: no address taken
    return con


def planted():
    con = planted_index()
    addrs, note, focus = qstrref.resolve(con, 'Alpha', False)
    ans = qstrref.answer(con, addrs[0], focus)
    d = ans['direct']
    check('text Alpha: one direct load, sub_82300000+0x20 at 0x82300020 (lis+addi)',
          addrs == [0x82001000] and len(d) == 1 and qstrref.where(con, d[0]['site'], d[0]['func']) == 'sub_82300000+0x20' and d[0]['site'] == 0x82300020, str(ans)[:200])
    check('text Alpha: the run\'s first word 0x83000000 holds it', list(ans['words']) == [0x83000000], str(list(ans['words'])))
    twin('text Alpha: no pointer path', not ans['words'])
    addrs, note, focus = qstrref.resolve(con, '0x83000010', False)
    ans = qstrref.answer(con, addrs[0], focus)
    w = ans['words'].get(0x83000010, {})
    check('word 0x83000010: resolves to Beta, no direct load, focus = the word', addrs == [0x82001100] and focus == 0x83000010 and not ans['direct'], str((addrs, focus)))
    check('word 0x83000010: one lwz load in sub_82300400+0x50', [qstrref.where(con, r['site'], r['func']) for r in w.get('loads', [])] == ['sub_82300400+0x50'],
          str(w)[:200])
    twin('word 0x83000010: a direct load exists', bool(ans['direct']))
    check('word 0x83000010: run of 5 words from 0x83000000; takes = the word (sub_82300800+0x30), the base 8 bytes below it (sub_82300400+0x80) and the '
          'run start (sub_82300400+0x70), nearest first; the guessed lis+lfs? is no address',
          w['table']['lo'] == 0x83000000 and w['table']['words'] == 5
          and [(r['site'], r['of'], r['below']) for r in w['takes']] == [(0x82300830, 'word', 0), (0x82300480, 'below', 8), (0x82300470, 'run', 16)],
          str(w)[:300])
    twin('word 0x83000010: the base inside the run 0x83000008 is not listed', not any(r['value'] == 0x83000008 for r in w['takes']))
    twin('word 0x83000010: the lis+lfs? is listed', any(r['op'].startswith('lis+lfs') for r in w['takes']))
    ans_g = qstrref.answer(con, 0x82001200)
    wg = ans_g['words'].get(0x83000004, {})
    check('word 0x83000004 (Gamma): only the run start is below it; the bases above it (0x83000008, 0x83000010) are not listed',
          [(r['site'], r['of']) for r in wg.get('takes', [])] == [(0x82300470, 'run')], str(wg)[:300])
    twin('word 0x83000004: the base above it 0x83000008 is listed', any(r['value'] == 0x83000008 for r in wg.get('takes', [])))
    lines = []
    qstrref.print_answer(con, ans, lines.append)
    check('print: the lwz load line names sub_82300400+0x50 and 0x82300450', any('sub_82300400+0x50  0x82300450  lis+lwz' in l for l in lines), '\n'.join(lines))
    addrs, note, focus = qstrref.resolve(con, '0x82001103', False)
    check('an address inside Beta resolves to Beta', addrs == [0x82001100] and 'inside the string' in (note or ''), str((addrs, note)))
    twin('an address inside Beta resolves to Alpha', addrs == [0x82001000])
    try:
        qstrref.resolve(con, '0x82009000', False)
        check('an address that is no string and no word is refused', False, 'no error')
    except qstrref.StrrefError:
        check('an address that is no string and no word is refused', True)
    addrs, note, _f = qstrref.resolve(con, 'a$', True)
    check('regex a$ matches Alpha, Beta, Gamma (3 strings, a note)', len(addrs) == 3 and note, str((addrs, note)))
    twin('regex a$ matches 2 strings', len(addrs) == 2)


def real():
    try:
        import q as qmod
        con = qmod.connect(qmod.DB)
    except Exception as ex:  # noqa: BLE001
        print(f'SKIP B (no q index: {ex})')
        return
    addrs, _n, focus = qstrref.resolve(con, '0x8362946C', False)
    ans = qstrref.answer(con, addrs[0], focus)
    loads = [(qstrref.where(con, r['site'], r['func']), r['site']) for r in ans['words'].get(0x8362946C, {}).get('loads', [])]
    check('real: the word 0x8362946C -> "header", loaded once, in sub_82B3AF40 at 0x82B3B0A8',
          ans['text'] == 'header' and len(loads) == 1 and loads[0][0].startswith('sub_82B3AF40+') and loads[0][1] == 0x82B3B0A8, str(loads))
    twin('real: the word 0x8362946C has a direct load of the string', bool(ans['direct']))
    takes = {(r['site'], r['value']) for r in ans['words'].get(0x8362946C, {}).get('takes', [])}
    check('real: the table base 0x8362945C, 16 bytes below the word, taken in sub_82B3AF40 (0x82B3B104) and sub_82B3B148 (0x82B3B204), is listed',
          {(0x82B3B104, 0x8362945C), (0x82B3B204, 0x8362945C)} <= takes, str(sorted(takes)))
    twin('real: no site builds an address into the 65-word run below 0x8362946C', not takes)
    addrs, _n, focus = qstrref.resolve(con, 'Cont4P', False)
    ans = qstrref.answer(con, addrs[0], focus)
    sites = [(r['site'], qstrref.fname(con, r['func'])) for r in ans['direct']]
    check('real: Cont4P -> sub_82B220A0 at 0x82B22180', (0x82B22180, 'sub_82B220A0') in sites, str(sites))
    twin('real: Cont4P is loaded from sub_82B3AF40', any(f == 'sub_82B3AF40' for _s, f in sites))


def main():
    planted()
    if '--no-real' not in sys.argv:
        real()
    nf, nt = len(qs.FAILS), len(qs.TWINS_MISSED)
    print(f'qstrref_selftest: {nf} failed, {nt} twins not caught')
    return 1 if nf else 2 if nt else 0


if __name__ == '__main__':
    sys.exit(main())
