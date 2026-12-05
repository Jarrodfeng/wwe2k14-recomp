r"""Selftest of q exam (tools\q\qexam.py) and the library-only switch (tools\q\qlibonly.py), through q.py's own main (the real hook).

  A  end to end on a planted fake system (6 units, a planted source; no index read): make -> seal -> ask -> answer -> grade -> reask -> answer -> grade
  B  seal refuses a bad file whole (a leaked answer, a unit outside the exam, a function outside its unit, a choice answer not in the options,
     3 questions on one unit) and writes nothing
  C  questions.json holds no key; TWIN 'leak' (seal also writes the keys into questions.json) must be caught by the same check
  D  the switch refuses EVERY verb of q's verb list (q.VERBS + tools\q\verbs\*.toml) that is not on qlibonly.ALLOW, before dispatch; the narrowed
     verbs (read pick, show of a src file, exam grade / make / seal) are refused, the library views are not; a code question inside multi is refused
  E  TWIN 'off' (the switch never turns on): a code verb answers, and the same gate check must catch it
  F  the window file (written to a temp path, never the real one): live inside its scope, off outside it and after expiry; ask / answer refuse while off
  G  the scope rule (review): a lock of the main checkout, of a folder holding it, of a folder in no worktree or in another clone is refused; two
     worktrees' lines live side by side; the main checkout and a third worktree stay free; case compares equal; a hand-written
     line covering the main checkout (or empty) is ignored; unlock --dir drops one line; lock / unlock are refused under the switch.
     Links compare by realpath: this test makes no link (tools\lint\junction_lint.py); give it an existing one with --link LINK (a junction or
     symlink you made, e.g. onto a scratch folder): a lock of LINK is refused when the main checkout is LINK's target, and when the target lies
     in a worktree, a window locked on the target holds LINK. Without --link those cases print "skipped".
  H  the narrowed library verbs (review): a leading option, every FILE of a show (a missing docs\ / db\ path falls back to a basename anywhere),
     show --root, note of a non-docs path, read members / open done / system --from (store writers) are refused; the library views are not
  I  grading fairness (review): a writer key "4C" is refused, -1 == 0xFFFFFFFF, a choice option "none" / "b) text", an address as a JSON number or
     with leading zeros, a list "A and B", two given values near one key value is not the set

    py -I tools\q\qexam_selftest.py [--link LINK]
"""
import argparse
import contextlib
import io
import json
import os
import shutil
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

FAILS = []
N = [0]


def check(label, ok, detail=''):
    N[0] += 1
    if not ok:
        FAILS.append('%s %s' % (label, detail))
        print('FAIL %s %s' % (label, str(detail)[:400]))


class Planted:
    MEM = {1: [(400, 0x82000000), (100, 0x82000100)], 2: [(800, 0x82001000)], 3: [(64, 0x82002000)], 4: [(2000, 0x82003000), (40, 0x82003100)],
           5: [(32, 0x82004000)], 6: []}

    def units(self, prefix):
        if prefix != 'fake':
            return {}
        dep = {1: 0, 2: 1, 3: None, 4: 2, 5: None, 6: 1}
        return {u: {'pages': {'fake_a' if u < 4 else 'fake_b'}, 'depth': d} for u, d in dep.items()}

    def members(self, uid):
        return list(self.MEM[uid])

    def decomp(self, addr):
        return ('sub_%08X  0x%08X  size 64 (16 insns)  listing generated/default/x.cpp:1\nfields read:    [in_r3+76] u32\ncalls:          sub_82BA7238\n\n'
                '@%08X\n  +10  r3 = u32 [in_r3+76]\n  +14  call#14 sub_82BA7238(r3=in_r3)\n' % (addr, addr, addr)) + ''.join('  +%X  nop\n' % (0x18 + 4 * i) for i in range(12))

    def rank(self, units, reach):
        import qprio
        return qprio.rank(units, qprio.Index(ours={4: {'hook': 1}}), reach)


def run_q(argv):
    """q.py's main in process -> (rc, stdout, stderr)"""
    import q
    o, e = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(o), contextlib.redirect_stderr(e):
        try:
            rc = q.main(list(argv))
        except SystemExit as x:
            rc = x.code if isinstance(x.code, int) else 1
    return rc, o.getvalue(), e.getvalue()


@contextlib.contextmanager
def switch(on):
    import qlibonly
    old = os.environ.get(qlibonly.ENV)
    if on:
        os.environ[qlibonly.ENV] = '1'
    else:
        os.environ.pop(qlibonly.ENV, None)
    try:
        yield
    finally:
        if old is None:
            os.environ.pop(qlibonly.ENV, None)
        else:
            os.environ[qlibonly.ENV] = old


def all_verbs():
    import q
    import qverbs
    return sorted(set(q.VERBS) | {e['name'] for e in qverbs.load()[0]})


def gate_failures(verbs, arg):
    """the verbs the switch did NOT refuse before dispatch (rc 2 and the REFUSED line are both required)"""
    bad = []
    with switch(True):
        for v in verbs:
            rc, out, err = run_q([v, arg])
            if rc != 2 or 'REFUSED (library-only' not in err:
                bad.append('%s (rc %s: %s)' % (v, rc, (err or out).strip().split('\n')[-1][:120]))
    return bad


def keys_in_public(d):
    """the sealed keys that show in questions.json (raw answers, key fields, address / offset values)"""
    with open(os.path.join(d, 'questions.json'), encoding='utf-8') as fh:
        txt = fh.read()
    pub = json.loads(txt)['questions']
    found = [k for p in pub for k in ('key', 'answer', 'answer_raw', 'func') if k in p]
    with open(os.path.join(d, 'sealed.json'), encoding='utf-8') as fh:
        sealed = json.load(fh)['questions']
    low = txt.lower()
    for s in sealed:
        if s['kind'] == 'address' and ('%08x' % s['key']) in low:
            found.append('address key of %s' % s['id'])
    return found


LINK = [None]       # --link: an existing junction / symlink given by the caller (this test never makes one)


def link_cases(main_):
    """G, links: a lock of a link onto the main checkout is refused; a link into a locked worktree is inside its window (realpath compare)"""
    import qlibonly
    link = LINK[0]
    if not link:
        print('G link cases skipped (no --link LINK: this selftest makes no links)')
        return
    target = os.path.realpath(link)
    check('G --link is a link (its realpath differs from its own path)', os.path.normcase(os.path.abspath(link)) != os.path.normcase(target), (link, target))
    old = qlibonly.MAIN
    qlibonly.MAIN = target
    try:
        rc, out, err = run_q(['exam', 'lock', 'st', '--minutes', '5', '--dir', link])
        check('G lock refused: a link onto the main checkout', rc == 2 and 'REFUSED' in err and not os.path.exists(qlibonly.FILE), (rc, out, err))
        run_q(['exam', 'unlock'])
    finally:
        qlibonly.MAIN = old
    if qlibonly.scope_refusal(target, main_):
        print('G link into a locked worktree skipped (the target of --link lies in no worktree)')
        return
    with open(qlibonly.FILE, 'w', encoding='utf-8') as fh:
        fh.write('%d\t%s\n' % (int(time.time() + 300), target))
    check('G a link into the locked worktree is inside it', qlibonly.window(cwd=link, main=main_))
    os.remove(qlibonly.FILE)


def scope_cases(tmp):
    """G: a lock never covers the main checkout or another worktree"""
    import qlibonly
    fake = os.path.join(tmp, 'fake')
    main_ = os.path.join(fake, 'main')
    w1 = os.path.join(main_, '.claude', 'worktrees', 'w1')
    w3 = os.path.join(main_, '.claude', 'worktrees', 'w3')
    w2 = os.path.join(fake, 'wt2')
    clone = os.path.join(fake, 'clone')
    for d in (os.path.join(main_, '.git'), os.path.join(w1, 'sub'), w3, w2, os.path.join(clone, '.git'), os.path.join(fake, 'plain')):
        os.makedirs(d, exist_ok=True)
    for w in (w1, w2, w3):
        open(os.path.join(w, '.git'), 'w').write('gitdir: %s/.git/worktrees/%s\n' % (main_.replace('\\', '/'), os.path.basename(w)))
    old_main, cwd0 = getattr(qlibonly, 'MAIN', None), os.getcwd()      # (the unfixed twin has no MAIN: its lock never asked)
    qlibonly.MAIN = main_
    try:
        def lock(d=None, at=None):
            if at:
                os.chdir(at)
            try:
                return run_q(['exam', 'lock', 'st', '--minutes', '5'] + (['--dir', d] if d else []))
            finally:
                os.chdir(cwd0)

        for lab, d, at in (('the main checkout', main_, None), ('a folder holding the main checkout', fake, None), ('the main checkout as the cwd', None, main_),
                           ('a folder in no worktree', os.path.join(fake, 'plain'), None), ('another clone (a .git folder)', clone, None)):
            rc, out, err = lock(d, at)
            check('G lock refused: %s' % lab, rc == 2 and 'REFUSED' in err and not os.path.exists(qlibonly.FILE), (rc, out, err))
            run_q(['exam', 'unlock'])
        rc1, o1, e1 = lock(None, w1)
        rc2, o2, e2 = lock(w2)
        check('G two worktrees lock side by side', rc1 == 0 and rc2 == 0, (o1, e1, o2, e2))
        check('G both worktrees inside their window (cwd in a subfolder too)', qlibonly.window(cwd=os.path.join(w1, 'sub')) and qlibonly.window(cwd=w2))
        check('G the main checkout and a third worktree stay free', not qlibonly.window(cwd=main_) and not qlibonly.window(cwd=w3) and not qlibonly.window(cwd=fake))
        check('G case does not matter (Windows)', os.name != 'nt' or qlibonly.window(cwd=os.path.join(w1, 'sub').upper()))
        try:
            here_ok = qlibonly.window(cwd=fake, here=os.path.join(w1, 'tools', 'q'))
        except TypeError as e:
            here_ok = 'no here: %s' % e
        check('G the locked worktree\'s own q.py is refused from any cwd', here_ok is True, here_ok)
        with switch(True):
            rc, out, err = run_q(['exam', 'unlock'])
            check('G unlock is refused under the switch (an answerer cannot end its own window)', rc == 2 and 'REFUSED' in err, (rc, err))
            rc, out, err = run_q(['exam', 'lock', 'st', '--dir', w3])
            check('G lock is refused under the switch', rc == 2 and 'REFUSED' in err, (rc, err))
        rc, out, err = run_q(['exam', 'unlock', '--dir', w1])
        check('G unlock --dir drops only that line', rc == 0 and not qlibonly.window(cwd=w1) and qlibonly.window(cwd=w2), (rc, out, err))
        run_q(['exam', 'unlock'])
        exp = int(time.time() + 300)
        for lab, txt in (('the main checkout', '%d\t%s\n' % (exp, main_)), ('a folder holding it', '%d\t%s\n' % (exp, fake)), ('an empty scope', '%d\t\n' % exp),
                         ('the old two-line form, empty scope', '%d\n\n' % exp), ('the old two-line form, the main checkout', '%d\n%s\n' % (exp, main_))):
            with open(qlibonly.FILE, 'w', encoding='utf-8') as fh:
                fh.write(txt)
            check('G a hand-written line is ignored: %s' % lab, not qlibonly.window(cwd=main_))
        os.remove(qlibonly.FILE)
    finally:
        os.chdir(cwd0)
        qlibonly.MAIN = old_main
    link_cases(main_)


def narrow_cases():
    """H: the allowed verbs cannot be turned into code readers (cwd: this checkout)"""
    import qlibonly
    for argv, refused in ((['--ind', 'fact', 'callers', 'x'], True), (['--json', 'read', 'show', '1'], True),
                          (['show', 'docs/systems/ai_decision.md:1-3', 'tools/q/q.py:1-5'], True), (['show', 'db/validate.py:1-5'], True),
                          (['show', '--root', 'docs/research', 'src/x.cpp:1-5'], True), (['show', 'docs/systems/no_such_page.md:1'], True),
                          (['show', 'docs/systems/ai_decision.md:1-3'], False), (['show', 'db/rng.json:1'], False),
                          (['show', 'docs/systems/ai_decision.md:1-3', '--where', 'x'], False),
                          (['note', 'tools/q/q.py', '--verdict'], True), (['note', 'tools\\q\\qexam.py', '--section', 'x'], True),
                          (['note', 'ai_decision'], False), (['note'], False),
                          (['read', 'members', 'x=y.txt'], True), (['read', 'open', 'done', '3', '--note', 'a', '--claim', 'b'], True),
                          (['read', 'system', 'render100', '--from', 'sub_82000000'], True), (['read', 'system', 'render100', '--out', 'x.md'], True),
                          (['read', 'open', '--page', 'render100'], False), (['read', 'system', 'render100'], False), (['read', 'systems'], False),
                          (['read', 'show', '1', '--where', 'purpose'], False), (['exam', 'status', 'st'], False)):
        with switch(True):
            got = qlibonly.refusal(argv) is not None
        check('H refusal %s -> %s' % (' '.join(argv), 'refused' if refused else 'allowed'), got == refused)


def grade_cases():
    """I: the mechanical compare is fair both ways"""
    import qexam
    try:
        qexam.key_of({'kind': 'offset', 'answer': '4C'})
        bad = 'accepted'
    except qexam.ExamError:
        bad = None
    check('I a writer key "4C" (no 0x) is refused, never read as 4', bad is None, bad)
    num = {'kind': 'number'}
    check('I -1 and 0xFFFFFFFF are one word, both ways', qexam.judge(num, -1, '0xFFFFFFFF')[0] and qexam.judge(num, 0xFFFFFFFF, '-1')[0]
          and not qexam.judge(num, 1, '0xFFFFFFFF')[0])
    ch = {'kind': 'choice', 'options': ['the flag is set', 'none']}
    check('I a choice option "none" is an answer', qexam.judge(ch, 1, 'none')[0] and qexam.judge(ch, 1, 'b) none')[0]
          and not qexam.judge(ch, 1, 'a) none')[0] and not qexam.judge(ch, 1, 'unknown')[0])
    ad = {'kind': 'address'}
    check('I an address as a JSON number or with leading zeros', qexam.judge(ad, 0x82BA7238, 0x82BA7238)[0] and qexam.judge(ad, 0x82BA7238, '0x0082BA7238')[0]
          and not qexam.judge(ad, 0x82BA7238, '0x82BA7239')[0])
    ls = {'kind': 'list', 'items': 'number'}
    check('I two given values near one key value is not the set', not qexam.judge(ls, [1.0, 2.0], [1.0, 1.0000001])[0] and qexam.judge(ls, [1.0, 2.0], ['2', '1.0'])[0])
    la = {'kind': 'list', 'items': 'address'}
    check('I a list "A and B"', qexam.judge(la, [0x82000000, 0x82000010], 'sub_82000000 and sub_82000010')[0])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--link', help='an existing junction / symlink for the G link cases (this test makes none)')
    LINK[0] = ap.parse_args().link
    import qexam
    import qlibonly
    import qcalllog
    tmp = tempfile.mkdtemp(prefix='qexam_')
    qcalllog._PATH[0] = os.path.join(tmp, 'q_calls.log')
    old_dir = os.environ.get('WWE_QEXAM_DIR')
    old_file = qlibonly.FILE
    os.environ['WWE_QEXAM_DIR'] = os.path.join(tmp, 'exams')
    qlibonly.FILE = os.path.join(tmp, 'qlibonly.txt')
    qexam.SOURCE = Planted()
    cwd0 = os.getcwd()
    try:
        # ---------------------------------------------------------------- A: make
        rc, out, err = run_q(['exam', 'make', 'st', '--system', 'fake', '--n', '4', '--seed', '3', '--body-lines', '6'])
        check('A make rc 0', rc == 0, (rc, out, err))
        d = os.path.join(tmp, 'exams', 'st')
        meta = json.load(open(os.path.join(d, 'meta.json'), encoding='utf-8'))
        picked = [r['unit'] for r in meta['units']]
        check('A make picks 4 units, never the unit without functions', len(picked) == 4 and 6 not in picked, picked)
        check('A one sheet per unit + the writer brief', sorted(os.listdir(os.path.join(d, 'sheets'))) == sorted('%d.txt' % u for u in picked)
              and os.path.isfile(os.path.join(d, 'writer_prompt.md')))
        sh = open(os.path.join(d, 'sheets', '%d.txt' % picked[0]), encoding='utf-8').read()
        check('A the sheet is code only (decomp, members line, cut line; no db / page / reading)', 'CODE ONLY' in sh and 'members:' in sh and '+10  r3 = u32' in sh
              and 'more lines' in sh and 'db:' not in sh and 'fake_a' not in sh and 'fake_b' not in sh, sh[:600])
        wp = open(os.path.join(d, 'writer_prompt.md'), encoding='utf-8').read()
        check('A the writer brief names the seal call and the units', 'exam seal st FILE' in wp and ' '.join(map(str, picked)) in wp)
        rc, out, err = run_q(['exam', 'make', 'st', '--system', 'fake', '--n', '4'])
        check('A make again without --force is refused', rc == 2 and 'exists' in err, (rc, err))
        check('A weights: an entry big unit outweighs a small rest unit', qexam.weight(1, 4000) > 4 * qexam.weight(4, 32))
        info = [{'unit': 1, 'weight': qexam.weight(1, 4000)}, {'unit': 2, 'weight': qexam.weight(4, 32)}]
        hits = sum(qexam.sample(info, 1, s) == [1] for s in range(200))
        check('A sampling is weighted to the core (seeded draws)', hits > 150, hits)
        check('A sampling is seeded and n >= population takes all', qexam.sample(info, 1, 7) == qexam.sample(info, 1, 7) and qexam.sample(info, 5, 1) == [1, 2])
        mem = {r['unit']: r['members'] for r in meta['units']}

        # ---------------------------------------------------------------- B: seal refuses bad files whole
        u0, u1, u2, u3 = picked
        good = [
            {'unit': u0, 'func': mem[u0][0], 'kind': 'address', 'q': 'Which function does it hand the per-thread block lookup to?', 'answer': 'sub_82BA7238'},
            {'unit': u0, 'func': mem[u0][0], 'kind': 'offset', 'q': 'Which field of the object in r3 does it read before the call?', 'answer': '0x4C'},
            {'unit': u1, 'func': mem[u1][0], 'kind': 'number', 'q': 'What blend factor does it store?', 'answer': '0.5'},
            {'unit': u2, 'func': mem[u2][0], 'kind': 'choice', 'q': 'What does it do when the flag is clear?', 'options': ['returns early', 'draws', 'queues'],
             'answer': 'draws'},
            {'unit': u3, 'func': mem[u3][0], 'kind': 'list', 'q': 'Which two field offsets does it write?', 'items': 'offset', 'answer': ['0x10', '0x14']},
        ]
        bads = {
            'leaked answer': dict(good[1], q='Does it read the field at 0x4C?'),
            'unit outside the exam': dict(good[0], unit=6),
            'function outside its unit': dict(good[0], func='sub_8200F000'),
            'choice answer not in the options': dict(good[3], answer='spins'),
        }
        for lab, bq in bads.items():
            p = os.path.join(tmp, 'bad.json')
            json.dump({'questions': good[:2] + [bq]}, open(p, 'w', encoding='utf-8'))
            rc, out, err = run_q(['exam', 'seal', 'st', p])
            check('B seal refuses: %s' % lab, rc == 1 and 'REFUSED' in out and not os.path.exists(os.path.join(d, 'sealed.json')), (rc, out, err))
        p = os.path.join(tmp, 'bad.json')
        json.dump({'questions': good + [dict(good[0], q='Which callee again?'), dict(good[1], q='Which field again?')]}, open(p, 'w', encoding='utf-8'))
        rc, out, err = run_q(['exam', 'seal', 'st', p])
        check('B seal refuses 3 questions on one unit', rc == 1 and 'more than 2' in out and not os.path.exists(os.path.join(d, 'sealed.json')), (rc, out))

        # ---------------------------------------------------------------- C: seal, no key in the public file; the leak twin
        wf = os.path.join(tmp, 'writer.json')
        json.dump({'questions': good}, open(wf, 'w', encoding='utf-8'))
        with switch(True):
            rc, out, err = run_q(['exam', 'seal', 'st', wf])
            check('C seal is refused under the switch', rc == 2 and 'REFUSED' in err, (rc, err))
        rc, out, err = run_q(['exam', 'seal', 'st', wf])
        check('C seal rc 0', rc == 0 and 'sealed 5 questions' in out, (rc, out, err))
        check('C questions.json holds no key', keys_in_public(d) == [], keys_in_public(d))
        shutil.copytree(d, os.path.join(tmp, 'exams', 'tw'))
        qexam.PLANT = 'leak'
        try:
            rc, out, err = run_q(['exam', 'seal', 'tw', wf, '--force'])
            check('C TWIN leak: the key check catches keys in questions.json', rc == 0 and keys_in_public(os.path.join(tmp, 'exams', 'tw')) != [])
        finally:
            qexam.PLANT = ''

        # ---------------------------------------------------------------- A: ask / answer / grade / reask
        rc, out, err = run_q(['exam', 'ask', 'st'])
        check('F ask is refused while the switch is off', rc == 2 and 'library-only switch' in err, (rc, err))
        with switch(True):
            rc, out, err = run_q(['exam', 'ask', 'st'])
            check('A ask lists the questions with the rules, no key', rc == 0 and 'Q01' in out and 'Q05' in out and 'RULES' in out
                  and '82BA7238' not in out and '0x4C' not in out and 'c) queues' in out, (rc, out[:500], err))
            af = os.path.join(tmp, 'answers.json')
            json.dump({'answers': [{'id': 'Q01', 'answer': '0x82BA7238 (the getter)', 'seconds': 3}, {'id': 'Q02', 'answer': 76, 'seconds': 5},
                                   {'id': 'Q04', 'answer': 'a', 'seconds': 9}, {'id': 'Q05', 'answer': '0x14, 16'}]}, open(af, 'w', encoding='utf-8'))
            rc, out, err = run_q(['exam', 'answer', 'st', af])
            check('A answer stored', rc == 0 and 'stored 4 answer(s) for round 1' in out, (rc, out, err))
            rc, out, err = run_q(['exam', 'grade', 'st'])
            check('A grade is refused under the switch (it shows keys)', rc == 2 and 'REFUSED' in err, (rc, err))
        ff = os.path.join(tmp, 'failed.txt')
        rc, out, err = run_q(['exam', 'grade', 'st', '--failed', ff])
        check('A grade: 3 of 5 (address by sub_/0x, offset 76 = 0x4C, list as a set of 0x14 / 16 pass; no answer and a wrong choice fail)',
              rc == 0 and '3 of 5 passed' in out, (rc, out, err))
        check('A grade names the unit and function of each failure', ('Q03 unit %d %s' % (u1, mem[u1][0])) in out and ('Q04 unit %d %s' % (u2, mem[u2][0])) in out
              and 'no answer' in out and 'per page:' in out and 'median 5.0 s' in out, out)
        check('A --failed writes the failed units', open(ff, encoding='utf-8').read().split() == [str(x) for x in sorted({u1, u2})])
        rc, out, err = run_q(['exam', 'grade', 'st', '--json'])
        jj = json.loads(out)
        check('A grade --json', jj['passed'] == 3 and sorted(jj['failed_units']) == sorted({u1, u2}), out[:300])
        rc, out, err = run_q(['exam', 'reask', 'st'])
        check('A reask asks only the failed questions', rc == 0 and 'round 2: 2 question(s)' in out and 'Q03' in out and 'Q04' in out
              and 'Q01 (' not in out, (rc, out[:400], err))
        with switch(True):
            json.dump({'answers': [{'id': 'Q03', 'answer': '0.50'}, {'id': 'Q04', 'answer': 'Draws.'}, {'id': 'Q01', 'answer': 'x'}]}, open(af, 'w', encoding='utf-8'))
            rc, out, err = run_q(['exam', 'answer', 'st', af])
            check('A round 2 answers only the asked ids', rc == 0 and 'stored 2 answer(s) for round 2' in out and 'skipped: Q01' in out, (rc, out))
        rc, out, err = run_q(['exam', 'grade', 'st'])
        check('A round 2 grade: 2 of 2, over every round 5 of 5', '2 of 2 passed' in out and 'over every round 5 of 5' in out, out)
        rc, out, err = run_q(['exam', 'reask', 'st'])
        check('A reask with nothing failed', rc == 0 and 'nothing to re-ask' in out, out)

        # ---------------------------------------------------------------- D: every code verb refused, the library views not
        verbs = all_verbs()
        code = [v for v in verbs if v not in qlibonly.ALLOW]
        check('D the allow list names only real verbs', set(qlibonly.ALLOW) <= set(verbs), sorted(set(qlibonly.ALLOW) - set(verbs)))
        check('D q has many code verbs to refuse', len(code) >= 40, len(code))
        bad = gate_failures(code, 'sub_82000000')
        check('D the switch refuses every code verb of q (%d)' % len(code), not bad, bad)
        for argv, refused in ((['read', 'pick', '--units', '1'], True), (['read', 'show', '1'], False), (['read', 'unit', '1'], False),
                              (['show', 'tools\\q\\q.py:1-5'], True), (['show', 'generated\\default\\x.cpp:1'], True), (['show', 'docs\\systems\\ai_decision.md:1-3'], False),
                              (['show', 'db\\rng.json:1'], False), (['show', 'docs\\..\\src\\a.cpp:1'], True), (['exam', 'grade', 'st'], True),
                              (['exam', 'make', 'x'], True), (['exam', 'ask', 'st'], False), (['--json', 'decomp', 'sub_82000000'], True),
                              (['--limit', '5', 'callers', 'x'], True), (['SomeName'], True), (['fact', 'x'], False), (['db', 'x'], False)):
            with switch(True):
                got = qlibonly.refusal(argv) is not None
            check('D refusal %s -> %s' % (' '.join(argv), 'refused' if refused else 'allowed'), got == refused)
        with switch(True):
            rc, out, err = run_q(['multi', 'decomp sub_82000000'])
            check('D a code question inside multi is refused', 'REFUSED (library-only' in (out + err), (rc, out[:300], err[:300]))
        check('D switch off: refusal says nothing', qlibonly.refusal(['decomp', 'x']) is None)

        # ---------------------------------------------------------------- E: twin, the switch never turns on
        qlibonly.PLANT = 'off'
        try:
            tw = gate_failures(['decomp'], 'sub_FFFFFFFF')
            check('E TWIN off: a code verb answers and the gate check catches it', bool(tw), tw)
        finally:
            qlibonly.PLANT = ''

        # ---------------------------------------------------------------- F: the window
        scope = os.path.join(tmp, 'answerer')
        os.makedirs(os.path.join(scope, 'sub'))
        open(os.path.join(scope, '.git'), 'w').write('gitdir: X:/fake/.git/worktrees/answerer\n')      # a worktree (the scope rule, G)
        rc, out, err = run_q(['exam', 'lock', 'st', '--minutes', '1', '--dir', scope])
        check('F lock writes the window', rc == 0 and os.path.exists(qlibonly.FILE), (rc, out, err))
        check('F window live inside its scope', qlibonly.window(cwd=os.path.join(scope, 'sub')) and qlibonly.window(cwd=scope))
        check('F window off outside its scope', not qlibonly.window(cwd=tmp))
        check('F window off after expiry', not qlibonly.window(now=time.time() + 120, cwd=scope))
        os.chdir(scope)
        rc, out, err = run_q(['decomp', 'sub_82000000'])
        check('F inside the window a code verb is refused without the variable', rc == 2 and 'REFUSED' in err, (rc, err))
        os.chdir(cwd0)
        rc, out, err = run_q(['exam', 'unlock'])
        check('F unlock removes the window', rc == 0 and not os.path.exists(qlibonly.FILE), (rc, out))
        scope_cases(tmp)
        narrow_cases()
        grade_cases()
    finally:
        os.chdir(cwd0)
        qexam.SOURCE = None
        qexam.PLANT = ''
        qlibonly.PLANT = ''
        qlibonly.FILE = old_file
        if old_dir is None:
            os.environ.pop('WWE_QEXAM_DIR', None)
        else:
            os.environ['WWE_QEXAM_DIR'] = old_dir
        shutil.rmtree(tmp, ignore_errors=True)
    print('qexam selftest: %d checks, %s' % (N[0], 'PASS' if not FAILS else 'FAIL %d' % len(FAILS)))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
