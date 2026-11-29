#!/usr/bin/env python3
r"""S112 BATCHSPLIT: the ONE splitter of a pick's sheets into labelling batches (Jarrod, 2026-11-29: "Passing by hand isn't good you should update the code too").

A pick (`q read pick --feed / --from / --callers-of / --range / --all / --reread / --units / --no-page / --slim / --vote / --decomp / --weak`,
`q ours sheet --queue`) writes its sheets and the full list DIR/batch.txt (the lines the main session reads); it then hands the same rows to this
module, which writes DIR/batch_list_NN (NN from 01, same line columns as batch.txt, first tab column = the sheet file) that
`py -I tools\harness\batch_tool.py plan KIND --sheets DIR` turns into one labeller prompt per list.

Two limits, a batch closes when the next sheet would break either:
  PER_BATCH = 90   sheets per batch (the only place the number lives; Jarrod expects 90 for slim sheets)
  BUDGET    = 250_000  bytes of sheet text per batch (~60k tokens: what a Sonnet labeller reads in one go and still answers every sheet)
Why 250 KB (sizes of the sheet sets in out\ measured S112, bytes per sheet): slim / page-less sheets (s111 cacsheets, r100, nopage, unpaged) median 300-650,
p90 600-2200, so 90 of them are 30-110 KB and the count limit binds (90 sheets). Normal sheets (s110 allB..D, feedB, deepen) median 1.7-4.4 KB, capped at 12.5 KB:
90 would be 150-400 KB, so the budget cuts them to ~55-90 a batch. Deep-read sheets (deepen3, routemiss: median 4-19 KB, up to 25-44 KB) come to ~12-60 a batch.
A single sheet over the budget is its own batch, with a warning line (never dropped, never merged).
Interface (for other tools, e.g. a shader sheet tool): rows = [(line, nbytes)] in the order to be read, line = the batch.txt line (first tab column = the sheet);
`write_lists(outdir, rows) -> [list paths]`. Streaming (q ours sheet): `Splitter().add(row) -> a closed batch or None`, `.flush()`.
Selftest: py -I tools\q\qbatches.py --selftest. Stdlib only."""
import os
import re
import sys
import tempfile

PER_BATCH = 90
BUDGET = 250_000
# S112 DEEPSHEET2: a per-kind budget. A code-first sheet (qreadcodefirst.py: the decomp of the 3 biggest functions first) must have every decomp READ, not skimmed:
# the 370 render100 code-first sheets measured: median 2.5 KB, mean 4.7 KB, p90 14 KB, max 27 KB (1.73 MB in all). 120 KB = ~33k tokens a labeller, 15 batches of 6-40
# sheets for the 370 (the most-called units, the biggest, come first). The general 250 KB put 25-60 deep sheets in a batch and labellers reported reading decomp
# bodies on 8 of 54 (batch 07).
CODEFIRST_BUDGET = 120_000
KIND_BUDGET = {'codefirst': CODEFIRST_BUDGET}
LIST_RX = re.compile(r'^batch_list_\d+$')


def list_name(k):
    """k from 1 -> batch_list_NN"""
    return 'batch_list_%02d' % k


class Splitter:
    """incremental: add((line, nbytes)) -> the batch it just closed (list of rows) or None; flush() -> the open batch or None"""

    def __init__(self, per_batch=None, budget=None, warn=None):
        self.per = per_batch or PER_BATCH
        self.budget = budget or BUDGET
        self.warn = warn or (lambda m: print(m, file=sys.stderr))
        self.cur, self.size = [], 0

    def add(self, row):
        line, nbytes = row
        closed = None
        if self.cur and (len(self.cur) >= self.per or self.size + nbytes > self.budget):
            closed = self.flush()
        if nbytes > self.budget:
            self.warn('qbatches: WARNING: sheet %s is %d B, over the %d B batch budget: it is a batch by itself' % (line.split('\t')[0], nbytes, self.budget))
        self.cur.append((line, nbytes))
        self.size += nbytes
        return closed

    def flush(self):
        out, self.cur, self.size = self.cur, [], 0
        return out or None


def split(rows, per_batch=None, budget=None, warn=None):
    """rows [(line, nbytes)] -> [[row, ...], ...] (an over-budget sheet closes the batch before it and is alone)"""
    sp = Splitter(per_batch, budget, warn)
    out = []
    for r in rows:
        b = sp.add(r)                           # an over-budget sheet closes the open batch, and the next sheet closes it again: it stays alone
        if b:
            out.append(b)
    b = sp.flush()
    if b:
        out.append(b)
    return out


def write_batch(outdir, k, batch):
    """one batch -> its list path (the line text as given, one per sheet)"""
    p = os.path.join(outdir, list_name(k))
    with open(p, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write(''.join(ln.rstrip('\n') + '\n' for ln, _b in batch))
    return p


def clear_lists(outdir):
    """a pick into an old folder must not leave the last pick's lists behind"""
    for n in os.listdir(outdir):
        if LIST_RX.match(n):
            os.remove(os.path.join(outdir, n))


def write_lists(outdir, rows, per_batch=None, budget=None, warn=None, say=True, kind=None):
    """rows [(line, nbytes)] -> [list paths]; clears the folder's old batch_list_NN first, prints one line (batches, sheets, bytes).
    kind: a sheet kind with its own budget (KIND_BUDGET), used when no budget is given"""
    budget = budget or KIND_BUDGET.get(kind)
    os.makedirs(outdir, exist_ok=True)
    clear_lists(outdir)
    bs = split(rows, per_batch, budget, warn)
    paths = [write_batch(outdir, k, b) for k, b in enumerate(bs, 1)]
    if say and bs:
        print('batches: %d lists batch_list_01..%02d in %s (%s sheets each; max %d sheets / %d B per batch)' % (
            len(bs), len(bs), outdir, '/'.join(str(len(b)) for b in bs[:6]) + ('/...' if len(bs) > 6 else ''), per_batch or PER_BATCH, budget or BUDGET))
    return paths


def lines_of(outdir, size_col=None):
    """rows from DIR/batch.txt when the caller only has the file: bytes from the sheet file's size (size_col unused: the file is the truth)"""
    rows = []
    with open(os.path.join(outdir, 'batch.txt'), encoding='utf-8') as fh:
        for ln in fh:
            ln = ln.rstrip('\n')
            f = ln.split('\t')[0]
            p = os.path.join(outdir, f)
            if ln and os.path.isfile(p):
                rows.append((ln, os.path.getsize(p)))
    return rows


def selftest():
    fails = []

    def check(ok, what):
        print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
        if not ok:
            fails.append(what)
    quiet = lambda m: None
    mk = lambda n, b: [('%d.txt\tunit %d' % (i, i), b) for i in range(n)]
    sz = lambda bs: [len(b) for b in bs]
    check(sz(split(mk(PER_BATCH, 300), warn=quiet)) == [PER_BATCH], '%d small sheets -> 1 batch' % PER_BATCH)
    check(sz(split(mk(PER_BATCH + 1, 300), warn=quiet)) == [PER_BATCH, 1], '%d small sheets -> 2 batches' % (PER_BATCH + 1))
    heavy = BUDGET // 5 + 1
    bs = split(mk(30, heavy), warn=quiet)
    check(sz(bs) == [4] * 7 + [2] and all(sum(b for _l, b in x) <= BUDGET for x in bs), '30 heavy sheets (%d B) split by bytes: 4 a batch' % heavy)
    warns = []
    rows = mk(3, 300) + [('big.txt\tunit 9', BUDGET + 1)] + mk(2, 300)
    bs = split(rows, warn=warns.append)
    check(sz(bs) == [3, 1, 2] and bs[1][0][0].startswith('big.txt') and len(warns) == 1 and 'big.txt' in warns[0], 'a sheet over the budget is its own batch, with one warning')
    check(split([], warn=quiet) == [], 'no rows -> no batch')
    with tempfile.TemporaryDirectory() as d:
        open(os.path.join(d, 'batch_list_07'), 'w').close()
        ps = write_lists(d, mk(PER_BATCH + 5, 300), warn=quiet, say=False)
        names = sorted(n for n in os.listdir(d) if LIST_RX.match(n))
        with open(ps[1], encoding='utf-8') as fh:
            second = fh.read().splitlines()
        check(names == ['batch_list_01', 'batch_list_02'] and len(second) == 5 and second[0].startswith('%d.txt\t' % PER_BATCH),
              'write_lists: batch_list_NN from 01, the old list gone, the line text kept')
    check(PER_BATCH == 90, 'PER_BATCH is 90')
    return 1 if fails else 0


if __name__ == '__main__':
    if '--selftest' in sys.argv:
        sys.exit(selftest())
    print(__doc__)
