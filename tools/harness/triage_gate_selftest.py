r"""S115 TRIAGEGATE: the selftest of the hand-off's triage check (tools\harness\triage_gate.py, through pilot_gate.pilot_step) on `batch_tool next`'s path.

    py -I tools\harness\triage_gate_selftest.py      (also run by `py -I tools\harness\batch_next.py --selftest`)

Planted (tools\q\qtriage_selftest.py's graph and gather folder, no index), each through the real batch_next.next_run:
  1 an untriaged multi-batch code-first cf folder (batch.txt) hands NO batch to a reader: the refusal names `triage run`, exit 2 (main handed cf01_01)
  2 the same folder with --page (a system page citing the entry function): next runs triage run + heads itself and still hands nothing while units are
    pending; once the labeller's answers_01.txt is there the next call imports, applies, stores and hands the triaged batch out
  3 a folder triaged by hand (triage.tsv of this gather, applied lists) hands out without --page
  4 a single-batch code-first folder with batch.txt hands out untriaged
  5 a top-up folder (tuNN) and a gather planned with `--no-triage WHY` are never refused"""
import os
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.normpath(os.path.join(HERE, '..', 'q')))


def cases():
    import batch_next
    import qtriage
    import qtriage_selftest as qs
    ok = [True]

    def expect(name, cond, detail=''):
        print('%s  %s%s' % ('ok  ' if cond else 'FAIL', name, '' if cond else '   <- ' + str(detail)[-1500:]))
        ok[0] = ok[0] and bool(cond)

    def fake(args):
        if args[:2] == ['read', 'tool-read']:
            return 0, 'pg*: 8 member units: note-read 0, deep-read 0, tool-read 0, func-read 0, unread 0\nunread 0: 0 all-trivial or accessor (tool reading, no sheet), 0 need a sheet'
        return 0, 'role sheets: 0, 0 batches'

    saved = qtriage.SOURCE
    qtriage.SOURCE = qs.planted
    try:
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
            db, gate, pil = os.path.join(d, 'read.db'), os.path.join(d, 'gate'), os.path.join(d, 'pil')
            c = sqlite3.connect(db)
            c.execute('create table unit_read(id integer primary key, unit_id, purpose, confidence, because, missing, listing_needed, batch, model, when_, system, fun, verdict, v_note, v_source, v_when)')
            c.commit()
            c.close()

            def call(root, **kw):
                buf = []
                code = batch_next.next_run('pg', root, db=db, gate_dir=gate, run=fake, with_agent=False, out=buf.append, pilot_dir=pil, stp='TG', **kw)
                return code, '\n'.join(buf)

            # 1 + 2: next's own cf folder, untriaged
            r1 = os.path.join(d, 'r1')
            qs.gather(os.path.join(r1, 'cf01'))
            code, text = call(r1)
            expect('next: an untriaged multi-batch code-first cf folder hands no batch to a reader; the refusal names `triage run cf01`; exit 2',
                   code == 2 and 'as batch cf01_' not in text and 'triage run cf01' in text and 'no batch handed' in text, text)
            page = os.path.join(d, 'video_tron.md')
            with open(page, 'w') as fh:
                fh.write('# tron\nthe player entry sub_00000100 [C]\n')
            code, text = call(r1, page=page)
            hp = os.path.join(r1, 'cf01', qtriage.HEADS, 'heads_01.txt')
            expect('next --page: next runs `triage run` from the page\'s cited functions and writes the labeller\'s heads; pending units still hand nothing',
                   os.path.isfile(qtriage.path_of(os.path.join(r1, 'cf01'))) and os.path.isfile(hp) and 'pending 3' in text and 'as batch cf01_' not in text
                   and 'pending units' in text, text)
            with open(os.path.join(r1, 'cf01', qtriage.HEADS, 'answers_01.txt'), 'w') as fh:
                fh.write('6\tunrelated\tanother system\n7\ttouches\tthe dispatcher\n8\tunrelated\tmatch rules\n')
            code, text = call(r1, page=page)
            kept = sorted(ln.split('\t')[0] for n in os.listdir(os.path.join(r1, 'cf01')) if n.startswith('batch_list_')
                          for ln in open(os.path.join(r1, 'cf01', n)) if ln.strip())
            expect('next --page: with the answers there next imports, applies (core + touches kept), stores, and hands the triaged batch out',
                   'imported 3' in text and kept == ['1.txt', '2.txt', '4.txt', '7.txt'] and 'stored 8 labels for system video_tron' in text
                   and 'as batch cf01_01' in text, text)
            # 3: triaged by hand, no --page
            r3 = os.path.join(d, 'r3')
            g3 = os.path.join(r3, 'cf01')
            qs.gather(g3)
            qtriage.run('cf01', g3, '00000100', 'tron', out=lambda s: None, pages=[])
            os.makedirs(os.path.join(g3, qtriage.HEADS), exist_ok=True)
            with open(os.path.join(g3, qtriage.HEADS, 'answers_01.txt'), 'w') as fh:
                fh.write('6\tcore\tx\n7\tcore\tx\n8\tcore\tx\n')
            qtriage.import_answers('cf01', g3, out=lambda s: None)
            import qbatches
            per, qbatches.PER_BATCH = qbatches.PER_BATCH, 2         # several lists after apply: still a gather the gate looks at
            try:
                qtriage.apply('cf01', g3, out=lambda s: None)
            finally:
                qbatches.PER_BATCH = per
            code, text = call(r3)
            expect('next: a folder triaged by hand (several lists after apply) hands its pilot batch out without --page',
                   'as batch cf01_01' in text and 'PROBLEM' not in text, text)
            # 4: a single batch
            r4 = os.path.join(d, 'r4')
            g4 = os.path.join(r4, 'cf01')
            qs.gather(g4)
            os.remove(os.path.join(g4, 'batch_list_02'))
            code, text = call(r4)
            expect('next: a single-batch code-first folder with batch.txt hands out untriaged', 'as batch cf01_01' in text and 'triage' not in text, text)
            # 5: top-up and the bypass
            import triage_gate
            import batch_tool
            tu = {'name': 'tu05', 'kind': 'tu', 'path': os.path.join(r1, 'cf01'), 'batches': [('a', 'l', ['1.txt']), ('b', 'l', ['2.txt'])]}
            g5 = os.path.join(d, 'g5')
            qs.gather(g5)
            rec = batch_tool.pilot_record('g5k', g5, batch_tool.check_lists(g5)[0])
            expect('gate: a top-up folder and a gather passed with --no-triage are not refused; the untriaged gather is',
                   triage_gate.refusal(tu) is None and triage_gate.refusal(rec, 'selftest: on purpose') is None and triage_gate.refusal(rec), triage_gate.refusal(rec))
    finally:
        qtriage.SOURCE = saved
    return ok[0]


if __name__ == '__main__':
    good = cases()
    print('triage_gate selftest ' + ('PASSED' if good else 'FAILED'))
    sys.exit(0 if good else 1)
