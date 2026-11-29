r"""qreadguard (S111 READGUARD): the mechanical refusal of a templated sheet-labeller batch, called by `q read store` (tools/q/qread.py main).

Why: a sheet-labeller assigned pages "by rule rather than reading each sheet" (every unit up to one number went to `menus`, by an address
cutoff); another put a save-data object on render100_d3d_device_0 "for consistency". qoursguard.py did the same job for `q read store-ours`;
this guard measures the `system:` choices of the batch about to be stored and REFUSES (exit 1, nothing written, the rule and the unit ids
named) when they look decided by a rule instead of by reading. It judges the SYSTEM choice only: copying the best reading's purpose / because
verbatim (the re-page batches do) is legitimate and is never counted against a batch.

Shared with qoursguard.py: MIN_BLOCKS (under it the shares mean nothing), the `_top` share helper, the honest-"unknown" exemption (a block that
says `unknown` / `other` / nothing / "new family: X" names no page, so it is the answer the rules ask for and no rule counts it), and the
plant switch (here WWE_QREADGUARD_PLANT=off, for the selftest's twin: the measures still print, the refusal does not).

Rules (the values come from the arithmetic given, never from tuning on a batch):
  step     (a) the blocks that NAME a system, ordered by unit number, hold a run of >= RUN_MIN consecutive blocks on one system that random order
           would give with chance <= RUN_CHANCE_MAX (n * p^L, p = that system's share), AND >= RUN_UNBACKED_MIN of the run's blocks have no
           per-unit evidence (the page's own word is not in the block's purpose / because and not in the sheet's `systems:` line), AND the run's
           purposes differ in kind (mean pairwise word overlap < RUN_PURPOSE_JACCARD_MAX). Neighbouring units are often one family, so a long run
           alone is no refusal; a long run no sheet backs, over purposes with nothing in common, is a cutoff.
           "The sheet's `systems:` line" here = sheet_systems(): the db systems of the unit's functions plus the pages the tools recorded as holding
           the unit (system_unit, from q read system --from / q read members): evidence a labeller did not write, so a re-page batch of a reach set passes.
  boiler   (b) >= BOILER_MAX of the blocks have a `because:` that is empty or shared by >= BOILER_SAME blocks AND name a system that is not backed
           (as above). Honest becauses quote that sheet's own facts, so two units seldom share one; a third is a template.
  render   (c) a render100_* system on a block whose purpose / because holds no drawing / GPU / texture / shader word: any such block refuses (a
           page about drawing has that word in its own purpose; the fix is one line, a false refusal costs nothing). Also a unit whose only calls into the D3D\n             window are dropped targets (qsheetgpu: memset thunk, xg library) has no GPU evidence: gpu_evidence() = 0 real D3D calls refuses it too.
Note, never a refusal: NEW_FAMILY_NOTE or more of the blocks say `system: new family: ...` (the pages list may be stale, or the labeller is
dodging it; someone should look).
A batch of fewer than MIN_BLOCKS named blocks is not measured by (a) and (b) (the summary line says so).
"""
import collections
import itertools
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qoursguard  # noqa: E402

MIN_BLOCKS = qoursguard.MIN_BLOCKS      # 10: under it a share is 1-2 blocks of luck
RUN_MIN = 10                            # a run this long on one system; shorter runs happen in any family-ordered batch
RUN_CHANCE_MAX = 0.01                   # 1 %: the run is the 1-in-100 event under random order, so "by chance" is not the explanation
RUN_UNBACKED_MIN = 0.5                  # most of the run has no evidence of its own for the page
RUN_PURPOSE_JACCARD_MAX = 0.20          # half of qoursguard's near-duplicate line (0.40): purposes with this little in common are not one family
BOILER_MAX = 0.25                       # one block in four
BOILER_SAME = 3                         # the same because on three blocks: two can be a coincidence of short facts
NEW_FAMILY_NOTE = 0.50                  # the majority of a batch claiming a family no page holds
EXEMPT = ('', 'unknown', 'other')       # honest "no page": counted by no rule
# a word STARTS after a non-letter, so `shadow_configure_render_camera_record` holds `render` (an identifier is made of words)
RENDER_WORDS = re.compile(r'(?<![a-z])(draw|render|gpu|textur|shader|glsl|hlsl|d3d|vertex|vertic|pixel|viewport|sampler|frame ?buffer|swap ?chain|'
                          r'present|rasteri|mesh|primitive|shadow|light|material|surface)', re.I)
PLANT = os.environ.get('WWE_QREADGUARD_PLANT', '')


def norm(s):
    return ' '.join((s or '').lower().split())


def is_named(b):
    # a `new family: X` answer is stored as family_x (qread.system_word): it names no EXISTING page, so like `unknown` no rule counts it
    s = b.get('system') or ''
    return s not in EXEMPT and not s.startswith('family_') and not norm(b.get('system_raw')).startswith('new family')


def stem(system):
    """the page's own word: first token that is not the `render100` prefix, first 5 letters (menus -> menus, create_superstar -> creat)"""
    toks = [t for t in (system or '').lower().split('_') if t and t != 'render100' and not t.isdigit()]
    return toks[0][:5] if toks else ''


def backed(b, sheet):
    """True when the block's own text or its sheet's `systems:` line carries the page (a lexical proxy for "per-unit evidence")"""
    s = b.get('system') or ''
    if sheet is not None and s in sheet.get(b['unit_id'], ()):
        return True
    st = stem(s)
    return bool(st) and re.search(r'\b' + re.escape(st), norm((b.get('purpose') or '') + ' ' + (b.get('because') or ''))) is not None


def dedupe(blocks):
    """one block per unit (the last): a unit answered twice in one file counts once"""
    return list({b['unit_id']: b for b in blocks}.values())


def _jaccard_mean(texts):
    ws = [set(norm(t).split()) for t in texts]
    js = [len(a & c) / max(1, len(a | c)) for a, c in itertools.combinations(ws, 2)]
    return sum(js) / len(js) if js else 0.0


def step_runs(blocks, sheet=None):
    """-> [(system, run blocks, chance, unbacked share, purpose overlap)] for every run that is a cutoff (the rule's four conditions)"""
    nm = sorted((b for b in blocks if is_named(b)), key=lambda b: b['unit_id'])
    n = len(nm)
    if n < MIN_BLOCKS:
        return []
    share = collections.Counter(b['system'] for b in nm)
    runs = [(k, list(g)) for k, g in itertools.groupby(nm, key=lambda b: b['system'])]
    out = []
    for s, g in runs:
        p = share[s] / n
        if len(g) < RUN_MIN or p >= 1.0:
            continue
        chance = n * (p ** len(g))
        ub = sum(1 for b in g if not backed(b, sheet)) / len(g)
        ov = _jaccard_mean([b['purpose'] or '' for b in g])
        if chance <= RUN_CHANCE_MAX and ub >= RUN_UNBACKED_MIN and ov < RUN_PURPOSE_JACCARD_MAX:
            out.append((s, g, chance, ub, ov))
    return out


def boiler(blocks, sheet=None):
    """-> (share, flagged blocks): blocks with an empty / repeated because AND a named page nothing backs"""
    cnt = collections.Counter(norm(b['because']) for b in blocks)
    bad = [b for b in blocks if is_named(b) and (not norm(b['because']) or cnt[norm(b['because'])] >= BOILER_SAME) and not backed(b, sheet)]
    return len(bad) / max(1, len(blocks)), bad


def render_misfits(blocks, gpu=None):
    """the render100_* blocks rule (c) refuses: no drawing word in purpose / because, OR (`gpu` = {unit: real D3D calls} from gpu_evidence) a unit the
    sheet counts at 0 real D3D calls whose layer-window targets were all dropped (a memset thunk is not D3D work): its D3D calls were no GPU evidence"""
    gpu = gpu or {}
    return [b for b in blocks if (b.get('system') or '').startswith('render100_')
            and (not RENDER_WORDS.search((b.get('purpose') or '') + ' ' + (b.get('because') or '')) or gpu.get(b['unit_id']) == 0)]


def gpu_evidence(unit_ids):
    """{unit: 0} for each unit whose only layer-window calls are dropped ones (qsheetgpu.real_calls empty, .drop hit); units with real calls, with
    none at all, or that cannot be measured (no index: {}) are not in it. The same count the sheet prints, qsheetgpu / qgapsort.non_layer_targets."""
    try:
        import qsheet
        import qsheetgpu
        c = qsheet.Ctx()
        xdk = qsheetgpu.xdk_for(c)
        out = {}
        for u in set(unit_ids):
            r = c.units.execute('select lo,hi from unit where unit_id=?', (u,)).fetchone()
            if not r:
                continue
            pf = qsheetgpu.calls(c, r[0], r[1], xdk=xdk)
            if pf and not qsheetgpu.real_calls(pf):
                out[u] = 0
        return out
    except Exception:
        return {}


def new_family_share(blocks):
    return sum(1 for b in blocks if norm(b.get('system_raw')).startswith('new family')) / max(1, len(blocks))


def recorded_members():
    """{page: set of unit ids} recorded by page builds (qreadsys.members over the read store); {} when the store cannot be read"""
    try:
        import qread
        import qreadsys
        c = qread.open_ro()
        if c is None:
            return {}
        try:
            return {p: set(int(u) for u in us) for p, us in qreadsys.members(c).items()}
        finally:
            c.close()
    except Exception:
        return {}


def refusals(blocks, sheet=None, gpu=None, members=None):
    """-> [(rule, fields, text)]; `blocks` as qread.parse_answer gives them (+ optional 'system_raw'); `sheet` {unit: set of the sheet's systems} or None"""
    blocks = dedupe(blocks)
    out = []
    for s, g, chance, ub, ov in step_runs(blocks, sheet):
        out.append(('step', 'system', 'units %d..%d (%d blocks in a row) all name `%s`: chance under random order %.4f, %.0f %% of them with no evidence of their own, '
                    'purposes overlap %.2f; a system decided by unit number is a cutoff, not a reading' % (g[0]['unit_id'], g[-1]['unit_id'], len(g), s, chance, 100 * ub, ov)))
    if len(blocks) >= MIN_BLOCKS:
        sh, bad = boiler(blocks, sheet)
        if sh >= BOILER_MAX:
            out.append(('boiler', 'because, system', '%.0f %% of the blocks (limit %.0f %%) have an empty or repeated `because:` and a page nothing backs: units %s' %
                        (100 * sh, 100 * BOILER_MAX, ' '.join(str(b['unit_id']) for b in bad[:12]) + (' ...' if len(bad) > 12 else ''))))
    rm = render_misfits(blocks, gpu)
    if rm:
        # S111 2026-11-29 (r100unread_10): D3D device-state setters and texture-unit code name their page with no drawing word and make no D3D call (they ARE
        # the device), yet a page build recorded them as members of that very page. Recorded membership (qreadsys.members, never the readings' own
        # `system:` lines, which would be circular) is evidence the word rule does not see.
        mem = members if members is not None else recorded_members()
        rm = [b for b in rm if b['unit_id'] not in mem.get(b.get('system') or '', ())]
    if rm:
        out.append(('render', 'system, purpose, because', '%d block(s) name a render100_* page with no drawing / GPU / texture / shader word in the purpose or because: %s'
                    % (len(rm), ' '.join('%d(%s)' % (b['unit_id'], b['system']) for b in rm[:12]) + (' ...' if len(rm) > 12 else ''))))
    return out


def summary(blocks, sheet=None):
    blocks = dedupe(blocks)
    if not blocks:
        return 'guard: no blocks'
    nm = [b for b in blocks if is_named(b)]
    s = 'guard: %d blocks, %d name a system (%d distinct), %d honest unknown/other/none' % (len(blocks), len(nm), len(set(b['system'] for b in nm)), len(blocks) - len(nm))
    if len(nm) < MIN_BLOCKS:
        s += ' [step and boiler: under %d named blocks, not measured]' % MIN_BLOCKS
    else:
        runs = step_runs(blocks, sheet)
        s += ' [boiler %.2f' % boiler(blocks, sheet)[0] + ', cutoff runs %d]' % len(runs)
    if sheet is None:
        s += ' (sheet systems lines not available: evidence = the page word in the block text only)'
    return s


def check(blocks, sheet=None, gpu=None):
    """-> (refused, lines). Refused only when a rule fires and the plant is not `off`."""
    rs = refusals(blocks, sheet, gpu)
    lines = [summary(blocks, sheet)]
    nf = new_family_share(dedupe(blocks))
    if nf >= NEW_FAMILY_NOTE:
        lines.append('NOTE (not a refusal): %.0f %% of the blocks say `system: new family: ...` (note limit %.0f %%): the pages list may be stale; someone should look.' % (100 * nf, 100 * NEW_FAMILY_NOTE))
    if rs and PLANT == 'off':
        lines.append('guard OFF (planted twin): would refuse: ' + '; '.join(r[0] for r in rs))
        return False, lines
    for rule, fields, text in rs:
        lines.append('REFUSED (%s; fields: %s): %s' % (rule, fields, text))
    if rs:
        lines.append('Nothing stored: a system chosen by a rule is not a reading. Re-read each sheet and judge its `system:` from that sheet alone '
                     '(`unknown` or `new family: <what>` beats a guessed page).')
    return bool(rs), lines


def sheet_systems():
    """{unit_id: set of db systems of its members} = the sheets' `systems:` line, or None when the unit index / db json are not there"""
    try:
        import json
        import glob
        import qunits
        uc = qunits.open_units()
        dbdir = os.path.join(os.path.dirname(os.path.dirname(HERE)), 'src', 'db')
        sysof = {}
        for p in glob.glob(os.path.join(dbdir, '*.json')):
            try:
                for e in json.load(open(p, encoding='utf-8')):
                    if e.get('system'):
                        sysof[int(e['address'], 16)] = e['system']
            except (ValueError, OSError, KeyError, TypeError):
                continue
        out = collections.defaultdict(set)
        for f, u in uc.execute('select func,unit_id from units'):
            if f in sysof:
                out[u].add(sysof[f])
        import qread        # the tool-recorded members of a stored page (q read system --from / q read members): evidence no labeller wrote
        rc = qread.open_ro()
        if rc is not None:
            for sy, u in rc.execute('select system,unit_id from system_unit'):
                out[u].add(sy)
            rc.close()
        return out
    except Exception:       # a missing index: the guard still runs on the text alone, and says so
        return None


def stored_batches(prefixes, path=None):
    """-> {(batch, when_): [block dicts]} of the stored readings of batches starting with any prefix (read-only; one entry per store call)"""
    import sqlite3
    import qread
    path = path or qread.READ_DB
    c = sqlite3.connect('file:%s?mode=ro' % path.replace('\\', '/'), uri=True)
    out = collections.defaultdict(list)
    for b in sorted({r[0] for r in c.execute('select distinct batch from unit_read') if r[0]}):
        if not any(b.startswith(p) for p in prefixes):
            continue
        for u, p, cf, bc, sy, w in c.execute('select unit_id,purpose,confidence,because,system,when_ from unit_read where batch=? order by id', (b,)):
            out[(b, w)].append({'unit_id': u, 'purpose': p, 'confidence': cf, 'because': bc or '', 'system': sy or '', 'system_raw': ''})
    c.close()
    return out


def main(argv):
    """py -I tools/q/qreadguard.py BATCH_PREFIX [...]   what the guard would say of the stored batches (read-only)"""
    if not argv:
        print(main.__doc__)
        return 2
    sh = sheet_systems()
    st = stored_batches(argv)
    for (b, w), blocks in sorted(st.items()):
        refused, lines = check(blocks, sh)
        print('%s (stored %s): %s' % (b, w, 'WOULD REFUSE' if refused else 'passes'))
        for ln in lines:
            print('   ' + ln)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
