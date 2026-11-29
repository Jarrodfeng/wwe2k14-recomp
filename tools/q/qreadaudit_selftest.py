"""Selftest of qreadaudit (S112 lane AUDITFEED): a blind audit's PARTLY / WRONG grade is stored and fed to the next role sheet.

    py -I tools/q/qreadaudit_selftest.py

Planted rows in a temp read store (never the real one, no index):
  import    a grades file [{id, unit, grade, better, why}] with a PARTLY, a WRONG and a RIGHT: two audit_note rows, the RIGHT stores nothing, the blind reading comes from the
            *mine.json beside it; importing again adds nothing; the [{unit, grade, note}] shape and an entry without a unit work too.
  sheet     compose prints `== audit correction` (grade, note, the auditor's reading) and line 1 asks for the check; a unit without a note has neither.
  hash      qreadchanged.facts_hash differs with the section (so `--changed` re-picks the unit) and is the same before and after the note is answered.
  answered  a role reading before the note, or after it with no sheet issued since, leaves the note open; a role sheet issued after the note and a role reading stored after
            that sheet answers it (sweep writes answered_by = that reading's id) and the next sheet no longer shows it; a RIGHT grade of a later audit answers it too.
  verdict   pilot_gate.verdict_from_grades / final_verdict import their grades file.
Every twin fails on the code before AUDITFEED: qreadaudit does not exist.
"""
import json
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'harness'))
import qread  # noqa: E402
import qreadaudit  # noqa: E402
import qreadchanged  # noqa: E402
import qreadrole  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


def add(c, unit, batch, when, purpose, conf='medium'):
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun,verdict) values (?,?,?,?,?,?,?,?,?,?,?,?)',
              (unit, purpose, conf, 'because', 'nothing', 0, batch, 'opus-low', when, '', '', None))
    return c.execute('select max(id) from unit_read').fetchone()[0]


def wr(path, obj):
    with open(path, 'w', encoding='utf-8') as f:
        json.dump(obj, f)


def sheet(c, uid, rows):
    facts = {'nf': 1, 'pages': [], 'system': '', 'table': [(0x82000000, 10, 'logic')], 'labels': {}, 'gpu_head': None, 'gpu': {}, 'strings': ['s'], 'n_strings': 1, 'callers': [], 'n_callers': 0,
             'audit': qreadaudit.sheet_notes(c, uid)}
    return qreadrole.compose(uid, rows, {}, facts)


def main():
    tmp = tempfile.mkdtemp()
    db = os.path.join(tmp, 'read.s2.db')
    c = qread.open_rw(db)
    for u in (20, 21, 22):
        add(c, u, 'part_0', '2026-11-29 10:00:00', 'part of %d' % u)
        add(c, u, 'part_1', '2026-11-29 10:01:00', 'part b of %d' % u)
    add(c, 20, 'role_01', '2026-11-29 11:00:00', 'a widget (old role)')
    c.commit()

    gp = os.path.join(tmp, 'grades_X.json')
    wr(gp, [{'id': 1, 'unit': 20, 'grade': 'PARTLY', 'better': 'yes', 'why': 'leaves out the slot layout sub_82B0C268'},
            {'id': 2, 'unit': 21, 'grade': 'WRONG', 'better': 'yes', 'why': 'resolves nothing, it adjusts settings'},
            {'id': 3, 'unit': 22, 'grade': 'RIGHT', 'better': 'no', 'why': 'fine'}])
    wr(os.path.join(tmp, 'x_mine.json'), [{'id': 1, 'unit': 20, 'mine': 'MY READING of twenty', 'evidence': 'e'}, {'id': 2, 'unit': 21, 'mine': 'MY READING of twenty-one', 'evidence': 'e'},
                                          {'id': 3, 'unit': 22, 'mine': 'unused', 'evidence': 'e'}])
    r = qreadaudit.import_file(gp, db=db, when='2026-11-29 12:00:00')
    c2 = qread.open_ro(db)
    ns = qreadaudit.notes(c2)
    check(r['new'] == 2 and r['right'] == 1 and len(ns) == 2 and {n['unit'] for n in ns} == {20, 21}, 'import: PARTLY and WRONG are stored, RIGHT stores nothing (got %s)' % r)
    check(ns[0]['mine'] == 'MY READING of twenty' and ns[0]['source'] == 'grades_X.json' and ns[0]['grade'] == 'PARTLY' and 'slot layout' in ns[0]['note'], 'import: the note, the blind reading and the source file name are kept')
    check(qreadaudit.import_file(gp, db=db, when='2026-11-29 12:05:00')['new'] == 0 and len(qreadaudit.notes(qread.open_ro(db))) == 2, 'import: idempotent per (unit, source)')
    gp2 = os.path.join(tmp, 'rl01.pilot_grades.json')
    wr(gp2, [{'unit': 22, 'grade': 'PARTLY', 'note': 'pilot note'}, {'func': 'sub_1', 'grade': 'PARTLY'}])
    wr(os.path.join(tmp, 'rl01.mine.json'), {'22': 'pilot mine'})
    r2 = qreadaudit.import_file(gp2, db=db, when='2026-11-29 12:10:00')
    n22 = qreadaudit.notes(qread.open_ro(db), 22)
    check(r2['new'] == 1 and r2['skipped'] == 1 and n22[0]['mine'] == 'pilot mine' and n22[0]['note'] == 'pilot note', 'import: the {unit, grade, note} shape, {unit: text} blind readings, an entry without a unit skipped')

    # the sheet
    c3 = qread.open_ro(db)
    rows = [dict(r, when_=r.get('when_')) for r in qreadrole.qreadbest.rows(c3, 20)]
    with_note = sheet(c3, 20, rows)
    lines = with_note.split('\n')
    check('== audit correction' in with_note and 'a blind auditor graded the stored role PARTLY: leaves out the slot layout sub_82B0C268; its own reading: MY READING of twenty' in with_note,
          'sheet: `== audit correction` carries the grade, the note and the auditor\'s reading')
    check('an independent blind reading: check it against the code facts on this sheet and correct the role where it holds' in lines[0], 'sheet: line 1 gains the instruction')
    plain = qreadrole.compose(20, rows, {}, {'nf': 1, 'pages': [], 'system': '', 'table': [(0x82000000, 10, 'logic')], 'labels': {}, 'gpu_head': None, 'gpu': {}, 'strings': ['s'], 'n_strings': 1, 'callers': [], 'n_callers': 0})
    check('audit correction' not in plain and 'independent blind reading' not in plain.split('\n')[0], 'sheet: a unit without a note has no section and the old line 1')
    check(qreadchanged.facts_hash(with_note) != qreadchanged.facts_hash(plain), 'hash: the sheet facts hash includes the section, so --changed picks the unit up')

    # answered
    w = qreadaudit.notes(c3, 20)[0]['when']
    check(qreadaudit.answered(c3, 20, w) is None, 'answered: the old role reading (before the note) does not answer it')
    c = qread.open_rw(db)
    add(c, 20, 'role_02', '2026-11-29 12:30:00', 'a role read without the sheet', 'high')
    c.commit()
    check(qreadaudit.answered(c, 20, w) is None and qreadaudit.sweep(c) == 0, 'answered: a role reading after the note with no sheet issued since does not answer it')
    qreadrole.record([20], os.path.join(tmp, 'sheets'), {20: 2}, db=db, when='2026-11-29 12:40:00')
    rid = add(c, 20, 'role_03', '2026-11-29 12:50:00', 'the Match Up help bar and its slot layout', 'high')
    c.commit()
    h_open = qreadchanged.facts_hash(with_note)
    check(qreadaudit.sweep(c) == 1, 'answered: a role reading stored after a sheet issued after the note answers it (sweep)')
    check(c.execute('select answered_by from audit_note where unit_id=20').fetchone()[0] == rid, 'answered: answered_by is that role reading\'s id')
    c.close()
    c4 = qread.open_ro(db)
    rows = [dict(r) for r in qreadrole.qreadbest.rows(c4, 20)]
    after = sheet(c4, 20, rows)
    check('a blind auditor graded' not in after and 'MY READING' not in after and 'independent blind reading' not in after.split('\n')[0] and 'answered by role reading %d' % rid in after,
          'answered: the next sheet no longer shows the correction')
    check(qreadchanged.facts_hash(after) == h_open, 'hash: answering the note leaves the facts hash as it was (no second re-read)')
    check(qreadaudit.notes(c4, 21)[0]['answered_by'] is None, 'answered: another unit\'s note stays open')

    # a RIGHT grade of a later audit answers a note when a role reading came after it
    c = qread.open_rw(db)
    add(c, 21, 'role_09', '2026-11-29 13:00:00', 'role of 21 after the note', 'high')
    c.commit()
    c.close()
    gp3 = os.path.join(tmp, 'grades_Y.json')
    wr(gp3, [{'id': 1, 'unit': 21, 'grade': 'RIGHT', 'better': 'no', 'why': 'ok now'}])
    r3 = qreadaudit.import_file(gp3, db=db, when='2026-11-29 14:00:00')
    n21 = qreadaudit.notes(qread.open_ro(db), 21)
    check(r3['new'] == 0 and len(n21) == 1 and n21[0]['answered_by'] is not None, 'answered: a later audit grading the unit RIGHT answers its note (a role reading came after it)')

    # pilot-verdict / final-verdict import
    import pilot_gate
    pdir = os.path.join(tmp, 'pilot')
    os.makedirs(pdir)
    wr(os.path.join(pdir, 'rl77.pilot_blind.json'), {'units': [30, 31]})
    wr(os.path.join(pdir, 'menus.final_blind.json'), {'units': [32]})
    gp4 = os.path.join(pdir, 'rl77.pilot_grades.json')
    wr(gp4, [{'unit': 30, 'grade': 'PARTLY', 'note': 'pv note'}, {'unit': 31, 'grade': 'RIGHT', 'note': 'ok'}])
    wr(os.path.join(pdir, 'rl77.mine.json'), {'30': 'pv mine'})
    msgs = []
    pilot_gate.verdict_from_grades('rl77', gp4, pdir, out=msgs.append, audit_db=db)
    n30 = qreadaudit.notes(qread.open_ro(db), 30)
    check(len(n30) == 1 and n30[0]['mine'] == 'pv mine' and n30[0]['source'] == 'rl77.pilot_grades.json' and any('audit-notes: 1 PARTLY / WRONG' in m for m in msgs), 'verdict: pilot-verdict imports its grades file')
    gp5 = os.path.join(pdir, 'menus.final_grades.json')
    wr(gp5, [{'unit': 32, 'grade': 'WRONG', 'note': 'fv note'}])
    pilot_gate.final_verdict('menus', gp5, pdir, out=msgs.append, audit_db=db)
    check(len(qreadaudit.notes(qread.open_ro(db), 32)) == 1, 'verdict: final-verdict imports its grades file')
    print('FAILED %d' % len(fails) if fails else 'all ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
