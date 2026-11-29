r"""qreadshader (S112 SHADERREAD2): the guard of `q read store ... --db out\harness\index\shader_read.s1.db` (the game-shader store). Called by qread.main store.

Why a second guard: qreadguard.py judges GAME-CODE units. Its render rule (a render100_* page needs a drawing word and real GPU calls) is a CPU-unit rule and
misfired on shader groups (a shader group has no D3D calls at all), which pushed labellers to EDIT answers to get past it; and it scored the templated
batches (a gen.py per agent built every answer block from variant names, ctab and sampler lines) boiler 0.00, so it did not see them. Here:

  pages     a block that names a render100_* system must name one of the pages the unit's sheet reaches (the sheet's `pages:` line: the stored pages of
            the code that sets the shader's constants). A render100_* name on a unit whose sheet shows no pages is refused too. REPLACES the render rule.
  template  (S112 fit, see TEMPLATE_* below) the blocks of a batch must not share a skeleton: every field of the block (purpose, because, look, inputs,
            missing, deltas) is masked (numbers, hashes, constant / sampler / variant names -> N / X; names collapse), cut into 4-word grams, and a gram
            counts as `shared` when it occurs in >= max(3, 30 % of the blocks). The batch score = the mean over blocks of the share of its grams that are
            shared. Score >= TEMPLATE_MAX refuses the batch (nothing stored; the units that carry most shared grams are named).
  step, boiler   qreadguard's own two rules, with the unit's sheet pages as the evidence (a cutoff by unit number, a repeated empty `because:`).

Fit (the real files, 2026-11-29; tools\q\qreadshader_selftest.py holds the fixtures and re-measures them):
  the 6 scripted batches (a gen.py per agent): 0.554 0.719 0.747 0.757 0.827 and 0.011  (5 of 6 are >= 0.55)
  shader_01 (hand-written, 90 blocks): 0.094;  the 326 game-code labelling batches in read.s2.db (>= 10 units): median 0.00, p90 0.35, 23 of them >= 0.40
  THRESHOLD 0.40 = the gap between shader_01 (0.094) and the weakest of the 5 caught scripted batches (0.554), nearer the hand-written side because a
  false refusal costs one re-run and a missed template costs a whole batch of fake readings.
Known limit (said, not hidden): the sixth scripted batch (a68f..., 0.011) is a per-family prose table: its sentences differ from block to block, it is
  less repetitive than shader_01 itself, and no skeleton measure separates the two. The template rule therefore does NOT refuse it; the family-sheet design
  (one block per family, nothing to repeat) is what makes such a table pointless, and `step` / `pages` still apply to it.
Not applied to the game-code store: 23 of its 326 batches (getter / setter tables, tiny accessors: legitimately one skeleton) score >= 0.40.
Plant switch for the twins: WWE_SHADERGUARD_PLANT=off (the measures print, the refusal does not).
"""
import collections
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qnames  # noqa: E402
import qreadguard  # noqa: E402

TEMPLATE_N = 4              # words per gram
TEMPLATE_SHARE_FRAC = 0.30  # a gram is `shared` when it occurs in this share of the blocks ...
TEMPLATE_SHARE_MIN = 3      # ... and in at least this many
TEMPLATE_MAX = 0.40         # batch score at or over this refuses
TEMPLATE_MIN_BLOCKS = 10    # under it the shares mean nothing
FIELDS = ('purpose', 'because', 'look', 'inputs', 'missing', 'deltas')
FAMILY_UNIT_BASE = 10000    # family F0007 is unit 10007; group G0091 is unit 91
PLANT = os.environ.get('WWE_SHADERGUARD_PLANT', '')
TOK = re.compile(r'[A-Za-z_][A-Za-z0-9_]*|\d+(?:\.\d+)?')


def out_dir():
    """out\\shadermap of the MAIN checkout (qnames.IDX = <main>\\out\\harness\\index)"""
    return os.path.join(os.path.dirname(os.path.dirname(qnames.IDX)), 'shadermap')


def is_shader_db(path):
    return bool(path) and os.path.basename(path).startswith('shader_read')


# ------------------------------------------------------------ the template rule
def mask(text):
    """words of `text`, numbers -> N, hashes dropped, constant / sampler / variant / effect names -> X (a run of N or X collapses to one)"""
    out = []
    text = re.sub(r'\b[0-9a-fA-F]{6,}\b', ' 0 ', text or '')
    for t in TOK.findall(text):
        if t[0].isdigit():
            m = 'N'
        elif '_' in t or any(ch.isdigit() for ch in t) or re.search(r'[a-z][A-Z]', t) or (len(t) > 1 and t.isupper()) or (t[0].isupper() and re.search(r'[A-Z]', t[1:])):
            m = 'X'
        else:
            m = t.lower()
        if m in ('N', 'X') and out and out[-1] == m:
            continue
        out.append(m)
    return out


def grams(toks, n=TEMPLATE_N):
    s = set()
    for i in range(len(toks) - n + 1):
        g = tuple(toks[i:i + n])
        if sum(1 for x in g if x in ('N', 'X')) >= n - 1:      # a gram that is all names says nothing about the skeleton
            continue
        s.add(g)
    return s


def template_score(texts):
    """-> (score, [(share, index)] per block): see the module doc"""
    gs = [grams(mask(t)) for t in texts]
    df = collections.Counter(g for s in gs for g in s)
    thr = max(TEMPLATE_SHARE_MIN, math.ceil(TEMPLATE_SHARE_FRAC * len(gs)))
    sh = [sum(1 for g in s if df[g] >= thr) / max(1, len(s)) for s in gs]
    return (sum(sh) / len(sh) if sh else 0.0), sh


def raw_blocks(text):
    """-> [(label, unit_id or None, joined text of the fields)] from an answer file (every `## ` block that is not `patterns`)"""
    out = []
    for part in re.split(r'(?m)^##\s', text):
        if not part.strip() or part.lower().startswith('patterns'):
            continue
        lines = part.splitlines()
        label, unit, t = lines[0].strip(), None, []
        for ln in lines[1:]:
            s = ln.strip().lstrip('-*').replace('`', '').replace('**', '').strip()
            m = re.match(r'(unit|purpose|because|look|inputs|missing|deltas)\s*:\s*(.*)', s, re.I)
            if not m:
                continue
            k, v = m.group(1).lower(), m.group(2)
            if k == 'unit':
                mm = re.match(r'\d+', v)
                unit = int(mm.group(0)) if mm else None
            else:
                t.append(re.sub(r'\|\s*confidence\s*:\s*\w+\s*\|\s*because\s*:', ' ', v) if k == 'purpose' else v)
        out.append((label, unit, ' '.join(t)))
    return out


def template_refusal(text):
    """-> (score, n blocks, refusal text or None)"""
    rb = raw_blocks(text)
    if len(rb) < TEMPLATE_MIN_BLOCKS:
        return 0.0, len(rb), None
    score, sh = template_score([r[2] for r in rb])
    if score < TEMPLATE_MAX:
        return score, len(rb), None
    top = sorted(zip(sh, rb), key=lambda x: -x[0])[:8]
    return score, len(rb), ('the blocks share one skeleton (4-word grams, names and numbers masked: score %.2f, limit %.2f, fitted on the scripted batches vs the '
                            'hand-written one); most templated: %s. Write each answer from what its own sheet shows, in your own words; a script or a copied '
                            'sentence shape is not a reading.' % (score, TEMPLATE_MAX, ' '.join('%s(%.2f)' % (r[0], s) for s, r in top)))


# ------------------------------------------------------------ the pages rule
def sheet_pages(dirs=None):
    """{unit_id: set of pages} from the `pages:` line of every sheet: out\\shadermap\\sheets\\G####.txt (unit = the number) and out\\shadermap\\families\\F####.txt
    (unit = FAMILY_UNIT_BASE + the number). Rebuilt from the sheets each call (out\\ is scratch); {} when there are none."""
    od = out_dir()
    dirs = dirs or ((os.path.join(od, 'sheets'), 'G', 0), (os.path.join(od, 'families'), 'F', FAMILY_UNIT_BASE))
    out = {}
    for d, pre, base in dirs:
        if not os.path.isdir(d):
            continue
        for fn in os.listdir(d):
            m = re.fullmatch(pre + r'(\d+)\.txt', fn)
            if not m:
                continue
            pg = set()
            with open(os.path.join(d, fn), encoding='utf-8', errors='replace') as fh:
                for ln in fh:
                    if ln.startswith('pages:'):
                        pg = {p.strip() for p in ln[6:].split(',') if p.strip()}
                        break
                    if ln.startswith('---'):
                        break
            out[base + int(m.group(1))] = pg
    return out


def pages_misfits(blocks, pages):
    """the blocks that name a render100_* page the unit's sheet does not reach (the real check that replaces qreadguard's render rule)"""
    return [b for b in blocks if (b.get('system') or '').startswith('render100_') and b['system'] not in pages.get(b['unit_id'], ())]


# ------------------------------------------------------------ the guard
def check(text, blocks, pages=None):
    """-> (refused, lines). `blocks` = qread.parse_answer(text)[0]; `pages` = sheet_pages() (None: read the sheets)"""
    pages = sheet_pages() if pages is None else pages
    blocks = qreadguard.dedupe(blocks)
    lines = [qreadguard.summary(blocks, pages or None)]
    rs = []
    for s, g, chance, ub, ov in qreadguard.step_runs(blocks, pages):
        rs.append(('step', 'units %d..%d (%d blocks in a row) all name `%s`: chance under random order %.4f; a system decided by unit number is a cutoff' % (
            g[0]['unit_id'], g[-1]['unit_id'], len(g), s, chance)))
    if len(blocks) >= qreadguard.MIN_BLOCKS:
        sh, bad = qreadguard.boiler(blocks, pages)
        if sh >= qreadguard.BOILER_MAX:
            rs.append(('boiler', '%.0f %% of the blocks have an empty or repeated `because:` and a page their sheet does not reach: units %s' % (
                100 * sh, ' '.join(str(b['unit_id']) for b in bad[:12]))))
    pm = pages_misfits(blocks, pages)
    if pm:
        rs.append(('pages', '%d block(s) name a render100_* page the unit\'s sheet does not reach (its `pages:` line): %s. Name one of the sheet\'s pages, or `unknown`.' % (
            len(pm), ' '.join('%d(%s)' % (b['unit_id'], b['system']) for b in pm[:12]) + (' ...' if len(pm) > 12 else ''))))
    score, nb, tr = template_refusal(text)
    lines.append('template score %.3f over %d blocks (limit %.2f)%s' % (score, nb, TEMPLATE_MAX, '' if nb >= TEMPLATE_MIN_BLOCKS else ' [under %d blocks, not measured]' % TEMPLATE_MIN_BLOCKS))
    if tr:
        rs.append(('template', tr))
    if rs and PLANT == 'off':
        lines.append('guard OFF (planted twin): would refuse: ' + '; '.join(r[0] for r in rs))
        return False, lines
    for rule, txt in rs:
        lines.append('REFUSED (%s): %s' % (rule, txt))
    if rs:
        lines.append('Nothing stored. Never edit an answer to get past the guard: hand the refusal back.')
    return bool(rs), lines
