"""Selftest of q answer (tools\\q\\qanswer.py): planted twins, all offline (no index, no subprocess, no game).

  A  a symptom whose cause is a planted [C] claim (among 300 filler rows)         -> LODGED, naming the planted note / function
  B  the same with the claim's note held out (qholdout WWE_QROUTE_EXCLUDE)         -> not LODGED
  C  a symptom sharing only generic words (black, screen, match) with a [C] claim  -> not LODGED
  D  a planted settle note (## Answer [C]) + an agreeing claim                     -> LODGED; the same note held out -> not LODGED
  E  two [C] causes in different areas that cover the symptom alike                 -> not LODGED (PARTIAL, both named)
  F  a [L] row with every word                                                     -> not LODGED (only a [C] cause is LODGED)
  I  a page section of three long bullets from three notes, each with part of the words -> not LODGED (a window is <= 3 lines AND <= WIN_CHARS)
  J  stop words that the stem changes (this -> thi, does -> doe)                   -> dropped
  K  a section sharing a file with another cause only OUTSIDE its scoring window      -> not LODGED (a section's keys are its window's)
  L  a symptom with two specific terms, two agreeing [C] rows holding both          -> not LODGED (Rule 4: LODGED needs m >= 3)
  M  (QANSWER2 F3) two [C] rows naming the same DATA GLOBAL, different functions    -> not LODGED (they agree only on a game function)
  N  (F5) a note answer "the code did the right thing"                              -> NOT A BUG, never LODGED; with a cause row on its function -> not LODGED
  O  (F5) a note that corrects another / a WITHDRAWN note (written as real files, read by note_cands) -> the later note wins; the withdrawn one is dropped
  P  (the gamediff tie-in) a game-rule row + an UNREAD lead on its function and offset -> LODGED (game rule + UNREAD);
     an UNREAD lead on another game function / another offset, or a symptom that does not name the game -> not LODGED

    py -I tools\\q\\qanswer_selftest.py            every twin must pass
    py -I tools\\q\\qanswer_selftest.py --naive    the naive rule (any shared word is a LODGED cause): the twins B, C, E, F must FAIL (exit 1)
    py -I tools\\q\\qanswer_selftest.py --pre      analyse() called without funcs= / leads= (the module as it was before QANSWER2, copied beside this file): M, N, O, P must FAIL
    py -I tools\\q\\qanswer_selftest.py --oldwords the module before ANSWERWORDS (tools\\q\\qanswer_words_selftest.py: W1 and T1 of each class must FAIL, exit 1)
    py -I tools\\q\\qanswer_selftest.py --batch    the standing held-out batch (tools\\q\\qanswer_batch.py)
"""
import os
import random
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qanswer as A  # noqa: E402
import qclaimview  # noqa: E402
import qholdout  # noqa: E402

VOCAB = ('field table record writer reader pointer vtable offset string buffer thread queue state flag byte word index slot pool cache stage light camera '
         'angle motion audio crowd entrance wrestler belt plate title menu texture shader alpha blend draw load save frame match screen black arena '
         'tron ring rope referee count timer clock score input pad button focus cursor page list row column header footer').split()
FAIL = []
NAIVE = '--naive' in sys.argv
PRE = '--pre' in sys.argv
DATA = {0x836F2D88, 0x8376AAF0}          # planted data globals: no function of the index
if NAIVE:
    A.PLANT = 'naive'
if '--oldwords' in sys.argv:         # the module as it was before ANSWERWORDS: no report terms, no tie-in beyond UNREAD
    A.R.report_of = lambda lines: ''
    A.G.T.tie = lambda group, leads: None
    A.G.T.named = lambda d, text: False


def row(note, fn, claim, mark='C', ev=''):
    return {'file': 'claims/x.json', 'note': 'docs/research/s999/%s.md' % note, 'function': fn, 'address': fn, 'mark': mark, 'claim': claim, 'evidence': ev, 'offset': 0}


def filler():
    rnd = random.Random(7)
    out = []
    for i in range(300):
        ws = [rnd.choice(VOCAB) for _ in range(14)]
        out.append(row('FILL%d' % i, '0x83%06X' % (0x100000 + i * 16), 'the %s reads the %s because the %s keeps %s' % tuple(ws[:4]) + ' ' + ' '.join(ws[4:])))
    return out


def planted_funcs(rows, notes):
    """the function starts of the planted library: every row's function, every note's sub_ keys (the data globals never)"""
    f = set()
    for r in rows:
        try:
            f.add(int(str(r.get('function')), 16))
        except ValueError:
            pass
    for n in notes:
        f |= {int(k[4:], 16) for k in n.get('keys', ()) if k.startswith('sub_')}
    return f - DATA


def run(symptom, rows, notes=(), env=None, sections=(), leads=None):
    old = os.environ.get(qholdout.ENV)
    if env is not None:
        os.environ[qholdout.ENV] = env
    try:
        qclaimview.set_rows(rows)
        kept = qclaimview.all_rows()
        notes = [n for n in notes if qholdout.stem_of(n['where']) not in qholdout.stems()]
        if PRE:
            return A.analyse(symptom, kept, list(notes), list(sections))
        return A.analyse(symptom, kept, list(notes), list(sections), funcs=planted_funcs(kept, notes), leads=leads)
    finally:
        qclaimview.set_rows(None)
        if old is None:
            os.environ.pop(qholdout.ENV, None)
        else:
            os.environ[qholdout.ENV] = old


def check(name, ok, detail=''):
    print('%s  %s%s' % ('ok  ' if ok else 'FAIL', name, '   ' + str(detail) if detail and not ok else ''))
    if not ok:
        FAIL.append(name)


GLARE = row('PLANTGLARE', '0x83001234', 'sub_83001234 never advances the lens glare star rotation angle between frames, so the streaks of a bright stage light keep one '
            'fixed angle; the game turns the star every frame (cause of the fixed streak angle, ours: `glare_star.h`)')
SYM_A = 'the lens glare star streaks on bright stage lights stay at one fixed angle all match; in the original game the star turns from frame to frame.'
GENERIC_ROW = row('PLANTMUTE', '0x8300AAAA', 'sub_8300AAAA: in a match the replay screen goes black because the mic channel mixer is muted by the pause overlay')
SYM_C = 'during a match the arena screen stays black.'


def write_note(d, stem, title_extra, report, answer, first=''):
    p = os.path.join(d, stem + '.md')
    with open(p, 'w', encoding='utf-8') as f:
        f.write((first + '\n\n' if first else '') + '# %s: %s (settle probe)\n\nReport: %s\n\n## Answer\n\n%s\n' % (stem, title_extra, report, answer))
    return p


def twins_qanswer2(base):
    # M: two rows name the same data global (and different functions): the old rule agreed on the global
    glob_a = row('PLANTGA', '0x83008001', 'sub_83008001 never advances the lens glare star angle word at 0x836F2D88, so the streaks keep one fixed angle')
    glob_b = row('PLANTGB', '0x83008002', 'sub_83008002 also leaves the lens glare star streak angle at 0x836F2D88 alone, so the angle stays fixed')
    r = run(SYM_A, base + [glob_a, glob_b])
    check('M two rows on one data global, two functions -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
    glob_c = row('PLANTGC', '0x83008001', 'sub_83008001: the lens glare star streak angle never advances at 0x836F2D88, so one fixed angle is kept')
    r = run(SYM_A, base + [glob_a, glob_c])
    check('M2 two rows on one FUNCTION still agree -> LODGED', r['verdict'] == 'LODGED', (r['verdict'], r['why']))
    # N / O: real note files through note_cands
    d = tempfile.mkdtemp(prefix='qanswer_st_')
    try:
        rep = 'the lens glare star streaks on bright stage lights stay at one fixed angle all match; in the original game the star turns.'
        nb = write_note(d, 'PLANTRIGHT', 'why the glare star streaks stay at one angle', rep,
                        '**[C] The code did the right thing: no bug.** The lens glare star streaks on bright stage lights keep one fixed angle because the game keeps them too (sub_83001234).')
        r = run(SYM_A, base, A.note_cands([nb]))
        check('N a "the code did the right thing" note -> NOT A BUG, never LODGED', r['verdict'] == 'NOT A BUG', (r['verdict'], r['why']))
        r = run(SYM_A, base + [GLARE], A.note_cands([nb]))
        check('N2 the same note beside a cause row on its function -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
        old = write_note(d, 'PLANTOLDNOTE', 'glare star angle', rep, '**[C] The streak angle is a stored word, never advanced: the lens glare star keeps one fixed angle (sub_83002001).** cause: `old_file.h`')
        new = write_note(d, 'PLANTNEWNOTE', 'glare star angle again', rep,
                         '**[C] PLANTOLDNOTE is wrong: the lens glare star turns by the object word +708, which our streak pass never reads, so the streaks stay at one fixed angle (sub_83002002).**')
        dropped = {}
        notes = A.note_cands([old, new], dropped=dropped)
        r = run(SYM_A, base, notes)
        check('O1 a note that corrects another: the corrected one is dropped, the later one is the answer',
              'PLANTOLDNOTE' in dropped and r['verdict'] == 'LODGED' and all('PLANTNEWNOTE' in c['where'] for c in r['top']), (dropped, r['verdict'], [c['where'] for c in r['top']]))
        wd = write_note(d, 'PLANTWD', 'glare star angle', rep, '**[C] The lens glare star keeps one fixed angle because the angle word is never advanced (sub_83002003).**',
                        first='WITHDRAWN 2026-11-24: see docs\\systems\\post_effects.md')
        dropped = {}
        r = run(SYM_A, base, A.note_cands([wd], dropped=dropped))
        check('O2 a WITHDRAWN note is dropped, never the answer', 'PLANTWD' in dropped and r['verdict'] != 'LODGED', (dropped, r['verdict']))
        dropped = {}
        os.environ[qholdout.ENV] = 'PLANTNEWNOTE'
        try:
            A.note_cands([old, new], dropped=dropped)
        finally:
            os.environ.pop(qholdout.ENV, None)
        check('O3 the correcting note held out: the corrected note is not dropped', not dropped, dropped)
        # P: the gamediff tie-in
        rule = row('PLANTRULE', '0x83001300', 'sub_83001300: each glare streak\'s angle is its line base angle plus S+200 plus object fields +708 and +292, so the star '
                   'keeps a fixed angle unless S+200 changes')
        lead = ('Lead (not probed): UNREAD plant::Build vs sub_83001000 [shaders, rank 1]: g:8392DD88+200 is read by the game (read by sub_83001300), '
                'never by plant::Build or its callees (shares 19 fields; q gamediff).')
        far = lead.replace('sub_83001300', 'sub_83009999').replace('vs sub_83001000', 'vs sub_83009998')
        off = lead.replace('+200', '+300')
        lp = {}
        for nm, txt in (('hit', lead), ('far', far), ('off', off)):
            lp[nm] = os.path.join(d, nm + '.txt')
            with open(lp[nm], 'w', encoding='utf-8') as f:
                f.write(txt + '\n')
        rows = base + [rule]
        r = run(SYM_A, rows)
        check('P0 the rule row alone is only PARTIAL (one candidate, not strong)', r['verdict'] == 'PARTIAL', (r['verdict'], r['why']))
        r = run(SYM_A, rows, leads=A.G.load_leads(lp['hit']))
        check('P1 rule row + UNREAD lead on its function and offset -> LODGED (game rule + UNREAD)',
              r['verdict'] == 'LODGED' and r.get('basis') == 'game rule + UNREAD' and bool(r['unread']['leads']), (r['verdict'], r.get('basis'), r['why']))
        r = run(SYM_A, rows, leads=A.G.load_leads(lp['far']))
        check('P2 an UNREAD lead on another game unit -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
        r = run(SYM_A, rows, leads=A.G.load_leads(lp['off']))
        check('P3 an UNREAD lead on the same function, another field -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
        r = run('the lens glare star streaks on bright stage lights stay at one fixed angle all match.', rows, leads=A.G.load_leads(lp['hit']))
        check('P4 a symptom that does not name the game -> no tie-in', r.get('basis') != 'game rule + UNREAD', (r['verdict'], r.get('basis')))
        # P5 / P6 (S111 2026-11-29, STRUCTWIDE's batch): a best note naming NO game function reaches the rule row outside its group only when the
        # lead's field is in the best's own text (GLAREROT names S+200); otherwise a weak qualifying row lodged through a shared field
        n5 = write_note(d, 'PLANTGLARE5', 'the lens glare star keeps one fixed angle all match in the original game', rep,
                        '**[C] The lens glare star streaks keep one fixed angle all match: the streak angle adds S+200, which turns in the original game every frame.**')
        n6 = write_note(d, 'PLANTGLARE6', 'the lens glare star keeps one fixed angle all match in the original game', rep,
                        '**[C] The lens glare star streaks keep one fixed angle all match: the streak angle adds the star word, which turns in the original game every frame.**')
        r5 = run(SYM_A, rows, A.note_cands([n5]), leads=A.G.load_leads(lp['hit']))
        r6 = run(SYM_A, rows, A.note_cands([n6]), leads=A.G.load_leads(lp['hit']))
        b5, b6 = (r5.get('cands') or [{}])[0], (r6.get('cands') or [{}])[0]
        check('P5 a function-less best note that names the lead\'s field -> LODGED (game rule + UNREAD)',
              'PLANTGLARE5' in b5.get('where', '') and r5['verdict'] == 'LODGED' and r5.get('basis') == 'game rule + UNREAD', (b5.get('where'), r5['verdict'], r5.get('basis'), r5['why']))
        check('P6 the same best note without the field -> no tie-in through the wider search',
              'PLANTGLARE6' in b6.get('where', '') and r6.get('basis') != 'game rule + UNREAD', (b6.get('where'), r6['verdict'], r6.get('basis'), r6['why']))
    finally:
        import shutil
        shutil.rmtree(d, ignore_errors=True)


def twins_answer14(base):
    """ANSWER14: (Q) the best holds none of a DISTINCTIVE symptom word -> not LODGED; (R) a note's words spread over a long answer -> not LODGED (one passage)"""
    ga = row('PLANTGA', '0x83008001', 'sub_83008001 never advances the lens glare star angle word, so the streaks keep one fixed angle')
    gc = row('PLANTGC', '0x83008001', 'sub_83008001: the lens glare star streak angle never advances, so one fixed angle is kept')
    zebra = row('PLANTZ', '0x83008777', 'the zebra pattern table is read once at boot', mark='C')
    r = run(SYM_A, base + [ga, gc, zebra])
    check('Q0 two agreeing rows, symptom without the rare word -> LODGED', r['verdict'] == 'LODGED', (r['verdict'], r['why']))
    r = run(SYM_A + ' The zebra shows too.', base + [ga, gc, zebra])
    check('Q the best holds none of the symptom\'s distinctive word (zebra) -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
    pad = ['the owner keeps its table for the next record' for _ in range(12)]
    lines = ['# PLANTSCATTER: a note about something else', 'Report: the pass order.', ''] + ['[C] the lens glare on bright stage lights is wrong because the owner is late'] + pad + \
            ['the star streaks are wrong because the table is short'] + pad + ['one fixed angle is never set, all match'] + pad + \
            ['in the original game the star turns from frame to frame']
    scat = {'kind': 'note', 'where': 'docs\\research\\s999\\PLANTSCATTER.md', 'line': '[C] the lens glare is wrong', 'fn': '', 'text': '\n'.join(lines),
            'keys': A.keys_of('sub_83001111', ['plantscatter']), 'cause': True, 'markC': True}
    r = run(SYM_A, base, [scat])
    check('R a note whose words are spread over a long answer (no one passage) -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))


def twins_strong(base):
    """ANSWER STRONG: a LONE candidate is strong only on real weight (S1 mass, S2 solid matches); two candidates agree only when the PASSAGES name the function (S3)"""
    def lone(words, fillers=0, compound=''):
        pad = [row('PADW%d' % i, '0x83%06X' % (0x700000 + i * 16), 'the %s keeps the owner' % ' '.join(words)) for i in range(fillers)]
        cause = row('PLANTSTR', '0x83007001', 'sub_83007001 never reads the %s, so the slot stays empty (cause)' % ' '.join(w + compound for w in words))
        return run('the %s are wrong in the original game.' % ' '.join(words), base + pad + [cause])
    r = lone(['quartz', 'zinc', 'amber', 'cobalt'], fillers=12)
    check('S1 four common words (df 13 each, idf mass ~13) fully covered by one row -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
    r = lone(['quartz', 'zinc', 'amber', 'cobalt'])
    check('S1b the same four words rare (idf mass ~22) -> LODGED', r['verdict'] == 'LODGED', (r['verdict'], r['why']))
    r = lone(['garnet', 'pewter', 'indigo', 'sorrel'], compound='ish')
    check('S2 every term only a compound / inflection match (garnetish for garnet) -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
    r = lone(['garnet', 'pewter', 'indigo', 'sorrel'])
    check('S2b the same terms as whole words -> LODGED', r['verdict'] == 'LODGED', (r['verdict'], r['why']))
    sym = SYM_A + ' It flickers.'
    pad = ['the owner keeps its table for the next record' for _ in range(14)]

    def long_note(stem, fn_line_at):
        lines = ['[C] the lens glare star angle word is never advanced, so every streak of a bright stage light keeps one fixed angle, the original game turns it']
        lines += pad
        fn = '[C] see sub_83009001 and `plant_glare.h`'
        lines.insert(fn_line_at, fn)
        text = '# %s: glare\nReport: x\n%s' % (stem, '\n'.join(lines))
        return {'kind': 'note', 'where': 'docs\\research\\s999\\%s.md' % stem, 'line': lines[0], 'fn': '', 'text': text,
                'keys': A.keys_of('sub_83009001 `plant_glare.h`', [stem.lower()]), 'cause': True, 'markC': True}
    here = {'kind': 'note', 'where': 'docs\\research\\s999\\PLANTHERE.md', 'line': 'x', 'fn': '', 'cause': True, 'markC': True,
            'text': '# PLANTHERE: glare\nReport: x\n[C] the lens glare star angle never advances (sub_83009001), the streaks of a bright stage light keep one fixed angle',
            'keys': A.keys_of('sub_83009001', ['planthere'])}
    far = long_note('PLANTFAR', 15)
    r = run(sym, base, [here, far])
    check('S3 two notes share a function, but only one names it in the passage that scored -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
    near = long_note('PLANTNEAR', 1)
    r = run(sym, base, [here, near])
    check('S3b both passages name the function -> LODGED', r['verdict'] == 'LODGED', (r['verdict'], r['why']))


def main():
    if '--batch' in sys.argv:
        import qanswer_batch
        return qanswer_batch.main([a for a in sys.argv[1:] if a != '--batch'])
    base = filler()
    rows = base + [GLARE, GENERIC_ROW]
    r = run(SYM_A, rows)
    check('A planted [C] claim -> LODGED', r['verdict'] == 'LODGED' and 'PLANTGLARE' in r['top'][0]['where'], (r['verdict'], r['why']))
    r = run(SYM_A, rows, env='PLANTGLARE')
    check('B the same, note held out (WWE_QROUTE_EXCLUDE) -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
    r = run(SYM_C, rows)
    check('C only generic words (black, screen, match) shared -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))

    note = {'kind': 'note', 'where': 'docs\\research\\s999\\PLANTNOTE.md', 'line': '[C] the glare star is drawn from a frozen angle word.', 'fn': '',
            'text': '# PLANTNOTE: why the glare star streaks stay at one angle\nReport: the lens glare star streaks on bright stage lights stay at one fixed angle; '
                    'in the original game the star turns.\n[C] the glare star angle word is never advanced, so every streak keeps one fixed angle (`glare_star.h`, sub_83001234)',
            'keys': A.keys_of('`glare_star.h` sub_83001234', ['plantnote']), 'cause': True, 'markC': True}
    r = run(SYM_A, base + [GLARE], [note])
    check('D1 settle note + agreeing claim -> LODGED', r['verdict'] == 'LODGED' and len(r['top']) >= 1, (r['verdict'], r['why']))
    r = run(SYM_A, base, [note], env='PLANTNOTE')
    check('D2 the note held out, no claim -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))

    other = row('PLANTSPIN', '0x83009999', 'sub_83009999 never advances the glare star angle between frames either, so the lens streaks of a bright stage light keep one '
                'fixed angle: the cause is the lens spin word, not the draw (ours: `lens_spin.cpp`)')
    twin = dict(note, keys=A.keys_of('`other_file.h` sub_83007777', ['plantother']), where='docs\\research\\s999\\PLANTOTHER.md')
    r = run(SYM_A, base + [other], [twin])
    check('E two [C] causes in different areas, alike -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))

    lrow = row('PLANTL', '0x83005555', 'sub_83005555 the lens glare star streaks on bright stage lights stay at one fixed angle all match in the original game', mark='L')
    r = run(SYM_A, base + [lrow])
    check('F an [L] row with every word -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))

    # a systems page whose bullets are long paragraphs from different notes: each bullet holds two or three of the symptom's words, so a
    # window of three LINES covers the whole symptom (c 1.00, STRONG) from three unrelated facts (S111 QANSWER review: docs\systems\arena_look.md,
    # three 1000-char bullets of DESKROAD / CARBIND / CAATRON_ROH answered "the truss logo shows in the editor, not in an entrance")
    pad = ' the record holds the value the manager keeps for its owner' * 14
    page = '\n'.join(['## A page of three notes',
                      '- **[C] the lens glare pass is never sorted** because the owner of the pass is late (`one_file.h`, sub_83000010).' + pad,
                      '- **[C] the star streak count is wrong** because the table is short (`two_file.h`, sub_83000020).' + pad,
                      '- **[C] the stage light holds a fixed angle** because the word is never advanced (`three_file.h`, sub_83000030).' + pad])
    sec = {'kind': 'section', 'where': 'docs\\systems\\planted.md:1', 'heading': 'A page of three notes', 'text': page, 'fn': '', 'keys': A.keys_of(page)}
    r = run(SYM_A, base, sections=[sec])
    check('I three long bullets of three notes in one window -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
    check('J stop words are dropped after the stem too (this, does)', A.terms_of('this does it') == [], A.terms_of('this does it'))
    # a section's agreement keys are its window's: a file named elsewhere in the section (outside the window that scored) does not make the
    # section agree with a claim row of another cause that names the same file
    page = '\n'.join(['## Another page',
                      '- **[C] the lens glare star is drawn late** because its pass is sorted after the post.',
                      '-' + pad,
                      '- the owner of the pass: `glare_star.h`.'])
    sec = {'kind': 'section', 'where': 'docs\\systems\\planted2.md:1', 'heading': 'Another page', 'text': page, 'fn': '', 'keys': A.keys_of(page)}
    krow = row('PLANTK', '0x83004444', 'sub_83004444: the lens streak is fixed because the table is never refreshed (ours: `glare_star.h`)')
    r = run(SYM_A, base + [krow], sections=[sec])
    check('K a section agrees only by the keys of its own window -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
    # Rule 4: two terms never print LODGED, even when the symptom has only two specific terms and two agreeing [C] rows hold both
    two = [row('PLANTTWO', '0x83006666', 'sub_83006666 never sorts the lens glare pass, so it draws late'),
           row('PLANTTWO', '0x83006666', 'sub_83006666: the lens glare owner is wrong because the pass is queued twice')]
    r = run('the lens glare is wrong in a match', base + two)
    check('L two specific terms, two agreeing [C] rows -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
    twins_qanswer2(base)
    twins_answer14(base)
    twins_strong(base)
    import qanswer_words_selftest      # ANSWERWORDS: the report words (W1-W4) and the tie-in classes (T1-T4)
    qanswer_words_selftest.twins(sys.modules[__name__], base)
    # the terms themselves: generic words never count, `plate` is found in `nameplate`, `tron` in `minitron`
    check('G terms: generic words dropped', A.terms_of('the black screen in a match') == [], A.terms_of('the black screen in a match'))
    ts = {'nameplate', 'minitron'}
    check('H compound: plate in nameplate, tron in minitron', A.has('plate', ts, list(ts)) and A.has('tron', ts, list(ts)) and not A.has('star', {'start'}, ['start']))
    print('selftest: %d failed' % len(FAIL))
    return 1 if FAIL else 0


if __name__ == '__main__':
    sys.exit(main())
