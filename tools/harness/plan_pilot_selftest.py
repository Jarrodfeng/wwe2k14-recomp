r"""S115 PILOTPLAN: the cases of `batch_tool plan KIND --sheets DIR` on a gather folder made with `q read pick --from ...` (not a cfNN folder of `batch_tool next`).
Called by batch_tool.selftest (`py -I tools\harness\batch_tool.py --selftest`) with its expect / collect and temp folder. Through the real hooks: batch_tool.plan,
pilot_gate.store_refusal, pilot_gate.verdict_from_grades, and `q read store --deep` as a real CLI run. The pilot folder (pilot_gate.PILOT_DIR) and the read store
(batch_tool.READ_DB) are pointed at the temp folder for the run and put back after.
  1 plan writes KIND.pilot_blind.json (the sample drawn as `next` draws it: pilot_gate.sample of batch 01's units, seeded by the name) and KIND.gate.json; batch 02 withheld
  2 the store gate refuses KIND_02 before a verdict (pilot_gate.store_refusal and the real `q read store`), KIND_01 stores
  3 once batch 01 is stored and measure printed GO: the labels file is written, the audit prompt printed, batch 02 still withheld (GO alone does not release)
  4 a grades file with 2 WRONG: the verdict is STOP (exit 1); store and prompts stay locked
  5 a passing grades file: exit 0; KIND_02 stores; plan prints every batch
  6 a top-up folder (tuNN) is never a pilot: no gate, no blind file"""
import json
import os
import sqlite3
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
Q = os.path.join(os.path.dirname(HERE), 'q', 'q.py')


def _folder(path, lists, head='code-first sheet (unit %d): q'):
    os.makedirs(path)
    for nn, units in enumerate(lists, 1):
        for u in units:
            with open(os.path.join(path, '%d.txt' % u), 'w') as f:
                f.write(head % u + '\n')
        with open(os.path.join(path, 'batch_list_%02d' % nn), 'w') as f:
            f.write(''.join('%d.txt\tunit %d\t10 B\ttier 1: entry\n' % (u, u) for u in units))


def cases(expect, collect, d):
    import batch_tool
    import pilot_gate
    gate, pil, db = os.path.join(d, 'pp_gate'), os.path.join(d, 'pp_pil'), os.path.join(d, 'pp_read.db')
    saved = (pilot_gate.PILOT_DIR, batch_tool.READ_DB)
    pilot_gate.PILOT_DIR, batch_tool.READ_DB = pil, db
    try:
        folder = os.path.join(d, 'gather', 'cfA')
        _folder(folder, [list(range(500, 512)), [600], [601], [602]])
        # 1
        code, text = collect(batch_tool.plan, 'tronQ', folder, gate_dir=gate, expect=15)      # S115 REACHGUARD: the estimate is required on the first plan
        blind = pilot_gate._load(pilot_gate.fname('tronQ', 'pilot_blind', pil)) or {}
        expect('plan --from gather: writes KIND.pilot_blind.json with batch 01\'s sample drawn as `next` draws it (10 of 12, seeded by the name) and KIND.gate.json',
               code == 0 and blind.get('units') == pilot_gate.sample(range(500, 512), 'tronQ') and len(blind.get('units', [])) == 10 and blind.get('batch') == 'tronQ_01'
               and os.path.exists(pilot_gate.fname('tronQ', 'gate', pil)), (code, blind, text))
        expect('plan --from gather: only the pilot batch is printed', 'as batch tronQ_01' in text and 'as batch tronQ_02' not in text and 'withheld' in text, text)
        # 2
        rf = lambda b: pilot_gate.store_refusal(b, pil)
        expect('store gate: KIND_02 (and role_KIND_03) refused before the verdict, naming `pilot-verdict KIND`; KIND_01 and an ungated name store',
               rf('tronQ_02') and 'pilot-verdict tronQ --grades' in rf('tronQ_02') and rf('role_tronQ_03') and rf('tronQ_01') is None and rf('troncorrect_02') is None, rf('tronQ_02'))
        ans = os.path.join(d, 'pp_a.txt')
        with open(ans, 'w') as fh:
            fh.write('## 600.txt\nunit: 600\npurpose: x | confidence: medium | because: b\nsystem: audio\nmissing: m\nlisting needed: no\n')
        res = {}
        for b in ('tronQ_02', 'tronQ_01'):
            res[b] = subprocess.run([sys.executable, '-I', Q, 'read', 'store', ans, '--batch', b, '--model', 'm', '--deep', '--db', os.path.join(d, 'pp_e2e.db')],
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=dict(os.environ, WWE_PILOT_DIR=pil))
        expect('q read store (real CLI): tronQ_02 refused before the verdict, tronQ_01 stores',
               res['tronQ_02'].returncode == 1 and 'REFUSED (pilot gate)' in res['tronQ_02'].stdout and res['tronQ_01'].returncode == 0,
               (res['tronQ_02'].stdout[-300:], res['tronQ_01'].stdout[-300:]))
        # 3
        c = sqlite3.connect(db)
        c.execute('create table unit_read(id integer primary key, unit_id, purpose, confidence, because, missing, listing_needed, batch, model, when_, system, fun, verdict, v_note, v_source, v_when)')
        for u in range(500, 512):
            c.execute('insert into unit_read(unit_id,purpose,confidence,listing_needed,batch,model,when_,system) values (?,?,?,?,?,?,?,?)',
                      (u, 'purpose of %d' % u, 'medium', 0, 'tronQ_01', 'm', '2026-12-06 00:00:00', 'tron'))
        c.commit()
        c.close()
        # review (coordinator's decision): the labels are written when the audit prompt prints, not at the first plan after the reader's store
        _c, text = collect(batch_tool.plan, 'tronQ', folder, gate_dir=gate)
        expect('plan after batch 01 is stored but before measure GO: no labels file yet (the verifier and the top-up come first)',
               not os.path.exists(pilot_gate.fname('tronQ', 'pilot_labels', pil)) and 'step 1 (blind)' not in text, text)
        u0, u1 = blind['units'][0], blind['units'][1]
        c = sqlite3.connect(db)            # the verifier (PART2_PLAN 3.2 step 3) stores the corrected reading of one sampled unit later
        c.execute('insert into unit_read(unit_id,purpose,confidence,listing_needed,batch,model,when_,system) values (?,?,?,?,?,?,?,?)',
                  (u0, 'verified purpose of %d' % u0, 'medium', 0, 'troncorrect_01', 'm', '2026-12-06 01:00:00', 'tron'))
        c.commit()
        c.close()
        os.makedirs(gate, exist_ok=True)
        with open(batch_tool.verdict_path('tronQ_01', gate), 'w') as f:
            f.write('GO\n')
        code, text = collect(batch_tool.plan, 'tronQ', folder, gate_dir=gate)
        labels = pilot_gate._load(pilot_gate.fname('tronQ', 'pilot_labels', pil)) or {}
        expect('plan after batch 01 is stored and GO: the labels file holds each sampled unit\'s BEST reading (the verifier\'s troncorrect_01 text over the '
               'reader\'s) and the audit prompt names pilot-verdict',
               sorted(int(u) for u in labels) == blind.get('units') and labels.get(str(u0)) == 'verified purpose of %d' % u0
               and labels.get(str(u1)) == 'purpose of %d' % u1 and 'pilot-verdict tronQ --grades' in text, (labels, text))
        expect('plan: measure GO alone does not release batch 02 (the pilot verdict is missing)', 'as batch tronQ_02' not in text and 'withheld' in text, text)

        def grades(kinds, name):
            p = os.path.join(d, name)
            with open(p, 'w') as fh:
                json.dump([{'unit': u, 'grade': k, 'note': ''} for u, k in zip(blind['units'], kinds)], fh)
            return p
        # 4
        msgs = []
        code = pilot_gate.verdict_from_grades('tronQ', grades(['RIGHT'] * 8 + ['WRONG'] * 2, 'pp_stop.json'), pil, out=msgs.append, audit_db=db)
        _c, text = collect(batch_tool.plan, 'tronQ', folder, gate_dir=gate)
        expect('pilot-verdict: 2 WRONG fails (exit 1); the store gate and plan stay locked', code == 1 and 'STOP' in '\n'.join(msgs) and rf('tronQ_02')
               and 'as batch tronQ_02' not in text, (msgs, text))
        # 5
        code = pilot_gate.verdict_from_grades('tronQ', grades(['RIGHT'] * 9 + ['PARTLY'], 'pp_pass.json'), pil, out=msgs.append, audit_db=db)
        _c, text = collect(batch_tool.plan, 'tronQ', folder, gate_dir=gate)
        expect('pilot-verdict: 9 RIGHT, 1 PARTLY passes (exit 0); KIND_02..04 store and plan prints every batch',
               code == 0 and rf('tronQ_02') is None and rf('tronQ_04') is None and all('as batch tronQ_0%d' % i in text for i in (1, 2, 3, 4)) and 'withheld' not in text, (msgs, text))
        # 6
        tu = os.path.join(d, 'gather', 'tu03')
        _folder(tu, [[700], [701]], head='top-up sheet (unit %d)')
        _c, text = collect(batch_tool.plan, 'trontu03', tu, gate_dir=gate)
        expect('plan: a top-up folder (tuNN) is no pilot: no gate, no blind file', not os.path.exists(pilot_gate.fname('trontu03', 'gate', pil))
               and not os.path.exists(pilot_gate.fname('trontu03', 'pilot_blind', pil)), text)
        # 7 (review): a top-up folder is known by its sheets (qreadtopup.HEAD, the head `q topup --out DIR` writes), whatever DIR is named
        import qreadtopup
        tx = os.path.join(d, 'gather', 'topup_render')
        _folder(tx, [[710], [711]], head=qreadtopup.HEAD)
        _c, text = collect(batch_tool.plan, 'rtopup', tx, gate_dir=gate)
        expect('plan: a top-up folder not named tuNN (sheets with the TOP-UP head) is no pilot: no gate, no blind file, both batches printed',
               not os.path.exists(pilot_gate.fname('rtopup', 'gate', pil)) and not os.path.exists(pilot_gate.fname('rtopup', 'pilot_blind', pil))
               and 'pilot-verdict' not in text, text)
    finally:
        pilot_gate.PILOT_DIR, batch_tool.READ_DB = saved
