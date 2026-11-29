r"""Grade a probe's hand-back against the SEALED RENDER100 exam (S111 lane R100EXAM).

The exam measures whether the RENDER100 library (the stored render100_* pages, the docs\systems pages, `q ours`) explains past render
bugs. Its tasks (tasks.md: the symptoms only) and its key (key.json: cause, game functions, pages, our site) live in out\render100_sealed\,
a folder held by tools\harness\keep_list.txt and never committed, never put in a brief, a doc or the db. This script holds NO answer: it
reads the key at run time and prints only ids and numbers, so its output can go into a hand-back.

Per task (a section of the answer that starts with a line beginning `E01`, `## E01` or `**E01`):
  cause  2 FULL   >= `need` of the key's cause groups found, no wrong cause asserted
         1 PARTLY >= half of `need` found, no wrong cause; or FULL but a wrong cause also asserted (flagged `contradiction`: a human looks)
         0 WRONG  a wrong cause asserted without the full cause, or too little found
  page   1 when the answer names a page of the key (a render100_* page = `r100`, a docs page = `doc`)
  site   1 when the answer names our code site (file or function of the key)
  raw    the raw game-code reads the task needed: the answer's `raw reads: N` line, else its q decomp / asm / slice / field / imm calls counted
  maps   the task is "explained by the maps": cause FULL, a page used (a render100_* page when the key has one), raw reads 0
A wrong cause preceded in its own clause by not / no / never / ruled out / refuted / rather than / instead of is not counted as asserted.
The score is a lead for the reviewer, not a verdict: a PARTLY or a contradiction is read by hand against key.json.

Usage:
  py -I tools\harness\r100_exam_grade.py ANSWER.md [--exam DIR] [--json]
  py -I tools\harness\r100_exam_grade.py --pack PACK.md --task E01 [--exam DIR]   (one `q brief` pack against one task; see r100_pack_exam.py)
  py -I tools\harness\r100_exam_grade.py --selftest [--exam DIR]
--exam defaults to out\render100_sealed of this checkout, else of the main checkout (a worktree finds its main checkout through .git).
Exit: grading 0 (2 when the key or the answer cannot be read); --selftest 0 when every check holds, 1 otherwise.
"""
import json
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
EXAM_REL = os.path.join('out', 'render100_sealed')
RAW_VERBS = re.compile(r'\bq(?:\.py)?\s+(?:decomp|asm|slice|field|imm)\b|\blist_function\b', re.I)
RAW_LINE = re.compile(r'raw\s+reads?\s*[:=]\s*(\d+)', re.I)
SECTION = re.compile(r'^[ \t]*(?:#+[ \t]*|\*\*)?(E\d\d)\b', re.M)
NEGATION = re.compile(r"\b(?:not|no|never|isn't|aren't|wasn't|ruled out|refuted|rather than|instead of|nor)\b", re.I)
CLAUSE_END = re.compile(r'[.;:\n]')
META = set('.?*+()[]{}|\\^$')


def main_checkout_exam(repo):
    """the exam folder of this checkout, else of the main checkout this worktree belongs to (None when neither has one)"""
    cands = [os.path.join(repo, EXAM_REL)]
    dotgit = os.path.join(repo, '.git')
    if os.path.isfile(dotgit):
        try:
            with open(dotgit, encoding='utf-8') as f:
                line = f.read().strip()
            if line.startswith('gitdir:'):
                gd = os.path.normpath(os.path.join(repo, line[len('gitdir:'):].strip()))
                common = os.path.dirname(os.path.dirname(gd))        # <main>\.git\worktrees\<name> -> <main>\.git
                cands.append(os.path.join(os.path.dirname(common), EXAM_REL))
        except OSError:
            pass
    for c in cands:
        if os.path.isfile(os.path.join(c, 'key.json')):
            return c
    return None


def load_key(exam):
    with open(os.path.join(exam, 'key.json'), encoding='utf-8') as f:
        return json.load(f)


def sections(text):
    """{id: section text} of an answer; a repeated id keeps the text of all its sections"""
    out = {}
    marks = list(SECTION.finditer(text))
    for i, m in enumerate(marks):
        end = marks[i + 1].start() if i + 1 < len(marks) else len(text)
        out[m.group(1)] = out.get(m.group(1), '') + text[m.start():end]
    return out


def asserted(pattern, text):
    """True when the wrong-cause pattern occurs at least once NOT negated inside its own clause"""
    for m in re.finditer(pattern, text, re.I):
        start = m.start()
        cut = 0
        for c in CLAUSE_END.finditer(text, 0, start):
            cut = c.end()
        if not NEGATION.search(text[cut:start]):
            return True
    return False


def page_names(item):
    r100 = [p.lower() for p in item.get('pages', [])]
    docs = [os.path.basename(p).lower() for p in item.get('other_pages', [])]
    return r100, docs


def grade_item(item, text):
    groups = item['cause_groups']
    need = item['need']
    found = sum(1 for g in groups if re.search(g, text, re.I))
    wrong = any(asserted(g, text) for g in item.get('wrong_groups', []))
    full = found >= need
    part = found >= max(1, math.ceil(need / 2.0))
    if full and not wrong:
        cause, flag = 2, ''
    elif full and wrong:
        cause, flag = 1, 'contradiction'
    elif part and not wrong:
        cause, flag = 1, ''
    else:
        cause, flag = 0, 'wrong cause' if wrong else ''
    low = text.lower()
    r100, docs = page_names(item)
    kind = 'r100' if any(p in low for p in r100) else ('doc' if any(d in low for d in docs) else '-')
    page = 1 if kind != '-' else 0
    site = 1 if item.get('site_terms') and re.search(item['site_terms'], text, re.I) else 0
    funcs = item.get('functions', [])
    named = sum(1 for fn in funcs if fn[4:].lower() in low)
    m = RAW_LINE.search(text)
    raw, raw_src = (int(m.group(1)), 'stated') if m else (len(RAW_VERBS.findall(text)), 'counted')
    want_kind = 'r100' if r100 else kind
    maps = cause == 2 and page == 1 and kind == want_kind and raw == 0
    return {'id': item['id'], 'answered': bool(text.strip()), 'cause': cause, 'groups': '%d/%d' % (found, len(groups)), 'need': need,
            'flag': flag, 'page': page, 'page_kind': kind, 'site': site, 'funcs': '%d/%d' % (named, len(funcs)), 'raw': raw,
            'raw_src': raw_src, 'maps': maps, 'score': cause + page + site, 'wrong': wrong, 'funcs_hit': named, 'funcs_n': len(funcs),
            'found': found, 'n_groups': len(groups)}


def grade_pack(key, task_id, pack_text):
    """grade one `q brief` pack (no section headers) against the key item of task_id; None when the key has no such task"""
    for it in key['items']:
        if it['id'] == task_id:
            r = grade_item(it, pack_text)
            r['cause_in_pack'] = r['found'] >= it['need']
            r['lines'] = len(pack_text.splitlines())
            return r
    return None


def grade(key, answer_text):
    secs = sections(answer_text)
    rows = [grade_item(it, secs.get(it['id'], '')) for it in key['items']]
    n = len(rows)
    summ = {'items': n, 'score': sum(r['score'] for r in rows), 'max': 4 * n,
            'cause_full': sum(1 for r in rows if r['cause'] == 2), 'cause_partly': sum(1 for r in rows if r['cause'] == 1),
            'page_used': sum(r['page'] for r in rows), 'page_r100': sum(1 for r in rows if r['page_kind'] == 'r100'),
            'site_named': sum(r['site'] for r in rows), 'raw_total': sum(r['raw'] for r in rows),
            'maps_explained': sum(1 for r in rows if r['maps']), 'answered': sum(1 for r in rows if r['answered']),
            'review': [r['id'] for r in rows if r['flag'] or r['cause'] == 1]}
    return rows, summ


def report(rows, summ):
    for r in rows:
        if not r['answered']:
            print('%s  no answer' % r['id'])
            continue
        print('%s  cause %d/2 (groups %s, need %d)%s  page %s  site %d  funcs %s  raw %d (%s)%s' % (
            r['id'], r['cause'], r['groups'], r['need'], ' [%s]' % r['flag'] if r['flag'] else '', r['page_kind'], r['site'], r['funcs'],
            r['raw'], r['raw_src'], '  MAPS' if r['maps'] else ''))
    print('grade: %d / %d; cause full %d, partly %d of %d; page used %d (render100 %d); site named %d; raw reads %d (mean %.1f); '
          'explained by the maps %d of %d; answered %d' % (
              summ['score'], summ['max'], summ['cause_full'], summ['cause_partly'], summ['items'], summ['page_used'], summ['page_r100'],
              summ['site_named'], summ['raw_total'], summ['raw_total'] / float(max(1, summ['items'])), summ['maps_explained'], summ['items'],
              summ['answered']))
    if summ['review']:
        print('review by hand (PARTLY / contradiction): ' + ' '.join(summ['review']))


# ---------------------------------------------------------------- selftest

FIXTURE = {'items': [
    {'id': 'E01', 'cause_groups': ['alpha widget|widget a', 'beta gizmo', 'gamma rule'], 'need': 2, 'wrong_groups': ['delta fault'],
     'functions': ['sub_80000010'], 'pages': ['render100_fixture'], 'other_pages': ['docs/systems/fixture.md'], 'site_terms': 'FixSite|fix_site.h'},
    {'id': 'E02', 'cause_groups': ['omega drift', 'sigma clamp'], 'need': 2, 'wrong_groups': ['tau mix'],
     'functions': [], 'pages': [], 'other_pages': ['docs/systems/other.md'], 'site_terms': 'OtherSite'}]}


def first_literal(group):
    return group.split('|')[0]


def section_text(item, cause, page=True, site=True, raw=0):
    pg = (item['pages'] or item['other_pages'])[0] if page else 'none'
    return '## %s\ncause: %s\ngame: %s\npage: %s\nours: %s\nraw reads: %d\n\n' % (
        item['id'], cause, ' '.join(item.get('functions', [])) or 'none', pg, first_literal(item['site_terms']) if site else 'none', raw)


def perfect(key):
    return ''.join(section_text(it, '; '.join(first_literal(g) for g in it['cause_groups'])) for it in key['items'])


def planted_wrong(key):
    return ''.join(section_text(it, '; '.join(first_literal(g) for g in it['wrong_groups'])) for it in key['items'])


def shifted(key):
    """every task answered with the NEXT task's full cause (a planted wrong cause that is right somewhere else)"""
    its = key['items']
    return ''.join(section_text(it, '; '.join(first_literal(g) for g in its[(i + 1) % len(its)]['cause_groups'])) for i, it in enumerate(its))


def note_faults(notes, repo=REPO):
    """the faults of an item's `notes` field: the docs notes that settled / fixed it (a holdout run removes them from the route / claim /
    fact indexes). Must be a non-empty list of distinct repo-relative paths under docs/ ending .md that exist in this checkout."""
    if not isinstance(notes, list) or not notes:
        return ['missing or empty (a list of the docs notes that settled the item)']
    out = []
    if len(set(notes)) != len(notes):
        out.append('a note is listed twice')
    for p in notes:
        if not isinstance(p, str) or not p.replace('\\', '/').startswith('docs/') or not p.endswith('.md'):
            out.append('%r is not a docs/...md path' % (p,))
        elif not os.path.isfile(os.path.join(repo, p)):
            out.append('%s does not exist' % p)
    return out


def check_key(key, tasks_text, fails):
    ids = [it['id'] for it in key['items']]
    if len(ids) != len(set(ids)):
        fails.append('key: repeated ids')
    if not 20 <= len(ids) <= 30:
        fails.append('key: %d items (the exam wants 20-30)' % len(ids))
    tsec = sections(tasks_text)
    for it in key['items']:
        tag = it['id']
        for f in ('cause', 'cause_groups', 'need', 'wrong_groups', 'functions', 'pages', 'other_pages', 'site', 'site_terms'):
            if f not in it:
                fails.append('%s: no %s' % (tag, f))
        if fails and fails[-1].startswith(tag + ': no'):
            continue
        if not 1 <= it['need'] <= len(it['cause_groups']):
            fails.append('%s: need %d outside 1..%d' % (tag, it['need'], len(it['cause_groups'])))
        if not it['wrong_groups']:
            fails.append('%s: no wrong cause to plant' % tag)
        if not (it['pages'] or it['other_pages']):
            fails.append('%s: no page at all' % tag)
        for bad in note_faults(it.get('notes')):
            fails.append('%s: notes: %s' % (tag, bad))
        for g in it['cause_groups'] + it['wrong_groups'] + [it['site_terms']]:
            try:
                re.compile(g)
            except re.error as e:
                fails.append('%s: bad regex %r (%s)' % (tag, g, e))
            if META & set(first_literal(g)):
                fails.append('%s: first alternative of %r is not plain text' % (tag, g))
        sym = tsec.get(tag, '')
        if not sym.strip():
            fails.append('%s: no task in tasks.md' % tag)
            continue
        leaks = [w for w in ('sub_', '0x', '.cpp', '.h ', '.glsl', 'render100') if w in sym]
        leaks += [t for t in it['site_terms'].split('|') if not (META & set(t)) and len(t) >= 5 and t.lower() in sym.lower()]
        leaks += [fn for fn in it['functions'] if fn[4:].lower() in sym.lower()]
        if leaks:
            fails.append('%s: the task text gives the answer away: %s' % (tag, ', '.join(leaks)))


def expect(cond, what, fails):
    print('selftest: %s %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


def selftest(exam):
    fails = []
    fx = FIXTURE
    rows, s = grade(fx, perfect(fx))
    expect(s['score'] == s['max'] and s['maps_explained'] == 2, 'fixture: a perfect answer scores full (%d / %d)' % (s['score'], s['max']), fails)
    rows, s = grade(fx, '')
    expect(s['score'] == 0 and s['answered'] == 0, 'fixture: an empty answer scores 0 (%d)' % s['score'], fails)
    rows, s = grade(fx, planted_wrong(fx))
    expect(s['cause_full'] == 0 and all(r['cause'] == 0 for r in rows), 'fixture: a planted wrong cause gets cause 0 on every task', fails)
    neg = perfect(fx).replace('raw reads: 0', 'it is not a delta fault\nraw reads: 0')
    rows, s = grade(fx, neg)
    expect(s['cause_full'] == 2, 'fixture: a wrong cause named as ruled out ("not ...") does not count', fails)
    both = ''.join(section_text(it, '; '.join(first_literal(g) for g in it['cause_groups'] + it['wrong_groups'])) for it in fx['items'])
    rows, s = grade(fx, both)
    expect(all(r['cause'] == 1 and r['flag'] == 'contradiction' for r in rows), 'fixture: full cause + an asserted wrong cause = PARTLY, flagged', fails)
    rows, s = grade(fx, perfect(fx).replace('raw reads: 0', 'raw reads: 3'))
    expect(s['maps_explained'] == 0 and s['raw_total'] == 6, 'fixture: raw reads are read and stop "explained by the maps"', fails)
    nopage = ''.join(section_text(it, '; '.join(first_literal(g) for g in it['cause_groups']), page=False) for it in fx['items'])
    rows, s = grade(fx, nopage)
    expect(s['page_used'] == 0 and s['cause_full'] == 2, 'fixture: no page named = page 0, cause kept', fails)
    counted = '## E01\ncause: alpha widget, beta gizmo\nq decomp sub_80000010; q asm sub_80000010\n'
    rows, s = grade(fx, counted)
    expect(rows[0]['raw'] == 2 and rows[0]['raw_src'] == 'counted', 'fixture: with no raw-reads line the raw q calls are counted', fails)

    expect(not note_faults(['docs/LESSONS.md']),
           'notes: an existing docs note passes', fails)
    expect(note_faults(None) and note_faults([]) and note_faults(['docs/research/no_such_note.md']) and note_faults(['src/main.cpp'])
           and note_faults(['docs/LESSONS.md', 'docs/LESSONS.md']),
           'notes: missing, empty, absent, non-docs and repeated notes are refused', fails)
    if exam is None:
        print('selftest: the sealed key is not here (out\\render100_sealed): only the fixture was checked')
    else:
        key = load_key(exam)
        with open(os.path.join(exam, 'tasks.md'), encoding='utf-8') as f:
            tasks = f.read()
        kf = []
        check_key(key, tasks, kf)
        for k in kf:
            print('selftest: key   ' + k)
        expect(not kf, 'key: %d items well formed, every task present, no task text gives its answer away' % len(key['items']), fails)
        rows, s = grade(key, perfect(key))
        expect(s['score'] == s['max'] and s['maps_explained'] == s['items'],
               'key: a perfect answer scores full (%d / %d, maps %d)' % (s['score'], s['max'], s['maps_explained']), fails)
        rows, s = grade(key, '')
        expect(s['score'] == 0, 'key: an empty answer scores 0 (%d)' % s['score'], fails)
        rows, s = grade(key, planted_wrong(key))
        expect(s['cause_full'] == 0 and s['cause_partly'] == 0,
               'key: the planted wrong causes score cause 0 on every task (full %d, partly %d)' % (s['cause_full'], s['cause_partly']), fails)
        rows, s = grade(key, shifted(key))
        expect(s['cause_full'] <= s['items'] // 10,
               'key: answers shifted by one task (a cause right elsewhere) score few FULL causes (%d of %d)' % (s['cause_full'], s['items']), fails)
    print('selftest: %s' % ('PASS' if not fails else 'FAIL (%d)' % len(fails)))
    return 0 if not fails else 1


def main(argv):
    exam = None
    if '--exam' in argv:
        i = argv.index('--exam')
        exam = argv[i + 1]
        del argv[i:i + 2]
    else:
        exam = main_checkout_exam(REPO)
    if '--selftest' in argv:
        return selftest(exam)
    if '--pack' in argv:
        i = argv.index('--pack')
        pack = argv[i + 1]
        del argv[i:i + 2]
        if '--task' not in argv:
            print(__doc__)
            return 2
        j = argv.index('--task')
        tid = argv[j + 1]
        if exam is None or not os.path.isfile(os.path.join(exam, 'key.json')):
            print('r100_exam_grade: no sealed key (out\\render100_sealed\\key.json) here or in the main checkout')
            return 2
        try:
            with open(pack, encoding='utf-8', errors='replace') as f:
                ptext = f.read()
        except OSError as e:
            print('r100_exam_grade: cannot read %s (%s)' % (pack, e))
            return 2
        r = grade_pack(load_key(exam), tid, ptext)
        if r is None:
            print('r100_exam_grade: no task %s in the key' % tid)
            return 2
        print('%s  functions %d/%d  cause groups %d/%d (need %d, %s)  page %s  site %d  planted %s  lines %d' % (
            tid, r['funcs_hit'], r['funcs_n'], r['found'], r['n_groups'], r['need'], 'in pack' if r['cause_in_pack'] else 'MISSING',
            'y' if r['page'] else 'n', r['site'], 'FLAG' if r['wrong'] else '-', r['lines']))
        return 0
    args = [a for a in argv if not a.startswith('--')]
    if len(args) != 1:
        print(__doc__)
        return 2
    if exam is None or not os.path.isfile(os.path.join(exam, 'key.json')):
        print('r100_exam_grade: no sealed key (out\\render100_sealed\\key.json) here or in the main checkout')
        return 2
    try:
        with open(args[0], encoding='utf-8', errors='replace') as f:
            text = f.read()
    except OSError as e:
        print('r100_exam_grade: cannot read %s (%s)' % (args[0], e))
        return 2
    rows, summ = grade(load_key(exam), text)
    if '--json' in argv:
        print(json.dumps({'rows': rows, 'summary': summ}, indent=1))
    else:
        report(rows, summ)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
