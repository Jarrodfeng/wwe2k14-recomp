r"""qanswer_prec (S112 ANSWERPREC): how often is a `q answer` LODGED / PARTIAL verdict the RIGHT note? A measure, not a rule change.

    py -I tools\q\qanswer_prec.py [--json OUT] [--worst N] [--limit N] [--symptom TEXT]

For every note of the frozen HELD set (tools\q\heldback_s112.json), with ALL held notes hidden (WWE_QROUTE_EXCLUDE = qheldback --env, as qhitrate does),
qanswer.analyse runs in-process on the note's question (qbrief_coverage.question_of: heading + `Question` paragraph, else the heading). The sources
(claim rows, note answers, system sections, gamediff leads) are read ONCE; per question the section search + analyse is timed.
What is NOT run: the `q brief` reads of qanswer.run (settled / route / claims / site, the background pack). So a PARTIAL here is analyse()'s own PARTIAL
(a [C] candidate that does not lodge, or >= 2 overlapping terms); `run` also upgrades a NOT LODGED to PARTIAL on a routed area, which has no candidate to grade
and is counted NONE here.

Grade (mechanical): the answer's candidates (top; for PARTIAL top + weak) are each reduced to a set of game FUNCTIONS (an address mapped to the function
start that contains it): a note / claim candidate = the addresses of its note's [C] claims (qkinds.claims_of: the lodged rows, else its [C] lines) plus
its own function keys; a section candidate = the function keys of its window. The held note's set = the addresses of its own [C] claims.
  RIGHT  a candidate shares >= 1 function with the held note      WRONG  none does      NONE  no verdict (NOT LODGED, or a NOT A BUG note).
Limit: a candidate that answers the same bug in other functions is graded WRONG (a mechanical grade is a lower bound on RIGHT).

Rules table: each cheap candidate rule is applied after the fact to the LODGED cases: how many WRONG it would refuse, how many RIGHT it would lose.
"""
import bisect
import glob
import json
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import qheldback  # noqa: E402

RX = qheldback.RX_ADDR


def addrs_of(text):
    return {int(a or b, 16) for a, b in RX.findall(text)}


class Grader:
    def __init__(self, fset):
        self.starts = sorted(fset or [])
        self.paths = {}
        for p in glob.glob(os.path.join(ROOT, 'docs', 'research', '**', '*.md'), recursive=True):
            self.paths.setdefault(os.path.splitext(os.path.basename(p))[0], []).append(p)
        self.cache = {}

    def fn(self, a):
        i = bisect.bisect_right(self.starts, a) - 1
        return self.starts[i] if i >= 0 else a

    def stem_funcs(self, stem):
        if stem not in self.cache:
            import qkinds
            out = set()
            for p in self.paths.get(stem, []):
                sess = p.replace('\\', '/').split('/')[-2]
                text = open(p, encoding='utf-8', errors='replace').read()
                for c in qkinds.claims_of(sess, stem, text):
                    out |= {self.fn(a) for a in addrs_of(c)}
            self.cache[stem] = out
        return self.cache[stem]

    def cand_funcs(self, c):
        out = {int(k[4:], 16) for k in c.get('fk', ())}
        stem = c.get('stem') or (os.path.splitext(os.path.basename(str(c.get('where')).replace('\\', '/')))[0] if c['kind'] in ('note', 'claim') else None)
        if stem:
            out |= self.stem_funcs(stem)
        return out, stem


def stem_name(c):
    return c.get('stem') or os.path.splitext(os.path.basename(str(c.get('where')).replace('\\', '/').split(':')[0]))[0]


def grade(res, held_funcs, gr):
    v = res['verdict']
    if v not in ('LODGED', 'PARTIAL'):
        return 'NONE', None, None
    cs = list(res['top']) + (list(res['weak']) if v == 'PARTIAL' else [])
    shared, lodged_stem, any_right = None, None, False
    for c in cs:
        f, st = gr.cand_funcs(c)
        if lodged_stem is None:
            lodged_stem = stem_name(c)
        if f & held_funcs:
            any_right = True
            shared, lodged_stem = sorted(f & held_funcs), stem_name(c)
            break
    return ('RIGHT' if any_right else 'WRONG'), lodged_stem, shared


def features(res):
    """what a refusing rule could look at"""
    best = res['top'][0]
    spec = res.get('specific', [])
    stems = {stem_name(c) for c in res['top']}
    return {'c': round(best['c'], 2), 'm': best['m'], 'n_top': len(res['top']), 'n_notes': len(stems), 'strong': 'STRONG' in res['why'],
            'tie': bool(res.get('basis')), 'spec': len(spec), 'spec_missing': [t for t in spec if t not in best['M']], 'best_kind': best['kind'],
            'terms': res['terms'], 'M': best['M']}


RULES = [
    ('A  two agreeing candidates from two different notes (a STRONG lone one no longer lodges)', lambda f: f['n_notes'] >= 2 or f['tie']),
    ('B  every SPECIFIC term of the symptom is in the best (none missing)', lambda f: not f['spec_missing'] or f['tie']),
    ('A+B both', lambda f: (f['n_notes'] >= 2 or f['tie']) and (not f['spec_missing'] or f['tie'])),
    ('C  best holds >= 4 specific terms', lambda f: f['m'] >= 4 or f['tie']),
    ('B+C', lambda f: (not f['spec_missing'] or f['tie']) and (f['m'] >= 4 or f['tie'])),
]


def run_symptom(text, state, gr):
    import qanswer as A
    t = time.time()
    T = A.terms_of(text)
    sections = A.section_cands(T) if T else []
    res = A.analyse(text, state['rows'], state['notes'], sections, leads=state['leads'])
    res['dt'] = time.time() - t
    return res


def main(argv):
    import qanswer as A
    import qbrief_coverage
    import qclaimview
    import qanswer_game as G
    frozen = json.load(open(qheldback.OUT, encoding='utf-8'))
    held = sorted((n for n in frozen['notes'] if n['set'] == 'held'), key=lambda n: n['note'])
    os.environ['WWE_QROUTE_EXCLUDE'] = ','.join(sorted(n['stem'] for n in held))
    t0 = time.time()
    state = {'rows': qclaimview.all_rows(), 'notes': A.note_cands(dropped={}), 'leads': G.load_leads()}
    gr = Grader(G.funcs())
    load = time.time() - t0
    import qkinds
    if '--symptom' in argv:
        res = run_symptom(argv[argv.index('--symptom') + 1], state, gr)
        print('verdict %s; %s' % (res['verdict'], res['why']))
        for c in res['top']:
            print('  [%s] %s c %.2f m %d M=%s' % (c['kind'], c['where'], c['c'], c['m'], ' '.join(c['M'])))
        if res['verdict'] == 'LODGED':
            f = features(res)
            print('  features: %s' % {k: v for k, v in f.items() if k not in ('terms', 'M')})
            for name, fn in RULES:
                print('  rule %-90s %s' % (name, 'keeps' if fn(f) else 'REFUSES'))
        return 0
    lim = int(argv[argv.index('--limit') + 1]) if '--limit' in argv else len(held)
    nworst = int(argv[argv.index('--worst') + 1]) if '--worst' in argv else 10
    rows = []
    for n in held[:lim]:
        text = open(os.path.join(ROOT, n['note']), encoding='utf-8', errors='replace').read()
        q = qbrief_coverage.question_of(text)
        sess = n['note'].split('/')[2]
        hf = set()
        for c in qkinds.claims_of(sess, n['stem'], text):
            hf |= {gr.fn(a) for a in addrs_of(c)}
        res = run_symptom(q, state, gr)
        g, lstem, shared = grade(res, hf, gr)
        row = {'held': n['stem'], 'verdict': res['verdict'], 'grade': g, 'lodged': lstem, 'shared_funcs': ['sub_%08X' % a for a in (shared or [])][:4],
               'held_funcs': len(hf), 'dt': round(res['dt'], 2), 'question': q[:200]}
        if res['verdict'] == 'LODGED':
            row['features'] = features(res)
        elif res['verdict'] == 'PARTIAL' and res['top']:
            row['features'] = features(res)
        rows.append(row)
    cnt = lambda v, g: sum(1 for r in rows if r['verdict'] == v and r['grade'] == g)
    lr, lw, pr, pw = cnt('LODGED', 'RIGHT'), cnt('LODGED', 'WRONG'), cnt('PARTIAL', 'RIGHT'), cnt('PARTIAL', 'WRONG')
    nb = sum(1 for r in rows if r['verdict'] == 'NOT A BUG')
    none = sum(1 for r in rows if r['verdict'] not in ('LODGED', 'PARTIAL', 'NOT A BUG'))
    pn = sum(1 for r in rows if r['verdict'] == 'PARTIAL' and r['grade'] == 'NONE')
    unm = sum(1 for r in rows if not r['held_funcs'])
    dts = sorted(r['dt'] for r in rows)
    print('q answer precision, %d held notes (all hidden), sources read once in %.1f s' % (len(rows), load))
    print('  LODGED  right %d  wrong %d   precision %s' % (lr, lw, '%.0f%%' % (100.0 * lr / (lr + lw)) if lr + lw else 'n/a'))
    print('  PARTIAL right %d  wrong %d   (PARTIAL with no candidate to grade: %d)' % (pr, pw, pn))
    print('  NOT A BUG %d   NONE (NOT LODGED) %d   held notes with no game function in their [C] claims (always WRONG when answered): %d' % (nb, none, unm))
    print('  time per question: median %.2f s, max %.2f s, total %.1f s' % (dts[len(dts) // 2] if dts else 0, dts[-1] if dts else 0, sum(dts)))
    lod = [r for r in rows if r['verdict'] == 'LODGED']
    print('rules applied after the fact to the %d LODGED cases (refuses WRONG of %d / loses RIGHT of %d):' % (len(lod), lw, lr))
    for name, fn in RULES:
        rw = sum(1 for r in lod if r['grade'] == 'WRONG' and not fn(r['features']))
        lo = sum(1 for r in lod if r['grade'] == 'RIGHT' and not fn(r['features']))
        print('  %-92s refuses %d wrong, loses %d right' % (name, rw, lo))
    bad = sorted((r for r in rows if r['verdict'] == 'LODGED' and r['grade'] == 'WRONG'), key=lambda r: -(r['features']['c'] + 0.05 * r['features']['m']))[:nworst]
    print('worst WRONG LODGED (most confident first):')
    for r in bad:
        f = r['features']
        print('  held %s -> lodged %s   c %.2f m %d notes %d strong %s   shared words: %s   missing spec: %s' % (
            r['held'], r['lodged'], f['c'], f['m'], f['n_notes'], f['strong'], ' '.join(f['M']), ' '.join(f['spec_missing']) or '-'))
    if '--json' in argv:
        json.dump(rows, open(argv[argv.index('--json') + 1], 'w', encoding='utf-8'), indent=1)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
