r"""S115 TRIAGE: the selftest of the relevance triage (tools\q\qtriage.py) and its plan gate (tools\harness\batch_tool.py plan).

    py -I tools\q\qtriage_selftest.py            planted graph and gather folder (no index; seconds)
    py -I tools\q\qtriage_selftest.py --real     + the real-index twins (~15 s): a Havok unit is cut, a tron core unit stays core

Planted (a fixture source: SOURCE, no index):
  1 classify: an entry unit core; a unit an entry function calls core; a Havok unit unrelated; the Bink unit an entry function calls touches (the API);
    a Bink unit deeper unrelated; with --own-lib Bink that unit is labelled like game code; a unit reached only through a sibling of an entry
    pending. Twin: with no library set the Havok unit is NOT cut (the check must see the twin fail).
  2 the walks: the function walk does not reach what an entry unit's OTHER function calls; the unit walk does; a non-entry dispatcher stops
    the unit walk (dispatcher_only)
  3 end to end on a gather folder: run writes triage.tsv; plan is refused with no triage, with pending units, with unrelated units still in the
    lists; heads / import / apply; plan prints the pilot prompt after apply; `--no-triage WHY` passes; store + `q read show` print `triaged
    unrelated for tron`; --exam: a cut exam unit exits 4. Review: a unit the system page cites (--page) is kept, never cut; plan and apply
    refuse a triage of an older gather (batch.txt rewritten by a pick into the same folder)
Real (--real): the tron core entries (docs\research\s115\tron_entries_core.txt, depth 3): unit 24069 (the Havok inertia-tensor computer) is
unrelated / library Havok; unit 9232 (the Bink file-tag check the player calls, depth 2) is core."""
import json
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, 'tools', 'harness'))
import qtriage  # noqa: E402

OK = [True]


def expect(name, cond, detail=''):
    print('%s  %s%s' % ('ok  ' if cond else 'FAIL', name, '' if cond else '   <- ' + str(detail)[-1500:]))
    OK[0] = OK[0] and bool(cond)


def collect(fn, *a, **k):
    buf = []
    code = fn(*a, out=buf.append, **k)
    return code, '\n'.join(buf)


# the planted image: functions 0x100*unit + i; unit 1 = the entry unit (entry function 0x100, sibling 0x101), 2 called by the entry,
# 3 Havok (called by 2), 4 Bink API (called by the entry), 5 Bink internal (called by 4), 6 and 7 reached only through the sibling 0x101,
# 7 a dispatcher and 8 reached only through it
EDGES = {0x100: [0x200, 0x400], 0x101: [0x600, 0x700], 0x200: [0x300], 0x400: [0x500], 0x700: [0x800]}
UNITS = [1, 2, 3, 4, 5, 6, 7, 8]
LIBS = {3: 'Havok', 4: 'Bink', 5: 'Bink'}


def planted(ents, depth):
    uof = {f: f >> 8 for u in UNITS for f in (0x100 * u, 0x100 * u + 1)}
    members = {u: [0x100 * u, 0x100 * u + 1] for u in UNITS}
    return dict(entries=[0x100], uof=uof, members=members, out=EDGES, cls={}, libs=dict(LIBS), reach=set(UNITS))


def gather(d, units=UNITS):
    """a gather folder: code-first sheets, batch.txt, two batch lists (the pilot: units 1-2)"""
    os.makedirs(d)
    tag = {1: 'tier 1: entry, fan 3', 7: 'tier 1: dispatcher, fan 9'}
    lines = []
    for u in units:
        with open(os.path.join(d, '%d.txt' % u), 'w') as f:
            f.write('code-first sheet (unit %d): q\n# unit %d  2 funcs\npage: %s\ndeep read\n-- sub_%08X (64 B)\n  calls: sub_%08X\n'
                    % (u, u, 'tron' if u < 3 else 'match', 0x100 * u, 0x100 * u + 1))
        lines.append('%d.txt\tunit %d\t10 B\t%s\tdepth 1\t2 reached of 2 funcs\tname_%d\n' % (u, u, tag.get(u, 'tier 4: fan 0'), u))
    with open(os.path.join(d, 'batch.txt'), 'w') as f:
        f.writelines(lines)
    with open(os.path.join(d, 'batch_list_01'), 'w') as f:
        f.writelines(lines[:2])
    with open(os.path.join(d, 'batch_list_02'), 'w') as f:
        f.writelines(lines[2:])


def case_classify():
    fd = qtriage.walk_funcs([0x100], EDGES, {}, planted(0, 0)['uof'], 3)
    lab = qtriage.classify(UNITS, {1}, fd, 3, LIBS)
    expect('classify: the entry unit is core', lab[1][0] == 'core' and lab[1][1] == 'entry', lab[1])
    expect('classify: a unit an entry function calls is core', lab[2] == ('core', 'called from an entry function at depth 1'), lab[2])
    expect('classify: the Havok unit is unrelated (library Havok)', lab[3] == ('unrelated', 'library Havok'), lab[3])
    expect('classify: the Bink unit an entry function calls is touches (the API)', lab[4][0] == 'touches' and 'API of library Bink' in lab[4][1], lab[4])
    expect('classify: a Bink unit deeper is unrelated', lab[5] == ('unrelated', 'library Bink'), lab[5])
    expect('classify: a unit reached only through the entry unit\'s other function is pending (the labeller\'s)', lab[6] == ('pending', ''), lab[6])
    own = qtriage.classify(UNITS, {1}, fd, 3, LIBS, own=['bink'])
    expect('classify: with --own-lib Bink the deeper Bink unit is labelled like game code (core: the entry walk reaches it)', own[5][0] == 'core', own[5])
    soft = qtriage.classify([9, 10], {1}, {10: 1}, 3, {9: 'xdk:image', 10: 'xdk:d3d'})
    expect('classify: an XDK unit is not cut by tool: pending, its library named for the labeller (S115: the cut took tron exam units)',
           soft[9] == ('pending', 'library xdk:image (the labeller decides)'), soft[9])
    expect('classify: an XDK unit an entry function calls is touches (the API)', soft[10][0] == 'touches', soft[10])
    twin = qtriage.classify(UNITS, {1}, fd, 3, {})
    expect('classify twin (no library set): the Havok unit is NOT cut, so the check above is what holds the cut', twin[3][0] != 'unrelated', twin[3])
    cit = qtriage.classify(UNITS, {1}, fd, 3, LIBS, cited={5: 'video_tron.md', 6: 'video_tron.md'})
    expect('classify (review): a library unit the system page cites is kept (touches), never cut', cit[5][0] == 'touches' and 'video_tron.md' in cit[5][1], cit[5])
    expect('classify (review): a game unit the system page cites is core, not left to the labeller', cit[6][0] == 'core' and 'video_tron.md' in cit[6][1], cit[6])
    pg = os.path.join(tempfile.mkdtemp(), 'video_tron.md')
    with open(pg, 'w') as f:
        f.write('# video tron\nthe Bink block kernel sub_00000500 [C]\n')
    expect('page_cites (review): a sub_X on the system page maps to its unit', qtriage.page_cites([pg], planted(0, 0)['uof'].get, set(UNITS)) == {5: 'video_tron.md'},
           qtriage.page_cites([pg], planted(0, 0)['uof'].get, set(UNITS)))


def case_walks():
    src = planted(0, 0)
    fd = qtriage.walk_funcs([0x100], EDGES, {}, src['uof'], 3)
    ud = qtriage.walk_units({1}, src['members'], EDGES, {}, src['uof'], 3)
    cl = qtriage.walk_units({1}, src['members'], EDGES, {}, src['uof'], 3, stop={7})
    expect('walks: the function walk does not reach unit 6 (only the entry unit\'s sibling calls it)', 6 not in fd, fd)
    expect('walks: the unit walk reaches unit 6 at depth 1', ud.get(6) == 1, ud)
    expect('walks: a non-entry dispatcher (7) stops the unit walk: unit 8 is reached only through it', 8 in ud and 8 not in cl and 7 in cl, (ud, cl))


def case_folder(d):
    import batch_tool
    import pilot_gate
    import qread
    import qexam
    saved = (qtriage.SOURCE, pilot_gate.PILOT_DIR, batch_tool.READ_DB, os.environ.get('WWE_QEXAM_DIR'))
    qtriage.SOURCE = planted
    pilot_gate.PILOT_DIR = os.path.join(d, 'pil')
    batch_tool.READ_DB = os.path.join(d, 'none.db')
    os.environ['WWE_QEXAM_DIR'] = os.path.join(d, 'exams')
    gate = os.path.join(d, 'gate')
    try:
        g = os.path.join(d, 'cfT')
        gather(g)
        code, text = collect(batch_tool.plan, 'triT', g, gate_dir=gate, expect=8)
        expect('plan: a gather with no triage is refused (exit 2, no prompt) and names the call', code == 2 and 'triage run' in text and 'as batch' not in text, text)
        code, text = collect(batch_tool.plan, 'triT', g, gate_dir=gate, expect=8, no_triage='selftest: planted folder')
        expect('plan: --no-triage WHY passes it on purpose and says so', code == 0 and 'triage skipped on purpose: selftest' in text and 'as batch triT_01' in text, text)
        os.makedirs(os.path.join(d, 'exams', 'ex1'))
        json.dump({'name': 'ex1'}, open(os.path.join(d, 'exams', 'ex1', 'meta.json'), 'w'))
        json.dump({'name': 'ex1', 'questions': [{'id': 'Q01', 'unit': 2}, {'id': 'Q02', 'unit': 5}]}, open(os.path.join(d, 'exams', 'ex1', 'questions.json'), 'w'))
        code, text = collect(qtriage.run, 'triT', g, '00000100', 'tron', 3, (), 'the movie system', 'ex1')
        expect('run: the labels (8 units: core 2, touches 1, unrelated 2, pending 3)', '8 units: core 2, touches 1, unrelated 2, pending 3' in text, text)
        expect('run --exam: a cut exam unit (5, library Bink) exits 4 and is named', code == 4 and 'EXAM UNIT CUT: unit 5' in text and 'Q02' in text, text)
        _h, rows = qtriage.read_record(g)
        by = {r['unit']: r for r in rows}
        expect('run: triage.tsv holds the dispatcher-only fact (unit 8: yes, unit 6: no)', by[8]['dispatcher_only'] == 'yes' and by[6]['dispatcher_only'] == 'no', by)
        g2 = os.path.join(d, 'cfP')
        gather(g2)
        pg = os.path.join(d, 'video_tron.md')
        with open(pg, 'w') as f:
            f.write('the Bink block kernel sub_00000500\n')
        code, text = collect(qtriage.run, 'triP', g2, '00000100', 'tron', 3, (), '', 'ex1', pages=[pg])
        _h, rows2 = qtriage.read_record(g2)
        by2 = {r['unit']: r for r in rows2}
        expect('run --page (review): the exam unit the system page cites (5) is kept (touches), not cut: exit 0', code == 0 and by2[5]['label'] == 'touches'
               and 'EXAM UNIT CUT' not in text and '1 units cited' in text, text)
        code, text = collect(batch_tool.plan, 'triT', g, gate_dir=gate)
        expect('plan: a triage with pending units is refused', code == 2 and '3 pending units' in text, text)
        code, text = collect(qtriage.heads, 'triT', g)
        hp = os.path.join(g, qtriage.HEADS, 'heads_01.txt')
        body = open(hp).read() if os.path.isfile(hp) else ''
        expect('heads: one file with the 3 pending units, their header lines and the answer format', code == 0 and body.count('## unit') == 3 and 'calls: sub_' in body
               and 'core|touches|unrelated' in body and 'triage-labeller: label' in text, text + body)
        with open(os.path.join(g, qtriage.HEADS, 'answers_01.txt'), 'w') as f:
            f.write('6\tunrelated\tanother system\n7\ttouches\tthe dispatcher the stage runs\n8\tbogus\tx\n')
        code, text = collect(qtriage.import_answers, 'triT', g)
        expect('import: a line that is not the answer format refuses the whole file', code == 2 and 'nothing imported' in text, text)
        with open(os.path.join(g, qtriage.HEADS, 'answers_01.txt'), 'w') as f:
            f.write('6\tunrelated\tanother system\n7\ttouches\tthe dispatcher the stage runs\n8\tunrelated\tmatch rules\n')
        code, text = collect(qtriage.import_answers, 'triT', g)
        expect('import: the labeller\'s labels fill the pending units', code == 0 and 'imported 3' in text and 'pending 0' in text, text)
        code, text = collect(batch_tool.plan, 'triT', g, gate_dir=gate)
        expect('plan: lists that still hold an unrelated unit are refused (apply first)', code == 2 and 'labelled unrelated' in text and 'triage apply' in text, text)
        import qbatches
        per, qbatches.PER_BATCH = qbatches.PER_BATCH, 2          # two lists after apply, so plan runs its gather checks (one list is no gather)
        try:
            code, text = collect(qtriage.apply, 'triT', g)
        finally:
            qbatches.PER_BATCH = per
        expect('apply: the lists keep core + touches (4 of 8 sheets) and the gather\'s lists are kept', code == 0 and 'hold 4 of 8 sheets' in text
               and os.path.isfile(os.path.join(g, qtriage.PRE, 'batch_list_02')), text)
        kept = sorted(ln.split('\t')[0] for n in os.listdir(g) if n.startswith('batch_list_') for ln in open(os.path.join(g, n)) if ln.strip())
        expect('apply: the kept sheets are 1, 2, 4, 7', kept == ['1.txt', '2.txt', '4.txt', '7.txt'], kept)
        code, text = collect(batch_tool.plan, 'triT', g, gate_dir=gate)
        expect('plan: after apply the gather plans (the pilot prompt prints)', code == 0 and 'as batch triT_01' in text, text)
        with open(os.path.join(g, 'batch.txt'), 'a') as f:      # review: the same folder gathered again (a pick rewrites batch.txt and the lists, never triage.tsv)
            f.write('9.txt\tunit 9\t10 B\ttier 4: fan 0\tdepth 2\t2 reached of 2 funcs\tname_9\n')
        code, text = collect(batch_tool.plan, 'triT', g, gate_dir=gate)
        expect('plan (review): a triage of an older gather (batch.txt changed since `triage run`) is refused', code == 2 and 'another gather' in text, text)
        code, text = collect(qtriage.apply, 'triT', g)
        expect('apply (review): a triage of an older gather is refused, nothing rebuilt from the old lists', code == 2 and 'another gather' in text, text)
        with open(os.path.join(g, 'batch.txt')) as f:
            lines = f.readlines()
        with open(os.path.join(g, 'batch.txt'), 'w') as f:
            f.writelines(lines[:-1])
        db = os.path.join(d, 'read.s2.db')
        code, text = collect(qtriage.store, 'triT', g, db)
        expect('store: 8 labels stored for system tron', code == 0 and 'stored 8 labels for system tron' in text, text)
        buf = []
        qread.show(3, db, out=buf.append)
        shown = '\n'.join(buf)
        expect('q read show: a unit with no reading says it was triaged unrelated (library Havok)', 'triaged unrelated for tron (library Havok)' in shown, shown)
    finally:
        qtriage.SOURCE, pilot_gate.PILOT_DIR, batch_tool.READ_DB = saved[0], saved[1], saved[2]
        if saved[3] is None:
            os.environ.pop('WWE_QEXAM_DIR', None)
        else:
            os.environ['WWE_QEXAM_DIR'] = saved[3]


def case_real(d):
    g = os.path.join(d, 'real')
    os.makedirs(g)
    with open(os.path.join(g, 'batch.txt'), 'w') as f:
        f.write('24069.txt\tunit 24069\t10 B\ttier 4: fan 4, depth 3\n9232.txt\tunit 9232\t10 B\ttier 4: fan 0, depth 1\n')
    recs = qtriage.label_gather(g, '@' + os.path.join(ROOT, 'docs', 'research', 's115', 'tron_entries_core.txt'), 3, (), qtriage.default_pages('tron'))
    by = {r['unit']: r for r in recs}
    expect('real twin: unit 24069 (Havok inertia-tensor computer) is unrelated, library Havok', by[24069]['label'] == 'unrelated' and by[24069]['reason'] == 'library Havok', by[24069])
    expect('real twin: unit 9232 (the Bink file-tag check, a tron core unit) is core', by[9232]['label'] == 'core', by[9232])


def main(argv):
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:      # q read show keeps its store connection open (Windows holds the file)
        case_classify()
        case_walks()
        case_folder(d)
        if '--real' in argv:
            case_real(d)
    print('qtriage selftest ' + ('PASSED' if OK[0] else 'FAILED'))
    return 0 if OK[0] else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
