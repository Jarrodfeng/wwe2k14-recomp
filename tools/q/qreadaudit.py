r"""qreadaudit (S112 lane AUDITFEED; Jarrod, 2026-11-29: "If it's small, definitely build it, like me some structural fixes"): a blind audit repairs the units it grades.

A blind auditor reads a unit cold and grades its stored role RIGHT / PARTLY / WRONG, with a note and (in the *mine.json files) its own reading. A PARTLY / WRONG grade
used to be counted for the bar and thrown away. Now it is stored and fed back to the next role reader:

    py tools/q/q.py read audit-notes --import GRADES_FILE [GRADES_FILE ..] [--source NAME] [--db PATH]
    py tools/q/q.py read audit-notes [UNIT] [--db PATH]            list the notes (open / answered)

  import     reads a grades file in any of today's shapes: out\readaudit\grades_*.json  [{id, unit, grade, better, why}] and *.pilot_grades.json / *.final_grades.json
             [{unit, grade, note}]; an entry without a unit (flow_grades: a function) is skipped. For every PARTLY / WRONG unit ONE row of table audit_note in the READ
             STORE (read.s2.db: it survives the end-of-session tidy): unit, grade, note, the auditor's blind reading ("mine": found in the *mine*.json beside the grades file:
             [{id, unit, mine, evidence}] or {unit: text}; the file whose name matches, else the one whose (id, unit) pairs match), the grades file name (source), the time.
             Idempotent per (unit, source). RIGHT stores nothing (and answers the unit's older notes: see below).
  sheet      qreadrole.compose prints `== audit correction` for the unit's OPEN notes and line 1 asks the reader to check it against the code facts and correct the role
             where it holds. The section is part of the sheet facts, so qreadchanged.facts_hash changes and `--changed` re-picks the unit by itself. The hash keeps only the
             note IDS of the section (header `(notes 5,7 ...)`), not its text: a note answered later leaves the same hash, so the unit is not re-read a second time.
  answered   a note is OPEN until a role reading stored AFTER it (and answering a sheet issued after it: role_issued) exists: then answered_by = that role reading's id
             (written by sweep, which `q read store` runs after a role batch; read before it is written, answered() computes the same). A RIGHT grade by a later audit
             answers the unit's older notes too when such a role reading exists. An answered note is not shown again (the sheet keeps one line naming it).
"""
import glob
import json
import os
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qreadbest  # noqa: E402

TABLE = ('create table if not exists audit_note(id integer primary key, unit_id integer, grade text, note text, mine text, source text, when_ text, answered_by integer);'
         'create unique index if not exists audit_note_us on audit_note(unit_id, source);')
ASK = (' An `audit correction` below is an independent blind reading: check it against the code facts on this sheet and correct the role where it holds.')
NOTE_IDS = re.compile(r'notes (\d+(?:,\d+)*)')
MAXTXT = 700


def _one(s):
    return re.sub(r'\s+', ' ', str(s or '')).strip()


def ensure(c):
    c.executescript(TABLE)


# ---------------------------------------------------------------- reading a grades file
def _load(path):
    with open(path, 'rb') as f:
        return json.loads(f.read().decode('utf-8'))


def mine_files(grades_path):
    """the candidate blind-reading files beside a grades file, best name match first: [(path, {unit: [(id or None, text)]})]"""
    d = os.path.dirname(os.path.abspath(grades_path))
    stem = re.sub(r'(\.pilot_grades|\.final_grades|_grades)?\.json$', '', os.path.basename(grades_path))
    out = []
    for p in sorted(glob.glob(os.path.join(d, '*mine*.json'))):
        try:
            g = _load(p)
        except (OSError, ValueError):
            continue
        m = {}
        if isinstance(g, dict):
            for k, v in g.items():
                if str(k).isdigit():
                    m.setdefault(int(k), []).append((None, v if isinstance(v, str) else (v or {}).get('mine', '')))
        elif isinstance(g, list):
            for x in g:
                if isinstance(x, dict) and 'unit' in x:
                    m.setdefault(int(x['unit']), []).append((x.get('id'), x.get('mine') or x.get('text') or ''))
        pname = os.path.basename(p)
        hint = pname.startswith(stem + '.') or pname.startswith(stem + '_')
        out.append((p, m, hint))
    return out, stem


def pick_mine(grades, cands):
    """-> {unit: mine text} for the grades entries: the best file first (name hint, (id, unit) pairs that agree, units covered), then any file that has the unit"""
    pairs = {(x.get('id'), int(x['unit'])) for x in grades if x.get('id') is not None}
    units = {int(x['unit']) for x in grades}

    def score(c):
        _p, m, hint = c
        agree = sum(1 for u, vs in m.items() for i, _t in vs if (i, u) in pairs)
        return (1 if hint else 0, agree, len(units & set(m)))
    order = sorted(cands, key=score, reverse=True)
    res = {}
    for x in grades:
        u = int(x['unit'])
        for _p, m, _h in order:
            if u in m:
                vs = m[u]
                hit = [t for i, t in vs if x.get('id') is not None and i == x.get('id')]
                res[u] = _one((hit or [vs[0][1]])[0])
                break
    return res


def parse_grades(path):
    """-> (entries [{unit, grade, note}], skipped): every entry with a unit and a grade; the note is `why` or `note`"""
    g = _load(path)
    if isinstance(g, dict):
        g = [{'unit': k, **(v if isinstance(v, dict) else {'grade': v})} for k, v in g.items()]
    out, skipped = [], 0
    for x in g if isinstance(g, list) else []:
        try:
            u = int(x['unit'])
        except (KeyError, TypeError, ValueError):
            skipped += 1
            continue
        out.append({'unit': u, 'id': x.get('id'), 'grade': str(x.get('grade', '')).strip().upper(), 'note': _one(x.get('why') or x.get('note') or x.get('better') or '')})
    return out, skipped


def import_file(path, source=None, db=None, when=None):
    """store the PARTLY / WRONG grades of one grades file -> dict(n, new, have, right, skipped, source); idempotent per (unit, source)"""
    import qreadissued
    ents, skipped = parse_grades(path)
    source = source or os.path.basename(path)
    bad = [x for x in ents if x['grade'].startswith(('PARTLY', 'WRONG'))]
    mines = {}
    if bad:
        cands, _stem = mine_files(path)
        mines = pick_mine(bad, cands)
    now = when or time.strftime('%Y-%m-%d %H:%M:%S')
    c = qreadissued._connect(db)
    new = have = 0
    try:
        ensure(c)
        c.execute('begin immediate')
        for x in bad:
            if c.execute('select 1 from audit_note where unit_id=? and source=?', (x['unit'], source)).fetchone():
                have += 1
                continue
            c.execute('insert into audit_note(unit_id, grade, note, mine, source, when_) values (?,?,?,?,?,?)',
                      (x['unit'], 'WRONG' if x['grade'].startswith('WRONG') else 'PARTLY', x['note'], mines.get(x['unit'], ''), source, now))
            new += 1
        c.commit()
        for x in ents:
            if x['grade'].startswith('RIGHT'):
                answer_right(c, x['unit'])
        sweep(c)
    finally:
        c.close()
    return {'n': len(ents), 'new': new, 'have': have, 'right': sum(1 for x in ents if x['grade'].startswith('RIGHT')), 'skipped': skipped, 'source': source}


# ---------------------------------------------------------------- answered
def _roles_after(c, uid, when):
    out = []
    for rid, w, batch, verdict in c.execute('select id, when_, batch, verdict from unit_read where unit_id=?', (uid,)):
        r = {'batch': batch, 'verdict': verdict}
        if qreadbest.is_role(r) and verdict != 'refuted' and (w or '') > when:
            out.append((w or '', rid))
    return sorted(out)


def _sheets(c, uid, when):
    try:
        return [a for (a,) in c.execute("select issued_at from role_issued where unit_id=? and kind='role' and issued_at>=?", (uid, when))]
    except sqlite3.OperationalError:
        return []


def answered(c, uid, when):
    """the id of the first role reading stored after the note (time `when`) that answers a role sheet issued at or after it, or None"""
    sheets = _sheets(c, uid, when)
    for w, rid in _roles_after(c, uid, when):
        if any(s <= w for s in sheets):
            return rid
    return None


def answer_right(c, uid):
    """a RIGHT grade: the unit's open notes are answered by its newest role reading stored after them (none: they stay open)"""
    for nid, w in c.execute('select id, when_ from audit_note where unit_id=? and answered_by is null', (uid,)).fetchall():
        rs = _roles_after(c, uid, w)
        if rs:
            c.execute('update audit_note set answered_by=? where id=?', (rs[-1][1], nid))
    c.commit()


def sweep(c):
    """write answered_by on every open note a role reading has answered since -> how many"""
    n = 0
    for nid, u, w in c.execute('select id, unit_id, when_ from audit_note where answered_by is null').fetchall():
        a = answered(c, u, w)
        if a is not None:
            c.execute('update audit_note set answered_by=? where id=?', (a, nid))
            n += 1
    c.commit()
    return n


def sweep_db(db=None):
    import qreadissued
    c = qreadissued._connect(db)
    try:
        ensure(c)
        return sweep(c)
    finally:
        c.close()


def notes(c, uid=None):
    """[dict(id, unit, grade, note, mine, source, when, answered_by)] of the unit (all units: None); answered_by as stored, else as answered() computes it now; [] when there is no table"""
    try:
        rows = c.execute('select id, unit_id, grade, note, mine, source, when_, answered_by from audit_note%s order by unit_id, id' % ('' if uid is None else ' where unit_id=%d' % uid)).fetchall()
    except sqlite3.OperationalError:
        return []
    out = []
    for nid, u, g, n, m, s, w, a in rows:
        out.append({'id': nid, 'unit': u, 'grade': g, 'note': n, 'mine': m, 'source': s, 'when': w, 'answered_by': a if a is not None else answered(c, u, w or '')})
    return out


# ---------------------------------------------------------------- the sheet
def sheet_notes(c, uid):
    """-> (open notes, answered notes) of the unit, for qreadrole.compose"""
    ns = notes(c, uid)
    return [n for n in ns if n['answered_by'] is None], [n for n in ns if n['answered_by'] is not None]


def section_lines(audit):
    """the `== audit correction` section: the open notes in full, an answered note as one line; [] when the unit has no note at all. The header carries the ids (qreadchanged.facts_hash keeps those)"""
    if not audit:
        return []
    opn, ans = audit
    if not opn and not ans:
        return []
    ids = ','.join(str(n['id']) for n in sorted(opn + ans, key=lambda n: n['id']))
    if not opn:
        return ['== audit correction: none open (notes %s; answered by role reading %s)' % (ids, ','.join(str(n['answered_by']) for n in ans))]
    out = ['== audit correction (notes %s; a blind audit of this unit graded the stored role)' % ids]
    for n in opn:
        out.append('  [note %d] a blind auditor graded the stored role %s: %s; its own reading: %s' % (n['id'], n['grade'], _one(n['note'])[:MAXTXT], _one(n['mine'])[:MAXTXT] or '(not kept)'))
    for n in ans:
        out.append('  [note %d] answered by role reading %s (not repeated)' % (n['id'], n['answered_by']))
    return out


def hash_header(ln):
    """the facts_hash form of the section header: the note ids only (a note answered later must not change the hash)"""
    m = NOTE_IDS.search(ln)
    return '== audit notes ' + (m.group(1) if m else '')


# ---------------------------------------------------------------- the verb
def main(rest):
    import qread

    def opt(flag, default=None):
        return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else default
    db = opt('--db')
    if '--import' in rest:
        files, i = [], rest.index('--import') + 1
        while i < len(rest) and not rest[i].startswith('--'):
            files.append(rest[i])
            i += 1
        if not files:
            raise qread.ReadError('q read audit-notes --import GRADES_FILE [GRADES_FILE ..] [--source NAME] [--db PATH]')
        tot = 0
        for p in files:
            r = import_file(p, opt('--source') if len(files) == 1 else None, db)
            tot += r['new']
            print('%s: %d graded, %d PARTLY / WRONG stored (%d new, %d already there), %d RIGHT (nothing stored), %d without a unit skipped' % (r['source'], r['n'], r['new'] + r['have'], r['new'], r['have'], r['right'], r['skipped']))
        print('audit-notes: %d files, %d new notes' % (len(files), tot))
        return 0
    c = qread.open_ro(db)
    if c is None:
        print('audit-notes: no read store')
        return 0
    pos = [x for i, x in enumerate(rest) if not x.startswith('--') and (i == 0 or not rest[i - 1].startswith('--'))]
    try:
        ns = notes(c, int(pos[0]) if pos else None)
    finally:
        c.close()
    for n in ns:
        print('note %d unit %d %s [%s %s] %s | mine: %s | %s' % (n['id'], n['unit'], n['grade'], n['source'], n['when'], _one(n['note'])[:300], _one(n['mine'])[:300] or '(not kept)',
                                                              'answered by role reading %s' % n['answered_by'] if n['answered_by'] is not None else 'OPEN'))
    print('audit-notes: %d notes (%d open)' % (len(ns), sum(1 for n in ns if n['answered_by'] is None)))
    return 0
