r"""qkinds (S112 step 1): the question inventory, from evidence. Which KINDS of fact settled past probe questions, and how often.

    py -I tools\q\qkinds.py                    the kind table (notes / claims / bug-deciding notes per kind), the q verbs the notes used
    py -I tools\q\qkinds.py --leftovers N      N unsorted claims (for a cheap reader to place)
    py -I tools\q\qkinds.py --kind K [--n N]   N example claims of kind K
    py -I tools\q\qkinds.py --json OUT         the whole inventory (note -> question, verbs, claims with kinds) for steps 2-4

Question kind served: this IS the inventory every later extractor is chosen from (SESSION112_PLAN step 1, "kinds by frequency").

Notes read (never the held-back set, tools\q\heldback_s112.json, which this refuses to open):
  * the BUILT half of the frozen renderer pool;
  * S111's menu / input probe notes: docs\research\s111\*.md outside the pool with a [C] mark and >= 2 game addresses.
A note's claims: its lodged rows db\claims\s<N>_<STEM>.json when it has them, else its own lines that carry a [C] mark.
A claim's kind: the FIRST rule of KINDS whose pattern matches (ordered most specific first); none = `unsorted`.
A note is BUG-DECIDING when it has a `Sites the build will touch` section (it ended in a build).
"""
import collections
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import qheldback  # noqa: E402
import qbrief_coverage  # noqa: E402

A = r'(?:\+(?:0x)?[0-9A-Fa-f]+\b|\bR\+\d+|\bp\+\d+|\bfield\b|\bword\b|\bbyte\b|\bflag\b|\bmember\b|\boffset\b)'
KINDS = [
    # (kind, what fact settles it, regex)
    ('ours', 'what OUR code does (q ours / our source)',
     r'(?i)\b(?:ours?|we|the recomp|our code|our (?:hook|path|renderer|reader|shader)|src[\\/]|\w+\.(?:h|cpp|inc|glsl|py)\b|REX_HOOK|WWE2K14_|--wwe2k14_)'),
    ('table', 'what a table / switch / dispatch maps (vtable slot, handler table, id table)',
     r'(?i)\b(?:table|switch|vtable|vslot|slot \+?\d+|handler|dispatch(?:es|er)?|maps? (?:\w+ )?(?:to|through)|indexed by|jump table|case \d+)'),
    ('state', 'which GPU / render state a draw sets (blend, depth, stencil, target, sampler, shader constant, format)',
     r'(?i)\b(?:blend\w*|depth|z-?(?:test|write)|stencil|alpha ?test|alpharef|cull\w*|sampler|texture|render ?target|resolve|viewport|scissor|SetRenderState|SetTexture|SetSampler|shader constants?|constant register|[VP]S c\d+|vertex shader|pixel shader|surface|format|D3D\w*|EDRAM|mip\w*|draw(?:s|n)? (?:call|with)|primitive)'),
    ('branch', 'what follows from a flag / test (when X is set, the code skips / draws / returns)',
     r'(?i)(?:\b(?:when|while|unless|only if|if)\b[^.;]{0,80}\b(?:set|clear|zero|non-?zero|true|false|null|==|!=|>=|<=|is \d|are \d|equals?)\b|\b(?:skips?|returns early|early return|bails|gates?|gated|branch(?:es)? on)\b)'),
    ('filedata', 'what a game FILE holds (a pac / bank / section / record, its ids and names)',
     r'(?i)(?:\.pac\b|\.bik2?\b|\bpac\b|\bbanks?\b|\bsection\b|\bleaf\b|\bp\d+\b|\brecords?\b|\bids? \d+|\bnames? \(|\bentries\b|\bm2\b|\blua\b|\bscripts?\b)'),
    ('source', 'where a value comes from (its writer, the load it is copied from, the file field)',
     r'(?i)\b(?:written by|writes?|stores?|stw|stfs|set by|sets|copied from|copies|comes from|loaded from|loads?|filled by|reads?|read from|taken from|from the file|parsed)\b'),
    ('holds', 'what a field / word / value holds (its meaning, unit, range)',
     A + r'[^.;]{0,60}\b(?:holds?|is the|is a|means|keeps|contains|counts?|index|pointer|points? to|= ?\d|the number of)\b|(?i:\b(?:holds?|is the|means)\b)'),
    ('call', 'who calls what (callers, the chain, the call that reaches a function)',
     r'(?i)\b(?:calls?|called (?:by|from)|caller|callee|reached (?:from|by)|reaches|invok\w+|thunk|tail[- ]?call)\b'),
    ('value', 'a constant / formula the code uses (scale, multiplier, the computed value)',
     r'(?i)\b(?:multipl\w+|scale[sd]?|divid\w+|adds?|subtract\w*|computes?|formula|times|\d+\.\d+|0x[0-9A-F]{8}\b|\d+ ?(?:px|bytes|ms))'),
    ('lifetime', 'when / how often / in what order (create, free, per frame, before / after)',
     r'(?i)\b(?:alloc\w*|free[sd]?|creat\w+|destroy\w*|per frame|each frame|every frame|once|before|after|order|first|last|timer|frame)\b'),
    ('observed', 'what a run / log / capture showed', r'(?i)\b(?:run \d+|log|capture|census|observed|seen in)\b'),
]
KRX = [(k, w, re.compile(rx)) for k, w, rx in KINDS]
RX_ADDR = qheldback.RX_ADDR


def kind_of(text):
    for k, _w, rx in KRX:
        if rx.search(text):
            return k
    return 'unsorted'


def claims_of(sess, stem, text):
    cf = os.path.join(ROOT, 'db', 'claims', '%s_%s.json' % (sess, stem))
    if os.path.isfile(cf):
        try:
            d = json.load(open(cf, encoding='utf-8'))
            rows = d if isinstance(d, list) else d.get('claims', [])
            out = [r.get('claim', '') for r in rows if isinstance(r, dict) and r.get('mark', 'C') == 'C' and r.get('claim')]
            if out:
                return out
        except (OSError, ValueError):
            pass
    out = []
    for ln in text.splitlines():
        if '[C]' not in ln or ln.lstrip().startswith('#'):
            continue
        if ln.lstrip().startswith('|'):
            cells = [c.strip() for c in ln.strip().strip('|').split('|')]
            ln = max(cells, key=len) if cells else ln
        ln = re.sub(r'[*`]', '', ln).strip(' -')
        if len(ln) > 20:
            out.append(ln[:400])
    return out


def notes():
    frozen = json.load(open(qheldback.OUT, encoding='utf-8'))
    held = {n['note'] for n in frozen['notes'] if n['set'] == 'held'}
    pool = {n['note'] for n in frozen['notes']}
    sel = [(n['note'], 'renderer') for n in frozen['notes'] if n['set'] == 'built']
    d = os.path.join(ROOT, 'docs', 'research', 's111')
    for f in sorted(os.listdir(d)):
        rel = 'docs/research/s111/' + f
        if not f.endswith('.md') or rel in pool or qheldback.EXCLUDE_RX.match(f[:-3]):
            continue
        t = open(os.path.join(d, f), encoding='utf-8', errors='replace').read()
        if '[C]' in t and len(set(RX_ADDR.findall(t))) >= 2:
            sel.append((rel, 'menu_input'))
    assert not any(p in held for p, _ in sel)
    return sel


def inventory():
    inv = []
    for rel, group in notes():
        sess, f = rel.split('/')[2], rel.split('/')[3]
        stem = f[:-3]
        text = open(os.path.join(ROOT, rel), encoding='utf-8', errors='replace').read()
        cl = [{'claim': c, 'kind': kind_of(c)} for c in claims_of(sess, stem, text)]
        verbs = collections.Counter(v for v, _t in qbrief_coverage.calls_read(qbrief_coverage.read_section(text)))
        inv.append({'note': rel, 'group': group, 'question': qbrief_coverage.question_of(text)[:600],
                    'bug': 'Sites the build will touch' in text, 'verbs': dict(verbs), 'claims': cl})
    return inv


def table(inv):
    by_note, by_claim, by_bug, keyed = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()
    rx_off = re.compile(r'\+(?:0x)?[0-9A-Fa-f]{1,5}\b')
    for n in inv:
        for c in n['claims']:
            if RX_ADDR.search(c['claim']) and rx_off.search(c['claim']):
                keyed[c['kind']] += 1
    by_group = collections.defaultdict(collections.Counter)
    verbs = collections.Counter()
    for n in inv:
        ks = {c['kind'] for c in n['claims']}
        for c in n['claims']:
            by_claim[c['kind']] += 1
        for k in ks:
            by_note[k] += 1
            by_group[n['group']][k] += 1
            if n['bug']:
                by_bug[k] += 1
        verbs.update(n['verbs'])
    nn = len(inv)
    print('question inventory: %d notes (%s), %d claims, %d bug-deciding notes' % (
        nn, ', '.join('%s %d' % (g, sum(1 for n in inv if n['group'] == g)) for g in sorted({n['group'] for n in inv})),
        sum(by_claim.values()), sum(1 for n in inv if n['bug'])))
    print('%-9s %6s %6s %6s %6s %6s %6s  %s' % ('kind', 'notes', 'share', 'bug', 'claims', 'keyed', 'menu', 'settled by'))
    whats = {k: w for k, w, _ in KINDS}
    whats['unsorted'] = '(no rule matched: mostly line-wrap fragments and spec text)'
    for k, c in by_note.most_common():
        print('%-9s %6d %5.0f%% %6d %6d %6d %6d  %s' % (k, c, 100.0 * c / nn, by_bug[k], by_claim[k], keyed[k], by_group['menu_input'][k], whats.get(k, '')))
    print('keyed = claims naming a game address AND a +offset (the shape a field sheet holds): %d of %d' % (sum(keyed.values()), sum(by_claim.values())))
    print('q verbs in What I read (notes with the section: %d): %s' % (sum(1 for n in inv if n['verbs']),
          ', '.join('%s %d' % kv for kv in verbs.most_common(20))))


def main(argv):
    inv = inventory()
    if '--json' in argv:
        out = argv[argv.index('--json') + 1]
        with open(out, 'w', encoding='utf-8') as fh:
            json.dump(inv, fh, indent=1)
        print('wrote', out)
    if '--leftovers' in argv or '--kind' in argv:
        k = 'unsorted' if '--leftovers' in argv else argv[argv.index('--kind') + 1]
        n = int(argv[argv.index('--leftovers') + 1]) if '--leftovers' in argv else (int(argv[argv.index('--n') + 1]) if '--n' in argv else 20)
        rows = [(x['note'], c['claim']) for x in inv for c in x['claims'] if c['kind'] == k]
        print('%s: %d claims; first %d' % (k, len(rows), min(n, len(rows))))
        for note, c in rows[:n]:
            print('  [%s] %s' % (note.split('/')[-1][:-3], c[:220]))
        return 0
    table(inv)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
