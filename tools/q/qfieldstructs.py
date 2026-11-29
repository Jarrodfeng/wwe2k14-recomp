r"""qfieldstructs (S111 STRUCTWIDE): the table of guest structs our code names by byte offset, found mechanically from src\ (it replaces the one-entry STRUCTS list of qfieldjoin.py).

    py tools\q\qfieldstructs.py [--root DIR] [--feed TSV]        (prints the table, the unresolved groups and their reasons)

WHAT IS FOUND  an OFFSET CONSTANT is a name that stands for a byte offset into one guest struct:
    (a) enum    a plain `enum [Name] [: type] { kA = 0, kB = 8, ... }` that is an offset table: >= 3 enumerators with a literal value, >= 80 % of the literal values
                multiples of 4 and the largest >= 32 and not a bit-flag set (>= 5 nonzero values, >= 90 % of them powers of two); a state / phase enum is 0, 1, 2, 3: it never passes;
                `enum class` is never an offset table here.
                (post_settings::Off: 70 words, 0..700.)
    (b) const   a `constexpr` integer named ...Off / ...Offset / ...Ofs (or kOff<Upper>...) with a value under 0x100000, or ANY constant (named so or not) that a
                keyed feed row proves (below), or a small constant (value under 0x100000; not named Count / Size / Bytes / Num / Max / Min / Stride / Len / Mask /
                Bit / Flag / Id / Key / Type / Base / Kind) in the SAME declaration statement as exactly one guest-data address
                (`kMgrPtr = 0x836F3AA8, kLiveView = 1488, kLiveFov = 1552;`: the author put the pointer and its offsets together).
RESOLVING THE BASE to a g: root (the global whose guest word holds the struct pointer; the same text the field index uses), strongest first, never guessed (Rule 5):
    E1 feed     a `g:XXXXXXXX` row of out\feed\feed_keyed.tsv whose source line names the constant `kName` (or `kName + N`) with value + N == the row's offset: that
                is the code's own base. An enum's members must all agree; two roots for one group = unresolved ("feed rows disagree").
    E3 stmt     no feed row, and the constant sits in a declaration statement that holds exactly one guest-data address (above): that address.
    E2 sole     no feed row, no statement address, and the SAME scope (file + enclosing namespace / struct) of the constant holds exactly ONE constant with a guest-data address
                (0x83000000..0x83FFFFFF): the struct pointer that scope names (post_settings::kGuestPointer = 0x8392DD88). Two or more = unresolved
                ("N globals in scope"); none = unresolved ("no global").
    A resolved root must be a g: root of the game's field index (fields.s2.db) and at least one member of the group must sit at an offset the game reads on that
    root, else the group is unresolved ("root has no game reads" / "no offset of the group is read by the game on <root>"): nothing could join it.
THE TABLE   one row per offset constant: file, scope, name, kind, offset, root, evidence, header (the file that defines it). qfieldjoin.const_fields reads a function
            of src\ as reading (root, offset) when its body names the constant and the constant is the one in scope there: the function's own file, a file that
            includes the defining header (by basename) or a file that names the header's namespace; a bare name that two different (root, offset) rows share and that
            the site cannot tell apart is dropped (counted as ambiguous), never joined.
"""
import collections
import csv
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

G_LO, G_HI = 0x83000000, 0x83FFFFFF
OFF_MAX = 0x100000
ENUM_RE = re.compile(r'\benum\s+(?P<cls>class\s+|struct\s+)?(?P<name>\w+)?\s*(?::\s*[\w:\s]+?)?\s*\{(?P<body>[^{}]*)\}')
MEMBER_RE = re.compile(r'\b(k[A-Z0-9_]\w*)\s*(?:=\s*([^,}]+))?')
OFF_NAME = re.compile(r'^k(?:\w*(?:Off|Offset|Ofs)|Off[A-Z]\w*)$')
PEER_SKIP = re.compile(r'(?:Count|Size|Bytes|Num|Max|Min|Stride|Len|Mask|Bit|Flag|Id|Key|Type|Base|Kind)')
TOKEN_RE = re.compile(r'\b((?:\w+::)*k[A-Z0-9_]\w*)\b(?:\s*\+\s*(\d+)\b)?')


INTEREST = re.compile(r'\benum\s|\b(?:constexpr|const)\s+(?:static\s+)?(?:std::)?(?:u?int(?:8|16|32|64)_t|unsigned|int|size_t|uint)\s+k[A-Z0-9_]')


class Lazy(dict):
    """{file: comment-stripped lines}, stripped on first use (the strip is a character loop over the file: only the files that hold constants need it up front)"""

    def __init__(self, raw, strip):
        super().__init__()
        self.raw, self.strip = raw, strip

    def get(self, k, d=None):
        return self[k] if k in self.raw else d

    def __missing__(self, k):
        v = self[k] = self.strip(self.raw[k].splitlines())
        return v


def lit(e):
    m = re.fullmatch(r'\s*(0[xX][0-9A-Fa-f]+|\d+)(?:[uU][lL]{0,2}|[lL]{1,2}[uU]?)?\s*', e or '')
    return int(m.group(1), 0) if m else None


def is_offset_enum(members):
    """members = [(name, literal value or None)] -> True when this enum is a table of byte offsets (see the module doc)"""
    vals = [v for _n, v in members if v is not None]
    nz = [v for v in vals if v]
    flags = len(nz) >= 5 and sum(1 for v in nz if v & (v - 1) == 0) * 10 >= len(nz) * 9        # 4, 8, 16, 32, 64 ...: a bit-flag enum
    return len(vals) >= 3 and sum(1 for v in vals if v % 4 == 0) * 5 >= len(vals) * 4 and max(vals) >= 32 and not flags


def parse_enums(text):
    """-> [(start offset in text, enum name or '', [(member, value or None)])] of the plain enums of a comment-stripped text; an implicit value follows the previous literal"""
    out = []
    for m in ENUM_RE.finditer(text):
        if m.group('cls'):
            continue
        mem, prev = [], None
        for mm in MEMBER_RE.finditer(m.group('body')):
            v = lit(mm.group(2)) if mm.group(2) is not None else (prev + 1 if prev is not None else 0)
            mem.append((mm.group(1), v))
            prev = v
        out.append((m.start(), m.group('name') or '', mem))
    return out


def feed_g_rows(feed_tsv):
    """-> [(file, line, root, off)] the g: field rows of the keyed feed"""
    out = []
    try:
        with open(feed_tsv, encoding='utf-8', newline='') as f:
            for r in csv.DictReader(f, delimiter='\t'):
                k = r.get('key') or ''
                if r.get('kind') == 'field' and re.fullmatch(r'g:[0-9A-Fa-f]{8}', k) and (r.get('off') or '').lstrip('-').isdigit() and (r.get('line') or '').isdigit():
                    out.append((r['file'], int(r['line']), k, int(r['off'])))
    except OSError:
        pass
    return out


def src_files(root):
    out = []
    for dp, _dn, fn in os.walk(os.path.join(root, 'src')):
        for f in fn:
            if f.endswith(('.h', '.cpp', '.inc')) and not f.endswith('_test.cpp'):
                out.append(os.path.join(dp, f))
    return sorted(out)


def game_offsets(readers):
    """{g: root: {offsets the game reads}} from qfieldjoin.game_fields()'s readers {(root, off): functions}"""
    d = collections.defaultdict(set)
    for (r, o) in readers:
        d[r].add(o)
    return d


def includes_of(text):
    return {os.path.basename(m) for m in re.findall(r'#\s*include\s+"([^"]+)"', text)}


def function_evidence(code, fns, cs, groups):
    """E4: -> {id(group): {roots}}. A function of ours whose body names a group's constant and exactly ONE guest-data address (named constant or literal) reads that
    constant's offset of that address's struct; the group is the one defined in the function's own file or in a header the file includes"""
    import qfeedconst
    allg = collections.defaultdict(list)
    for g in groups:
        for n in g['members']:
            allg[n].append(g)
    byfile = collections.defaultdict(list)
    for file, name, s, e in fns:
        byfile[file].append((s, e))
    out = collections.defaultdict(set)
    for file, items in byfile.items():
        lines = code.get(file)
        if not lines:
            continue
        incl, sc = None, None
        for s, e in items:
            text = '\n'.join(lines[max(s - 1, 0):e])
            toks = {m.group(1).split('::')[-1] for m in TOKEN_RE.finditer(text)}
            hit = [t for t in toks if t in allg]
            if not hit:
                continue
            if incl is None:
                incl = includes_of('\n'.join(lines))
                sc = qfeedconst.scope_lines(lines)
            ns = sc[max(s - 1, 0)]
            addrs = set()
            for m in re.finditer(r'\b((?:\w+::)*k[A-Z0-9_]\w*)\b', text):
                v = cs.lookup(m.group(1), file, ns)
                if v is not None and G_LO <= v <= G_HI:
                    addrs.add(v)
            addrs.update(int(x, 16) for x in re.findall(r'\b0[xX](83[0-9A-Fa-f]{6})\b', text) if G_LO <= int(x, 16) <= G_HI)
            if len(addrs) != 1:
                continue
            for t in hit:
                for g in allg[t]:
                    if g['file'] == file or os.path.basename(g['file']) in incl:
                        out[id(g)].add('g:%08X' % next(iter(addrs)))
    return out


def build(root=None, feed_tsv=None, roots=None, fns=None):
    """-> (rows, unresolved, info): rows = [{'file','scope','name','kind','off','root','evidence'}], unresolved = [{'file','scope','group','names','reason'}]
    roots = {g: root: {offsets the game reads}} (None = do not check)"""
    import qfeed
    import qfeedconst
    root = root or ROOT
    if feed_tsv is None:
        import qfeedensure          # out\ is scratch: rebuilt through q feed when missing or stale (S111 STRUCTWIDE2)
        feed_tsv = qfeedensure.default_feed(root)
    paths = src_files(root)
    rels = {p: os.path.relpath(p, root).replace('\\', '/') for p in paths}
    raw = {}
    for p in paths:
        with open(p, encoding='utf-8', errors='replace') as fh:
            raw[rels[p]] = fh.read()
    memo = {}
    orig_strip = qfeed.strip_code

    def strip_memo(lines):          # a file is stripped (a character loop: the dearest step) once, whoever asks
        k = '\n'.join(lines)
        if k not in memo:
            memo[k] = orig_strip(lines)
        return memo[k]
    qfeed.strip_code = strip_memo
    code = Lazy(raw, strip_memo)
    interesting = [rel for rel, t in raw.items() if INTEREST.search(t)]
    # candidates: groups of offset constants. group = {'file','scope','name','kind','members': {name: value}}
    groups = []
    for rel in interesting:
        lines = code[rel]
        text = '\n'.join(lines)
        marks = None
        for start, ename, mem in parse_enums(text):
            if is_offset_enum(mem):
                marks = marks or qfeedconst.scope_marks(text)
                groups.append({'file': rel, 'scope': qfeedconst.scope_at(marks, start), 'name': ename or '(anonymous enum)', 'kind': 'enum',
                               'members': {n: v for n, v in mem if v is not None}})
    saved = (qfeed.ROOT, qfeed.SRC)
    qfeed.ROOT, qfeed.SRC = root, os.path.join(root, 'src')      # load_consts names files relative to its ROOT: ours is the checkout being read
    try:
        cs = qfeed.load_consts([os.path.join(root, rel) for rel in interesting])
    finally:
        qfeed.ROOT, qfeed.SRC = saved
        qfeed.strip_code = orig_strip
    gl = collections.defaultdict(dict)       # (file, scope) -> {name: value} of guest-data addresses
    defs = collections.defaultdict(list)     # bare name -> [(file, scope, value)] of every small integer constant
    cgroup = {}                              # (file, scope, name) -> the const group
    for rel, d in cs.fileq.items():
        for q, v in d.items():
            scope, _s, name = q.rpartition('::')
            if G_LO <= v <= G_HI:
                gl[(rel, scope)][name] = v
            elif 0 <= v < OFF_MAX:
                defs[name].append((rel, scope, v))
                if OFF_NAME.match(name):
                    cgroup[(rel, scope, name)] = {'file': rel, 'scope': scope, 'name': name, 'kind': 'const', 'members': {name: v}}
    stmt_root = {}                           # (file, scope, name) -> 'g:XXXXXXXX' of the one address its declaration statement holds (E3)
    for rel in interesting:
        text = '\n'.join(code[rel])
        if 'constexpr' not in text and 'const ' not in text:
            continue
        marks = qfeedconst.scope_marks(text)
        for m in qfeed.CONST_RE.finditer(text):
            scope = qfeedconst.scope_at(marks, m.start())
            names = [mm.group(1) for part in m.group(1).split(',') for mm in [re.match(r'\s*(\w+)\s*(?:=|\{)', part)] if mm]
            vals = [(n, cs.fileq.get(rel, {}).get(qfeedconst.qual(scope, n))) for n in names]
            adr = [(n, v) for n, v in vals if v is not None and G_LO <= v <= G_HI]
            if len(adr) == 1:
                for n, v in vals:
                    if v is not None and 0 <= v < OFF_MAX and not PEER_SKIP.search(n):
                        stmt_root[(rel, scope, n)] = 'g:%08X' % adr[0][1]
                        cgroup.setdefault((rel, scope, n), {'file': rel, 'scope': scope, 'name': n, 'kind': 'const', 'members': {n: v}})
    groups.extend(cgroup.values())
    # E1: the feed rows' own source lines: the constant named there, with value + N == the row's offset, is an offset of that row's root
    egroups = collections.defaultdict(list)
    for g in groups:
        if g['kind'] == 'enum':
            for n in g['members']:
                egroups[n].append(g)
    ev = collections.defaultdict(lambda: collections.defaultdict(set))     # id(group) -> root -> {names}
    sc_cache = {}
    for file, line, key, off in feed_g_rows(feed_tsv):
        lines = code.get(file)
        if not lines or not (0 < line <= len(lines)):
            continue
        for m in TOKEN_RE.finditer(lines[line - 1]):
            bare, plus = m.group(1).split('::')[-1], int(m.group(2) or 0)
            ents = [('enum', g, g['members'][bare]) for g in egroups.get(bare, ()) if g['members'][bare] + plus == off]
            ents += [('const', (f, s, bare), v) for f, s, v in defs.get(bare, ()) if v + plus == off]
            same = [e for e in ents if (e[1]['file'] if e[0] == 'enum' else e[1][0]) == file]
            ents = same or ents
            if len(ents) != 1:
                continue
            kind, ref, v = ents[0]
            if kind == 'enum':
                g = ref
            else:       # a constant not named like an offset: the feed row proves it is one
                g = cgroup.setdefault(ref, {'file': ref[0], 'scope': ref[1], 'name': bare, 'kind': 'const', 'members': {bare: v}})
                if g not in groups:
                    groups.append(g)
            ev[id(g)][key].add(bare)
    fn_ev = function_evidence(code, fns, cs, groups) if fns else {}
    use_ev = {}
    if fns:             # E5: the uses of a constant (qfielduse.py), only for the groups no stronger evidence has settled
        import qfielduse
        need = {id(g) for g in groups if not ev.get(id(g)) and not (g['kind'] == 'const' and (g['file'], g['scope'], g['name']) in stmt_root)
                and len(gl.get((g['file'], g['scope']), {})) != 1}
        cache = {}

        def addr_of(text, file, ns):
            t = text.strip()
            m = re.fullmatch(r'0[xX]([0-9A-Fa-f]+)[uUlL]*', t)
            v = int(m.group(1), 16) if m else (cs.lookup(t, file, ns) if re.fullmatch(r'(?:\w+::)*k[A-Z0-9_]\w*', t) else None)
            return v if v is not None and G_LO <= v <= G_HI else None

        def ns_of(file, line):
            if file not in cache:
                cache[file] = qfeedconst.scope_lines(code[file])
            sl = cache[file]
            return sl[max(min(line, len(sl)) - 1, 0)] if sl else ''
        all_fns = list(fns) + qfielduse.extra_fns(root, raw, {f[0] for f in fns})
        use_ev = qfielduse.use_evidence(qfielduse.Ctx(code, raw, all_fns, addr_of, ns_of), groups, need, includes_of)
    rows, unres = [], []
    for g in groups:
        evr = ev.get(id(g), {})
        if len(evr) > 1:
            unres.append({'file': g['file'], 'scope': g['scope'], 'group': g['name'], 'names': len(g['members']), 'reason': 'feed rows disagree: ' + ' '.join(sorted(evr))})
            continue
        if evr:
            r, how = next(iter(evr)), 'feed'
        elif g['kind'] == 'const' and (g['file'], g['scope'], g['name']) in stmt_root:
            r, how = stmt_root[(g['file'], g['scope'], g['name'])], 'statement'
        else:
            gs = gl.get((g['file'], g['scope']), {})
            if len(gs) == 1:
                r, how = 'g:%08X' % next(iter(gs.values())), 'sole global ' + next(iter(gs))
            elif len(use_ev.get(id(g), ({}, 0))[0]) == 1:
                ucnt, unk = use_ev[id(g)]
                r, how = next(iter(ucnt)), 'uses %d of %d' % (sum(ucnt.values()), sum(ucnt.values()) + unk)
            elif len(use_ev.get(id(g), ({}, 0))[0]) > 1:
                ucnt, unk = use_ev[id(g)]
                unres.append({'file': g['file'], 'scope': g['scope'], 'group': g['name'], 'names': len(g['members']),
                              'reason': 'uses disagree: ' + ' '.join('%s x%d' % kv for kv in sorted(ucnt.items()))})
                continue
            elif len(fn_ev.get(id(g), ())) == 1:
                r, how = next(iter(fn_ev[id(g)])), 'function'
            else:
                unk = use_ev.get(id(g), ({}, 0))[1]
                unres.append({'file': g['file'], 'scope': g['scope'], 'group': g['name'], 'names': len(g['members']),
                              'reason': ('%d globals in scope' % len(gs) if gs else 'no global in scope') +
                                        ('; its functions name %d different guest addresses' % len(fn_ev[id(g)]) if len(fn_ev.get(id(g), ())) > 1 else '') +
                                        ('; %d uses, none on a global' % unk if unk else '')})
                continue
        if roots is not None:
            why = ('root %s has no game reads' % r if r not in roots else
                   ('no offset of the group is read by the game on %s' % r if not (roots[r] & set(g['members'].values())) else ''))
            if why:
                unres.append({'file': g['file'], 'scope': g['scope'], 'group': g['name'], 'names': len(g['members']), 'reason': why})
                continue
        for n, v in sorted(g['members'].items()):
            rows.append({'file': g['file'], 'scope': g['scope'], 'name': n, 'group': g['name'], 'kind': g['kind'], 'off': v, 'root': r, 'evidence': how})
    info = {'groups': len(groups), 'files': len(raw), 'files_with_constants': len(interesting),'enum_groups': sum(1 for g in groups if g['kind'] == 'enum'), 'const_groups': sum(1 for g in groups if g['kind'] == 'const')}
    return rows, unres, info


def by_bare(rows):
    d = collections.defaultdict(list)
    for r in rows:
        d[r['name']].append(r)
    return d


def pick(cands, file, text_includes, text):
    """the row(s) of one bare name that are in scope in `file` -> (rows or [], ambiguous bool): own file, a file that includes the defining header, a file that names its namespace"""
    ok = []
    for r in cands:
        stem = os.path.basename(r['file'])
        last = r['scope'].split('::')[-1] if r['scope'] else ''
        if r['file'] == file or stem in text_includes or (last and re.search(r'\b' + re.escape(last) + r'\s*::', text)):
            ok.append(r)
    if len({(r['root'], r['off']) for r in ok}) > 1:
        return [], True
    return ok[:1], False


def main(argv):
    root = ROOT
    feed = None
    if '--root' in argv:
        root = argv[argv.index('--root') + 1]
    if '--feed' in argv:
        feed = argv[argv.index('--feed') + 1]
    import qfieldjoin
    _g, readers = qfieldjoin.game_fields()
    import qoursdb
    with qoursdb.opened(root) as (oc, _info):
        fns = [(r[0], r[1], r[2], r[3]) for r in oc.execute('select file, name, start, end from fn')]
    rows, unres, info = build(root, feed, game_offsets(readers), fns)
    print('table: %d offset constants of %d structs (%s)' % (len(rows), len({(r['root']) for r in rows}), info))
    ev = collections.Counter(r['evidence'].split()[0] for r in rows)
    print('evidence:', dict(ev))
    print('by root:')
    for rt, n in collections.Counter(r['root'] for r in rows).most_common():
        fs = sorted({r['file'] for r in rows if r['root'] == rt})
        print('  %s %4d names  %s' % (rt, n, ' '.join(fs[:4])))
    print('unresolved groups: %d' % len(unres))
    for u in unres:
        print('  %s [%s] %s (%d names): %s' % (u['file'], u['scope'], u['group'], u['names'], u['reason']))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
