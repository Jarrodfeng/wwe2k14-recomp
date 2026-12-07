r"""qreadmembers (S111 lane PAGEUNITS): the member units of a stored system page, and the reverse lookup.

A page stored with `q read store-system` must carry its member units (read.s2.db system_unit): the units of the bundle / group it was written from.
Only render100 and render100_texbuild had them; the other pages could be mapped from a unit only by parsing "unit N" out of their prose.

  q read members NAME=FILE[,FILE..] [NAME2=FILE ..]   record the units of the bundle/group text FILE (its `## unit N,` headers) as the members of NAME
                                                      (the newest replaces the older; also `store-system ANSWER --members NAME=FILE`)
  q read unit N | 0xADDR | sub_ADDR                   the stored pages holding that unit (the unit of a game function / address), each page's member count

`q read system NAME --from ..` records the members itself when it makes the bundle; store-system then finds them. A page stored with no recorded
members (and not one of the fixed systems, whose members are the units' own `system` field) is flagged: `NO MEMBERS` and exit 2.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import qread  # noqa: E402
import qreadsys  # noqa: E402

_HEAD = re.compile(r'^## unit (\d+)\b', re.M)


def units_in_bundle(text):
    """the unit ids of a bundle / group text, in order, once each: its `## unit N, 0x..` section headers"""
    out = []
    for m in _HEAD.finditer(text):
        u = int(m.group(1))
        if u not in out:
            out.append(u)
    return out


def record_from_files(name, files, path=None):
    """members of NAME = the units of FILES; -> count. Raises ReadError for an unreadable file or one with no unit section."""
    sel = []
    seen = set()
    for f in files:
        try:
            with open(f, encoding='utf-8', errors='replace') as fh:
                us = units_in_bundle(fh.read())
        except OSError as e:
            raise qread.ReadError('q read members: cannot read %s (%s)' % (f, e))
        if not us:
            raise qread.ReadError('q read members: %s holds no "## unit N" section: not a bundle / group' % f)
        for u in us:
            if u not in seen:
                seen.add(u)
                sel.append((u, 'group ' + os.path.splitext(os.path.basename(f))[0]))
    qreadsys.record_members(name, sel, path)
    return len(sel)


def parse_specs(args):
    """['NAME=F1,F2', ..] -> [(name, [files])]"""
    out = []
    for a in args:
        if '=' not in a:
            raise qread.ReadError('NAME=FILE[,FILE..] expected, got "%s"' % a)
        n, f = a.split('=', 1)
        if not re.fullmatch(r'[a-z0-9_]+', n) or not f:
            raise qread.ReadError('bad member spec "%s": NAME is [a-z0-9_]+, then =FILE[,FILE..]' % a)
        out.append((n, [x for x in f.split(',') if x]))
    return out


def count_members(c, name):
    try:
        return c.execute('select count(*) from system_unit where system=?', (name,)).fetchone()[0]
    except Exception:
        return 0


def without_members(names, path=None):
    """the stored non-fixed NAMES with no recorded member unit"""
    c = qread.open_ro(path)
    try:
        return [n for n in names if n not in qread.SYSTEMS and count_members(c, n) == 0]
    finally:
        c.close()


def pages_of_unit(c, unit):
    """[(page, member count, via)] every system whose recorded members hold UNIT"""
    out = []
    for sy, via in c.execute('select system, via from system_unit where unit_id=? order by system', (unit,)):
        out.append((sy, count_members(c, sy), via or ''))
    return out


def reading_lines(c, unit, show_all=False):
    """S111 QMISS7: the unit's stored reading (qread.unit_read: purpose, confidence, because, missing), newest first; only the newest unless show_all"""
    import qreadbest     # S115: the BEST reading first (the one maps and q read show use), not the newest, with its trust line
    ranked_rows = qreadbest.ranked(qreadbest.rows(c, unit))
    rows = [(r.get('purpose'), r.get('confidence'), r.get('because'), r.get('missing'), r.get('listing_needed'), r.get('batch'), r.get('model'),
             r.get('when_'), r.get('system')) for r in ranked_rows]
    if not rows:
        return ['  stored reading: none (q read show %d)' % unit]
    out = []
    for k, (p, cf, bc, ms, ln, b, m, w, sy) in enumerate(rows if show_all else rows[:1]):
        out.append('  stored reading%s: %s  model %s  batch %s' % ('' if k == 0 else ' (other)', w, m or '?', b or '?'))
        out.append('    trust: %s' % qreadbest.trust(ranked_rows[k]))
        out.append('    purpose: %s (%s)   system: %s' % (p, cf, sy or '(not stated)'))
        out.append('    because: %s' % bc)
        out.append('    missing: %s   listing needed: %s' % (ms, 'yes' if ln else 'no'))
        if k == 0:
            import qsettled      # S111 GAPCLOSE: a live [C] claim on a function of the unit denies the reading
            out.extend(qsettled.reading_flags(unit, p))
    if not show_all and len(rows) > 1:
        out.append('  (%d other reading(s): q read unit %d --all, or q read show %d)' % (len(rows) - 1, unit, unit))
    return out


def _units_of_arg(a):
    """a unit id (plain number) or a game address (0x.. / sub_..) -> sorted unit ids"""
    if re.fullmatch(r'\d+', a):
        return [int(a)], 'unit %s' % a
    m = re.fullmatch(r'(?:sub_|0x)([0-9A-Fa-f]{8})', a)
    if not m:
        raise qread.ReadError('q read unit N | 0xADDR | sub_ADDR')
    import qourspages
    pg = qourspages.Pager.real()
    if pg is None:
        raise qread.ReadError('q read unit: the index / units / read stores are missing')
    ad = int(m.group(1), 16)
    return sorted(pg.units_of(ad)), '0x%08X' % ad


def main(cmd, rest):
    pos = [x for i, x in enumerate(rest) if not x.startswith('--') and (i == 0 or not rest[i - 1].startswith('--'))]
    if cmd == 'members':
        if not pos:
            raise qread.ReadError('q read members NAME=FILE[,FILE..] [NAME2=FILE ..]')
        for n, files in parse_specs(pos):
            print('%s: %d member units recorded from %s' % (n, record_from_files(n, files), ', '.join(files)))
        return 0
    if cmd == 'unit':
        if len(pos) != 1:
            raise qread.ReadError('q read unit N | 0xADDR | sub_ADDR')
        us, label = _units_of_arg(pos[0])
        c = qread.open_ro()
        if c is None:
            raise qread.ReadError('nothing stored yet')
        if not us:
            print('%s: no unit holds it' % label)
        import qblind
        if qblind.on():     # S112 SHEETFIX: q's blind switch (q read unit N --blind): no stored page, reading, road or claim; the unit id only
            for u in us:
                print('%s -> unit %d  %s' % (label, u, qblind.withheld('its stored pages, readings, roads and claims')))
            return 0
        import qclaimview      # S111 CLAIMSINMAP: the lodged claims in the unit, and the pages that predate them
        crows = qclaimview.all_rows()
        unit_of = qclaimview.unit_index()
        for u in us:
            rows = pages_of_unit(c, u)
            print('%s -> unit %d: %s' % (label, u, ', '.join('%s (%d units)' % (p, n) for p, n, _v in rows) if rows else 'no stored page / bundle holds it'))
            for ln in reading_lines(c, u, '--all' in rest):
                print(ln)
            import qroads      # S111 ROADTAG: the roads of the unit's functions (match / editor / front end)
            import qunits
            fl = [x[0] for x in qunits.open_units().execute('select func from units where unit_id=?', (u,))]
            print(qroads.unit_line(fl) if fl else '  roads: (the unit lists no functions)')
            for ln in qclaimview.unit_lines(c, u, [p for p, _n, _v in rows], crows, unit_of, show_all='--all' in rest):
                print(ln)
        return 0
    raise qread.ReadError('q read: unknown subcommand %s' % cmd)
