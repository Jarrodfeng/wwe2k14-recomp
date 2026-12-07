r"""S115 REACHGUARD: the reach guard of `batch_tool plan` (docs\LESSONS.md "Size the reach before scaling a mapping pass": the tron gather, `q read pick --from` 95 core
entries at depth 3 with virtual calls on, reached 3,955 units against the plan's 300-450 and was scaled without flagging it, ~29 points of the weekly limit).

  py -I tools\harness\batch_tool.py plan KIND --sheets DIR --expect N                       the plan's expected unit count: required on the first plan of a multi-batch
                                                                                             gather (a top-up folder and `batch_tool next`'s own folders are not gathers)
  py -I tools\harness\batch_tool.py plan KIND --sheets DIR --accept "WHO; WHEN; COST"       the acceptance line: who accepted the reach, when, the projected cost

The plan record is KIND.reach.json in out\harness\batch of the main checkout (batch_tool.GATE_DIR, beside the measure verdicts): {"kind", "expect", "set", "sheets",
"accept": {"who", "when", "cost", "reach", "line"} or null}. The estimate is set ONCE (a different --expect later is refused: a new estimate after the gather is not an
estimate). On every plan the real reach (the units of the folder's batch lists) is compared with it; at RATIO (2x) or more, with no acceptance covering this reach, the
batches past the pilot stay held: plan prints the pilot as before, and once measure GO and the pilot verdict would release the rest it REFUSES (exit 3). The printout:
  - the reach by family: the first page on each sheet's `page:` line (q read's code-first sheets, tools\q\qshape.py `pages`; `none` = the unit is on no page yet);
  - the share inside the entries' own system (the families of the units whose batch-list tier column says `entry`, tools\q\qprio.py score) against the units pulled in
    through shared dispatchers (every other unit; the units tagged `dispatcher` among them are counted);
  - the projected cost: the pilot reader's work tokens (input + output + cache writes, tools\harness\tokens.py read_usage; cache reads apart) from the newest subagent
    transcript whose prompt is `label batch_list_NN in DIR as batch KIND_01` (the prompt line plan prints; batch_tool.agent_calls finds it the same way), divided by
    batch 01's units, times the units of the reach.
An acceptance covers the reach it was given at: a reach that grows past it is held again. Selftest: tools\harness\reach_guard_selftest.py (also in `batch_tool --selftest`)."""
import glob
import json
import os
import re
import time

HERE = os.path.dirname(os.path.abspath(__file__))
RATIO = 2.0
TRANSCRIPTS = None          # the transcript root (None = tools\harness\tool_calls.py ROOT); the selftest points it at a planted folder
TOP_FAMILIES = 12


def record_path(kind, gate_dir):
    return os.path.join(gate_dir, kind + '.reach.json')


def _load(p):
    try:
        with open(p, encoding='utf-8') as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def _save(p, rec):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(rec, f, indent=1, sort_keys=True)


def _family(folder, sheet):
    """the first page on the sheet's `page:` line; `none` when the line says none or the sheet has none"""
    try:
        with open(os.path.join(folder, sheet), encoding='utf-8', errors='replace') as f:
            for i, ln in enumerate(f):
                if ln.startswith('page:'):
                    first = ln[5:].split(',')[0].strip()
                    return first or 'none'
                if i > 8:
                    break
    except OSError:
        pass
    return 'none'


def units_of(folder, batches):
    """[(sheet, family, tier tag)] of every unit of the batch lists (the tag is the 4th tab column, `tier N: entry, ...`)"""
    res = []
    for _nn, p, _sheets in batches:
        with open(p, encoding='utf-8', errors='replace') as f:
            for ln in f:
                if not ln.strip():
                    continue
                cols = ln.rstrip('\n').split('\t')
                sheet = cols[0].strip()
                res.append((sheet, _family(folder, sheet), cols[3] if len(cols) > 3 else ''))
    return res


def _has(tag, word):
    return re.search(r'\b%s\b' % word, tag.split(':', 1)[-1]) is not None


def pilot_tokens(kind, root=None, limit_sessions=6):
    """-> (work tokens, cache reads, transcript path) of the newest subagent whose prompt labels batch KIND_01, or None"""
    import tokens
    if root is None:
        import tool_calls
        root = tool_calls.ROOT
    pat = re.compile(r'label batch_list_\d+ in \S+ as batch %s\b' % re.escape(kind + '_01'))
    sessions = sorted(glob.glob(os.path.join(root, '*', 'subagents')), key=os.path.getmtime, reverse=True)[:limit_sessions]
    for folder in sessions:
        for f in sorted(glob.glob(os.path.join(folder, 'agent-*.jsonl')), key=os.path.getmtime, reverse=True):
            try:
                with open(f, encoding='utf-8', errors='replace') as fh:
                    head = fh.read(20000)
            except OSError:
                continue
            if pat.search(head):
                tot, _n = tokens.read_usage(f, {})
                return sum(tot[k] for k in tokens.WORK), tot['cache_read_input_tokens'], f
    return None


def report(kind, folder, batches, n_units, expect, out):
    """the printout of a reach over the bar: by family, inside vs pulled in, the projected cost"""
    rows = units_of(folder, batches)
    fam = {}
    for _s, f, _t in rows:
        fam[f] = fam.get(f, 0) + 1
    order = sorted(fam.items(), key=lambda kv: (-kv[1], kv[0]))
    more = order[TOP_FAMILIES:]
    out('batch_tool: REACH by family (the first page on each sheet\'s `page:` line; none = on no page yet): %s%s' % (
        ', '.join('%s %d' % kv for kv in order[:TOP_FAMILIES]), '; %d more families, %d units' % (len(more), sum(n for _f, n in more)) if more else ''))
    entries = [(s, f) for s, f, t in rows if _has(t, 'entry')]
    own = sorted({f for _s, f in entries} - {'none'})
    if not own:
        out('batch_tool: REACH inside vs pulled in: the %d entry units carry no page yet, so the entries\' own system cannot be told from the sheets' % len(entries))
    else:
        inside = sum(1 for _s, f, _t in rows if f in own)
        pulled = len(rows) - inside
        disp = sum(1 for _s, f, t in rows if f not in own and _has(t, 'dispatcher'))
        pct = lambda n: 100.0 * n / len(rows) if rows else 0.0
        out('batch_tool: REACH inside the entries\' own system (%s): %d units (%.0f %%); pulled in through shared dispatchers: %d units (%.0f %%; %d dispatcher units '
            'among them, the batch-list tier column)' % (', '.join(own), inside, pct(inside), pulled, pct(pulled), disp))
    pilot_units = len(batches[0][2])
    m = pilot_tokens(kind, TRANSCRIPTS)
    if m is None:
        out('batch_tool: REACH projected cost: not measured yet (no subagent transcript names `as batch %s_01`): it is the pilot reader\'s tokens a unit x %d units, '
            'printed here once batch 01 ran' % (kind, n_units))
    else:
        work, cache, path = m
        per = work / pilot_units if pilot_units else 0
        out('batch_tool: REACH projected cost: the pilot %s_01 spent {:,} work tokens on %d units (cache reads {:,} apart; %s) = {:,} tokens a unit x %d units = {:,} tokens; '
            'the batches past the pilot: {:,} tokens'.format(work, cache, round(per), round(per * n_units), round(per * (n_units - pilot_units)))
            % (kind, pilot_units, path, n_units))


def guard(kind, folder, batches, expect, accept, gate_dir, out=print):
    """-> 'refuse' (no estimate / a changed estimate / a bad acceptance line: plan prints no prompt), 'held' (the reach is RATIO x the estimate or more and no acceptance
    covers it: the batches past the pilot stay held) or 'ok'"""
    n_units = sum(len(b[2]) for b in batches)
    p = record_path(kind, gate_dir)
    rec = _load(p)
    if rec is None:
        if expect is None:
            out('batch_tool: PROBLEM: the plan states no expected unit count: `--expect N` (the estimate the plan wrote before the gather; the reach is held at %gx it; '
                'S115 REACHGUARD, tools\\harness\\reach_guard.py)' % RATIO)
            return 'refuse'
        if expect <= 0:
            out('batch_tool: PROBLEM: --expect must be a unit count above 0')
            return 'refuse'
        rec = {'kind': kind, 'expect': expect, 'set': time.strftime('%Y-%m-%d %H:%M'), 'sheets': os.path.abspath(folder), 'accept': None}
        _save(p, rec)
    elif expect is not None and expect != rec.get('expect'):
        out('batch_tool: PROBLEM: the estimate of %s is set once (%d units, %s); a new estimate after the gather is not an estimate: accept the reach with '
            '`--accept "WHO; WHEN; COST"` or narrow the gather' % (kind, rec.get('expect'), rec.get('set')))
        return 'refuse'
    if accept is not None:
        parts = [s.strip() for s in accept.split(';')]
        if len(parts) != 3 or not all(parts):
            out('batch_tool: PROBLEM: --accept takes `WHO; WHEN; COST` (who accepted the reach, when, the projected cost), all three: %r' % accept)
            return 'refuse'
        rec['accept'] = {'who': parts[0], 'when': parts[1], 'cost': parts[2], 'reach': n_units, 'line': accept}
        _save(p, rec)
    est = rec['expect']
    ratio = n_units / float(est)
    if ratio < RATIO:
        out('batch_tool: reach %d units against the plan\'s estimate of %d (%.1fx; held at %gx)' % (n_units, est, ratio, RATIO))
        return 'ok'
    acc = rec.get('accept')
    if acc and n_units <= acc.get('reach', 0):
        out('batch_tool: reach %d units = %.1fx the plan\'s estimate of %d: accepted by %s, %s (projected cost %s)' % (n_units, ratio, est, acc['who'], acc['when'], acc['cost']))
        return 'ok'
    out('batch_tool: REACH: %d units against the plan\'s estimate of %d (%.1fx; the bar is %gx): the batches past the pilot are held until the plan carries an acceptance'
        % (n_units, est, ratio, RATIO))
    if acc:
        out('batch_tool: REACH: it grew from %d units (accepted by %s, %s) to %d since the acceptance' % (acc.get('reach', 0), acc['who'], acc['when'], n_units))
    report(kind, folder, batches, n_units, est, out)
    return 'held'


def refused(kind, folder):
    """the refusal line plan prints when the reach is what holds the batches past the pilot"""
    return ('batch_tool: REFUSED: measure GO and the pilot verdict would release the rest, but the reach is over %gx the estimate: show Jarrod the reach above, then '
            '`py -I tools\\harness\\batch_tool.py plan %s --sheets %s --accept "WHO; WHEN; COST"` (who accepted, when, the projected cost), or narrow the gather' % (RATIO, kind, folder))
