r"""Why did the sealed RENDER100 holdout exam lose causes after a reading batch? (S111 lane EXAMDROP)

Runs the holdout exam twice per task: BEFORE (the reading store with the batches named by --exclude left out: WWE_READ_EXCLUDE_BATCH, read by
qreadbest.rows, so every map sees the store as it was) and NOW (the store as it is). For each task whose cause was in the BEFORE pack and is
missing NOW (--all: every task) it prints COUNTS ONLY, never the key's text, functions or the pack:
  keyU    key functions' units (distinct)
  chg     of those, units whose best reading changed (the excluded batches hold a reading that is, or was, the best)
  sys     of those, units whose `system` changed; r100>oth = from a render100_ page to another page / none; oth>r100; oth>oth; r100>r100
  top8    the route's 8 best units, before vs now: how many are the same, whether the best unit is the same
  keyTop  key units among the route's 8 best units, before / now
  cards   route cards among the top 60 voting that the batches add (units named in the new readings) -- "new" = a unit card of an excluded batch
The key is read by this code at run time (functions -> units); nothing of it is printed. Stores are only read; the route index of the BEFORE
view is its own cache file (route.x<crc>.s1.db).

  py -I tools\harness\r100_exam_diff.py [--exclude deepen] [--only E17,E20] [--all]
  py -I tools\harness\r100_exam_diff.py --selftest
"""
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools', 'q'))
import r100_exam_grade as G  # noqa: E402
import r100_pack_exam as P  # noqa: E402
import qreadbest  # noqa: E402
import qholdout  # noqa: E402

R100 = 'render100_'


PAGE_ENV = 'WWE_READ_PAGE_MAXID'


def env_for(key, tid, exclude, pmax=''):
    env = P.holdout_env(key, tid)
    for k, v in ((qreadbest.EXCLUDE_ENV, exclude), (PAGE_ENV, pmax)):
        if v:
            env[k] = str(v)
        else:
            env.pop(k, None)
    return env


def route_units(words, env):
    """the 8 best units of q route --json under env"""
    p = subprocess.run([sys.executable, os.path.join(REPO, 'tools', 'q', 'q.py'), 'route', '--json', '--words'] + words, cwd=REPO,
                       capture_output=True, env=env, timeout=300)
    d = json.loads(p.stdout.decode('utf-8', errors='replace'))
    return [u[0] for u in d['units']]


def sys_class(a, b):
    k = lambda s: 'r100' if (s or '').startswith(R100) else ('oth' if s else 'none')
    return '%s>%s' % (k(a), k(b))


def key_units(item, unit_of):
    us = []
    for fn in item.get('functions', []):
        m = re.search(r'([0-9A-Fa-f]{8})', fn)
        u = unit_of(int(m.group(1), 16)) if m else None
        if u is not None and u not in us:
            us.append(u)
    return us


def best_views(excl):
    """({unit: best row}, {unit: best row}) before (the batches left out) and now"""
    import qread
    c = qread.open_ro()
    try:
        now = qreadbest.best_rows(c)
        old = os.environ.get(qreadbest.EXCLUDE_ENV)
        os.environ[qreadbest.EXCLUDE_ENV] = excl
        try:
            before = qreadbest.best_rows(c)
        finally:
            if old is None:
                os.environ.pop(qreadbest.EXCLUDE_ENV, None)
            else:
                os.environ[qreadbest.EXCLUDE_ENV] = old
        return before, now
    finally:
        c.close()


def diff_counts(kus, before, now):
    chg = [u for u in kus if (before.get(u) or {}).get('id') != (now.get(u) or {}).get('id')]
    sysc = {}
    for u in chg:
        a, b = (before.get(u) or {}).get('system', ''), (now.get(u) or {}).get('system', '')
        if a != b:
            k = sys_class(a, b)
            sysc[k] = sysc.get(k, 0) + 1
    new = [u for u in kus if u not in before and u in now]
    return chg, sysc, new


def main(argv):
    if '--selftest' in argv:
        return selftest()
    exclude = 'deepen'
    only = None
    pmax = argv[argv.index('--page-maxid') + 1] if '--page-maxid' in argv else ''
    if '--exclude' in argv:
        exclude = argv[argv.index('--exclude') + 1]
    if '--only' in argv:
        only = set(argv[argv.index('--only') + 1].split(','))
    exam = G.main_checkout_exam(REPO)
    if exam is None:
        print('r100_exam_diff: no sealed exam')
        return 2
    key = G.load_key(exam)
    with open(os.path.join(exam, 'tasks.md'), encoding='utf-8') as f:
        tasks = P.read_tasks(f.read())
    import qclaimview
    import qroute
    unit_of = qclaimview.unit_index()
    before, now = best_views(exclude)
    lost, rows = [], []
    for tid, sym in tasks:
        if only and tid not in only:
            continue
        item = next(i for i in key['items'] if i['id'] == tid)
        res = {}
        for tag, ex, pm in (('before', exclude, pmax), ('now', '', '')):
            env = env_for(key, tid, ex, pm)
            text, _s = P.run_brief(sym, os.path.join(exam, 'diff_%s_%s.md' % (tag, tid)), env)
            res[tag] = G.grade_pack(key, tid, text)['cause_in_pack']
            res[tag + '_top'] = route_units(qroute.words(sym), env)
        os.remove(os.path.join(exam, 'diff_before_%s.md' % tid))
        os.remove(os.path.join(exam, 'diff_now_%s.md' % tid))
        kus = key_units(item, unit_of)
        chg, sysc, new = diff_counts(kus, before, now)
        tb, tn = res['before_top'], res['now_top']
        rows.append((tid, res['before'], res['now'], len(kus), len(chg), sysc, len(new), len(set(tb) & set(tn)), len(tb), (tb[:1] == tn[:1]),
                     sum(1 for u in kus if u in tb), sum(1 for u in kus if u in tn)))
    print('exam diff: batches excluded = %s*' % exclude)
    print('cause before / now: %d / %d of %d tasks' % (sum(r[1] for r in rows), sum(r[2] for r in rows), len(rows)))
    show = [r for r in rows if (r[1] and not r[2])] if '--all' not in argv else rows
    for r in show:
        print('  %s cause %s>%s keyU %d chg %d sys %s newKeyU %d top8 same %d/%d best %s keyTop %d>%d' % (
            r[0], 'y' if r[1] else 'n', 'y' if r[2] else 'n', r[3], r[4], r[5] or '-', r[6], r[7], r[8], 'same' if r[9] else 'DIFF', r[10], r[11]))
    return 0


def selftest():
    fails = []
    if sys_class('render100_x', 'ui_y') != 'r100>oth' or sys_class('', 'render100_x') != 'none>r100':
        fails.append('sys_class')
    rows_a = [{'id': 1, 'unit_id': 7, 'purpose': 'a', 'confidence': 'high', 'batch': 'old', 'model': 'opus', 'when_': '1', 'system': 'render100_a'},
              {'id': 2, 'unit_id': 7, 'purpose': 'b', 'confidence': 'high', 'batch': 'deepen_01', 'model': 'opus', 'when_': '2', 'system': 'ui'}]
    ex = tuple(['deepen'])
    kept = [r for r in rows_a if not (r.get('batch') or '').startswith(ex)]
    if len(kept) != 1 or kept[0]['id'] != 1:
        fails.append('batch prefix filter')
    chg, sysc, new = diff_counts([7, 8], {7: rows_a[0]}, {7: rows_a[1], 8: {'id': 3, 'system': ''}})
    if chg != [7, 8] or sysc != {'r100>oth': 1} or new != [8]:
        fails.append('diff_counts %r %r %r' % (chg, sysc, new))
    print('r100_exam_diff selftest: %s' % ('PASS' if not fails else 'FAIL ' + '; '.join(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
