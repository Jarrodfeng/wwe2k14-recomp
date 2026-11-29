r"""qscreens_store (lane SCREENJOIN2): which class takes a menu screen's input, as a STORED code-settled answer, read by `q screens --input`.

    py tools\q\q.py screens --input [RX]                 a screen with a stored entry prints it first, marked STORED; every other screen prints the unit join, marked GUESS
    py tools\q\q.py screens --input [RX] --sheet DIR [--blind]
                                                         one sheet per screen (DIR\<screen>.txt), DIR\batch.txt and DIR\batch_list_NN (tools\q\qbatches.py), for
                                                         `py -I tools\harness\batch_tool.py plan KIND --sheets DIR`; --blind is q's ONE blind switch (tools\q\qblind.py:
                                                         q.main takes it out of argv, run() asks qblind.on()): the stored answers are off the sheets and off the
                                                         printed screens, and the lodged claims with them (an audit of a reader against the known answers)
    py tools\q\q.py screens --input --store ANSWER_FILE [--into STORE_COPY]
                                                         a reader's answer blocks (ANSWER_FORMAT) into db\screens\input.json (--into: that file instead, a pilot's
                                                         own copy until its answers are audited against the committed store); a block is refused when a class line's
                                                         functions are not in its evidence (real_ties: a function that stores the class's vtables, or one of its
                                                         own slot functions; the class vtables, the shared tick / fill / move / dispatch and any other address
                                                         do not count), and so is a block for a screen another source settled; the others are
                                                         stored (an entry replaces the screen's old one from the same source)

Before this, `q screens --input` joined a class to a screen only by units (a heuristic cluster by link order), and the creation screens (mode:arena / caw / moves /
threads / story) reached no class at all, while probes had settled each one. The store holds those answers; the heuristic fills only the screens with no entry.

The store, db\screens\input.json, is our own words and addresses (no game text), one entry per screen:
  screen, classes [{mixin, object, at, role, adapter}], row_rule, unknowns, evidence [addresses], confidence C | L | U, source (the note or the batch)
  adapter = how a hover reaches the cursor the game moves: plain | scroll | outside cursor | child mixin | run-time base | edge paging | setter
Why its own file and not the read store or db\claims: the read store (read.s2.db) keys a reading on a UNIT and is not committed; a claim keys on ONE address.
This answer keys on a SCREEN and joins several addresses; the claims stay in db\claims and each sheet shows the ones on its addresses.
Pure logic + the store file here; the index is read through qscreens_input / qscreens_input_src (the class table cache) only by run() and write_sheets(). Selftest:
py -I tools\q\qscreens_store_selftest.py
"""
import contextlib
import io
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import qscreens_input as I  # noqa: E402

STORE_PATH = os.path.normpath(os.path.join(HERE, '..', '..', 'db', 'screens', 'input.json'))
ADAPTERS = ('plain', 'scroll', 'outside cursor', 'child mixin', 'run-time base', 'edge paging', 'setter')
MARKS = ('C', 'L', 'U')
ADDR = re.compile(r'\b(?:sub_|0x)([0-9A-Fa-f]{8})\b')
KEY = re.compile(r'^(screen|class|row rule|unknowns|evidence|confidence|source)\s*:\s*(.*)$', re.I)
DISPATCH = 0x823BC8C0  # the shared dispatch (slot 3 of every mixin the CREATEIN* notes dumped): like tick / fill / move, not a class's own address
SLOTS = (1, 3, 4, 8, 22, 23, 24)      # tick, dispatch, move, fill, accept, back, post-move (the slots of every family the S111 CREATEIN* notes read)
CAND_MAX = 16        # candidate classes written on one sheet (the stored ones first)
UNIT_MAX = 24        # units listed on one sheet
CLAIM_MAX = 20       # lodged claim rows on one sheet
PLANT = ''           # selftest only: 'heuristic_wins' = the planted twin in which the unit join overrides a stored entry (must FAIL the stored check)

ANSWER_FORMAT = r"""Answer format (one block per screen; store: py tools\q\q.py screens --input --store ANSWER_FILE --into THE_STORE_COPY_YOUR_PLAN_LINE_NAMES):
### SCREEN
screen: SCREEN
class: mixin 0xMIXINVT | object 0xOBJECTVT | at +OFF | role WHAT IT IS ON THE SCREEN | adapter plain|scroll|outside cursor|child mixin|run-time base|edge paging|setter
(one class: line per class that takes presses on the screen; the main one first)
row rule: which element row k draws, or why it is not known
unknowns: what the sheet does not settle
evidence: the addresses that show it (ctor / slot functions / claims on the sheet); the class vtables alone are not evidence
confidence: C (the code on the sheet settles it) | L | U
source: your batch name"""


# ---------------------------------------------------------------- the store file
def load_store(path=None):
    """-> {screen: entry}; a missing file is an empty store"""
    p = path or STORE_PATH
    if not os.path.exists(p):
        return {}
    with open(p, encoding='utf-8') as f:
        d = json.load(f)
    return {e['screen']: e for e in d.get('screens', [])}


def save_store(entries, path=None):
    p = os.path.abspath(path or STORE_PATH)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    about = 'q screens --input: the class whose mixin takes each menu screen\'s presses, settled from code (tools/q/qscreens_store.py). Our words and addresses only.'
    body = ',\n'.join(' ' + json.dumps(entries[k], sort_keys=True) for k in sorted(entries))      # one screen per line: a diff shows the screen that changed
    tmp = '%s.tmp%d' % (p, os.getpid())
    with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
        f.write('{"about": %s,\n "screens": [\n%s\n]}\n' % (json.dumps(about), body))
    os.replace(tmp, p)


# ---------------------------------------------------------------- the reader's answer
def clean(line):
    return re.sub(r'^[-*]\s+', '', line.strip()).replace('**', '').replace('`', '').strip()


def parse_class(text):
    """'mixin 0x.. | object 0x.. | at +N | role .. | adapter ..' -> dict, or a refusal reason (str)"""
    d = {'mixin': None, 'object': None, 'at': None, 'role': '', 'adapter': ''}
    for part in [p.strip() for p in text.split('|') if p.strip()]:
        k, _, v = part.partition(' ')
        k, v = k.lower(), v.strip()
        if k in ('mixin', 'object'):
            m = ADDR.search(v) or re.fullmatch(r'([0-9A-Fa-f]{8})', v)
            d[k] = '0x%08X' % int(m.group(1), 16) if m else None
        elif k == 'at':
            m = re.search(r'(\d+)', v)
            d['at'] = int(m.group(1)) if m else None
        elif k == 'role':
            d['role'] = v
        elif k == 'adapter':
            d['adapter'] = v.lower()
    if d['mixin'] is None:
        return 'a class line names no mixin vtable'
    if d['adapter'] not in ADAPTERS:
        return 'adapter %r is not one of: %s' % (d['adapter'], ', '.join(ADAPTERS))
    return d


def real_ties():
    """-> ties(vt): the functions the index ties to a class vtable: the ones that store it (its ctors) and its own slot words, never the shared tick / fill /
    move / dispatch every mixin holds (review: an evidence of only those, a zero word or an address of no class must not settle a screen)"""
    import qscreens_input_src as R
    src = R.Real()
    shared = {I.TICK, I.FILL, I.MOVE, DISPATCH}
    return lambda vt: set(src.stores_of(vt)) | {w for w in src.table_words(vt) if w and w not in shared}


def untied(classes, evidence, ties):
    """the class lines none of whose functions (ties of its mixin and object vtables) the evidence names"""
    ev = {int(a, 16) for a in evidence}
    out = []
    for c in classes:
        tie = set()
        for v in (c['mixin'], c.get('object')):
            if v:
                tie |= ties(int(v, 16))
        if not ev & tie:
            out.append(c['mixin'])
    return out


def parse_answer(text, source='', ties=None):
    """-> (entries [dict], refused [(label, reason)]): one entry per `### SCREEN` block. A block is refused when it names no class, a class line is malformed,
    the confidence is not C / L / U, its evidence cites no address beyond the class vtables it answers with (the answer is not its own evidence), or (with
    ties, the index's: store_main) a class line none of whose functions the evidence names."""
    raw, cur = [], None
    for line in text.splitlines():
        h = re.match(r'^\s*#{2,3}\s*(.*?)\s*$', line)
        if h:
            cur = {'label': h.group(1).strip(), 'lines': []}
            raw.append(cur)
        elif cur is not None:
            cur['lines'].append(line)
    entries, refused = [], []
    for b in raw:
        e = {'screen': b['label'], 'classes': [], 'row_rule': '', 'unknowns': '', 'evidence': [], 'confidence': '', 'source': source}
        bad = None
        for line in b['lines']:
            k = KEY.match(clean(line))
            if not k:
                continue
            key, rest = k.group(1).lower(), k.group(2).strip()
            if key == 'screen':
                e['screen'] = rest or e['screen']
            elif key == 'class':
                c = parse_class(rest)
                if isinstance(c, str):
                    bad = bad or c
                else:
                    e['classes'].append(c)
            elif key == 'row rule':
                e['row_rule'] = rest
            elif key == 'unknowns':
                e['unknowns'] = rest
            elif key == 'evidence':
                e['evidence'] = list(dict.fromkeys(e['evidence'] + ['0x%08X' % int(a, 16) for a in ADDR.findall(rest)]))
            elif key == 'confidence':
                e['confidence'] = rest[:1].upper()
            elif key == 'source':
                e['source'] = rest or source
        own = {v for c in e['classes'] for v in (c['mixin'], c['object']) if v}
        if bad:
            refused.append((b['label'], bad))
        elif not e['classes']:
            refused.append((b['label'], 'no class: line'))
        elif e['confidence'] not in MARKS:
            refused.append((b['label'], 'confidence is not C / L / U'))
        elif not [a for a in e['evidence'] if a not in own]:
            refused.append((b['label'], 'the evidence cites no address beyond the class vtables it answers with'))
        elif ties is not None and untied(e['classes'], e['evidence'], ties):
            refused.append((b['label'], 'the evidence names no function of %s (a function that stores its vtables, or one of its own slot functions; '
                            'the shared tick / fill / move / dispatch do not count)' % ', '.join(untied(e['classes'], e['evidence'], ties))))
        else:
            entries.append(e)
    return entries, refused


def store_main(answer_path, store_path=None, out=print, ties=None):
    """`screens --input --store FILE`: 0 every block stored, 1 some refused (the rest stored), 2 nothing stored. ties: real_ties() (the index) unless given.
    A block replaces a screen's entry only when it comes from the same source (review: a reader's batch, stored into the committed file, would otherwise
    overwrite a screen a note settled; a correction of a note's answer is made under that note's source)"""
    with open(answer_path, encoding='utf-8', errors='replace') as f:
        entries, refused = parse_answer(f.read(), os.path.splitext(os.path.basename(answer_path))[0], real_ties() if ties is None else ties)
    st = load_store(store_path)
    for e in [e for e in entries if st.get(e['screen'], {}).get('source', e['source']) != e['source']]:
        entries.remove(e)
        refused.append((e['screen'], 'already settled by %s (source %s does not replace it; a correction is stored under the settling source)'
                        % (st[e['screen']]['source'], e['source'])))
    for lab, why in refused:
        out('REFUSED %s: %s' % (lab, why))
    if not entries:
        out('q screens --input --store: nothing stored (%d blocks refused)' % len(refused))
        return 2
    for e in entries:
        st[e['screen']] = e
    save_store(st, store_path)
    out('q screens --input --store: %d stored (%s), %d refused; store %s now holds %d screens' % (
        len(entries), ', '.join(e['screen'] for e in entries), len(refused), store_path or STORE_PATH, len(st)))
    return 1 if refused else 0


# ---------------------------------------------------------------- printed rows
def stored_lines(label, entry, by_vt, detail=True):
    """the STORED block of a screen: one line per stored class, the row rule, unknowns, evidence; then the class table's lines of each class"""
    out = ['%s  [STORED answer, %s, %s: db\\screens\\input.json]' % (label, entry.get('confidence') or '?', entry.get('source') or '?')]
    for c in entry['classes']:
        out.append('  mixin vt %s  object vt %s  at this+%s: %s (adapter %s)' % (c['mixin'], c.get('object') or '?', c.get('at') if c.get('at') is not None else '?',
                                                                            c.get('role') or '-', c.get('adapter') or '?'))
    out.append('  row rule (stored): %s' % (entry.get('row_rule') or '-'))
    out.append('  unknowns: %s' % (entry.get('unknowns') or '-'))
    out.append('  evidence: %s' % (' '.join(entry.get('evidence') or []) or '-'))
    if detail:
        for c in entry['classes']:
            t = by_vt.get(int(c['mixin'], 16))
            out += I.class_lines(t, how='vtable') if t else ['  mixin vt %s: not in the class table (no tick / fill / move slot read)' % c['mixin']]
    return out


def screen_lines(label, rows, entry, by_vt, show_all=False):
    """a screen's block: the stored entry when there is one (the unit join is then not printed), else the unit join marked GUESS"""
    if entry and PLANT != 'heuristic_wins':
        return stored_lines(label, entry, by_vt)
    ls = I.render(label, rows, show_all)
    if rows:
        ls.insert(1, '  GUESS (no stored answer): classes joined by units, a heuristic cluster by link order; settle it: q screens --input RX --sheet DIR')
    return ls


def ordered(sel, store):
    """the stored screens first (a short pack cut keeps them), then the others, each in the screens' order"""
    return [x for x in sel if x[0] in store] + [x for x in sel if x[0] not in store]


def run(joined, units, c, rx, a, table=None, store=None):
    """the `screens --input` verb with the store; --unit / --vt go to qscreens_input.run unchanged; --sheet DIR writes the sheets. Prints; returns 0"""
    if table is None:
        import qscreens_input_src as R
        table = R.load()
    import qblind
    blind = qblind.on()       # q's one blind switch: q.main takes --blind out of argv (no verb sees it); our stored answers are labels, so they are off
    store = {} if blind else load_store() if store is None else store
    if a.unit is not None or a.vt:
        return I.run(joined, units, c, rx, a, table)
    view = [s for s in joined if not rx or rx.search(' | '.join([s['name']] + [h[0] for h in s['hits']]))]
    by_vt = {x['vt']: x for x in table['classes']}
    if getattr(a, 'sheet', None):
        return write_sheets(a.sheet, view, units, c, table, store, by_vt, blind=blind)
    sel = ordered(I.classes_for(table, view, a.all), store)
    if a.json:
        print(json.dumps({'selection': [{'label': lab, 'stored': store.get(lab), 'classes': [] if lab in store else
                                         [{'class': c_, 'unit': u, 'how': h, 'ref': r_} for c_, u, h, r_ in rows]} for lab, rows in sel],
                          'slots': table['slots'], 'totals': {'classes': len(table['classes']), 'steps': len(table['steps']), 'counts': table['counts']}}, default=list))
        return 0
    for lab, rows in sel:
        if not rows and not rx and lab not in store:
            continue
        print('\n'.join(screen_lines(lab, rows, store.get(lab), by_vt, a.all)))
    nst = sum(1 for lab, _ in sel if lab in store)
    print('shown %d of %d screens; %d with a STORED answer (db\\screens\\input.json), the others a GUESS' % (len(sel), len(joined), nst))
    print(I.totals_line(table, sum(1 for lab, r in sel if r or lab in store), len(view)))
    print('(STORED = a code-settled answer, tools/q/qscreens_store.py; GUESS = a class joined to a screen by units, a heuristic cluster by link order: see q unit; '
          '`unknown` = nothing in the object reads it; modal slots %s)' % ', '.join('%s %s' % kv for kv in sorted(table['slots'].items())))
    return 0


# ---------------------------------------------------------------- sheets
def sheet_name(screen):
    return re.sub(r'[^A-Za-z0-9]+', '_', screen).strip('_') + '.txt'


def candidates(s, table, entry, by_vt):
    """-> [(class, how)]: the stored classes first, then every class the unit join reaches over ALL the screen's units"""
    out, seen = [], set()
    for sc in (entry or {}).get('classes', []):
        v = int(sc['mixin'], 16)
        if v in by_vt and v not in seen:
            seen.add(v)
            out.append((by_vt[v], 'stored'))
    for _lab, rows in I.classes_for(table, [s], True):
        for c, u, how, _ref in rows:
            key = c.get('vt', ('step', c.get('step')))
            if key not in seen:
                seen.add(key)
                out.append((c, 'unit %s %s' % (u, how)))
    return out


def class_block(c, how, words_of, unit_of):
    """a candidate class on a sheet: the class table's lines, its ctors, and the words of the slots the families use"""
    ls = I.class_lines(c, how='vtable')
    ls[0] += '   [%s]' % how
    if 'vt' not in c:
        return ls
    ls.append('      ctors: %s' % (', '.join('sub_%08X (unit %s)' % (x['func'], x['unit']) for x in c['ctors'][:4]) or '-'))
    w = words_of(c['vt'])
    ls.append('      slots: %s' % ', '.join('%d sub_%08X%s' % (k, w[k], (' (unit %s)' % unit_of(w[k])) if unit_of(w[k]) is not None else '')
                                          for k in SLOTS if k < len(w) and w[k]))
    return ls


def addrs_of(cands, words_of):
    """the addresses whose lodged claims a sheet shows: each candidate's vtables, ctors and own slot functions (never the shared tick / fill / move / dispatch)"""
    out = set()
    for c, _h in cands:
        if 'vt' not in c:
            continue
        out |= {c['vt']} | ({c['object_vt']} if c.get('object_vt') else set()) | {x['func'] for x in c['ctors']}
        w = words_of(c['vt'])
        out |= {w[k] for k in SLOTS if k < len(w) and w[k] and w[k] not in (I.TICK, I.FILL, I.MOVE, DISPATCH)}
    return out


def sheet_text(s, cands, entry, purposes, census, claim_lines, words_of, unit_of, blind=False):
    """one screen's sheet: the question, the stored answer (none / hidden when blind), the census row, the texts, the units, the candidate classes, the claims,
    the answer format"""
    ls = ['screen-input sheet: %s' % s['name'],
          'Question: which class\'s input mixin takes the presses on this screen (UP / DOWN / A / B reach it through the shared tick / fill / move)? Use only this sheet.',
          'stored answer: %s' % ('not shown (blind sheet)' if blind else 'none' if not entry else '')]
    if entry and not blind:
        ls += stored_lines(s['name'], entry, {}, detail=False)[1:]
    ls.append('mouse census: %s' % (census or 'no row'))
    ls.append('texts: %s' % ('; '.join('%s "%s"' % (role, text) for text, role, _ids, _m in s['hits'][:8]) or '-'))
    us = s['units']
    ls.append('units (%d; the screen\'s units, most texts first; stored purposes):' % len(us))
    for e in us[:UNIT_MAX]:
        ls.append('  unit %-6s %s' % (e['unit'], purposes.get(e['unit']) or '-'))
    if len(us) > UNIT_MAX:
        ls.append('  ... %d more units' % (len(us) - UNIT_MAX))
    ls.append('candidate classes (%d; stored first, then the unit join over every unit of the screen; slots 1 tick, 3 dispatch, 4 move, 8 fill, 22 accept, 23 back, 24 post-move):'
              % len(cands))
    for c, how in cands[:CAND_MAX]:
        ls += class_block(c, how, words_of, unit_of)
    if len(cands) > CAND_MAX:
        ls.append('  ... %d more classes: q screens --input "%s" --all' % (len(cands) - CAND_MAX, re.escape(s['name'])))
    if not cands:
        ls.append('  none: no class has a ctor or an own slot function in these units; answer U unless the units\' purposes name the class')
    ls += claim_lines or ['claims: none lodged on these addresses']
    ls += ['', ANSWER_FORMAT]
    return '\n'.join(ls) + '\n'


def write_sheets(folder, view, units, c, table, store, by_vt, blind=False):
    """`--sheet DIR`: a sheet per screen of the view, batch.txt and batch_list_NN; prints the count, the sizes and the plan call. store = {} when blind"""
    import qbatches
    import qclaimview
    import qreadbest
    import qscreens_input_src as R
    import qscreens_mouse
    src = R.Real()
    memo = {}

    def words_of(vt):
        if vt not in memo:
            memo[vt] = src.table_words(vt)
        return memo[vt]

    def purpose(u):
        b = qreadbest.best_row(c, u) if c is not None else None
        return re.sub(r'\s+', ' ', (b or {}).get('purpose') or '')[:160]
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        qscreens_mouse.run(view, units, lambda c_, u: purpose(u)[:110], c, None, False, False, True)      # the same purposes `q screens --mouse` classifies with
    census = {r['name']: qscreens_mouse.row_line(r).strip() for r in json.loads(buf.getvalue() or '{}').get('screens', [])}
    rows_all = qclaimview.all_rows()
    os.makedirs(folder, exist_ok=True)
    rows, with_cands, sizes = [], 0, []
    for s in view:
        entry = store.get(s['name'])
        cands = candidates(s, table, entry, by_vt)
        with_cands += bool(cands)
        hits = [r for r in rows_all if qclaimview.addr_of(r) in addrs_of(cands[:CAND_MAX], words_of)]
        cl = qclaimview.block(hits, 'claims on the candidates\' vtables / ctors / slot functions', 'q fact', cap=CLAIM_MAX)
        purposes = {e['unit']: purpose(e['unit']) for e in s['units'][:UNIT_MAX]}
        txt = sheet_text(s, cands, entry, purposes, census.get(s['name']), cl, words_of, src.unit_of, blind)
        name = sheet_name(s['name'])
        with open(os.path.join(folder, name), 'w', encoding='utf-8', newline='\n') as f:
            f.write(txt)
        n = len(txt.encode('utf-8'))
        sizes.append((n, s['name']))
        rows.append(('%s\t%s\t%d candidates\t%s' % (name, s['name'], len(cands), 'blind' if blind else 'stored' if entry else 'open'), n))
    with open(os.path.join(folder, 'batch.txt'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(''.join(ln + '\n' for ln, _ in rows))
    qbatches.write_lists(folder, rows)
    sz = sorted(x[0] for x in sizes)
    print('sheets: %d written in %s, %d with candidate classes, %d with a stored answer shown; bytes min %d median %d max %d (%s)' % (
        len(rows), folder, with_cands, sum(1 for s in view if s['name'] in store), sz[0] if sz else 0, sz[len(sz) // 2] if sz else 0, sz[-1] if sz else 0,
        max(sizes)[1] if sizes else '-'))
    print('next: py -I tools\\harness\\batch_tool.py plan screeninput --sheets %s' % folder)
    return 0
