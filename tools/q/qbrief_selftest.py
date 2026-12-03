"""Selftest of q brief (S111 QBRIEF, lean since BRIEFLEAN): planted text, one lead of each kept kind -> the expected calls (fake runner, nothing is run),
the budget cut, the twin (the same text twice gives the same plan and pack), the removed leads staying removed, the pack's time and its unique file name.
`--coverage [NOTE ...]` = the pack-coverage guard (tools/q/qbrief_coverage.py)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qbrief  # noqa: E402
_REAL_NAMES = getattr(qbrief, 'screen_names', None)
qbrief.screen_names = lambda: []                                       # S111 BRIEFSCREEN: no real screen list in this selftest (screen_cases plants one)

PLANTED = (
    'The box 50123 shows at frame 1349; state machine sub_82801234 dispatches to sub_8291FCA0 and reads 0x8301ABCD.\n'
    'Field +0x6C@sub_8291F0E8 and g:0x82FF1000+0x20 are stored. See `StageSlotVis` and DrawThing() in src; P+0x80394 is read.\n'
    'Mirror out\\bench\\userdata_x, log out\\build\\logs\\wwe2k14_011.log, report out\\r\\rep.zip, asset ring_logo.pac, odd path out\\x\\y.\n'
    'The save keeps failing; the save and the title are broken. Also 0x12345678 and 12 other things.\n')


def calls(text):
    L, unc = qbrief.extract(text)
    return L, unc, [' '.join(a[3:] if a[2].endswith('q.py') else a[2:]) for _, a in qbrief.plan(L)]


def main():
    if '--coverage' in sys.argv[1:]:        # S111 BRIEFSCREEN: the pack-coverage guard (tools/q/qbrief_coverage.py); the real screen list
        import qbrief_coverage
        if _REAL_NAMES:
            qbrief.screen_names = _REAL_NAMES
        return qbrief_coverage.run([a for a in sys.argv[1:] if a != '--coverage'] or qbrief_coverage.DEFAULT, qbrief)
    fails = []

    def check(name, ok, info=''):
        if not ok:
            fails.append(name)
            print('FAIL %s %s' % (name, info))
    L, unc, cs = calls(PLANTED)
    for want in ('decomp sub_82801234', 'decomp sub_8291FCA0', 'msgbox --where 50123', 'tools\\bench\\run_read.py out\\build\\logs\\wwe2k14_011.log',
                 'tools\\report\\intake.py out\\r\\rep.zip', 'fact save', 'fact title', 'qclaimview.py leads sub_82801234'):
        check('call ' + want, any(want in c for c in cs), cs)
    check('1349 not a message id', L['msg'] == ['50123'], L['msg'])
    check('unclassified', 'out\\x\\y' in unc, unc)
    # BRIEFLEAN: the removed leads stay removed (no look / field / consumers / when / tables / save / find / ours text / route / chain / gamediff / site call)
    gone = ('look', 'field', 'consumers', 'when', 'tables', 'save', 'find', 'ours', 'route', 'chain', 'preread', 'gamediff', 'q.py words')
    bad = [c for c in cs if c.split()[0] in gone or any(g in c for g in ('qbrief_chain', 'qbrief_gamediff'))]
    check('removed leads are not planned', not bad, bad)
    # the pack, with a fake runner: header, section heads, the budget cut
    ran = []

    def fake(argv, timeout=None):
        ran.append(argv)
        return 0, '\n'.join('line %d' % i for i in range(300))
    pack, L2, u2, P = qbrief.build(PLANTED, runner=fake, budget=300)
    check('ran every call', len(ran) == len(P) > 5, (len(ran), len(P)))
    first = pack.splitlines()[0]
    check('first line', first.startswith('leads found: ') and 'out\\x\\y' in first.split('not classified:')[1], first)
    check('section heads carry the call', '## `py -I tools\\q\\q.py decomp sub_82801234`' in pack)
    check('budget cut says the call', '... cut ' in pack and 'the rest: py -I tools\\q\\q.py' in pack)
    check('budget holds', pack.count('\n') <= 300 + 3 * len(P) + 5, pack.count('\n'))
    check('rank: a fact (rank 4) is not shown when the budget is short', '(budget spent, not shown; run: ' in pack and
          '## fact ' in pack, pack[:200])
    pack2, *_ = qbrief.build(PLANTED, runner=fake, budget=300)
    check('twin: same text, same pack', pack == pack2)
    # the section cap
    pack, _, _, P = qbrief.build(PLANTED, runner=lambda a, t=None: (0, '\n'.join('row %d' % k for k in range(300))), budget=100000)
    cap = qbrief.SECTION_CAP
    check('cap: the cut says the exact call for the rest', '... cut %d of 300 lines (section cap %d); the rest: py -I tools\\q\\q.py ' % (300 - cap, cap) in pack, pack[:400])
    check('cap: no section holds more than the cap', max(len(s.splitlines()) for s in pack.split('\n## ')[1:]) <= cap + 3)
    # the default pack file name carries a hash of the FULL text: two questions with the same first words never share a file
    a, b = qbrief.slug_of('which class takes mouse input on the lobby page', False, 'which class takes mouse input on the lobby page A'), \
        qbrief.slug_of('which class takes mouse input on the lobby page', False, 'which class takes mouse input on the lobby page B')
    check('slug: same first words, different text -> different file', a != b and a.startswith('which_class_takes_mouse_input_on_'), (a, b))
    check('slug: same text -> same file', qbrief.slug_of('x y', False, 'x y z') == qbrief.slug_of('x y', False, 'x y z'))
    qbrief2_cases(check)
    screen_cases(check)
    settled_cases(check)
    look_cases(check)
    size_cases(check)
    timing_cases(check)
    levers_cases(check)
    print('qbrief selftest: %s' % ('FAIL %d' % len(fails) if fails else 'ok'))
    return 1 if fails else 0


SEQ = ('Open 1: are sequences 80 and 81 dead? q consumers --stores 48 --hit 80,81 over the register-valued stores; sub_82C3A298 callers, q seqids. '
       'Open 28: does a MATCH RULES B send Frame back to Observer: q when sub_82B19660, its callers\' callers. Also q consumers --stores per byte, '
       'and (q consumers --stores), and q consumers --field from the manager ctor (box 0x839294BC, vtable 0x82047548).')
MISC = ('Open 23: slot 28 sub_8291FE68 has no caller. Text 1319 and text ids 1327 / 1311 / 1309 name the rows; the unlock sub_82B11980 and sub_82B1A8A0 '
        'read them. Not a text id: the frame 1349 or the value 5000.')


def qbrief_where_pick():
    import qbrief_where as QW
    P = [('drop sites', ['x'])]
    res = {0: (0, 'src/f.cpp:10  Fn  [counter:holes]\nsrc/f.cpp:30  Fn  [substitute:black]\nsrc/f.cpp:40  Fn  [counter:kept]\n')}
    top = QW.top_ours(P, res)
    return [s.replace('src/', '') for s in top[2]] if top else None


def levers_cases(check):
    """S112 levers 1 + 3: "where to look" ranks a place named by two sections above one named by one; an erroring section is not read; the top game
    functions the text did not name get a q branches call, and nothing else does"""
    DROP = ('src/scene_live/x.h:10  ReadThing  [report:Mark]\n'
            '    game 0x82111110 (in 0x82111100) thing_draw unit 1 r: x\n'
            '    game 0x82111114 (in 0x82111100) thing_draw unit 1 r: x\n'
            'src/renderer_scene/y.cpp:20  Other  [counter:c]\n'
            '    game 0x82222200 other_fn unit 2 r: y\n')
    GATES = 'sub_82333300+28  -  [pred] G+56: sub_82999990() == 0\nsub_82111100+10  -  [pred] G+0\n'
    ran = []

    def fake(argv, timeout=None):
        ran.append(argv)
        if 'drops' in argv:
            return 0, DROP
        if 'gates' in argv:
            return 0, GATES
        if 'create' in argv:
            return 1, 'no index yet: py -I tools\\q\\qx.py --build (every caller of sub_82777770)'
        return 0, 'x'
    text = 'In a ladder match the weapons are not drawn and too small; see sub_82333300'
    pack, L, _, P = qbrief.build(text, runner=fake, budget=2000)
    body = pack.splitlines()
    w = [ln for ln in body[body.index(next(ln for ln in body if ln.startswith('## where to look'))) + 1:] if ln.strip()][:6]
    check('levers: our site ranks first (lever 5: visual faults are ours)', w and 'src/scene_live/x.h ReadThing (line 10)' in w[0], w)
    gw = [x for x in w if ' game ' in x]
    check('levers: among the game\'s places, the one two sections name ranks first', gw and 'sub_82111100 thing_draw' in gw[0] and 'drop sites' in gw[0]
          and 'settings gates' in gw[0], gw)
    ch = [a for a in ran if len(a) > 2 and a[2].endswith('qbrief_ourschain.py')]
    check('levers: our top site gets its decision chain, from its report row', len(ch) == 1 and ch[0][3:] == ['--fn', 'ReadThing', '--site', 'src/scene_live/x.h:10'], ch)
    check('levers: and q ours covers of its file', any(a[3:6] == ['ours', 'covers', 'src/scene_live/x.h'] for a in ran if len(a) > 5), [a[3:6] for a in ran])
    # a feature request (no symptom cue): the game's places first and no chain of ours
    ran.clear()
    pack, L, _, P = qbrief.build('add mouse support to the ladder match rules page; see sub_82333300', runner=fake, budget=2000)
    body = pack.splitlines()
    hd = next((k for k, ln in enumerate(body) if ln.startswith('## where to look')), None)
    w2 = [ln for ln in body[hd + 1:] if ln.strip()][:3] if hd is not None else []
    check('feature: no bug cue -> the game\'s places first', not qbrief.QW.is_bug(L) and (not w2 or ' game ' in w2[0]), w2)
    check('feature: no chain of ours', not any(len(a) > 2 and a[2].endswith('qbrief_ourschain.py') for a in ran), [a[2:4] for a in ran])
    sel = qbrief_where_pick()
    check('levers: the chain starts at a substitute / report row before a counter row', sel == ['f.cpp:30', 'f.cpp:10'], sel)
    check('levers: an erroring section names nothing', not any('sub_82777770' in x for x in w), w)
    br = [a for a in ran if len(a) > 3 and a[3] == 'branches']
    got = [a[4] for a in br]
    check('levers: q branches for the top game functions, not the text\'s own sub_X', 'sub_82111100' in got and 'sub_82333300' not in got
          and len(got) <= 3 and '## `py -I tools\\q\\q.py branches sub_82111100`' in pack, got)
    check('levers: an error line\'s function gets no branches call', 'sub_82777770' not in got, got)
    # S112 STAGEBLACK: the first timed fresh report said "show as completely black" and got no drop sites
    for t in ('all of the screens on the stage show as completely black', 'the side screens are totally black'):
        check('not drawn: %r' % t, bool(qbrief.RE_NOTDRAWN.search(t)))
    cs2 = calls('the star draws in front of the wrestlers in cutscenes')[2]
    check('order: a cutscene / entrance report also runs the entrance scene (CUTFRONT)', any('draworder --scene entrance' in c for c in cs2)
          and any(c.startswith('draworder --flag') for c in cs2), cs2)
    check('order twin: a match report runs the default scene only', not any('--scene entrance' in c for c in calls('the star draws in front of the wrestlers in matches')[2]))
    check('size: a plural place word (CUTFLASHPOS "appearing in the wrong positions")', bool(qbrief.RE_SIZE.search('camera flashes are appearing in the wrong positions')))
    check('not drawn twin: a black attire is not a substitute', not qbrief.RE_NOTDRAWN.search('his attire is completely blackened leather'))


def where_cases(check, QL):
    """S111 QMISS8: a quoted `--where "a b"` is one argument (the second word was taken as another target: `one target only`); the twin without quotes still ends at its first word"""
    got = QL.commands('Run q look sub_82BC15C0 --where "stw r1" then q look vt:0x8206A1B8 --where \'ctors; none (x)\' --depth 2 and q look sub_82BC15C0 --where stw.', [])
    check('where: a double-quoted regex with a space is one argument', ['look', 'sub_82BC15C0', '--where', 'stw r1'] in got, got)
    check('where: a single-quoted regex with ; and () is one argument, the option after it kept',
          ['look', 'vt:0x8206A1B8', '--where', 'ctors; none (x)', '--depth', '2'] in got, got)
    check('where twin: an unquoted one-word regex is unchanged', ['look', 'sub_82BC15C0', '--where', 'stw'] in got, got)


def qbrief2_cases(check):
    import subprocess
    import time
    import qbrief_leads
    where_cases(check, qbrief_leads)
    # a quoted q command runs as given; prose after the arguments and a dangling option are cut
    L, unc, cs = calls(SEQ)
    for want in ('consumers --stores 48 --hit 80,81', 'when sub_82B19660', 'seqids'):
        check('quoted command: ' + want, any(c.endswith('q.py ' + want) or c.endswith(want) for c in cs), cs)
    check('quoted command: a dangling option / prose is not run', not any('per' in c.split() or c.endswith('--stores') or '--field from' in c for c in cs
                                                                         if not c.startswith(('fact ', 'tools\\q\\qsettled.py'))), cs)
    check('quoted command: no bare consumers', not any(c.endswith('consumers') for c in cs), cs)
    check('quoted command: the stores call is run once', sum(c.endswith('consumers --stores 48 --hit 80,81') for c in cs) == 1, cs)
    # a quoted command with an option that is not a known read-only one (a rebuild, a write, a cache bypass) is not run, and is listed as not classified
    _, u4, c4 = calls('Run q field 1904 --rebuild then q fact --rebuild; q decomp sub_82B11980 --no-cache; q gstate --rebuild x; '
                      'q struct 0x839294BC --out x1.txt; q field 1904 --writes --values; q vtable --of sub_82B11980')
    check('quoted command: a write / rebuild option is never run', not any(t in c for c in c4 for t in ('--rebuild', '--no-cache', '--out')), c4)
    check('quoted command: the refused ones are named', sum(u.startswith('`q ') and 'not a read-only option' in u for u in u4) == 5, u4)
    check('quoted command: read-only options pass', any(c.endswith('field 1904 --writes --values') for c in c4)
          and any(c.endswith('vtable --of sub_82B11980') for c in c4), c4)
    check('decomp of every named function', all(any(c.endswith('decomp ' + s) for c in cs) for s in ('sub_82C3A298', 'sub_82B19660')), cs)
    check('vtable --dump', any(c.endswith('vtable --dump 0x82047548 32') for c in cs), cs)
    L, unc, cs = calls(MISC)
    check('text ids', L['text'] == ['1319', '1327', '1311', '1309'], L['text'])
    check('text ids: one q text call', any(c.endswith('text 1319 1327 1311 1309') for c in cs), cs)
    check('when: no `has no caller` lead any more', not any(c.split()[0] == 'when' for c in cs), cs)
    # a pack is always written; each call has its own cap
    texts = []

    def fake(argv, timeout=None):
        if 'decomp' in argv:
            return 124, 'TIMEOUT after 5 s'
        return 0, 'ok line'
    pack, _, _, P = qbrief.build(MISC, runner=fake, budget=400, progress=texts.append)
    check('a timed-out call is listed as skipped with its exact command', '(skipped: TIMEOUT after 5 s; run it alone: py -I tools\\q\\q.py decomp sub_82B11980)' in pack, pack[:400])
    check('the other calls are still in the pack', '## `py -I tools\\q\\q.py text 1319 1327 1311 1309`   (exit 0, 1 lines)' in pack, pack[:400])
    check('the pack is written after every call (+1 for the empty start)', len(texts) == len(P) + 1, (len(texts), len(P)))
    check('an unfinished pack names the calls not run', '(not finished; run: py -I tools\\q\\q.py' in texts[0] and 'not finished yet' in texts[0], texts[0][:300])
    check('a pack with every call done has no "not finished"', 'not finished' not in pack)
    # an empty answer with a non-zero exit is shown as it is, never asked again (exit 15 = a process killed by q's watchdog)
    tries = []

    def flaky(argv, timeout=None):
        tries.append(argv)
        return (15, '') if len(tries) % 2 == 1 else (0, 'real answer')
    pack, _, _, P = qbrief.build('the box sub_82B11980', runner=flaky, workers=1)
    check('empty + non-zero exit is shown, not asked again', len(tries) == len(P) and '(exit 15, 0 lines)' in pack, (len(tries), len(P), pack[:300]))
    # the pack's own time: every call ends before q's watchdog (qtimeout.DEADLINE less qbrief.MARGIN)
    import psutil
    import qtimeout
    sleeper = 'import time; time.sleep(30)'

    def slow(argv, timeout=None):
        return qbrief.real_runner(['py', '-c', sleeper], timeout)
    t0 = time.time()
    pack, _, _, P = qbrief.build(MISC, runner=slow, workers=2, deadline=time.time() + 3)
    dt = time.time() - t0
    check('pack time: the brief ends at its deadline, not after its calls', dt < 15, dt)
    check('pack time: every call listed with its command', pack.count('run it alone: py -I tools\\q\\') == len(P) and 'not finished' not in pack, pack[:600])
    check('pack time: a call not started says so', "not started: the pack's time was up" in pack, pack[:600])
    check('pack time: a running call is cut at the deadline', "TIMEOUT after 2 s (the pack's time" in pack or "TIMEOUT after 3 s (the pack's time" in pack, pack[:600])
    saved = qtimeout.DEADLINE
    try:
        qtimeout.DEADLINE = time.time() + qbrief.MARGIN + 3      # as q.py's watchdog sets it (qtimeout.start_watchdog)
        t0 = time.time()
        pack, _, _, P = qbrief.build(MISC, runner=slow, workers=2)
        check('pack time: taken from q\'s watchdog when no deadline is given', time.time() - t0 < 15 and "the pack's time" in pack, (time.time() - t0, pack[:300]))
    finally:
        qtimeout.DEADLINE = saved
    w = qtimeout.start_watchdog(10 ** 6)                         # fires in 11 days: the selftest ends long before
    check('qtimeout.start_watchdog records when it fires', w is not None and qtimeout.DEADLINE and abs(qtimeout.DEADLINE - time.time() - 10 ** 6) < 5, qtimeout.DEADLINE)
    qtimeout.DEADLINE = saved
    # the real runner: a call over its cap is killed WITH its children and answers 124 in time; a process outside the call's tree is never touched
    pidf = os.path.join(os.environ.get('TEMP', '.'), 'qbrief_gc_%d.pid' % os.getpid())
    child = ('import subprocess, sys, time; g = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(25)"]); '
             'open(%r, "w").write(str(g.pid)); time.sleep(25)' % pidf)
    sib = subprocess.Popen([sys.executable, '-c', 'import time; time.sleep(20)'])
    t0 = time.time()
    rc, txt = qbrief.real_runner(['py', '-c', child], timeout=3)
    dt = time.time() - t0
    gpid = int(open(pidf).read()) if os.path.isfile(pidf) else None
    time.sleep(0.5)
    check('real runner: 124 at the cap, in time', rc == 124 and 'TIMEOUT after 3 s' in txt and dt < 8, (rc, txt, dt))
    check('real runner: the grandchild is killed with the call', gpid is not None and not psutil.pid_exists(gpid), gpid)
    check('real runner: a process outside the call\'s tree lives on', sib.poll() is None, sib.poll())
    sib.kill()
    if os.path.isfile(pidf):
        os.remove(pidf)


def screen_cases(check):
    """S111 BRIEFSCREEN: the screen lead fires on a mouse question that names a known screen (planted list) and stays silent without one; a short screen word
    needs an input word beside it. The planted twin (a lead that fires on any question) fails the same checks."""
    real = qbrief.screen_names
    qbrief.screen_names = lambda: ['threads', 'head', 'select superstar grid']

    def screens(text):
        L, _u = qbrief.extract(text)
        return L['screen'], [' '.join(a[3:]) for t, a in qbrief.plan(L) if t.startswith('screens ')]
    try:
        got, cs = screens('Why does the mouse not hover the Threads list page?')
        check('screen: a mouse question naming a known screen plans both calls', got == ['threads'] and cs == ['screens --input threads', 'screens --mouse --screen threads'], (got, cs))
        got, cs = screens('Why is the crowd silent when the ring fills?')
        check('screen twin: no known screen, no screen calls', got == [] and cs == [], (got, cs))
        got, cs = screens('Why does the mouse click nothing on the lobby page?')
        check('screen twin: a mouse question with no known screen stays silent', got == [] and cs == [], (got, cs))
        got, _cs = screens('The head of the match is wrong')
        check('screen: a short screen word needs an input word', got == [], got)
        got, _cs = screens('Hover on the head page does nothing')
        check('screen: a short screen word with an input word fires', got == ['head'], got)
        got, _cs = screens('The select superstar grid is dark')
        check('screen: a multi-word screen name alone fires', got == ['select superstar grid'], got)
        real_leads = qbrief.screen_leads
        qbrief.screen_leads = lambda text: ['threads']          # the planted twin: the lead fires on ANY question
        try:
            got, cs = screens('Why is the crowd silent when the ring fills?')
        finally:
            qbrief.screen_leads = real_leads
        check('screen planted twin: a lead firing on any question fails the silent case', not (got == [] and cs == []), (got, cs))
    finally:
        qbrief.screen_names = real


def settled_cases(check):
    """S111 FASTSETTLE: a planted live [C] claim on a function / unit the question names opens the pack with ALREADY SETTLED; the twin (no claim) says none"""
    import qclaimview as CV
    import qsettled
    row = {'address': '0x82801240', 'function': '0x82801234', 'offset': '0xC', 'mark': 'C', 'claim': 'the state machine only hands the box to the post', 'note': 'docs/research/s111/PLANT.md',
           'file': 'claims/s111_PLANT.json', '_date': '2026-11-29 10:00:00'}
    verdict = dict(row, claim='the post is a 360 habit and is dropped', settled='HABIT', file='claims/s111_PLANV.json', note='docs/research/s111/PLANV.md')
    likely = dict(row, mark='L', claim='a likely claim never opens the pack')
    other = dict(row, function='0x82809999', address='0x82809999', claim='a claim on another function')
    CV.set_rows([row, verdict, likely, other])
    try:
        text = 'Why is the state machine sub_82801234 handing the box to the post; units 14270 and 16241 / 26252'
        L, _unc = qbrief.extract(text)
        check('settled: unit ids extracted', L['unit'] == ['14270', '16241', '26252'], L['unit'])
        P = qbrief.plan(L)
        check('settled: the call is first in the plan', P and P[0][0] == 'settled' and 'qsettled.py' in P[0][1][2] and 'sub_82801234' in P[0][1], P[:1])
        out = qsettled.lines(CV.all_rows(), CV.lead_addrs(['sub_82801234']), set(), None, qsettled.words_of('state machine box post'))
        check('settled: opens with ALREADY SETTLED', out[0].startswith('ALREADY SETTLED: 2 live [C] claims'), out[:1])
        check('settled: the verdict row first, with its note and mark', 'settled: HABIT' in out[1] and 'PLANV.md' in out[1] and out[1].lstrip().startswith('[C]'), out[1:2])
        check('settled: an [L] row and another function are not shown', not any('likely claim' in x or 'another function' in x for x in out), out)

        def fake(argv, timeout=None):
            if 'qsettled.py' in argv[2]:
                return 0, '\n'.join(out)
            return 0, 'x'
        pack, *_ = qbrief.build(text, runner=fake, budget=400)
        body = pack.splitlines()
        i = next((k for k, ln in enumerate(body) if ln.startswith('## ') and not ln.startswith('## where to look')), -1)   # S112 lever 3 sits above it
        check('settled: the pack opens with the settled section', i >= 0 and 'qsettled.py' in body[i] and body[i + 1].startswith('ALREADY SETTLED'), body[i:i + 2])
        CV.set_rows([other])
        twin = qsettled.lines(CV.all_rows(), CV.lead_addrs(['sub_82801234']), set(), None, set())
        check('settled twin: no claim says none', len(twin) == 1 and 'no live [C] claim' in twin[0], twin)
    finally:
        CV.set_rows(None)


def look_cases(check):
    """S112 SHAPE-LOOK: a 'drawn with the wrong look' symptom plans q fact --kind diff over its words; a symptom with no look word does not (twin)"""
    _L, _u, cs = calls('The ring mat looks too dark and the skin is too shiny in the entrance')
    check('look: the cue plans q fact --kind diff over the words', any(c.startswith('fact --kind diff --limit 6 ') and ' ring ' in c + ' ' for c in cs), cs)
    _L2, _u2, cs2 = calls('Why does the career menu freeze after the third match when the save is written')
    check('look twin: no look word, no diff call', not any(c.startswith('fact --kind diff') for c in cs2), cs2)
    check('look: the cue is not the not-drawn cue', qbrief.RE_LOOK.search('the belt is not drawn') is None and qbrief.RE_LOOK.search('the hair looks wrong'))


def size_cases(check):
    """S112 SHAPE-CREATE: a 'drawn the wrong size / place / pose' symptom plans q fact --kind create over its words; a symptom with no size word does not (twin)"""
    _L, _u, cs = calls('The turnbuckle pads are drawn bigger than in the game')
    check('size: the cue plans q fact --kind create over the words', any(c.startswith('fact --kind create --limit 6 ') and 'turnbuckle' in c for c in cs), cs)
    _L2, _u2, cs2 = calls('Why does the career menu freeze after the third match when the save is written')
    check('size twin: no size word, no create call', not any(c.startswith('fact --kind create') for c in cs2), cs2)
    check('size: the cue is not the look cue', qbrief.RE_SIZE.search('the ring mat looks too dark') is None and qbrief.RE_SIZE.search('the belt is too big'))
    # S112 review: the size / place symptoms fire; the other shapes' symptoms (qgates.py's G controls, look, timing / speed) stay quiet
    for t in ('the mat blood splats are much smaller than in the original game', 'the belt is floating off his waist', 'the wrestler is too big',
              'the turnbuckle pads are scaled wrong', 'the title belt sits in the wrong place', 'the crowd signs are stretched'):
        check('size cue fires: %r' % t, qbrief.RE_SIZE.search(t) is not None)
    for t in ('wrestler flicker during the in-match ghost effect', 'the crowd flickers in the match', 'the shadows are wrong in the arena',
              'the controller rumble is too weak', 'the uniform tables are not uploaded', 'the main-menu crash after the stage push',
              'Why does the career menu freeze after the third match when the save is written',
              'the ring mat looks too dark', 'the skin is too shiny in the entrance', 'the hair looks wrong', 'the colours are washed out',
              'the entrance music starts too late', 'the audio is offset by half a second', 'the replay runs 10x slower', 'a tenth of a second delay',
              'a huge lag spike when the crowd loads', 'the pyro timing is too short', 'the tron video is out of sync', 'a floating point exception at boot'):
        check('size cue quiet: %r' % t, qbrief.RE_SIZE.search(t) is None, qbrief.RE_SIZE.search(t))


def timing_cases(check):
    """S112 SHAPE-TIMING: the order cue plans q draworder --words, the timing cue q clocks + the seam facts; each stays quiet on the other shapes"""
    _L, _u, cs = calls('What a faded wrestler body blends over in the match')
    check('order: the cue plans q draworder --words over the words', any(c.startswith('draworder --flag DIFF UNSETTLED --words ') and 'wrestler' in c for c in cs), cs)
    _L2, _u2, cs2 = calls('One shifted, half-unloaded frame at every camera cut')
    check('timing: the cue plans q clocks and the seam facts', any(c.startswith('clocks --no-rebuild --limit 6 ') and 'camera' in c for c in cs2)
          and any(c.startswith('fact --kind seam --limit 4 ') for c in cs2), cs2)
    for t in ('the crowd flicker in 30 Years cutscenes', 'the crowd is one frame behind the camera', 'the screen shows a stale picture'):
        check('timing cue fires: %r' % t, qbrief.RE_TIMING.search(t) is not None)
    for t in ('a light drawn over a wrestler / ring post', "the order of the characters' translucent parts", 'the glass shows through the fence'):
        check('order cue fires: %r' % t, qbrief.RE_ORDER.search(t) is not None)
    for t in ('the skin looks too shiny and wet', 'the front-row fans are invisible', 'the title is drawn too small', 'the ring is a single colour'):
        check('timing / order cues quiet: %r' % t, qbrief.RE_TIMING.search(t) is None and qbrief.RE_ORDER.search(t) is None)
    import qdraworder
    check('order route: a faded wrestler body names bodies first', qdraworder.families_for('what a faded wrestler body blends over'.split())[:1] == ['bodies'],
          qdraworder.families_for('what a faded wrestler body blends over'.split()))


if __name__ == '__main__':
    sys.exit(main())
