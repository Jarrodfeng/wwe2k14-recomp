r"""qreadbound (S112 lane TOPUPBOUND): a unit's top-up covers only the functions that are MEMBERS of that unit.

Why: `q topup` (qreadtopup.py) re-opened a unit for every function its newest reading named as missing or not read (qnotread.py). The readers keep naming
CALLEES that are members of OTHER units (RENDER100: unit 1483 asked for sub_827EC000, 9867 for sub_833293C8 / sub_8332A218, 10029 for sub_82B70CE0); each
round fetched a new outer ring and the unit never closed (open 39 -> 12 -> 12 over three rounds).

The bound, for a name of unit U's reading (unit membership: units.s1.db `units` (func, unit_id), qunits.UNITS_DB):
  a member of U, or of no unit at all (an orphan function)   U's business: it keeps U open (own())
  a member of another unit N                                  N's business, never keeps U open (elsewhere()):
                                                                N has a deep reading (qreadissued.classify 'deep'): closed, "read in unit N", listed on U's
                                                                sheet so the reader cites N's reading (`q read show N`)
                                                                N has none: an OUTER name, listed for the coverage report (`q topup` prints them)
Hooks: qreadtopup.open_names / unit_state (state, sheet functions, stuck lists), qreadtopup.compose / write / main (the sheet line and the listing),
qreadissued.classify (`notread` counts only own / orphan names, so coverage agrees with `q topup`).
Selftest (planted store and index): py -I tools\q\qreadbound_selftest.py
"""
import os
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

UNIT_OF = None      # a selftest plants a callable addr -> unit or None (the real units.s1.db is then not opened)
_CON = None         # the units.s1.db connection (read-only), False when there is no units table: every name is then an orphan (the old rule)
_CACHE = {}


def unit_of(a):
    """the unit whose member function a is, or None (an orphan, or no units table)"""
    global _CON
    if UNIT_OF is not None:
        return UNIT_OF(a)
    if a in _CACHE:
        return _CACHE[a]
    if _CON is None:
        import qunits
        try:
            _CON = sqlite3.connect('file:%s?mode=ro' % qunits.UNITS_DB.replace('\\', '/'), uri=True) if os.path.isfile(qunits.UNITS_DB) else False
        except sqlite3.Error:
            _CON = False
    r = None
    if _CON:
        try:
            r = _CON.execute('select unit_id from units where func=?', (a,)).fetchone()
        except sqlite3.Error:
            r = None
    _CACHE[a] = r[0] if r else None
    return _CACHE[a]


def own(addrs, uid):
    """the names that keep unit uid open: its own members and orphans (no unit), in order"""
    return [a for a in addrs if unit_of(a) in (None, uid)]


def notread(row):
    """the not-read names of a reading (qnotread.of_reading) that keep its own unit open"""
    import qnotread
    return own(qnotread.of_reading(row), row.get('unit_id'))


def deep_units(c):
    """the units counted deep-read on the read store c (qreadissued.classify 'deep'); empty when the store has no such tables yet"""
    import qreadissued
    try:
        return set(qreadissued.classify(c)['deep'])
    except sqlite3.OperationalError:
        return set()


def elsewhere(addrs, uid, deep):
    """[(addr, unit, 'read' | 'outer')] the names that are members of OTHER units; 'read' when that unit is in deep (deep_units), else 'outer'"""
    out = []
    for a in addrs:
        n = unit_of(a)
        if n is not None and n != uid:
            out.append((a, n, 'read' if n in deep else 'outer'))
    return out


def tag(a, n, kind):
    """one name of elsewhere() as the sheet and `q topup` show it"""
    if kind == 'read':
        return 'sub_%08X (read in unit %d: py tools\\q\\q.py read show %d)' % (a, n, n)
    return 'sub_%08X (unit %d, outer: that unit has no deep reading yet)' % (a, n)


def sheet_line(others):
    """the line a top-up sheet carries for elsewhere() names, or None"""
    if not others:
        return None
    return ('named by the earlier reading but members of OTHER units (not given here: cite the unit\'s reading, or say the name is outside this unit): %s'
            % ', '.join(tag(a, n, k) for a, n, k in others))


def report(c, units, deep, cap=40):
    """the coverage lines `q topup` prints: how many names the selection's latest readings give to OTHER units (elsewhere), and the outer ones per unit"""
    import qreadtopup
    rs = qreadtopup.readings(c, units)
    read, outer = 0, []
    for u in sorted(rs):
        e = elsewhere(qreadtopup.open_names(rs[u][-1], bound=False), u, deep)
        read += sum(1 for _a, _n, k in e if k == 'read')
        o = [(a, n) for a, n, k in e if k == 'outer']
        if o:
            outer.append((u, o))
    no = sum(len(o) for _u, o in outer)
    if not read and not no:
        return []
    lines = ['bound (qreadbound.py): %d name(s) of the latest readings are members of OTHER units and keep no unit open: %d read in their unit (it has a deep '
             'reading), %d outer (their unit has no deep reading) named by %d unit(s)' % (read + no, read, no, len(outer))]
    for u, o in outer[:cap]:
        lines.append('  outer, named by unit %d: %s' % (u, ' '.join('sub_%08X (unit %d)' % (a, n) for a, n in o)))
    if len(outer) > cap:
        lines.append('  ... %d more unit(s) with outer names (the first %d listed)' % (len(outer) - cap, cap))
    return lines
