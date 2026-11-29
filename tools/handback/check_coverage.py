r"""S111 COVREPORT: the `coverage` row of check.py: for every note of the diff (docs\research\**\*.md with a `## What I read` section) the line
`raw reads: N game functions beyond the maps (M in no page: ..); pages used: ..` of `q read coverage --note PATH` (tools\q\qreadcoverage.py).
A MEASUREMENT, never a gate: the row passes; a note with M > 0 adds a WARN note line (the units to map next). SKIP when the diff holds no such note or the
read / index stores are missing on this machine. Returns (verdict, reason, notes) for check.py's `check_coverage`."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
Q = os.path.normpath(os.path.join(HERE, '..', 'q'))


def notes_of(status, root):
    """the added / modified docs\\research notes of the change that hold a What I read section: [absolute path]"""
    out = []
    for p, st in sorted(status.items()):
        if st == 'D' or not p.startswith('docs/research/') or not p.endswith('.md'):
            continue
        f = os.path.join(root, p.replace('/', os.sep))
        if not os.path.isfile(f):
            continue
        try:
            txt = open(f, encoding='utf-8', errors='replace').read()
        except OSError:
            continue
        import_q()
        import qreadcoverage as C
        if C.has_section(txt):
            out.append(f)
    return out


def import_q():
    if Q not in sys.path:
        sys.path.insert(0, Q)


def judge(status, root, maps=None):
    import_q()
    import qreadcoverage as C
    files = notes_of(status, root)
    if not files:
        return 'SKIP', 'no note with a `## What I read` section in the diff', []
    try:
        maps = maps or C.Maps.real()
    except Exception as e:      # no read store / index on this machine: a measurement cannot run, it is not a finding
        return 'SKIP', 'maps unavailable (%s)' % str(e)[:120], []
    notes, warn = [], 0
    for f in files:
        line, info = C.analyse_note(f, maps, root)
        rel = os.path.relpath(f, root).replace('\\', '/')
        miss = sum(info['unmapped'].values())
        if miss:
            warn += 1
        notes.append('%s%s: %s' % ('WARN ' if miss else '', rel, line))
    return 'PASS', '%d note(s) measured, %d with game functions in no page (a measurement, not a gate)' % (len(files), warn), notes
