r"""qscreens_classes (S114 LODGE): every input-mixin class of the game (the class table of qscreens_input: 416 classes) with what the library
knows about it, so `q screens --vt 0xVT` answers any one of them in a second. A DERIVED view, never committed (review, rule 6): a cache in
out\harness\index\screens_classes.s1.<checkout>.json keyed on every file of the tree it reads (tree_key: src\mouse_rules, the mouse / touch
sources, the research notes, db\claims, db\screens\input_screens.json), the class table's key and the builders' code (qcodestamp); `--vt` /
`--classes` rebuild it by themselves when the key changed (a few seconds once the class table is cached; said on stderr).

    py tools\q\q.py screens --vt 0xVT|sub_CTOR         the class's stored entry (verdict, our rule rows with their cursor / cells / value / tab
                                                       fields, the other source lines naming it, the research notes' lines, the lodged claims,
                                                       the stored screens), then the class table's lines (qscreens_input)
    py tools\q\q.py screens --classes [--verdict RX]   the census: one line per class (mixin vt, object vt, verdict, rule rows / notes) and the
                                                       totals by verdict; q's --where filters the lines
    py tools\q\q.py screens --classes --rebuild        rebuild now, whatever the key says: the class table (index), the ctor roles (q class:
                                                       qstruct.ctors_of on the object vtable), the rule rows (src\mouse_rules\*.inc, parsed with
                                                       tools\menus\rows_by_name.py), the mouse / touch sources, the research notes
                                                       (docs\research\s114, s111), the lodged claims (db\claims) and the screens store
                                                       (db\screens\input_screens.json, qscreens_store)

One entry per class, our words and addresses only (the rule rows and comments are our source; the note lines are our notes):
  vt (the mixin's vtable), object (the class's own vtable, the page), at (the mixin's offset in the object), unit, ctors [[sub_X, role]]
  (role from qstruct.role_of, as `q class` prints it: ctor / dtor / dtor body; the real ctor first), purpose (the unit's stored reading: a
  reader model's words, not a [C] fact), rules [{name, file, fields, note, comment}] (every kRules row whose page_vt is the object or the
  mixin), src [{file, text}] (other lines of the mouse / touch sources naming the vt, the object or a ctor), notes [{note, lines}] (the lines of
  the research notes naming them), claims {n, rows} (the lodged claims on the vt / object / ctors or naming them), screens [label (source)]
  (the screens store's entries holding the mixin), verdict + verdict_by.
Verdicts (the first that applies): served (a rule row holds the page) | src (our mouse / touch source names it outside a rule row: a hook, a
constant, a NOT-admitted comment: read the line) | online / base / dead / served-elsewhere / no-input (a keyword of the notes' lines naming it:
a TOOL LABEL, [L] until the line is read) | note (a note names it, no keyword) | online-purpose (no note: the unit's reading says online) | open.
Selftest: py -I tools\q\qscreens_classes_selftest.py
"""
import glob
import hashlib
import json
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
NOTE_DIRS = ('docs/research/s114', 'docs/research/s111')          # the newest first: a class's s114 lines come before its s111 ones
SRC_GLOBS = ('src/mouse_*.h', 'src/mouse_rules/*', 'src/touch_*.h', 'src/menu_scroll.h', 'src/ui_list_rules.h')   # the census's source set
NOTES_MAX, LINES_MAX, LINE_CHARS = 5, 2, 240
SRC_MAX, CLAIMS_MAX, CLAIM_CHARS, COMMENT_CHARS, PURPOSE_CHARS = 3, 3, 170, 700, 130
HEX = re.compile(r'\b(?:0x|sub_)([0-9A-Fa-f]{8})\b')
# the note-keyword verdicts, in this order (a TOOL LABEL: the line is printed beside it)
KEYWORDS = (
    ('base', re.compile(r'\(a\) base')),                    # the census table's own markers first (LAST20: (a) base, (b) served, (d) online)
    ('online', re.compile(r'\(d\) online')),
    ('served-elsewhere', re.compile(r'\(b\) served')),
    ('online', re.compile(r'\bonline\b|xbox live', re.I)),
    ('base', re.compile(r'\bbase\b[^|]{0,80}(overwrit|never built|its own mixin)|base mixin|base class|\|\s*base\b', re.I)),
    ('dead', re.compile(r'dead ui|never built|no constructor stores|\bdead\b', re.I)),
    ('served-elsewhere', re.compile(r'\bserved by\b|\bserved:|served already|already serve|\bserves (it|them|the)\b', re.I)),
    ('no-input', re.compile(r'no press handler|takes no (input|press)|\bno input\b', re.I)),
    ('no-row', re.compile(r'\bno rows?\b|\bno cells\b|nothing to (add|walk)|nothing a click|\bnot carried\b', re.I)),
    ('open-lead', re.compile(r'\bNOT settled\b|\bopen lead\b')),
)
ONLINE_PURPOSE = re.compile(r'\bonline\b|xbox live|\blobby\b|community creations|leaderboard', re.I)


def _root(r):
    return r or REPO        # read at call time (a test points REPO elsewhere)


def hx(v):
    return '0x%08X' % v


# ---------------------------------------------------------------- the rule rows (our source)
CONST = re.compile(r'\b(k\w+)\s*=\s*(0x[0-9A-Fa-f]{8})[uU]?\b')
NAMESPACE = re.compile(r'\bnamespace\s+([\w:]+)')


def constants(root=None):
    """{(namespace, name): value} and {name: {values}} of the `kName = 0x........` constants of src\\mouse_rules\\*.h and src\\mouse_*.h (a rule's
    page_vt may name one: caa_rules::kTopVtable)"""
    by_ns, by_name = {}, {}
    for p in sorted(glob.glob(os.path.join(_root(root), 'src', 'mouse_rules', '*.h')) + glob.glob(os.path.join(_root(root), 'src', 'mouse_*.h'))):
        with open(p, encoding='utf-8', errors='replace') as f:
            text = f.read()
        spaces = {n.split('::')[-1] for n in NAMESPACE.findall(text)}
        for name, v in CONST.findall(text):
            by_name.setdefault(name, set()).add(int(v, 16))
            for ns in spaces:
                by_ns[(ns, name)] = int(v, 16)
    return by_ns, by_name


def const_value(text, consts):
    """a page_vt's text -> its value: a literal, or a constant (qualified: by its namespace; bare: when one value has the name); None = unknown"""
    t = text.strip().rstrip('uU')
    if re.fullmatch(r'0[xX][0-9A-Fa-f]+|\d+', t):
        return int(t, 0)
    parts = [x for x in t.split('::') if x]
    if not parts:
        return None
    by_ns, by_name = consts
    if len(parts) > 1 and (parts[-2], parts[-1]) in by_ns:
        return by_ns[(parts[-2], parts[-1])]
    vals = by_name.get(parts[-1]) or set()
    return next(iter(vals)) if len(vals) == 1 else None


def rule_rows(root=None):
    """-> [{name, file, page_vt, page_off, fields, note, comment}]: every top-level `{...}` row of src\\mouse_rules\\*.inc (not *_hooks.inc), its
    designated fields as written (nested aggregates as Type{k = v, ...}), and the comment lines just above it"""
    root = _root(root)
    menus = os.path.normpath(os.path.join(HERE, '..', 'menus'))      # the parser is code (tools\menus\rows_by_name.py); root is only where the rows are
    if menus not in sys.path:
        sys.path.insert(0, menus)
    import rows_by_name as rb
    consts = constants(root)
    out = []
    for p in sorted(glob.glob(os.path.join(root, 'src', 'mouse_rules', '*.inc'))):
        if p.endswith('_hooks.inc'):
            continue
        with open(p, encoding='utf-8', errors='replace') as f:
            text = f.read()
        toks = rb.tokenize(text)
        j, comment = 0, []
        while j < len(toks):
            t = toks[j]
            if t.kind == 'lc' and t.start - text.rfind('\n', 0, t.start) - 1 > 0:     # an indented comment: the row's (column 0 = the file's header)
                comment.append(t.text[2:].strip())
            elif t.kind == 'op' and t.text == '{':
                e = rb.match_close(toks, j)
                row = {'file': os.path.basename(p), 'comment': ' '.join(comment)[:COMMENT_CHARS], 'fields': {}}
                for a in rb.parse_group(toks, j, e):
                    if a.designator:
                        row['fields'][a.designator] = rb._joined([x for x in a.toks if x.kind not in ('lc', 'bc')])
                fl = row.pop('fields')
                row['name'] = fl.pop('name', '').strip('"')
                row['note'] = fl.pop('note', '').strip('"')
                fl.pop('hook', None)
                pv = fl.pop('page_vt', '')
                row['page_vt'] = const_value(pv, consts)
                if row['page_vt'] is not None and not re.fullmatch(r'0[xX][0-9A-Fa-f]+[uU]?', pv.strip()):
                    fl = dict([('page_vt', '%s (= 0x%08X)' % (pv, row['page_vt']))] + list(fl.items()))
                row['page_off'] = fl.get('page_off')
                row['fields'] = '; '.join('%s = %s' % (k, re.sub(r'\s+', ' ', v)) for k, v in fl.items())
                out.append(row)
                comment = []
                j = e
            elif t.kind not in ('ws', 'bc'):
                comment = []
            j += 1
    return out


# ---------------------------------------------------------------- text sources
def rel(p, root=None):
    return os.path.relpath(p, _root(root)).replace('\\', '/')


def src_files(root=None):
    seen = []
    for g in SRC_GLOBS:
        for p in sorted(glob.glob(os.path.join(_root(root), *g.split('/')))):
            if os.path.isfile(p) and p not in seen:
                seen.append(p)
    return seen


def note_files(root=None):
    out = []
    for d in NOTE_DIRS:
        out += sorted(glob.glob(os.path.join(_root(root), *d.split('/'), '*.md')))
    return out


CODE_FENCES = ('current', 'new', 'file', 'delete', 'proof', 'cpp', 'c++', 'python', 'py', 'text')


def mentions(paths, keys, root=None):
    """-> {key int: [(path, line text)]}: the lines of the files naming 0xKEY / sub_KEY (any case), in file order; in a note (.md) the lines of
    a code fence (a note's carried edits: current / new / file / proof, a code listing) are not the note's words about a class and are skipped"""
    out = {}
    for p in paths:
        fence = None
        with open(p, encoding='utf-8', errors='replace') as f:
            for line in f:
                if p.endswith('.md'):
                    m = re.match(r'^(`{3,})\s*(\S*)', line)
                    if m and fence is None:
                        fence = (m.group(1), m.group(2).lower())
                        continue
                    if m and fence and len(m.group(1)) >= len(fence[0]) and not m.group(2):
                        fence = None
                        continue
                    if fence and fence[1] in CODE_FENCES:
                        continue
                hit = {int(m.group(1), 16) for m in HEX.finditer(line)} & keys
                for k in hit:
                    out.setdefault(k, []).append((rel(p, root), line.strip()))
    return out


def tidy(line):
    s = re.sub(r'\s*\|\s*', ' | ', line.strip().strip('|')).replace('**', '').replace('`', '')
    s = re.sub(r'\s+', ' ', s)
    return s[:LINE_CHARS] + (' ...' if len(s) > LINE_CHARS else '')


def load_claims(root=None):
    rows = []
    for p in sorted(glob.glob(os.path.join(_root(root), 'db', 'claims', '*.json'))):
        try:
            with open(p, encoding='utf-8') as f:
                d = json.load(f)
        except (OSError, ValueError):
            continue
        for r in d if isinstance(d, list) else []:
            if isinstance(r, dict) and r.get('address'):
                rows.append(r)
    return rows


def note_name(n):
    return os.path.splitext(os.path.basename(n or ''))[0]


# ---------------------------------------------------------------- the build
def names_of(e):
    """the addresses an entry answers for: its mixin vt, object vt and ctors"""
    return {int(x, 16) for x in [e['vt'], e.get('object')] + [c[0].replace('sub_', '0x') for c in e.get('ctors') or []] if x}


def subject(line, names):
    """the line is ABOUT the class: its first address is the class's (a table row's first column, a sentence's subject), not a list that names it"""
    m = HEX.search(line)
    return bool(m) and int(m.group(1), 16) in names


def verdict_of(e):
    """(verdict, by) from an entry's rules / src / notes / purpose (the module docstring's order); a note keyword counts only on a line whose
    first address is the class's (subject())"""
    if e['rules']:
        return 'served', 'rule %s (src/mouse_rules/%s)' % (', '.join(r['name'] for r in e['rules']), ', '.join(sorted({r['file'] for r in e['rules']})))
    if e['src']:
        return 'src', '%s: %s [read the line: a hook or list that serves it, or a comment that says it is NOT served]' % (
            e['src'][0]['file'], e['src'][0]['text'][:160])
    if e.get('screens'):
        return 'screen', 'a stored screen block: %s' % e['screens'][0]
    names = names_of(e)
    for word, rx in KEYWORDS:
        for n in e['notes']:
            for ln in n['lines']:
                if subject(ln, names) and rx.search(ln):
                    return word, '%s says "%s" [tool label: read the line]' % (note_name(n['note']), rx.search(ln).group(0))
    about = [n for n in e['notes'] if any(subject(ln, names) for ln in n['lines'])]
    if about:
        return 'note', '%s (a line about it, no verdict keyword: read it)' % note_name(about[0]['note'])
    if e.get('purpose') and ONLINE_PURPOSE.search(e['purpose']):
        return 'online-purpose', 'the unit\'s reading says online (a reader model\'s words)'
    if e['notes']:
        return 'mentioned', '%s names it in passing (no line about it)' % note_name(e['notes'][0]['note'])
    return 'open', 'no rule row, source line or note names it'


def build_entries(table, roles, purposes, rules, src_hits, note_hits, claims, screens):
    """pure: -> [entry]. table = the class table (qscreens_input), roles {func: role}, purposes {unit: text}, rules (rule_rows), src_hits /
    note_hits (mentions), claims (load_claims rows), screens [(label, source, [mixin ints])]"""
    by_addr, by_text = {}, {}
    for r in claims:
        try:
            a = int(str(r['address']), 16)
        except ValueError:
            continue
        by_addr.setdefault(a, []).append(r)
        for m in HEX.finditer(r.get('claim') or ''):
            by_text.setdefault(int(m.group(1), 16), []).append(r)
    out = []
    for c in table['classes']:
        vt, obj = c['vt'], c.get('object_vt')
        cts = sorted(c.get('ctors') or [], key=lambda x: (roles.get(x['func'], 'ctor') != 'ctor', x['func']))
        keys = [vt] + ([obj] if obj else [])
        names = keys + [x['func'] for x in cts]
        unit = cts[0]['unit'] if cts else ((c.get('units') or [None])[0])
        e = {'vt': hx(vt), 'object': hx(obj) if obj else None, 'at': c.get('mixin_off'), 'unit': unit,
             'ctors': [['sub_%08X' % x['func'], roles.get(x['func'], 'ctor?')] for x in cts], 'purpose': (purposes.get(unit) or '')[:PURPOSE_CHARS]}
        own = set(names)
        e['rules'] = [{k: r[k] for k in ('name', 'file', 'fields', 'note', 'comment')} for r in rules if holds(c, r)]
        rule_files = {r['file'] for r in e['rules']}
        src, seen = [], set()
        for k in names:
            for p, ln in src_hits.get(k, ()):
                if (p, ln) in seen or (os.path.basename(p) in rule_files and p.endswith('.inc')):
                    continue
                seen.add((p, ln))
                src.append({'file': p, 'text': tidy(ln)})
        e['src'] = src[:SRC_MAX]
        per = {}
        for k in names:
            for p, ln in note_hits.get(k, ()):
                lines = per.setdefault(p, [])
                t = tidy(ln)
                if t not in lines:
                    lines.append(t)
        order = sorted(per, key=lambda p: (NOTE_DIRS.index(os.path.dirname(p)) if os.path.dirname(p) in NOTE_DIRS else 9, -len(per[p]), p))
        e['notes'] = [{'note': p, 'lines': sorted(per[p], key=lambda ln: not subject(ln, own))[:LINES_MAX]} for p in order[:NOTES_MAX]]
        e['notes_more'] = max(0, len(order) - NOTES_MAX)
        rows, seen_c = [], set()
        for k in names:
            for r in by_addr.get(k, []) + (by_text.get(k, []) if k in keys else []):
                key = (r.get('address'), r.get('claim'))
                if key not in seen_c:
                    seen_c.add(key)
                    rows.append(r)
        rows.sort(key=lambda r: (not str(r.get('note', '')).startswith('docs/research/s114'), str(r.get('note'))))
        e['claims'] = {'n': len(rows), 'rows': [[str(r['address']), r.get('mark') or '?', note_name(r.get('note')), (r.get('claim') or '')[:CLAIM_CHARS]]
                                                for r in rows[:CLAIMS_MAX]]}
        e['screens'] = ['%s (%s)' % (lab, src_) for lab, src_, mixins in screens if vt in mixins]
        e['verdict'], e['verdict_by'] = verdict_of(e)
        out.append(e)
    return out


def holds(c, r):
    """the rule row r finds the class c's mixin: its page is the mixin itself (page_off 0), the class's object with the mixin at page_off, or a
    sub-object at +o of the object with o + page_off = the mixin's offset (the 12267 list object at O+592, mixin at its +28 = O+620). A page_off
    that is no literal (a named constant) is taken as matching"""
    pv, mo = r['page_vt'], c.get('mixin_off')
    if pv is None:
        return False
    if pv == c['vt']:
        return True
    try:
        po = int(str(r.get('page_off') or '0').strip(), 0)
    except ValueError:
        po = None
    if pv == c.get('object_vt'):
        return po is None or mo is None or po == mo
    return mo is not None and any(v == pv and o and (po is None or o + po == mo) for o, v in c.get('siblings') or [])


def outer_objects(table, sl, qsrc, src):
    """a class the table built no ctor row for (its vtables stored inline by a slot function, e.g. 0x8205DE38 by sub_82A91C30) has no object
    vt: take it from a function that stores the mixin vt at this+OFF and a class vtable at this+0 (its destructor does: q class's subobject
    rule), so a rule row naming the object finds the class. The table is a copy in memory; the class table cache is not touched."""
    for c in table['classes']:
        if c.get('object_vt'):
            continue
        for f in src.stores_of(c['vt']):
            try:
                consts = sl.this_consts(sl.facts(f))
            except Exception:       # noqa: BLE001 - a function qslice cannot read gives nothing
                continue
            offs = [o for o, vals in consts.items() if o and c['vt'] in vals]
            outer = [v for v in consts.get(0, ()) if v != c['vt'] and qsrc.is_vt(v)]
            if offs and outer:
                c['object_vt'], c['mixin_off'] = outer[0], offs[0]
                break


def rules_digest(root=None):
    """sha1 (12 hex) of every file of src\\mouse_rules (its path and bytes, CRLF folded): the rule rows, adapters and hooks the store read"""
    h = hashlib.sha1()
    base = os.path.join(_root(root), 'src', 'mouse_rules')
    for p in sorted(glob.glob(os.path.join(base, '*'))):
        if os.path.isfile(p):
            with open(p, 'rb') as f:
                h.update(os.path.basename(p).encode() + b'\0' + f.read().replace(b'\r\n', b'\n') + b'\0')
    return h.hexdigest()[:12]


def input_files(root=None):
    """every other file of the tree the build reads (review: the rules digest and the s114 note NAMES alone missed a note or claim edited in
    place, a stored screen block, a mouse / touch source line): the source set, the research notes, the lodged claims, the screens store"""
    r = _root(root)
    return (src_files(root) + note_files(root) + sorted(glob.glob(os.path.join(r, 'db', 'claims', '*.json')))
            + [os.path.join(r, 'db', 'screens', 'input_screens.json')])


def inputs_digest(root=None):
    """sha1 (12 hex) of input_files (each path and its bytes, CRLF folded)"""
    h = hashlib.sha1()
    for p in input_files(root):
        if os.path.isfile(p):
            with open(p, 'rb') as f:
                h.update(rel(p, root).encode() + b'\0' + f.read().replace(b'\r\n', b'\n') + b'\0')
    return h.hexdigest()[:12]


# ---------------------------------------------------------------- the cache (S114 LODGE review: a derived view is never committed)
CACHE_NAME = 'screens_classes.s1.%s.json'      # one file per checkout (the repo path's hash): a worktree and the main checkout do not evict each other
CODE_FILES = ('qscreens_classes.py', 'qscreens_store.py', 'qscreens_input.py', 'qscreens_input_src.py', 'qstruct.py', 'qslice.py',
              '../menus/rows_by_name.py')


def tree_key(root=None):
    """the tree's part of the key: every file of the tree the build reads (rules_digest, inputs_digest)"""
    return {'rules': rules_digest(root), 'inputs': inputs_digest(root)}


def key_of():
    """the cache key: the tree's inputs, the class table's own key (index, units db, its code) and the code of the builders (qcodestamp)"""
    import qcodestamp
    import qscreens_input_src as R
    return dict(tree_key(), table=R.key_of(), code=qcodestamp.stamp(*CODE_FILES))


def cache_path():
    import qnames
    return os.path.join(qnames.IDX, CACHE_NAME % hashlib.sha1(os.path.normcase(REPO).encode()).hexdigest()[:8])


def read_file(p):
    """-> the file's dict ({'key', 'meta', 'classes'}), or None (missing / unreadable)"""
    try:
        with open(p, encoding='utf-8') as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def cached(key, build, path):
    """the view at path when its key is `key`, else build() -> (entries, meta), written with the key. -> ({'meta', 'classes'}, rebuilt)"""
    d = read_file(path)
    if d and d.get('key') == key:
        return {'meta': d.get('meta') or {}, 'classes': d.get('classes') or []}, False
    entries, meta = build()
    save(entries, path, meta, key)
    return {'meta': meta, 'classes': entries}, True


def rebuild(path=None, out=print):
    """`q screens --classes --rebuild`: build now (whatever the key says) and write the cache (or path); prints one line"""
    t0 = time.time()
    entries, meta = build()
    p = path or cache_path()
    save(entries, p, meta, None if path else key_of())
    out('q screens --classes --rebuild: %d classes in %s (%.0f s); %s' % (len(entries), p, time.time() - t0, totals_text(entries)))
    return 0


def build():
    """the real build (index + sources) -> (entries, meta)"""
    import sqlite3
    import qnames
    import qread
    import qreadbest
    import qscreens_input_src as R
    import qscreens_store
    import qslice
    import qstruct
    table = R.load()
    con = qnames.ro(qnames.INDEX_DB)
    con.row_factory = sqlite3.Row
    qsrc = qslice.QSource(con)
    sl = qslice.Slicer(qsrc)
    roles = {}
    for c in table['classes']:
        for v in (c.get('object_vt'), c['vt']):
            if not v:
                continue
            try:
                for f, role in qstruct.ctors_of(sl, qsrc, v):
                    roles.setdefault(f, role)
            except Exception:       # noqa: BLE001 - a class qstruct cannot read keeps role 'ctor?' (said in the entry)
                pass
    outer_objects(table, sl, qsrc, R.Real())
    rc = qread.open_ro()
    purposes = {}
    for c in table['classes']:
        for u in [x['unit'] for x in c.get('ctors') or []] + (c.get('units') or [])[:1]:
            if u is not None and u not in purposes and rc is not None:
                b = qreadbest.best_row(rc, u)
                purposes[u] = re.sub(r'\s+', ' ', (b or {}).get('purpose') or '')
    names = set()
    for c in table['classes']:
        names |= {c['vt']} | ({c['object_vt']} if c.get('object_vt') else set()) | {x['func'] for x in c.get('ctors') or []}
    srcs, notes = src_files(), note_files()
    screens = [(e['screen'], e.get('source') or '?', {int(x['mixin'], 16) for x in e['classes']}) for e in qscreens_store.load_entries()]
    entries = build_entries(table, roles, purposes, rule_rows(), mentions(srcs, names), mentions(notes, names), load_claims(), screens)
    return entries, {'built': time.strftime('%Y-%m-%d %H:%M')}


def save(entries, path, meta=None, key=None):
    p = os.path.abspath(path)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    about = ('q screens --vt / --classes: every input-mixin class of the game with our rule rows, source lines, notes, claims and screens '
             '(tools/q/qscreens_classes.py: a cache, rebuilt by itself when its key changes). Our words and addresses only.')
    body = ',\n'.join(' ' + json.dumps(e, sort_keys=True) for e in sorted(entries, key=lambda e: e['vt']))     # one class per line
    tmp = '%s.tmp%d' % (p, os.getpid())
    with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
        f.write('{"about": %s,\n "key": %s,\n "meta": %s,\n "classes": [\n%s\n]}\n' % (
            json.dumps(about), json.dumps(key, sort_keys=True), json.dumps(meta or {}, sort_keys=True), body))
    os.replace(tmp, p)


def load(path=None):
    """-> {'meta', 'classes': [entry]}. path: that file as it is (a test's; missing = empty). Default: the cache, rebuilt first when its key
    (the tree's inputs, the class table, the builders' code) changed; the rebuild says so on stderr"""
    if path:
        d = read_file(path) or {}
        return {'meta': d.get('meta') or {}, 'classes': d.get('classes') or []}
    t0 = time.time()
    store, rebuilt = cached(key_of(), build, cache_path())
    if rebuilt:
        print('(q screens: the input-class view was rebuilt, its inputs changed: %d classes, %.0f s)' % (len(store['classes']), time.time() - t0),
              file=sys.stderr)
    return store


def index(store):
    """{int: entry} by mixin vt, object vt and every ctor"""
    ix = {}
    for e in store['classes']:
        for k in [e['vt'], e.get('object')] + [c[0].replace('sub_', '0x') for c in e.get('ctors') or []]:
            if k:
                ix.setdefault(int(k, 16), e)
    return ix


def resolve(text, store):
    """0xVT | sub_X | vt:0xVT -> the entry (mixin vt, object vt or a ctor), or None"""
    m = HEX.search(text or '') or re.fullmatch(r'(?:vt:)?([0-9A-Fa-f]{8})', (text or '').strip())
    return index(store).get(int(m.group(1), 16)) if m else None


def order_ctors(table, store):
    """put each class's real ctor first in the class table (in memory), by the stored roles: the class lines of q screens --input / --vt then
    name the constructor, not a destructor body (S114 LODGE)"""
    role = {int(c[0][4:], 16): c[1] for e in store['classes'] for c in e.get('ctors') or []}
    for c in table.get('classes', []):
        if c.get('ctors'):
            c['ctors'].sort(key=lambda x: role.get(x['func'], 'ctor') != 'ctor')
    return table



# ---------------------------------------------------------------- printing
def entry_lines(e):
    ls = ['class %s  [the input-class view, rebuilt from our rows, sources, notes and claims]  verdict: %s  (%s)' % (e['vt'], e['verdict'], e['verdict_by'])]
    ls.append('  object vt %s  mixin at this+%s  unit %s  ctors %s' % (e.get('object') or '?', e['at'] if e.get('at') is not None else '?', e.get('unit'),
                                                                     ', '.join('%s [%s]' % (f, r) for f, r in e.get('ctors') or []) or 'none'))
    if e.get('purpose'):
        ls.append('  unit purpose (a reader model\'s words): %s' % e['purpose'])
    for r in e.get('rules') or []:
        ls.append('  rule %s (src/mouse_rules/%s): %s' % (r['name'], r['file'], r['fields']))
        if r.get('note'):
            ls.append('    note: %s' % r['note'])
        if r.get('comment'):
            ls.append('    comment: %s' % r['comment'])
    for s in e.get('src') or []:
        ls.append('  src %s: %s' % (s['file'], s['text']))
    for n in e.get('notes') or []:
        for ln in n['lines']:
            ls.append('  note %s: %s' % (note_name(n['note']), ln))
    if e.get('notes_more'):
        ls.append('  (+%d more notes name it: q fact %s)' % (e['notes_more'], e['vt']))
    cl = e.get('claims') or {}
    if cl.get('n'):
        ls.append('  claims: %d lodged on it (q db / q fact %s)%s' % (cl['n'], e['vt'], '; the first %d:' % len(cl['rows']) if cl['n'] > len(cl['rows']) else ':'))
        for a, mk, nt, txt in cl['rows']:
            ls.append('    %s [%s] %s: %s' % (a, mk, nt, txt))
    for s in e.get('screens') or []:
        ls.append('  stored screen: %s (q screens --input "%s")' % (s, re.escape(s.rsplit(' (', 1)[0])))
    return ls


def vt_lines(text, store):
    e = resolve(text, store)
    if e is None:
        return None, ['%s: not one of the %d input-mixin classes of the class table (a mixin vt, its object vt or a ctor)' % (text, len(store['classes']))]
    return int(e['vt'], 16), entry_lines(e)


def totals_text(entries):
    n = {}
    for e in entries:
        n[e['verdict']] = n.get(e['verdict'], 0) + 1
    return '%d classes: %s' % (len(entries), ', '.join('%s %d' % kv for kv in sorted(n.items(), key=lambda kv: -kv[1])))


def census_line(e):
    what = (', '.join(r['name'] for r in e['rules']) + ' [%s]' % ', '.join(sorted({r['file'][:-4] for r in e['rules']})) if e['rules']
            else note_name(e['notes'][0]['note']) if e['notes'] else (e.get('purpose') or '')[:80])
    return '%s  object %s  +%s  unit %-6s %-16s %s' % (e['vt'], e.get('object') or '-', e['at'] if e.get('at') is not None else '?', e.get('unit'), e['verdict'], what)


def main_classes(a, path=None):
    """`q screens --classes [--rebuild] [--verdict RX]`"""
    if getattr(a, 'rebuild', False):
        return rebuild(path)
    store = load(path)
    if not store['classes']:
        print('q screens --classes: no input classes (the class table is empty: is the q index built?)')
        return 1
    rx = re.compile(a.verdict, re.I) if getattr(a, 'verdict', None) else None
    shown = [e for e in store['classes'] if not rx or rx.search(e['verdict'])]
    for e in shown:
        print(census_line(e))
    print('shown %d of %d classes (built %s); totals: %s' % (len(shown), len(store['classes']), store['meta'].get('built', '?'), totals_text(store['classes'])))
    print('(verdicts: served = a rule row holds the page; src = named by a mouse / touch source outside a rule row (a hook, a list core, or a '
          'comment saying it is NOT served: read the line); online / base / dead / '
          'served-elsewhere / no-input = a keyword of a note line naming it (a tool label: q screens --vt VT prints the line); note = a note names it; '
          'online-purpose = only the unit\'s reading says online; open = nothing names it. tools/q/qscreens_classes.py)')
    return 0
