r"""selftest of tools/q/qreadmembers.py (S111 PAGEUNITS): members recorded from a group text, the reverse lookup, a page stored with no members flagged,
the planted twin (the lookup of a neighbouring unit must NOT return the page)."""
import contextlib
import io
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import qread  # noqa: E402
import qreadmembers  # noqa: E402
import qreadsys  # noqa: E402

ANSWER = """## system: pg_a
explain: Page A explanation.
## system: pg_b
explain: Page B explanation.
"""
GROUP = "SYSTEM: x / a\n2 readings\n\n## unit 14167, 0x82BAAEE8..0x82BAAEE8, 1 funcs\npurpose: p\n\n## unit 14168, 0x1..0x2, 1 funcs\npurpose: q\n\n## unit 14167, dup\n"


def main():
    fails = []

    def check(ok, what):
        print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
        if not ok:
            fails.append(what)
    tmp = tempfile.mkdtemp(prefix='qreadmembers_')
    db = os.path.join(tmp, 'read.s2.db')
    g = os.path.join(tmp, 'a.txt')
    with open(g, 'w', encoding='utf-8') as fh:
        fh.write(GROUP)
    check(qreadmembers.units_in_bundle(GROUP) == [14167, 14168], 'units_in_bundle: the `## unit N` headers, once each, in order')
    qread.open_rw(db).close()
    r = qreadsys.store_system(ANSWER, 'm', db)
    check(r['parsed'] == ['pg_a', 'pg_b'] and r['no_members'] == ['pg_a', 'pg_b'], 'store: pages stored with no recorded members are flagged (%s)' % r)
    n = qreadmembers.record_from_files('pg_a', [g], db)
    check(n == 2, 'record_from_files: 2 units from the group text (%d)' % n)
    r = qreadsys.store_system(ANSWER, 'm', db)
    check(r['no_members'] == ['pg_b'], 'store: the page with members is no longer flagged, the other still is (%s)' % r['no_members'])
    c = qread.open_ro(db)
    check([p for p, _n, _v in qreadmembers.pages_of_unit(c, 14167)] == ['pg_a'] and qreadmembers.pages_of_unit(c, 14167)[0][1] == 2,
          'reverse lookup: unit 14167 -> pg_a with its 2 members')
    check(qreadmembers.pages_of_unit(c, 14166) == [] and qreadmembers.pages_of_unit(c, 14169) == [], 'planted twin: the neighbouring units 14166 / 14169 map to no page')
    check('member units: 2 recorded' in qreadsys.stored_page(c, 'pg_a') and 'member units: NONE' in qreadsys.stored_page(c, 'pg_b'),
          'system NAME prints the member count (or NONE)')
    c.close()
    # a fixed system name is exempt (its members are the units' own system field)
    r = qreadsys.store_system('## system: engine\nexplain: e.\n', 'm', db)
    check(r['no_members'] == [], 'a fixed system name is not flagged')
    # the command line: exit 2 on a flagged store, 0 on a clean one
    ans = os.path.join(tmp, 'ans.txt')
    with open(ans, 'w', encoding='utf-8') as fh:
        fh.write(ANSWER)
    real_rw, real_ro = qread.open_rw, qread.open_ro
    qread.open_rw = lambda path=None: real_rw(db)
    qread.open_ro = lambda path=None: real_ro(db)
    try:
        with contextlib.redirect_stdout(io.StringIO()) as buf:
            rc = qreadsys.main('store-system', [ans, '--model', 'm'])
        check(rc == 2 and 'NO MEMBERS: pg_b' in buf.getvalue(), 'store-system exits 2 and names the page with no members')
        with contextlib.redirect_stdout(io.StringIO()) as buf:
            rc = qreadsys.main('store-system', [ans, '--model', 'm', '--members', 'pg_b=' + g])
        check(rc == 0, 'store-system --members NAME=FILE records them and exits 0 (%d)' % rc)
    finally:
        qread.open_rw, qread.open_ro = real_rw, real_ro
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
