"""Selftest of qreadbest (S111 lane READBEST): which stored reading a map uses, the sheet of an already-read unit, the `system:` parser, the store warning.

    py -I tools/q/qreadbest_selftest.py

Planted rows only (a temp store). The sheet part needs the real index and is skipped without one.
"""
import os
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qnames  # noqa: E402
import qread  # noqa: E402
import qreadbest  # noqa: E402
import qreadsys  # noqa: E402
import qreadverify  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


def add(c, unit, conf, model, batch, when, system='', purpose=None, verdict=None):
    c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun,verdict) values (?,?,?,?,?,?,?,?,?,?,?,?)',
              (unit, purpose or 'purpose of %s %s' % (batch, conf), conf, 'because %s' % batch, 'miss', 0, batch, model, when, system, '', verdict))
    return c.execute('select max(id) from unit_read').fetchone()[0]


def newest_key(r):
    """the OLD rule (a twin that must fail): the newest reading wins"""
    return (r.get('when_') or '', r.get('id') or 0)


def planted(db):
    c = qread.open_rw(db)
    ids = {}
    # unit 14558: the incident. An older high opus reading (no system), a newer low sonnet re-read.
    ids['hi'] = add(c, 14558, 'high', 'opus-5.5', 'R100_B2', '2026-11-28 21:40:05', purpose='Appends the op-41 record')
    ids['lo'] = add(c, 14558, 'low', 'sonnet-5.5', 'reread_03', '2026-11-28 22:03:02', system='render100_draw_record', purpose='Unnamed appender')
    # unit 2: same confidence, the stronger model wins even when older; unit 3: a confirmed low beats an unconfirmed high; unit 4: refuted loses
    ids['op'] = add(c, 2, 'medium', 'opus-low', 'a', '2026-11-20 00:00:00')
    ids['so'] = add(c, 2, 'medium', 'sonnet-5.5', 'b', '2026-11-27 00:00:00')
    ids['cf'] = add(c, 3, 'low', 'opus-low', 'a', '2026-11-20 00:00:00', verdict='confirmed')
    ids['uh'] = add(c, 3, 'high', 'opus-low', 'b', '2026-11-21 00:00:00')
    ids['rf'] = add(c, 4, 'high', 'opus-low', 'a', '2026-11-20 00:00:00', verdict='refuted')
    ids['rm'] = add(c, 4, 'medium', 'sonnet-5.5', 'b', '2026-11-21 00:00:00')
    ids['corr'] = add(c, 5, 'low', 'opus-low', 'refutation_1', '2026-11-22 00:00:00')       # a correction batch beats an older high reading
    ids['old5'] = add(c, 5, 'high', 'opus-low', 'x', '2026-11-20 00:00:00')
    # unit 6: equal in everything but time: the newest; unit 7: a re-read of equal confidence supplies the system the stronger model left out
    ids['n1'] = add(c, 6, 'medium', 'sonnet-5.5', 'a', '2026-11-20 00:00:00')
    ids['n2'] = add(c, 6, 'medium', 'sonnet-5.5', 'b', '2026-11-21 00:00:00')
    ids['s1'] = add(c, 7, 'high', 'opus-5.5', 'a', '2026-11-20 00:00:00')
    ids['s2'] = add(c, 7, 'high', 'sonnet-5.5', 'b', '2026-11-21 00:00:00', system='ui')
    c.commit()
    c.close()
    return ids


ANSWER = ('## a\nunit: 9, r, 3 funcs\npurpose: P one. | confidence: low | because: x\nsystem: render100_draw_record\nfun: none\nmissing: x\nlisting needed: no\n'
          '## b\nunit: 10, r, 3 funcs\npurpose: P two. | confidence: medium | because: x\nsystem: render100_shaders_materials (the shader cluster)\nmissing: x\nlisting needed: no\n'
          '## c\nunit: 11, r, 3 funcs\npurpose: P three. | confidence: medium | because: x\nsystem: create_entrance\nmissing: x\nlisting needed: no\n'
          '## d\nunit: 12, r, 3 funcs\npurpose: P four. | confidence: medium | because: x\nsystem: it depends on the callers\nmissing: x\nlisting needed: no\n'
          '## e\nunit: 13, r, 3 funcs\npurpose: P five. | confidence: medium | because: x\nsystem: Engine (math)\nmissing: x\nlisting needed: no\n')


def main():
    tmp = tempfile.mkdtemp(prefix='qreadbest_t')
    db = os.path.join(tmp, 'read.s2.db')
    ids = planted(db)
    c = qread.open_ro(db)
    best = qreadbest.best_ids(c)

    def want(u, k):
        return best.get(u) == ids[k]
    check(want(14558, 'hi'), 'the incident: an older high opus reading beats the newer low sonnet re-read (best id %s)' % best.get(14558))
    check(want(2, 'op'), 'same confidence: the stronger model wins over the newer weaker one')
    check(want(3, 'cf'), 'a probe-confirmed low reading beats an unconfirmed high one')
    check(want(4, 'rm'), 'a reading a probe REFUTED loses to a medium one')
    check(want(5, 'corr'), 'a correction / refutation batch wins over an older high reading')
    check(want(6, 'n2'), 'everything else equal: the newest')
    b7 = qreadbest.best_row(c, 7)
    check(b7['id'] == ids['s1'] and b7['system'] == 'ui' and b7['system_from'] == ids['s2'],
          'system: the best reading states none, an equally confident reading supplies it (%s from %s)' % (b7['system'], b7['system_from']))
    b14 = qreadbest.best_row(c, 14558)
    check(b14['system'] == '' and b14['system_from'] is None, 'system: a LOWER reading\'s system is never borrowed (14558 stays not stated)')
    # twin: the old newest-wins rule picks the wrong reading on this very data; the checks above fail under it
    real = qreadbest.rank_key
    qreadbest.rank_key = newest_key
    try:
        tw = qreadbest.best_ids(c)
    finally:
        qreadbest.rank_key = real
    check(tw.get(14558) == ids['lo'] and tw.get(14558) != best.get(14558) and tw.get(2) == ids['so'] and tw.get(3) == ids['uh'],
          'twin: a newest-wins pick chooses the weak rows (it FAILS the checks above)')

    # every reader goes through the one function
    lat = qreadsys.latest_units(c)
    check(lat[14558]['confidence'] == 'high' and lat[14558]['purpose'].startswith('Appends'), 'qreadsys.latest_units (bundles, page members, coverage, qclaimview) = the best')
    ua = qread.unit_answer(14558, db)
    check(ua['confidence'] == 'high' and qread.read_line(14558, db).startswith('read: Appends the op-41 record (high, opus-5.5, R100_B2)'), 'qread.unit_answer / read_line = the best')
    out = []
    qread.show(14558, db, out.append)
    check(out[0].endswith('[BEST: the reading maps use]') and 'R100_B2' in out[0] and 'reread_03' in [x for x in out if x.startswith('unit 14558')][1],
          'q read show lists the best reading first and marks it (%s)' % out[0])
    check(qreadverify.unit_verdict(14558, db) is None, 'unit_verdict reads the best reading')
    n, bad = qreadverify.add_rows([(0, 'unit', '14558', 'confirmed', 'docs/x.md', 'holds')], db, _Chk(), _root(tmp))
    r = sqlite3.connect(db).execute('select id from unit_read where verdict=? and unit_id=14558', ('confirmed',)).fetchall()
    check(n == 1 and r == [(ids['hi'],)], 'a verdict lands on the best reading, not the newest (%s %s)' % (n, bad))
    c.close()
    st = []
    qread.stats(db, units=_Units(), out=st.append)
    check(any(x.startswith('units per system') and 'render100' not in x for x in st) and any('units read: ' in x for x in st), 'stats runs over the best readings')

    # sheet_lines: the best in full, the others summarised (no index needed)
    c = qread.open_ro(db)
    sl = qreadbest.sheet_lines(c, 14558)
    check(sl[0].startswith('read: Appends the op-41 record (high, opus-5.5, R100_B2)'), 'sheet_lines: the best first')
    check(any(x.startswith('  system: (not stated)') and 'because: because R100_B2' in x for x in sl) and any(x.startswith('  also read: Unnamed appender (low, sonnet-5.5, reread_03)') for x in sl),
          'sheet_lines: the best in full (system, because), the weaker one summarised (%s)' % sl)
    check(qreadbest.sheet_lines(c, 99999) == [], 'a unit never read has no stored lines: a fresh reader still reads blind')
    c.close()

    # the real sheet of an already-read unit (needs the index)
    if not os.path.exists(qnames.INDEX_DB):
        print('SKIP  real-index part (no index)')
    else:
        import qsheet
        sdb = os.path.join(tmp, 'sheet.s2.db')
        w = qread.open_rw(sdb)
        add(w, 4623, 'high', 'opus-5.5', 'R100_B2', '2026-11-28 21:40:05', purpose='Audience factory, high')
        add(w, 4623, 'low', 'sonnet-5.5', 'reread_03', '2026-11-28 22:03:02', purpose='Something low')
        w.commit()
        w.close()
        old = qread.READ_DB
        qread.READ_DB = sdb
        try:
            txt = qsheet.build(qsheet.Ctx(), 4623, earlier=False)[0]
        finally:
            qread.READ_DB = old
        lines = txt.splitlines()
        check(any(x.startswith('read: Audience factory, high (high, opus-5.5, R100_B2)') for x in lines) and any(x.startswith('  also read: Something low') for x in lines),
              'a reread sheet (earlier=False) of a read unit carries its read: lines: the best in full, the other summarised')
        check('[r:' not in txt, 'the reader sheet still shows no proposed name')

    # the `system:` parser and the sheet's answer template
    blocks, _p, sk = qread.parse_answer(ANSWER)
    sy = {b['unit_id']: b['system'] for b in blocks}
    check(sy[9] == 'render100_draw_record' and sy[10] == 'render100_shaders_materials' and sy[11] == 'create_entrance',
          'parser: a RENDER100 / create_* page name is kept as written (%s)' % sy)
    check(sy[12] == '' and sy[13] == 'engine', 'parser: prose is not a system; "Engine (math)" -> engine (%s)' % sy)
    r = qread.store(ANSWER, 'b1', 'sonnet-5.5', db)
    got = dict(sqlite3.connect(db).execute('select unit_id,system from unit_read where batch=?', ('b1',)))
    check(got[9] == 'render100_draw_record' and got[10] == 'render100_shaders_materials', 'a stored answer with a page-name system line stores the system (%s)' % got)
    import re
    w0 = re.match(r'[a-z]+', 'render100_draw_record')
    old_rule = w0.group(0) if w0 and w0.group(0) in qread.SYSTEMS else ''
    check(old_rule == '' and qread.system_word('render100_draw_record') != '',
          'twin: the old whitelist (`[a-z]+` in SYSTEMS) stored nothing for render100_draw_record; the new rule keeps it')

    # the store warns when a block is lower than the unit's best reading
    w14 = qread.store('## z\nunit: 14558\npurpose: weaker | confidence: low | because: b\nmissing: m\nlisting needed: no\n'
                      '## y\nunit: 8\npurpose: first | confidence: low | because: b\nmissing: m\nlisting needed: no\n', 'b2', 'sonnet-5.5', db)
    check(len(w14['weaker']) == 1 and w14['weaker'][0][:3] == (14558, 'low', 'high'), 'store: a block lower than the unit\'s best reading is reported (%s)' % w14['weaker'])
    w15 = qread.store('## z\nunit: 14558\npurpose: same | confidence: high | because: b\nmissing: m\nlisting needed: no\n', 'b3', 'sonnet-5.5', db)
    check(w15['weaker'] == [], 'store: a block as confident as the best reading is not reported')
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


class _Chk:
    def unit_exists(self, u):
        return True

    def func_start(self, a):
        return None


def _root(tmp):
    os.makedirs(os.path.join(tmp, 'docs'), exist_ok=True)
    with open(os.path.join(tmp, 'docs', 'x.md'), 'w') as fh:
        fh.write('probe\n')
    return tmp


class _Units:
    def execute(self, sql):
        return [(14558,), (2,), (3,), (4,), (5,), (6,), (7,)]


if __name__ == '__main__':
    sys.exit(main())
