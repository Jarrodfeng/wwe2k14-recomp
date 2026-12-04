r"""batch_topup (S112 lane LISTINGTOPUP): the top-up step of `batch_tool next` (tools\harness\batch_next.py) and its pilot hold.

  step          every unit of a STORED cf / rl batch whose latest reading says `listing needed: yes` and that no top-up answered or has out (tools\q\qreadtopup.py
                state `open`) is picked into the next folder tuNN (`q topup --units .. --out DIR`: one sheet a unit, the full decomp of what the reading asked for);
                its batches are handed out like any other (code-reader, stored with --deep), never held by a pilot (pilot_gate.state: a tu folder is open).
  pilot_blocked the pilot's blind audit prompt is withheld while a unit of the pilot batches is open or pending (its top-up unread); pilot_gate.verdict_from_grades
                and final_audit refuse on the same rule.
Selftest: tools\q\qreadtopup_selftest.py (drives batch_next.next_run with a planted store)."""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'q'))
import qreadtopup  # noqa: E402

KIND = 'tu'


def units_of(sheets):
    return {int(m.group(1)) for s in sheets for m in [re.match(r'(\d+)', s)] if m}


def waiting(folders, stored, db):
    """{unit: (state, reading)} of the units of the STORED cf / rl batches whose top-up is open or pending (step c passes them to the code-first re-pick as
    --skip-units: a re-read at the cut depth stored before the top-up's reading would answer the top-up unread)"""
    units = set()
    for f in folders:
        if f['kind'] in ('cf', 'rl'):
            for b, _l, sh in f['batches']:
                if b in stored:
                    units |= units_of(sh)
    return qreadtopup.blocking_db(db, units)


def step(out_root, db, folders, stored, out, run, pick, dry=False):
    """-> (new folder names, ok): the top-up pick for the open units of the stored cf / rl batches"""
    blk = waiting(folders, stored, db)
    op = sorted(u for u, (s, _r) in blk.items() if s == 'open')
    if not op:
        return [], True
    if dry:
        out('batch_next: --dry: would pick a top-up (the full listing) for %d units whose reading says `listing needed: yes`: %s' % (len(op), ' '.join(map(str, op))))
        return [], True
    name, good = pick(out_root, KIND, ['topup', '--units', ','.join(map(str, op)), '--db', db], out, run, 'top-up (listing needed)')
    return ([name] if name else []), good


def pilot_blocked(f, npil, db):
    """the hold text when a unit of the pilot batches still waits for its full listing, else None"""
    us = set()
    for _b, _l, sh in f['batches'][:npil]:
        us |= units_of(sh)
    return qreadtopup.gate_text(qreadtopup.blocking_db(db, us), 'pilot %s' % f['name'])
