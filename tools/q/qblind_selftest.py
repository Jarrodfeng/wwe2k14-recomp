r"""Selftest of qblind (S111 QBLIND): under the one switch every audit verb prints no db name, no claim, no fact card, no doc line, no road,
no API name from our docs; without it each prints as before.

    py -I tools\q\qblind_selftest.py           all cases (exit 0 = all pass)
    py -I tools\q\qblind_selftest.py --plant   the planted twin: the gates report off (qblind.PLANT) -> the blind checks must FAIL (exit 1)

Reads the shared index, the generated listings and the real db / docs / roads table (0 game runs, writes nothing but the decomp cache q already
keeps). Planted rows: a db entry and a lodged claim on F (and a db entry on its callee G), put in front of q's per-process caches, so the
planted words can only come from those loaders. Real labels checked too: F's db name, its road, a doc it is documented in, SetTexture.
On the old code (no qblind module, no gates) the import fails or the blind checks fail.
"""
import contextlib
import io
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import q  # noqa: E402
import qblind  # noqa: E402

F, G, FSITE = 0x82260588, 0x82BB4128, 0x26C          # the game main loop; its callee at F+0x26C (a bl in F's body)
TEX = 0x82CA8B40                                      # an XDK function our docs give an API name (qlibapi.ROWS)
PDB_F, PDB_G, PCLAIM = 'PLANTEDDBNAME_QBLIND_F', 'PLANTEDDBNAME_QBLIND_G', 'PLANTEDCLAIM_QBLIND'
REAL_F, ROAD, API = 'game_main_thread_loop', 'front_end', 'SetTexture'
BR_FN, BR_NAME = 'sub_828047E8', 'dlc_misc_request_loop'    # S115 QBLIND: a function whose branches store row carries its db name (tronA audit)
CARD_FN = 'sub_8276A700'                                       # S115 QBLIND: a function whose q asm prints a fact card line (tronA audit)
LABELS = (PDB_F, PDB_G, PCLAIM, REAL_F, ROAD, API, 'documented in', 'doc: docs', 'claim:', 'db: ', 'g_sequence_owner', BR_NAME)
FAILS = []


def ck(name, ok, detail=''):
    print(('ok   ' if ok else 'FAIL ') + name + ('' if ok else '  :: ' + str(detail)[:600]))
    if not ok:
        FAILS.append(name)


def plant():
    q.load_db_entries(raw=True)
    q.load_claims(raw=True)
    q._DB_CACHE[0][:0] = [(F, 'planted_qblind.json', {'address': '0x%08X' % F, 'name': PDB_F, 'system': 'planted', 'confidence': 'high',
                                                      'summary': 'planted summary ' + PDB_F, 'evidence': []}),
                          (G, 'planted_qblind.json', {'address': '0x%08X' % G, 'name': PDB_G, 'system': 'planted', 'confidence': 'high',
                                                      'summary': 'planted', 'evidence': []})]
    q._CLAIMS_CACHE[0][:0] = [{'file': 'claims/s111_QBLINDPLANT.json', 'address': '0x%08X' % F, 'function': '0x%08X' % F, 'offset': '0x0', 'mark': 'C',
                               'claim': PCLAIM + ' the loop', 'evidence': 'decomp sub_%08X +0x%X: planted' % (F, FSITE),
                               'note': 'docs/research/s111/QBLINDPLANT.md'}]


def run(argv, blind):
    qblind.set_on(False)
    os.environ.pop(qblind.ENV, None)
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        try:
            rc = q.main(list(argv) + (['--blind'] if blind else []))
        except SystemExit as e:
            rc = e.code
    qblind.set_on(False)
    os.environ.pop(qblind.ENV, None)
    return rc, out.getvalue() + err.getvalue()


DBNAMES = set()


def leaks(text):
    """the planted / real labels, and any db name (a distinctive one: with _ and 12+ characters) as a whole word"""
    import re
    if not DBNAMES:
        DBNAMES.update(e['name'] for _a, _f, e in q.load_db_entries(raw=True)
                       if isinstance(e.get('name'), str) and '_' in e['name'] and len(e['name']) >= 12 and not e['name'].startswith('sub_'))
    text = re.sub(r'\S+\.db: ', '', text)      # a store's build note (`xdk.s1.db: 3037 functions ...`) is no db: line
    return [w for w in LABELS if w in text] + sorted(set(re.findall(r'[A-Za-z_][A-Za-z0-9_]*', text)) & DBNAMES)[:5]


# S115 QBLIND review: allowed verbs with no case above or below; each blind answer is checked against the planted labels AND every db name
VT_SLOT = '0x820346BC'                                # a vtable whose +8 slot is BR_FN (db name BR_NAME)
ALLOWED_CASES = [
    ['callees', 'sub_%08X' % F, '--depth', '1'],
    ['callargs', 'sub_%08X' % G, 'r3', 'r4'],
    ['tables', 'sub_%08X' % F],
    ['gstate', 'sub_%08X' % F],
    ['vtable', '--dump', VT_SLOT, '8'],
    ['str', 'MainThread'],
    ['unitfacts', CARD_FN],
    ['sheet', '7822'],
    ['look', CARD_FN],
]
SAMPLE = {'text': ['text', '12'], 'screens': ['screens', '--input', 'x', '--sheet', 'x']}     # the one allowed form of each


# verb words, the labels the plain answer carries today (each must be gone under the switch)
LABELLED = [
    (['decomp', 'sub_%08X' % F], [PDB_F, PDB_G, PCLAIM]),                  # head db: line, the call overlay, the fact card
    (['decomp', 'sub_%08X' % F, '--fields'], [PDB_F, PDB_G]),            # the calls: line overlay
    (['range', '0x%08X' % F, '0x%08X' % (F + 1)], [REAL_F]),             # range's name column (READAUDIT-R2)
    (['callers', 'sub_%08X' % G], [PCLAIM]),                             # one fact under the caller F (READAUDIT-R2)
    (['fn', 'sub_%08X' % F], [PDB_F, PCLAIM, ROAD, 'documented in', 'doc: docs']),   # db / claims / roads / docs lines
    (['asm', 'sub_%08X' % F, '--at', '0x%X' % FSITE], [PCLAIM]),         # the window marks of the claim at +0x26C
    (['lib', 'sub_%08X' % TEX], [API]),                                  # the API name from our docs; the XDK row's db-name evidence
    (['roads', 'sub_%08X' % F], [ROAD]),
    (['multi', 'decomp sub_%08X --fields' % F, 'fn sub_%08X' % F], [PDB_F, PDB_G, PCLAIM]),
    (['fact', 'sub_%08X' % F, '--limit', '3'], [REAL_F]),                # S111 QBLIND review: q look's fact part (the library: docs / db / claims)
    (['obj', 'g:0x83930050', '--claims-limit', '3'], ['g_sequence_owner']),   # q look's object part: the db names of the object's own addresses
    (['branches', BR_FN], [BR_NAME]),                                    # S115 QBLIND: the header's db name (store / qdrops.Join)
]
# S115 QBLIND: calls the switch REFUSES (the library, our code, an unknown verb q would answer as q find); each answers without the switch
REFUSED = [
    ['read', 'show', '100'],
    ['fact', 'sub_%08X' % F],
    ['db', 'sub_%08X' % F],
    ['note', 'QBLINDPLANT'],
    ['ours', 'text', 'RenderFrame'],
    ['find', 'help'],
    ['show', 'docs/systems/ai_decision.md:1-5'],
    ['help'],                                       # tronB: an unknown verb fell through to q find (docs lines)
    ['multi', 'help', 'decomp sub_%08X --where calls' % F],
    # a --where-led question: qwhere calls main again with the unknown word first. Review: `--where . help` was no such case (qmulti.join_where_regex
    # joins every word after --where up to the next option into the regex `. help`, so main ran with no verb and printed q's routing screen):
    # the --context ends the regex, `help` stays the verb
    ['multi', '--where . --context 0 help'],
    ['body', 'RenderFrame'],                        # review: the bare ours verbs (q.bare_ours: outline / body / refs / def / lit, text WORD) read our code
    ['text', 'RenderFrame'],
    ['outline', 'tools/q/qblind.py'],
    ['topup', 'audio'],                             # review: the flagged units' stored `missing:` text and batch names (qreadtopup.main)
    ['brief', 'sub_%08X hangs' % F],                # review: qbrief.plan runs qsettled.py / qclaimview.py (lodged claims) as plain scripts, not through q.main
]
PLAIN_ANSWERS = (['read', 'show', '100'], ['help'], ['show', 'docs/systems/ai_decision.md:1-5'])
# verbs whose answer holds no label of ours today: the switch changes nothing
GAME_ONLY = [
    ['addr', '0x%08X' % (F + FSITE)],
    ['imm', '0x%08X' % G],
    ['words', '0x820018E0', '4'],
    ['strref', 'MainThread'],
    ['text', '12'],
]


def main():
    if '--plant' in sys.argv[1:]:
        qblind.PLANT[0] = True
    plant()
    for argv, want in LABELLED:
        rc0, plain = run(argv, False)
        rc1, blind = run(argv, True)
        name = ' '.join(argv[:2])
        missing = [w for w in want if w not in plain]
        ck(f'{name}: the plain answer carries its labels as today', rc0 == 0 and not missing, f'rc={rc0} missing={missing}\n{plain}')
        ck(f'{name}: under --blind no label of ours', not leaks(blind), f'rc={rc1} leaks={leaks(blind)}\n{blind}')
    for argv in GAME_ONLY:
        rc0, plain = run(argv, False)
        rc1, blind = run(argv, True)
        ck(f'{" ".join(argv[:2])}: game-only answer unchanged by the switch', rc0 == rc1 and plain == blind and not leaks(blind),
           f'rc {rc0}/{rc1} leaks={leaks(blind)}')
    # S115 QBLIND: q asm's fact card lines (`; [C] +0x..`): there without the switch, none under it
    import re
    card = re.compile(r'^; \[[A-Z]\] \+0x', re.M)
    rc0, plain = run(['asm', CARD_FN], False)
    rc1, blind = run(['asm', CARD_FN], True)
    ck(f'asm {CARD_FN}: a fact card line without the switch, none under it', rc0 == 0 and card.search(plain) and not card.search(blind) and not leaks(blind),
       f'plain card={bool(card.search(plain))} blind card={bool(card.search(blind))} leaks={leaks(blind)}')
    # S115 QBLIND review: q unit (a code verb the audit uses) printed the unit's best stored reading (qunits.main: qread.read_line)
    rc0, plain = run(['unit', CARD_FN], False)
    rc1, blind = run(['unit', CARD_FN], True)
    ck(f'unit {CARD_FN}: the stored reading line without the switch, none under it', rc0 == 0 and rc1 == 0 and '\nread: ' in plain
       and 'read: ' not in blind and CARD_FN in blind, f'rc {rc0}/{rc1}\n{plain[:400]}\n--\n{blind[:400]}')
    # S115 QBLIND review: the allow-list walk. EVERY verb q knows (q.VERBS: the core verbs and every registered verb) is refused under the
    # switch unless it is on qblind.ALLOW (in its one allowed form); the refused ones exit 2 before any dispatch
    import qlibonly
    ck('every ALLOW word is a q verb (no stale name)', set(qblind.ALLOW) <= set(q.VERBS), sorted(set(qblind.ALLOW) - set(q.VERBS)))
    ck('the blind list and the exam lock share only multi and missed', set(qblind.ALLOW) & set(qlibonly.ALLOW) == {'multi', 'missed'},
       sorted(set(qblind.ALLOW) & set(qlibonly.ALLOW)))
    wrong = []
    for v in sorted(set(q.VERBS)):
        av = SAMPLE.get(v, [v])
        if v in qblind.ALLOW:
            qblind.set_on(True)
            why = qblind.refusal(av, q.VERBS, q.bare_ours)
            qblind.set_on(False)
            if why is not None:
                wrong.append('%s refused: %s' % (v, why))
        else:
            rc1, blind = run([v], True)
            if rc1 != 2 or 'REFUSED (blind switch' not in blind:
                wrong.append('%s answered (rc %s)' % (v, rc1))
    ck('walk of all %d q verbs: refused unless on qblind.ALLOW (%d allowed)' % (len(set(q.VERBS)), len(qblind.ALLOW)), not wrong, wrong)
    qblind.set_on(True)
    forms = [qblind.refusal(['text', 'RenderFrame'], q.VERBS, q.bare_ours), qblind.refusal(['screens', '--input', 'x'], q.VERBS, q.bare_ours),
             qblind.refusal(['--json', 'find', 'x'], q.VERBS, q.bare_ours)]
    qblind.set_on(False)
    ck('the other forms of text / screens and a leading option are refused', all(forms), forms)
    for argv in ALLOWED_CASES:
        rc1, blind = run(argv, True)
        ck(f'{" ".join(argv[:3])}: allowed under the switch, no label of ours', rc1 in (0, None) and 'REFUSED' not in blind and not leaks(blind),
           f'rc={rc1} leaks={leaks(blind)}\n{blind[:800]}')
    # S115 QBLIND: the refused calls (rc 2, the REFUSED line, nothing of the library); multi refuses the question, answers the rest
    for argv in REFUSED:
        rc1, blind = run(argv, True)
        ok = 'REFUSED (blind switch' in blind and not leaks(blind) and 'docs:' not in blind and '== find' not in blind
        if argv[0] == 'multi':
            ok = ok and (len(argv) < 3 or 'sub_%08X  0x' % F in blind)      # the decomp question beside the refused one is answered
        else:
            ok = ok and rc1 == 2
        ck(f'{" ".join(argv[:3])}: refused under the switch', ok, f'rc={rc1}\n{blind[:1500]}')
    for argv in PLAIN_ANSWERS:
        rc0, plain = run(argv, False)
        ck(f'{" ".join(argv[:3])}: answered without the switch', 'REFUSED' not in plain and len(plain) > 40, f'rc={rc0}\n{plain[:600]}')
    # the environment form, the process binding and the raw readers of the store builders
    qblind.set_on(False)
    os.environ[qblind.ENV] = '1'
    ck('WWE_Q_BLIND=1 alone does not make an importing tool blind (only q.main takes it)', not qblind.on() and len(q.load_db_entries()) > 2)
    qblind.take([])
    ck('q.main takes WWE_Q_BLIND=1: the loaders answer empty', qblind.on() and q.load_db_entries() == [] and q.load_claims() == [],
       (len(q.load_db_entries()), len(q.load_claims())))
    ck('store builders read raw under the switch', any(e.get('name') == PDB_F for _a, _f, e in q.load_db_entries(raw=True))
       and any(PCLAIM in str(r.get('claim')) for r in q.load_claims(raw=True)))
    ck('docs gates: no doc line under the switch', q.docs_mentions(F) == [] and q.documented_in(F) == [])
    os.environ.pop(qblind.ENV, None)
    qblind.set_on(False)
    ck('docs without the switch: F is documented', bool(q.docs_mentions(F)) and bool(q.documented_in(F)))
    argv = qblind.take(['fn', 'sub_X', '--blind'])
    ck('take strips --blind and exports the variable for child q processes', argv == ['fn', 'sub_X'] and os.environ.get(qblind.ENV) == '1' and qblind.on())
    os.environ.pop(qblind.ENV, None)
    qblind.set_on(False)
    # S111 QBLIND review: a per-process name map built by an earlier question (q multi "field X" "field X --blind") is not printed by a later blind one
    import qfield
    named = qfield.fname(G)
    qblind.set_on(True)
    blind_name = qfield.fname(G)
    qblind.set_on(False)
    ck('qfield.fname: the db name without the switch, the index name only under it (its map built before the switch)',
       '(' in named and blind_name == 'sub_%08X' % G, (named, blind_name))
    # S111 QBLIND review: the label sources q look's fact / obj / struct parts read from the files themselves (not through q's loaders)
    import qfact
    import qfactkey
    import qobj
    plain = (len(qobj.load_all_claims()), len(qfactkey.load_typed()), len(qfact.documented_in(F)))
    qblind.set_on(True)
    blind = (len(qobj.load_all_claims()), len(qfactkey.load_typed()), len(qfact.documented_in(F)))
    qblind.set_on(False)
    ck('file readers of the claims / docs (qobj.load_all_claims, qfactkey.load_typed, qfact.documented_in): rows without the switch, none under it',
       all(plain) and blind == (0, 0, 0), (plain, blind))
    print(f'qblind_selftest: {len(FAILS)} failed' + (': ' + ', '.join(FAILS) if FAILS else ''))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
