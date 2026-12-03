r"""qscreens_store_selftest: twins for the stored screen -> input class answers (tools\q\qscreens_store.py). Planted class table (qscreens_input_selftest.Fake), no index.

    py -I tools\q\qscreens_store_selftest.py [STORE_JSON]      (default: the committed db\screens\input_screens.json)

1. The known creation screens' answers (S111 notes CREATEINARENA, CREATEINPUT, CREATEIN_MOVES, CREATEIN_THREADS, CREATEINSTORY), written in the reader's answer format,
   parse with no refusal, round-trip through the store file, and the committed store holds each one with its main class first and mark C.
2. The store refuses a block with no evidence address, a block whose evidence is only its own class vtables, an unknown adapter, a block with no class, and (review)
   a class line none of whose functions the evidence names (ties: the functions that store its vtables, its own slot functions; never the shared tick / fill /
   move / dispatch, a zero word or an address of no class).
3. A screen with a stored entry prints the stored class marked STORED and not the unit join's classes; a screen without one prints the unit join marked GUESS.
   Planted twin: PLANT = 'heuristic_wins' (the unit join overriding the stored entry) must FAIL that check.
4. A sheet holds the candidates (stored first), the claims, the answer format, and stays under 30 KB; a blind sheet does not show the stored answer; under the
   one blind switch (q --blind, qblind.on(): q.main takes the flag out of argv, so the verb never sees it) run() hands the sheets an empty store and prints no
   STORED block (review: the old per-verb --blind never arrived, the "blind" sheets showed every stored answer).
5. S114 LODGE: one screen holds many blocks: a second lane's block for a screen another source holds, with ANOTHER main class, is stored beside it (the
   reader view merges both: classes, sources, parts); the same main class from another source is still refused; a source's re-store replaces its own
   blocks of that screen; the optional fields (accept, rule, ...) round-trip. Planted twin: the old key (the screen alone) must FAIL the second-block check.
"""
import argparse
import contextlib
import io
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import qblind  # noqa: E402
import qscreens_input as I  # noqa: E402
import qscreens_input_selftest as T  # noqa: E402
import qscreens_store as ST  # noqa: E402

FAILS = []


def check(ok, what):
    if not ok:
        FAILS.append(what)
        print('FAIL', what)
    return ok


# screen -> (the note, the mixin vtables in order, the answer block in the reader's format)
KNOWN = {
    'mode:arena': ('CREATEINARENA', ['0x821B8078', '0x821B8950', '0x821B8A90'], """### mode:arena
class: mixin 0x821B8078 | object 0x821B8150 | at +140 | role the part / layer list | adapter outside cursor
class: mixin 0x821B8950 | object 0x821B8A28 | at +140 | role the stage / venue / crowd / screen picker | adapter edge paging
class: mixin 0x821B8A90 | object 0x821B8B68 | at +140 | role the picker's tab-6 variant | adapter plain
evidence: 0x8337C7F0 0x8338B3D0 0x8338B170
confidence: C
source: CREATEINARENA"""),
    'mode:caw': ('CREATEINPUT', ['0x821BB310', '0x821BB170'], """### mode:caw
class: mixin 0x821BB310 | object 0x821BB3E8 | at +28 | role the CAS list page | adapter run-time base
class: mixin 0x821BB170 | object 0x821BB248 | at +28 | role the CAS host (LB / RB) | adapter plain
evidence: 0x833C16C0 0x833BE878
confidence: C
source: CREATEINPUT"""),
    'mode:moves': ('CREATEIN_MOVES', ['0x820555C8', '0x820560C0', '0x82056210', '0x82055BE0'], """### mode:moves
class: mixin 0x820555C8 | object 0x820556A0 | at +28 | role the CATEGORIES page | adapter plain
class: mixin 0x820560C0 | object 0x82056198 | at +28 | role the TOP page | adapter plain
class: mixin 0x82056210 | object 0x820562E8 | at +28 | role the picker | adapter plain
class: mixin 0x82055BE0 | object 0x82055CB8 | at +28 | role the category page | adapter plain
evidence: 0x829D7BF8 0x829D6200
confidence: C
source: CREATEIN_MOVES"""),
    'mode:threads': ('CREATEIN_THREADS', ['0x821BA588', '0x821BAA68', '0x821BAE28', '0x821BAC90', '0x821BA8C0'], """### mode:threads
class: mixin 0x821BA588 | object 0x821BA660 | at +28 | role the list page | adapter plain
class: mixin 0x821BAA68 | object 0x821BAB40 | at +28 | role the colour picker page | adapter child mixin
class: mixin 0x821BAE28 | object 0x821BAF00 | at +28 | role the superstar page | adapter plain
class: mixin 0x821BAC90 | object 0x821BAD68 | at +28 | role the 1332-byte page | adapter plain
class: mixin 0x821BA8C0 | object 0x821BA998 | at +28 | role the 1008-byte page | adapter plain
evidence: 0x833B59E0 0x833D5178
confidence: C
source: CREATEIN_THREADS"""),
    'mode:story': ('CREATEINSTORY', ['0x82059C28', '0x8205D160', '0x8205D9D8', '0x8205B008', '0x8205CD08'], """### mode:story
class: mixin 0x82059C28 | object 0x82059D00 | at +28 | role the 12234 system menu | adapter plain
class: mixin 0x8205D160 | object 0x8205D238 | at +28 | role the 12290 list | adapter plain
class: mixin 0x8205D9D8 | object 0x8205DAB0 | at +28 | role the 12299 subtitle editor | adapter plain
class: mixin 0x8205B008 | object 0x8205B0E0 | at +28 | role the 12264 RESULT editor | adapter plain
class: mixin 0x8205CD08 | object 0x8205CDE0 | at +28 | role the 12290 chapter page (row rule not read) | adapter plain
evidence: 0x82A4CEB8 0x82A85C88 0x82A8C9D8 0x82A628B8 0x82A842D8 0x82A1AA28
confidence: C
source: CREATEINSTORY"""),
}
CAW_PAGES = ('caw:editor', 'caw:HEAD', 'caw:UPPER BODY', 'caw:CLOTHING')     # CREATEINPUT: the host + list page classes
KNOWN_EVIDENCE = {int(a, 16) for v in KNOWN.values() for line in v[2].splitlines() if line.startswith('evidence:') for a in ST.ADDR.findall(line)}
TIE_ALL = (lambda vt: KNOWN_EVIDENCE)        # planted ties for the known blocks (the real ones: ST.real_ties, the index)
CAS_VTS = (0x821BB310, 0x821BB3E8, 0x821BB170, 0x821BB248)
TIE_CAS = (lambda vt: {0x833C16C0} if vt in CAS_VTS[:2] else {0x833BE878} if vt in CAS_VTS[2:] else set())     # the list page ctor / the host ctor


def known_cases(store_path):
    text = '\n\n'.join(v[2] for v in KNOWN.values())
    entries, refused = ST.parse_answer(text)
    check(not refused and [e['screen'] for e in entries] == list(KNOWN), 'the five known answers parse with no refusal: %r' % refused)
    for e in entries:
        note, vts, _t = KNOWN[e['screen']]
        check([c['mixin'] for c in e['classes']] == vts and e['confidence'] == 'C' and e['source'] == note, 'parsed %s: %r' % (e['screen'], e))
    with tempfile.TemporaryDirectory() as tmp:
        p = os.path.join(tmp, 'answers.md')
        sp = os.path.join(tmp, 'db', 'screens', 'input.json')
        with open(p, 'w', encoding='utf-8') as f:
            f.write(text)
        said = []
        rc = ST.store_main(p, sp, out=said.append, ties=TIE_ALL)
        back = ST.load_store(sp)
        check(rc == 0 and sorted(back) == sorted(KNOWN) and all(back[e['screen']] == e for e in entries), 'store round trip: rc %s %r' % (rc, said))
        with open(p, 'w', encoding='utf-8') as f:
            f.write(KNOWN['mode:story'][2].replace('role the 12234 system menu', 'role the system menu (corrected)'))
        ST.store_main(p, sp, out=said.append, ties=TIE_ALL)
        back = ST.load_store(sp)
        check(len(back) == 5 and back['mode:story']['classes'][0]['role'] == 'the system menu (corrected)', 'a stored screen is replaced, the others kept')
    committed = ST.load_store(store_path)
    for scr, (note, vts, _t) in KNOWN.items():
        e = committed.get(scr)
        check(e is not None and [c['mixin'] for c in e['classes']][:len(vts)] == vts and e['confidence'] == 'C' and e['source'] == note,
              'the committed store holds %s from %s with %s first: %r' % (scr, note, vts[0], e and [c['mixin'] for c in e['classes']]))
    for scr in CAW_PAGES:
        e = committed.get(scr)
        check(e is not None and {c['mixin'] for c in e['classes']} == {'0x821BB310', '0x821BB170'} and e['source'] == 'CREATEINPUT',
              'the committed store holds %s (CREATEINPUT host + list page): %r' % (scr, e))
    for e in committed.values():
        check(e['evidence'] and all(x.strip() in ST.ADAPTERS for c in e['classes'] for x in c['adapter'].split('+')),
              'committed %s: evidence and known adapters' % e['screen'])


def refusal_cases():
    base = KNOWN['mode:caw'][2]
    for what, text, why in (
            ('no evidence address', base.replace('evidence: 0x833C16C0 0x833BE878', 'evidence: the ctor shows it'), 'cites no address'),
            ('only its own vtables', base.replace('evidence: 0x833C16C0 0x833BE878', 'evidence: 0x821BB310 0x821BB3E8'), 'cites no address'),
            ('no evidence line', base.replace('evidence: 0x833C16C0 0x833BE878\n', ''), 'cites no address'),
            ('unknown adapter', base.replace('adapter plain', 'adapter hover'), 'adapter'),
            ('no class', '### mode:caw\nevidence: 0x833C16C0\nconfidence: C', 'no class'),
            ('bad confidence', base.replace('confidence: C', 'confidence: high'), 'confidence')):
        es, rf = ST.parse_answer(text)
        check(not es and len(rf) == 1 and why in rf[0][1], 'refused (%s): %r %r' % (what, es, rf))
    with tempfile.TemporaryDirectory() as tmp:
        p = os.path.join(tmp, 'a.md')
        sp = os.path.join(tmp, 'input.json')
        with open(p, 'w', encoding='utf-8') as f:
            f.write(base.replace('evidence: 0x833C16C0 0x833BE878', 'evidence: 0x821BB310'))
        said = []
        check(ST.store_main(p, sp, out=said.append, ties=TIE_CAS) == 2 and not os.path.exists(sp) and said[0].startswith('REFUSED mode:caw'),
              'a refused block stores nothing: %r' % said)
        # review: a reader's batch does not replace a screen another source settled (the pilot's `--store` writes the committed file); its own source may
        with open(p, 'w', encoding='utf-8') as f:
            f.write(base)
        ST.store_main(p, sp, out=said.append, ties=TIE_CAS)
        with open(p, 'w', encoding='utf-8') as f:
            f.write(base.replace('source: CREATEINPUT', 'source: BATCH01').replace('role the CAS list page', 'role a reader\'s other answer'))
        said = []
        rc = ST.store_main(p, sp, out=said.append, ties=TIE_CAS)
        back = ST.load_store(sp)
        check(rc == 2 and back['mode:caw']['source'] == 'CREATEINPUT' and back['mode:caw']['classes'][0]['role'] == 'the CAS list page'
              and said and 'already settled by CREATEINPUT' in said[0], 'a batch block does not replace a screen settled by a note: rc %s %r' % (rc, said))
    # review: the pilot stores into its own copy, `--store FILE --into COPY` (the code-reader is told never to write db\screens\input.json, and --store had no
    # other target): the route passes --into to store_main, and the sheet's answer format names it
    import qscreens
    with tempfile.TemporaryDirectory() as tmp:
        p, cp = os.path.join(tmp, 'answers.txt'), os.path.join(tmp, 'pilot', 'input.json')
        with open(p, 'w', encoding='utf-8') as f:
            f.write(base)
        seen = {}
        real_sm = ST.store_main
        ST.store_main = (lambda answer_path, store_path=None, out=print, ties=None: seen.update(answer=answer_path, into=store_path) or 0)
        try:
            rc = qscreens.main(['--input', '--store', p, '--into', cp])
        except Exception as ex:      # the old route: argparse has no --into (an unknown argument)
            rc = repr(ex)
        finally:
            ST.store_main = real_sm
        check(rc == 0 and seen == {'answer': p, 'into': cp}, 'screens --input --store FILE --into COPY stores into the copy: rc %r %r' % (rc, seen))
    check('--into' in ST.ANSWER_FORMAT.splitlines()[0], 'the answer format names the pilot copy (--into): %s' % ST.ANSWER_FORMAT.splitlines()[0])
    # review: evidence that names no function of the block's classes (the shared dispatch every mixin holds, a zero word, an address of no class) is refused;
    # so is a class line the evidence does not reach while another class line's is cited
    for what, ev in (('the shared dispatch only', 'sub_823BC8C0'), ('a zero word', '0x00000000'), ('an address of no class', '0x9ABCDEF0')):
        es, rf = ST.parse_answer(base.replace('evidence: 0x833C16C0 0x833BE878', 'evidence: ' + ev), ties=TIE_CAS)
        check(not es and len(rf) == 1 and 'names no function of' in rf[0][1], 'refused, untied evidence (%s): %r %r' % (what, es, rf))
    es, rf = ST.parse_answer(base.replace('evidence: 0x833C16C0 0x833BE878', 'evidence: 0x833C16C0'), ties=TIE_CAS)
    check(not es and len(rf) == 1 and '0x821BB170' in rf[0][1], 'refused, a class line its evidence does not reach (the host): %r %r' % (es, rf))
    es, rf = ST.parse_answer(base, ties=TIE_CAS)
    check(len(es) == 1 and not rf, 'stored: every class line tied by a ctor in the evidence: %r' % rf)


def stored_wins(t, sel, by_vt, entry):
    """the check the twin must fail: s1's block names the stored class as STORED and none of the unit join's classes"""
    ls = '\n'.join(ST.screen_lines('s1', sel['s1'], entry, by_vt))
    return 'STORED' in ls.splitlines()[0] and ('mixin vt 0x%08X' % T.VT_B) in ls and ('0x%08X' % T.VT_C) not in ls and 'GUESS' not in ls


def join_cases():
    t = I.build(T.Fake())
    by_vt = {c['vt']: c for c in t['classes']}
    scr = (lambda n, *us: {'name': n, 'hits': [], 'units': [{'unit': u} for u in us]})
    view = [scr('s1', 3), scr('s2', 7)]
    sel = dict(I.classes_for(t, view))
    entry = {'screen': 's1', 'classes': [{'mixin': '0x%08X' % T.VT_B, 'object': '0x%08X' % T.V0_B, 'at': 12, 'role': 'planted', 'adapter': 'plain'}],
             'row_rule': 'r', 'unknowns': 'u', 'evidence': ['0x91000100'], 'confidence': 'C', 'source': 'PLANT'}
    check({c['vt'] for c, u, h, r in sel['s1']} == {T.VT_C, T.VT_A}, 'the unit join of s1 is C and A (the guess the store must beat)')
    check(stored_wins(t, sel, by_vt, entry), 'a stored entry prints its class marked STORED and hides the unit join')
    g = ST.screen_lines('s2', sel['s2'], None, by_vt)
    check('GUESS' in g[1] and ('0x%08X' % T.VT_A) in '\n'.join(g), 'a screen with no entry prints the unit join marked GUESS: %r' % g[:2])
    check([x[0] for x in ST.ordered(I.classes_for(t, [scr('s2', 7), scr('s1', 3)]), {'s1': entry})] == ['s1', 's2'], 'the stored screens print first')
    ST.PLANT = 'heuristic_wins'
    try:
        check(not stored_wins(t, sel, by_vt, entry), 'planted twin: the unit join overriding the stored entry fails the stored check')
    finally:
        ST.PLANT = ''
    cands = ST.candidates(view[0], t, entry, by_vt)
    check([c['vt'] for c, h in cands][:1] == [T.VT_B] and cands[0][1] == 'stored' and {c['vt'] for c, h in cands[1:]} == {T.VT_C, T.VT_A},
          'sheet candidates: the stored class first, then the unit join: %r' % [(hex(c['vt']), h) for c, h in cands])
    words = (lambda vt: [0x92000000 + k for k in range(30)])
    unit_of = (lambda f: 7)
    claims = ['claims on the candidates: 1 lodged claims (C 1)', '  [C] sub_91000100 planted claim (PLANT, 2026-11-29)']
    s1 = dict(view[0], hits=[('PLANTED TITLE', 'title', [1], '=')])
    txt = ST.sheet_text(s1, cands, entry, {3: 'a planted purpose'}, 'census row', claims, words, unit_of)
    check(txt.startswith('screen-input sheet: s1') and 'a planted purpose' in txt and 'planted claim' in txt and 'Answer format' in txt and 'census row' in txt
          and ('mixin vt 0x%08X  object vt' % T.VT_B) in txt and '22 sub_92000016 (unit 7)' in txt and len(txt.encode()) < 30000, 'sheet text: %s' % txt[:600])
    blind = ST.sheet_text(s1, ST.candidates(view[0], t, None, by_vt), entry, {}, 'census row', claims, words, unit_of, blind=True)
    check('not shown (blind sheet)' in blind and 'object vt 0x%08X  at' % T.V0_B not in blind and '[stored]' not in blind, 'a blind sheet hides the stored answer')
    # review: the one blind switch reaches run(): the sheets get an empty store, the screens print no STORED block (q.main takes --blind out of argv)
    got = {}
    real_ws = ST.write_sheets
    ST.write_sheets = (lambda folder, view_, units, c, table, store, by_vt_, blind=False: got.update(store=store, blind=blind) or 0)
    ns = (lambda sheet: argparse.Namespace(unit=None, vt=None, sheet=sheet, all=False, json=False))
    try:
        qblind.set_on(True)
        ST.run(view, None, None, None, ns('x'), table=t, store={'s1': entry})
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            ST.run(view, None, None, None, ns(None), table=t, store={'s1': entry})
    finally:
        qblind.set_on(False)
        ST.write_sheets = real_ws
    check(got.get('store') == {} and got.get('blind') is True, 'q --blind: the sheets get no stored answer: %r' % got)
    check('[STORED answer' not in buf.getvalue() and '0 with a STORED answer' in buf.getvalue() and 'row rule (stored)' not in buf.getvalue(), 'q --blind: no STORED block printed: %s' % buf.getvalue()[:300])
    check(ST.sheet_name('caw:UPPER BODY') == 'caw_UPPER_BODY.txt' and ST.sheet_name('sample results (Pair A)') == 'sample_results_Pair_A.txt', 'sheet names')  # an invented name (rule 1: no game text in a test)


SECOND = """### mode:caw
screen: mode:caw
class: mixin 0x82000010 | object 0x82000018 | at +28 | role a planted second list of the screen | adapter scroll
row rule: row k = element 5 + k
evidence: 0x91000001
confidence: C
accept: opens the planted sheet
rule: planted_rule
source: LANE2"""
TIE_TWO = (lambda vt: {0x833C16C0} if vt in CAS_VTS[:2] else {0x833BE878} if vt in CAS_VTS[2:] else {0x91000001} if vt in (0x82000010, 0x82000018) else set())


def second_block_stored(tmp):
    """the check the twin must fail: two blocks for mode:caw (CREATEINPUT, LANE2) both stored, merged in the reader view"""
    p, sp = os.path.join(tmp, 'a.md'), os.path.join(tmp, 'two', 'input_screens.json')
    for text in (KNOWN['mode:caw'][2], SECOND):
        with open(p, 'w', encoding='utf-8') as f:
            f.write(text)
        ST.store_main(p, sp, out=lambda s: None, ties=TIE_TWO)
    es, back = ST.load_entries(sp), ST.load_store(sp).get('mode:caw') or {}
    return (len(es) == 2 and len(back.get('parts') or []) == 2 and back.get('source') == 'CREATEINPUT + LANE2'
            and [c['mixin'] for c in back['classes']] == ['0x821BB310', '0x821BB170', '0x82000010']), sp


def multi_cases():
    with tempfile.TemporaryDirectory() as tmp:
        ok, sp = second_block_stored(tmp)
        check(ok, 'a second main class for a screen another source holds is stored beside it and merged: %r' % ST.load_entries(sp))
        lane2 = [e for e in ST.load_entries(sp) if e['source'] == 'LANE2']
        check(lane2 and lane2[0].get('accept') == 'opens the planted sheet' and lane2[0].get('rule') == 'planted_rule',
              'the optional fields round-trip: %r' % lane2)
        check('accept: [CREATEINPUT] - || [LANE2] opens the planted sheet' in '\n'.join(ST.stored_lines('mode:caw', ST.load_store(sp)['mode:caw'], {}, detail=False)),
              'the reader view prints the optional fields with their sources')
        p, said = os.path.join(tmp, 'b.md'), []
        with open(p, 'w', encoding='utf-8') as f:
            f.write(SECOND.replace('mixin 0x82000010', 'mixin 0x821BB310').replace('object 0x82000018', 'object 0x821BB3E8').replace('0x91000001', '0x833C16C0'))
        check(ST.store_main(p, sp, out=said.append, ties=TIE_TWO) == 2 and 'already settled by CREATEINPUT' in said[0],
              'the same main class from another source is refused: %r' % said)
        with open(p, 'w', encoding='utf-8') as f:      # a later note's correction names the source it supersedes: stored, the old block kept as history
            f.write(KNOWN['mode:caw'][2].replace('source: CREATEINPUT', 'source: docs/research/s114/LATER.md\nsupersedes: docs/research/s111/CREATEINPUT.md')
                    .replace('role the CAS list page', 'role the corrected list page'))
        said = []
        rc = ST.store_main(p, sp, out=said.append, ties=TIE_TWO)
        caw = [e for e in ST.load_entries(sp) if e['classes'][0]['mixin'] == '0x821BB310']
        check(rc == 0 and len(caw) == 1 and caw[0]['source'] == 'docs/research/s114/LATER.md' and caw[0]['classes'][0]['role'] == 'the corrected list page'
              and [h['source'] for h in caw[0].get('history') or []] == ['CREATEINPUT'] and 'history: replaces the block of CREATEINPUT'
              in '\n'.join(ST.stored_lines('x', caw[0], {}, detail=False)), 'supersedes: a later note replaces the block, the old kept as history: %r %r' % (said, caw))
        lane2_kept = [e for e in ST.load_entries(sp) if e['source'] == 'LANE2']
        check(len(lane2_kept) == 1, 'the screen\'s other block (another main class) is kept: %r' % lane2_kept)
        with open(p, 'w', encoding='utf-8') as f:
            f.write(SECOND.replace('a planted second list', 'the corrected second list'))
        ST.store_main(p, sp, out=lambda s: None, ties=TIE_TWO)
        es = ST.load_entries(sp)
        check(len(es) == 2 and [e['classes'][0]['role'] for e in es if e['source'] == 'LANE2'] == ['the corrected second list of the screen'],
              'a source re-storing its screen replaces its own block: %r' % es)
    real_key = ST.entry_key
    ST.entry_key = (lambda e: (e['screen'], None))      # planted twin: the old key, the screen alone
    try:
        with tempfile.TemporaryDirectory() as tmp:
            twin_ok, _sp = second_block_stored(tmp)
    finally:
        ST.entry_key = real_key
    check(not twin_ok, 'planted twin: keyed by the screen alone, the second block is refused (the old store) and fails the check')
    help_ = ST.STORE_HELP
    check('FIRST class' in help_ and 'Answer format' in help_ and 'accept:' in help_, 'q screens --store prints the rules and the format')


def main(argv):
    store_path = argv[1] if len(argv) > 1 else ST.STORE_PATH
    known_cases(store_path)
    refusal_cases()
    join_cases()
    multi_cases()
    print('qscreens_store_selftest: %s' % ('FAIL %d' % len(FAILS) if FAILS else 'ok'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
