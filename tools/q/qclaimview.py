r"""qclaimview (S111 lane CLAIMSINMAP): the lodged claims (db\claims\*.json) shown where the maps are read.

Probes re-derived what earlier probes had settled because the maps did not show the settled claims. This module is the ONE reader the maps use:

  q read unit N | ADDR      the claims whose function / address lies in the unit, and per page of that unit the staleness line   (qreadmembers.main)
  q read system NAME        the claims in the page's member units + "page text predates N claims (newest DATE)"                    (qreadsys.main)
  q brief                   a `claims` call: the claims of every function / address lead, one block, capped                         (qbrief.plan)
  q fn / q look             "claims: N lodged; newest: ..." above the rows (rows from q.load_claims, superseded hidden)             (q.print_fn)
  py -I tools\q\qclaimview.py leads ADDR [ADDR ..] [--cap N] [--all]     the brief's call, runnable alone

A row = one claim of a note (mark C / L / U, `rev` = the computed reviewed mark of tools\handback\rev_mark.py). A row another note's row `supersedes`
(`supersedes: NOTE +0xOFF`, the same column qfactcard strikes) is hidden unless --all. The date of a row is the date its claims file was first
committed (git), else the file's mtime: an uncommitted file is "today".
"""
import bisect
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

CAP = 12            # rows printed under a unit / page / lead block
LINE_CHARS = 210
_ROWS = []          # injected rows (selftest) or [] = q.load_claims()
_DATES = {}         # cache: claims file ('claims/x.json') -> 'YYYY-MM-DD HH:MM:SS'
PLANT = ''          # selftest only: 'show_superseded' = the planted twin that must FAIL the hidden-row check


def set_rows(rows):
    _ROWS[:] = [rows] if rows is not None else []


def all_rows():
    import q
    import qholdout
    rows = _ROWS[0] if _ROWS else q.load_claims()
    return [r for r in rows if not qholdout.row_excluded(r)] if qholdout.stems() else rows


def addr_of(r):
    """the function a row is about (its `function`, else its `address`), as an int, or None"""
    for k in ('function', 'address'):
        try:
            return int(str(r.get(k)), 16)
        except (TypeError, ValueError):
            pass
    return None


def _stem(note):
    return os.path.splitext(os.path.basename(str(note or '?').replace('\\', '/')))[0]


def _sess(r):
    m = re.search(r'/s(\d+)/', str(r.get('note') or '').replace('\\', '/')) or re.search(r's(\d+)_', str(r.get('file') or ''))
    return int(m.group(1)) if m else 0


def file_dates(rows):
    """{file: 'YYYY-MM-DD HH:MM:SS'}: the commit that first added each claims file (one git call), else the file's mtime"""
    need = {r.get('file') for r in rows if r.get('file') and r.get('file') not in _DATES and not r.get('_date')}
    if need:
        import q
        try:
            out = subprocess.run(['git', '-C', q.REPO, 'log', '--name-only', '--format=@%cd', '--date=format:%Y-%m-%d %H:%M:%S', '--', 'db/claims'],
                                 capture_output=True, text=True, timeout=25).stdout
        except (OSError, subprocess.SubprocessError):
            out = ''
        cur = None
        for ln in out.splitlines():           # newest commit first: the last sighting of a file is the commit that added it
            if ln.startswith('@'):
                cur = ln[1:]
            elif ln.startswith('db/claims/') and cur:
                _DATES['claims/' + ln.rsplit('/', 1)[-1]] = cur
        for f in need:
            if f not in _DATES:
                try:
                    _DATES[f] = time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(os.path.getmtime(os.path.join(q.REPO, 'db', f))))
                except OSError:
                    _DATES[f] = ''
    return _DATES


def date_of(r):
    return str(r.get('_date') or _DATES.get(r.get('file'), ''))


def _about(r):
    """what a row is about: its function, else its address (the key a `supersedes` strikes within)"""
    return str(r.get('function') or r.get('address') or '').lower()


def live(rows, show_all=False):
    """-> (rows not superseded, number struck). A row naming `supersedes: NOTE ...` strikes the rows of that note that are older (session, then order)
    and are about the SAME function (a data row: the same address): a unit / page / leads block holds many functions, and the old note's rows on
    the others are not what the new row corrects (S111 CLAIMCLASH review)."""
    if show_all or PLANT == 'show_superseded':
        return list(rows), 0
    struck = set()
    for i, r in enumerate(rows):
        sup = str(r.get('supersedes') or '').split()
        if not sup:
            continue
        stem = _stem(sup[0])
        for j, o in enumerate(rows):
            if j != i and _stem(o.get('note')) == stem and _stem(r.get('note')) != stem and _sess(o) <= _sess(r) and _about(o) == _about(r):
                struck.add(j)
    return [r for j, r in enumerate(rows) if j not in struck], len(struck)


def newest_first(rows):
    return sorted(rows, key=lambda r: (date_of(r), _sess(r)), reverse=True)


def _roads_of(a):
    """'match|editor:create_arena' for the function (tools\\q\\qroads.py), '' when none known / no index; never raises"""
    if a is None:
        return ''
    try:
        import qroads
        return qroads.short_of(a)
    except Exception:
        return ''


def line(r, full=False):
    """one row as text; cut at LINE_CHARS unless full (q read system NAME --writer: no line cut)"""
    a = addr_of(r)
    fn = str(r.get('function') or '')
    off = r.get('offset')
    where = ('sub_%08X' % int(fn, 16) if re.fullmatch(r'0x[0-9A-Fa-f]+', fn) else ('0x%08X' % a if a is not None else '?'))
    if off not in (None, '0x0', ''):
        where += ' +' + str(off)
    rd = _roads_of(a)
    if rd:
        where += ' {roads: %s}' % rd           # S111 ROADTAG: the road(s) of the function, next to the claim
    mark = str(r.get('mark') or '?') + (' rev' if r.get('rev') else '')
    s = '[%s] %s %s (%s, %s)' % (mark, where, ' '.join(str(r.get('claim') or '').split()), _stem(r.get('note')), date_of(r)[:10] or '?')
    return s if full or len(s) <= LINE_CHARS else s[:LINE_CHARS - 3] + '...'


def block(rows, title, more_call, cap=CAP, show_all=False):
    """printed lines of `rows` (newest first, superseded hidden): a count line, <= cap rows, 'N more: CALL'. [] when there is nothing"""
    rows, nstruck = live(rows, show_all)
    if not rows and not nstruck:
        return []
    file_dates(rows)
    rows = newest_first(rows)
    marks = {}
    for r in rows:
        marks[r.get('mark')] = marks.get(r.get('mark'), 0) + 1
    head = '%s: %d lodged claims (%s)%s' % (title, len(rows), ' '.join('%s %d' % kv for kv in sorted(marks.items(), key=lambda kv: str(kv[0]))),
                                            '; %d superseded hidden (%s)' % (nstruck, more_call + ' --all') if nstruck else '')
    out = [head]
    shown = rows if show_all or cap <= 0 else rows[:cap]
    out.extend('  ' + line(r) for r in shown)
    if len(rows) > len(shown):
        out.append('  ... %d more: %s --all' % (len(rows) - len(shown), more_call))
    return out


def one_liner(rows):
    """q fn's header: 'claims: N lodged; newest: <row line>' over the live rows, '' when none"""
    rows, nstruck = live(rows)
    if not rows:
        return ''
    file_dates(rows)
    return 'claims: %d lodged%s; newest: %s' % (len(rows), ' (%d superseded hidden)' % nstruck if nstruck else '', line(newest_first(rows)[0]))


# ------------------------------------------------------------------ units and pages
def unit_index(con=None):
    """-> unit_of(addr) -> unit id or None, from units.s1.db (`unit` table: lo, hi = the first and last function start)"""
    if con is None:
        import qunits
        con = qunits.open_units()
    rs = sorted(con.execute('select lo,hi,unit_id from unit'))
    los = [r[0] for r in rs]

    def unit_of(a):
        i = bisect.bisect_right(los, a) - 1
        if i < 0:
            return None
        nxt = los[i + 1] if i + 1 < len(los) else rs[i][1] + 0x10000
        return rs[i][2] if a <= rs[i][1] + 0x10000 and a < nxt else None
    return unit_of


def rows_in_units(rows, units, unit_of):
    units = set(units)
    out = []
    for r in rows:
        a = addr_of(r)
        if a is not None and unit_of(a) in units:
            out.append(r)
    return out


def stale_line(name, page_when, rows):
    """'page text predates N claims (newest DATE)': the live rows of the page dated after the page was written. '' when none / no date"""
    if not page_when:
        return ''
    rows, _n = live(rows)
    file_dates(rows)
    newer = [r for r in rows if date_of(r) > page_when]
    if not newer:
        return ''
    return '%s: page text predates %d claims (newest %s)' % (name, len(newer), max(date_of(r) for r in newer))


def page_units(c, name):
    """the member units of a stored page: recorded members + units whose reading says this system (qreadsys.belonging)"""
    import qreadsys
    s = set(qreadsys.members(c).get(name, {}))
    s |= qreadsys.belonging(c).get(name, set())
    return s


def page_when(c, name):
    r = c.execute('select when_ from system_read where system=? order by id desc limit 1', (name,)).fetchone()
    return r[0] if r and r[0] else ''


def unit_lines(c, unit, pages, rows, unit_of, show_all=False):
    """`q read unit` after a unit's pages line: that unit's claims, and per page the staleness line. pages: [name]"""
    out = block(rows_in_units(rows, [unit], unit_of), 'unit %d' % unit, 'py tools\\q\\q.py read unit %d' % unit, show_all=show_all)
    for p in pages:
        s = stale_line(p, page_when(c, p), rows_in_units(rows, page_units(c, p), unit_of))
        if s:
            out.append(s)
    return out


def page_lines(c, name, rows, unit_of, show_all=False):
    """`q read system NAME` after the stored page: staleness + the claims in the page's member units"""
    inpage = rows_in_units(rows, page_units(c, name), unit_of)
    out = []
    s = stale_line(name, page_when(c, name), inpage)
    if s:
        out.append(s)
    out.extend(block(inpage, 'page %s' % name, 'py tools\\q\\q.py read system %s' % name, show_all=show_all))
    return out


# ------------------------------------------------------------------ leads (q brief)
RX_LEAD = re.compile(r'(?:sub_|0x)([0-9A-Fa-f]{8})$')


def lead_addrs(tokens):
    out = []
    for t in tokens:
        m = RX_LEAD.fullmatch(t)
        if m and int(m.group(1), 16) not in out:
            out.append(int(m.group(1), 16))
    return out


def leads_lines(addrs, rows, cap=CAP * 3, show_all=False, call=''):
    """the claims whose function / address is one of the leads, grouped in one block, newest first"""
    hit = [r for r in rows if addr_of(r) in addrs or any(str(r.get(k) or '').lower() in ('0x%08x' % a for a in addrs) for k in ('address', 'function'))]
    out = block(hit, 'claims on the %d leads' % len(addrs), call or 'py -I tools\\q\\qclaimview.py leads ' + ' '.join('0x%08X' % a for a in addrs),
                cap=cap, show_all=show_all)
    return out or ['claims on the %d leads: none lodged (db\\claims has no row on them)' % len(addrs)]


def main(argv):
    if not argv or argv[0] != 'leads':
        print(__doc__)
        return 2
    show_all = '--all' in argv
    cap = CAP * 3
    toks = []
    i = 1
    while i < len(argv):
        if argv[i] == '--cap' and i + 1 < len(argv):
            cap = int(argv[i + 1])
            i += 2
            continue
        if not argv[i].startswith('--'):
            toks.append(argv[i])
        i += 1
    addrs = lead_addrs(toks)
    if not addrs:
        print('claims: no function / address lead given')
        return 0
    print('\n'.join(leads_lines(addrs, all_rows(), cap=cap, show_all=show_all)))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
