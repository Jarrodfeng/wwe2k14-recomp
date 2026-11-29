r"""qsettled: what the lodged [C] claims already say, for `q brief` (FASTSETTLE), `q gapsort` and `q read show` / `q read unit` (GAPCLOSE).

    py -I tools\q\qsettled.py [--units N ..] [--leads sub_X|0xADDR ..] [--words W ..]      (the brief's ALREADY SETTLED lines)

THE ONE COLUMN. A claim row of a probe note carries the structured field `settled=COVERED|HABIT|DIFFERS` (tools\handback\claims.py; lodged as the
db\claims field `settled`, [C] rows only; `verdict=` is the seam column, not this). `settled_rows` is the one reading of it: the LIVE [C] rows
(qclaimview: superseded rows hidden, holdout rows excluded) that carry it. The prose of a claim is never read for a verdict.

(1) BRIEF (S111 FASTSETTLE). A probe re-found lodged claims for 124 s of a 187 s settle (EGAP1). When live [C] claims already sit on the functions /
    units the question NAMES, the pack opens with them: the claim, its note, its mark (and its `settled` verdict when the row carries one), best
    first: a row with a verdict, then the most words shared with the question, then the newest. The probe confirms each with one look and finishes
    with tools\handback\confirm_note.py. Only leads the TEXT names count: the `q route` guesses are not "settled" evidence.

(2) GAPSORT (S111 GAPCLOSE). `verdicts()` gives {function address: [(settled, note stem, claim)]}; `decide(funcs, verdicts)` the verdict of a unit's
    functions: any DIFFERS -> 'lead' (the gap stays), else any COVERED / HABIT -> 'settled', else None. tools\q\qgapsort.py moves an E unit to S.

(3) CONTRADICTED READING. `reading_flags(unit, reading)`: a live [C] claim on a function of the unit whose denial windows deny words of the stored
    reading (tools\lint\claim_clash_lint.py reading_denied, the clash lint's own denial test on the same word windows). The line names the note.

Stdlib only; reads db\claims and the units store; 0 game runs.
"""
import importlib.util
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..'))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qclaimview as CV  # noqa: E402

CAP = 8
SETTLED = ('COVERED', 'HABIT', 'DIFFERS')
STOP = {'the', 'and', 'for', 'with', 'what', 'this', 'that', 'from', 'unit', 'units', 'settle', 'bucket', 'does', 'why', 'how', 'its', 'are', 'not'}
_LINT = []


def words_of(s):
    return {w for w in re.findall(r'[a-z][a-z0-9_]{2,}', str(s).lower()) if w not in STOP}


def _lint():
    """tools\\lint\\claim_clash_lint.py, loaded by path (the denial test lives there, once)"""
    if not _LINT:
        spec = importlib.util.spec_from_file_location('claim_clash_lint', os.path.join(REPO, 'tools', 'lint', 'claim_clash_lint.py'))
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        _LINT.append(m)
    return _LINT[0]


def _live(rows=None):
    rows = CV.all_rows() if rows is None else rows
    return CV.live(rows)[0]


def settled_rows(rows=None):
    """the live [C] rows that carry a `settled` verdict (the one reading of the column)"""
    return [r for r in _live(rows) if r.get('mark') == 'C' and r.get('settled') in SETTLED]


# ------------------------------------------------------------------ (1) the brief
def pick(rows, addrs, units, unit_of, words=()):
    """-> the live [C] rows on the named functions / units, best first (settled verdict, shared words, newest)"""
    addrs = set(addrs)
    hit = []
    for r in rows:
        a = CV.addr_of(r)
        if a is None or r.get('mark') != 'C':
            continue
        if a in addrs or (units and unit_of and unit_of(a) in units):
            hit.append(r)
    hit, _n = CV.live(hit)
    CV.file_dates(hit)
    hit = CV.newest_first(hit)
    w = set(words)
    return sorted(hit, key=lambda r: (r.get('settled') not in SETTLED, -len(w & words_of(r.get('claim')))))


def row_text(r):
    v = str(r.get('settled') or '')
    note = str(r.get('note') or '?').replace('\\', '/')
    return CV.line(r)[:CV.LINE_CHARS] + ('  settled: %s' % v if v else '') + '  note: ' + note


def lines(rows, addrs, units, unit_of, words=(), cap=CAP):
    hit = pick(rows, addrs, units, unit_of, words)
    if not hit:
        return ['ALREADY SETTLED: no live [C] claim on the named leads (db\\claims has none): settle from the code']
    out = ['ALREADY SETTLED: %d live [C] claims on the named leads (settled rows first). If they answer the question: one look per claim, then '
           'py -I tools\\handback\\confirm_note.py NAME --claims ROWS --answer "..."' % len(hit)]
    out.extend('  ' + row_text(r) for r in hit[:cap])
    if len(hit) > cap:
        out.append('  ... %d more: py -I tools\\q\\qclaimview.py leads ADDR --all' % (len(hit) - cap))
    return out


def main(argv):
    units, leads, words, cur = [], [], [], None
    for a in argv:
        if a in ('--units', '--leads', '--words'):
            cur = a
        elif cur == '--units' and a.isdigit():
            units.append(int(a))
        elif cur == '--leads':
            leads.append(a)
        elif cur == '--words':
            words.append(a)
    unit_of = None
    if units:
        try:
            unit_of = CV.unit_index()
        except Exception as e:  # noqa: BLE001 (no unit index: the function leads still answer)
            print('ALREADY SETTLED: unit index unavailable (%s: %s); function leads only' % (type(e).__name__, e))
    print('\n'.join(lines(CV.all_rows(), CV.lead_addrs(leads), set(units), unit_of, words_of(' '.join(words)))))
    return 0


# ------------------------------------------------------------------ (2) the gap sorter
def verdicts(rows=None):
    """{function address: [(settled, note stem, claim)]} of the live [C] rows that carry `settled`"""
    out = {}
    for r in settled_rows(rows):
        a = CV.addr_of(r)
        if a is not None:
            out.setdefault(a, []).append((r['settled'], CV._stem(r.get('note')), r.get('claim') or ''))
    return out


def decide(funcs, vmap):
    """-> ('lead', 'DIFFERS in NOTE[, ..]') | ('settled', 'COVERED by NOTE[, ..]') | (None, '') for the functions of one unit"""
    got = [(f, v) for f in funcs for v in vmap.get(f, [])]
    diff = sorted({'%s' % v[1] for _f, v in got if v[0] == 'DIFFERS'})
    if diff:
        return 'lead', 'DIFFERS in ' + ', '.join(diff)
    ok = {}
    for _f, v in got:
        ok.setdefault(v[0], set()).add(v[1])
    if not ok:
        return None, ''
    return 'settled', '; '.join('%s by %s' % (k, ', '.join(sorted(ok[k]))) for k in sorted(ok))


# ------------------------------------------------------------------ (3) the reading
def reading_flags(unit, reading, rows=None, unit_of=None):
    """['reading contradicted by [C] (NOTE, sub_X): CLAIM  (denied: w1, w2)'] for a unit's stored reading text, [] when none"""
    if not reading:
        return []
    lint = _lint()
    try:
        unit_of = unit_of or CV.unit_index()
        mine = CV.rows_in_units([r for r in _live(rows) if r.get('mark') == 'C'], [unit], unit_of)
    except Exception:   # noqa: BLE001 (no units store: no flag, never a crash of the reader)
        return []
    out = []
    for r in mine:
        dw = lint.reading_denied(r.get('claim') or '', reading)
        if dw:
            a = CV.addr_of(r)
            out.append('  reading contradicted by [C] (%s, %s): %s  [denies: %s]' % (
                CV._stem(r.get('note')), 'sub_%08X' % a if a is not None else '?', r.get('claim'), ', '.join(sorted(dw))))
    return out


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
