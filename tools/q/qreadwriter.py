r"""qreadwriter (S111 lane PAGEBUNDLE): `q read system NAME --writer` = the COMPLETE input a page writer (.claude\agents\system-writer.md) needs, one file-sized output.

The normal `q read system NAME` caps the lodged claims at qclaimview.CAP rows and cuts each at LINE_CHARS; a page writer then missed settled facts
(render100_targets_post showed 12 of 71 claims and re-listed questions R100_B5 had answered). --writer has NO cap and NO line cut. It holds:
  header      counts: units, readings, claims (live / struck), open rows (open / closed)
  the stored page            (qreadsys.stored_page)
  per member unit            its best reading (qreadbest via qreadsys.latest_units): purpose, confidence, system, because, missing, fun;
                             then EVERY live claim of the unit in full: mark, function, claim, note, date; superseded rows STRUCK (`~~ ... ~~`)
  the open rows of the page  (qreadopen: the rows of its `Next to read or observe:` list; a closed row says closed + the note / claim or why)
No second reader: members = qclaimview.page_units, claims = qclaimview.live / rows_in_units / line(full=True), readings = qreadsys.latest_units.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qclaimview  # noqa: E402
import qreadsys  # noqa: E402

PLANT = ''      # selftest only: 'cap' = the planted twin with the OLD caps (CAP rows per page, LINE_CHARS per row) that must FAIL the completeness checks


def _claim_line(r):
    s = qclaimview.line(r, full=(PLANT != 'cap'))
    return s


def open_rows(c, name):
    """the open-list rows (qreadopen.collect, with status) of the page NAME"""
    import qreadopen
    return [r for r in qreadopen.with_status(qreadopen.collect(c), qreadopen.status_map(c)) if name in r['pages']]


def writer_text(c, name, rows, unit_of, units=None):
    """the --writer text of page NAME. c: read.s2.db; rows: every claim row (qclaimview.all_rows); unit_of: qclaimview.unit_index(); units: units.s1.db or None"""
    lat = qreadsys.latest_units(c)
    members = sorted(qclaimview.page_units(c, name))
    inpage = qclaimview.rows_in_units(rows, members, unit_of)
    keep, nstruck = qclaimview.live(inpage)
    qclaimview.file_dates(inpage)
    kept = {id(r) for r in keep}
    orows = open_rows(c, name)
    nopen = sum(1 for r in orows if r['status'] == 'open')
    page = qreadsys.stored_page(c, name)
    out = ['WRITER INPUT: %s' % name,
           'counts: %d units, %d readings, %d claims (%d live, %d superseded struck), %d open rows (%d open, %d closed)'
           % (len(members), sum(1 for u in members if u in lat), len(inpage), len(keep), nstruck, len(orows), nopen, len(orows) - nopen),
           'Every claim below is a lodged claim of a unit of this page, in full, none left out. A question a [C] claim here answers is NOT open.',
           'A reading is a model reader\'s reading of a tool-made fact sheet: a lead. A claim is a probe\'s: [C] checked, [L] lead, [U] unchecked (` rev` = reviewed).',
           '', '== THE STORED PAGE', page.rstrip('\n') if page else 'no page yet (no stored page of this name: write it from the units below)', '']
    import qreadnew     # S111 PRERUN: what is newer than the stored page, then the units in page order
    out += qreadnew.new_since_lines(qreadnew.compute(c, name, inpage, members, unit_of, lat))
    out += qreadnew.skeleton_lines(members, lat, inpage, unit_of)
    for u in members:
        a = lat.get(u)
        rng = ''
        r = units.execute('select lo,hi,n_funcs from unit where unit_id=?', (u,)).fetchone() if units is not None else None
        if r:
            rng = ', 0x%08X..0x%08X, %d funcs' % r
        out.append('## unit %d%s' % (u, rng))
        if a:
            out.append('reading: %s' % a['purpose'])
            # S115: the batch name says WHICH reading this is (a *correct* batch = a verifier's checked reading, qreadbest tier 1); without it the
            # tron page writers could not tell a verified reading from a first pass and reported "0 troncorrect in the input"
            out.append('confidence: %s   system: %s   read %s by %s   batch %s' % (a['confidence'], a['system'] or '(not stated)', a['when'], a['model'] or '?',
                                                                            a['batch'] or '?'))
            import qreadbest
            out.append('trust: %s' % qreadbest.trust({'batch': a['batch'], 'model': a['model']}))
            out.append('because: %s' % a['because'])
            out.append('fun: %s' % (a['fun'] or 'none'))
            out.append('missing: %s' % a['missing'])
        else:
            out.append('reading: none stored (a recorded member with no reading)')
        mine = qclaimview.newest_first(qclaimview.rows_in_units(inpage, [u], unit_of))
        if PLANT == 'cap':
            mine = mine[:qclaimview.CAP]
        out.append('claims (%d live, %d struck):' % (sum(1 for x in mine if id(x) in kept), sum(1 for x in mine if id(x) not in kept)))
        for x in mine:
            out.append('  ' + (_claim_line(x) if id(x) in kept else '~~ %s ~~ [SUPERSEDED by %s]' % (_claim_line(x), x.get('supersedes') or 'a newer note')))
        if not mine:
            out.append('  (none lodged)')
        out.append('')
    out.append('== OPEN ROWS of %s (%d open, %d closed)' % (name, nopen, len(orows) - nopen))
    for r in orows:
        a = r.get('answer') or {}
        tag = {'open': 'OPEN', 'answered': 'CLOSED answered', 'unreachable': 'CLOSED unreachable'}.get(r['status'], r['status'])
        out.append('- %s #%d %s [%s] %s' % (tag, r['n'], r['key'], r['kind'], r['text']))
        if r['status'] == 'answered':
            out.append('    answered by: %s / %s' % (a.get('note'), a.get('claim')))
        elif r['status'] == 'unreachable':
            out.append('    unreachable: %s' % a.get('why'))
    if not orows:
        out.append('(none)')
    return '\n'.join(out) + '\n'
