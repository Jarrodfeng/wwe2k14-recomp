r"""q read system / systems / store-system / pick --reread (S110 lane RENDERMD2): the system layer over read.s2.db (tools/q/qread.py).

    py tools/q/q.py read pick --reread [--n N] --out DIR     sheets (+ batch.txt) of units answered before `system:` existed
    py tools/q/q.py read system NAME [--out FILE]            the bundle a system-writer reads: every stored reading of that system
    py tools/q/q.py read system NAME --writer [--out FILE]   the COMPLETE page-writer input, no cap, no line cut (tools\q\qreadwriter.py)
    py tools/q/q.py read systems                             per system: units, explanation stored?, STALE (readings newer than it)?
    py tools/q/q.py read systems --families                  every family_* system the readings carry, with its unit count (a name with no page yet bundles too)
    py tools/q/q.py read store-system ANSWER_FILE [--model NAME]   parse a system-writer's answer into system_read + fact_read

A system-writer answer (the format of .claude/agents/system-writer.md), one or more blocks:
    ## system: pose
    explain:
    <2 to 5 short paragraphs>
    facts:
    - <one-line curiosity> | from: unit N | high|medium|low
    open:
    - <what would have to be read or observed next>
A block that does not parse is reported and SKIPPED. The open lines are kept at the end of the stored explanation.
Everything stored here is a model's reading of tool-made fact sheets: a lead, never a fact.
"""
import collections
import os
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadbest  # noqa: E402

FEED_FAMS = ('model', 'material', 'particle', 'light', 'arena', 'crowd', 'camera', 'ui')   # the systems that have a row in the feed bar
OPEN_HEAD = 'Next to read or observe:'


# ---------------------------------------------------------------- state
def latest_units(c):
    """{unit_id: dict} the BEST stored answer of each unit (S111 READBEST: qreadbest.py picks it, not the newest; the name stays, every map reads through it)"""
    out = {}
    for u, b in sorted(qreadbest.best_rows(c).items()):
        out[u] = {'purpose': b['purpose'] or '', 'confidence': b['confidence'], 'because': b['because'] or '', 'missing': b['missing'] or '',
                  'listing': bool(b['listing_needed']), 'model': b['model'] or '', 'when': b['when_'] or '', 'system': b['system'] or '',
                  'fun': b['fun'] or '', 'batch': b['batch'] or '', 'deep': bool(b.get('deep'))}
    return out


def members(c):
    """{system: {unit: via}} (S111 READLINK): the units a system's bundle (`q read system NAME --from ..`) reached, recorded when the bundle was made.
    A unit belongs to every system whose bundle reached it, whatever its reading's own `system` field says. {} on a store made before the table."""
    out = {}
    try:
        for sy, u, via in c.execute('select system,unit_id,via from system_unit order by rowid'):
            out.setdefault(sy, {})[u] = via or ''
    except sqlite3.OperationalError:
        pass
    return out


def record_members(system, sel, path=None):
    """store the reach set of a bundle as the members of SYSTEM (the newest bundle replaces the older one). sel: [(unit, via text)]"""
    c = qread.open_rw(path)
    now = time.strftime('%Y-%m-%d %H:%M:%S')
    c.execute('delete from system_unit where system=?', (system,))
    c.executemany('insert or replace into system_unit(system,unit_id,via,when_) values (?,?,?,?)', [(system, u, via, now) for u, via in sel])
    c.commit()
    c.close()


def belonging(c, lat=None):
    """{system: set of units with a stored reading that belong to it}: by the reading's own `system` field, plus the units its bundle reached"""
    lat = latest_units(c) if lat is None else lat
    out = {}
    for u, a in lat.items():
        if a['system']:
            out.setdefault(a['system'], set()).add(u)
    for sy, us in members(c).items():
        for u in us:
            if u in lat:
                out.setdefault(sy, set()).add(u)
    return out


def system_state(c):
    """{system: {'n': units, 'newest': date of the newest reading OF THOSE UNITS, 'written': (explain, model, when) or None, 'stale': bool}}
    for every system with a reading or an explanation; '' (no system yet) is not a system. STALE = a reading of one of this system's own
    units is newer than its explanation (a newer reading of an unrelated unit does not count)."""
    lat = latest_units(c)
    out = {}
    for sy, us in belonging(c, lat).items():
        out[sy] = {'n': len(us), 'newest': max(lat[u]['when'] for u in us), 'written': None, 'stale': False}
    for sy, ex, md, w in c.execute('select system,explain,model,when_ from system_read where id in (select max(id) from system_read group by system)'):
        e = out.setdefault(sy, {'n': 0, 'newest': '', 'written': None, 'stale': False})
        e['written'] = (ex, md or '?', w or '')
        e['stale'] = bool(e['newest'] and e['newest'] > (w or ''))
    return out


# ---------------------------------------------------------------- pick --reread
def pick_reread(n, outdir, ctx=None, path=None):
    """-> [(unit_id, bytes)]: units whose newest answer has no system, lowest id first; writes sheets + batch.txt when outdir"""
    c = qread.open_ro(path)
    if c is None:
        return []
    todo = [u for u, a in latest_units(c).items() if not a['system']][:n]
    c.close()
    res = []
    if outdir:
        import qsheet
        ctx = ctx or qsheet.Ctx()
        ctx.hooks()
        os.makedirs(outdir, exist_ok=True)
    for u in todo:
        nbytes = 0
        if outdir:
            text, fl = qsheet.build(ctx, u, earlier=False)       # S111 READBEST: the sheet carries the unit's stored readings (best in full, the rest summarised): a re-read sharpens them
            nbytes = fl['bytes']
            with open(os.path.join(outdir, '%d.txt' % u), 'w', encoding='utf-8') as fh:
                fh.write(text)
        res.append((u, nbytes))
    if outdir:
        with open(os.path.join(outdir, 'batch.txt'), 'w', encoding='utf-8') as fh:
            for u, b in res:
                fh.write('%d.txt\tunit %d\t%d B\treread\n' % (u, u, b))
        import qbatches                                          # S112 BATCHSPLIT: batch_list_NN by count and bytes
        qbatches.write_lists(outdir, [('%d.txt\tunit %d\t%d B\treread' % (u, u, b), b) for u, b in res])
    return res


# ---------------------------------------------------------------- the bundle
def bundle(system, c, units, bar_row=None, writer_counts=None, sel=None, maxn=250, skip=0, rest_call='', page_line=None):
    """the text a system-writer reads. units: a units.s1.db connection (ranges); bar_row: [sites, reached, static, observed, either,
    copier_only, unknown] or None; writer_counts: {unit: {family: read sites its functions were seen writing}} or None.
    sel (S111 PICKPATH): [(unit, 'depth D via sub_P')] in reach order = the selection is the reach set: every unit of it with a stored
    reading, whatever its `system` field. Units past skip+maxn are listed by id only, with rest_call (the call for the rest)."""
    allv = latest_units(c)
    if sel is None:
        mem = members(c).get(system, {})
        lat = {u: a for u, a in allv.items() if a['system'] == system or u in mem}       # its own field, or reached by its bundle (S111 READLINK)
        order, how = sorted(lat), {u: v for u, v in mem.items() if u in lat}
    else:
        order = [u for u, _h in sel if u in allv]
        how = dict(sel)
        lat = {u: allv[u] for u in order}
    cut = order[skip + maxn:] if sel is not None else []
    order = order[skip:skip + maxn] if sel is not None else order
    o = ['SYSTEM: %s' % system,
         '%d cluster readings stored; newest %s. Every reading below is a model reader\'s reading of a tool-made fact sheet: a LEAD, not a fact.'
         % (len(lat), max([a['when'] for a in lat.values()] or ['-'])),
         '']
    if sel is not None:
        o.append('SELECTION: the %d units of the reach set (%d units reached) that have a stored reading, in reach order; the `system` field of a reading is not used.'
                 % (len(lat), len(sel)))
        o.append('')
    if bar_row:
        o.append('FEED BAR for this family: %d read sites in our renderer, %d reached in recorded runs; of those, writer known by static tables %d, '
                 'observed %d, either %d, copier only %d, no known writer %d.' % tuple(bar_row[:7]))
        if len(bar_row) > 7:    # S111 FEEDLOC2: the stream-free build (the coverage build) cannot reach the sites in stream-only files
            o.append('  Stream-free build: %d of those sites sit in files compiled only under WWE2K14_STREAM() (never reached there); without them %d read sites, '
                     '%d reached (%.1f%%).' % (bar_row[7], bar_row[0] - bar_row[7], bar_row[8], 100.0 * bar_row[8] / max(1, bar_row[0] - bar_row[7])))
        o.append('')
    elif writer_counts is not None:
        o.append('FEED BAR: none for this page, by construction: the feed bar counts OUR renderer\'s read sites by our source-file family (%s); a page is a set of '
                 'game units, so its link to our read sites is each unit\'s `observed writers` line below (sites its functions were seen writing in the recorded runs).'
                 % ', '.join(FEED_FAMS))
        o.append('')
    if page_line:       # S111 QMISS8: the page's run coverage (qreadpage.py), one line
        o.append(page_line)
        o.append('')
    for u in order:
        a = lat[u]
        rng = ''
        r = units.execute('select lo,hi,n_funcs from unit where unit_id=?', (u,)).fetchone() if units is not None else None
        if r:
            rng = ', 0x%08X..0x%08X, %d funcs' % r
        o.append('## unit %d%s%s' % (u, rng, ('  ' + how[u]) if u in how else ''))
        o.append('confidence: %s   read %s by %s   listing needed: %s' % (a['confidence'], a['when'], a['model'] or '?', 'yes' if a['listing'] else 'no'))
        wc = (writer_counts or {}).get(u)
        if wc:
            o.append('observed writers: functions of this cluster were seen writing read sites of: %s' %
                     ', '.join('%s %d' % (f, k) for f, k in sorted(wc.items(), key=lambda kv: (-kv[1], kv[0]))))
        elif writer_counts is not None:
            o.append('observed writers: none seen in the recorded runs')
        o.append('purpose: %s' % a['purpose'])
        o.append('because: %s' % a['because'])
        o.append('fun: %s' % (a['fun'] or 'none'))
        o.append('missing: %s' % a['missing'])
        for f, nm, ev, cf in c.execute('select func,name,evidence,confidence from name_read where unit_id=? order by id', (u,)):
            o.append('proposed name (a candidate, not the game\'s): sub_%08X -> %s [%s] evidence: %s' % (f, nm, cf, ev))
        o.append('')
    if cut:
        o.append('NOT SHOWN (--max %d): %d more units with a stored reading, by id: %s' % (maxn, len(cut), ' '.join(str(u) for u in cut)))
        o.append('the rest: %s' % rest_call)
        o.append('')
    if not lat:
        o.append('(no stored reading names this system yet)' if sel is None else '(no unit of the reach set has a stored reading)')
    return '\n'.join(o) + '\n'


def bar_table(rows, seen):
    """per family and ALL: [sites, reached, static, observed, either, copier_only, unknown] (the q feed OBSERVED table)"""
    import qfeedseen
    sites_t = {}
    for r in rows:
        if r['kind'] == 'reg':
            continue
        e = sites_t.setdefault((r['file'], r['line']), [r['family'], False, False])
        e[1] = e[1] or r.get('result') in ('known', 'image')
        e[2] = e[2] or bool(r.get('stream_only'))     # S111 FEEDLOC2
    reached = qfeedseen.sites(seen)
    named = qfeedseen.named_sites(seen)
    co_only = qfeedseen.copier_only_sites(seen)
    out = {}
    for f in list(FEED_FAMS) + ['ALL']:
        ks = [k for k, v in sites_t.items() if f == 'ALL' or v[0] == f]
        rc = [k for k in ks if k in reached]
        st = sum(1 for k in rc if sites_t[k][1])
        ob = sum(1 for k in rc if k in named)
        ei = sum(1 for k in rc if sites_t[k][1] or k in named)
        co = sum(1 for k in rc if k in co_only and not (sites_t[k][1] or k in named))
        out[f] = [len(ks), len(rc), st, ob, ei, co, len(rc) - ei - co,
                  sum(1 for k in ks if sites_t[k][2]), sum(1 for k in rc if not sites_t[k][2])]   # + stream-only sites, reached sites the stream-free build can reach
    return out, sites_t


def unit_family_sites(sites_t, seen, units):
    """{unit: {family: read sites its functions were seen writing}} over every unit (any size)"""
    uof = dict(units.execute('select func,unit_id from units'))
    acc = collections.defaultdict(lambda: collections.defaultdict(set))
    for fl, ln, fn in seen.execute('select file,line,func from writers where func<>0 and nocaller=0'):
        k = (fl, ln)
        u = uof.get(fn)
        if k in sites_t and u is not None:
            acc[u][sites_t[k][0]].add(k)
    return {u: {f: len(s) for f, s in d.items()} for u, d in acc.items()}


def real_feed_context(units):
    """-> (bar {family: row}, {unit: {family: sites}}, page_line(unit set) -> the page's RUN COVERAGE line) from the real index, or ({}, None, None) without a field index"""
    import contextlib
    import io
    import qfeed
    import qfeedkey
    import qfeedseen
    seen = qfeedseen.open_db()
    W, _ix = qfeedkey.load_index()
    if W is None:
        return {}, None, None
    with contextlib.redirect_stdout(io.StringIO()):
        rows, _files, _p, _W = qfeed.collect(W)
        qfeedkey.key_rows(rows, _files, W, _ix)     # R100_B11: bar_table's static column reads `result`, which key_rows adds (as `q feed` does)
    bar, sites_t = bar_table(rows, seen)
    import qreadpage
    return bar, unit_family_sites(sites_t, seen, units), lambda us: qreadpage.line(qreadpage.page_coverage(units, seen, sites_t, us))


# ---------------------------------------------------------------- store-system
def _section(line):
    m = re.match(r'^\s*[*`]*(explain|facts|open)[*`]*\s*:\s*(.*)$', line, re.I)
    return (m.group(1).lower(), m.group(2).strip()) if m else (None, None)


def parse_fact(s):
    """'- text | from: unit N | high' -> (text, unit, conf) or None"""
    s = re.sub(r'^[-*•]\s+', '', s.strip())
    parts = [p.strip() for p in s.split('|')]
    if len(parts) < 3:
        return None
    m = re.search(r'from\s*:\s*units?\s*(\d+)', parts[-2], re.I)
    cf = qread.conf_of(parts[-1])
    text = ' | '.join(parts[:-2]).strip()
    if not (m and cf and text):
        return None
    return text, int(m.group(1)), cf


def parse_system_answer(text):
    """-> (blocks, skipped). blocks: dicts system, explain, facts [(text, unit, conf)], bad_facts [line], open [line]. skipped: [(label, why)]"""
    raw, cur = [], None
    for line in text.splitlines():
        h = re.match(r'^\s*#{1,3}\s*(.*?)\s*$', line)
        if h:
            m = re.match(r'system\s*:\s*(\S+)', h.group(1), re.I)
            cur = {'label': h.group(1), 'system': m.group(1).lower().strip('`*.,') if m else None, 'lines': []}
            raw.append(cur)
        elif cur is not None:
            cur['lines'].append(line)
    blocks, skipped = [], []
    for b in raw:
        if b['system'] is None:
            skipped.append((b['label'], 'heading is not "## system: NAME"'))
            continue
        if not re.fullmatch(r'[a-z0-9_]+', b['system']):          # any [a-z0-9_]+ name (a reach-set page: create_moveset), not only qread.SYSTEMS
            skipped.append((b['label'], 'system name %r is not [a-z0-9_]+' % b['system']))
            continue
        sec, ex, facts, bad, opn = None, [], [], [], []
        for line in b['lines']:
            k, rest = _section(line)
            if k:
                sec = k
                line = rest
                if not line:
                    continue
            s = qread.clean(line) if sec != 'explain' else line.rstrip()
            if sec == 'explain':
                ex.append(s)
            elif sec == 'facts' and s.strip() and not qread.NONE.match(s.strip().lstrip('-* ').strip()):
                f = parse_fact(s)
                (facts.append(f) if f else bad.append(s))
            elif sec == 'open' and s.strip() and not qread.NONE.match(s.strip().lstrip('-* ').strip()):
                opn.append(re.sub(r'^[-*•]\s+', '', s.strip()))
        explain = re.sub(r'\n{3,}', '\n\n', '\n'.join(ex)).strip()
        if not explain:
            skipped.append((b['label'], 'no explain: text'))
            continue
        blocks.append({'system': b['system'], 'explain': explain, 'facts': facts, 'bad_facts': bad, 'open': opn})
    return blocks, skipped


def store_system(text, model='', path=None):
    """-> dict(parsed [systems], skipped, facts, bad_facts)"""
    blocks, skipped = parse_system_answer(text)
    import qpagesize      # S111 PAGESHRINK: the same size limit as page-build --apply, for a full rewrite too
    for b in blocks:
        bad = qpagesize.over_limit([p for p in qpagesize.prose_of(b['explain']).split('\n\n') if p.strip()])
        if bad:
            raise qread.ReadError('%s: %s' % (b['system'], bad))
    c = qread.open_rw(path)
    now = time.strftime('%Y-%m-%d %H:%M:%S')
    nf = nb = 0
    for b in blocks:
        ex = b['explain']
        if b['open']:
            ex += '\n\n%s\n%s' % (OPEN_HEAD, '\n'.join('- ' + x for x in b['open']))
        c.execute('insert into system_read(system,explain,model,when_) values (?,?,?,?)', (b['system'], ex, model, now))
        c.execute("delete from fact_read where system=? and source='writer'", (b['system'],))     # the facts belong to the newest explanation
        for t, u, cf in b['facts']:
            c.execute('insert into fact_read(text,unit_id,confidence,system,source,when_) values (?,?,?,?,?,?)', (t, u, cf, b['system'], 'writer', now))
            nf += 1
        nb += len(b['bad_facts'])
    c.commit()
    c.close()
    import qreadmembers      # S111 PAGEUNITS: a stored page with no recorded member units is flagged
    parsed = [b['system'] for b in blocks]
    return {'parsed': parsed, 'skipped': skipped, 'facts': nf, 'bad_facts': nb, 'no_members': qreadmembers.without_members(parsed, path)}


# ---------------------------------------------------------------- the stored page (S111 PAGEREAD)
def stored_names(c):
    return sorted(r[0] for r in c.execute('select distinct system from system_read'))


PAGE_PREFIX = 'render100_'      # RENDER100 open rows name a page without it (S111 QBRIEF3)


def bare_page_name(c, name):
    """a name that is neither a stored page nor a fixed system, and that exactly one `render100_` page is (that name after the prefix, or
    its first words: `draw_record` -> render100_draw_record, `targets` -> render100_targets_post): that page, and the line saying so;
    several -> refused with the list; none -> the name unchanged (the caller's own refusal)"""
    names = stored_names(c)
    if name in names or name in qread.SYSTEMS:
        return name
    exact = [n for n in names if n == PAGE_PREFIX + name]
    near = exact or [n for n in names if n.startswith(PAGE_PREFIX + name + '_')]
    if len(near) == 1:
        print('q read system: "%s" is not a stored page name; the one page that matches is %s (reading it)' % (name, near[0]))
        return near[0]
    if len(near) > 1:
        raise qread.ReadError('q read system %s: %d pages match (%s); name one of them' % (name, len(near), ' '.join(near)))
    return name


def stored_page(c, name):
    """the newest stored page of NAME (explain + open lines as stored, then the writer facts) or None"""
    r = c.execute('select explain,model,when_ from system_read where system=? order by id desc limit 1', (name,)).fetchone()
    if r is None:
        return None
    nm = c.execute('select count(*) from system_unit where system=?', (name,)).fetchone()[0]
    o = ['STORED PAGE: %s   (written by %s on %s; a model reader\'s reading: a LEAD, not a fact)' % (name, r[1] or '?', r[2] or '?'),
         'member units: %s' % ('%d recorded (q read unit N lists the pages holding a unit)' % nm if nm else 'NONE recorded (q read members %s=FILE)' % name), '', r[0], '']
    facts = list(c.execute("select text,unit_id,confidence from fact_read where system=? and source='writer' order by id", (name,)))
    o.append('curiosities (%d):' % len(facts))
    o.extend('- %s | from: unit %s | %s' % f for f in facts)
    return '\n'.join(o) + '\n'


def carried(c, name):
    """units whose best reading (or whose bundle) carries system NAME: a name with no stored page yet (a `family_<slug>`) is still a system to bundle"""
    return belonging(c).get(name, set())


def family_lines(c):
    """`q read systems --families`: every family_* system the readings carry, with its unit count and whether a page is stored"""
    bel = belonging(c)
    names = set(stored_names(c))
    fams = sorted(s for s in set(bel) | {n for n in names if n.startswith('family_')} if s.startswith('family_'))
    out = ['%-40s %4d units  %s' % (f, len(bel.get(f, ())), 'page stored' if f in names else 'no page yet') for f in fams]
    out.append('%d families (family_* systems: readings stating `new family: NAME`; `q read system NAME --writer` bundles one)' % len(fams))
    return out


def claims_text(c, name, show_all=False):
    """S111 CLAIMSINMAP: the staleness line + the lodged claims in the page's member units (tools\\q\\qclaimview.py)"""
    import qclaimview
    return '\n'.join(qclaimview.page_lines(c, name, qclaimview.all_rows(), qclaimview.unit_index(), show_all))


# ---------------------------------------------------------------- command line
def main(cmd, rest):
    def opt(flag, default=None):
        return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else default
    pos = [x for i, x in enumerate(rest) if not x.startswith('--') and (i == 0 or not rest[i - 1].startswith('--'))]
    db = opt('--db')        # S112 SHADERPAGE: another store (out\harness\index\shader_read.s1.db); None = read.s2.db, as before
    if cmd == 'pick':
        outdir = opt('--out')
        res = pick_reread(int(opt('--n', 30)), outdir, path=db)
        for u, b in res:
            print('unit %d  %d B' % (u, b))
        print('reread batch: %d units, %d bytes total%s' % (len(res), sum(b for _u, b in res), ' -> ' + outdir if outdir else ' (no --out: nothing written)'))
        return 0
    if cmd == 'systems':
        c = qread.open_ro(db)
        if c is None:
            print('nothing stored yet')
            return 0
        if '--families' in rest:
            print('\n'.join(family_lines(c)))
            return 0
        st = system_state(c)
        lat = latest_units(c)
        for sy in list(qread.SYSTEMS) + sorted(s for s in st if s not in qread.SYSTEMS):
            e = st.get(sy)
            if not e:
                continue
            w = e['written']
            print('%-9s %3d units  %s' % (sy, e['n'], ('explanation by %s on %s%s' % (w[1] if w[1] != '?' else '? (store-system ran without --model)', w[2],
                                                                                    '  STALE (a reading of its own units is newer: %s)' % e['newest'] if e['stale'] else ''))
                                          if w else 'no explanation written'))
        owned = set().union(*belonging(c, lat).values()) if st else set()
        print('(no system yet): %d units answered before `system:` existed and reached by no bundle (py tools\\q\\q.py read pick --reread --out DIR)' %
              sum(1 for u, a in lat.items() if not a['system'] and u not in owned))
        return 0
    if cmd == 'system':
        frm = opt('--from')
        cof = opt('--callers-of')
        if not pos or not re.fullmatch(r'[a-z0-9_]+', pos[0]):
            raise qread.ReadError('q read system NAME [--out FILE]; NAME is one of: %s, or any stored page (q read systems)\n  or q read system NAME --from ENTRY[,ENTRY..] [--depth D] [--k K] [--classes on|off] [--middleware on|off] [--max N] [--skip N]'
                                  ' (NAME any [a-z0-9_]+; the bundle is the reach set, whatever the readings\' system field says)' % ' | '.join(qread.SYSTEMS))
        name = pos[0]
        c = qread.open_ro(db)
        if c is None:
            raise qread.ReadError('nothing stored yet')
        if '--writer' in rest and frm is None and cof is None:       # S111 PAGEBUNDLE: the complete page-writer input (tools\q\qreadwriter.py), no cap
            import qclaimview
            import qreadwriter
            import qreadshadermap      # S112 SHADERPAGE: the game-shader map's bundle (family readings by effect kind), its own store only
            import qunits
            if name == qreadshadermap.NAME and qreadshadermap.is_shader_store(db):
                text = qreadshadermap.bundle_text(c)
            else:
                name = bare_page_name(c, name)
                if stored_page(c, name) is None and name not in qread.SYSTEMS and not carried(c, name):
                    raise qread.ReadError('q read system %s: no stored page, no reading carries it and not a fixed system name\n  stored pages: %s\n  (q read systems --families lists the family_* systems)'
                                          % (name, ' '.join(stored_names(c)) or 'none'))
                text = qreadwriter.writer_text(c, name, qclaimview.all_rows(), qclaimview.unit_index(), qunits.open_units())
            if opt('--out'):
                os.makedirs(os.path.dirname(os.path.abspath(opt('--out'))), exist_ok=True)
                with open(opt('--out'), 'w', encoding='utf-8', newline='\n') as fh:
                    fh.write(text)
                print('wrote %s: %d bytes' % (opt('--out'), len(text.encode('utf-8'))))
            else:
                print(text)
            return 0
        page = None
        if frm is None and cof is None:
            name = bare_page_name(c, name)
            page = stored_page(c, name)
            if page is None and name not in qread.SYSTEMS and not carried(c, name):
                raise qread.ReadError('q read system %s: no stored page and not a fixed system name (%s)\n  stored pages: %s\n  (q read systems lists them; or q read system %s --from ENTRY[,ENTRY..])'
                                      % (name, ' | '.join(qread.SYSTEMS), ' '.join(stored_names(c)) or 'none', name))
            if page is not None and name not in qread.SYSTEMS and name not in members(c):
                print(page)       # a stored non-fixed name: the page only (a fixed name keeps its old bundle, page first)
                print(claims_text(c, name, '--all' in rest))
                return 0
        import qunits
        units = qunits.open_units()
        if frm is not None or cof is not None:
            import qreadfrom
            depth, k, cls = int(opt('--depth', qreadfrom.DEPTH if frm is not None else 1)), int(opt('--k', qreadfrom.LIB_K)), opt('--classes', 'on')
            maxn, skip, mw = int(opt('--max', 250)), int(opt('--skip', 0)), opt('--middleware', 'on')
            _ctx, g, _ents, res = qreadfrom.reach_set(qreadfrom.parse_entries(frm) if frm is not None else [], depth, k, cls, middleware=mw,
                                                        callers_of=qreadfrom.parse_entries(cof) if cof is not None else ())
            sel = [(u, qreadfrom.via_text(res, u, d)) for u, d in res['units']]
            call = 'py tools\\q\\q.py read system %s %s --depth %d --k %d --classes %s --middleware %s --skip %d --max %d' % (
                name, ' '.join(x for x in (('--from ' + frm) if frm else '', ('--callers-of ' + cof) if cof else '') if x), depth, k, cls, mw, skip + maxn, maxn)
            text = bundle(name, c, units, None, None, sel, maxn, skip, call)
            record_members(name, sel, db)       # the reach set is the membership: `q read systems` counts these units under NAME
        else:
            bar, counts, cov = real_feed_context(units)
            pset = set(members(c).get(name, {})) | {u for u, a in latest_units(c).items() if a['system'] == name}
            text = bundle(name, c, units, bar.get(name) if name in FEED_FAMS else None, counts, page_line=cov(pset) if cov and pset else None)
        if opt('--out'):
            os.makedirs(os.path.dirname(os.path.abspath(opt('--out'))), exist_ok=True)
            with open(opt('--out'), 'w', encoding='utf-8', newline='\n') as fh:
                fh.write(text)
            print('wrote %s: %d bytes, %d cluster readings' % (opt('--out'), len(text.encode('utf-8')), text.count('\n## unit ') + text.startswith('## unit ')))
        else:
            print((page + '\n' + claims_text(c, name, '--all' in rest) + '\n' + text) if page else
                  ('STORED PAGE: %s: no page yet (the readings below carry this system)\n\n' % name + text) if frm is None and cof is None and name not in qread.SYSTEMS else text)
        return 0
    if cmd == 'store-system':
        if not pos:
            raise qread.ReadError('q read store-system ANSWER_FILE [--model NAME]')
        with open(pos[0], encoding='utf-8', errors='replace') as fh:
            r = store_system(fh.read(), opt('--model', ''), db)
        if opt('--members'):        # NAME=FILE[,FILE..] (comma-separated specs): the group / bundle text the page was written from
            import qreadmembers
            for n, files in qreadmembers.parse_specs(opt('--members').split(';')):
                print('%s: %d member units recorded' % (n, qreadmembers.record_from_files(n, files, db)))
            r['no_members'] = qreadmembers.without_members(r['parsed'], db)
        if not opt('--model'):
            print('WARNING: no --model given: the explanation is stored with author "?" (pass --model NAME so `q read systems` can say who wrote it)')
        print('systems stored: %s; skipped %d; facts stored %d (%d fact lines unparsed)' %
              (' '.join(r['parsed']) or 'none', len(r['skipped']), r['facts'], r['bad_facts']))
        for lb, why in r['skipped']:
            print('  SKIPPED "%s": %s' % (lb, why))
        if r['no_members']:
            print('NO MEMBERS: %s stored with no member units (make the bundle with `q read system NAME --from ..`, or `store-system ANSWER --members NAME=GROUPFILE`, or `q read members NAME=FILE`)'
                  % ' '.join(r['no_members']))
            return 2
        return 0
    raise qread.ReadError('q read: unknown subcommand %s' % cmd)
