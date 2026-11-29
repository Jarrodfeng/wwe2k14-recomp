r"""Selftest of the ours-labeller templating guard (S111 OURSGUARD): py -I tools\q\qoursguard_selftest.py   (exit 0 = every case held; 0 game runs)

Fixtures: a templated batch (one tuple, one missing text, near-identical decides) is refused; a nearest-page batch (one system, confidence low) is
refused; a diverse batch passes. The planted twin (WWE_QOURSGUARD_PLANT=off, child run) must let the templated fixture through. When the real
answers of OURS100 exist (out\ours100\answers\batch_*.txt in the main checkout) the table of measures per batch is printed and checked:
batch_8, batch_9, batch_11 refused; batch_1..7 and batch_10 pass.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qoursguard as G
import qourssheet as S

ANS = r'C:\Users\Jarrod\wwe2k14-recomp\out\ours100\answers'
fails = []


def ok(cond, what):
    print('  %s %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


def block(i, **kw):
    b = {'file': 'f%d.cpp' % i, 'name': 'fn%d' % i, 'decides': 'whether thing number %d is drawn' % i, 'kind': 'pick', 'origin': 'unknown', 'citation': 'none',
         'system': 'render100_draw_record', 'follows': 'none on the sheet', 'class_ok': 'yes', 'class_to': '', 'missing': 'nothing', 'confidence': 'low'}
    b.update(kw)
    return b


WORDS = ['alpha beta gamma', 'delta epsilon zeta', 'eta theta iota', 'kappa lambda mu', 'nu xi omicron', 'pi rho sigma', 'tau upsilon phi', 'chi psi omega']


def diverse(n=40):
    out = []
    for i in range(n):
        out.append(block(i, decides='%s %s picks %d' % (WORDS[i % 8], WORDS[(i * 3 + 1) % 8], i), origin=['LOOK', 'HABIT', 'OWN-DESIGN', 'unknown'][i % 4],
                         citation=['yes', 'no', 'none'][i % 3], follows='sub_8%07X' % i if i % 2 else 'none on the sheet', class_ok=['yes', 'no'][i % 5 == 0],
                         system=['render100_draw_record', 'ours-only', 'render100_frame_present', 'render100_targets_post', 'render100_shaders_materials'][i % 5],
                         missing='gap %s %d' % (WORDS[i % 8], i), confidence=['low', 'medium', 'high'][i % 3]))
    return out


def templated():
    return [block(i, decides='whether the shadow pass draws the crowd card') for i in range(40)]


def nearest():
    b = diverse()
    for x in b:
        x['system'] = 'render100_scene_light_0'
        x['confidence'] = 'low'
    return b


def main():
    if len(sys.argv) > 1 and sys.argv[1] == '--child-templated':
        refused, lines = G.check(templated())
        print('\n'.join(lines))
        return 1 if refused else 0
    print('fixtures')
    ok(G.refusals(diverse()) == [], 'a diverse batch passes: %s' % G.summary(diverse()))
    t = G.refusals(templated())
    ok({r[0] for r in t} >= {'tuple', 'missing', 'decides'}, 'a templated batch is refused by tuple, missing, decides: %s' % [r[0] for r in t])
    n = G.refusals(nearest())
    ok([r[0] for r in n] == ['system'], 'a nearest-page batch (one system, confidence low) is refused by system only: %s' % [r[0] for r in n])
    ok(G.refusals(templated()[:5]) == [], 'under %d blocks is not measured' % G.MIN_BLOCKS)
    ok('class-ok no' in G.summary(diverse()) and 'origins' in G.summary(diverse()), 'the summary line names class-ok no and the origins histogram')
    r = subprocess.run([sys.executable, '-I', os.path.abspath(__file__), '--child-templated'], capture_output=True, text=True, env=dict(os.environ))
    ok(r.returncode == 1 and 'REFUSED' in r.stdout, 'child run, guard on: templated fixture refused (exit 1)')
    r = subprocess.run([sys.executable, '-I', os.path.abspath(__file__), '--child-templated'], capture_output=True, text=True,
                       env=dict(os.environ, WWE_QOURSGUARD_PLANT='off'))
    ok(r.returncode == 0 and 'guard OFF' in r.stdout, 'planted twin (guard off): templated fixture goes through')
    print('real batches (%s)' % ANS)
    want_refused = {8, 9, 11}
    if not os.path.isdir(ANS):
        print('  (answers folder absent: real-batch table skipped)')
    else:
        for k in range(1, 12):
            p = os.path.join(ANS, 'batch_%d.txt' % k)
            if not os.path.exists(p):
                continue
            with open(p, encoding='utf-8', errors='replace') as fh:
                blocks, _ = S.parse_answers(fh.read())
            rs = [x[0] for x in G.refusals(blocks)]
            print('  batch_%-2d %s' % (k, G.summary(blocks)))
            ok(bool(rs) == (k in want_refused), 'batch_%d %s %s' % (k, 'refused' if rs else 'passes', rs))
    print('FAILED %d' % len(fails) if fails else 'all held')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
