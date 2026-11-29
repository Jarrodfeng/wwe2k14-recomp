"""Selftest of qreadcode / qreadunread (S112 lane READ100): which units count as read in code, the tool reading, the unread picker.

    py -I tools/q/qreadcode_selftest.py

Planted store (temp db, never the real one), page render100_a with members 1..9:
  unit 1 stored `--deep` (deep=1) at medium: deep-read.      unit 2 deep but low: not.      unit 3 medium, not deep: not.
  unit 4 deep medium, then a refuted-by-probe verdict on it: not.      unit 5 a note read it AND it is deep: counts as note-read (kinds never overlap).
  unit 6 all-trivial (getter + stub): gets a tool reading, no sheet.   unit 7 getter + logic: a sheet.   unit 8 a function with no decomp: a sheet.
  unit 9 no functions in the units table: a sheet (an empty unit is not settled).   Unit 10 (page render100_a, trivial) already tool-read: not unread.
Order of the sheets: by distinct caller units. The selftest imports the new modules and the `deep` column of unit_read: on the code before READ100 it does not even import.
"""
import os
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadcode  # noqa: E402
import qreadissued  # noqa: E402
import qreadunread  # noqa: E402
import qshape  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


def answer(unit, conf, system='render100_a'):
    return '## U%d\nunit: %d\npurpose: planted reading of %d | confidence: %s | because: planted, steps a field at +1504\nsystem: %s\nmissing: x\nlisting needed: no\n' % (unit, unit, unit, conf, system)


class FakeShaper:
    """shapes by function address: 0xU00 + k is unit U's k-th function"""

    def __init__(self, table):
        self.table = table

    def shape(self, a):
        return self.table.get(a)

    def pages(self, c, u):
        return ['render100_a']


GET = qshape.Shape('getter', 'load r3+16 u32; returns it')
STUB = qshape.Shape('stub', 'returns r3=0')
LOGIC = qshape.Shape('logic', 'a statement the reader does not reduce')


def main():
    tmp = tempfile.mkdtemp(prefix='qreadcode_t')
    db = os.path.join(tmp, 'read.s2.db')
    qread.open_rw(db).close()
    qread.store(answer(1, 'medium'), 'deepB', 'sonnet', db, deep=True)
    qread.store(answer(2, 'low'), 'deepB', 'sonnet', db, deep=True)
    qread.store(answer(3, 'medium'), 'plainB', 'sonnet', db)
    qread.store(answer(4, 'medium'), 'deepB', 'sonnet', db, deep=True)
    qread.store(answer(5, 'medium'), 'deepB', 'sonnet', db, deep=True)
    qread.store(answer(6, 'low', 'unknown'), 'plainB', 'haiku', db)
    sd = os.path.join(tmp, 'sheets')           # S112 DEEPINFER: deep-read = a sheet was issued before the reading AND the reading cites its block (not the flag; units 1, 2, 4, 5 had a sheet)
    os.makedirs(sd)
    for u in (1, 2, 4, 5):
        with open(os.path.join(sd, '%d.txt' % u), 'w') as fh:
            fh.write('# unit %d\ndeep read (x):\n  fields read: [in_r3+1504] u32\n' % u)
    qreadissued.record([1, 2, 4, 5], sd, db, when='2000-01-01 00:00:00')
    c = qread.open_rw(db)
    c.execute("update unit_read set verdict='refuted', v_note='no', v_source='p' where unit_id=4")
    for u in (1, 2, 3, 4, 5, 6, 7, 8, 9, 10):
        c.execute("insert or ignore into system_unit(system,unit_id,via,when_) values ('render100_a',?,'t','2026-11-29')", (u,))
    c.execute("insert into system_read(system,explain,model,when_) values ('render100_a','page a','opus','2026-11-29')")
    c.commit()
    c.close()
    # item 2: the tool reading of unit 10 (all trivial) and its store
    tr = {10: qreadcode.tool_reading({0x1000: GET, 0x1004: STUB}, ['render100_a'])}
    check(tr[10]['confidence'] == 'medium' and tr[10]['system'] == 'render100_a', 'tool reading: medium, system = the one page')
    check('sub_00001000 getter (load r3+16 u32; returns it)' in tr[10]['because'] and 'sub_00001004 stub' in tr[10]['because'], 'because: names the shape of each function')
    check(qreadcode.tool_reading({1: GET}, ['a', 'b'])['system'] == 'unknown', 'a unit on two pages: system unknown, never the first of a list')
    check(qreadcode.store_tool(tr, db) == 1 and qreadcode.store_tool(tr, db) == 1, 'store_tool stores through qread.store, twice (idempotent)')
    rc = qread.open_ro(db)
    check(rc.execute("select count(*) from unit_read where unit_id=10 and model='tool' and batch='unit_tool'").fetchone()[0] == 1, 'a second store replaced the first: one tool row')
    deep, tool = qreadcode.code_read_sets(rc)
    check(deep == {1, 5}, 'deep-read: stored --deep at medium (1, 5); low (2), not deep (3), probe-refuted (4) do not count (got %s)' % sorted(deep))
    check(tool == {10}, 'tool-read: the stored unit_tool reading (got %s)' % sorted(tool))
    notes_u = {5}
    k = qreadcode.kind_counts(range(1, 11), notes_u, deep, tool)
    check(k == {'note': 1, 'deep': 1, 'tool': 1, 'func': 0, 'unread': 7}, 'kinds never overlap: unit 5 is note-read only (got %s)' % k)
    # trivial rule
    check(qreadcode.is_trivial({1: GET, 2: STUB}), 'getter + stub = all-trivial')
    check(not qreadcode.is_trivial({1: GET, 2: LOGIC}), 'one logic function = not trivial')
    check(not qreadcode.is_trivial({1: GET, 2: None}), 'a function with no decomp = not settled')
    check(not qreadcode.is_trivial({1: qshape.Shape('predicate', 'r3+4 in {1}; returns bool')}), 'a predicate decides something: not trivial')
    check(not qreadcode.is_trivial({}), 'no function = not trivial')
    # item 3: the picker's split and order
    uc = sqlite3.connect(':memory:')
    uc.execute('create table units(func integer, unit_id integer)')
    for u, fs in {6: (0x600, 0x604), 7: (0x700, 0x704), 8: (0x800,)}.items():
        for f in fs:
            uc.execute('insert into units values (?,?)', (f, u))
    sh = FakeShaper({0x600: GET, 0x604: STUB, 0x700: GET, 0x704: LOGIC})       # 0x800 has no shape
    edges = [(7, 8), (6, 8), (9, 8), (6, 7), (7, 7)]
    unread = [u for u in range(1, 11) if qreadcode.kind_of(u, notes_u, deep, tool) == 'unread']
    triv, rest = qreadunread.split_unread(qreadunread.order_units(unread, edges), sh, uc)
    check(sorted(triv) == [6], 'all-trivial unread unit 6 gets a tool reading and no sheet (got %s)' % sorted(triv))
    check(rest[:2] == [8, 7] and 8 not in triv and 7 not in triv, 'unit 8 (no decomp) and 7 (logic) need sheets, 8 first: 3 caller units vs 2 (got %s)' % rest)
    check(2 in rest and 3 in rest and 4 in rest, 'the low deep (2), non-deep (3) and refuted (4) units stay unread and get a sheet')
    check(not ({1, 5, 10} & (set(rest) | set(triv))), 'deep-read, note-read and tool-read units are skipped by the picker')
    check(qreadunread.callers_count(edges) == {8: 3, 7: 1}, 'callers count: distinct other units, a self edge is not a caller')
    rc.close()
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
