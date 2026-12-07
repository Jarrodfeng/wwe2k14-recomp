r"""qtriage (S115 TRIAGE): the relevance triage between a mapping gather and its deep reading.

Jarrod (DECISIONS 2026-12-06 21:4x): "it should've identified probably maybe at the labelling stage what was irrelevant. Match and other code is fine
but the havok stuff, or things completely unrelated should have never gotten that deep." The tron gather reached 3,955 units (plan 300-450) and the
deep reading (code-reader, then read-verifier) went over every unit that had no code reading; triage decides WHAT is read deep, never how deep.

    py -I tools\harness\batch_tool.py triage run KIND --sheets DIR --from ENTRIES --system NAME [--depth 3] [--own-lib LIB[,LIB]] [--question TEXT]
                                                  [--page FILE[,FILE]] [--exam NAME] [--dry]
    py -I tools\harness\batch_tool.py triage heads KIND --sheets DIR [--per 60]     the labeller's input: DIR\triage_heads\heads_NN.txt
    py -I tools\harness\batch_tool.py triage import KIND --sheets DIR               the labeller's answers DIR\triage_heads\answers_NN.txt -> triage.tsv
    py -I tools\harness\batch_tool.py triage apply KIND --sheets DIR                the batch lists keep core + touches (old lists kept in DIR\pre_triage)
    py -I tools\harness\batch_tool.py triage store KIND --sheets DIR                every label into read.s2.db unit_triage (`q read show N` prints it)
    py -I tools\harness\batch_tool.py triage status KIND --sheets DIR               the counts

run labels every unit of DIR\batch.txt (the gather's full list; `q read pick --from ... --out DIR`), mechanical first:
  unrelated  library LIB   a unit of a middleware LIBRARY block: Havok by the walk's own rule (S115 HAVOKCUT, qreadfrom.havok_blocks); every other
                           library q lib knows (Lua, Bink, Wwise, zlib, LZX, CRT) by the same block rule with that library's own source-path / message
                           strings as the span's marks (LIB_SRC). A library the system's question is about is named with --own-lib (it is then
                           labelled like game code).
  pending    library xdk:LIB (the labeller decides)   a unit whose every function lies in the XDK-linked region (qxdk REG_LO..REG_HI) with
                           no function the XDK labeller calls `game` is NOT cut by tool (SOFT): the S115 replay showed the cut taking two tron exam
                           units (15299 a compiler save helper, 16030 the D3DX image converter), and a cut exam unit is a failure of the rule. The
                           labeller sees the library on the unit's head line.
  touches    API of LIB    a library unit holding a function an ENTRY function calls directly (the contract the system's code uses: BINKAPI's 18
                           Bink calls of the movie module).
  core       entry / called from an entry function at depth d   the entry units, and every unit the FUNCTION-level walk from the entry functions
                           reaches within --depth (callees + the slots of the tables a reached function builds; the unit's other functions are NOT
                           walked, unlike the gather's --expand all, which is what pulls the shared dispatchers' worlds in).
  pending    the rest: the labeller decides core / touches / unrelated from the header lines of each sheet (heads, import). Each row carries the
             facts the labeller sees: the unit-level depth, whether every unit-level path to it runs through a non-entry dispatcher (qprio's fan >=
             FANOUT_MIN), and the first page on the sheet's `page:` line. S115 measured these on the tron gather (docs\research\s115\TRIAGE.md):
             none of them separates the system's own units from the pulled-in ones, so they inform the labeller and cut nothing.
  kept       cited by the system page   a unit a `sub_X` / `0x82XXXXXX` on the system's own page cites (--page FILE[,FILE]; default every
             docs\systems\*.md whose name holds the --system name) is never cut and never left to the labeller: core (game code) or touches (a
             library unit). S115 review: without it a Bink unit the tron page cites, two calls below the player, was cut unless --own-lib.
--exam NAME: every unit of that exam's questions (out\exam\NAME\questions.json, no keys) that the gather holds, with its label; exit 4 when one
is labelled unrelated (a cut exam unit is a failure of the rule).
apply refuses while a unit is pending. batch_tool plan refuses a gather folder (batch.txt + code-first sheets, not a top-up, more than one batch)
that has no triage.tsv, has pending units, whose triage is of another gather (batch.txt changed since `triage run`: a pick into the same folder
rewrites batch.txt and the lists, never triage.tsv), or whose lists still hold an unrelated unit (`plan ... --no-triage "WHY"` passes it on purpose).
Files in DIR: triage.tsv (`# ` head lines with the system, depth, entries, own libraries, pages, question, the gather's batch.txt hash; then unit,
sheet, label, by, reason, udepth, fdepth, dispatcher_only, page), triage_heads\ (heads_NN.txt, answers_NN.txt), pre_triage\ (the lists as the
gather wrote them, with that gather's hash in pre_triage\gather.sha1: a later gather's apply copies its own lists again).
Selftest: py -I tools\q\qtriage_selftest.py [--real] (planted graph and folder; --real: a Havok unit and a tron core unit on the real index)."""
import collections
import json
import os
import re
import shutil
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

FILE = 'triage.tsv'
HEADS = 'triage_heads'
PRE = 'pre_triage'
LABELS = ('core', 'touches', 'unrelated')
KEEP = ('core', 'touches')
COLS = ('unit', 'sheet', 'label', 'by', 'reason', 'udepth', 'fdepth', 'dispatcher_only', 'page')
PER_HEADS = 60
SOFT = ('xdk',)   # library families the tool tags but does not cut: the labeller decides (S115 replay: the XDK cut took tron exam units 15299, 16030)
SOURCE = None     # selftest: a planted source (see real_source for the fields); None = the real index
# a library's OWN text: the file paths and messages its objects carry (the span marks of the block rule, like HAVOKCUT's hk*.cpp)
LIB_SRC = {
    'Lua': re.compile(r'(?i)\bl(?:api|vm|gc|object|table|string|do|func|state|parser|lex|code|dump|undump|tm|mem|base|strlib|tablib|mathlib|oslib|'
                      r'iolib|auxlib)\.c(?:pp)?\b|Lua[\\/]source'),
    'Bink': re.compile(r'(?i)[\\/]bink[\\/]|\bbink\w*\.(?:c|cpp)\b|\b(?:radmem|popmal)\.\w+\b'),
    'Wwise': re.compile(r'(?i)\bAk\w+\.(?:cpp|h)\b'),
    'zlib': re.compile(r'incorrect header check|invalid block type|invalid stored block lengths|invalid distance too far back|Mark Adler'),
    'LZX': re.compile(r'\bLZX\b'),
    'CRT': re.compile(r'(?i)[\\/]crt[\\/]src[\\/]|\b(?:output|input|_file|stdio|malloc|dbgheap|heapinit|mlock|tidtable|strftime|fflush|fopen|setlocal)\.c\b'),
}


class TriageError(Exception):
    pass


# ------------------------------------------------------------------------------------------------------------------ the gather
def gather_rows(folder):
    """[(unit, sheet, line)] of DIR\\batch.txt in its order (the pick's priority); a unit split into parts (N_k.txt) is one unit"""
    p = os.path.join(folder, 'batch.txt')
    if not os.path.isfile(p):
        raise TriageError('%s has no batch.txt (triage reads the gather\'s full list: `q read pick --from ... --out DIR`)' % folder)
    rows, seen = [], set()
    with open(p, encoding='utf-8', errors='replace') as fh:
        for ln in fh:
            cols = ln.rstrip('\n').split('\t')
            m = re.match(r'unit (\d+)', cols[1].strip()) if len(cols) > 1 else None
            if not m or cols[0] == 'read':
                continue
            u = int(m.group(1))
            rows.append((u, cols[0].strip(), ln.rstrip('\n')))
            seen.add(u)
    return rows


def page_of(folder, sheet):
    """the first page on the sheet's `page:` line (reach_guard's family); none when there is none"""
    try:
        with open(os.path.join(folder, sheet), encoding='utf-8', errors='replace') as f:
            for i, ln in enumerate(f):
                if ln.startswith('page:'):
                    return ln[5:].split(',')[0].strip() or 'none'
                if i > 8:
                    break
    except OSError:
        pass
    return 'none'


# ------------------------------------------------------------------------------------------------------------------ the walks
def walk_funcs(entries, out, cls, uof, depth):
    """{unit: the least depth any of its functions has} of the FUNCTION-level walk from the entry functions (callees + built tables' slots)"""
    dist = {f: 0 for f in entries}
    fr = list(entries)
    for d in range(1, depth + 1):
        nx = []
        for f in fr:
            for c in list(out.get(f, ())) + list(cls.get(f, ())):
                if c not in dist:
                    dist[c] = d
                    nx.append(c)
        fr = nx
    ud = {}
    for f, d in dist.items():
        u = uof.get(f)
        if u is not None and d < ud.get(u, depth + 1):
            ud[u] = d
    return ud


def walk_units(starts, members, out, cls, uof, depth, stop=frozenset()):
    """{unit: depth} of the UNIT-level walk (every function of a reached unit walks on, as the gather's --expand all); a unit in stop is reached
    but walks no further (stop = the non-entry dispatchers: what is left unreached is reached only through one)"""
    dist = {u: 0 for u in starts}
    fr = list(starts)
    for d in range(1, depth + 1):
        nx = []
        for u in fr:
            if u in stop and dist[u] > 0:
                continue
            for f in members.get(u, ()):
                for c in list(out.get(f, ())) + list(cls.get(f, ())):
                    v = uof.get(c)
                    if v is not None and v not in dist:
                        dist[v] = d
                        nx.append(v)
        fr = nx
    return dist


# ------------------------------------------------------------------------------------------------------------------ the libraries
def lib_kinds(per, lab, lib, src_rx):
    """qreadfrom.havok_kinds for any q lib library: ({unit: 'H' | 'G'}, {unit with the library's own text}). H: q lib labels the unit `lib` by its own
    strings; G: the unit names something that is not `lib` (another library's text, a game-carried name, an RTTI class not matching it)"""
    import qlib
    kind, src = {}, set()
    for u, d in per.items():
        lb = lab.get(u)
        game = bool(lb and lb[0] != lib)
        for k, t in d.get('texts', ()):
            libs = qlib.libs_of(t)
            if k == 'str' and src_rx.search(t or ''):
                src.add(u)
            if libs - {lib} or (k != 'str' and lib not in libs):
                game = True
        if game:
            kind[u] = 'G'
        elif lb == (lib, 'strings'):
            kind[u] = 'H'
    return kind, src


def library_units(ctx, mw=None):
    """{unit: library} of the whole image: Havok = qreadfrom's middleware set (mw, HAVOKCUT) or its rule; Lua / Bink / Wwise / zlib / LZX / CRT by the
    same block rule with LIB_SRC as the marks; `xdk:LIB` for a unit whose every function the XDK labeller (qxdk) labels, none of them `game`"""
    import qlib
    import qnames
    import qreadfrom
    import qxdk
    c = qlib.open_lib()
    try:
        lab = {u: (lb, how) for u, lb, how in c.execute('select unit_id,lib,how from lib_unit')}
    finally:
        c.close()
    nm = qlib.ro(qnames.NAMES_DB)
    try:
        per, spans = qlib.gather(ctx.ix, ctx.units, nm, {})
    finally:
        nm.close()
    order = sorted(spans, key=lambda u: spans[u][0])
    out = {}
    if mw is None:
        kind, src = qreadfrom.havok_kinds(per, lab)
        mw = qreadfrom.havok_blocks(order, kind, src)
    for u in mw:
        out[u] = 'Havok'
    for lib, rx in LIB_SRC.items():
        kind, src = lib_kinds(per, lab, lib, rx)
        for u in qreadfrom.havok_blocks(order, kind, src):
            out.setdefault(u, lib)
        for u, k in kind.items():                      # a library's labelled unit with no span marks of its own library still is that library
            if k == 'H':
                out.setdefault(u, lib)
    x = qxdk.open_xdk()
    try:
        xl = dict(x.execute('select func,lib from xdk_fn'))
    finally:
        x.close()
    fu = collections.defaultdict(list)
    for f, u in ctx.units.execute('select func,unit_id from units'):
        fu[u].append(f)
    for u, fs in fu.items():
        if u in out or not fs or not all(qxdk.REG_LO <= f < qxdk.REG_HI for f in fs):
            continue
        labs = [xl.get(f, 'unknown') for f in fs]
        if 'game' in labs:
            continue
        named = collections.Counter(lb for lb in labs if lb != 'unknown')
        out[u] = 'xdk:' + (named.most_common(1)[0][0] if named else 'unknown')
    return out


# ------------------------------------------------------------------------------------------------------------------ the rule
def classify(units, entry_units, fdepth, depth, libs, own=(), cited=None):
    """the mechanical labels -> {unit: (label, reason)}; label pending = the labeller's. Pure (the selftest plants every input).
    units [unit]; entry_units {unit}; fdepth {unit: depth} of walk_funcs; libs {unit: library}; own: the libraries the system's question is about;
    cited {unit: page}: the units the system's own page cites (page_cites), never cut and never pending"""
    own = {o.lower() for o in own}
    cited = cited or {}
    res = {}
    for u in units:
        lib = libs.get(u)
        soft = bool(lib) and lib.split(':')[0].lower() in SOFT and lib.lower() not in own and lib.split(':')[0].lower() not in own
        if u in entry_units:
            res[u] = ('core', 'entry')
        elif soft:
            res[u] = ('touches', 'the API of library %s that an entry function calls' % lib) if fdepth.get(u) == 1 else ('pending', 'library %s (the labeller decides)' % lib)
        elif lib and lib.lower() not in own and lib.split(':')[0].lower() not in own:
            res[u] = ('touches', 'the API of library %s that an entry function calls' % lib) if fdepth.get(u) == 1 else ('unrelated', 'library %s' % lib)
        elif fdepth.get(u, depth + 1) <= depth:
            res[u] = ('core', 'called from an entry function at depth %d' % fdepth[u])
        else:
            res[u] = ('pending', '')
        if u in cited and res[u][0] in ('unrelated', 'pending'):
            foreign = bool(lib) and lib.lower() not in own and lib.split(':')[0].lower() not in own
            res[u] = ('touches', 'library %s, cited by the system page %s' % (lib, cited[u])) if foreign else ('core', 'cited by the system page %s' % cited[u])
    return res


def default_pages(system):
    """the system's own pages: docs\\systems\\*.md whose file name holds the system name (tron: video_tron.md, titantron_ids.md)"""
    d = os.path.join(os.path.dirname(os.path.dirname(HERE)), 'docs', 'systems')
    s = (system or '').lower()
    return sorted(os.path.join(d, n) for n in (os.listdir(d) if os.path.isdir(d) and s else ()) if n.endswith('.md') and s in n.lower())


def page_cites(pages, unit_of, units):
    """{unit: the first page citing it} of the gather's units that a `sub_X` / `0x82XXXXXX` on a system page names (qprio's cite rule)"""
    import qprio
    out = {}
    for p in pages:
        try:
            with open(p, encoding='utf-8', errors='replace') as fh:
                text = fh.read()
        except OSError:
            continue
        for a1, a2 in qprio.CITE_RX.findall(text):
            u = unit_of(int(a1 or a2, 16))
            if u is not None and u in units:
                out.setdefault(u, os.path.basename(p))
    return out


def gather_stamp(folder):
    """the hash of DIR\\batch.txt (line endings made LF): which gather a triage.tsv / pre_triage belongs to"""
    import hashlib
    try:
        with open(os.path.join(folder, 'batch.txt'), 'rb') as fh:
            return hashlib.sha1(fh.read().replace(b'\r\n', b'\n')).hexdigest()[:16]
    except OSError:
        return '-'


# ------------------------------------------------------------------------------------------------------------------ the record
def path_of(folder):
    return os.path.join(folder, FILE)


def write_record(folder, head, rows):
    with open(path_of(folder), 'w', encoding='utf-8', newline='\n') as fh:
        for k, v in head.items():
            fh.write('# %s: %s\n' % (k, v))
        fh.write('\t'.join(COLS) + '\n')
        for r in rows:
            fh.write('\t'.join(str(r.get(c, '')) for c in COLS) + '\n')


def read_record(folder):
    """-> (head {key: text}, rows [dict]) or (None, None) when the folder has no triage.tsv"""
    p = path_of(folder)
    if not os.path.isfile(p):
        return None, None
    head, rows = {}, []
    with open(p, encoding='utf-8', errors='replace') as fh:
        for ln in fh:
            ln = ln.rstrip('\n')
            if ln.startswith('# '):
                k, _s, v = ln[2:].partition(': ')
                head[k] = v
            elif ln and not ln.startswith('unit\t'):
                cols = ln.split('\t')
                r = dict(zip(COLS, cols + [''] * (len(COLS) - len(cols))))
                r['unit'] = int(r['unit'])
                rows.append(r)
    return head, rows


def counts(rows):
    return collections.Counter(r['label'] for r in rows)


def count_line(rows):
    n = counts(rows)
    return '%d units: core %d, touches %d, unrelated %d, pending %d' % (len(rows), n['core'], n['touches'], n['unrelated'], n['pending'])


# ------------------------------------------------------------------------------------------------------------------ the source (graph, libraries)
def real_source(entries, depth):
    """the real index: entry functions, the graph and the library units -> dict(entries, uof, members, out, cls, libs, reach)"""
    import qreadfrom
    ctx, g, ents, res = qreadfrom.reach_set(entries, depth, qreadfrom.LIB_K, 'on', 'all')
    import qclaimview
    return dict(entries=ents, uof=g.uof, members=g.members, out=g.out, cls=g.cls or {}, libs=library_units(ctx, g.mw),
                reach={u for u, _d in res['units']}, unit_of=qclaimview.unit_index())


def exam_units(name):
    """{unit: [question ids]} of an exam's questions (questions.json: no keys)"""
    import qexam
    q = qexam.jload(os.path.join(qexam.exam_dir(name), 'questions.json'), {}) or {}
    out = collections.defaultdict(list)
    for x in q.get('questions', ()):
        out[int(x['unit'])].append(x['id'])
    return dict(out)


def label_gather(folder, entries_text, depth=3, own=(), pages=()):
    """the mechanical labels of a gather folder -> [record dict] in the gather's order (nothing written); pages: the system's own pages"""
    import qreadfrom
    rows = gather_rows(folder)
    ents = qreadfrom.parse_entries(entries_text)
    src = SOURCE(ents, depth) if callable(SOURCE) else real_source(ents, depth)
    uof, members, gout, cls = src['uof'], src['members'], src['out'], src['cls']
    entry_units = {uof[f] for f in src['entries'] if f in uof}
    tags = {u: (ln.split('\t')[3] if len(ln.split('\t')) > 3 else '') for u, _s, ln in rows}
    disp = {u for u, t in tags.items() if re.search(r'\bdispatcher\b', t)} - entry_units
    fdep = walk_funcs(src['entries'], gout, cls, uof, depth)
    udep = walk_units(entry_units, members, gout, cls, uof, depth)
    clean = walk_units(entry_units, members, gout, cls, uof, depth, disp)
    units = [u for u, _s, _l in rows]
    cited = page_cites(pages, src.get('unit_of') or uof.get, set(units))
    lab = classify(units, entry_units, fdep, depth, src['libs'], own, cited)
    recs = []
    for u, sheet, _ln in rows:
        label, why = lab[u]
        recs.append({'unit': u, 'sheet': sheet, 'label': label, 'by': 'tool' if label != 'pending' else '', 'reason': why,
                     'udepth': udep.get(u, '-'), 'fdepth': fdep.get(u, '-'), 'dispatcher_only': 'yes' if u in udep and u not in clean else 'no',
                     'page': page_of(folder, sheet)})
    return recs


def run(kind, folder, entries_text, system, depth=3, own=(), question='', exam=None, dry=False, out=print, pages=None):
    pages = default_pages(system) if pages is None else list(pages)
    recs = label_gather(folder, entries_text, depth, own, pages)
    head = collections.OrderedDict([('triage', kind), ('system', system), ('depth', depth), ('from', entries_text), ('own libraries', ','.join(own) or '-'),
                                    ('pages', ','.join(os.path.basename(p) for p in pages) or '-'), ('question', question or '-'),
                                    ('gather', gather_stamp(folder)), ('when', time.strftime('%Y-%m-%d %H:%M'))])
    out('triage: the system\'s pages (a unit they cite is kept): %s; %d units cited' % (
        ', '.join(os.path.basename(p) for p in pages) or 'none (--page FILE)', sum(1 for r in recs if 'cited by the system page' in r['reason'])))
    by_reason = collections.Counter(r['reason'].split(' at depth')[0] if r['label'] != 'pending' else ('pending, ' + r['reason'] if r['reason'] else 'pending')
                                    for r in recs)
    out('triage %s: %s (%s)' % (kind, count_line(recs), 'dry: nothing written' if dry else 'written to %s' % path_of(folder)))
    out('triage: by reason: %s' % '; '.join('%s %d' % kv for kv in by_reason.most_common()))
    libs_cut = collections.Counter(r['reason'][len('library '):] for r in recs if r['label'] == 'unrelated' and r['reason'].startswith('library '))
    if libs_cut:
        out('triage: unrelated by library: %s' % ', '.join('%s %d' % kv for kv in libs_cut.most_common()))
    pend = [r for r in recs if r['label'] == 'pending']
    if pend:
        out('triage: pending (the labeller\'s queue): %d; reached only through a dispatcher %d; by page: %s' % (
            len(pend), sum(1 for r in pend if r['dispatcher_only'] == 'yes'),
            ', '.join('%s %d' % kv for kv in collections.Counter(r['page'] for r in pend).most_common(8))))
    code = 0
    if exam:
        code = exam_check(recs, exam_units(exam), exam, out)
    if not dry:
        write_record(folder, head, recs)
        if pend:
            out('triage: next: py -I tools\\harness\\batch_tool.py triage heads %s --sheets %s' % (kind, folder))
    return code


def exam_check(recs, ex, name, out=print):
    """the exam's units the gather holds, with their labels; 4 when one is unrelated"""
    by = {r['unit']: r for r in recs}
    held = sorted(u for u in ex if u in by)
    cut = [u for u in held if by[u]['label'] == 'unrelated']
    out('triage: exam %s: %d of its %d units are in the gather: %s' % (name, len(held), len(ex), ', '.join(
        '%s %d' % kv for kv in collections.Counter(by[u]['label'] for u in held).most_common())))
    for u in cut:
        out('triage: EXAM UNIT CUT: unit %d (%s; questions %s): a cut exam unit is a failure of the rule' % (u, by[u]['reason'], ', '.join(ex[u])))
    return 4 if cut else 0


# ------------------------------------------------------------------------------------------------------------------ the labeller
ANSWER = 'UNIT<TAB>core|touches|unrelated<TAB>why, in a few words'


def heads(kind, folder, per=PER_HEADS, out=print):
    head, rows = read_record(folder)
    if rows is None:
        raise TriageError('no %s in %s: run `triage run` first' % (FILE, folder))
    pend = [r for r in rows if r['label'] == 'pending']
    hd = os.path.join(folder, HEADS)
    os.makedirs(hd, exist_ok=True)
    for n in os.listdir(hd):
        if re.match(r'heads_\d+\.txt$', n):
            os.remove(os.path.join(hd, n))
    names = {}
    for u, _s, ln in gather_rows(folder):
        c = ln.split('\t')
        names[u] = (c[3] if len(c) > 3 else '', c[-1] if len(c) > 6 else '')
    files = []
    for k in range(0, len(pend), per):
        p = os.path.join(hd, 'heads_%02d.txt' % (k // per + 1))
        with open(p, 'w', encoding='utf-8', newline='\n') as fh:
            fh.write('triage heads (S115 TRIAGE): system %s; question: %s\n' % (head.get('system'), head.get('question')))
            fh.write('Label each unit for THIS system: core (the system\'s own code), touches (code of another system or library that the system\'s code '
                     'runs and whose result the question needs), unrelated (code the gather pulled in through a shared dispatcher: another system\'s '
                     'world). Decide from these header lines only; when unsure say touches. Answer one line per unit: %s\n\n' % ANSWER)
            for r in pend[k:k + per]:
                fh.write(head_block(folder, r, names.get(r['unit'], ('', ''))))
        files.append(p)
    for p in files:
        out('triage-labeller: label %s for system %s' % (p, head.get('system')))
    out('triage: %d pending units in %d head files; answers go to %s\\answers_NN.txt (one per heads_NN.txt), then `triage import %s --sheets %s`'
        % (len(pend), len(files), hd, kind, folder))
    return 0


def head_block(folder, r, tag_names):
    """one unit's header lines: the gather's facts, the sheet's unit / gpu / page lines, and per deep-read function its header, calls and notes"""
    o = ['## unit %d  (unit depth %s, reached only through a dispatcher: %s, page: %s%s)' % (r['unit'], r['udepth'], r['dispatcher_only'], r['page'],
                                                                                           '; ' + r['reason'] if r['reason'] else '')]
    if tag_names[0]:
        o.append('tag: ' + tag_names[0])
    if tag_names[1]:
        o.append('names: ' + tag_names[1][:300])
    try:
        with open(os.path.join(folder, r['sheet']), encoding='utf-8', errors='replace') as fh:
            for i, ln in enumerate(fh):
                s = ln.rstrip('\n')
                if 0 < i < 4 and (s.startswith('# unit') or s.startswith('gpu:') or s.startswith('page:')):
                    o.append(s)
                elif s.startswith('-- sub_') or s.lstrip().startswith(('calls:', '; notes:')):
                    o.append(s[:400])
    except OSError:
        o.append('(no sheet)')
    return '\n'.join(o) + '\n\n'


def import_answers(kind, folder, out=print):
    head, rows = read_record(folder)
    if rows is None:
        raise TriageError('no %s in %s' % (FILE, folder))
    hd = os.path.join(folder, HEADS)
    got, bad = {}, []
    for n in sorted(os.listdir(hd)) if os.path.isdir(hd) else ():
        if not re.match(r'answers_\d+\.txt$', n):
            continue
        with open(os.path.join(hd, n), encoding='utf-8', errors='replace') as fh:
            for ln in fh:
                c = [x.strip() for x in ln.rstrip('\n').split('\t')]
                if not c[0]:
                    continue
                m = re.match(r'(?:unit\s*)?(\d+)$', c[0])
                if not m or len(c) < 2 or c[1].lower() not in LABELS:
                    bad.append('%s: %s' % (n, ln.strip()[:80]))
                    continue
                got[int(m.group(1))] = (c[1].lower(), c[2] if len(c) > 2 else '')
    if bad:
        out('triage: PROBLEM: %d answer lines are not `%s` (first: %s); nothing imported' % (len(bad), ANSWER, bad[0]))
        return 2
    took = 0
    for r in rows:
        if r['label'] == 'pending' and r['unit'] in got:
            r['label'], r['reason'] = got[r['unit']]
            r['by'] = 'labeller'
            took += 1
    write_record(folder, head, rows)
    left = sum(1 for r in rows if r['label'] == 'pending')
    out('triage %s: imported %d labeller labels; %s%s' % (kind, took, count_line(rows), '; %d still pending' % left if left else ''))
    return 0 if not left else 1


# ------------------------------------------------------------------------------------------------------------------ apply, the plan gate
def list_units(path):
    """{sheet: line} of one batch list"""
    with open(path, encoding='utf-8', errors='replace') as fh:
        return [ln.rstrip('\n') for ln in fh if ln.strip()]


def apply(kind, folder, out=print):
    import qbatches
    head, rows = read_record(folder)
    if rows is None:
        raise TriageError('no %s in %s' % (FILE, folder))
    left = [r['unit'] for r in rows if r['label'] == 'pending']
    if left:
        out('triage: apply refused: %d units still pending (first %s): `triage heads` + the labeller + `triage import`' % (len(left), left[0]))
        return 2
    gs = gather_stamp(folder)
    if head.get('gather') != gs:
        out('triage: apply refused: %s is of another gather (batch.txt changed since `triage run`): run `triage run` again' % path_of(folder))
        return 2
    pre = os.path.join(folder, PRE)
    lists = sorted(n for n in os.listdir(folder) if qbatches.LIST_RX.match(n))
    stamp_p = os.path.join(pre, 'gather.sha1')
    if os.path.isdir(pre) and (not os.path.isfile(stamp_p) or open(stamp_p, encoding='utf-8').read().strip() != gs):
        shutil.rmtree(pre)                               # the lists of an older gather: this gather's lists are the ones in DIR now
    if not os.path.isdir(pre):
        os.makedirs(pre)
        for n in lists:
            shutil.copy2(os.path.join(folder, n), os.path.join(pre, n))
        with open(stamp_p, 'w', encoding='utf-8', newline='\n') as fh:
            fh.write(gs + '\n')
    src_lists = sorted(n for n in os.listdir(pre) if qbatches.LIST_RX.match(n))
    lab = {r['sheet']: r['label'] for r in rows}
    before, keep = 0, []
    for n in src_lists:
        for ln in list_units(os.path.join(pre, n)):
            before += 1
            sheet = ln.split('\t')[0].strip()
            if lab.get(sheet, 'core') in KEEP:               # a sheet the record does not know stays (never dropped unseen)
                p = os.path.join(folder, sheet)
                keep.append((ln, os.path.getsize(p) if os.path.isfile(p) else 0))
    code_first = is_code_first(folder, [r['sheet'] for r in rows[:3]])
    qbatches.write_lists(folder, keep, kind='codefirst' if code_first else None, say=False)
    after = len(keep)
    out('triage %s: applied: the lists hold %d of %d sheets (core + touches); the gather\'s lists are in %s' % (kind, after, before, pre))
    return 0


def is_code_first(folder, sheets):
    for s in sheets:
        try:
            with open(os.path.join(folder, s), encoding='utf-8', errors='replace') as fh:
                if fh.readline().lower().startswith('code-first sheet'):
                    return True
        except OSError:
            pass
    return False


def gate(folder, batches):
    """batch_tool plan's check on a gather folder -> None (fine) or the problem text. A gather = batch.txt present (the planted selftest folders of
    the other plan checks have none); batches [(nn, path, [sheets])] the folder's lists as plan read them"""
    if not os.path.isfile(os.path.join(folder, 'batch.txt')):
        return None
    head, rows = read_record(folder)
    if rows is None:
        return ('the gather has no triage (S115 TRIAGE): `py -I tools\\harness\\batch_tool.py triage run KIND --sheets %s --from ENTRIES --system NAME`, '
                'then heads / import / apply; or `plan ... --no-triage "WHY"`' % folder)
    if head.get('gather') != gather_stamp(folder):
        return ('the triage of %s is of another gather (batch.txt changed since `triage run`: a pick into the same folder): run `triage run` again'
                % folder)
    left = sum(1 for r in rows if r['label'] == 'pending')
    if left:
        return 'the triage of %s has %d pending units: `triage heads`, the labeller, `triage import`, `triage apply`' % (folder, left)
    cut = {r['sheet'] for r in rows if r['label'] == 'unrelated'}
    held = [s for _nn, _p, sheets in batches for s in sheets if s in cut]
    if held:
        return 'the lists of %s still hold %d units the triage labelled unrelated (first %s): `triage apply`' % (folder, len(held), held[0])
    return None


# ------------------------------------------------------------------------------------------------------------------ the store
TABLE = ('create table if not exists unit_triage(unit_id integer, system text, label text, reason text, by_ text, batch text, when_ text, '
         'primary key(unit_id, system))')


def store(kind, folder, db=None, out=print):
    import qread
    head, rows = read_record(folder)
    if rows is None:
        raise TriageError('no %s in %s' % (FILE, folder))
    system = head.get('system') or kind
    c = qread.open_rw(db)
    try:
        c.execute(TABLE)
        now = time.strftime('%Y-%m-%d %H:%M:%S')
        c.executemany('insert or replace into unit_triage values (?,?,?,?,?,?,?)',
                      [(r['unit'], system, r['label'], r['reason'], r['by'], 'triage_' + kind, now) for r in rows if r['label'] in LABELS])
        c.commit()
    finally:
        c.close()
    out('triage %s: stored %d labels for system %s in unit_triage (%s)' % (kind, sum(1 for r in rows if r['label'] in LABELS), system, db or qread.READ_DB))
    return 0


def show_lines(uid, c):
    """the triage labels of a unit for `q read show` (c: an open read store); [] when the table is absent"""
    try:
        got = c.execute('select system,label,reason,by_,batch,when_ from unit_triage where unit_id=? order by system', (uid,)).fetchall()
    except sqlite3.Error:
        return []
    return ['  triaged %s for %s (%s) [%s, %s, %s]: what the gather sent to deep reading, never a reading of the unit'
            % (lb, sy, rs or '-', by or '?', b, w[:16]) for sy, lb, rs, by, b, w in got]


# ------------------------------------------------------------------------------------------------------------------ the verb
def main(argv):
    import argparse
    ap = argparse.ArgumentParser(prog='batch_tool triage', description='the relevance triage between a gather and its deep reading (tools\\q\\qtriage.py)')
    ap.add_argument('cmd', choices=('run', 'heads', 'import', 'apply', 'store', 'status'))
    ap.add_argument('kind')
    ap.add_argument('--sheets', required=True)
    ap.add_argument('--from', dest='entries')
    ap.add_argument('--system')
    ap.add_argument('--depth', type=int, default=3)
    ap.add_argument('--own-lib', default='')
    ap.add_argument('--page', default=None, help='the system\'s own pages FILE[,FILE] (default docs\\systems\\*SYSTEM*.md): a unit they cite is kept')
    ap.add_argument('--question', default='')
    ap.add_argument('--exam')
    ap.add_argument('--dry', action='store_true')
    ap.add_argument('--per', type=int, default=PER_HEADS)
    ap.add_argument('--db')
    a = ap.parse_args(argv)
    try:
        if a.cmd == 'run':
            if not a.entries or not a.system:
                raise TriageError('triage run needs --from ENTRIES (the gather\'s own --from) and --system NAME')
            return run(a.kind, a.sheets, a.entries, a.system, a.depth, [x for x in a.own_lib.split(',') if x], a.question, a.exam, a.dry,
                       pages=None if a.page is None else [x for x in a.page.split(',') if x])
        if a.cmd == 'heads':
            return heads(a.kind, a.sheets, a.per)
        if a.cmd == 'import':
            return import_answers(a.kind, a.sheets)
        if a.cmd == 'apply':
            return apply(a.kind, a.sheets)
        if a.cmd == 'store':
            return store(a.kind, a.sheets, a.db)
        _h, rows = read_record(a.sheets)
        print('triage %s: %s' % (a.kind, count_line(rows) if rows is not None else 'no %s in %s' % (FILE, a.sheets)))
        return 0
    except TriageError as e:
        print('triage: PROBLEM: %s' % e)
        return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
