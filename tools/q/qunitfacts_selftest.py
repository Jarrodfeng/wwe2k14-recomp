"""Selftest of qunitfacts (lane UNITFACTS): a planted unit prints its functions biggest first with strings / callers / callees / text ids / image values / D3D calls;
--blind prints no planted db name, purpose or page.

    py -I tools/q/qunitfacts_selftest.py

Planted in memory (no index): unit 5 = 0x1000 (big, strings, called from unit 9, calls outside), 0x2000 (small, an immediate equal to a text id, a D3D call).
Every twin fails on the code before the lane by construction: qunitfacts does not exist there (the import below raises).
"""
import json
import os
import sqlite3
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qunitfacts as U  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


NAME, PURPOSE, PAGE = 'PlantedDbName', 'PlantedStoredPurpose', 'PlantedPageName'


def planted():
    ix = sqlite3.connect(':memory:')
    ix.executescript('''
create table funcs(addr integer, size integer, insns integer);
create table strrefs(func integer, addr integer);
create table strings(addr integer, text text);
create table edges(src integer, dst integer, kind text, site integer);
create table imms(func integer, site integer, value integer, op text);
create table rtti_slot(vt integer, func integer);
''')
    ix.executemany('insert into funcs values (?,?,?)', [(0x2000, 100, 25), (0x1000, 400, 100), (0x9000, 40, 10)])
    ix.executemany('insert into strings values (?,?)', [(0x100, 'CFoo::Bar failed'), (0x104, 'hello world')])
    ix.executemany('insert into strrefs values (?,?)', [(0x1000, 0x100), (0x1000, 0x104)])
    ix.executemany('insert into edges values (?,?,?,?)', [(0x9000, 0x1000, 'call', 0x9004), (0x1000, 0x7000, 'call', 0x1010), (0x1000, 0x2000, 'call', 0x1020),
                                                          (0x2000, 0x82CA0100, 'call', 0x2008)])
    ix.execute('insert into imms values (0x2000, 0x2004, 1500, "li")')
    un = sqlite3.connect(':memory:')
    un.executescript('create table unit(unit_id integer, lo integer, hi integer, n_funcs integer); create table units(func integer, unit_id integer);')
    un.executemany('insert into unit values (?,?,?,?)', [(5, 0x1000, 0x2000, 2), (9, 0x9000, 0x9000, 1)])
    un.executemany('insert into units values (?,?)', [(0x1000, 5), (0x2000, 5), (0x9000, 9), (0x9500, 9)])
    img = bytearray(0x100)
    img[0x50:0x60] = struct.pack('>4f', 1.0, 0.5, 0.0, 255.0)
    block = lambda a: ['  sub_%08X  0x%08X  size 4' % (a, a), '  fields read:    [0x82000050] vec', '  fields written: -'] if a == 0x1000 else ['  sub_%08X' % a]
    import collections
    d = U.Deps(texts={1500: 'PLANTED TEXT'}, header=block, image=bytes(img), shape=lambda a: 'logic', label=lambda a: NAME,
               purpose=lambda u: PURPOSE, gpu={0x2000: collections.Counter({(0x82CA0100, 'd'): 3})}, observed=lambda a: [(0x9500, 0x9504, 2)] if a == 0x1000 else [])
    return ix, un, d


def main():
    ix, un, d = planted()
    r = U.collect(ix, un, 5, d)
    txt = '\n'.join(U.lines(r, False))
    check([f['addr'] for f in r['funcs']] == [0x1000, 0x2000], 'functions biggest first (0x1000 400B before 0x2000 100B)')
    check(txt.index('sub_00001000') < txt.index('sub_00002000') and '400B  100i' in txt, 'the big function prints first with its size and instructions')
    check('"CFoo::Bar failed" | "hello world"' in txt and 'CFoo: 1 string name it' in txt, 'its strings and the class its strings name are printed')
    check('unit 9 x2' in txt and 'sub_00009000@00009004' in txt and 'obs x2' in txt, 'outside callers: the unit, the call site, the observed indirect caller')
    check('sub_00007000 x1' in txt and 'sub_00002000' not in txt.split('callees outside:')[1].split('\n')[0], 'callees outside the unit only (the member callee is not listed)')
    check('1500 x1 "PLANTED TEXT"' in txt and 'chance' in txt, 'a text id with its text (no consumer known: marked chance)')
    check('0x82000050 vec = 0x3F800000 (1) 0x3F000000 (0.5)' in txt, 'the absolute read prints the image words')
    check('sub_82CA0100 x3' in txt, 'the D3D call is listed')
    check('lo 00001000  hi 00002000  n_funcs 2' in txt and ' 9 x2' in txt.split('== footer')[1], 'the unit footer: lo, hi, n_funcs, callers-in units')
    check(NAME in txt and PURPOSE in txt, 'without --blind the db label and the stored purpose are added')
    r['system'] = PAGE
    check(PAGE in '\n'.join(U.lines(r, False)), 'without --blind the page is added')
    for what, text in (('text', '\n'.join(U.lines(r, True))), ('json', json.dumps(U.jsonable(r, True), default=str))):
        check(not any(w in text for w in (NAME, PURPOSE, PAGE)), '--blind %s: no planted db name, purpose or page' % what)
    check('sub_00001000' in '\n'.join(U.lines(r, True)) and '"hello world"' in '\n'.join(U.lines(r, True)), '--blind keeps the raw address and the game strings')
    check(U.parse_target('138') == ('unit', 138) and U.parse_target('sub_82ABCDEF') == ('addr', 0x82ABCDEF) and U.parse_target('0x82ABCDEF') == ('addr', 0x82ABCDEF),
          'parse_target: digits = unit id, sub_X / 0xX = address')
    try:
        U.collect(ix, un, 77, d)
        check(False, 'an unknown unit raises')
    except U.UnitFactsError:
        check(True, 'an unknown unit raises UnitFactsError')
    import types
    import qblind
    qblind.set_on(True)
    on_global = U.blind_of(types.SimpleNamespace(blind=False)) if hasattr(U, 'blind_of') else False
    qblind.set_on(False)
    check(on_global and U.blind_of(types.SimpleNamespace(blind=True)) and not U.blind_of(types.SimpleNamespace(blind=False)),
          'S111 QBLIND review: q --blind / WWE_Q_BLIND=1 (q.main strips the word) makes unitfacts blind; its own --blind too; neither = not blind')
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
