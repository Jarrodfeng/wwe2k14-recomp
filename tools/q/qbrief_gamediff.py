r"""qbrief_gamediff (S111 FIELDJOIN): the `gamediff` section of q brief: the leads of `q gamediff` (DIFFERS / MISSING / UNREAD, out\harness\gamediff_leads.txt, already
ranked by visibility) whose page, function names, field or game address match the symptom's words or the named leads. Rank 1 in the pack.

    py -I tools\q\qbrief_gamediff.py --words W ... [--leads sub_X ...] [--cap N] [--file FILE]

A lead matches a word when the lowercase word (4+ letters) is a substring of the lead line (the page, our function and file-less names, the game function, the field
label); a named sub_X / 0xADDR matches the lead's game function. Best match first (matches, then the table's own order), at most CAP (8) lines. No table = one
line saying how to make it (q gamediff). Nothing is run.
"""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
if HERE not in sys.path:                             # run as a script with -I: its own folder is not on the path (qgamediff_fresh, qgamediff)
    sys.path.insert(0, HERE)
OUT_REBUILDS = {'out/harness/gamediff_leads.txt': 'qgamediff_fresh.refresh'}   # out_reader_lint: the reader brings it up to date
CAP = 8
MAX_FIELDS = 6                 # fields named in one grouped UNREAD line
STOP = frozenset('this that with from does have when then they them were been into only also stays fixed still same wrong never always game read ours leads field fields'.split())
UNREAD_RE = re.compile(r'^Lead \(not probed\): UNREAD (\S+) vs (\S+)( \(.*?\))? \[(.*?)\]: (g:[0-9A-Fa-f]{8})(\+\d+) is read by the game \((.*?)\), never by \S+ or its callees \((.*?); q gamediff\)\.$')


def group(rows):
    """one line per (function of ours, game function) for the UNREAD leads of a pair (the table has one lead per field): `+160, +164, +200 (read by sub_X) never read`"""
    out, at = [], {}
    for r in rows:
        m = UNREAD_RE.match(r)
        if not m:
            out.append(r)
            continue
        k = (m.group(1), m.group(2), m.group(5))
        if k not in at:
            at[k] = [len(out), m, []]
            out.append(None)
        at[k][2].append((m.group(6), ', '.join(m.group(7).split(', ')[:2])))
    for k, (i, m, fs) in at.items():
        out[i] = ('Lead (not probed): UNREAD %s vs %s%s [%s]: %s %s%s never read by ours or its callees (%d fields; %s; q gamediff).'
                  % (m.group(1), m.group(2), m.group(3) or '', m.group(4), k[2], ', '.join('%s (%s)' % f for f in fs[:MAX_FIELDS]),
                     ', +%d more' % (len(fs) - MAX_FIELDS) if len(fs) > MAX_FIELDS else '', len(fs), m.group(8)))
    return out


def leads_path(root=ROOT):
    p = os.path.join(root, 'out', 'harness', 'gamediff_leads.txt')
    if os.path.exists(p):
        return p
    try:
        import qgamediff
        return os.path.join(qgamediff.main_root(), 'out', 'harness', 'gamediff_leads.txt')
    except Exception:       # noqa: BLE001
        return p


def select(rows, words, named=(), cap=CAP):
    """rows: lead lines or dicts with a 'lead' key (the table's order is its rank); -> the matching ones, best first, at most cap"""
    ws = [w.lower() for w in words if len(w) >= 4 and w.lower() not in STOP]
    ns = [re.sub(r'^0x', 'sub_', n).lower() for n in named]
    scored = []
    for i, r in enumerate(rows):
        text = (r['lead'] if isinstance(r, dict) else r).lower()
        sc = sum(1 for w in set(ws) if w in text) + 3 * sum(1 for n in set(ns) if n in text)
        if sc:
            m = re.search(r'\((\d+) fields;', text)       # a grouped UNREAD line: the fewer fields, the closer the replacement, the more specific the lead
            scored.append((-sc, int(m.group(1)) if m else 3, i, r['lead'] if isinstance(r, dict) else r))
    scored.sort()
    return [x[3] for x in scored[:cap]]


def main(argv):
    ap = argparse.ArgumentParser(prog='qbrief_gamediff')
    ap.add_argument('--words', nargs='*', default=[])
    ap.add_argument('--leads', nargs='*', default=[])
    ap.add_argument('--cap', type=int, default=CAP)
    ap.add_argument('--file')
    a = ap.parse_args(argv)
    if not a.file:
        import qgamediff_fresh                       # out\ is scratch: the table is brought up to date (cached, ~1 s warm), never assumed made
        qgamediff_fresh.refresh()
    p = a.file or leads_path()
    try:
        with open(p, encoding='utf-8') as f:
            rows = [ln.rstrip('\n') for ln in f if ln.startswith('Lead (not probed): ')]
    except OSError:
        print('gamediff: no lead table (%s); make it: py tools\\q\\q.py gamediff' % p)
        return 0
    got = select(group(rows), a.words, a.leads, a.cap)
    print('gamediff leads matching the symptom: %d of %d (DIFFERS / MISSING / UNREAD; table: %s)' % (len(got), len(rows), os.path.basename(p)))
    for g in got:
        print('  ' + g)
    if not got:
        print('  none; the whole table: py tools\\q\\q.py gamediff --top 30')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
