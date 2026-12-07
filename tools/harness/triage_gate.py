r"""S115 TRIAGEGATE: the ONE triage check, at the hand-off of batches to readers (tools\harness\pilot_gate.py pilot_step, the code path both
`batch_tool plan KIND --sheets DIR` and `batch_tool next` hand batches through), and `next`'s own triage of its cfNN folders.

The S115 TRIAGE review (docs\research\s115\TRIAGE.md, finding 4): the gate sat in batch_tool.plan only, and `next` plans its folders with
plan(..., pilot=False), so its cfNN gathers (`q read pick --unread PREFIX --code-first`, batch.txt, several batches) reached readers untriaged.
Now pilot_step asks `refusal` before it hands anything out; a refused folder hands NO batch (pilot_step returns the state 'triage').

Which folder is gated (applies): not a top-up (kind tu), more than one batch, code-first sheets, DIR\batch.txt present (a gather). A single-batch
folder, a role folder and a top-up pass untriaged, as plan's gate let them. `plan ... --no-triage "WHY"` passes a gather on purpose; pilot_step
prints `triage skipped on purpose: WHY` (the record plan printed before).

`next --page FILE` (the system page the pass serves): prepare() triages each gated cfNN folder by tool, so the loop stays mechanical:
  the entries = every function the page cites (`sub_X` / `0x82XXXXXX`, tools\q\qprio.py CITE_RX), the system = the page's file stem, the page
  = FILE (its cited units are kept); `triage run` when the folder has no triage of THIS gather, then `triage heads` when units are pending
  (the triage-labeller's input), `triage import` once answers_NN.txt are there, and `triage apply` + `triage store` (the read store next uses)
  once nothing is pending. Without --page, the refusal names the `triage run` call to make by hand.
Selftest: tools\harness\triage_gate_selftest.py (also run by `batch_next.py --selftest`)."""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
QDIR = os.path.normpath(os.path.join(HERE, '..', 'q'))
if QDIR not in sys.path:
    sys.path.insert(0, QDIR)
import qtriage  # noqa: E402


def applies(f):
    """f = {name, kind, path, batches [(batch name, list, [sheets])]}: is it a gather the triage gates?"""
    if f.get('kind') == 'tu' or len(f['batches']) <= 1:
        return False
    if not os.path.isfile(os.path.join(f['path'], 'batch.txt')):
        return False
    return qtriage.is_code_first(f['path'], f['batches'][0][2][:3])


def refusal(f, no_triage=None):
    """-> None (hand it out) or the problem text (hand out nothing)"""
    if no_triage or not applies(f):
        return None
    why = qtriage.gate(f['path'], f['batches'])
    if why and 'triage run KIND' in why:
        why = why.replace('triage run KIND', 'triage run %s' % f['name'])
    return why


def page_entries(page):
    """the functions a system page cites, as `--from` text ('' when it cites none)"""
    import qprio
    with open(page, encoding='utf-8', errors='replace') as fh:
        text = fh.read()
    seen = []
    for a1, a2 in qprio.CITE_RX.findall(text):
        a = '0x%s' % (a1 or a2).upper()
        if a not in seen:
            seen.append(a)
    return ','.join(seen)


def system_of(page):
    return os.path.splitext(os.path.basename(page))[0]


def prepare(f, page, db=None, out=print, dry=False):
    """`next --page FILE`: the tool steps of the triage of one gated folder. -> True when it changed the folder's lists (rescan)"""
    if page is None or not applies(f) or refusal(f) is None:
        return False
    folder, kind = f['path'], f['name']
    head, rows = qtriage.read_record(folder)
    try:
        if rows is None or head.get('gather') != qtriage.gather_stamp(folder):
            ents = page_entries(page)
            if not ents:
                out('batch_next: PROBLEM: %s cites no function (sub_X / 0x82XXXXXX): no entries to triage %s from' % (page, kind))
                return False
            out('batch_next: triage %s from the %d functions %s cites (system %s)' % (kind, ents.count(',') + 1, os.path.basename(page), system_of(page)))
            qtriage.run(kind, folder, ents, system_of(page), dry=dry, out=out, pages=[page])
            if dry:
                return False
            head, rows = qtriage.read_record(folder)
            if any(r['label'] == 'pending' for r in rows):
                qtriage.heads(kind, folder, out=out)
        if dry:
            return False
        if any(r['label'] == 'pending' for r in rows):
            hd = os.path.join(folder, qtriage.HEADS)
            if any(re.match(r'answers_\d+\.txt$', n) for n in (os.listdir(hd) if os.path.isdir(hd) else ())):
                qtriage.import_answers(kind, folder, out=out)
                head, rows = qtriage.read_record(folder)
        if any(r['label'] == 'pending' for r in rows):
            return False
        qtriage.apply(kind, folder, out=out)
        qtriage.store(kind, folder, db, out=out)
        return True
    except (qtriage.TriageError, ValueError) as e:
        out('batch_next: PROBLEM: the triage of %s: %s' % (kind, e))
        return False
