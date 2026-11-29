"""Selftest of qreadrole (S112 lane UNITROLE): the role sheet of a big unit, and the unit's purpose rule in qreadbest.

    py -I tools/q/qreadrole_selftest.py

Planted rows only (a temp read store, no index):
  select   a 20-function unit with 5 part readings is picked; a 5-function unit with 5 readings is not (small); a 20-function unit with 1 reading is not; a unit whose
           role reading is newer than its parts is not; one whose parts came after the role reading is picked again.
  sheet    the role sheet of the 20-function unit holds ALL 5 part readings (purpose, because), line 1 is the question, the functions list says which readings cite each.
  purpose  a role reading stored after the parts is the unit's purpose AND the part reading stays `best` (id, because, confidence, deep rule); a role reading before a
           later part reading, a low one, a refuted one and a role reading with no part reading do not take the purpose.
  store    --role stores under the batch role_NAME; qreadrole.record writes the role_issued row.
Every twin fails on the code before UNITROLE: qreadrole does not exist and qreadbest has no role rule.
"""
import os
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadbest  # noqa: E402
import qreadrole  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


def add(c, unit, conf, model, batch, when, purpose, because='because of the parts', system='', verdict=None):
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun,verdict) values (?,?,?,?,?,?,?,?,?,?,?,?)',
              (unit, purpose, conf, because, 'nothing', 0, batch, model, when, system, '', verdict))
    return c.execute('select max(id) from unit_read').fetchone()[0]


def rows_of(c):
    out = {}
    for r in qreadbest.rows(c):
        out.setdefault(r['unit_id'], []).append(r)
    return out


def main():
    tmp = tempfile.mkdtemp()
    db = os.path.join(tmp, 'read.s2.db')
    c = qread.open_rw(db)
    # unit 20: 20 functions, 5 part readings, no role
    parts = [add(c, 20, 'high' if k == 0 else 'medium', 'opus-low', 'part_%d' % k, '2026-11-29 10:0%d:00' % k, 'part %d helper does thing %d' % (k, k), 'because part %d cites +%d' % (k, 4 * k + 8)) for k in range(5)]
    # unit 5: small, 5 part readings; unit 21: 20 functions, 1 reading; unit 22: role newer than parts; unit 23: parts newer than the role
    for k in range(5):
        add(c, 5, 'medium', 'opus-low', 'p%d' % k, '2026-11-29 10:0%d:00' % k, 'small %d' % k)
    add(c, 21, 'medium', 'opus-low', 'p0', '2026-11-29 10:00:00', 'only one')
    for k in range(3):
        add(c, 22, 'medium', 'opus-low', 'p%d' % k, '2026-11-29 10:0%d:00' % k, 'p22 %d' % k)
    add(c, 22, 'high', 'opus-low', 'role_01', '2026-11-29 11:00:00', 'Universe mode page')
    add(c, 23, 'medium', 'opus-low', 'p0', '2026-11-29 10:00:00', 'p23 0')
    add(c, 23, 'medium', 'opus-low', 'p1', '2026-11-29 10:01:00', 'p23 1')
    add(c, 23, 'high', 'opus-low', 'role_01', '2026-11-29 10:30:00', 'old role')
    add(c, 23, 'medium', 'opus-low', 'p2', '2026-11-29 12:00:00', 'p23 2 newer')
    c.commit()
    per = rows_of(c)
    nf = {20: 20, 5: 5, 21: 20, 22: 20, 23: 20}

    pick = qreadrole.select_units(per, nf)
    check(pick == [20, 23], 'select: the 20-function unit with 5 readings (20) and the one whose parts came after its role (23) are picked; small 5, thin 21, current role 22 are not (got %s)' % pick)
    check(qreadrole.select_units(per, nf, min_funcs=3) == [5, 20, 23], 'select: --min-funcs lowers the size bar (the small unit is picked at 3)')
    check(qreadrole.select_units(per, nf, redo=True) == [20, 22, 23], 'select --redo: the unit with a current role (22) gets a sheet again; small 5 and thin 21 still do not (got %s)' % qreadrole.select_units(per, nf, redo=True))

    # the sheet
    table = [(0x82000000 + 0x100 * k, 10 + k, 'logic') for k in range(20)]
    facts = {'nf': 20, 'pages': ['render100_x'], 'system': 'render100_x', 'table': table, 'labels': {0x82000000: 'Alpha(h)'}, 'gpu_head': ' gpu: 4 D3D funcs', 'gpu': {0x82000100: ' gpu: 1 D3D funcs'},
             'strings': ['hello'], 'n_strings': 1, 'callers': ['unit 9 [p] "x": f calls g x2'], 'n_callers': 1}
    cites = {parts[0]: {0x82000000, 0x82000100}, parts[1]: {0x82000100}}
    text = qreadrole.compose(20, per[20], cites, facts)
    lines = text.split('\n')
    check(lines[0].startswith('ROLE sheet (unit 20): What IS this unit') and 'do not re-read code unless a reading contradicts another' in lines[0], 'sheet: line 1 is the question')
    check(all(('part %d helper does thing %d' % (k, k)) in text and ('because part %d cites' % k) in text for k in range(5)), 'sheet: all 5 part readings are on the sheet (purpose and because)')
    check(text.count('\n[') >= 5 and '[5] reading' in text, 'sheet: the readings are numbered [1]..[5]')
    # numbering is best first: the high reading is [1], then the mediums newest first, so parts[1] (the oldest) is [5]
    check(any(x.startswith('82000100 ') and 'cited by 1,5' in x for x in lines) and any(x.startswith('82000000 ') and x.endswith('cited by 1') for x in lines),'sheet: the function cited by readings 1 and 5 says so, the one cited by 1 alone says so')
    check('== strings' in text and '== callers from other units' in text and '== D3D evidence' in text and 'gpu: 4 D3D funcs' in text and 'unit 9 [p]' in text, 'sheet: strings, callers and D3D evidence are on it')
    check(len(qreadrole.compose(20, per[20], {}, dict(facts, table=table)).split('== functions')[1].split('== strings')[0].strip().split('\n')) == 21, 'sheet: one line per function (20) under the functions heading')

    # the purpose rule
    r20 = per[20]
    best_before = qreadbest.best_row(c, 20)
    rid = add(c, 20, 'high', 'opus-low', 'role_02', '2026-11-29 13:00:00', 'The CAW-load task of sequence 21', 'rests on readings [1] and [3]')
    c.commit()
    b = qreadbest.best_row(c, 20)
    check(b['purpose'] == 'The CAW-load task of sequence 21' and b['purpose_from'] == rid, 'purpose: a role reading made after the parts is the unit purpose')
    check(b['id'] == best_before['id'] and b['because'] == best_before['because'] and b['confidence'] == best_before['confidence'] and b['purpose_part'] == best_before['purpose'],
          'purpose: the part reading stays best (id, because, confidence): its facts are kept, its purpose is shown as the parts line')
    check(b['role_because'] == 'rests on readings [1] and [3]', 'purpose: the role reading\'s because is kept apart (role_because)')
    check(qreadbest.ranked(rows_of(c)[20])[0]['id'] == best_before['id'], 'purpose: ranked() never puts a role reading first')
    check(qreadbest.sheet_lines(c, 20)[0].startswith('read: The CAW-load task') and qreadbest.sheet_lines(c, 20)[1].startswith('  parts: '), 'purpose: the sheet lines show the role purpose then the parts line')
    # a part reading after the role reading: the part purpose stands again
    add(c, 20, 'medium', 'opus-low', 'part_late', '2026-11-29 14:00:00', 'a later part reading')
    c.commit()
    check(qreadbest.best_row(c, 20)['purpose_from'] is None and qreadbest.best_row(c, 20)['purpose'] != 'The CAW-load task of sequence 21', 'purpose: a part reading stored after the role reading makes the role stale')
    # low / refuted / alone
    add(c, 30, 'medium', 'opus-low', 'p0', '2026-11-29 10:00:00', 'part 30')
    add(c, 30, 'low', 'opus-low', 'role_01', '2026-11-29 11:00:00', 'low role')
    add(c, 31, 'medium', 'opus-low', 'p0', '2026-11-29 10:00:00', 'part 31')
    add(c, 31, 'high', 'opus-low', 'role_01', '2026-11-29 11:00:00', 'refuted role', verdict='refuted')
    add(c, 32, 'high', 'opus-low', 'role_01', '2026-11-29 11:00:00', 'role alone')
    c.commit()
    check(qreadbest.best_row(c, 30)['purpose'] == 'part 30' and qreadbest.best_row(c, 31)['purpose'] == 'part 31', 'purpose: a low role reading and a refuted one do not take the purpose')
    check(qreadbest.best_row(c, 32)['purpose'] == 'role alone', 'purpose: a role reading with no part reading is simply the reading there is')

    # store --role and record
    check(qreadrole.role_batch('b7') == 'role_b7' and qreadrole.role_batch('role_b7') == 'role_b7' and qreadrole.role_batch('') == 'role', 'store: role_batch names the batch role_NAME once')
    ans = '## 40.txt\nunit: 40\npurpose: The Online Pass page | confidence: high | because: readings [1] and [2]\nsystem: other\nmissing: none\nlisting needed: no\n'
    qread.store(ans, qreadrole.role_batch('x'), 'opus-low', db)
    c2 = qread.open_ro(db)
    rr = qreadbest.rows(c2, 40)
    check(len(rr) == 1 and rr[0]['batch'] == 'role_x' and qreadbest.is_role(rr[0]), 'store: the answer lands as a role reading (batch role_x)')
    n = qreadrole.record([20, 23], os.path.join(tmp, 'sheets'), {20: 5, 23: 3}, db=db, when='2026-11-29 15:00:00')
    n2 = qreadrole.record([20, 23], os.path.join(tmp, 'sheets'), {20: 5, 23: 3}, db=db, when='2026-11-29 15:00:00')
    iss = qreadrole.issued(c2)
    check(n == 2 and n2 == 0 and iss == {20: '2026-11-29 15:00:00', 23: '2026-11-29 15:00:00'}, 'record: one role_issued row per sheet, idempotent (got %s %s %s)' % (n, n2, iss))
    c2.close()

    # ROLESHEET2: not seen / text ids / classes
    import qreadrole_extra as X
    big, mid, small = 0x82000000, 0x82000100, 0x82000200
    tb = [(big, 400, 'logic'), (mid, 60, 'logic'), (small, 40, 'logic'), (0x82000300, 30, 'logic'), (0x82000400, 20, 'logic'), (0x82000500, 5, 'stub')]
    got = X.unseen_pick(tb, {mid}, trivial=('stub',))
    check([a for a, _n in got] == [big, small], 'unseen: the biggest uncited function and the next top-3 one are picked; a cited one, a trivial one and one outside the top 3 under 20 %% are not (got %s)' % [hex(a) for a, _n in got])
    check(X.unseen_pick(tb, {a for a, _n, _c in tb}, trivial=('stub',)) == [], 'unseen: a fully cited unit has no uncited function')
    check([a for a, _n in X.unseen_pick(tb, {big}, trivial=('stub',))] == [mid, small], 'unseen: with the biggest cited, the next two of the top 3 are picked (400 is cited, 60 and 40 are the 2nd and 3rd; 30 is outside the top 3 and under 20 %)')
    uf = dict(facts, unseen=[(big, 400, 'CCharSD::Update', ['name: sub_82000000', 'calls: a b'], ['hello'])], n_unseen_left=2)
    t2 = qreadrole.compose(20, per[20], cites, uf)
    check('== not seen by any reading' in t2 and '82000000 1600B 400i CCharSD::Update' in t2 and '(2 more uncited' in t2 and '"hello"' in t2, 'sheet: the unseen function is under `not seen by any reading` with header, strings and the count left out')
    check('== not seen by any reading' not in text, 'sheet: a unit with nothing unseen has no such section')
    check('`not seen by any reading` may be the unit' in t2.split('\n')[0] and 'q decomp` it if they do not' in t2.split('\n')[0], 'sheet: line 1 carries the unseen instruction')
    imms = [(big, 1, 21558, 'li'), (big, 2, 21558, 'li'), (mid, 3, 21558, 'lis+ori'), (mid, 4, 7, 'li'), (mid, 5, 99999, 'li'), (0x83000000, 6, 21558, 'li'), (mid, 7, 21558, 'cmpwi'),
            (big, 8, 0x82010000, 'lis+addi')]
    tid = X.text_ids_chance(imms, {big, mid}, {21558: 'Community Creations', 7: 'seven'})
    check(tid == [(21558, 3, 'Community Creations')], 'text id (fallback, no consumer known): a li / lis+ori value that is a text id resolves; a small value, an unknown value, a non-member and a compare do not (got %s)' % tid)
    import types
    import qreadrole_ids as I

    def lst(*rows):
        return [types.SimpleNamespace(addr=0x1000 + 4 * k, mn=m, ops=o) for k, (m, o) in enumerate(rows)]
    getter = 0x823BEA38
    cons = {getter}
    ok1 = I.passed_ids(lst(('li', 'r5,21558'), ('mr', 'r4,r3'), ('bl', '0x823bea38')), cons)
    check(ok1 == [(21558, 0x1000)], 'passed: an id loaded into r5 and passed to the getter is kept (got %s)' % ok1)
    check(I.passed_ids(lst(('li', 'r5,21558'), ('bl', '0x823ca738')), cons) == [], 'passed: the same number passed to another function is not kept')
    check(I.passed_ids(lst(('li', 'r11,21558'), ('cmpw', 'cr6,r10,r11'), ('blt', 'cr6,0x1000'), ('bl', '0x823bea38')), cons) == [], 'passed: the same number as a loop bound (compared, not an argument) is not kept')
    check(I.passed_ids(lst(('li', 'r4,21558'), ('li', 'r4,0'), ('bl', '0x823bea38')), cons) == [], 'passed: an argument register overwritten before the call is not kept')
    check(I.passed_ids(lst(('lis', 'r5,0'), ('ori', 'r5,r5,50979'), ('bl', '0x823bea38')), cons) == [(50979, 0x1000)], 'passed: lis + ori into the argument register is kept')
    check([v for v, _a in I.passed_ids(lst(('li', 'r5,21602'), ('b', '0x0000100c'), ('li', 'r5,0'), ('bl', '0x823bea38')), cons)] == [21602], 'passed: an unconditional b to the call is followed')
    check(I.passed_ids(lst(('li', 'r4,21558'), ('bctrl', '')), cons, {0x1004}) == [(21558, 0x1000)] and I.passed_ids(lst(('li', 'r4,21558'), ('bctrl', '')), cons) == [], 'passed: a bctrl at an observed GetString site keeps it, any other bctrl does not')
    vcall = lst(('li', 'r4,21558'), ('lwz', 'r11,0(r3)'), ('lwz', 'r10,24(r11)'), ('mtctr', 'r10'), ('bctrl', ''))       # S111 SCREENJOIN: the virtual call's own setup
    check(I.passed_ids(vcall, cons, {0x1010}) == [(21558, 0x1000)], 'passed: an id through a virtual call (lwz +24; mtctr; bctrl) at an observed site is kept (mtctr is not a branch) (got %s)' % I.passed_ids(vcall, cons, {0x1010}))
    check(I.passed_ids(lst(('li', 'r4,21558'), ('bnelr', ''), ('bl', '0x823bea38')), cons) == [], 'passed: a conditional return before the call still ends the walk')
    # S111 GLOBCLASS: lis into one register, ori into another (sub_8227CAA0 0x8227CDE4: lis r11,0; ori r29,r11,41025; mr r4,r29)
    lo2 = I.passed_ids(lst(('lis', 'r11,0'), ('ori', 'r29,r11,41025'), ('mr', 'r4,r29'), ('bl', '0x823bea38')), cons)
    check(lo2 == [(41025, 0x1000)] and I.passed_ids(lst(('lis', 'r11,0'), ('ori', 'r29,r12,41025'), ('mr', 'r4,r29'), ('bl', '0x823bea38')), cons) == [],
          'passed: lis rA + ori rB,rA (another register) is kept, tracked in rB (the old rule: dropped); an ori of another source is not (got %s)' % lo2)
    # S111 GLOBCLASS review: the lis register rewritten between the lis and the ori: the ori reads that value, not the lis one
    lo3 = I.passed_ids(lst(('lis', 'r11,0'), ('li', 'r11,7'), ('ori', 'r29,r11,41025'), ('mr', 'r4,r29'), ('bl', '0x823bea38')), cons)
    check(lo3 == [], 'passed (twin): lis rA, then rA rewritten, then ori rB,rA: no lis+ori value (got %s)' % lo3)
    # S111 GLOBCLASS: the GetString sites the vcall index names join the observed ones
    import shutil
    import sqlite3
    m = sqlite3.connect(':memory:')
    m.execute('create table edges(src integer, dst integer, kind text)')
    got = I.consumers_of(m, [(getter, 0x2000, 1)], {0x3000})[1]
    check(got == {0x2000, 0x3000} and I.consumers_of(m, [(getter, 0x2000, 1)])[1] == {0x2000}, 'consumers: the static GetString sites join the observed ones; none given, the observed only (got %s)' % got)
    # S112 CONSUMERCLOSE: the consumer set as a fixpoint (a planted setter forwards its r5 to GetString; a wrapper of it; a function passing a constant; a local id array)
    setter, wrap, constf, arrf = 0x5000, 0x6000, 0x7000, 0x8000

    def lst2(base, *rows):
        return [types.SimpleNamespace(addr=base + 4 * k, mn=m, ops=o) for k, (m, o) in enumerate(rows)]
    lists = {setter: lst2(setter, ('mr', 'r4,r5'), ('lwz', 'r11,0(r3)'), ('lwz', 'r10,24(r11)'), ('mtctr', 'r10'), ('bctrl', ''), ('blr', '')),
             wrap: lst2(wrap, ('mr', 'r5,r6'), ('bl', '0x00005000'), ('blr', '')),
             constf: lst2(constf, ('li', 'r5,7'), ('bl', '0x00005000'), ('blr', '')),
             arrf: lst2(arrf, ('li', 'r9,6362'), ('li', 'r7,6360'), ('stw', 'r9,96(r1)'), ('stw', 'r7,100(r1)'), ('addi', 'r10,r1,96'), ('lwzx', 'r29,r8,r10'), ('bl', '0x0000a000'),
                        ('mr', 'r5,r29'), ('bl', '0x00005000'), ('blr', ''))}
    m2 = sqlite3.connect(':memory:')
    m2.execute('create table edges(src integer, dst integer, kind text)')
    m2.execute('create table funcs(addr integer, name text, file text, line integer)')
    m2.executemany('insert into edges values (?,?,?)', [(wrap, setter, 'call'), (constf, setter, 'call'), (arrf, setter, 'call')])
    m2.executemany('insert into funcs values (?,?,?,?)', [(a, 'f', 'x', 1) for a in (setter, wrap, constf, arrf)])
    cc, ss = I.consumers_of(m2, [], {setter + 16}, lambda a: lists.get(a, []))
    check(cc.get(setter) == {'r5'} and ss == {setter + 16}, 'closure: a setter that forwards its r5 to GetString (a bctrl at a static site) is a consumer at r5 (got %s)' % cc.get(setter))
    check(cc.get(wrap) == {'r6'}, 'closure: a wrapper that forwards its r6 into the setter\'s r5 is a consumer at r6 after the fixpoint (got %s)' % cc.get(wrap))
    check(constf not in cc, 'closure (twin): a function that passes a constant, not its argument, is no consumer')
    check(I.passed_ids(lst2(0x9000, ('li', 'r5,21558'), ('bl', '0x00005000')), cc) == [(21558, 0x9000)] and I.passed_ids(lst2(0x9000, ('li', 'r4,21558'), ('bl', '0x00005000')), cc) == [],
          'passed: an id passed to the setter at its id register is kept, in another argument register it is not')
    check(I.passed_ids(lst2(0x9000, ('li', 'r6,21558'), ('bl', '0x00006000')), cc) == [(21558, 0x9000)], 'passed: an id passed to a wrapper of the setter is kept')
    check(I.passed_ids(lst2(0x9000, ('li', 'r5,21558'), ('bl', '0x00005000')), {setter}) == [(21558, 0x9000)], 'passed: a plain set of consumers still means any argument register')
    arr = sorted(v for v, _a in I.passed_ids(lists[arrf], cc))
    check(arr == [6360, 6362], 'passed: ids kept in a local array and loaded by index, then passed after another call, are found (got %s)' % arr)
    check(I.passed_ids(lists[arrf], {0x1234: None}) == [], 'passed (twin): the same array loaded and passed to no consumer finds nothing')
    # CONSUMERCLOSE review: the run of a stack array ends at its first word that is no id (sub_82A69FC8: 22048..22051 then the colours 255 255 255 255 100 ..., and 100 is an id)
    col = lst2(0xa100, ('li', 'r9,6360'), ('li', 'r7,6361'), ('li', 'r6,255'), ('li', 'r8,100'), ('stw', 'r9,96(r1)'), ('stw', 'r7,100(r1)'), ('stw', 'r6,104(r1)'), ('stw', 'r8,108(r1)'),
               ('addi', 'r10,r1,96'), ('lwzx', 'r5,r4,r10'), ('bl', '0x00005000'), ('blr', ''))
    got_col = sorted(v for v, _a in I.passed_ids(col, cc, ids={6360, 6361, 100}))
    check(got_col == [6360, 6361], 'passed: a stack run stops at its first word that is no id, the colour 100 past it is not a text id (got %s)' % got_col)
    # CONSUMERCLOSE review twins: an argument overwritten on the only path into the setter, or forwarded at a register the setter does not read the id from, makes no consumer
    import qreadrole_cons as C
    ovr = lst2(0xa200, ('cmpwi', 'cr6,r3,0'), ('beq', 'cr6,0x0000a214'), ('li', 'r5,7'), ('bl', '0x00005000'), ('blr', ''), ('blr', ''))
    one = lst2(0xa200, ('cmpwi', 'cr6,r3,0'), ('beq', 'cr6,0x0000a20c'), ('li', 'r5,7'), ('bl', '0x00005000'), ('blr', ''))
    oth = lst2(0xa200, ('mr', 'r4,r6'), ('li', 'r5,3'), ('bl', '0x00005000'), ('blr', ''))
    check(C.forwards(ovr, cc, set()) == set() and C.forwards(one, cc, set()) == {'r5'} and C.forwards(oth, cc, set()) == set(),
          'closure: r5 overwritten on the path into the setter forwards nothing, kept on one of two paths it forwards r5; own r6 into the setter\'s r4 (not its id register) forwards nothing')
    # a saved register keeps the id across a call until it is written; a volatile one never does; a tail `b` into a consumer passes the id too
    sv = I.passed_ids(lst2(0x9000, ('li', 'r29,21558'), ('bl', '0x0000a000'), ('mr', 'r5,r29'), ('bl', '0x00005000')), cc)
    sv_w = I.passed_ids(lst2(0x9000, ('li', 'r29,21558'), ('bl', '0x0000a000'), ('rlwinm', 'r29,r29,2,0,29'), ('mr', 'r5,r29'), ('bl', '0x00005000')), cc)
    vol = I.passed_ids(lst2(0x9000, ('li', 'r9,21558'), ('bl', '0x0000a000'), ('mr', 'r5,r9'), ('bl', '0x00005000')), cc)
    check(sv == [(21558, 0x9000)] and sv_w == [] and vol == [], 'passed: r29 keeps the id across a call (%s); r29 rewritten after it (%s) or the id in volatile r9 (%s) does not reach' % (sv, sv_w, vol))
    tl = I.passed_ids(lst2(0x9000, ('li', 'r5,21558'), ('b', '0x00005000')), cc)
    tl_w = I.passed_ids(lst2(0x9000, ('li', 'r4,21558'), ('b', '0x00005000')), cc)
    check(tl == [(21558, 0x9000)] and tl_w == [], 'passed: an id passed by a tail `b` into the setter at r5 is kept (%s), at r4 it is not (%s)' % (tl, tl_w))
    # CONSUMERCLOSE review: the fpr / vmx save helpers are called after `addi r12,r1,-N`, not right after mflr (1051 such calls in the listings); they keep r3..r10
    fprf = 0xb000
    lists[fprf] = lst2(fprf, ('mflr', 'r12'), ('bl', '0x00000f00'), ('addi', 'r12,r1,-152'), ('bl', '0x00000f10'), ('stwu', 'r1,-200(r1)'), ('bl', '0x00005000'), ('blr', ''))
    m2.execute('insert into edges values (?,?,?)', (fprf, setter, 'call'))
    m2.execute('insert into funcs values (?,?,?,?)', (fprf, 'f', 'x', 1))
    cc_twin = I.consumers_of(m2, [], {setter + 16}, lambda a: lists.get(a, []))[0]
    m2.execute('insert into funcs values (?,?,?,?)', (0xf10, '__savefpr_26', 'x', 1))
    cc_h = I.consumers_of(m2, [], {setter + 16}, lambda a: lists.get(a, []))[0]
    check(cc_h.get(fprf) == {'r5'} and fprf not in cc_twin, 'closure: a `bl __savefpr_N` (named in funcs) keeps the argument registers; the same call to an unnamed function clobbers them (got %s / twin %s)'
          % (cc_h.get(fprf), cc_twin.get(fprf)))
    vd = tempfile.mkdtemp(prefix='qreadrole_static_')
    vp = os.path.join(vd, 'v.db')
    vc = sqlite3.connect(vp)
    vc.execute('create table icall_target(site integer, target integer, how text)')
    vc.executemany('insert into icall_target values (?,?,?)', [(0x3000, I.GETSTRING, 'bfL'), (0x3000, 0x82847590, 'bfL'), (0x4000, 0x82100000, 'a')])
    vc.commit()
    vc.close()
    old_env = os.environ.get('WWE_QVCALL_DB')
    os.environ['WWE_QVCALL_DB'] = vp
    try:
        st = X.static_sites(I.GETSTRING)
        os.environ['WWE_QVCALL_DB'] = os.path.join(vd, 'none.db')
        st_none = X.static_sites(I.GETSTRING)
    finally:
        if old_env is None:
            os.environ.pop('WWE_QVCALL_DB', None)
        else:
            os.environ['WWE_QVCALL_DB'] = old_env
        shutil.rmtree(vd, ignore_errors=True)
    check(st == {0x3000} and st_none == set(), 'consumers: static_sites = the sites whose icall_target names GetString (a candidate set too), not another target\'s; no table: none (got %s %s)' % (st, st_none))
    check(X.text_ids_of_passed(ok1 + ok1, {21558: 'SEND REVIEW'}) == [(21558, 1, 'SEND REVIEW')] and X.text_ids_of_passed([(5, 0)], {21558: 'x'}) == [], 'text id: a passed value resolves to its text; a value that is no id does not')
    cs = I.classes_of_strings(['enum NonBlockReader::EnReadEndResult __cdecl CMenuLayoutReader::ReadEndProcess(void *,unsigned int)', 'CCharSD::Action 2', 'CCharSD::Action 3', 'no scope here', 'std::vector'])
    check(cs['CMenuLayoutReader'] == 1 and cs['CCharSD'] == 2 and cs['NonBlockReader'] == 1 and 'std' not in cs and len(I.classes_of_strings(['plain text', 'a:b'])) == 0, 'class: Class:: tokens of strings name the class; a string with no :: gives nothing (got %s)' % dict(cs))
    cl = X.classes_of(imms, [(0x82010000, big), (0x82010000, mid), (0x82010000, 0x83000000)], {big, mid}, {0x82010000: 'CCharSD'})
    check(cl == [('CCharSD', 2, 1)], 'class: the vtable of the unit\'s virtuals and of a built vtable gives its class (got %s)' % cl)
    mc = X.merge_classes(cs, cl)
    check(mc[0][0] == 'CCharSD' and '2 strings name it' in mc[0][1] and 'RTTI: 2 virtual functions' in mc[0][1], 'class: string names and RTTI of one class are one row (got %s)' % mc[:1])
    t3 = qreadrole.compose(20, per[20], cites, dict(facts, text_ids=[(21558, 3, 'Community Creations')], classes=mc))
    check('== text ids' in t3 and '21558 x3 "Community Creations"' in t3 and '== classes' in t3 and 'CCharSD: 2 strings name it' in t3 and 'NO text consumer' not in t3, 'sheet: text ids and classes sections')
    check('NO text consumer was found' in qreadrole.compose(20, per[20], cites, dict(facts, text_ids=[(21558, 3, 'x')], text_chance=True)), 'sheet: the chance fallback says so')
    check('== text ids' not in text and '== classes' not in text, 'sheet: no text ids / classes sections when there are none')
    # S111 PIPELINE --ready: a big unit with one part still unread is not picked; once its last part is read (func-read) it is
    big_units = [20, 23]
    r0 = qreadrole.ready_units(big_units, notes_u=set(), deep_u=set(), tool_u=set(), func_u=set())
    check(qreadrole.select_units(per, nf, ready=r0) == [], 'ready: no big unit is read in code yet: none is picked (got %s)' % qreadrole.select_units(per, nf, ready=r0))
    r1 = qreadrole.ready_units(big_units, notes_u=set(), deep_u={23}, tool_u=set(), func_u=set())
    check(qreadrole.select_units(per, nf, ready=r1) == [23], 'ready: 20 has a part unread (not in func-read): only 23 is picked')
    r2 = qreadrole.ready_units(big_units, notes_u=set(), deep_u={23}, tool_u=set(), func_u={20})
    check(qreadrole.select_units(per, nf, ready=r2) == [20, 23], 'ready: when the last part of 20 is read (func-read) it is picked too')
    check(qreadrole.select_units(per, nf, ready=r2, skip={20}) == [23], 'skip: a unit whose role sheet is issued and unanswered is left out')
    # S112 PILOTGATE: --changed. The hash is of the FACT sections: a stored reading (and what it cites) does not change it, a new fact line does
    import qreadchanged as CH
    named = dict(facts, named_builds=[(0x82000100, 0x82000200, 'OptionsPage', 1)])
    h0 = CH.facts_hash(qreadrole.compose(20, per[20], cites, facts))
    h_reads = CH.facts_hash(qreadrole.compose(20, per[20][:3], {parts[0]: {0x82000000}}, facts))
    h_unseen = CH.facts_hash(qreadrole.compose(20, per[20], cites, dict(facts, unseen=[(big, 400, 'CCharSD::Update', ['name: sub_82000000'], ['hello'])], n_unseen_left=0)))
    h_named = CH.facts_hash(qreadrole.compose(20, per[20], cites, named))
    check(h0 == h_reads and h0 == h_unseen, 'changed: fewer readings, other citations and a not-seen section leave the facts hash as it was')
    check(h0 != h_named and 'constructed by name' in qreadrole.compose(20, per[20], cites, named), 'changed: a sheet that gained a `constructed by name` line has another facts hash')
    h_cp = CH.facts_hash(qreadrole.compose(20, per[20], cites, dict(facts, callers=['unit 9 [p] "a newer purpose of the caller": f calls g x2'])))
    h_cf = CH.facts_hash(qreadrole.compose(20, per[20], cites, dict(facts, callers=['unit 9 [p] "x": f calls h x2'])))
    check(h0 == h_cp and h0 != h_cf, 'changed: the caller unit\'s stored purpose (a reading) does not change the hash; the call it makes does')
    check(qreadrole.BUDGET == 60_000, 'budget: role batches are 60 KB (a low-effort reader reads one whole)')
    issued_rows = {22: [('2026-11-29 09:00:00', 'oldhash'), ('2026-11-29 12:00:00', 'newerhash')], 23: [('2026-11-29 09:00:00', None)]}
    check(CH.is_unchanged('oldhash', issued_rows[22], '2026-11-29 11:00:00') and not CH.is_unchanged('x', issued_rows[22], '2026-11-29 11:00:00'),
          'changed: the hash recorded for the sheet issued before the role reading is the one compared (not a later sheet\'s)')
    check(not CH.is_unchanged('oldhash', issued_rows[23], '2026-11-29 11:00:00') and not CH.is_unchanged('oldhash', None, '2026-11-29 11:00:00') and not CH.is_unchanged('oldhash', issued_rows[22], None),
          'changed: a unit never issued with a hash counts as changed (once)')
    check(CH.role_when(per[22]) == '2026-11-29 11:00:00' and CH.role_when(per[5]) is None, 'changed: role_when is the newest role reading time')
    n3 = qreadrole.record([22], os.path.join(tmp, 'sheets2'), {22: 3}, db=db, when='2026-11-29 11:00:00', hashes={22: h0})
    c3 = qread.open_ro(db)
    rec3 = CH.recorded(c3)
    c3.close()
    check(n3 == 1 and ('2026-11-29 11:00:00', h0) in rec3.get(22, []) and all(h is None for _a, h in rec3.get(20, [])), 'changed: record stores the facts hash with the issued row (rows recorded without one read as None)')
    # backfill: a planted row + its file is hashed (same as composing it); a missing file and a file rewritten after the row stay unhashed
    sd = os.path.join(tmp, 'bf')
    os.makedirs(sd)
    sheet_txt = qreadrole.compose(20, per[20], cites, facts)
    for u in (41, 42):
        with open(os.path.join(sd, '%d.txt' % u), 'w', encoding='utf-8', newline='') as fh:
            fh.write(sheet_txt)
    old = time.time() - 3600
    os.utime(os.path.join(sd, '41.txt'), (old, old))            # written an hour before its row
    qreadrole.record([41, 42, 43], sd, {}, db=db, when=time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(old + 600)))       # 42: file newer than the row; 43: no file
    got = qreadrole.backfill_hash(db)
    c4 = qread.open_ro(db)
    rec4 = CH.recorded(c4)
    c4.close()
    hs = {u: [h for _a, h in rec4.get(u, [])] for u in (41, 42, 43)}
    check(got[0] >= 1 and hs[41] == [h0] and hs[42] == [None] and hs[43] == [None], 'backfill: a planted row + file is hashed (as compose gives); a rewritten file and a missing file stay unhashed (got %s %s)' % (got, hs))
    check(CH.tokens_avoided(10, 3600) == 10000, 'changed: tokens avoided = unchanged units x mean sheet bytes / 3.6')
    c.close()
    print('%d failed' % len(fails) if fails else 'all ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
