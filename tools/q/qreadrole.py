r"""qreadrole (S112 lane UNITROLE): a unit-level pass that reads READINGS, not code, so a BIG unit gets a name for what it IS.

    py tools/q/q.py read pick --roles PAGE_PREFIX [--min-funcs 10] [--min-reads 2] [--ready] [--skip-units N,N..] --out DIR [--count [--bytes]]
    py tools/q/q.py read store ANSWER_FILE --batch NAME --model M --role         (the batch is stored as role_NAME: qreadbest.is_role)

Why: two blind audits (out\readaudit\grades_A / _B / _O.json) found that readings of units of 10+ functions made from part sheets (qreadparts.py: 3 functions a
sheet) are mostly only PARTLY right: each part reading describes its helpers, none says what the UNIT is (the sequence-21 CAW-load task, the Universe mode pages,
the D3D worker-thread submit / wait loop). Small units are ~90 % right. The fix reads the part readings together.

--roles   one ROLE sheet per big member unit of the pages (qclaimview.page_units of every stored page whose name starts with PAGE_PREFIX, as --unread does): a unit with
          >= --min-funcs functions (unit.n_funcs) and >= --min-reads stored unrefuted readings that are not role readings. A unit whose newest role reading is newer than
          its newest part reading has its role already and gets no sheet. A small unit never gets one. Sheet DIR/U.txt:
            line 1  the question: what IS this unit (subject, as a player or developer would name it), how do its parts fit together; answer from the readings and facts
            line 2  the answer block (the sheet-reader format) and the rule: purpose = what the unit IS; because: cite the readings by their number [n]
            then    the unit line (functions, stored pages, stored system), `== readings` (EVERY stored reading, best first: number, id, model, batch, confidence, verdict,
                    purpose, because, missing, and which functions of the unit it cites, qreadfunc.funcs_read per reading), `== functions` (address, size, instructions, name,
                    the readings that cite it, the D3D calls of it), `== strings` (the unit's strings), `== callers from other units` (unit, page, that unit's purpose,
                    the calling function, what it calls here), `== D3D evidence` (qsheetgpu.header), nothing else: no decomp, no code.
          Batches by qbatches.py (DIR/batch_list_NN, BUDGET below). Each sheet is recorded in the read store as issued (table role_issued, kind 'role': unit, time, folder,
          readings shown). --count writes and records nothing and prints the same numbers.
--changed (S112 PILOTGATE) re-picks a unit with a current role reading only when the hash of its sheet's FACT sections (qreadchanged.py) differs from the one recorded when
          its role sheet was issued (role_issued.facts_hash; never issued with a hash = changed once). --redo stays (every roled unit) and prints `full redo: N units, M of them unchanged`.
--ready (S111 PIPELINE) leaves out a big unit whose code is not yet read in code (the coverage rule: note / deep / tool / func-read), so role sheets start per unit while other
          units are still being read; --skip-units N,N.. leaves out units whose role sheet is issued and not yet answered (tools\harness\batch_next.py passes them).
The reading stored from a role sheet is the unit's PURPOSE (qreadbest.purpose_rule: it must come after the newest part reading, medium / high, unrefuted); it never
replaces the part reading as `best`, so the because / missing / deep-read rule of the part readings is untouched.
SOUNDNESS: the sheet holds readings and index facts only. A role reader that wants more code asks for it (q decomp) only where two readings contradict each other.
"""
import collections
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qreadaudit  # noqa: E402
import qreadbest  # noqa: E402
import qreadchanged  # noqa: E402
import qreadrole_extra  # noqa: E402
import qreadrole_names  # noqa: E402

KIND = 'role'
MIN_FUNCS = 10
MIN_READS = 2
BUDGET = 60_000         # bytes of sheet text per batch (~17k tokens: what a low-effort reader reads whole; S112 PILOTGATE, was 150 KB)
CPT = 3.6               # characters per token (qreadunread.CPT)
MAX_READS = 24          # readings shown on one sheet (best first; the rest are counted)
MAX_STRINGS = 40
MAX_CALLER_UNITS = 12
TABLE = 'create table if not exists role_issued(unit_id integer, kind text, issued_at text, outdir text, n_reads integer, facts_hash text);'
QUESTION = ('ROLE sheet (unit %d): What IS this unit (its subject, as a player or developer would name it), and how do its parts fit together? '
            'Answer from these readings and facts; do not re-read code unless a reading contradicts another. '
            'A function under `not seen by any reading` may be the unit\'s biggest part: name it in the purpose if the facts say what it does; `q decomp` it if they do not. '
            'The `text ids` and `classes` sections name the subject outright (the screen\'s words, the class). '
            'On an options / list / menu page, the page\'s NAME (`constructed by name`, `text-id tables`) is the subject: name the page, then its rows.')
FORMAT = ('Answer block (the sheet-reader format): `## %d.txt`, `unit: %d`, `purpose: <what the unit IS, then how its parts fit> | confidence: high|medium|low | because: <cite '
          'the readings by number [n] and the facts of theirs you rely on>`, `system: <stored page name>`, `missing: <what no reading settles>`. The part readings keep the '
          'mechanics: your purpose names the unit, your because: says which readings it rests on.')


def role_batch(batch):
    """the batch name a role answer is stored under: role_NAME (qreadbest.is_role); an empty name = role"""
    b = batch or ''
    return b if qreadbest.ROLE_RX.match(b) else ('role_' + b if b else 'role')


# ---------------------------------------------------------------- which units
def part_readings(rows):
    """the unit's readings that are not role readings and not refuted by a probe"""
    return [r for r in rows if not qreadbest.is_role(r) and qreadbest.tier(r) >= 0]


def has_role(rows):
    """True when a role reading (medium / high, unrefuted) is newer than the newest part reading: the unit has its role already"""
    return qreadbest.purpose_rule(qreadbest.ranked(rows)) is not None


def ready_units(units, notes_u, deep_u, tool_u, func_u=()):
    """S111 PIPELINE (--ready): the units whose code is read NOW, by the rule the coverage line uses (qreadcode.kind_of: note / deep / tool / func, anything but `unread`)"""
    import qreadcode
    return {u for u in units if qreadcode.kind_of(u, notes_u, deep_u, tool_u, func_u) != 'unread'}


def real_ready(c, units):
    """-> {unit of `units` read in code now}: the real note / deep / tool sets and the function coverage (qreadfunc), as `q read pick --unread` counts them"""
    import qreadcode
    import qreadfunc
    import qreadunread
    notes_u = qreadunread.real_inputs()[0]
    deep_u, tool_u = qreadcode.code_read_sets(c)
    func_u, _cov = qreadfunc.real_func_set(c, set(units) - notes_u - tool_u)
    return ready_units(units, notes_u, deep_u, tool_u, func_u)


def select_units(rows_by_unit, nfuncs, min_funcs=MIN_FUNCS, min_reads=MIN_READS, redo=False, ready=None, skip=()):
    """-> [unit] sorted by id: units of >= min_funcs functions with >= min_reads part readings and no current role reading. rows_by_unit {unit: [reading dicts]}; nfuncs {unit: n}.
    redo (S111 ROLESHEET2): a unit with a current role reading gets a sheet too (the sheet gained facts its role reader never saw; purpose_rule takes the best-ranked role reading: the newer one wins when it rates as high or higher)
    ready (S111 PIPELINE): a set; only units in it (their code is read now). skip: units left out (their role sheet is already issued and not yet answered)"""
    out = []
    for u, rows in rows_by_unit.items():
        if (ready is not None and u not in ready) or u in skip:
            continue
        if nfuncs.get(u, 0) >= min_funcs and len(part_readings(rows)) >= min_reads and (redo or not has_role(rows)):
            out.append(u)
    return sorted(out)


# ---------------------------------------------------------------- the sheet (pure: facts in, text out)
def _one(s):
    return re.sub(r'\s+', ' ', s or '').strip()


def reading_block(n, r, cites, names):
    """the lines of reading number n (a dict of unit_read columns); cites = sorted addresses of the unit's functions the reading cites"""
    head = '[%d] reading %s | %s | %s | %s' % (n, r.get('id'), r.get('model') or '?', r.get('batch') or '?', r.get('confidence') or '?')
    if r.get('verdict'):
        head += ' | verdict %s' % r['verdict']
    if qreadbest.is_role(r):
        head += ' | earlier ROLE reading'
    out = [head, '  purpose: ' + _one(r.get('purpose')), '  because: ' + _one(r.get('because'))]
    if _one(r.get('missing')):
        out.append('  missing: ' + _one(r.get('missing')))
    if cites:
        out.append('  cites %d functions: %s%s' % (len(cites), ' '.join(names.get(a) or '%08X' % a for a in cites[:10]), ' +%d more' % (len(cites) - 10) if len(cites) > 10 else ''))
    else:
        out.append('  cites no function of the unit by a decomp token')
    return out


def compose(uid, rows, cites, facts):
    """-> sheet text. rows: every stored reading of the unit (dicts); cites {reading id: set of addresses}; facts: dict(nf, pages, system, table [(addr, insns, cls)], labels {addr: name},
    gpu_head str or None, gpu {addr: line}, strings [text], n_strings, callers [line], n_callers)"""
    ordered = qreadbest.ranked([r for r in rows if not qreadbest.is_role(r)]) + sorted([r for r in rows if qreadbest.is_role(r)], key=lambda r: (r.get('when_') or '', r.get('id') or 0), reverse=True)
    shown = ordered[:MAX_READS]
    names = facts.get('labels', {})
    cited_by = collections.defaultdict(list)
    audit = facts.get('audit')
    out = [QUESTION % uid + (qreadaudit.ASK if audit and audit[0] else ''), FORMAT % (uid, uid)]
    total = sum(n for _a, n, _c in facts['table'])
    out.append('# unit %d: %d functions, %d instructions; stored pages: %s; stored system (best reading): %s' %
               (uid, facts['nf'], total, ', '.join(facts.get('pages') or []) or 'none', facts.get('system') or 'not stated'))
    out += qreadaudit.section_lines(audit)         # S112 AUDITFEED: what a blind audit found this unit to be
    out.append('== readings (%d stored%s, best first; a later reading of the same unit may only sharpen, so read them against each other)' %
               (len(rows), '' if len(shown) == len(rows) else ', %d shown' % len(shown)))
    for n, r in enumerate(shown, 1):
        cs = sorted(cites.get(r.get('id'), ()))
        for a in cs:
            cited_by[a].append(n)
        out += reading_block(n, r, cs, names)
    if len(shown) < len(rows):
        out.append('(%d weaker or older readings not shown: q read show %d)' % (len(rows) - len(shown), uid))
    out.append('== functions (%d; address, bytes, instructions, name, the readings [n] that cite it)' % len(facts['table']))
    for a, n, cls in facts['table']:
        by = cited_by.get(a)
        out.append('%08X %dB %di %s%s%s%s' % (a, n * 4, n, names.get(a) or '-', (' [%s]' % cls) if cls and cls != 'logic' else '',
                                              ' cited by %s' % ','.join(str(x) for x in by) if by else ' cited by none', facts.get('gpu', {}).get(a, '')))
    if facts.get('unseen'):
        out += qreadrole_extra.unseen_lines(facts['unseen'], facts.get('n_unseen_left', 0))
    out.append('== strings (%d distinct, %d shown)' % (facts.get('n_strings', len(facts['strings'])), len(facts['strings'])))
    out += ['  "%s"' % s for s in facts['strings']] or ['  none']
    if facts.get('text_ids'):
        out += qreadrole_extra.text_lines(facts['text_ids'], facts.get('n_text_more', 0), facts.get('text_chance', False))
    if facts.get('classes'):
        out += qreadrole_extra.class_lines(facts['classes'], facts.get('n_class_more', 0))
    if facts.get('named_builds'):
        out += qreadrole_names.named_lines(facts['named_builds'], lambda a: names.get(a) or 'sub_%08X' % a, facts.get('n_named_more', 0))
    if facts.get('id_tables'):
        out += qreadrole_names.table_lines(facts['id_tables'], lambda a: names.get(a) or 'sub_%08X' % a, facts.get('n_tables_more', 0))
    out.append('== callers from other units (%d caller units%s)' % (facts.get('n_callers', len(facts['callers'])), ', most sites first' if facts['callers'] else ''))
    out += ['  ' + x for x in facts['callers']] or ['  none']
    out.append('== D3D evidence')
    out.append(facts['gpu_head'] if facts.get('gpu_head') else '  no function of the unit calls the D3D layer')
    return '\n'.join(out) + '\n'


# ---------------------------------------------------------------- the real facts
def load_facts(ctx, c, uid, acc, iss, ix_acc, xdk=None):
    """-> facts dict (compose) of one unit from the real index; ctx = qsheet.Ctx, c = the read store, acc = qreadaccessor.AccShaper, iss = qreadfunc.load(c)"""
    import qreadfunc
    import qreadmembers
    import qsheetgpu
    lo, hi, nf = ctx.units.execute('select lo,hi,n_funcs from unit where unit_id=?', (uid,)).fetchone()
    table = qreadfunc.unit_table(acc, ctx.units, ix_acc, uid)
    members = {a for a, _n, _c in table}
    labels = {a: ctx.label(a) for a, _n, _c in table if ctx.label(a)}
    gpu = qsheetgpu.calls(ctx, lo, hi, xdk=xdk)
    gpu_line = {a: qsheetgpu.line(ctx, gpu[a], gpu.drop) for a in members if a in gpu}
    head = qsheetgpu.header(gpu, ctx) if gpu else None
    seen, strs = set(), []
    for f, t in ctx.ix.execute('select r.func, s.text from strrefs r left join strings s on s.addr=r.addr where r.func between ? and ? order by r.func, r.addr', (lo, hi)):
        if f in members and t and t not in seen:
            seen.add(t)
            strs.append(re.sub(r'\s+', ' ', t)[:80])
    sites = collections.defaultdict(list)       # caller unit -> [(src, dst)]
    for s, d in ctx.ix.execute("select src,dst from edges where dst between ? and ? and kind in ('call','tail')", (lo, hi)):
        if d in members and s not in members:
            u = ctx.unit_of(s)
            if u is not None and u != uid:
                sites[u].append((s, d))
    callers = []
    for u, es in sorted(sites.items(), key=lambda kv: (-len(kv[1]), kv[0]))[:MAX_CALLER_UNITS]:
        b = qreadbest.best_row(c, u)
        pg = ','.join(p for p, _n, _v in qreadmembers.pages_of_unit(c, u)) or 'no page'
        what = collections.Counter('%s' % (ctx.label(d) or '%08X' % d) for _s, d in es)
        callers.append('unit %d [%s] "%s": %s calls %s' % (u, pg, _one(b['purpose'])[:90] if b else 'no reading',
                                                          ', '.join(sorted({ctx.label(s) or '%08X' % s for s, _d in es}))[:80],
                                                          ', '.join('%s x%d' % kv for kv in what.most_common(4))))
    b = qreadbest.best_row(c, uid)
    return {'audit': qreadaudit.sheet_notes(c, uid), 'nf': nf, 'pages': [p for p, _n, _v in qreadmembers.pages_of_unit(c, uid)], 'system': b['system'] if b else '', 'table': table, 'labels': labels,
            'gpu_head': head, 'gpu': gpu_line, 'strings': strs[:MAX_STRINGS], 'n_strings': len(strs), 'callers': callers, 'n_callers': len(sites)}


def reading_cites(rows, issued_u):
    """{reading id: set of function addresses it cites}: qreadfunc.funcs_read per reading (the reading came at or after the sheet and cites the function's block tokens)"""
    import qreadfunc
    return {r['id']: set(qreadfunc.funcs_read(issued_u, [r])) for r in rows}


# ---------------------------------------------------------------- record
def record(units, outdir, nreads, db=None, when=None, hashes=None):
    """one role_issued row per unit (kind 'role'): unit, time, folder, readings shown, the hash of the sheet's facts (qreadchanged.facts_hash). ONE short transaction; idempotent per (unit, folder, time) -> rows written"""
    import qreadissued
    now = when or time.strftime('%Y-%m-%d %H:%M:%S')
    c = qreadissued._connect(db)
    n = 0
    try:
        c.executescript(TABLE)
        if not any(r[1] == 'facts_hash' for r in c.execute('pragma table_info(role_issued)')):
            c.execute('alter table role_issued add column facts_hash text')        # a table made before S112 PILOTGATE
        c.execute('begin immediate')
        for u in units:
            if not c.execute('select 1 from role_issued where unit_id=? and outdir=? and issued_at=?', (u, os.path.abspath(outdir), now)).fetchone():
                c.execute('insert into role_issued(unit_id, kind, issued_at, outdir, n_reads, facts_hash) values (?,?,?,?,?,?)',
                          (u, KIND, now, os.path.abspath(outdir), nreads.get(u, 0), (hashes or {}).get(u)))
                n += 1
        c.commit()
    finally:
        c.close()
    return n


def backfill_hash(db=None, rehash=False):
    """`q read pick --roles X --backfill-hash`: hash the sheet FILE of every role_issued row that has no hash (qreadchanged.backfill) -> (hashed, missing, rewritten)"""
    import qreadissued
    c = qreadissued._connect(db)
    try:
        c.executescript(TABLE)
        if not any(r[1] == 'facts_hash' for r in c.execute('pragma table_info(role_issued)')):
            c.execute('alter table role_issued add column facts_hash text')
        return qreadchanged.backfill(c, rehash)
    finally:
        c.close()


def issued(c):
    """{unit: newest issued_at} of the role sheets recorded; {} when the table is not there yet"""
    import sqlite3
    try:
        return {u: at for u, at in c.execute('select unit_id, max(issued_at) from role_issued where kind=? group by unit_id', (KIND,))}
    except sqlite3.OperationalError:
        return {}


# ---------------------------------------------------------------- the pick
def split_rows(rows):
    """[(line, nbytes)] -> the batches (lists of rows), by BUDGET (qbatches.py)"""
    import qbatches
    return qbatches.split(rows, None, BUDGET)


def main(rest):
    import qread

    def opt(flag, default=None):
        return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else default
    if '--backfill-hash' in rest:
        got, miss, rew = backfill_hash(rehash='--rehash' in rest)       # --rehash: every row again (after the hash rule changed)
        print('backfill-hash: %d role_issued rows hashed from the sheet file they issued; %d left unhashed (file gone), %d left unhashed (file rewritten since: newer than the row)' % (got, miss, rew))
        return 0
    prefix, outdir = opt('--roles'), opt('--out')
    count = '--count' in rest
    if not prefix or (not outdir and not count):
        raise qread.ReadError('q read pick --roles PAGE_PREFIX [--min-funcs 10] [--min-reads 2] [--redo] --out DIR [--count [--bytes]]')
    min_funcs, min_reads = int(opt('--min-funcs', MIN_FUNCS)), int(opt('--min-reads', MIN_READS))
    import qclaimview
    import qreadaccessor
    import qreadcode
    import qreaddeep
    import qreadfunc
    import qreadsys
    import qsheet
    c = qread.open_ro()
    if c is None:
        raise qread.ReadError('q read: no read store (nothing stored yet)')
    try:
        members = set()
        for p in qreadsys.stored_names(c):
            if p.startswith(prefix):
                members |= qclaimview.page_units(c, p)
        ctx = qsheet.Ctx()
        nfuncs = dict(ctx.units.execute('select unit_id, n_funcs from unit'))
        per = collections.defaultdict(list)
        for r in qreadbest.rows(c):
            if r['unit_id'] in members:
                per[r['unit_id']].append(r)
        big = [u for u in members if nfuncs.get(u, 0) >= min_funcs]
        read_big = [u for u in big if len(part_readings(per.get(u, []))) >= min_reads]
        done = [u for u in read_big if has_role(per[u])]
        ready = real_ready(c, big) if '--ready' in rest else None
        skip = {int(x) for x in (opt('--skip-units') or '').split(',') if x.strip()}
        changed, redo = '--changed' in rest, '--redo' in rest
        pick = select_units(per, {u: nfuncs.get(u, 0) for u in members}, min_funcs, min_reads, redo=redo or changed, ready=ready, skip=skip)
        if ready is not None:
            print('--ready: %d of the %d big units are read in code now (the others wait until their last part is read)' % (len(ready), len(big)), file=sys.stderr)
        if opt('--limit'):
            pick = pick[:int(opt('--limit'))]
        import qsheetgpu
        acc = qreadaccessor.AccShaper()
        ix_acc = acc.con()
        iss = qreadfunc.load(c)
        xdk = qsheetgpu.xdk_for(ctx)         # opened once (qxdk.open_xdk), not per unit
        sheets = []
        lk = dcon = None
        for u in pick:
            t0 = time.time()
            facts = load_facts(ctx, c, u, acc, iss.get(u, []), ix_acc, xdk)
            rows = per[u]
            cites = reading_cites(rows, iss.get(u, []))
            if lk is None:
                lk, dcon = qreadrole_extra.Lookups(ctx.ix), qreaddeep.connect()      # the string table, the vtable map and the decomp index: once per pick
            facts.update(qreadrole_extra.unit_extra(ctx, u, facts['table'], set().union(*cites.values()) if cites else set(), lk, dcon, qreadcode.TRIVIAL, qreadaccessor.ACC))
            print('  unit %d: %d functions, %.1f s' % (u, facts['nf'], time.time() - t0), file=sys.stderr)
            facts.update(qreadrole_names.unit_names(ctx, u, facts['table'], lk))
            text = compose(u, rows, cites, facts)
            sheets.append((u, text, facts['n_callers'], len(rows)))
        hashes = {s[0]: qreadchanged.facts_hash(s[1]) for s in sheets}
        if changed or redo:                 # S112 PILOTGATE: a unit with a role reading whose sheet facts are as when its role sheet was issued need not be read again
            rec = qreadchanged.recorded(c)
            same = {u for u in pick if has_role(per[u]) and qreadchanged.is_unchanged(hashes[u], rec.get(u), qreadchanged.role_when(per[u]))}
            roled = [u for u in pick if has_role(per[u])]
            if redo and not changed:
                print('full redo: %d units, %d of them unchanged (use --changed)' % (len(roled), len(same)))
            else:
                sk = [len(t.encode('utf-8')) for u, t, _nc, _nr in sheets if u in same]
                mean = sum(sk) / len(sk) if sk else 0
                print('role unchanged: %d of %d units with a role reading skipped (facts hash as when their role sheet was issued), mean sheet %d B, ~%d tokens avoided'
                      % (len(same), len(roled), mean, qreadchanged.tokens_avoided(len(same), mean)))
                for u in roled:                  # why a roled unit is picked: no hash recorded for its role's sheet (file gone / rewritten / issued before hashes), or the facts differ
                    if u not in same:
                        w = qreadchanged.role_when(per[u])
                        before = sorted((at, h) for at, h in rec.get(u, []) if w and at <= w)
                        print('  changed unit %d: %s' % (u, 'no hash recorded for the sheet of its current role reading' if not before or before[-1][1] is None else 'sheet facts differ from the recorded hash'))
                sheets = [s for s in sheets if s[0] not in same]
                pick = [u for u in pick if u not in same]
        sheets.sort(key=lambda s: (-s[2], s[0]))        # the most called units first, ties by unit id
        rows_b = [('%d.txt\tunit %d\t%d B\trole %d readings' % (u, u, len(t.encode('utf-8')), nr), len(t.encode('utf-8'))) for u, t, _nc, nr in sheets]
        nbytes = sum(b for _l, b in rows_b)
        if not count:
            import qbatches
            os.makedirs(outdir, exist_ok=True)
            for u, t, _nc, _nr in sheets:
                with open(os.path.join(outdir, '%d.txt' % u), 'w', encoding='utf-8') as fh:
                    fh.write(t)
            nb = len(qbatches.write_lists(outdir, rows_b, budget=BUDGET))
            record([s[0] for s in sheets], outdir, {s[0]: s[3] for s in sheets}, hashes=hashes)
        else:
            nb = len(split_rows(rows_b))
        print('%s*: %d member units; %d with >= %d functions; %d of them with >= %d readings; %d already have a current role reading; the other %d member units get no role sheet'
              % (prefix, len(members), len(big), min_funcs, len(read_big), min_reads, len(done), len(members) - len(pick)))
        print('role sheets: %d, %d batches (BUDGET %d B), %d bytes = ~%d tokens at %.1f chars per token (labeller prompt and answers not included)%s'
              % (len(sheets), nb, BUDGET, nbytes, int(nbytes / CPT), CPT, '' if count else ' -> ' + outdir))
        if not count:
            print('store each batch\'s answer with: py tools\\q\\q.py read store ANSWER --batch NAME --model M --role   (stored as role_NAME: the unit\'s purpose; the part readings keep the mechanics)')
    finally:
        c.close()
    return 0
