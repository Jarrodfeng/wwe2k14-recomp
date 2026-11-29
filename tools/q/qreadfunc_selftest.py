"""Selftest of qreadaccessor / qreadfunc / qreadparts (S112 lane FUNCREAD): accessor shapes from the decomp, per-function evidence, the instruction share, the part plan.

    py -I tools/q/qreadfunc_selftest.py

Planted (temp db, never the real one; decomp texts are plain strings in the form qdecomp prints):
  accessors  a mask getter, a bit-insert setter, a guarded getter are accessors; a loop, a call, two conditions are not.
  evidence   a sheet with function blocks A and B (own offsets, one shared offset); a reading citing A's offset reads A and NOT B; a reading before the sheet, a low
             one, a refuted one, a `tool` one read nothing; a cited constant shared by both blocks reads neither.
  share      unit 1 = accessor (10 insns) + A (60) + B (30): the accessor alone is 10 %; A read -> 70 / 100 (not counted); A and B -> counted. A cut block counts at its frac.
  plan       choose() takes functions largest first until 80 %; group() splits by count and bytes; a part sheet's facts carry only its functions.
Every twin fails on the code before FUNCREAD: the modules do not exist there.
"""
import json
import os
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadaccessor  # noqa: E402
import qreadcode  # noqa: E402
import qreadfunc  # noqa: E402
import qreadissued  # noqa: E402
import qreadparts  # noqa: E402
import qshape  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


GET = ['@82CAA198  [listing :17928]', '  +0  r11 = u32 [in_r3+10544]', '  +8  return r3=(rotl32([in_r3+10544],20) & 15)']
SET = ['@82CA9938  [listing :17381]', '  +0  r11 = u32 [in_r3+10548]', '  +8  [in_r3+10548] = rlwimi([in_r3+10548],in_r4,29,0,2)  (u32)',
       '  +C  r11 = u64 [in_r3+16]', '  +14  [in_r3+16] = ([in_r3+16] | 2048)  (u64)', '  +20  return r3=in_r3']
GUARD = ['@82BCC488  [listing :17058]', '  +0  r11 = u32 [in_r13]', '  +8  r11 = u32 [[in_r13]+1048]',
         'if ([[in_r13]+1048] != 0) {   // +10, skips to @82BCC4B4', '  @82BCC49C  [listing :17068]', '    +24  r3 = u32 [[[in_r13]+1048]+44]',
         '    +28  return r3=[[[in_r13]+1048]+44]', '}', '@82BCC4B4  [listing :17081]', '  +40  return r3=0']
LOOP = ['@82000000  [listing :1]', 'do {', '  +0  r11 = u32 [in_r3+4]', '} while (...)   // loop back', '  +8  return r3=[in_r3+4]']
CALL = ['@82000100  [listing :2]', '  +0  r11 = u32 [in_r3+4]', '  +8  call#8 sub_82001234(r3=[in_r3+4])', '  +C  return r3=[in_r3+4]']
TWO = ['@82000200  [listing :3]', '  +0  r10 = u32 [in_r3]', 'if ([in_r3] != 65535) {   // +C, skips to @82000220', '  @82000210  [listing :4]', '}', '@82000220  [listing :5]',
       '  +14  r10 = u32 [in_r3+12]', 'if ([in_r3+12] != 65535) {   // +1C, skips to @82000230', '  @82000228  [listing :6]', '}', '@82000230  [listing :7]', '  +38  return r3=[in_r3+12]']


def dec(addr, lines, insns):
    return {'addr': addr, 'insns': insns, 'lines': lines}


def sheet(a_lines, b_lines, rest_extra=''):
    return ('code-first sheet (unit 1): q\n# unit 1  page: p\ndeep read (code-first part 1 of 1):\n-- sub_00001000 (240 B)\n' + '\n'.join(a_lines) +
            '\n-- sub_00002000 (120 B)\n' + '\n'.join(b_lines) + '\nfacts the code does not show (x):\n00001000 240B 60i helper_name_for_a\n' + rest_extra)


A_BLOCK = ['  sub_00001000  0x00001000  size 240', '  fields read:    [in_r3+10464] u32, [in_r3+7777] u32', '  constants:      4660, 99999', '  body:',
           '    +0  r11 = u32 [in_r3+10464]', '    ... 20 more body lines (80 in all): py tools\\q\\q.py decomp sub_00001000']
B_BLOCK = ['  sub_00002000  0x00002000  size 120', '  fields read:    [in_r3+10470] u32, [in_r3+7777] u32', '  constants:      99999', '  body:', '    +0  r11 = u32 [in_r3+10470]']


def answer(unit, conf, because):
    return '## U%d\nunit: %d\npurpose: planted | confidence: %s | because: %s\nsystem: render100_a\nmissing: x\nlisting needed: no\n' % (unit, unit, conf, because)


class FakeShaper:
    def __init__(self, t):
        self.t = t

    def shape(self, a):
        return self.t.get(a)


def main():
    # ---------------------------------------------------------------- accessors
    g = qreadaccessor.classify(dec(0x82CAA198, GET, 3))
    check(g is not None and g.cls == 'acc-get' and 'r3+10544 u32' in g.detail and 'rotl32' in g.detail and 'bit ops' in g.detail,
          'a mask getter is acc-get, its detail quotes the field and the rotate (got %s)' % g)
    s = qreadaccessor.classify(dec(0x82CA9938, SET, 9))
    check(s is not None and s.cls == 'acc-set' and 'rlwimi' in s.detail and '| 2048' in s.detail, 'a bit-insert + dirty-bit setter is acc-set (got %s)' % s)
    gg = qreadaccessor.classify(dec(0x82BCC488, GUARD, 17))
    check(gg is not None and gg.cls == 'acc-get-guard' and 'guard if' in gg.detail, 'a getter behind one null test is acc-get-guard (got %s)' % gg)
    check(qreadaccessor.classify(dec(0x82000000, LOOP, 5)) is None, 'a loop is never an accessor')
    check(qreadaccessor.classify(dec(0x82000100, CALL, 6)) is None, 'a call is never an accessor')
    check(qreadaccessor.classify(dec(0x82000200, TWO, 15)) is None, 'two conditions are not one guard: not an accessor')
    check(qreadaccessor.classify(dec(0x82CAA198, GET, qreadaccessor.MAX_INSNS + 1)) is None, 'over the instruction cap: not an accessor')
    check(qreadaccessor.shape_of(dec(0x82CAA198, GET, 3)).cls == 'acc-get', 'shape_of: logic -> the accessor shape')
    check(qreadcode.is_trivial({1: g, 2: s}) and not qreadcode.is_trivial({1: g, 2: qshape.Shape('logic')}), 'accessors count as trivial for an all-trivial unit; a logic function does not')
    check(set(qreadaccessor.ACC) == set(qreadcode.ACCESSOR), 'qreadcode.ACCESSOR lists the accessor classes')
    import qreadunread
    uc2 = sqlite3.connect(':memory:')
    uc2.execute('create table units(func integer, unit_id integer)')
    for u, fl in {5: (0x500, 0x504), 6: (0x600, 0x604)}.items():
        for f in fl:
            uc2.execute('insert into units values (?,?)', (f, u))
    triv, rest = qreadunread.split_unread([5, 6], FakeShaper({0x500: g, 0x504: s, 0x600: g, 0x604: qshape.Shape('logic', 'loop or stack use')}), uc2)
    check(sorted(triv) == [5] and rest == [6], 'a unit of accessors only is settled by tool (no sheet); one logic function keeps it on a sheet')
    tr = qreadcode.tool_reading(triv[5], ['render100_a'])
    check(tr['confidence'] == 'medium' and 'rlwimi' in tr['because'] and 'acc-set' in tr['because'] and 'acc-get' in tr['because'], 'the accessor tool reading quotes the decomp facts in because:, medium')
    # ---------------------------------------------------------------- per-function tokens
    ft = qreadfunc.sheet_func_tokens(sheet(A_BLOCK, B_BLOCK))
    ta, tb = set(ft[0x1000][0]), set(ft[0x2000][0])
    check('o:10464' in ta and 'o:10470' in tb and 'o:10464' not in tb and 'o:10470' not in ta, 'each function keeps its own offset')
    check('o:7777' not in ta and 'o:7777' not in tb and 'c:99999' not in ta and 'c:99999' not in tb, 'an offset / constant both blocks have names neither function')
    check(abs(ft[0x1000][1] - 60 / 80.0) < 1e-9 and ft[0x2000][1] == 1.0, 'frac: the cut block of A shows 60 of 80 lines, B is whole')
    # ---------------------------------------------------------------- evidence in a store
    tmp = tempfile.mkdtemp(prefix='qreadfunc_t')
    db = os.path.join(tmp, 'read.s2.db')
    qread.open_rw(db).close()
    os.makedirs(os.path.join(tmp, 'sh'))
    with open(os.path.join(tmp, 'sh', '1.txt'), 'w') as fh:
        fh.write(sheet(A_BLOCK, B_BLOCK))
    qreadissued.record([1], os.path.join(tmp, 'sh'), db, when='2000-01-01 00:00:00')
    c = qread.open_rw(db)
    rows = c.execute('select func, frac from deep_issued_func order by func').fetchall()
    c.close()
    check([r[0] for r in rows] == [0x1000, 0x2000], 'record writes one deep_issued_func row per function block (got %s)' % rows)
    qread.store(answer(1, 'medium', 'steps the field at +10464 and tests it'), 'b1', 'sonnet', db)
    rc = qread.open_ro(db)
    iss, rb = qreadfunc.load(rc), qreadfunc.reads_by_unit(rc)
    rd = qreadfunc.funcs_read(iss[1], rb[1])
    check(set(rd) == {0x1000}, 'a reading citing function A\'s offset reads A and NOT B (got %s)' % sorted(rd))
    check(abs(rd.get(0x1000, 0) - 0.75) < 1e-9, 'A is read at its frac 0.75')
    rc.close()
    c = qread.open_rw(db)
    c.execute("update unit_read set because='shares the 99999 constant and +7777 of both blocks'")
    c.commit()
    c.close()
    rc = qread.open_ro(db)
    check(qreadfunc.funcs_read(qreadfunc.load(rc)[1], qreadfunc.reads_by_unit(rc)[1]) == {}, 'a citation both blocks share reads neither function')
    rc.close()
    for conf, model, ver in (('low', 'sonnet', None), ('medium', 'tool', None), ('medium', 'sonnet', 'refuted')):
        c = qread.open_rw(db)
        c.execute('delete from unit_read')
        c.commit()
        c.close()
        qread.store(answer(1, conf, 'steps the field at +10464'), 'b2', model, db)
        if ver:
            c = qread.open_rw(db)
            c.execute("update unit_read set verdict='refuted', v_note='n', v_source='p'")
            c.commit()
            c.close()
        rc = qread.open_ro(db)
        check(qreadfunc.funcs_read(qreadfunc.load(rc)[1], qreadfunc.reads_by_unit(rc).get(1, [])) == {}, 'a %s %s reading%s reads nothing' % (conf, model, ' refuted by a probe' if ver else ''))
        rc.close()
    c = qread.open_rw(db)
    c.execute('delete from unit_read')
    c.commit()
    c.close()
    qread.store(answer(1, 'medium', 'steps the field at +10464'), 'b3', 'sonnet', db)
    c = qread.open_rw(db)
    c.execute("update unit_read set when_='1999-01-01 00:00:00'")
    c.commit()
    c.close()
    rc = qread.open_ro(db)
    check(qreadfunc.funcs_read(qreadfunc.load(rc)[1], qreadfunc.reads_by_unit(rc)[1]) == {}, 'a reading stored before the sheet was issued reads nothing')
    rc.close()
    # ---------------------------------------------------------------- the share
    ACCS = qshape.Shape('acc-get', 'x')
    LOGIC = qshape.Shape('logic')
    table = [(0x100, 10, 'acc-get'), (0x1000, 60, 'logic'), (0x2000, 30, 'logic'), (0x300, 5, 'getter')]
    sh0 = qreadfunc.share_of(table, {})
    check(sh0['total'] == 100 and sh0['acc'] == 10 and abs(sh0['share'] - 0.10) < 1e-9, 'share: the trivial getter is out of the total, the accessor alone is 10 %% (got %s)' % sh0)
    sh1 = qreadfunc.share_of(table, {0x1000: 1.0})
    check(abs(sh1['share'] - 0.70) < 1e-9 and not qreadfunc.is_func_read(dict(sh1, nread=1)), 'accessor + A = 70 %: a big unit is not counted yet')
    sh2 = qreadfunc.share_of(table, {0x1000: 1.0, 0x2000: 1.0})
    check(abs(sh2['share'] - 1.0) < 1e-9 and qreadfunc.is_func_read(dict(sh2, nread=2)), 'accessor + A + B = 100 %: counted')
    sh3 = qreadfunc.share_of(table, {0x1000: 0.75, 0x2000: 1.0})
    check(abs(sh3['share'] - 0.85) < 1e-9 and qreadfunc.is_func_read(dict(sh3, nread=2)), 'a cut block counts at its frac: 10 + 45 + 30 = 85 %')
    check(not qreadfunc.is_func_read(dict(sh2, nread=0)), 'all accessors and no reading: tool-read territory, not func-read')
    # coverage() end to end through a store
    uc = sqlite3.connect(':memory:')
    uc.execute('create table units(func integer, unit_id integer)')
    ix = sqlite3.connect(':memory:')
    ix.execute('create table funcs(addr integer, size integer)')
    for a, n, _c in table:
        uc.execute('insert into units values (?,1)', (a,))
        ix.execute('insert into funcs values (?,?)', (a, n * 4))
    fs = FakeShaper({0x100: ACCS, 0x1000: LOGIC, 0x2000: LOGIC, 0x300: qshape.Shape('getter', 'g')})
    qread.store(answer(1, 'medium', 'steps the field at +10464 and +10470'), 'b4', 'sonnet', db)
    rc = qread.open_ro(db)
    cv = qreadfunc.coverage(rc, [1], fs, uc, ix)[1]
    check(cv['nread'] == 2 and abs(cv['share'] - 0.85) < 1e-9, 'coverage(): both functions cited -> 85 %% (A cut) (got %s)' % cv)
    units, _cov = qreadfunc.func_read_set(rc, [1], fs, uc, ix)
    check(units == {1}, 'func_read_set: the unit counts')
    kinds = qreadcode.kind_counts([1, 2], set(), set(), set(), units)
    check(kinds['func'] == 1 and kinds['unread'] == 1, 'kind_counts: a func-read unit is its own kind')
    rc.close()
    # ---------------------------------------------------------------- the plan
    blocks = lambda a: ([('x' * 100)] * 3, 1.0)
    big = [(0x10, 50, 'logic'), (0x20, 30, 'logic'), (0x30, 10, 'logic'), (0x40, 10, 'logic'), (0x50, 0 + 10, 'acc-get')]
    ch = qreadparts.choose(big, {}, qreadcode.TRIVIAL, blocks)
    check(ch == [0x10, 0x20], 'choose: largest first until 80 %% of the non-trivial 100 is credited, the accessor (10) counted (got %s)' % ch)
    ch2 = qreadparts.choose(big, {0x10: 1.0}, qreadcode.TRIVIAL, blocks)
    check(ch2 == [0x20], 'choose: a function already read is not offered again (got %s)' % ch2)
    ch3 = qreadparts.choose(big, {}, qreadcode.TRIVIAL, lambda a: ([], 0.0 if a == 0x10 else 1.0))
    check(0x10 not in ch3, 'choose: a function with no decomp (frac 0) is skipped')
    # S111 (menus 9762 / 12299 stuck at 0.62): every function read, but the big ones only through a cut body
    part = {0x10: 0.3, 0x20: 0.3, 0x30: 1.0, 0x40: 1.0}
    ch4 = qreadparts.choose(big, part, qreadcode.TRIVIAL, blocks)
    check(ch4 and ch4[0] == 0x10, 'choose: a function read only in part (cut body) is offered again, most unread instructions first (got %s)' % ch4)
    check(qreadparts.choose(big, part, qreadcode.TRIVIAL, lambda a: ([], 0.3)) == [], 'choose: a block no deeper than the earlier read adds nothing and is not offered')
    check(qreadparts.group([1, 2, 3, 4, 5, 6, 7], lambda a: 10, 3) == [[1, 2, 3], [4, 5, 6], [7]], 'group: at most 3 functions to a part')
    check(qreadparts.group([1, 2, 3], lambda a: 40, 3, 100) == [[1, 2], [3]], 'group: the byte budget closes a part')
    check(qreadparts.group([1, 2], lambda a: 500, 3, 100) == [[1], [2]], 'group: a function over the budget is a part by itself')
    base_sheet = '# unit 7  1 funcs\npage: p\n00000010 200B 50i f_a\n fld r3+4\n00000020 120B 30i f_b\n fld r3+8\n'
    ps = qreadparts.unit_parts(7, [(0x10, 50, 'logic'), (0x20, 30, 'logic')], {}, qreadcode.TRIVIAL, blocks, base_sheet, per_part=1, share=0.9)
    check([p[0] for p in ps] == ['7_1.txt', '7_2.txt'] and ps[0][2] == [0x10] and ps[1][2] == [0x20], 'a unit of two functions at one a sheet: 7_1.txt, 7_2.txt, largest first')
    check('00000010 200B' in ps[0][1] and '00000020 120B' not in ps[0][1] and '00000020 120B' in ps[1][1], 'a part sheet\'s facts carry only its own functions')
    check(ps[0][1].startswith(qreadissued.CF_HEAD) and 'part 1 of 2' in ps[0][1].split('\n')[0], 'a part sheet is a code-first sheet that says its part')
    one = qreadparts.unit_parts(7, [(0x10, 50, 'logic')], {}, qreadcode.TRIVIAL, blocks, base_sheet, per_part=3)
    check([p[0] for p in one] == ['7.txt'] and 'part' not in one[0][1].split('\n')[0], 'a one-sheet unit keeps the plain file name and question')
    check(qreadfunc.sheet_func_tokens(ps[0][1]) != {} and set(qreadfunc.sheet_func_tokens(ps[0][1])) == {0x10}, 'the part sheet\'s block is split back per function by the issued record')
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
