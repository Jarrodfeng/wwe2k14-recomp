r"""q read system NAME: the page's RUN COVERAGE line (S111 QMISS8, R100_B11's scratch join made a tool).

A stored page is a set of game units (read.s2.db system_unit). Our read sites are keyed by OUR source-file family, so a page has no feed bar row; its
link to our read sites is the functions of its units that the recorded runs (feedseen.s2.db `writers`) saw storing over a read site. This module is the
join, one line per page:

  RUN COVERAGE (8 recorded runs): 18 units, 667 funcs; 45 funcs seen writing 14 of our read sites; 3 of them in the feed table: arena 1, light 1, ui 1;
  11 reached by a run but not in the table.

Counted: writer rows with a named function and a known caller (func <> 0, nocaller = 0: the rule of qfeedseen.named_sites / the bundle's `observed writers`).
Not counted: a store row with no function name, a copier whose caller is unknown. `in the table` = the site is a site `q feed` lists (a non-reg row of
qfeed.collect), and its family is that row's family. Pure join: the caller hands the connections and the table's {(file, line): [family, static]}.
"""
import collections


def page_coverage(units, seen, sites_t, member_units):
    """-> dict(units, funcs, writer_funcs, sites, by_family {family: n}, not_in_table, runs) for the page whose units are member_units.
    units: a units.s1.db connection (table units(func, unit_id)); seen: a feedseen connection; sites_t: {(file, line): [family, ...]}."""
    mem = set(member_units)
    uof = {}
    for fn, u in units.execute('select func, unit_id from units'):
        if u in mem:
            uof[fn] = u
    writers, sites = set(), set()
    for fl, ln, fn in seen.execute('select file, line, func from writers where func<>0 and nocaller=0'):
        if fn in uof:
            writers.add(fn)
            sites.add((fl, ln))
    fam = collections.Counter(sites_t[k][0] for k in sites if k in sites_t)
    so = sum(1 for k in sites if k in sites_t and len(sites_t[k]) > 2 and sites_t[k][2])   # S111 FEEDLOC2: sites in stream-only files
    runs = seen.execute('select count(*) from runs').fetchone()[0]
    return {'units': len(mem), 'funcs': len(uof), 'writer_funcs': len(writers), 'sites': len(sites),
            'by_family': dict(fam), 'not_in_table': len(sites) - sum(fam.values()), 'runs': runs, 'stream_only': so}


def line(cov):
    """the one-line text of page_coverage's dict"""
    if cov['sites']:
        fams = ', '.join('%s %d' % (f, n) for f, n in sorted(cov['by_family'].items(), key=lambda kv: (-kv[1], kv[0]))) or 'none'
        tail = '%d of them in the feed table: %s; %d reached by a run but not in the table.' % (sum(cov['by_family'].values()), fams, cov['not_in_table'])
        if cov.get('stream_only'):
            tail += ' %d of the table sites are in stream-only files (the stream-free build cannot reach them).' % cov['stream_only']
    else:
        tail = 'none of the page\'s functions was seen writing a read site of ours.'
    return 'RUN COVERAGE (%s): %d units, %d funcs; %d funcs seen writing %d of our read sites; %s' % (
        ('%d recorded runs' % cov['runs']) if cov['runs'] else 'the recorded runs', cov['units'], cov['funcs'], cov['writer_funcs'], cov['sites'], tail)
