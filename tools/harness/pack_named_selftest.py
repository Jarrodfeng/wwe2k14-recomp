r"""Selftest of pack_named.py (S112 PACKPUSH): a fake q and a fake reading store; no game, no index.
    py -I tools\harness\pack_named_selftest.py
"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import pack_named as P  # noqa: E402

KNOWN_UNITS = {13271, 25960, 730, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112}
KNOWN_FN = {'82B1B0C0', '823BD788'}
VT = {'821BB248'}
CALLS = []


def fake_q(args):
    CALLS.append(list(args))
    v = args[0]
    if v == 'screens' and '--screen' not in args and '--input' not in args:
        return 0, 'mode:caw    unknown   none\nlodge:title   unknown   none\nshown 2 of 2 screens\n'
    if v == 'screens':
        return 0, 'mode:caw    unknown   none   row\nshown 1 of 11\n'
    if v == 'unitfacts':
        u = int(args[1])
        if u not in KNOWN_UNITS:
            return 2, 'q: unknown unit'
        body = ['xdk.s1.db: loaded', '== unit %d  4 functions' % u, 'stored purpose: a page ' + 'x' * 300]
        for i in range(6):
            body += ['-- sub_8%07X  100B  shape logic' % (u * 16 + i), '   strings: none', '   reads: 0x83000000 u32', '   callers outside: none']
        body += ['== footer: unit %d' % u, 'page: menus']
        return 0, '\n'.join(body)
    if v == 'fn':
        k = args[1][4:]
        if k not in KNOWN_FN:
            return 2, 'q: not a function start'
        return 0, ('sub_%s  0x%s  size 100\n  shape: logic\n  claims: 1 lodged\n  claim: [C] it does X (claims/a.json)\n'
                   '  callers: 0 sites\n  data words pointing at it: 415: 0x82003190\n  coverage: ran in 3 of 23\n' % (k, k))
    if v == 'decomp':
        return 0, '; facts: 1 rows\nfields read:    [in_r3] u32\nfields written: [in_r3+8] u32\ncalls:          *indirect x2\nBODY LINE that must not appear\n'
    if v == 'vtable':
        k = args[1][2:].upper()
        return (0, 'vtable 0x%s: 3 slots\n  slot 0 -> sub_82000010' % k) if k in VT else (2, 'q: not a vtable')
    return 2, 'q: ?'


def fake_reader(uid):
    return ['reading [reader model, not a fact unless audited]: opus-5.5 batch b, confidence medium, audit RIGHT, system menus, 2 reading(s) stored',
            '  purpose: STORED-READING-%d' % uid]


def main():
    fails = []

    total = [0]

    def check(what, ok):
        total[0] += 1
        if not ok:
            fails.append(what)

    def fresh():
        CALLS.clear()
        return P.Cache(root=tempfile.mkdtemp(prefix='packnamed_'), stamp='t')
    t = P.block('Settle unit 13271 and sub_82B1B0C0 please', fake_q, fake_reader, fresh())
    check('unit 13271 and sub_82B1B0C0 get their facts with trust marks',
          '-- unit 13271  [tool: q unitfacts' in t and 'audit RIGHT' in t and '-- sub_82B1B0C0  [tool: q fn' in t)
    t = P.block('Settle unit 25960 and sub_823BD788, also 0x82B1B0C0', fake_q, fake_reader, fresh())
    check('unit facts with a source mark', '-- unit 25960  [tool: q unitfacts' in t)
    check('reading with its trust', 'opus-5.5' in t and 'audit RIGHT' in t and 'STORED-READING-25960' in t)
    check('fn facts with [C] claim and source', '-- sub_823BD788  [tool: q fn' in t and '[C] it does X' in t and '-- sub_82B1B0C0' in t)
    check('decomp header only, never the body', 'fields read' in t and 'BODY LINE' not in t)
    check('only 3 functions of a unit', t.count('-- sub_8') >= 3 and 'sub_8000' not in t.replace('sub_823BD788', ''))
    check('block is under the cap', len(t.encode('utf-8')) <= P.BYTE_CAP)
    # the unknown address and the vtable fallback
    t = P.block('look at sub_82000001 and 0x821BB248', fake_q, fake_reader, fresh())
    check('unknown address skipped', 'sub_82000001' not in t and '0x82000001' not in t)
    check('vtable fallback for a 0x82 table', '-- vtable 0x821BB248  [tool: q vtable]' in t)
    check('nothing named = nothing', P.block('fix the crowd flicker', fake_q, fake_reader, fresh()) == '')
    # blind
    for w in ('BLIND audit of unit 25960', 'READAUDIT unit 25960', 'run q --blind on sub_823BD788'):
        c = fresh()
        check('blind prompt gets nothing: ' + w, P.block(w, fake_q, fake_reader, c) == '' and not CALLS)
    # the byte cap cuts and lists
    t = P.block('units 100, 101, 102, 103, 104, 105, 106, 107 and sub_823BD788', fake_q, fake_reader, fresh(), byte_cap=4500)
    check('cap: size', len(t.encode('utf-8')) <= 4500)
    check('cap: cut list with the call', '== Cut from the named facts' in t and 'py tools\\q\\q.py unitfacts' in t)
    check('cap: the first named kept', 'unit 100 ' in t)
    # ranking: the most named comes first
    t = P.block('sub_82B1B0C0 ... unit 730 ... unit 730 again, unit 730 once more', fake_q, fake_reader, fresh())
    check('ranking by count', 0 <= t.find('-- unit 730') < t.find('-- sub_82B1B0C0'))
    # a range is expanded only a little, the rest listed
    t = P.block('units 100..112', fake_q, fake_reader, fresh())
    check('range: first ones', '-- unit 100 ' in t and '-- unit 103 ' in t and '-- unit 104 ' not in t)
    check('range: rest listed', 'units 104..112 (range not expanded)' in t)
    # the cache: a second block of the same names runs no q
    c = fresh()
    P.block('unit 25960 and sub_823BD788', fake_q, fake_reader, c)
    CALLS.clear()
    t2 = P.block('unit 25960 and sub_823BD788', fake_q, fake_reader, c)
    check('cache: second run calls no q', not CALLS and '-- unit 25960' in t2)
    # a screen name
    t = P.block('the page mode:caw looks wrong', fake_q, fake_reader, fresh())
    check('screen named', '-- screen mode:caw  [tool: q screens --mouse]' in t)
    # unit lists
    t = P.block('units 25960, 730 and sub_823BD788', fake_q, fake_reader, fresh())
    check('unit list: 25960 and 730', '-- unit 25960' in t and '-- unit 730' in t)
    print('pack_named selftest: %d of %d ok' % (total[0] - len(fails), total[0]))
    for f in fails:
        print('FAIL', f)
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
