"""qtotals_selftest: the q contract "every q list prints its total and the exact call for the rest", made mechanical (S111 SILENTCUT). 0 game runs.

Each case is one list-printing verb on a real-index question. It is run twice: with a tiny limit (--limit 1) and with a huge one. When the tiny output
holds fewer lines than the full one the verb cut its list, and the tiny output must then say how much it cut: a `shown K of N` / `N more` / `N total`
line (tools\\q\\qtotals.py says_total). A cut with no such line is a silent cut = FAIL. The same tiny questions then run inside ONE `q multi` call
(a multi block must hold exactly what the question prints alone). A case that does not cut at limit 1 is a stale case = FAIL (the index changed: pick a
bigger question).

Planted twins (WWE_Q_VERBS_EXTRA, as qwhere_selftest): `plantedloud` cuts and says `shown 1 of 4; the rest: ...` (must pass); `plantedsilent` cuts with the
total line removed (must be flagged), so the check is seen to fail on a silent verb every run.
Needs the local index (skipped with a line, exit 0, when absent: the same as qwhere_selftest). Exit 1 = a check failed."""
import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qtotals  # noqa: E402

Q = os.path.join(HERE, 'q.py')
fails = []
BIG = '100000'

# (name, argv without the limit): the limit is appended as `--limit 1` / `--limit 100000` (a case may name its own pair with a tuple)
CASES = [
    ('addr', ['addr', '0x839294BC']),
    ('imm', ['imm', '0x839294BC']),
    ('callers', ['callers', 'sub_82C30A10']),
    ('callees', ['callees', 'sub_833B08D8']),
    ('str', ['str', 'menu']),
    ('field', ['field', '268', '--writes']),
    ('range', ['range', '0x82B55000', '0x82B56000']),
    ('asm', ['asm', 'sub_833B08D8']),
    ('ours text', ['ours', 'text', 'menu']),
    ('ours refs', ['ours', 'refs', 'Row']),
    ('db', ['db', 'sub_8272D710']),
    ('rtti', ['rtti', 'a']),
    ('vcall', ['vcall', '108']),
    ('nodes', ['nodes']),
    ('ours hooks', ['ours', 'hooks']),
    ('fact', ['fact', 'menu']),
]


def check(what, ok, detail=''):
    print('%s %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else '  ' + str(detail)[:400]))
    if not ok:
        fails.append(what)


def q(*args, extra=None):
    env = dict(os.environ)
    env.pop('WWE_Q_VERBS_EXTRA', None)
    if extra:
        env['WWE_Q_VERBS_EXTRA'] = extra
    r = subprocess.run([sys.executable, '-I', Q] + list(args), capture_output=True, text=True, encoding='utf-8', errors='replace', env=env, stdin=subprocess.DEVNULL)
    return r.returncode, r.stdout + r.stderr


def body(text):
    """the answer's lines without multi's markers and timings"""
    return [ln for ln in text.split('\n') if ln.strip() and not re.match(r'^(?:== \[|-- \[\d+/\d+\] exit|multi: )', ln)]


def judge(tiny, full):
    """-> (verdict, detail): 'ok' | 'silent' (cut, no total line) | 'nocut' (the tiny answer is no shorter than the full one)"""
    t, f = body(tiny), body(full)
    if len(t) >= len(f):
        return 'nocut', '%d lines at limit 1, %d at the huge limit' % (len(t), len(f))
    if not qtotals.says_total(tiny):
        return 'silent', 'cut %d -> %d lines and no `shown K of N` / `N more` line; last line: %s' % (len(f), len(t), (t[-1] if t else '')[:120])
    return 'ok', ''


PLANTED_LOUD = '''import sys


def main(argv):
    lim = int(argv[argv.index('--limit') + 1]) if '--limit' in argv else 25
    rows = ['alpha', 'beta', 'gamma', 'delta']
    print('planted: 4 rows')
    for r in rows[:lim]:
        print('  row ' + r)
    if len(rows) > lim:
        print('  ... shown %d of %d; the rest: q plantedloud --limit %d' % (lim, len(rows), len(rows)))
    return 0
'''
PLANTED_SILENT = PLANTED_LOUD.replace("print('planted: 4 rows')", "print('planted')").replace(
    "        print('  ... shown %d of %d; the rest: q plantedloud --limit %d' % (lim, len(rows), len(rows)))", "        pass")
TOML = 'name = "%s"\nmodule = "%s"\n'
# S111 SILENTCUT review: the WWE_Q_LIFT hop. A part of `q look --where` is its own q process: it must lift its row caps (the parent's filter is the cut),
# and the variable must stop there (a q process the part starts is not part of the --where call; the in-process --where path never sets it either).
PLANTED_ENV = '''import argparse
import os
import subprocess
import sys
import qwhere


def main(argv):
    ap = argparse.ArgumentParser(prog='q plantedenv')
    ap.add_argument('--limit', type=int, default=25)
    a = ap.parse_args(argv)
    child = subprocess.run([sys.executable, '-c', 'import os; print(os.environ.get("WWE_Q_LIFT"))'], capture_output=True, text=True).stdout.strip()
    print('lift=%s active=%s limit=%d child=%s' % (os.environ.get('WWE_Q_LIFT'), qwhere.active(), a.limit, child))
    return 0
'''
REST_RE = re.compile(r'\bshown\s+[\d,]+\s+of\s+([\d,]+); the rest: q .*?--limit (\d+)')


def rest_short(text):
    """S111 SILENTCUT review: the `the rest:` calls of one answer that would still cut another list of the same answer (q db: claims 18, evidence 4 ->
    `--limit 4` cut the claims again). -> [(N of this line, M its --limit, the biggest N of the answer)]"""
    rows = [(int(n.replace(',', '')), int(m)) for n, m in REST_RE.findall(text)]
    big = max([n for n, _ in rows] + [0])
    return [(n, m, big) for n, m in rows if m < big]


def lift_hop():
    """the real seam: qlook.real_runner (the production runner of a look part) -> a child q.py main -> the planted verb's own argparse"""
    import qlook
    import qwhere
    with tempfile.TemporaryDirectory() as d:
        for n, t in (('qplantedenv.py', PLANTED_ENV), ('plantedenv.toml', TOML % ('plantedenv', 'qplantedenv'))):
            with open(os.path.join(d, n), 'w', encoding='utf-8', newline='\n') as f:
                f.write(t)
        old = os.environ.get('WWE_Q_VERBS_EXTRA')
        os.environ['WWE_Q_VERBS_EXTRA'] = d
        try:
            qwhere._ACTIVE[0] = True
            _, on = qlook.real_runner(['plantedenv'])
            _, typed = qlook.real_runner(['plantedenv', '--limit', '3'])
            qwhere._ACTIVE[0] = False
            _, off = qlook.real_runner(['plantedenv'])
        finally:
            qwhere._ACTIVE[0] = False
            if old is None:
                os.environ.pop('WWE_Q_VERBS_EXTRA', None)
            else:
                os.environ['WWE_Q_VERBS_EXTRA'] = old
    check('lift hop: a look --where part lifts its untyped row cap and runs as a --where call', 'active=True limit=%d' % (1 << 30) in on, on)
    check('lift hop: a cap the part typed is kept', 'limit=3 ' in typed, typed)
    check('lift hop: WWE_Q_LIFT stops at the part (not in its own environment, not in a process it starts)', 'lift=None' in on and 'child=None' in on, on)
    check('lift hop: no --where in the parent = no lift in the part', 'lift=None active=False limit=25 child=None' in off, off)


def planted():
    with tempfile.TemporaryDirectory() as d:
        for n, t in (('qplantedloud.py', PLANTED_LOUD), ('qplantedsilent.py', PLANTED_SILENT),
                     ('plantedloud.toml', TOML % ('plantedloud', 'qplantedloud')), ('plantedsilent.toml', TOML % ('plantedsilent', 'qplantedsilent'))):
            with open(os.path.join(d, n), 'w', encoding='utf-8', newline='\n') as f:
                f.write(t)
        out = {}
        for v in ('plantedloud', 'plantedsilent'):
            _, tiny = q(v, '--limit', '1', extra=d)
            _, full = q(v, '--limit', BIG, extra=d)
            out[v] = (judge(tiny, full), tiny)
        _, mt = q('multi', 'plantedloud --limit 1', 'plantedsilent --limit 1', extra=d)
        return out, mt


def census():
    """S111 SILENTCUT: every integer row cap of tools\\q (an argparse `add_argument('--...limit...', type=int)`; a hand-parsed `'--limit' in argv`) against what
    qwhere lifts under --where. A cap whose option string says limit but whose dest does not match qwhere.LIFT_DEST is never lifted = FAIL; a verb in
    qwhere.COST_LIMITS (work done, not rows shown) is listed as exempt. `q nodes --state` is MIXED: its --limit bounds the rows AND the per-row state
    decodes (work), and is lifted like a row cap. A hand-parsed cap (no argparse) is listed: qwhere cannot lift it, so the verb itself must (qcurios / qsort do)."""
    import ast
    import glob
    import qwhere
    argp, hand = [], []
    for p in sorted(glob.glob(os.path.join(HERE, '*.py'))):
        if p.endswith('_selftest.py'):
            continue
        try:
            src = open(p, encoding='utf-8').read()
            tree = ast.parse(src)
        except (OSError, SyntaxError, UnicodeDecodeError):
            continue
        base = os.path.basename(p)
        for n in ast.walk(tree):
            if isinstance(n, ast.Call) and isinstance(n.func, ast.Attribute) and n.func.attr == 'add_argument':
                opts = [a.value for a in n.args if isinstance(a, ast.Constant) and isinstance(a.value, str) and a.value.startswith('--')]
                kw = {k.arg: k.value for k in n.keywords}
                if not opts or not (isinstance(kw.get('type'), ast.Name) and kw['type'].id == 'int'):
                    continue
                dest = kw['dest'].value if isinstance(kw.get('dest'), ast.Constant) else opts[0][2:].replace('-', '_')
                if 'limit' in ''.join(opts).lower() or 'limit' in dest:
                    argp.append((base, opts[0], dest, ast.unparse(kw['default']) if 'default' in kw else '-'))
        for m in re.finditer(r"'--limit'\s+in\s+(?:rest|argv|av|args)\b", src):
            if 'argparse' not in src or base in ('qsort.py', 'qcurios.py'):
                hand.append(base)
                break
    bad = [x for x in argp if not qwhere.LIFT_DEST.search(x[2])]
    check('census: every integer cap named limit has a dest qwhere lifts (%d options in %d files; COST exempt: %s)' % (len(argp), len({x[0] for x in argp}), ', '.join(qwhere.COST_LIMITS)),
          not bad, bad)
    print('     hand-parsed caps (the verb lifts them itself under --where): %s' % ', '.join(sorted(set(hand))))


def find_fact_total():
    """S111 SILENTCUT review: q find's fact block read q fact's n_matches as a floor of 400 (`fact: 400+`, `all: q fact menu --limit 400`); with the SQL
    LIMIT gone it is the exact total, and find must print the same N that `q fact` cuts from"""
    _, fo = q('fact', 'menu', '--limit', '1')
    _, fi = q('find', 'menu')
    m = re.search(r'shown 1 of (\d+); the rest: q fact menu --limit (\d+)', fo)
    n = int(m.group(1)) if m else -1
    check('q fact menu: more than 400 matching sections (the case still tests the old floor)', n > 400, fo[-200:])
    line = next((ln for ln in fi.split('\n') if ln.startswith('fact: ')), '')
    check('q find menu: the fact block says the exact total q fact cuts from (%d), no 400+ floor' % n, line.startswith('fact: %d matching sections' % n), line)
    check('q find menu: its call for every section asks q fact for all %d' % n, ('q fact menu --limit %d' % n) in fi, [ln for ln in fi.split('\n') if 'q fact menu' in ln])


def main():
    t0 = time.time()
    if q('addr', '0x839294BC')[0] != 0:
        print('SKIP: no local q index (q addr failed)')
        return 0
    twin = 'x: 18 lodged claim(s):\n  ... shown 1 of 18; the rest: q db X --limit 18\n  ... shown 1 of 4; the rest: q db X --limit 4\n'
    check('planted twin: a rest call that still cuts another list of the answer is flagged', rest_short(twin) == [(4, 4, 18)], rest_short(twin))
    lift_hop()
    find_fact_total()

    def run_case(c):
        name, av = c
        return name, q(*av, '--limit', '1'), q(*av, '--limit', BIG)
    # review: the multi pass and the planted twins share the pool with the cases (the multi alone is ~7 s of verb work, measured; it ran after the pool)
    qs = ['%s --limit 1' % ' '.join(('"%s"' % a) if ' ' in a else a for a in av) for _, av in CASES]
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as ex:
        mfut = ex.submit(q, 'multi', *qs)
        pfut = ex.submit(planted)
        done = list(ex.map(run_case, CASES))
        rc, mt = mfut.result()
        res, pmt = pfut.result()
    check('planted twin: a cut with its total line passes', res['plantedloud'][0][0] == 'ok', res['plantedloud'])
    check('planted twin: a cut with the total line removed is flagged silent', res['plantedsilent'][0][0] == 'silent', res['plantedsilent'])
    pblocks = re.split(r'^== \[\d+/\d+\] .*$', pmt, flags=re.M)[1:]
    check('planted twin inside multi: the silent block has no total line, the loud one has', len(pblocks) == 2 and qtotals.says_total(pblocks[0]) and not qtotals.says_total(pblocks[1]), pmt[-300:])
    tiny_of = {}
    for name, (rc1, tiny), (rc2, full) in done:
        if rc1 != 0 or rc2 != 0:
            check('%s: the case runs' % name, False, 'exit %d / %d: %s' % (rc1, rc2, (body(tiny) or ['?'])[0]))
            continue
        v, why = judge(tiny, full)
        check('%s: a cut list says how much it cut' % name, v == 'ok', '%s: %s' % (v, why))
        check('%s: each `the rest:` call lifts every list of the answer' % name, not rest_short(tiny), rest_short(tiny))
        tiny_of[name] = tiny
    # the same questions inside one multi: each block is what the question prints alone, so it holds the same total line
    blocks = re.split(r'^== \[\d+/\d+\] .*$', mt, flags=re.M)[1:]
    names = [name for name, _ in CASES]
    check('multi: %d blocks for %d questions' % (len(blocks), len(names)), len(blocks) == len(names), mt[-300:])
    for name, blk in zip(names, blocks):
        if name in tiny_of:
            check('multi %s: the block says how much it cut' % name, qtotals.says_total(blk) == qtotals.says_total(tiny_of[name]) and qtotals.says_total(blk), (body(blk) or ['?'])[-1])
    census()
    print('%d cases, %d failed, %.1f s' % (len(CASES), len(fails), time.time() - t0))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
