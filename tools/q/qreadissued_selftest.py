"""Selftest of qreadissued (S112 lane DEEPINFER): deep-read counts from the sheets the tool issued and from what the reading cites, not from a flag.

    py -I tools/q/qreadissued_selftest.py

Planted store (temp db). Units, all medium unless said, page render100_a; sheets planted as files with a header (rest) and a `deep read` block:
  1 stored WITHOUT --deep after its sheet, cites a decomp-only offset (+1504)      -> deep-read (the flag was forgotten), counted in noflag
  2 stored BEFORE its sheet was issued, cites the same                             -> not
  3 stored with --deep, no sheet ever issued for it                                -> not, and listed in flag_nosheet
  4 a `tool` reading (unit_tool)                                                   -> never deep
  5 low reading after its sheet, cites the offset                                  -> not
  6 after its sheet, cites only a header string and a callee of the head           -> not, listed in nocite (a sheet was issued, the code was not cited)
  7 after its sheet, cites a decomp-only callee name                               -> deep-read
  8 after its sheet, refuted by a probe                                            -> not
  9 after its sheet, cites a constant of the `constants:` line, stored with --deep -> deep-read, not in noflag
Also: record() is one additive table (unit_read rows untouched), idempotent, and the back-fill reads the file mtime.
"""
import os
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadcode  # noqa: E402
import qreadissued  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


def answer(unit, conf, because):
    return '## U%d\nunit: %d\npurpose: planted reading of %d | confidence: %s | because: %s\nsystem: render100_a\nmissing: x\nlisting needed: no\n' % (
        unit, unit, unit, conf, because)


def sheet(unit):
    head = '# unit %d  82000000..82000000  1 funcs\nstrings: "/HDR/STR"\nout: header_callee_name(h) at +0\n' % unit
    deep = ('deep read (mechanical pre-run of the 3 biggest functions):\n-- sub_82000000 (100 B)\n'
            '  sub_82000000  0x82000000  size 100\n  ; [when] [C] game_main_thread_loop_x\n'
            '  fields read:    [in_r3+16] u32, [r30@82000010+1504] f32\n  calls:          sub_82000020 (header_callee_name) x1\n'
            '  constants:      67, 98, 4660\n  body:\n    bl decomp_only_callee_fn\n')
    return head + deep


def main():
    tmp = tempfile.mkdtemp(prefix='qreadissued_t')
    db = os.path.join(tmp, 'read.s2.db')
    sdir = os.path.join(tmp, 'sheets')
    os.makedirs(sdir)
    qread.open_rw(db).close()
    toks = qreadissued.sheet_tokens(sheet(1))
    check('o:1504' in toks and 'n:decomp_only_callee_fn' in toks and 'c:4660' in toks, 'sheet_tokens: decomp-only offset, callee, constant (got %s)' % toks)
    check('n:header_callee_name' not in toks and 'a:%d' % 0x82000000 not in toks, 'a name / address of the head is not decomp-only')
    # S111 POSTOK: a predicate block (no field, address, constant or callee) still has its instruction positions; a header-only reading cites none of them
    pred = ('# unit 401  822AA538..822AA538  1 funcs\nout: none\ndeep read (code-first part 1 of 1):\n-- sub_822AA538 (28 B)\n  fields read:    -\n  calls:          -\n'
            '  body:\n    if (in_r3 >=u 3) {   // +4, skips to @822AA54C\n        +10  if (in_r3 != 15) return r3=0\n    }\n      +18  return r3=1\n')
    pt = qreadissued.sheet_tokens(pred)
    check({'p:4', 'p:10', 'p:18'} <= set(pt), 'positions: a predicate block offers its code positions +4, +10, +18 (got %s)' % pt)
    check(qreadissued.cited('returns 1 when r3 <u 3 (+4) or == 15 (+10), else 0', pt), 'positions: a reading that cites +4 / +10 of the code counts')
    check(not qreadissued.cited('a predicate with 10 callers, no memory access', pt), 'positions: a reading of the header only (10 callers) does not')
    check(qreadissued.cited('the test at +0x10', pt), 'positions: +0x10 is the same code position as +10')
    old = qread.READ_DB
    qread.READ_DB = db
    try:
        for u in (1, 2, 4, 5, 6, 7, 8, 9):
            with open(os.path.join(sdir, '%d.txt' % u), 'w', encoding='utf-8') as fh:
                fh.write(sheet(u))
        with open(os.path.join(sdir, '3.txt'), 'w') as fh:
            fh.write('# unit 3\nno deep block here\n')
        # readings stored before sheets (unit 2) get an early time, the rest a late one
        qread.store(answer(2, 'medium', 'sub_82000020 loop steps floats at +1504'), 'b', 'sonnet', db)
        qread.store(answer(3, 'medium', 'steps floats at +1504'), 'b', 'sonnet', db, deep=True)
        n = qreadissued.record([1, 2, 3, 4, 5, 6, 7, 8, 9], sdir, db, when='2026-11-29 10:00:00')
        check(n == 8, 'record: one row per sheet that carries a deep block, the file without one skipped (got %d)' % n)
        check(qreadissued.record([1, 2, 3, 4, 5, 6, 7, 8, 9], sdir, db, when='2026-11-29 10:00:00') == 0, 'record twice: idempotent')
        c = qread.open_rw(db)
        c.execute("update unit_read set when_='2026-11-29 09:00:00'")       # unit 2 (and 3, 4) stored before the sheets
        c.commit()
        c.close()
        qread.store(answer(1, 'medium', 'loop steps floats at +1504 and a counter'), 'b', 'sonnet', db)
        qread.store(answer(5, 'low', 'steps floats at +1504'), 'b', 'sonnet', db)
        qread.store(answer(6, 'medium', 'string "/HDR/STR" and header_callee_name only'), 'b', 'sonnet', db)
        qread.store(answer(7, 'medium', 'calls decomp_only_callee_fn then returns'), 'b', 'sonnet', db)
        qread.store(answer(8, 'medium', 'steps floats at +1504'), 'b', 'sonnet', db)
        qread.store(answer(9, 'medium', 'compares against 4660'), 'b', 'sonnet', db, deep=True)
        c = qread.open_rw(db)
        c.execute("update unit_read set when_='2026-11-29 11:00:00' where when_ > '2026-11-29 09:30:00'")
        c.execute("update unit_read set verdict='refuted', v_note='no', v_source='p' where unit_id=8")
        c.commit()
        c.close()
        qreadcode.store_tool({4: {'purpose': 'mechanical x', 'confidence': 'medium', 'because': 'shapes +1504 decomp_only_callee_fn', 'system': 'render100_a',
                                  'missing': 'x'}}, db)
        c = qread.open_rw(db)
        c.execute("update unit_read set when_='2026-11-29 11:00:00' where unit_id=4")
        c.commit()
        c.close()
        c = qread.open_ro(db)
        d = qreadissued.classify(c)
        deep, tool = qreadcode.code_read_sets(c)
        c.close()
    finally:
        qread.READ_DB = old
    check(deep == {1, 7, 9}, 'deep-read: 1 (no --deep, cites +1504), 7 (callee), 9 (constant); not 2 (before the sheet), 3 (flag, no sheet), 4 (tool), 5 (low), 6, 8 (got %s)' % sorted(deep))
    check(d['noflag'] == {1, 7}, 'noflag: the readings counted though stored without --deep (got %s)' % sorted(d['noflag']))
    check(d['flag_nosheet'] == {3}, 'a --deep reading with no sheet issued is not counted and is listed (got %s)' % sorted(d['flag_nosheet']))
    check(d['nocite'] == {6}, 'sheet issued, reading after it, but it cites only header text: listed as nocite (got %s)' % sorted(d['nocite']))
    check(4 in tool and 4 not in deep, 'a tool reading never counts as deep-read')
    lines = qreadissued.render(d)
    check('stored WITHOUT --deep' in lines[1] and 'does not cite its code 1' in lines[1] and 'no deep sheet issued before it 1' in lines[1], 'render: the three small counts are on the line')
    # back-fill from a directory: mtime of the file is issued_at
    p = os.path.join(sdir, '9.txt')
    os.utime(p, (time.mktime((2026, 11, 29, 8, 0, 0, 0, 0, -1)),) * 2)
    qread.READ_DB = db
    try:
        check(qreadissued.main(['--dir', sdir, '--db', db]) == 0, 'q read issued --dir runs')
    finally:
        qread.READ_DB = old
    c = qread.open_ro(db)
    at = [r[0] for r in c.execute('select issued_at from deep_issued where unit_id=9 order by issued_at')]
    c.close()
    check(at and at[0].startswith('2026-11-29 08:00'), 'back-fill: issued_at is the file mtime (got %s)' % at)
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
