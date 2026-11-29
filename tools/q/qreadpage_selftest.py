r"""selftest of qreadpage.py (S111 QMISS8): a page's RUN COVERAGE line, planted in memory.

Page = units 1 and 2 (funcs A, B, C). Writer rows: A writes x.h:10 and y.h:20 (both in the table: families ui, light); B writes z.h:30 (not in the table);
C is a copier whose caller is unknown on x.h:10 (nocaller=1: not counted) ; a row with func 0 (not counted); D (unit 3, outside the page) writes w.h:40
(not counted: another page's function). Twin: the page with no unit seen writing says so.
"""
import os
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qreadpage  # noqa: E402

FAIL = []


def check(name, cond, extra=''):
    print('%s %s %s' % ('ok  ' if cond else 'FAIL', name, extra))
    if not cond:
        FAIL.append(name)


A, B, C, D, E = 0x82000100, 0x82000200, 0x82000300, 0x82000400, 0x82000500
units = sqlite3.connect(':memory:')
units.execute('create table units(func integer, unit_id integer)')
units.executemany('insert into units values (?,?)', [(A, 1), (B, 1), (C, 2), (D, 3), (E, 4)])
seen = sqlite3.connect(':memory:')
seen.executescript('create table writers(file text, line integer, func integer, n_addrs integer, runs integer, via text, nocaller integer);'
                   'create table runs(run text, read_rows integer, store_rows integer, mtime integer, lr_dropped integer);')
seen.executemany('insert into writers values (?,?,?,?,?,?,?)', [
    ('x.h', 10, A, 1, 2, '', 0), ('y.h', 20, A, 1, 1, '', 0), ('z.h', 30, B, 1, 1, '', 0),
    ('x.h', 10, C, 1, 1, '', 1),            # a copier, caller unknown: not a writer of the page
    ('x.h', 10, 0, 1, 1, '', 0),            # no function name
    ('w.h', 40, D, 1, 1, '', 0)])           # a function of another page
seen.executemany('insert into runs values (?,?,?,?,?)', [('r1', 1, 1, 0, 0), ('r2', 1, 1, 0, 0)])
sites_t = {('x.h', 10): ['ui', True], ('y.h', 20): ['light', False], ('w.h', 40): ['arena', False]}

cov = qreadpage.page_coverage(units, seen, sites_t, {1, 2})
check('units / funcs of the page', cov['units'] == 2 and cov['funcs'] == 3, str(cov))
check('writer functions: A and B only (not the copier without a caller, not func 0, not another page)', cov['writer_funcs'] == 2, str(cov))
check('sites written: x.h:10, y.h:20, z.h:30', cov['sites'] == 3, str(cov))
check('by family: only the table sites, by their family', cov['by_family'] == {'ui': 1, 'light': 1} and cov['not_in_table'] == 1, str(cov))
check('runs from the runs table', cov['runs'] == 2, str(cov))
ln = qreadpage.line(cov)
check('the line says so', ln.startswith('RUN COVERAGE (2 recorded runs): 2 units, 3 funcs; 2 funcs seen writing 3 of our read sites; 2 of them in the feed table: '
                                        'light 1, ui 1; 1 reached by a run but not in the table.'), ln)
none = qreadpage.page_coverage(units, seen, sites_t, {4})
check('twin: a page none of whose functions was seen writing says so', none['sites'] == 0 and 'none of the page' in qreadpage.line(none), qreadpage.line(none))
other = qreadpage.page_coverage(units, seen, sites_t, {3})
check('twin: the other page gets its own site only', other['sites'] == 1 and other['by_family'] == {'arena': 1}, str(other))

sites_so = {**sites_t, ('y.h', 20): ['light', False, True]}     # S111 FEEDLOC2: y.h sits in a stream-only file
cs = qreadpage.page_coverage(units, seen, sites_so, {1, 2})
check('stream-only: one of the page\'s table sites is counted and named in the line (twin: sites_t without the flag says nothing)',
      cs['stream_only'] == 1 and '1 of the table sites are in stream-only files' in qreadpage.line(cs) and cov['stream_only'] == 0
      and 'stream-only' not in ln, qreadpage.line(cs))

print('FAILED: %s' % ', '.join(FAIL) if FAIL else 'all ok')
sys.exit(1 if FAIL else 0)
