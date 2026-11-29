r"""Grade the sealed RENDER100 exam from `q brief` packs, mechanically, with no probe agents (S111 lane R100PACKEXAM).

For each task of out\render100_sealed\tasks.md (the symptom text, joined to one line, exactly as the file gives it) run
`py tools\q\q.py brief "<symptom>"` (serially by default; --jobs 2 at most), save the pack to out\render100_sealed\packs\Enn.md and grade it
with tools\harness\r100_exam_grade.py (grade_pack: the grader's own matching, no second matcher) against the sealed key.
Writes out\render100_sealed\pack_results.tsv and prints a summary. The key is read by the grader's code only; this script prints ids and numbers.

Columns: id, pack, functions hit/total, cause groups found/total, cause_in_pack y/n (found >= need), page y/n, site y/n, planted flag, pack lines, seconds.

--holdout (S111 EXAMHOLDOUT): each task's brief runs with the task's own source notes (the key's per-item `notes`) left out of the route index, the
`claims` section and the `fact` hits (tools\q\qholdout.py, one variable WWE_QROUTE_EXCLUDE read by all three). It measures the maps' understanding, not
the recall of the note that fixed that very bug. Packs go to packs_holdout\, rows to pack_results_holdout.tsv.

Usage:
  py -I tools\harness\r100_pack_exam.py [--exam DIR] [--jobs N] [--only E01,E05] [--reuse] [--holdout]   (--reuse grades the packs already saved)
  py -I tools\harness\r100_pack_exam.py --selftest
"""
import os
import re
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import r100_exam_grade as G  # noqa: E402

sys.path.insert(0, os.path.join(REPO, 'tools', 'q'))
import qholdout  # noqa: E402

TASK = re.compile(r'^\*\*(E\d\d)\.\*\*[ \t]*(.*?)(?=^\*\*E\d\d\.\*\*|\Z)', re.M | re.S)
BRIEF_TIMEOUT = 300


def read_tasks(tasks_text):
    """[(id, symptom)] from tasks.md: the paragraph after `**Enn.**`, wrapped lines joined by one space"""
    out = []
    for m in TASK.finditer(tasks_text):
        out.append((m.group(1), ' '.join(m.group(2).split())))
    return out


def holdout_env(key, tid):
    """the environment of one task's brief under --holdout: WWE_QROUTE_EXCLUDE = the stems of the item's own notes (None: no such task)"""
    for it in key['items']:
        if it['id'] == tid:
            env = dict(os.environ)
            env[qholdout.ENV] = qholdout.env_value(it.get('notes') or [])
            return env
    return None


def run_brief(symptom, out_path, env=None):
    """q brief writes the pack to --out and prints one line naming it; the pack text is what the file holds"""
    t0 = time.time()
    p = subprocess.run([sys.executable, os.path.join(REPO, 'tools', 'q', 'q.py'), 'brief', '--out', out_path, symptom], cwd=REPO,
                       capture_output=True, timeout=BRIEF_TIMEOUT, env=env)
    secs = time.time() - t0
    try:
        with open(out_path, encoding='utf-8', errors='replace') as f:
            return f.read(), secs
    except OSError:
        return p.stdout.decode('utf-8', errors='replace') + p.stderr.decode('utf-8', errors='replace'), secs


def row_of(tid, path, r, secs):
    yn = lambda b: 'y' if b else 'n'
    return [tid, path, '%d/%d' % (r['funcs_hit'], r['funcs_n']), '%d/%d' % (r['found'], r['n_groups']), yn(r['cause_in_pack']),
            yn(r['page']), yn(r['site']), 'FLAG' if r['wrong'] else '-', str(r['lines']), '%.1f' % secs]


def summarize(rows, results, holdout=False):
    n = len(rows)
    cause = [r for r in rows if r[4] == 'y']
    page = [r for r in rows if r[5] == 'y']
    site = [r for r in rows if r[6] == 'y']
    fany = [r for r in rows if not r[2].startswith('0/')]
    print('pack exam%s: %d tasks; cause in pack %d; page %d; site %d; any key function %d; planted flagged %d' % (
        ' (HOLDOUT: own notes left out)' if holdout else '', n, len(cause), len(page), len(site), len(fany), sum(1 for r in rows if r[7] == 'FLAG')))
    for r in rows:
        miss = []
        g = results[r[0]]
        if r[4] != 'y':
            miss.append('cause groups %s need %d' % (r[3], g['need']))
        if g['funcs_n'] and g['funcs_hit'] < g['funcs_n']:
            miss.append('functions %s' % r[2])
        if r[5] != 'y':
            miss.append('page n')
        if r[6] != 'y':
            miss.append('site n')
        if r[7] == 'FLAG':
            miss.append('planted FLAG')
        if miss:
            print('  %s: %s' % (r[0], '; '.join(miss)))
    slow = sorted(rows, key=lambda r: -float(r[9]))[:5]
    print('slowest briefs: ' + ', '.join('%s %ss' % (r[0], r[9]) for r in slow))


def holdout_selftest(fails):
    """planted key + planted note: a cause only the note's own claim card carries is in the pack without the holdout and not with it"""
    import qroute
    cards = [dict(kind='claim', label='planted claim', text='alpha widget with beta gizmo behind it', units=[1], pages=[], ours=[], notes=['PLANTNOTE'])]
    cards += [dict(kind='unit', label='filler %d' % i, text='filler%d other%d words%d' % (i, i, i), units=[2 + i], pages=[], ours=[], notes=[]) for i in range(12)]
    router = qroute.Router.from_cards(cards, {}, {}, {}, stored=set())
    key = {'items': [dict(G.FIXTURE['items'][0], notes=['docs/research/s111/PLANTNOTE.md'])]}
    ws = ['alpha', 'widget', 'beta', 'gizmo']
    old = os.environ.pop(qholdout.ENV, None)
    try:
        pack_full = '\n'.join(router.lines(router.route(ws)))
        env = holdout_env(key, 'E01')
        G.expect(env is not None and env[qholdout.ENV] == 'PLANTNOTE' and holdout_env(key, 'E99') is None, 'holdout_env carries the item\'s own note stems', fails)
        os.environ[qholdout.ENV] = env[qholdout.ENV]
        pack_hold = '\n'.join(router.lines(router.route(ws)))
    finally:
        os.environ.pop(qholdout.ENV, None)
        if old is not None:
            os.environ[qholdout.ENV] = old
    a, b = G.grade_pack(key, 'E01', pack_full), G.grade_pack(key, 'E01', pack_hold)
    G.expect(a['cause_in_pack'], 'planted: the cause is in the pack found through its own note (no holdout)', fails)
    G.expect(not b['cause_in_pack'] and b['found'] == 0, 'planted: the same pack under --holdout does not carry it', fails)


def selftest():
    fails = []
    fx = G.FIXTURE
    key = fx
    it1, it2 = fx['items']
    full = G.section_text(it1, '; '.join(G.first_literal(g) for g in it1['cause_groups']))
    r = G.grade_pack(key, 'E01', full)
    ok = r and r['cause_in_pack'] and r['page'] == 1 and r['site'] == 1 and r['funcs_hit'] == r['funcs_n'] == 1 and not r['wrong']
    G.expect(ok, 'a pack carrying everything scores full (functions %d/%d, page, site, cause, no flag)' % (r['funcs_hit'], r['funcs_n']), fails)
    r = G.grade_pack(key, 'E01', '')
    G.expect(not r['cause_in_pack'] and r['page'] == 0 and r['site'] == 0 and r['funcs_hit'] == 0 and r['found'] == 0 and not r['wrong']
             and r['lines'] == 0, 'an empty pack scores 0', fails)
    wrong = G.section_text(it2, '; '.join(G.first_literal(g) for g in it2['wrong_groups']), page=False, site=False)
    r = G.grade_pack(key, 'E02', wrong)
    G.expect(r['wrong'] and not r['cause_in_pack'], 'a pack carrying only a planted wrong cause is flagged and has no cause', fails)
    G.expect(G.grade_pack(key, 'E99', 'x') is None, 'an unknown task id gives None', fails)
    t = read_tasks('head\n\n**E01.** first line\nsecond line.\n\n**E02.** other one.\n')
    G.expect(t == [('E01', 'first line second line.'), ('E02', 'other one.')], 'tasks.md paragraphs are joined to one line', fails)
    holdout_selftest(fails)
    exam = G.main_checkout_exam(REPO)
    if exam:
        with open(os.path.join(exam, 'tasks.md'), encoding='utf-8') as f:
            tl = read_tasks(f.read())
        key2 = G.load_key(exam)
        G.expect([x[0] for x in tl] == [it['id'] for it in key2['items']], 'tasks.md ids match the key ids (%d)' % len(tl), fails)
    print('selftest: %s' % ('PASS' if not fails else 'FAIL (%d)' % len(fails)))
    return 0 if not fails else 1


def main(argv):
    if '--selftest' in argv:
        return selftest()
    opt = {'--exam': None, '--jobs': '1', '--only': None}
    for k in list(opt):
        if k in argv:
            i = argv.index(k)
            opt[k] = argv[i + 1]
            del argv[i:i + 2]
    reuse = '--reuse' in argv
    holdout = '--holdout' in argv
    exam = opt['--exam'] or G.main_checkout_exam(REPO)
    if exam is None:
        print('r100_pack_exam: no sealed exam (out\\render100_sealed) here or in the main checkout')
        return 2
    key = G.load_key(exam)
    with open(os.path.join(exam, 'tasks.md'), encoding='utf-8') as f:
        tasks = read_tasks(f.read())
    if opt['--only']:
        want = set(opt['--only'].split(','))
        tasks = [t for t in tasks if t[0] in want]
    pdir = os.path.join(exam, 'packs_holdout' if holdout else 'packs')
    os.makedirs(pdir, exist_ok=True)
    jobs = max(1, min(2, int(opt['--jobs'])))

    def one(t):
        tid, sym = t
        path = os.path.join(pdir, tid + '.md')
        secs = 0.0
        if not reuse:
            try:
                text, secs = run_brief(sym, path, holdout_env(key, tid) if holdout else None)
            except subprocess.TimeoutExpired:
                text, secs = '', float(BRIEF_TIMEOUT)
        else:
            with open(path, encoding='utf-8', errors='replace') as f:
                text = f.read()
        print('%s brief %.1fs, %d lines' % (tid, secs, len(text.splitlines())), flush=True)
        return tid, path, text, secs

    with ThreadPoolExecutor(max_workers=jobs) as ex:
        done = list(ex.map(one, tasks))
    rows, results = [], {}
    for tid, path, text, secs in done:
        r = G.grade_pack(key, tid, text)
        if r is None:
            print('%s: not in the key' % tid)
            continue
        results[tid] = r
        rows.append(row_of(tid, path, r, secs))
    hdr = ['id', 'pack', 'functions', 'cause_groups', 'cause_in_pack', 'page', 'site', 'planted', 'pack_lines', 'seconds']
    with open(os.path.join(exam, 'pack_results_holdout.tsv' if holdout else 'pack_results.tsv'), 'w', encoding='utf-8') as f:
        f.write('\t'.join(hdr) + '\n')
        for r in rows:
            f.write('\t'.join(r) + '\n')
    summarize(rows, results, holdout)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
