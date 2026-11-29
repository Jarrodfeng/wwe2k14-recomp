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
LABELS = (PDB_F, PDB_G, PCLAIM, REAL_F, ROAD, API, 'documented in', 'doc: docs', 'claim:', 'db: ', 'g_sequence_owner')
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


def leaks(text):
    return [w for w in LABELS if w in text]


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
]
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
