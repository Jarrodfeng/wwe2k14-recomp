r"""qanswer_batch (S111 QANSWER2): the standing held-out batch of `q answer` (the Opus review's "tool that would have caught this"). Run through the selftest:

    py -I tools\q\qanswer_selftest.py --batch [--only STEM ...] [--list]       (offline reads of the library; ~2-4 minutes; 0 game runs)

Every s110 / s111 settle note (a research note with a settled `## Answer`) is a case: its OWN report text (the text after `Report:` / `Question:` / `Brief:` in its
head, else its title after the first colon) is the symptom, and the note is HELD OUT (WWE_QROUTE_EXCLUDE = its stem: its claim rows, its fact chunks, the note itself).
`q answer` then runs on the rest of the library. Prints the LODGED count, and for each LODGED whether it is CONSISTENT with the held-out note:
  CONSISTENT      the winning candidates share a game FUNCTION with the held note's answer (its answer text, its lodged claim rows), or cite the held note's stem
                  or are of its FAMILY (ANSWER14, `family`): the held note names the winner's note (a follow-up / review / correction: DESKSKIN names DESKMODEL), the
                  winner's note names the held one, or the winner's text names a note the held one names (MATCULL and a section on MATBLOOD): one fix told twice
  NOT CONSISTENT  neither: the library answered the symptom with a cause the note does not carry. Each is printed (the list a person reads): it is either a
                  second true cause or a wrong LODGED (Rule 4).
The batch FAILS (exit 1) when the not-consistent count is above NOT_CONSISTENT_CEILING (set to the value measured after QANSWER2; lower it when it falls).
"""
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
NOT_CONSISTENT_CEILING = 0             # measured after ANSWERSTRONG (293 cases: LODGED 28, 28 consistent, 0 not; before it 31 / 28 / 3; ANSWER14: 34 / 29 / 5); lower it when it falls
SESSIONS = ('s110', 's111')
META = re.compile(r'\([^()]*\b(?:settle|probe|Opus|game runs?|S11\d)\b[^()]*\)', re.I)
UNSETTLED = re.compile(r'\bBLOCKED\b|\bblocked on\b|\bnot settled\b|\bunsettled\b|\bstill open\b', re.I)   # an answer that settles nothing is no case
MARK = re.compile(r'\b(?:Report|Question|Brief|Asked|Symptom)\s*:\s*(.+?)(?:\n\s*\n|\Z)', re.S)


def symptom_of(lines):
    """the report text of a note: after `Report:` / `Question:` / `Brief:` in its head, else its title after the first colon; '' when it has neither"""
    first = next((i for i, ln in enumerate(lines) if ln.startswith('## ')), len(lines))
    head = '\n'.join(lines[:first])
    m = MARK.search(head)
    if m:
        t = m.group(1)
    else:
        title = next((ln for ln in lines if ln.startswith('# ')), '')
        t = title.split(':', 1)[1] if ':' in title else ''
    t = re.sub(r'[`*]', '', ' '.join(t.split()))
    t = META.sub(' ', t)                                  # the title's process tag "(settle probe, Opus, 0 game runs)" is not part of what a person reports
    return ' '.join(t.split())[:500].strip()


def cases(A, qholdout):
    """-> [(stem, rel path, symptom, held fn keys set, held text)] over the s110 / s111 notes with a settled answer (no holdout in force)"""
    import qclaimview
    old = os.environ.pop(qholdout.ENV, None)
    try:
        notes = A.note_cands()
        rows = qclaimview.all_rows()
    finally:
        if old is not None:
            os.environ[qholdout.ENV] = old
    fset = A.G.funcs()
    by = {}
    for r in rows:
        fn = str(r.get('function') or r.get('address') or '')
        a = A.RE_ADDR.findall(fn) or []
        by.setdefault(qholdout.stem_of(r.get('note')), set()).update('sub_' + x.upper() for x in a)
    out = []
    for n in notes:
        if not any(('\\%s\\' % s) in n['where'] or ('/%s/' % s) in n['where'] for s in SESSIONS):
            continue
        lines = A.read_lines(os.path.join(A.ROOT, n['where'].replace('\\', os.sep)))
        sym = symptom_of(lines or [])
        if not sym or UNSETTLED.search(n['text'] or ''):
            continue                                     # no report, or a held note with no settled cause to be consistent with (IMPEDIT: "blocked on crash PCs")
        held = A.G.fkeys(n['keys'], fset) | A.G.fkeys(by.get(n['stem'], set()), fset)
        out.append((n['stem'], n['where'], sym, held, n['text']))
    return out


_NOTES = {}                                              # stem -> path of every research note (read once)
_REFS = {}                                               # stem -> the note stems its file names


def refs_of(A, qholdout, stem):
    """the research-note stems a note's file names (its first 260 lines): `docs\\research\\s111\\MATBLOOD.md`, a bare ALL-CAPS stem such as DESKMODEL"""
    if not _NOTES:
        import glob
        for p in glob.glob(os.path.join(A.ROOT, 'docs', 'research', '**', '*.md'), recursive=True):
            _NOTES[qholdout.stem_of(p)] = p
    if stem not in _REFS:
        text = ''                                        # the WHOLE note (S111: read_lines' 260-line head missed CATORDER citing PROPORDER further down)
        if stem in _NOTES:
            try:
                with open(_NOTES[stem], encoding='utf-8', errors='replace') as fh:
                    text = fh.read()
            except OSError:
                pass
        _REFS[stem] = refs_in(A, text, stem)
    return _REFS[stem]


def refs_in(A, text, own=''):
    return {t for t in re.findall(r'\b[A-Z][A-Z0-9_-]{3,}\b', text) if t in _NOTES and t != own}


def family(A, qholdout, c, stem):
    """ANSWER14: c is of the held note's FAMILY when the two are one fix told twice: the held note names the winner's note (a follow-up, a review, a correction:
    DESKSKIN names DESKMODEL), the winner's note names the held one (CATORDER names PROPORDER), or the winner's text (a section) names a note the held one names"""
    mine = refs_of(A, qholdout, stem)
    w = c['where']
    cs = qholdout.stem_of(w.split(':')[0]) if (c['kind'] != 'section') else ''
    if cs and (cs in mine or stem in refs_of(A, qholdout, cs)):
        return True
    return bool(refs_in(A, c['text'], stem) & mine)


def consistent(res, stem, held, A=None, qholdout=None):
    for c in res['top']:
        if (c.get('fk') or set()) & held or stem.lower() in (c['where'] + ' ' + c['text']).lower():
            return True
        if A is not None and family(A, qholdout, c, stem):
            return True
    return False


def main(argv):
    import qanswer as A
    import qclaimview
    import qholdout
    only = [a for a in argv if not a.startswith('--')]
    t0 = time.time()
    cs = cases(A, qholdout)
    if only:
        cs = [c for c in cs if c[0] in only]
    if '--list' in argv:
        for c in cs:
            print('%-24s %s' % (c[0], c[2][:120]))
        return 0
    leads = A.G.load_leads()
    fset = A.G.funcs()
    counts = {}
    lodged, notcons = [], []
    old = os.environ.get(qholdout.ENV)
    try:
        for stem, where, sym, held, _txt in cs:
            os.environ[qholdout.ENV] = stem
            rows = qclaimview.all_rows()
            notes = A.note_cands()
            T = A.terms_of(sym)
            sections = A.section_cands(T) if T else []
            res = A.analyse(sym, rows, notes, sections, funcs=fset, leads=leads)
            counts[res['verdict']] = counts.get(res['verdict'], 0) + 1
            if res['verdict'] == 'LODGED':
                for c in res['top']:
                    c.setdefault('fk', A.G.fkeys(c['keys'], fset))
                ok = consistent(res, stem, held, A, qholdout)
                lodged.append((stem, ok))
                if not ok:
                    notcons.append((stem, res['top'][0]['where'], res['top'][0]['line'][:110], res.get('basis', '')))
    finally:
        if old is None:
            os.environ.pop(qholdout.ENV, None)
        else:
            os.environ[qholdout.ENV] = old
    n = len(cs)
    print('batch: %d settle notes (%s) held out one at a time, own report as the symptom, %.0f s' % (n, '/'.join(SESSIONS), time.time() - t0))
    print('verdicts: ' + ', '.join('%s %d' % kv for kv in sorted(counts.items())))
    print('LODGED %d: %d consistent with the held-out note, %d NOT consistent' % (len(lodged), sum(1 for _, o in lodged if o), len(notcons)))
    for s, w, ln, basis in notcons:
        print('  NOT CONSISTENT  held %-22s -> %s%s  %s' % (s, w, ' [%s]' % basis if basis else '', ln))
    bad = len(notcons) > NOT_CONSISTENT_CEILING
    print('%s: not-consistent %d vs ceiling %d' % ('FAIL' if bad else 'ok', len(notcons), NOT_CONSISTENT_CEILING))
    return 1 if bad else 0
