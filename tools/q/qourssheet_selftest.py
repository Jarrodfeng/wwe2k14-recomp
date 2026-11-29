r"""Selftest of the diff queue / sheets / readings (S111 OURS100 lane S): py -I tools\q\qourssheet_selftest.py   (exit 0 = every case held; 0 game runs)

A fixture tree in a temp folder (one NOSOURCE, one CITED, one DATA, one MIRRORS-with-an-uncited-site, a big function for the size cap), a faked
rank (lane R's rows by line) and a faked bridge (lane B's run_sites). Cases:
  queue order      rank first, then NOSOURCE < CITED < DATA < MIRRORS inside a rank; a function R does not know is rank 10 and PRINTED
  size cap         a capped sheet says how many site lines it dropped and which; the uncapped sheet has no such line
  round trip       a stored answer comes back field for field; a second answer of the same function is ADDED (the first is kept), the newest shows
  parse error      a bad block is reported with its label and SKIPPED; the good block next to it is stored; an unknown function is skipped
  verdict          `q ours verdict` lands on the queue row; a site that is not there is refused
  follows / bundle the rjoin lookup {game address: ours} and the family bundle read the stored answers
Then each rule is switched off with WWE_QOURSSHEET_PLANT (flip_order, no_dropnote, overwrite, no_skip) in a child run and the case that rule
guards must FAIL there (the planted twin seen failing). Last: `q multi "ours queue --limit 5"` on the real tree runs.
"""
import collections
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

CASES = '''namespace fxt {
// Ports sub_82000010: the game's own rule.
float PortsBig(float x) {
  float a = x;
  a += 1;
  a += 2;
  a += 3;
  a += 4;
  a += 5;
  a += 6;
  float y = a * 0.35f;
  y = y + 1.7f;
  return y;
}
float PickA(float x) {
  float y = x * 0.35f;
  y = y + 1.7f;
  return y;
}
int Add(int a, int b) {
  int c = a + b;
  c += a;
  Use(c);
  return c;
}
// sub_82000030 hooks the pick and ports its rule.
float CitedB(float v) {
  float k = v * 0.35f;
  Use(k);
  Use(k);
  return k;
}
float DataC(const unsigned char* base) {
  float a = mem.f32(base) * 0.35f;
  Use(a);
  Use(a);
  return a;
}
float NoSrcD(float x) {
  float y = x * 0.35f;
  y = y + 1.7f;
  return y;
}
float Stray(float x) {
  float y = x * 0.35f;
  y = y + 1.7f;
  return y;
}
'''
BIG = 'namespace fxt {\nfloat Big(float x) {\n' + ''.join('  x = x * 0.%02df + 1.7f;   // a long statement to fill the sheet for the size cap %d\n' % (i % 90 + 11, i) for i in range(60)) + '  return x;\n}\n}\n'
FILES = {'src/renderer_scene/cases.cpp': CASES, 'src/renderer_scene/big.cpp': BIG}
RANKS = {'PortsBig': ('Ring', 1), 'PickA': ('Ring', 1), 'NoSrcD': ('Crowd', 2), 'CitedB': ('Ring', 1), 'DataC': ('Ring', 1), 'Big': ('Maps', 3)}   # 'Stray' is not in R's rows

OLD_ANSWER = '''## src/renderer_scene/cases.cpp :: PickA
decides: the tint of the thing
kind: const
origin: HABIT
citation: none
system: ours-only
follows: none on the sheet
class-ok: yes
confidence: low
missing: the game's tint table
## src/renderer_scene/cases.cpp :: CitedB
decides: which pick wins
kind: pick
origin: LOOK
citation: yes
system: render100_material
follows: sub_82000030 (the pick)
class-ok: no DECIDES-DATA
confidence: medium
missing: nothing
## patterns
none
'''
DROP_ANSWER = '''## src/renderer_scene/big.cpp :: Big
decides: nothing a look
kind: const
origin: HABIT
citation: none
system: ours-only
follows: none on the sheet
class-ok: no PLUMB
confidence: high
missing: nothing
'''
KEEP_ANSWER = DROP_ANSWER.replace('class-ok: no PLUMB', 'class-ok: yes')
BAD_ANSWER = '''## src/renderer_scene/cases.cpp :: NoSrcD
decides: a thing
kind: const
origin: SOMETIMES
citation: none
system: ours-only
follows: none on the sheet
class-ok: yes
## src/renderer_scene/cases.cpp :: DataC
decides: reads a record
kind: const
origin: LOOK
citation: n/a
system: render100_pose
follows: table 0x82000044
class-ok: yes
## src/renderer_scene/cases.cpp :: NoSuchFn
decides: x
origin: LOOK
system: ours-only
follows: none on the sheet
class-ok: yes
'''
NEWER = OLD_ANSWER.split('## src/renderer_scene/cases.cpp :: CitedB')[0].replace('the tint of the thing', 'the tint, second look').replace('HABIT', 'OWN DESIGN')


def make_tree():
    root = tempfile.mkdtemp(prefix='qsheet_selftest_')
    for rel, text in FILES.items():
        p = os.path.join(root, *rel.split('/'))
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
    return root


def fake_ranker(root):
    rows = []
    for rel in FILES:
        for i, ln in enumerate(FILES[rel].splitlines(), 1):
            for name, (fam, rank) in RANKS.items():
                if ('float %s(' % name) in ln:
                    rows.append({'function': 'fxt::' + name, 'file': rel, 'line': i, 'family': [fam], 'rank': rank})
    return rows


class FakeBridge:
    def run_sites(self, sites):
        return [dict(s, bridge={'line': 'diff: FAKE covers', 'diff': 'FAKE covers', 'pairs': '1 cite(s): 0x82000030'}) for s in sites]


class CountRunner:
    """a bridge Runner that answers every verb with an empty table and keeps each call"""
    root = ROOT

    def __init__(self):
        self.calls = []

    def run(self, argv, timeout=0):
        self.calls.append(list(argv))
        v = argv[0]
        if v == 'feed':
            return 0, '-- 0 rows\n'
        return 0, json.dumps({'facts': [], 'rows': [], 'pairs': []}) if v != 'variantdiff' else ''

    def multi(self, argvs, timeout=0):
        return [(0, '')] * len(argvs)


def run_cases():
    """the cases of one process (PLANT as the environment gives it) -> {case: bool}"""
    import qoursdb
    import qourssheet as S
    res = {}
    root = make_tree()
    try:
        with qoursdb.opened(root) as (con, info):
            S.fill_rank(con, info['root'], fake_ranker)
            rows, _qi = S.queue_rows(con, {}, {})
            seq = [(r['rank'], r['class']) for r in rows]
            firsts = []
            for k in seq:
                if k not in firsts:
                    firsts.append(k)
            want = [(1, 'NOSOURCE'), (1, 'CITED'), (1, 'DATA'), (1, 'MIRRORS'), (2, 'NOSOURCE'), (3, 'NOSOURCE'), (10, 'NOSOURCE')]
            res['queue order: rank, then NOSOURCE < CITED < DATA < MIRRORS'] = firsts == want
            res['queue: a function R does not know is rank 10, printed'] = any(r['rank'] == 10 and r['function'].endswith('Stray') and r['family'] == 'unmatched' for r in rows)
            pb = [r for r in rows if r['function'].endswith('PortsBig')]
            res['queue: a MIRRORS function queues only its uncited site'] = bool(pb) and all(r['class'] == 'MIRRORS' and not r['cites'] for r in pb)
            # the size cap
            ctx = S.Ctx(con, info['root'])
            frow = {(r['file'], r['name']): dict(r) for r in con.execute('SELECT * FROM fn')}
            big = next(v for k, v in frow.items() if k[1].endswith('Big') and k[0].endswith('big.cpp'))
            sites = [dict(r) for r in con.execute('SELECT * FROM site WHERE file = ? AND name = ?', (big['file'], big['name']))]
            capped, ic = S.sheet_text(ctx, big, sites, None, FakeBridge(), 2)
            full, iu = S.sheet_text(ctx, big, sites, None, FakeBridge(), 64)
            res['size cap: the capped sheet says what it dropped'] = ic['dropped'] > 0 and ('DROPPED %d of %d' % (ic['dropped'], ic['sites'])) in capped and len(capped) < 2 * 1024 + 700
            res['size cap: the uncapped sheet drops nothing and says nothing'] = iu['dropped'] == 0 and 'DROPPED' not in full and 'FAKE covers' in full
            # S111 SHEETPAGES: the pages line (a fake unit map: 0x82000030 is in unit 7; page a holds unit 7 by its members, page b names unit 8 in its text)
            import qourspages as P
            pg = P.Pager(lambda a: {7} if a == 0x82000030 else set(), {'render100_a': {7}, 'render100_b': {8, 9}, 'ours_x': {7}}, S.PLANT)

            def sheet_of(tail, pager, via=None):
                f1 = next(v for k, v in frow.items() if k[1].endswith(tail))
                s1 = [dict(r) for r in con.execute('SELECT * FROM site WHERE file = ? AND name = ?', (f1['file'], f1['name']))]
                return S.sheet_text(ctx, f1, s1, None, FakeBridge() if tail == 'CitedB' else None, 4, pager, via)[0]     # the fake bridge puts an address on every site
            res['pages: a sheet citing an address in a stored page shows that page with its address count'] = 'pages (lead): render100_a (1 addr)' in sheet_of('CitedB', pg)
            res['pages: a page of another family (ours_x) and a page that does not hold the unit are not shown'] = 'ours_x' not in sheet_of('CitedB', pg) and 'render100_b' not in sheet_of('CitedB', pg)
            res['pages: no address on the sheet -> none; no pager -> unavailable; the default adds no line'] = (
                'pages: none (no game address on the sheet)' in sheet_of('NoSrcD', pg) and 'pages: unavailable' in sheet_of('NoSrcD', None) and 'pages' not in sheet_of('NoSrcD', P.OFF))
            res['pages: with no address of its own a function shows its callee\'s pages, marked via callee'] = (
                'render100_a (1 addr via callee Helper)' in sheet_of('NoSrcD', pg, lambda f: {'Helper': [0x82000030]}))
            res['pages: a page naming a unit only in its prose is not mapped (members are the list)'] = not hasattr(P, 'units_in_text')
            # round trip / parse error
            known = S.known_in(con)
            r1 = S.store_answers(root, OLD_ANSWER, 'b1', 'sonnet-5.5', known)
            got = S.latest_readings(S.open_read(root))
            k_pick = ('src/renderer_scene/cases.cpp', next(n for (f, n) in frow if n.endswith('PickA')))
            k_cit = ('src/renderer_scene/cases.cpp', next(n for (f, n) in frow if n.endswith('CitedB')))
            rt = got.get(k_cit, {})
            res['round trip: a stored answer comes back field for field'] = (r1['stored'] == 2 and not r1['skipped'] and rt.get('origin') == 'LOOK' and rt.get('system') == 'render100_material'
                                                                              and rt.get('follows') == 'sub_82000030 (the pick)' and rt.get('class_to') == 'DECIDES-DATA'
                                                                              and rt.get('batch') == 'b1' and rt.get('model') == 'sonnet-5.5' and got[k_pick]['origin'] == 'HABIT')
            S.store_answers(root, NEWER, 'b2', 'sonnet-5.5', known)
            rc = S.open_read(root)
            n_pick = rc.execute('SELECT COUNT(*) FROM reading WHERE name = ?', (k_pick[1],)).fetchone()[0]
            newest = S.latest_readings(rc)[k_pick]
            res['round trip: a second answer is added, the first kept, the newest shows'] = n_pick == 2 and newest['batch'] == 'b2' and newest['origin'] == 'OWN-DESIGN'
            rc.close()
            r2 = S.store_answers(root, BAD_ANSWER, 'b3', 'sonnet-5.5', known)
            labels = [lb for lb, _w in r2['skipped']]
            res['parse error: a bad block is reported with its label and skipped, the good one stored'] = (
                r2['stored'] == 1 and len(r2['skipped']) == 2 and any(lb.endswith('NoSrcD') and 'origin' in w for lb, w in r2['skipped'])
                and any(lb.endswith('NoSuchFn') for lb in labels))
            # the queue joins the reading and the verdict
            rc = S.open_read(root)
            rows2, _ = S.queue_rows(con, S.latest_readings(rc), S.latest_verdicts(rc))
            rc.close()
            site = next(r for r in rows2 if r['function'].endswith('CitedB'))
            res['queue: the stored follows shows on the row'] = site['follows'] == 'sub_82000030 (the pick)'
            rcode = S.main_verdict(['src/renderer_scene/cases.cpp', 'CitedB', str(site['line']), '--verdict', 'equal', '--source', 'docs/research/x.md', '--root', root], root)
            rbad = S.main_verdict(['src/renderer_scene/cases.cpp', 'CitedB', '1', '--verdict', 'equal', '--source', 'x', '--root', root], root)
            rc = S.open_read(root)
            rows3, _ = S.queue_rows(con, S.latest_readings(rc), S.latest_verdicts(rc))
            rc.close()
            res['verdict: lands on the queue row; a site that is not there is refused'] = (
                rcode == 0 and rbad == 1 and [r['verdict'] for r in rows3 if r['function'].endswith('CitedB') and r['line'] == site['line']] == ['equal'])
            # S111 OURSCLASSFIX: a newest reading of class-ok no <not DECIDES> takes the function out of the queue (counted), `no DECIDES-*` and `yes` keep it
            rows_all, _ = S.queue_rows(con, S.latest_readings(S.open_read(root)), S.latest_verdicts(S.open_read(root)))
            S.store_answers(root, DROP_ANSWER, 'b5', 'sonnet-5.5', known)
            rows_d, qi_d = S.queue_rows(con, S.latest_readings(S.open_read(root)), S.latest_verdicts(S.open_read(root)))
            res['queue: a function whose newest reading says class-ok no PLUMB leaves the queue, counted by class; `no DECIDES-DATA` (CitedB) stays'] = (
                any(r['function'].endswith('::Big') for r in rows_all) and not any(r['function'].endswith('::Big') for r in rows_d)
                and qi_d['cut_read'] == {'PLUMB': 1} and any(r['function'].endswith('CitedB') for r in rows_d))
            import io
            import contextlib
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                S.print_queue(rows_d, qi_d, 5, None, root)
            res['queue footer: says how many left and why'] = '1 functions left the queue' in buf.getvalue() and 'PLUMB x1' in buf.getvalue()
            S.store_answers(root, KEEP_ANSWER, 'b6', 'sonnet-5.5', known)
            rows_k, qi_k = S.queue_rows(con, S.latest_readings(S.open_read(root)), S.latest_verdicts(S.open_read(root)))
            res['queue: a newer reading of yes brings the function back'] = any(r['function'].endswith('::Big') for r in rows_k) and not qi_k['cut_read']
            import qoursclass
            buf = io.StringIO()
            S.store_answers(root, DROP_ANSWER, 'b7', 'sonnet-5.5', known)
            with contextlib.redirect_stdout(buf):
                qoursclass.show(con, [dict(r) for r in con.execute('SELECT * FROM fn')], 'Big', False, False, root)
            res['q ours class NAME: shows the stored reading and that it is out of the queue'] = 'stored reading: class-ok no -> PLUMB' in buf.getvalue() and 'out of `q ours queue`' in buf.getvalue()
            fi = S.follows_index(root)
            fi = S.follows_index(root)
            res['follows index: {game address: ours} for the rjoin column'] = [x[1].endswith('CitedB') for x in fi.get(0x82000030, [])] == [True]
            text, n = S.bundle_text(con, S.latest_readings(S.open_read(root)), 'ring')
            res['bundle: the stored readings of the family, in the text a writer reads'] = n == 3 and 'which pick wins' in text and 'ours_ring' in text
            res['tool file: tests / viewers are noise at rank 10'] = S.tool_file('src/renderer/view/a.cpp') and S.tool_file('src/x/foo_test.cpp') and not S.tool_file('src/renderer_scene/front_end.cpp')
            # S111 SHEETFAST: --rank / --rank-max
            r13, _ = S.queue_rows(con, {}, {}, rank=1, rank_max=2)
            r2, _ = S.queue_rows(con, {}, {}, rank=2)
            rm, _ = S.queue_rows(con, {}, {}, rank_max=1)
            res['rank filter: --rank-max 2 keeps ranks 1-2, --rank 2 only rank 2, --rank-max 1 only rank 1'] = (
                {r['rank'] for r in r13} == {1, 2} and {r['rank'] for r in r2} == {2} and {r['rank'] for r in rm} == {1})
            # sheets are written as they are made; a batch list lands with its 40th sheet
            sink = S.SheetSink(os.path.join(root, 'sink_out'))
            sink.add('0001_a.txt', 'x\n')
            seen_now = os.path.exists(os.path.join(root, 'sink_out', '0001_a.txt')) and not sink.lists
            for i in range(2, S.qbatches.PER_BATCH + 1):
                sink.add('%04d_a.txt' % i, 'x\n')
            at40 = list(sink.lists)
            sink.add('%04d_a.txt' % (S.qbatches.PER_BATCH + 1), 'x\n')
            closed = sink.close()
            res['stream: a sheet is on disk when made, batch_list_01 when the next sheet does not fit (the 91st), batch_list_02 at close'] = (
                seen_now and not at40 and len(closed) == 2 and sink.n == S.qbatches.PER_BATCH + 1
                and os.path.basename(closed[0]) == 'batch_list_01')
        # the bridge computes each verb once per run / file, however many sites and functions ask (the 20-minute run: per-site calls)
        import qoursbridge as B
        cr = CountRunner()
        br = B.Bridge(cr)
        two = ['src/fake/a.cpp', 'src/fake/b.cpp']
        br.prefetch(two)
        for f in two:
            for ln in (1, 2, 3):
                br.run_sites([{'file': f, 'function': 'Fn', 'line': ln, 'kind': 'pick', 'text': 'if (x) {'}])
        cnt = collections.Counter(c[0] for c in cr.calls)
        res['bridge: feed / ostate / the 3 diff verbs once per run, pairs once per file (2 files, 6 sites one by one)'] = (
            cnt['feed'] == 1 and cnt['ostate'] == 1 and cnt['pairs'] == 2 and cnt['exprdiff'] == 1 and cnt['texdiff'] == 1 and cnt['variantdiff'] == 1)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    return res


PLANTS = {
    'flip_order': 'queue order: rank, then NOSOURCE < CITED < DATA < MIRRORS',
    'no_dropnote': 'size cap: the capped sheet says what it dropped',
    'overwrite': 'round trip: a second answer is added, the first kept, the newest shows',
    'no_skip': 'parse error: a bad block is reported with its label and skipped, the good one stored',
    'bad_pages': 'pages: a sheet citing an address in a stored page shows that page with its address count',
    'bridge_per_site': 'bridge: feed / ostate / the 3 diff verbs once per run, pairs once per file (2 files, 6 sites one by one)',
    'keep_read_no': 'queue: a function whose newest reading says class-ok no PLUMB leaves the queue, counted by class; `no DECIDES-DATA` (CitedB) stays',
}


def main(argv):
    if argv[:1] == ['--child']:
        print(json.dumps(run_cases()))
        return 0
    fails = []

    def check(ok, what):
        print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
        if not ok:
            fails.append(what)
    for what, ok in run_cases().items():
        check(ok, what)
    for plant, case in PLANTS.items():
        env = dict(os.environ, WWE_QOURSSHEET_PLANT=plant)
        p = subprocess.run([sys.executable, '-I', os.path.abspath(__file__), '--child'], capture_output=True, text=True, env=env, timeout=600)
        try:
            got = json.loads(p.stdout.strip().splitlines()[-1])
        except (ValueError, IndexError):
            got = {}
        check(got.get(case) is False, 'planted twin %s: "%s" is seen failing (%s)' % (plant, case, 'ran' if got else 'child gave no result: ' + p.stderr[-200:]))
    p = subprocess.run([sys.executable, os.path.join(HERE, 'q.py'), 'multi', 'ours queue --limit 5'], capture_output=True, text=True, timeout=900, cwd=ROOT)
    check(p.returncode == 0 and 'q ours queue: ' in p.stdout and '1 exit 0' in p.stdout, 'q multi "ours queue --limit 5" runs on the real tree (%s)' % (p.stderr.strip()[-120:] or 'rc %d' % p.returncode))
    print('%d failed' % len(fails) if fails else 'all cases held')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
