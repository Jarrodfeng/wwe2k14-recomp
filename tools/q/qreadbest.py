r"""qreadbest (S111 lane READBEST): WHICH stored reading of a unit a map uses. One rule, one place; every reader of unit_read calls it.

A unit can hold many readings (unit_read rows). The one a map shows (q read show first, q read system bundles, page members, q read coverage,
qclaimview, the `read:` line of a sheet, the system of a unit) is the BEST one, never merely the newest. Rank, strongest first:
  1. tier: a probe's explicit judgment wins. A reading with verdict confirmed / partly, or one from a correction / refutation batch
     (batch or model names `refut`, `correct`, `verdict`, `probe`) is tier 1; a reading a probe REFUTED is tier -1; all others tier 0.
  1b. deep (S112): a medium / high reading of the code (deep) outranks any shallow one of the same tier.
  2. confidence: high > medium > low
  3. model: opus > sonnet > haiku > anything else (a classifier is below a reader)
  4. newest (when_, then id)
A weaker reading never shadows a stronger one: a blind low-confidence re-read stored after a high-confidence opus reading changes nothing a map
shows (S111 reread incident: 188 sonnet rows of low confidence were stored over 158 high opus readings and the map got weaker).

`system` is a property of the cluster, not of one reading: when the best reading states none, the best-ranked other reading that states one AND
is no weaker than it (same tier, same or higher confidence) supplies it (`system_from` = that row's id). A weaker reading's system is never
borrowed: a re-read of equal confidence can add the system a stronger model left out; a low blind one cannot.
ROLE (S112 UNITROLE): a reading stored from a ROLE sheet (batch `role_...`, qreadrole.py) says what a BIG unit IS, from its part readings. It is the unit's PURPOSE, never
its mechanics: it is demoted in the rank above (below every unrefuted ordinary reading, so `best` stays the part reading that carries the because / missing / confidence /
deep-read rule), and `purpose_rule` then puts the newest medium / high unrefuted role reading made AFTER the newest unrefuted part reading in the best row's `purpose`
(`purpose_from` = the role row's id, `purpose_part` = the part reading's own purpose, `role_because` = what the role reading cites). A part reading stored after the
role reading makes it stale: the part purpose stands again until a new role reading.
Nothing here writes. Rows are plain dicts of the unit_read columns.
"""
import os
import re

CONF_RANK = {'high': 3, 'medium': 2, 'low': 1}
MODEL_ORDER = (('opus', 3), ('sonnet', 2), ('haiku', 1))
CORRECTION = re.compile(r'refut|correct|verdict|probe', re.I)
COLS = ('id', 'unit_id', 'purpose', 'confidence', 'because', 'missing', 'listing_needed', 'batch', 'model', 'when_', 'system', 'fun',
        'verdict', 'v_note', 'v_source', 'v_when', 'deep')


def model_rank(model):
    m = (model or '').lower()
    if m.startswith('classifier'):
        return 0
    for word, r in MODEL_ORDER:
        if word in m:
            return r
    return 0


def tier(r):
    """1 = a probe's explicit judgment (confirmed / partly, or a correction batch); -1 = refuted by a probe; 0 = an ordinary reading"""
    v = r.get('verdict')
    if v == 'refuted':
        return -1
    if v in ('confirmed', 'partly') or CORRECTION.search('%s %s' % (r.get('batch') or '', r.get('model') or '')):
        return 1
    return 0


def trust(r):
    """S115 (Jarrod: "Will a probe only verify on demand what it actually needs to verify? Remember this level of mapping was a speed lever"):
    how far a probe may lean on reading r, printed beside it by q read show / q read unit / q read system --writer, so the probe's rule
    (.claude\\agents\\lane-probe.md: a CHECKED reading is cited, a FIRST PASS one is a lead) reads off the tool, not off a batch-name pattern"""
    t = tier(r)
    if t == -1:
        return 'REFUTED by a probe: do not use'
    if r.get('verdict') == 'partly':
        return 'PARTLY CONFIRMED by a probe: check the rest from the code'
    if t == 1:
        return 'CHECKED: each claim re-derived from the code by a verifier / probe: cite it'
    return 'FIRST PASS: a model reading; its claims are leads [L]: check from the code only the claims your answer rests on'


ROLE_RX = re.compile(r'^role[_:-]', re.I)


def is_role(r):
    """a reading stored from a role sheet (batch `role_...`: q read store --role, qreadrole.role_batch)"""
    return bool(ROLE_RX.match(r.get('batch') or ''))


def rank_key(r):
    """larger = better. A role reading ranks below every unrefuted ordinary reading (it is the unit's purpose, not its mechanics: purpose_rule)"""
    t = tier(r)
    if is_role(r) and t >= 0:
        t = -0.5
    # S112 RENDER100 deep pass (main session): a reading of the CODE (deep: its sheet carried the decomps) outranks a shallow one of the same tier whatever
    # confidence the shallow one claimed, when the deep one is medium or high: the shallow S111 readings said "high" from fact sheets, and the deep
    # re-reads that honestly say "medium" were never shown (blind audits graded the shallow ones PARTLY). A low deep reading does not shadow anything.
    conf = CONF_RANK.get(r.get('confidence'), 0)
    deep = 1 if (r.get('deep') and conf >= CONF_RANK['medium']) else 0
    return (t, deep, conf, model_rank(r.get('model')), r.get('when_') or '', r.get('id') or 0)


def _select(c):
    have = {x[1] for x in c.execute('pragma table_info(unit_read)')}
    return ','.join(k if k in have else 'null' for k in COLS)      # a store made before the verdict / system columns has none of them


EXCLUDE_ENV = 'WWE_READ_EXCLUDE_BATCH'      # S111 EXAMDROP: comma-separated batch-name prefixes whose readings every reader leaves out (an as-before view; stores nothing)


def excluded_batches():
    return tuple(s for s in os.environ.get(EXCLUDE_ENV, '').split(',') if s)


def rows(c, uid=None):
    """every stored reading (of one unit, or of all) as dicts, in id order (minus the batches of WWE_READ_EXCLUDE_BATCH, when set)"""
    sel = _select(c)
    if uid is None:
        cur = c.execute('select %s from unit_read order by id' % sel)
    else:
        cur = c.execute('select %s from unit_read where unit_id=? order by id' % sel, (uid,))
    out = [dict(zip(COLS, r)) for r in cur]
    ex = excluded_batches()
    return [r for r in out if not (r.get('batch') or '').startswith(ex)] if ex else out


def ranked(rs):
    """best first"""
    return sorted(rs, key=rank_key, reverse=True)


def purpose_rule(order):
    """the role reading that gives the unit its PURPOSE, or None: unrefuted, medium / high, stored after the newest unrefuted part (non-role) reading; the best of those"""
    parts = [r for r in order if not is_role(r) and tier(r) >= 0]
    if not parts:
        return None
    newest = max(r.get('when_') or '' for r in parts)
    roles = [r for r in order if is_role(r) and tier(r) >= 0 and r.get('confidence') in ('high', 'medium') and (r.get('when_') or '') > newest]
    return ranked(roles)[0] if roles else None


def _with_system(order):
    best = dict(order[0])
    role = purpose_rule(order)
    best['purpose_from'] = best['id'] if is_role(best) else None
    if role is not None:
        best['purpose_part'], best['purpose'], best['purpose_from'] = best['purpose'], role['purpose'], role['id']
        best['role_because'], best['purpose_conf'], best['purpose_model'], best['purpose_batch'] = role.get('because') or '', role['confidence'], role['model'], role['batch']
    best['system'] = best.get('system') or ''
    best['system_from'] = best['id'] if best['system'] else None
    if not best['system']:
        for r in order[1:]:
            if r.get('system') and tier(r) >= tier(best) and CONF_RANK.get(r.get('confidence'), 0) >= CONF_RANK.get(best.get('confidence'), 0):
                best['system'], best['system_from'] = r['system'], r['id']
                break
    best['n'] = len(order)
    return best


def best_rows(c):
    """{unit_id: the best reading's dict + n (readings stored) + system_from}"""
    per = {}
    for r in rows(c):
        per.setdefault(r['unit_id'], []).append(r)
    return {u: _with_system(ranked(rs)) for u, rs in per.items()}


def best_row(c, uid):
    """the best reading of one unit (see best_rows), or None"""
    rs = rows(c, uid)
    return _with_system(ranked(rs)) if rs else None


def best_id(c, uid):
    r = best_row(c, uid)
    return r['id'] if r else None


def best_ids(c):
    return {u: r['id'] for u, r in best_rows(c).items()}


# ---------------------------------------------------------------- what a reader of a sheet sees
def line(r):
    return '%s (%s, %s, %s)' % (r['purpose'], r['confidence'], r['model'] or '?', r['batch'] or '?')


def sheet_lines(c, uid, tag=None):
    """the stored readings of a unit for the top of a sheet (empty when it has none): the BEST one in full, the others one line each, so a
    labeller sharpens what is stored instead of replacing it. tag(verdict) -> text appended to the best line (qreadverify.tag)."""
    rs = ranked(rows(c, uid))
    if not rs:
        return []
    b = _with_system(rs)
    if b.get('purpose_part') is not None:       # purpose_rule: a role reading names the unit, the best part reading keeps the mechanics
        out = ['read: %s (%s, %s, %s; role reading %d)' % (b['purpose'], b['purpose_conf'], b['purpose_model'] or '?', b['purpose_batch'] or '?', b['purpose_from'])]
        out.append('  parts: %s (%s, %s, %s)%s' % (b['purpose_part'], b['confidence'], b['model'] or '?', b['batch'] or '?', tag(b.get('verdict')) if tag else ''))
    else:
        out = ['read: ' + line(b) + (tag(b.get('verdict')) if tag else '')]
    sy = '  system: %s' % (b['system'] or '(not stated)') + ('' if b['system_from'] in (None, b['id']) else ' (from reading %d)' % b['system_from'])
    if b.get('because'):
        sy += ' | because: %s' % re.sub(r'\s+', ' ', b['because']).strip()
    if b.get('missing'):
        sy += ' | missing: %s' % re.sub(r'\s+', ' ', b['missing']).strip()
    out.append(sy)
    if b.get('verdict'):
        out.append('  verdict: %s | %s | %s' % (b['verdict'], b.get('v_note') or '', b.get('v_source') or ''))
    for r in rs[1:6]:
        out.append('  also read: %s (%s, %s, %s)%s' % (re.sub(r'\s+', ' ', r['purpose'] or '')[:100], r['confidence'], r['model'] or '?', r['batch'] or '?',
                                                    ' [verdict %s]' % r['verdict'] if r.get('verdict') else ''))
    if len(rs) > 6:
        out.append('  also read: %d more older or weaker readings' % (len(rs) - 6))
    return out


# ---------------------------------------------------------------- what a store of a new reading tells
def weaker_than_best(c, unit_id, confidence):
    """the unit's current best reading when a new reading of CONFIDENCE is lower than its confidence, else None"""
    rs = rows(c, unit_id)
    if not rs:
        return None
    b = ranked(rs)[0]
    return b if CONF_RANK.get(confidence, 0) < CONF_RANK.get(b['confidence'], 0) else None
