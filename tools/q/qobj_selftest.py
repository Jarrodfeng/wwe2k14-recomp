"""Self-test of `q obj ROOT` (qobj.py), S111 QOBJ-RM: `py -I tools/q/qobj_selftest.py [--real]`   (0 game runs)

A. The planted class of qstruct_selftest (an invented vtable 0x82200000, a constructor, a global, readers / writers), with lodged claims, doc
   pages and db names planted beside it:
     a claim that carries the constructor's address in its text    -> NAMED
     a claim about a function that reads +8, its text naming `+8`   -> ACCESS with the offset named
     a claim about the same function with no offset in its text     -> ACCESS (other)
     a claim about a function nothing in the layout touches         -> NOT listed
     a claim that carries only a DIFFERENT address                  -> NOT listed
   plus the typed field claim's name in the layout row, the pages naming the constructor, the db names of the object's addresses and the
   page text (`render`). Each check has its twin: the wrong expectation must FAIL.
B. (--real, ~2 min: it reads the game's listing through the q index; a machine without the index SKIPs) the two re-finds of the brief:
   `q obj g:0x8376AAF0` lists G+0 / +4 / +8 and the W3C claim about G+4 (sub_82919FF0, "a completed save load sets G+4"); `q obj 0x82037A18`
   (SmartMenu) lists the class's slots, the constructor sub_8283FE70 with its db name and the global 0x8392945C.
Exit 0 = all pass, 1 = a check failed, 2 = a planted twin was NOT caught.
"""
import contextlib
import io
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qobj  # noqa: E402
import qstruct_selftest as qs  # noqa: E402

FAILS, TWINS_MISSED = [], []
check, twin = qs.check, qs.twin
qs.FAILS, qs.TWINS_MISSED = FAILS, TWINS_MISSED


def planted():
    tmp = tempfile.mkdtemp(prefix='qobj_selftest_')
    try:
        S = qs.PlantSource(tmp)
        qs.plant(S)
        claims = [
            {'kind': 'field', 'key': 'vt:0x82200000+16', 'mark': 'C', 'name': 'planted_count', 'claim': 'the count', '_file': 'a.json'},
            {'address': f'0x{qs.CTOR:08X}', 'function': f'0x{qs.CTOR:08X}', 'mark': 'C', 'claim': 'the ctor builds the object', 'evidence': 'decomp', '_file': 'named.json'},
            {'address': f'0x{qs.S0:08X}', 'function': f'0x{qs.S0:08X}', 'mark': 'L', 'claim': 'slot 0 reads the word at +8 first', 'evidence': 'asm', '_file': 'offset.json'},
            {'address': f'0x{qs.S0:08X}', 'function': f'0x{qs.S0:08X}', 'mark': 'C', 'claim': 'slot 0 is a reader', 'evidence': 'asm', '_file': 'other.json'},
            {'address': '0x82109999', 'function': '0x82109999', 'mark': 'C', 'claim': 'a function nothing in the layout touches', '_file': 'stray.json'},
            {'address': '0x82108888', 'function': '0x82108888', 'mark': 'C', 'claim': 'names 0x82107777 only', 'evidence': 'sub_82107777', '_file': 'stray2.json'},
        ]
        pages = lambda a: [{'kind': 'system', 'file': 'docs\\systems\\planted.md', 'heading': 'Planted > The object', 'line': 7}] if a == qs.CTOR else []  # noqa: E731
        names = {qs.CTOR: 'planted_ctor', qs.G: 'g_planted'}
        d, parts = qobj.build(S, f'0x{qs.VT:08X}', None, claims=claims, names=names, pages_fn=pages)
        c = d['claims']
        got = lambda k: sorted(r['file'] for r in c[k])  # noqa: E731
        check('claims: the constructor-named claim and the typed field claim (key vt:0x82200000+16) are NAMED', got('named') == ['a.json', 'named.json'], str(got('named')))
        check('claims: the claim about a reader whose text names +8 is ACCESS with the offset', got('access_offset') == ['offset.json'], str(got('access_offset')))
        check('claims: the same reader without an offset in its text is ACCESS (other)', got('access_other') == ['other.json'], str(got('access_other')))
        every = got('named') + got('access_offset') + got('access_other')
        check('claims: the untouched function and the other address are not listed', 'stray.json' not in every and 'stray2.json' not in every, str(every))
        check('claims: the offset row says +8', c['access_offset'] and c['access_offset'][0]['offsets'] == [8], str(c['access_offset']))
        twin('claims: the stray function claim is listed', 'stray.json' in every)
        twin('claims: the other-address claim is NAMED', 'stray2.json' in got('named'))
        twin('claims: the no-offset reader claim names an offset', bool(c['access_other'] and c['access_other'][0]['offsets']))
        row16 = next((r for r in d['rows'] if r['off'] == 16), None)
        check('layout: the typed field claim names +16', row16 is not None and row16['name'] == '[C] planted_count', str(row16))
        check('names: the constructor and the global carry their db names', {x['addr']: x['name'] for x in d['addresses']}.get(f'0x{qs.CTOR:08X}') == 'planted_ctor'
              and {x['addr']: x['name'] for x in d['addresses']}.get(f'0x{qs.G:08X}') == 'g_planted', str(d['addresses']))
        check('names: the vtable is there as the root given', d['addresses'][0]['addr'] == f'0x{qs.VT:08X}' and d['addresses'][0]['role'].startswith('the root given'), str(d['addresses'][:2]))
        check('pages: the page naming the constructor is listed once, with its address', [p['file'] for p in d['pages']] == ['docs\\systems\\planted.md']
              and d['pages'][0]['addr'] == f'0x{qs.CTOR:08X}', str(d['pages']))
        twin('pages: a page for the vtable', any(p['addr'] == f'0x{qs.VT:08X}' for p in d['pages']))
        check('class: the planted class has 4 slots', d['class'] is not None and len(d['class']['slots']) == 4, str(d['class'] and len(d['class']['slots'])))
        d2, _p2 = qobj.build(S, f'0x{qs.VT:08X}', None, claims=claims, names=names, pages_fn=pages, want_class=False)
        check('class: --no-class leaves it out', d2['class'] is None)
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            qobj.render(d, parts, f'0x{qs.VT:08X}', 2, 2, 5)
        out = buf.getvalue()
        print(out)
        check('render: the five sections in order', [out.index(h) for h in ('== names', '== class', '== layout', '== claims', '== pages')] == sorted(
            out.index(h) for h in ('== names', '== class', '== layout', '== claims', '== pages')), out[:200])
        check('render: --limit 2 cuts the layout rows and says how many more', 'more field rows' in out, out)
        check('render: --claims-limit 2 cuts the claims and says so', '... 2 more claims' in out, out)
        twin('render: the stray claim text is printed', 'nothing in the layout touches' in out)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def real():
    try:
        import q as qmod
        import qdecomp
        con = qmod.connect(qmod.DB)
    except Exception as e:  # noqa: BLE001 - no q index on this machine: part B is skipped, said so
        print(f'SKIP B (no q index: {e})')
        return
    if not os.path.isdir(qdecomp.GEN):
        print('SKIP B (no generated/ tree)')
        return
    runs = {}
    for root in ('g:0x8376AAF0', '0x82037A18'):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = qobj.main([root, '--limit', '200', '--claims-limit', '500', '--pages-limit', '50'], con)
        runs[root] = (rc, buf.getvalue())
    rc, g = runs['g:0x8376AAF0']
    check('real g:0x8376AAF0 exits 0 and says it has no class', rc == 0 and 'no class' in g, g[:300])
    check('real g:0x8376AAF0: the layout rows G+0, +4 and +8', all(f'\n  +{o} ' in g for o in (0, 4, 8)), g[:600])
    check('real g:0x8376AAF0: W3C\'s claim about G+4 (sub_82919FF0) is listed with its offset',
          'M100_W3C' in g and 'a completed save load sets G+4' in g, '')
    twin('real g:0x8376AAF0: no claim is lodged about it', '== claims (db\\claims): 0 ' in g)
    rc, s = runs['0x82037A18']
    check('real 0x82037A18 exits 0 with the class, the constructor\'s db name and the global', rc == 0 and 'smart_menu_ctor' in s and '0x8392945C' in s
          and 'q class 0x82037A74: 4 slots' in s, s[:300])
    check('real 0x82037A18: the layout and the claims sections are filled', '== layout (q struct)' in s and 'SmartMenu' in s and 'names 0x8283FE70' in s, '')
    import qfact
    fn, close = qobj.pages_one_connection()      # S112 QOBJFAST: one connect for all addresses, the answers of qfact.documented_in
    addrs = (0x8283FE70, 0x82037A74, 0x8392945C, 0x82037A18, 0x82000001)
    same = all(fn(a) == qfact.documented_in(a) for a in addrs)
    close()
    check('real pages_one_connection: the same rows as qfact.documented_in, address by address', same, '')
    twin('real pages_one_connection: no address has a page', not any(qfact.documented_in(a) for a in addrs))


def main():
    planted()
    if '--real' in sys.argv:
        real()
    print(f'qobj_selftest: {len(FAILS)} failed, {len(TWINS_MISSED)} twins not caught')
    return 1 if FAILS else (2 if TWINS_MISSED else 0)


if __name__ == '__main__':
    sys.exit(main())
