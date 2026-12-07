"""Selftest of the reach-path line and `q read system NAME --from` (S111 PICKPATH). Temp data only.

    py -I tools/q/qreadfrom_selftest.py

Each check has a planted twin that must FAIL it: the twin is the old behaviour (no via data; the bundle picked by the system field;
no --max cut), run through the same check function.
"""
import os
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadfrom as F  # noqa: E402
import qreadsys  # noqa: E402

fails = []


def check(ok, what):
    print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        fails.append(what)


def main():
    # chain: entries 1 and 7 (units 1, 7); 1 -> 2 -> 3 (units 2, 3); 7 -> 3 also, but 2 comes first in order; 7 -> 8
    uof = {1: 1, 2: 2, 3: 3, 7: 7, 8: 8}
    g = F.make_graph([(1, 2), (2, 3), (7, 8)], uof)
    g.expand = 'none'
    r = F.run(g, [1, 7], 3, 25)

    def path_ok(res):
        if 'via' not in res:
            return False
        ln = {u: F.reached_line(res, uof, u, d) for u, d in res['units']}
        return (ln[1] == 'reached: depth 0 (entry)' and ln[7] == 'reached: depth 0 (entry)'
                and ln[2] == 'reached: depth 1 from sub_00000001 via sub_00000001 (unit 1)'
                and ln[3] == 'reached: depth 2 from sub_00000001 via sub_00000002 (unit 2)'
                and ln[8] == 'reached: depth 1 from sub_00000007 via sub_00000007 (unit 7)')
    check(path_ok(r), 'path line: unit 3 names parent sub_2 and seed sub_1 (the first path), unit 8 names seed sub_7, entries say entry (%s)' %
          [F.reached_line(r, uof, u, d) for u, d in r['units']])
    twin = {k: v for k, v in r.items() if k != 'via'}          # the old result: no path data
    check(not path_ok(twin), 'path check FAILS the planted twin (a result without via)')

    # the sheet text: line 1 kept, the reach line is line 2 (F.with_reached is the function main() writes every sheet through)
    text = '# unit 3  x\ngame names: none\n'

    def sheet_ok(out):
        return (out.split('\n')[0] == '# unit 3  x' and out.split('\n')[1].startswith('reached: depth 2') and out.split('\n')[2] == 'game names: none')
    check(sheet_ok(F.with_reached(text, F.reached_line(r, uof, 3, 2))), 'sheet: line 1 byte-identical, reached line second, the rest follows')
    check(not sheet_ok(text), 'sheet check FAILS the planted twin (the old writer: the sheet as qsheet built it)')

    # a class slot: ctor 2 builds the table of slot 30 (unit 30): via names the ctor as parent
    gc = F.make_graph([(1, 2)], {1: 1, 2: 2, 30: 30})
    gc.expand = 'none'
    gc.cls = {2: [30]}
    rc = F.run(gc, [1], 2, 25)
    check(rc['via'][30] == (2, 1), 'class slot: parent is the ctor sub_2, seed sub_1 (got %s)' % (rc['via'].get(30),))
    # review: the slot unit's parent sub_2 does not CALL it (sub_2 builds the table that holds it, at the same depth): the line says so
    sl = F.reached_line(rc, {1: 1, 2: 2, 30: 30}, 30, 1)
    check(sl == 'reached: depth 1 from sub_00000001 via sub_00000002 (unit 2; class slot: sub_00000002 builds the table that holds it)'
          and F.via_text(rc, 30, 1) == 'depth 1 via sub_00000002 (class slot)' and F.via_text(rc, 2, 1) == 'depth 1 via sub_00000001',
          'class slot: the reached line and the bundle heading say the parent builds a table, not a call (%r)' % sl)

    # middleware: unit 3 is Havok (in the mw set): cut, not listed, not walked through (func 4 behind it); an entry in the set is kept
    gm = F.make_graph([(1, 2), (2, 3), (3, 4)], {1: 1, 2: 2, 3: 3, 4: 4})
    gm.expand = 'none'
    gm.mw = {3}

    def mw_ok(res):
        return 3 not in [u for u, _d in res['units']] and 4 not in res['funcs'] and res.get('middleware') == [3]
    check(mw_ok(F.run(gm, [1], 4, 25)), 'middleware: Havok unit 3 is cut and not walked through, and reported')
    gm.mw = None
    check(not mw_ok(F.run(gm, [1], 4, 25)), 'middleware check FAILS the planted twin (no cut: unit 3 listed)')
    gm.mw = {1}
    check(F.run(gm, [1], 1, 25)['units'][0] == (1, 0), 'middleware: an entry unit is never cut')
    # S115 HAVOKCUT: the middleware set is every unit of a Havok library block (havok_blocks), not a per-unit share of named functions.
    # Address order: 1..5 the game's code, 10..16 the library range, 17 game after it. Evidence as qlib.gather gives it:
    #   1 a game name; 2 labelled Havok by CGameHavokAction strings (game code that drives Havok); 3 no evidence; 4 labelled Havok by a
    #   Havok RTTI slot emitted in a game file; 5 a game name; 10 Havok with its source path; 11 no evidence (a `range` unit); 12 Havok,
    #   1 of its 6 functions named (24795's shape); 13 Havok; 14 a lua binding inside the range; 15 Havok; 16 Havok with a source path;
    #   17 a game name.
    hu = [1, 2, 3, 4, 5, 10, 11, 12, 13, 14, 15, 16, 17]
    per = {u: {'texts': [], 'nstr': 0, 'dbs': []} for u in hu}
    per[1]['texts'] = [('name', 'CMenuFlowBinReader::ReadEndProcess')]
    per[2]['texts'] = [('str', 'CGameHavokAction'), ('str', 'CGameHavokUpdate')]
    per[4]['texts'] = [('rtti', 'hkpRayHitCollector')]
    per[5]['texts'] = [('name', 'CPinfallData::BatPacReaderCallBackParam')]
    per[10]['texts'] = [('str', 'Dynamics\\Inertia\\hkpInertiaTensorComputer.cpp')]
    per[12]['texts'] = [('str', 'hkNativeResource')]
    per[13]['texts'] = [('rtti', 'hkpListShape')]
    per[14]['texts'] = [('game', 'yFrame.SetPadNo')]
    per[15]['texts'] = [('rtti', 'hclSkinOperator')]
    per[16]['texts'] = [('str', 'Mapper\\hkaSkeletonMapper.cpp')]
    per[17]['texts'] = [('name', 'nCAB::CCabLogoReader::CopyData_TGA')]
    lab = {u: ('Havok', 'strings') for u in (2, 4, 10, 12, 13, 15, 16)}
    lab[11] = ('Havok', 'range')
    kind, src = F.havok_kinds(per, lab)
    blocks = F.havok_blocks(hu, kind, src)
    # the old rule on the same units: 12 has 6 functions, one with Havok evidence; 2 has 2 functions, both with the CGameHavok strings
    mem = {2: [20, 21], 4: [40], 10: [100], 12: list(range(120, 126)), 13: [130], 15: [150], 16: [160]}
    fev = {20, 21, 40, 100, 120, 130, 150, 160}
    old = old_middleware_units({u for u in lab if lab[u][1] == 'strings'}, mem, fev, {})

    def blocks_ok(s):
        return s == {10, 11, 12, 13, 15, 16}
    check(kind.get(14) == 'G' and kind.get(2) == 'H' and kind.get(11) is None and src == {10, 16},
          'havok_kinds: the lua binding is G, the CGameHavok unit H, the range unit neither, the source-path units marked (%s %s)' % (kind, sorted(src)))
    check(blocks_ok(blocks), 'havok_blocks: the library units 10..16 are cut (12 with 1 of 6 functions named, 11 with none), the lua binding 14 '
          'and the game units 2..4 that drive Havok below the span are not (%s)' % sorted(blocks))
    check(12 in blocks and 12 not in old, 'the planted Havok unit with 1 of 6 functions named is cut by the block rule, not by the old share rule')
    check(not blocks_ok(old), 'block check FAILS the planted twin (the old share rule: %s; 12 and 11 missed, game unit 2 cut)' % sorted(old))
    # review (S115 HAVOKCUT): past the LAST source-path unit the linker puts the merged initializer subsections of every object and the
    # libraries linked after Havok (real data 0x8346DC28..0x83596990: the game's shader-name registrations 26964 / 27046 / 27085 and the
    # kernel timer wrappers 26892 / 26893 between Havok's class-descriptor registrations); none of them names the game, so the last stretch
    # ran through all of it. 18 (a plain string) and 19 (nothing) sit between the source-path unit 16 and the Havok registration 20 (H):
    # an evidence-free unit is library only inside the source-path extent; an H unit of the span is cut wherever it sits.
    tu = [10, 11, 16, 18, 19, 20, 17]
    tper = {u: per[u] for u in (10, 11, 16, 17)}
    tper[18] = {'texts': [('str', 'g_f4MuscleParam')], 'nstr': 1, 'dbs': []}
    tper[19] = {'texts': [], 'nstr': 0, 'dbs': []}
    tper[20] = {'texts': [('str', 'hclSkinOperator')], 'nstr': 1, 'dbs': []}
    tlab = dict(lab)
    tlab[20] = ('Havok', 'strings')
    tk, ts = F.havok_kinds(tper, tlab)

    def tail_ok(s):
        return s == {10, 11, 16, 20}
    tb = F.havok_blocks(tu, tk, ts)
    check(tail_ok(tb), 'havok_blocks: past the last source-path unit only H units are cut (20), the evidence-free 18 / 19 are walked (%s)' % sorted(tb))
    check(not tail_ok(old_havok_blocks(tu, tk, ts)), 'tail check FAILS the planted twin (the block rule as landed: 18 and 19 cut)')
    # the walk: game entry 1000 (unit 1) calls the game unit 2000 (unit 2, drives Havok), which calls Havok 12000 (unit 12) -> 13000 (13)
    gh = F.make_graph([(1000, 2000), (2000, 12000), (12000, 13000)], {1000: 1, 2000: 2, 12000: 12, 13000: 13})
    gh.expand = 'none'

    def walk_ok(mw):
        gh.mw = mw
        rh = F.run(gh, [1000], 3, 25)
        us = [u for u, _d in rh['units']]
        return 2 in us and 12 not in us and 13 not in us and rh['middleware'] == [12]
    check(walk_ok(blocks), 'walk: the game unit 2 that calls Havok is walked, Havok unit 12 is cut and reported, 13 behind it is not reached')
    check(not walk_ok(old), 'walk check FAILS the planted twin (the old share rule cuts game unit 2 and walks into nothing)')
    # review: --recall names the middleware cut as the reason of a miss (it said "no call path in the index")
    gm.mw = {3}
    gm.expand = 'all'
    r3, r4 = F.miss_reason(gm, [1], 3, 4, 25), F.miss_reason(gm, [1], 4, 4, 25)
    check(r3.startswith('middleware cut: unit 3') and r4.startswith('middleware cut: only reachable'),
          'recall: a miss inside / behind a middleware unit says middleware cut (%r / %r)' % (r3, r4))

    # the bundle: unit 11 is an `engine` reading, unit 12 a `ui` reading, unit 13 not in the reach set, 14 has no reading
    # GATEPICK: gate 50 (unit 50) is called by 60 and 61 (units 60, 61); 50 calls 51 (unit 51, used by nobody else); 60 calls 62 (unit 62);
    # 61 calls 63, a Havok unit. caller_seeds + reach is the production path (reach_set composes exactly these two).
    gg = F.make_graph([(60, 50), (61, 50), (50, 51), (60, 62), (61, 63)], {50: 50, 51: 51, 60: 60, 61: 61, 62: 62, 63: 63})
    gg.expand = 'none'
    gg.mw = {63}
    seeds, why = F.caller_seeds(gg, [50])
    gg.why = why

    def gate_ok(res, ws, depth0=False):
        us = [u for u, _d in res['units']]
        ok = {50, 60, 61} <= set(us) and res['why'].get(60) == 'caller of sub_00000032' and F.reached_line(res, {}, 60, 0) == 'reached: caller of sub_00000032'
        if depth0:
            return ok and 51 not in us and 62 not in us
        return ok and 62 in us and 63 not in us and res.get('middleware') == [63]
    check(sorted(seeds) == [50, 60, 61] and gate_ok(F.run(gg, seeds, 1, 25), why), 'callers-of: the gate and its callers are seeds, depth 1 walks their callees, the Havok callee is cut')
    check(gate_ok(F.run(gg, seeds, 0, 25), why, True), 'callers-of at depth 0: the gate\'s own callee 51 and the callers\' callee 62 are NOT reached')
    # twins: the old behaviour (--from the gate: callees only: no caller is a seed), and a result with no why
    old = F.run(gg, [50], 1, 25)
    check(not gate_ok(old, why), 'callers-of check FAILS the planted twin (--from GATE: the callers 60 / 61 are never reached)')
    gg.why = None
    check(not gate_ok(F.run(gg, seeds, 1, 25), why), 'callers-of check FAILS the planted twin (no why labels)')
    gg.why = why
    gg.mw = None
    check(not gate_ok(F.run(gg, seeds, 1, 25), why), 'callers-of check FAILS the planted twin (no middleware cut: Havok unit 63 listed)')

    # the bundle: unit 11 is an `engine` reading, unit 12 a `ui` reading, unit 13 not in the reach set, 14 has no reading
    tmp = tempfile.mkdtemp()
    db = os.path.join(tmp, 'read.s2.db')
    ans = ''.join('## s%d\nunit: %d\npurpose: p%d | confidence: low | because: b\nsystem: %s\nmissing: m\nlisting needed: no\n\n' % (u, u, u, sy)
                  for u, sy in ((11, 'engine'), (12, 'ui'), (13, 'ui'), (21, 'engine'), (22, 'engine'), (23, 'engine')))
    qread.store(ans, 'b', 'm', db)
    c = qread.open_ro(db)
    sel = [(11, 'depth 0 (entry)'), (12, 'depth 1 via sub_0000000B'), (14, 'depth 1 via sub_0000000B'), (21, 'depth 2 via sub_0000000C')]

    def bundle_ok(bt):
        return ('## unit 11  depth 0 (entry)' in bt and '## unit 12  depth 1 via sub_0000000B' in bt and '## unit 21  depth 2 via sub_0000000C' in bt
                and '## unit 13' not in bt and '## unit 14' not in bt and bt.index('## unit 11') < bt.index('## unit 12') < bt.index('## unit 21'))
    bt = qreadsys.bundle('create_x', c, None, None, None, sel)
    check(bundle_ok(bt), 'bundle --from: the `engine` unit 11 and the `ui` unit 12 are both in, in reach order, headings carry depth and parent')
    check(not bundle_ok(qreadsys.bundle('engine', c, None)), 'bundle check FAILS the planted twin (selection by the system field: no ui unit, no depth)')

    # --max cut
    sel2 = [(u, 'depth 1 via sub_00000001') for u in (11, 12, 13, 21, 22, 23)]
    bt = qreadsys.bundle('create_x', c, None, None, None, sel2, 2, 0, 'py tools\\q\\q.py read system create_x --skip 2')

    def cut_ok(bt):
        return (bt.count('\n## unit ') == 2 and 'NOT SHOWN (--max 2): 4 more units' in bt and ' 13 21 22 23' in bt
                and 'the rest: py tools\\q\\q.py read system create_x --skip 2' in bt)
    check(cut_ok(bt), 'max cut: 2 shown, the other 4 listed by id with their count and the call for the rest')
    check(not cut_ok(qreadsys.bundle('create_x', c, None, None, None, sel2, 250, 0, 'x')), 'max check FAILS the planted twin (no cut)')
    # review: q read system NAME --from passes --middleware on to the reach and into the call for the rest
    import qunits
    seen = {}

    def fake_reach(*a, **kw):
        seen['args'], seen['kw'] = a, kw
        return None, None, [], {'units': [(11, 0), (12, 1)], 'via': {11: (None, 11), 12: (11, 11)}, 'viaclass': []}
    saved = (qread.open_ro, qunits.open_units, F.reach_set, qread.open_rw)
    qread.open_ro, qunits.open_units, F.reach_set, qread.open_rw = (lambda *a: sqlite3.connect(db)), (lambda *a: None), fake_reach, (lambda p=None: sqlite3.connect(db))
    outf = os.path.join(tmp, 'b.txt')
    try:
        qreadsys.main('system', ['create_x', '--from', '0x82000010', '--middleware', 'off', '--max', '1', '--out', outf])
    finally:
        qread.open_ro, qunits.open_units, F.reach_set, qread.open_rw = saved
    chk = sqlite3.connect(db)
    check(sorted(chk.execute("select unit_id from system_unit where system='create_x'")) == [(11,), (12,)],
          'read system --from records the reach set (units 11, 12) as the members of create_x')
    chk.close()
    bt = open(outf, encoding='utf-8').read()
    mwarg = seen.get('kw', {}).get('middleware')
    check(mwarg == 'off' and '--middleware off' in bt, 'read system --from: --middleware off reaches the walk and the call for the rest (%r)' % (mwarg,))

    c.close()

    # S111 READLINK: a bundle system owns the units its bundle reached; STALE compares only its own units
    import contextlib
    import io
    db2 = os.path.join(tmp, 'link.s2.db')
    ans2 = ''.join('## s%d\nunit: %d\npurpose: p%d | confidence: low | because: b\nsystem: %s\nmissing: m\nlisting needed: no\n\n' % (u, u, u, sy)
                   for u, sy in ((31, 'ui'), (32, 'engine'), (33, 'ui'), (34, ''), (35, ''), (36, 'ui')))
    qread.store(ans2, 'b', 'm', db2)
    w = sqlite3.connect(db2)
    w.execute("update unit_read set when_='2026-11-20 00:00:00'")
    w.execute("insert into system_read(system,explain,model,when_) values ('create_p','The page.','writerP','2026-11-25 00:00:00')")
    w.commit()
    w.close()
    qreadsys.record_members('create_p', [(31, 'depth 0 (entry)'), (32, 'depth 1 via sub_0000001F'), (34, 'depth 1 via sub_0000001F'), (99, 'depth 2 via sub_00000020')], db2)

    def state(p):
        r = qread.open_ro(p)
        s = qreadsys.system_state(r)
        r.close()
        return s

    def newer(u):
        x = sqlite3.connect(db2)
        x.execute("update unit_read set when_='2026-11-27 00:00:00' where unit_id=?", (u,))
        x.commit()
        x.close()

    def systems_text():
        real = qread.open_ro
        qread.open_ro = lambda path=None: real(db2)
        buf = io.StringIO()
        try:
            with contextlib.redirect_stdout(buf):
                qreadsys.main('systems', [])
        finally:
            qread.open_ro = real
        return buf.getvalue()
    s = state(db2)['create_p']
    check(s['n'] == 3 and not s['stale'], 'bundle system: units 31, 32, 34 are counted under create_p (99 has no reading), not stale (%s)' % s)
    check(not state(db2)['create_p']['stale'] and state(db2)['ui']['n'] == 3 and state(db2)['engine']['n'] == 1,
          'a unit stays counted under its own system field too (ui 3, engine 1)')
    txt = systems_text()
    check('create_p' in txt and ' 3 units  explanation by writerP' in txt.split('create_p')[1] and '(no system yet): 1 units' in txt,
          'read systems: create_p 3 units; the no-system count leaves out unit 34 (reached) and keeps 35 (%s)' % txt.replace('\n', ' | '))
    newer(33)
    check(not state(db2)['create_p']['stale'], 'a newer reading of an UNRELATED unit (33) does not make create_p STALE')
    newer(34)
    check(state(db2)['create_p']['stale'] and state(db2)['create_p']['newest'].startswith('2026-11-27') and 'STALE' in systems_text().split('create_p')[1],
          'a newer reading of its OWN unit (34, no system field of its own) makes it STALE')
    rc = qread.open_ro(db2)
    bt = qreadsys.bundle('create_p', rc, None)
    check('## unit 31  depth 0 (entry)' in bt and '## unit 34  depth 1 via sub_0000001F' in bt and '## unit 33' not in bt and '## unit 35' not in bt,
          'read system create_p (no --from) lists the readings of its members, with their reach path, and no other unit')
    rc.close()
    # planted twins: the old state (membership not recorded) fails the same checks
    x = sqlite3.connect(db2)
    x.execute('delete from system_unit')
    x.commit()
    x.close()
    check(state(db2).get('create_p', {}).get('n', 0) != 3, 'link check FAILS the planted twin (no membership recorded: create_p counts 0 units)')
    check(not state(db2).get('create_p', {}).get('stale'), 'stale check FAILS the planted twin (no membership: a newer reading of its own unit is not seen)')

    # store-system accepts any [a-z0-9_]+ name
    blocks, skipped = qreadsys.parse_system_answer('## system: create_moveset\nexplain:\nA page.\n## system: bad-name!\nexplain:\nx\n')
    check([b['system'] for b in blocks] == ['create_moveset'] and len(skipped) == 1, 'store-system: create_moveset accepted, a name outside [a-z0-9_]+ refused (%s)' % skipped)

    # review: q read curiosities NAME takes the names store-system now stores (it refused every name outside qread.SYSTEMS)
    import qcurios
    got = []
    saved = qcurios.run
    qcurios.run = lambda system=None, limit=40, low=False, path=None, out=print: got.append(system)
    try:
        qcurios.main(['create_moveset'])
        bad = None
        try:
            qcurios.main(['bad-name!'])
        except qread.ReadError as e:
            bad = str(e)
    finally:
        qcurios.run = saved
    check(got == ['create_moveset'] and bad is not None, 'curiosities: create_moveset answered, a name outside [a-z0-9_]+ refused (%s / %s)' % (got, bad))
    up_cases()
    scale_cases(tmp)
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


def old_havok_blocks(order, kind, src):
    """the twin: qreadfrom.havok_blocks as landed (every unit of every stretch of the span, the evidence-free ones past the last
    source-path unit included)"""
    stretches, run = [], []

    def close():
        hs = [i for i, u in enumerate(run) if kind.get(u) == 'H']
        if hs:
            stretches.append(run[hs[0]:hs[-1] + 1])
    for u in order:
        if kind.get(u) == 'G':
            close()
            run = []
        else:
            run.append(u)
    close()
    marked = [i for i, s in enumerate(stretches) if any(u in src for u in s)]
    if not marked:
        return set()
    return {u for s in stretches[marked[0]:marked[-1] + 1] for u in s}


def old_middleware_units(cand, members, fev, dbn):
    """the twin: qreadfrom.middleware_units as it was before S115 HAVOKCUT (a qlib Havok `strings` unit is cut when half or more of its
    functions carry Havok evidence of their own and no function has a db name that does not name Havok)"""
    import qlib
    out = set()
    for u in cand:
        fs = members.get(u, ())
        if not fs or 2 * sum(1 for f in fs if f in fev) < len(fs):
            continue
        if any(f in dbn and not qlib.db_name_ok(dbn[f], 'Havok') for f in fs):
            continue
        out.add(u)
    return out


def old_load_classes(ix):
    """the twin: load_classes as it was before S111 REACHSCALE (the join on the address range, rescanned per table)"""
    slots = {}
    for st, v in ix.execute("select t.start,p.value from tables t join ptrs p on p.at>=t.start and p.at<t.start+4*t.len "
                            "where t.rule in ('rtti','code') and p.kind='func' order by t.start,p.at"):
        slots.setdefault(st, []).append(v)
    return slots


def up_cases():
    """S111 REACHUP: --up N climbs the callers N levels (callers of callers); levels >= 2 are cut by middleware / fan-in; depth 0 walks no callee"""
    # gate 50 <- 60 <- 70 <- 80; 60 <- 71 (Havok unit 71); 60 <- 72 (unit 72 is called from 30 units); 70 calls 90 (a callee)
    uof = {50: 50, 60: 60, 70: 70, 80: 80, 71: 71, 72: 72, 90: 90}
    edges = [(60, 50), (70, 60), (80, 70), (71, 60), (72, 60), (70, 90)]
    for i in range(30):
        uof[1000 + i] = 1000 + i
        edges.append((1000 + i, 72))
    g = F.make_graph(edges, uof)
    g.expand = 'none'
    g.mw = {71}
    g.use_cls = False

    def units(up, depth):
        st = {}
        seeds, why = F.caller_seeds(g, [50], up, 25, g.mw, st)
        g.why = why
        return sorted(u for u, _d in F.run(g, seeds, depth, 25)['units']), st
    u1, _s = units(1, 0)
    u2, s2 = units(2, 0)
    u3, s3 = units(3, 0)
    check(u1 == [50, 60], 'up 1 depth 0: the gate and its direct callers only (%s)' % u1)
    check(u2 == [50, 60, 70] and s2['cut_mw'] == [71] and s2['cut_lib'] == [72],
          'up 2: the level-2 caller 70 is in, the Havok caller 71 and the fan-in 30 caller 72 are cut and counted (%s %s)' % (u2, {k: v for k, v in s2.items() if k != 'level'}))
    check(u3 == [50, 60, 70, 80] and s3['level'][80] == 3, 'up 3: callers of callers of callers (80) (%s)' % u3)
    check(units(2, 1)[0] == [50, 60, 70, 90], 'depth 1 still walks the callees of the level-2 callers (90)')

    def up_ok(us):
        return 70 in us
    check(up_ok(u2) and not up_ok(u1), 'up check FAILS the planted twin (--up 1: the level-2 caller 70 is missing)')


def scale_cases(tmp):
    """S111 REACHSCALE: the walk of 1000+ gates answers in bounded time; the class-table load is one pass, not one scan per table"""
    import time
    # 1) a synthetic index: 1000 tables of 12 words, every word a func pointer (12000 func words)
    ix = sqlite3.connect(':memory:')
    ix.executescript('create table tables(start integer primary key, rule text, len integer);'
                     'create table ptrs(at integer, value integer, kind text);'
                     'create table imms(func integer, site integer, value integer, op text);'
                     'create index ptrs_at on ptrs(at);')
    for t in range(1000):
        st = 0x82000000 + t * 0x100
        ix.execute('insert into tables values (?,?,?)', (st, 'rtti' if t % 2 else 'code', 12))
        for w in range(12):
            ix.execute('insert into ptrs values (?,?,?)', (st + 4 * w, 0x83000000 + t * 12 + w, 'func'))
        ix.execute('insert into imms values (?,?,?,?)', (0x84000000 + t, 0, st, 'lis+addi'))
    t0 = time.time()
    new = F.load_classes(ix, None)
    t_new = time.time() - t0
    t0 = time.time()
    old = old_load_classes(ix)
    t_old = time.time() - t0
    same = all(new[0x84000000 + t] == old[0x82000000 + t * 0x100] for t in range(1000))
    check(same and len(new) == 1000, 'load_classes: the sorted pass gives the same slots as the old join (1000 tables)')

    def fast_ok(tn, to):
        return tn < 1.0 and tn * 5 < to
    check(fast_ok(t_new, t_old), 'load_classes: 1000 tables in %.2f s, the old join %.2f s' % (t_new, t_old))
    check(not fast_ok(t_old, t_old), 'scale check FAILS the planted twin (the old per-table scan: %.2f s)' % t_old)
    # 2) 1500 gates, each with 3 callers, each caller calling 2 units: the closure at depth 3 is a set walk
    edges, uof = [], {}
    for i in range(1500):
        gate = 1_000_000 + i
        uof[gate] = 10_000 + i
        for c in range(3):
            caller = 2_000_000 + i * 10 + c
            uof[caller] = 20_000 + i * 10 + c
            edges.append((caller, gate))
            for k in range(2):
                callee = 3_000_000 + (i * 7 + c * 3 + k) % 4000
                uof[callee] = 30_000 + callee % 4000
                edges.append((caller, callee))
    gg = F.make_graph(edges, uof)
    gg.expand = 'all'
    gates = [1_000_000 + i for i in range(1500)]
    t0 = time.time()
    seeds, why = F.caller_seeds(gg, gates)
    gg.why = why
    res = F.run(gg, seeds, 3, 25)
    t_walk = time.time() - t0
    check(len(seeds) == 1500 * 4 and len(res['units']) >= 6000 and t_walk < 10.0, '1500 gates at depth 3: %d seeds, %d units in %.2f s (< 10 s)' % (len(seeds), len(res['units']), t_walk))
    # 3) the gate list from a file and a range: parse_entries
    lst = os.path.join(tmp, 'gates.txt')
    with open(lst, 'w', encoding='utf-8') as fh:
        fh.write('# gates\nsub_82CA0120, 0x82CA07D0\n82CA0890 # tail\n')
    check(F.parse_entries('@' + lst) == [0x82CA0120, 0x82CA07D0, 0x82CA0890], 'parse_entries: @FILE gives the addresses (comments and commas skipped)')
    fx = sqlite3.connect(':memory:')
    fx.execute('create table funcs(addr integer)')
    fx.executemany('insert into funcs values (?)', [(a,) for a in (0x82C9FFFC, 0x82CA0000, 0x82CA0120, 0x82CFFFF8, 0x82D00000)])
    check(F.parse_entries('82CA0000-82D00000,0x82C9FFFC', fx) == [0x82CA0000, 0x82CA0120, 0x82CFFFF8, 0x82C9FFFC], 'parse_entries: LO-HI is every function starting in [LO, HI)')


if __name__ == '__main__':
    sys.exit(main())
