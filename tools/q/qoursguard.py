r"""qoursguard (S111 OURSGUARD): the mechanical refusal of a templated ours-labeller batch, called by qourssheet.main_store (`q read store-ours`).

Why: a written rule did not stop a labeller from writing 40 blocks from a script (identical citation / follows / class-ok / confidence / missing), nor
from mapping nearly every block to one system page "as the nearest". The guard measures the answer diversity of the batch it is about to store and
REFUSES (exit 1, nothing written, a line naming the rule and the fields) when the batch looks templated.

Rules (thresholds tuned on the 11 real OURS100 batches: batch_8, batch_9, batch_11 refused; batch_1..7 and batch_10 pass; see the selftest's table):
  tuple     >= 70 % of the blocks share one (citation, follows, class-ok, origin, confidence) tuple
  missing   >= 80 % of the blocks carry the same `missing:` text
  decides   the mean pairwise word overlap (Jaccard) of the `decides:` lines is >= 0.40 (near-duplicate lines)
  system    >= 80 % of the blocks name one `system:` AND >= 80 % are confidence low (the "nearest page" fill)
A batch of fewer than MIN_BLOCKS blocks is not measured (the shares mean nothing) and the summary line says so.
WWE_QOURSGUARD_PLANT=off switches the refusal off for the selftest's planted twin (the measures still print).
"""
import collections
import itertools
import os

MIN_BLOCKS = 10
TUPLE_MAX = 0.70
MISSING_MAX = 0.80
DECIDES_JACCARD_MAX = 0.40
SYSTEM_MAX = 0.80
LOW_MAX = 0.80
PLANT = os.environ.get('WWE_QOURSGUARD_PLANT', '')


def _top(blocks, f):
    c = collections.Counter(f(b) for b in blocks)
    val, n = c.most_common(1)[0]
    return n / len(blocks), val


def measures(blocks):
    """{name: value} for a non-empty list of parsed blocks (qourssheet.parse_answers)"""
    n = len(blocks)
    tup, _ = _top(blocks, lambda b: (b['citation'], b['follows'], b['class_ok'], b['origin'], b['confidence']))
    miss, _ = _top(blocks, lambda b: ' '.join(b['missing'].lower().split()))
    sysf, sysv = _top(blocks, lambda b: b['system'])
    low = sum(1 for b in blocks if b['confidence'] == 'low') / n
    ws = [set(b['decides'].lower().split()) for b in blocks]
    js = [len(a & c) / max(1, len(a | c)) for a, c in itertools.combinations(ws, 2)]
    return {'tuple': tup, 'missing': miss, 'decides_jaccard': sum(js) / len(js) if js else 0.0, 'system': sysf, 'system_value': sysv, 'low': low}


def refusals(blocks):
    """-> [(rule, fields, text)]: why this batch looks templated (empty = diverse enough)"""
    if len(blocks) < MIN_BLOCKS:
        return []
    m = measures(blocks)
    out = []
    if m['tuple'] >= TUPLE_MAX:
        out.append(('tuple', 'citation, follows, class-ok, origin, confidence', '%.0f %% of the blocks share one tuple (limit %.0f %%)' % (100 * m['tuple'], 100 * TUPLE_MAX)))
    if m['missing'] >= MISSING_MAX:
        out.append(('missing', 'missing', '%.0f %% of the blocks carry the same `missing:` text (limit %.0f %%)' % (100 * m['missing'], 100 * MISSING_MAX)))
    if m['decides_jaccard'] >= DECIDES_JACCARD_MAX:
        out.append(('decides', 'decides', 'the `decides:` lines overlap %.2f on average (limit %.2f): near-duplicates' % (m['decides_jaccard'], DECIDES_JACCARD_MAX)))
    # an honest `unknown` (the sheet names no page) is the answer the rules ask for, not a nearest-page fill: only a NAMED page repeated counts
    if m['system'] >= SYSTEM_MAX and m['low'] >= LOW_MAX and str(m['system_value']).strip().lower() not in ('unknown', ''):
        out.append(('system', 'system, confidence', '%.0f %% of the blocks name `%s` and %.0f %% are confidence low: the nearest page, not a reading'
                    % (100 * m['system'], m['system_value'], 100 * m['low'])))
    return out


def summary(blocks):
    """the per-batch line printed on every store: class-ok no count, origins histogram, system spread, the guard's measures"""
    if not blocks:
        return 'batch summary: no blocks'
    no = sum(1 for b in blocks if b['class_ok'] == 'no')
    org = collections.Counter(b['origin'] for b in blocks)
    s = 'batch summary: %d blocks, class-ok no %d, origins %s, systems %d distinct' % (
        len(blocks), no, ' '.join('%s %d' % (k, v) for k, v in sorted(org.items())), len(set(b['system'] for b in blocks)))
    if len(blocks) < MIN_BLOCKS:
        return s + ' [guard: under %d blocks, not measured]' % MIN_BLOCKS
    m = measures(blocks)
    return s + ' [guard: tuple %.2f missing %.2f decides-overlap %.2f system %.2f low %.2f]' % (m['tuple'], m['missing'], m['decides_jaccard'], m['system'], m['low'])


def check(blocks):
    """-> (refused, lines). Refused only when a rule fires and the plant is not `off`."""
    rs = refusals(blocks)
    lines = [summary(blocks)]
    if rs and PLANT == 'off':
        lines.append('guard OFF (planted twin): would refuse: ' + '; '.join(r[0] for r in rs))
        return False, lines
    for rule, fields, text in rs:
        lines.append('REFUSED (%s; fields: %s): %s' % (rule, fields, text))
    if rs:
        lines.append('Nothing stored: a templated batch is not a reading. Re-read every sheet and answer each block on its own evidence.')
    return bool(rs), lines
