r"""selftest of q rjoin: py -I tools\q\qrjoin_selftest.py
(1) a fixture tree whose renderer function cites a game function turns that function's unit from GAP into paired, and removing the citation turns it back (the planted twin);
(2) the ranking and status helpers on synthetic rows; (3) the real join: a known paired unit (0x82C13C88) shows its ours.
Reads the real index (no write beyond the fixture's own cache)."""
import contextlib
import io
import json
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qrjoin  # noqa: E402

FAILS = []


def check(ok, what):
    print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        FAILS.append(what)


def run(args):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = qrjoin.main(args)
    return rc, buf.getvalue()


def write_fixture(root, cite):
    d = os.path.join(root, 'src', 'renderer_fix')
    os.makedirs(d, exist_ok=True)
    body = ['// fixture', 'namespace fix {', 'int DrawThing(int x) {']
    if cite is not None:
        body.append('  // mirrors sub_%08X: the same draw loop' % cite)
    body += ['  return x + 1;', '}', '}  // namespace fix', '']
    with open(os.path.join(d, 'draw_thing.cpp'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(body))


def main():
    # helpers
    check(qrjoin.status_of({}) == 'GAP', 'no pair = GAP')
    check(qrjoin.status_of({('a', 'f'): 'SEAM'}) == 'SEAM', 'seam only = SEAM (apart from a pairing)')
    check(qrjoin.status_of({('a', 'f'): 'SEAM', ('b', 'f'): 'CITES', ('c', 'f'): 'WATCHES'}) == 'WATCHES', 'best precise relation wins')
    check(qrjoin.kind_of_name('D3DDevice_SetTexture') == 'texture' and qrjoin.kind_of_name('xyz') == '?', 'kind of a D3D name')
    tmp = tempfile.mkdtemp(prefix='rjoin_fix_')
    try:
        write_fixture(tmp, None)
        rc, out = run(['--json', '--root', tmp])
        j = json.loads(out)
        gaps = [x for x in j['units'] if not x['layer'] and x['status'] == 'GAP' and x['calls'] and x['top']]
        check(rc == 0 and len(gaps) > 100, 'fixture without a citation: every render unit is a GAP (%d gap units)' % len(gaps))
        tgt = gaps[0]
        write_fixture(tmp, tgt['top'])
        rc, out = run(['--json', '--root', tmp])
        j2 = json.loads(out)
        now = [x for x in j2['units'] if x['unit'] == tgt['unit']][0]
        check(now['status'] in ('MIRRORS', 'WATCHES', 'CITES') and any('DrawThing' in o[0] for o in now['ours']),
              'planted citation of %08X: unit %d GAP -> %s, ours %s' % (tgt['top'], tgt['unit'], now['status'], [o[0] for o in now['ours']]))
        write_fixture(tmp, None)
        rc, out = run(['--json', '--root', tmp])
        j3 = json.loads(out)
        back = [x for x in j3['units'] if x['unit'] == tgt['unit']][0]
        check(back['status'] == 'GAP', 'planted twin: the pair removed turns unit %d back into a GAP' % tgt['unit'])
        rc, out = run(['--ours', '--root', tmp])
        check('DrawThing' in out, '--ours lists the fixture function that mirrors nothing')
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    # S111 QMISS7: --unit N --targets (planted index, then the E2SHARED unit)
    import sqlite3
    import qrjoin_targets
    ix = sqlite3.connect(':memory:')
    ix.executescript('create table funcs(addr integer primary key, size integer); create table edges(src integer, dst integer, kind text);')
    ix.executemany('insert into funcs values (?,?)', [(0x82CEBA60, 12), (0x82CFCDD0, 2848), (0x82CA87B8, 4)])
    ix.executemany('insert into edges values (?,?,?)', [(0x82CEBA60, 0x82C79530, 'tail'), (0x82CA87B8, 0x82CA76F8, 'tail'), (0x82200000, 0x82CEBA60, 'call'), (0x82200010, 0x82CEBA60, 'call'),
                                                       (0x82200010, 0x82CFCDD0, 'call'), (0x82300000, 0x82CEBA60, 'call')])
    unit = {'unit': 7, 'targets': [0x82CEBA60, 0x82CFCDD0], 'funcs': [{'f': 0x82200000}, {'f': 0x82200010}]}
    rs = qrjoin_targets.rows(unit, ix, None, 0x82CA0000, 0x82D00000, lambda t: '')
    by = {r['addr']: r for r in rs}
    check(rs[0]['addr'] == 0x82CEBA60 and by[0x82CEBA60]['sites'] == 2 and by[0x82CFCDD0]['sites'] == 1, 'targets: sites counted from the unit\'s own functions only (82300000 is not a member), most-called first')
    check(by[0x82CEBA60]['thunk'].startswith('thunk out of the layer') and by[0x82CEBA60]['size'] == 12 and by[0x82CFCDD0]['thunk'] == '', 'targets: the 12-byte tail call of memset is flagged a thunk, the 2848-byte target is not')
    rc, out = run(['--unit', '26230', '--targets'])
    check(rc == 0 and '82CEBA60' in out and 'THUNK: thunk out of the layer to sub_82C79530' in out and '82CFCDD0' in out and 'xg (alloc, high)' in out,
          'real: unit 26230 --targets lists sub_82CEBA60 (THUNK, qxdk span label) and sub_82CFCDD0 (xg, high)')
    # the real join
    rc, out = run(['--json'])
    j = json.loads(out)
    hit = [x for x in j['units'] if any(f['f'] == 0x82C13C88 for f in x['funcs'])]
    check(len(hit) == 1 and hit[0]['status'] == 'MIRRORS' and hit[0]['ours'], 'real join: 0x82C13C88 is in a paired unit with ours')
    s = qrjoin.summarize(j['units'])
    check(s['paired'] + s['gap'] + s['seam_only'] == s['body'], 'summary: paired + gap + seam-only = render-calling units')
    print('FAILED %d' % len(FAILS) if FAILS else 'rjoin selftest: all ok')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
