"""Self-test of the D3D API-name column of `q lib` (qlibapi.py, S111 QMISS6): `py -I tools/q/qlibapi_selftest.py`   (0 game runs)

A. every row's source: the anchor phrase and the address stand on ONE line of the cited doc (the real docs of this checkout); a planted row whose anchor is
   not on the address's line, a missing source and a planted doc with the name on another line are each caught (the twin must FAIL the check).
B. the rows on the E1THREAD addresses: sub_82CAB6C8 = SetGammaRamp (source E1THREAD); sub_82CBABB0 / sub_82CBACA0 (the present path's ramp emitters, which no doc
   names by an API name) stay unnamed; a function nobody named is unnamed.
C. (when the q index is here) `q lib sub_82CAB6C8` prints the XDK label AND the API name line; before this lane it printed the label only.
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
import qlibapi  # noqa: E402

FAILS, TWINS = [], []


def check(name, cond, detail=''):
    if cond:
        print('ok   ' + name)
    else:
        FAILS.append(name)
        print('FAIL %s %s' % (name, detail))


def twin(name, wrong_holds):
    """a planted wrong expectation: it must be False"""
    if wrong_holds:
        TWINS.append(name)
        print('TWIN NOT CAUGHT ' + name)
    else:
        print('ok   twin %s (the wrong expectation fails)' % name)


def main():
    bad = qlibapi.check_sources()
    check('A real docs: every row\'s anchor and address share one line of its source (%d rows)' % len(qlibapi.ROWS), bad == [], str(bad))
    tmp = tempfile.mkdtemp(prefix='qlibapi_')
    try:
        os.makedirs(os.path.join(tmp, 'docs', 'native', 'd3d'))
        with open(os.path.join(tmp, 'docs', 'native', 'd3d', 'B_d3d_api.md'), 'w', encoding='utf-8') as f:
            f.write('| SetTexture | `0x82CA8B40` | x |\n| SetStreamSource (op 14, `0x82BB4180`) | y |\n| SetIndices (op 12) |\n`0x82CAB570`\n')
        bad = qlibapi.check_sources(tmp)
        check('A planted doc: the name on one line and the address on the next line is a bad row', any('SetIndices' in b for b in bad), str(bad))
        check('A planted doc: a row whose address is not on the anchor line is a bad row', any('SetStreamSource' in b for b in bad), str(bad))
        check('A a source file that is missing is reported', any('is missing' in b for b in bad), str(bad))
        check('A planted doc: the row whose line holds both is accepted', not any('SetTexture' in b for b in bad), str(bad))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    r = qlibapi.lookup(0x82CAB6C8)
    check('B sub_82CAB6C8 = SetGammaRamp, cited to the E1THREAD note', [x[0] for x in r] == ['SetGammaRamp'] and r[0][1].endswith('E1THREAD.md'), str(r))
    twin('B sub_82CAB6C8 is unnamed', qlibapi.lookup(0x82CAB6C8) == [])
    check('B sub_82CBABB0 (the ramp emitter on the present path) stays unnamed: no doc gives it an API name', qlibapi.lookup(0x82CBABB0) == [], str(qlibapi.lookup(0x82CBABB0)))
    check('B sub_82CBACA0 stays unnamed', qlibapi.lookup(0x82CBACA0) == [])
    check('B an unnamed function prints the dash line', qlibapi.lines_for(0x82CBABB0)[0].startswith('  API name: - '))
    twin('B sub_82CBABB0 is named', qlibapi.lookup(0x82CBABB0) != [])
    check('B every cited source is a path under docs\\ (cited by file and phrase, no line number)', all(f.startswith('docs\\') and ':' not in f.split('\\')[-1] for _a, _n, f, _k in qlibapi.ROWS), '')
    try:
        import qlib
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            qlib.main(['sub_82CAB6C8'])
        out = buf.getvalue()
        check('C q lib sub_82CAB6C8: the XDK label line AND the API name line', 'XDK library' in out and 'API name: SetGammaRamp' in out, out)
        twin('C the output has no API name line', 'API name' not in out)
    except Exception as ex:  # noqa: BLE001 - no q index / xdk db here
        print('SKIP C (%s: %s)' % (type(ex).__name__, str(ex)[:100]))
    print('qlibapi_selftest: %d failed, %d twins not caught' % (len(FAILS), len(TWINS)))
    return 1 if FAILS else 2 if TWINS else 0


if __name__ == '__main__':
    sys.exit(main())
