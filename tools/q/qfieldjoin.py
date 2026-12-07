r"""qfieldjoin (S111 FIELDJOIN): the field-level join between the game's code and ours, keyed by (struct root, byte offset). Makes "a field the game reads that our
replacement never reads" a table lookup (q ours for kind `fields`, q gamediff class UNREAD, q brief section `gamediff`).

    py tools\q\qfieldjoin.py [--stats] [--for FILE FUNC] [--unit N]

KEY = (root, offset). root is the field index's own root text: `g:8392DD88` (a struct reached through the pointer in that global: post settings S). Only g:
roots are joined: a `K` root (an absolute address) is mostly the image's constant pool, read by thousands of functions, so a shared K read links everything
(measured: 9737 of 10515 first-cut links were K); a parameter / local root has no name across the two sides.
GAME SIDE  fields.s2.db (q field's index, read-only): the R rows of a function on a g: root, plus the R rows of a callee that the index's argflow table
           says receives that g: root as an argument. Per game function; a unit is the union of its members (units.s1.db).
OUR SIDE   (1) out\feed\feed_keyed.tsv (q feed / qfeedkey.py): the rows whose key is `g:XXXXXXXX`, per (file, function);
           (2) CONSTANT NAMES that name a byte offset of a guest struct, from the table GENERATED out of src\ (qfieldstructs.py, S111 STRUCTWIDE: offset enums and
           offset constants, each resolved to a g: root by a feed row, a declaration statement, a sole global in scope or a function, else listed unresolved with
           its reason; post_settings::Off -> g:8392DD88 is one group). In a function body of a src file that defines the constant, includes its header or names its
           namespace, `kName`, `kName + N`, `kName + 4 * i` (4 words) and `all_finite(kName, n)` are reads of that offset (the feed does not see these: they are
           record accessors, post_settings::Float(r, kX), not guest reads).
           A function's reads include those of its callees in its own file and in the table's headers (3 levels; the ours store's `edge` table).
THE LINK RULE (qoursfor kind `fields`, marked [L]: a link from shared reads, not a citation): our function F follows game unit / function U when, on ONE root,
           F reads at least LINK_N (2) of the fields U reads there, and those shared fields are at least half of the smaller of the two sides' fields on that root
           and at least a quarter of the larger (a function that touches 2 of the 40 fields of a busy struct is a reader of it, not a follower; post_from_record::
           Build shares 19 of 53 / 22). A function sharing only one field is not linked.
UNREAD     for a linked pair: the fields U reads on the linked root that F and its callees never read.
           Ranked by the unit's rank (the tools cannot yet say how directly a field feeds a draw constant); the readers (game functions) are named.
"""
import collections
import csv
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

LINK_N = 2
CLOSURE_DEPTH = 3
MAX_UNREAD = 12                      # fields listed per pair in a lead / a note
# the table of named byte offsets of guest structs is GENERATED from src\ (qfieldstructs.py, S111 STRUCTWIDE): constants, the g: root each belongs to and how that
# was found; a group whose base cannot be resolved is listed there with its reason, not joined. post_settings::Off (-> g:8392DD88) is one of its groups.


# ---------------------------------------------------------------------------------------------------------------- the pure part
def parse_enum(text, enum):
    """{name: value} of the enumerators of `enum ENUM ... { ... };` in a header text"""
    m = re.search(r'\benum\s+' + re.escape(enum) + r'\b[^{]*\{(.*?)\};', text, re.S)
    out = {}
    if m:
        body = re.sub(r'//[^\n]*', '', m.group(1))
        for n, v in re.findall(r'\b(k\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)', body):
            out[n] = int(v, 0)
    return out


def strip_comments(text):
    return re.sub(r'//[^\n]*', '', text)


def const_reads(body, names):
    """the set of byte offsets a function body reads through the named constants (comments are not read)"""
    body = strip_comments(body)
    out = set()
    for m in re.finditer(r'\ball_finite\s*\(\s*(k\w+)\s*,\s*(\d+)', body):
        if m.group(1) in names:
            out.update(names[m.group(1)] + 4 * i for i in range(int(m.group(2))))
    for m in re.finditer(r'\b(k[A-Z]\w*)\b(?:(\s*\+\s*4\s*\*\s*\w+)|\s*\+\s*(\d+)\b)?', body):
        base = names.get(m.group(1))
        if base is None:
            continue
        if m.group(2):
            out.update(base + 4 * i for i in range(4))
        elif m.group(3):
            out.add(base + int(m.group(3)))
        else:
            out.add(base)
    return out


def merge(a, b):
    """a {root: set} unioned with another, in place on a"""
    for r, s in b.items():
        a.setdefault(r, set()).update(s)
    return a


def shared_of(f, u):
    """{root: sorted shared offsets} of two {root: set(offsets)}"""
    out = {}
    for r, s in f.items():
        x = s & u.get(r, set())
        if x:
            out[r] = sorted(x)
    return out


def link_of(f, u, n=LINK_N):
    """(root, shared offsets) of the root with the most shared fields when that is >= n, >= half of the smaller side and >= a quarter of the larger, else None"""
    best = None
    for r, x in shared_of(f, u).items():
        if len(x) >= n and 2 * len(x) >= min(len(f[r]), len(u[r])) and 4 * len(x) >= max(len(f[r]), len(u[r])) and (best is None or len(x) > len(best[1])):
            best = (r, x)
    return best


def unread_of(f, u, root):
    """the fields of U on `root` that F never reads"""
    return sorted(u.get(root, set()) - f.get(root, set()))


def fmt_off(root, off):
    return '+%d' % off


# ---------------------------------------------------------------------------------------------------------------- the game side
def game_fields(fields_db=None):
    """-> ({function: {root: set(offsets)}}, {(root, off): set(functions)}) from fields.s2.db: R rows of g: roots, and of callees fed such a root by argflow"""
    import sqlite3
    path = fields_db or os.path.join(ROOT, 'out', 'harness', 'index', 'fields.s2.db')
    if not os.path.exists(path):
        main = _main_root()
        path = os.path.join(main, 'out', 'harness', 'index', 'fields.s2.db')
    con = sqlite3.connect('file:%s?mode=ro' % path.replace('\\', '/'), uri=True)
    g, readers = {}, collections.defaultdict(set)
    try:
        q1 = ("select r.func, ro.text, r.off from rows r join roots ro on ro.id=r.root "
              "where r.rw='R' and ro.text like 'g:%'")
        q2 = ("select distinct r.func, gr.text, r.off from argflow af join roots gr on gr.id=af.groot "
              "join rows r on r.func=af.func and r.root=af.argroot where r.rw='R' and gr.text like 'g:%'")
        for q in (q1, q2):
            for f, root, off in con.execute(q):
                g.setdefault(f, {}).setdefault(root, set()).add(off)
                readers[(root, off)].add(f)
    finally:
        con.close()
    return g, readers


def _main_root():
    try:
        import qgamediff
        return qgamediff.main_root()
    except Exception:
        return ROOT


# ---------------------------------------------------------------------------------------------------------------- our side
def tail(name):
    return re.sub(r'\(.*$', '', name or '').strip().split('::')[-1]


def feed_reads(feed_tsv):
    """-> {(file, short function): {root: set(off)}} from the keyed feed table (g: rows of kind field)"""
    out = {}
    try:
        with open(feed_tsv, encoding='utf-8', newline='') as f:
            for r in csv.DictReader(f, delimiter='\t'):
                k = r.get('key') or ''
                if r.get('kind') != 'field' or not re.fullmatch(r'g:[0-9A-Fa-f]{8}', k) or not (r.get('off') or '').lstrip('-').isdigit():
                    continue
                out.setdefault((r['file'], r['func']), {}).setdefault(k, set()).add(int(r['off']))
    except OSError:
        pass
    return out


def const_fields(root, fns, rows, read_text=None):
    """-> {(file, full name): {root: set(off)}} from the generated table (qfieldstructs.build rows): fns = [(file, name, start, end)]. A function reads (root, off) when
    its body names a table constant that is in scope in its file (qfieldstructs.pick); a bare name the file cannot tell apart is dropped"""
    import qfieldstructs as SS
    out = {}
    texts = {}

    def text(rel):
        if rel not in texts:
            try:
                with open(os.path.join(root, rel.replace('/', os.sep)), encoding='utf-8', errors='replace') as f:
                    texts[rel] = f.read()
            except OSError:
                texts[rel] = ''
        return texts[rel]
    rt = read_text or text
    bare = SS.by_bare(rows)
    byfile = collections.defaultdict(list)
    for file, name, s, e in fns:
        byfile[file].append((name, s, e))
    for file, items in byfile.items():
        if not file.startswith('src/'):
            continue
        t = rt(file)
        mine = [n for n in bare if n in t]
        if not mine:
            continue
        inc = SS.includes_of(t)
        per_root = {}
        for n in mine:
            ok, _amb = SS.pick(bare[n], file, inc, t)
            for r in ok:
                per_root.setdefault(r['root'], {})[n] = r['off']
        if not per_root:
            continue
        lines = t.split('\n')
        for name, s, e in items:
            body = '\n'.join(lines[max(s - 1, 0):e])
            for rt_root, names in per_root.items():
                offs = const_reads(body, names)
                if offs:
                    out.setdefault((file, name), {}).setdefault(rt_root, set()).update(offs)
    return out


def close_reads(direct, edges, defined, headers, const_direct=None):
    """-> {(file, name): {root: set}} with each function's callees' reads added (same file or a struct header, CLOSURE_DEPTH levels).
    direct {key: reads}; edges {key: [callee text]}; defined {(file, tail): [keys]}; headers = the table's header files, or a function file -> the headers that file
    includes (a callee is looked up only in a header the caller's file includes: `Get` of one header is not `Get` of another).
    const_direct {key: reads} = the reads that come from the table's constants: a callee in ANOTHER file contributes only those (a header helper that reads a
    struct through the feed's address chain would otherwise make every function that includes the header a reader of it)"""
    out = {}
    for key in set(direct) | set(edges):
        acc = {}
        seen = {key}
        frontier = [key]
        for _ in range(CLOSURE_DEPTH + 1):
            nxt = []
            for k in frontier:
                src = direct if (const_direct is None or k[0] == key[0]) else const_direct
                if k in src:
                    merge(acc, src[k])
                for c in edges.get(k, ()):
                    t = tail(c)
                    for fl in dict.fromkeys([k[0]] + list(headers(k[0]) if callable(headers) else headers)):
                        for ck in defined.get((fl, t), ()):
                            if ck not in seen:
                                seen.add(ck)
                                nxt.append(ck)
            frontier = nxt
        if acc:
            out[key] = acc
    return out


def struct_rows(root, fns, readers=None, feed_tsv=None):
    """-> (rows, unresolved, info) of qfieldstructs.build for this checkout (the game's read offsets from `readers`, else fields.s2.db)"""
    import qfieldstructs as SS
    if readers is None:
        _g, readers = game_fields()
    roots = SS.game_offsets(readers)
    try:
        key = _structs_key(root, feed_tsv, roots, fns)
    except Exception:            # noqa: BLE001 - no key = no cache, the table as before
        return SS.build(root, feed_tsv, roots, fns)
    return _cached(STRUCTS_CACHE, root, key, lambda: SS.build(root, feed_tsv, roots, fns))


STRUCTS_CACHE = 'structs.s1.pkl'     # under out\harness\index (qcache_lint row 'structs.s1.pkl')


def _structs_key(root, feed_tsv, roots, fns):
    """the table's whole input: the builder's code (qfieldstructs and every q module it imports), every src file (path, size, mtime), the feed
    table's own stamp, the game's read offsets and our function list. Equal key = equal table."""
    import hashlib
    import qcodeclosure
    import qfeedensure
    h = hashlib.sha1()
    h.update(qcodeclosure.stamp('qfieldstructs.py').encode())
    h.update(qfeedensure.src_digest(root).encode())
    h.update((qfeedensure.read_stamp(feed_tsv) or repr(feed_tsv)).encode() if feed_tsv else b'-')
    h.update(repr(sorted((g, sorted(o)) for g, o in (roots or {}).items())).encode())     # {root name: set of offsets the game reads}
    h.update(repr(sorted(fns or [])).encode())
    return h.hexdigest()


FORCE_BUILD = False     # S115 QTAIL: True in qrefresh's builder (main): a stale cache is rebuilt, never read


def _cached(name, root, key, build):
    """S112 QLOOKFAST (2026-12-03, Jarrod: "Fix the q look absolutely"): qfieldstructs.build (~26 s) and the rest of our_fields (~8 s) scan every
    src file of ours and ran on EVERY `q ours for` / `q look` of one function. Each result depends only on its key, so it is built once per key
    and read after (written whole, tmp + replace; a different key overwrites it)."""
    import pickle
    path = os.path.join(root, 'out', 'harness', 'index', name)
    import qcontent     # S115 QTAIL: a worktree without the cache starts from main's copy (read only when its key matches, as any cache)
    qcontent.seed(root, path)
    try:
        with open(path, 'rb') as f:
            got = pickle.load(f)
        if isinstance(got, dict) and got.get('key') == key:
            return got['data']
        # S115 QTAIL: the S112 store rule (readers read, qrefresh rebuilds detached) for the MAIN checkout: after a merge that touched src every
        # `q look` / `q ours for` rebuilt this cache inline (~60 s, own CPU) until qrefresh's `oursfields` store (fired by the post-merge hook)
        # had; a stale copy is now read as it stands, said in one line. qrefresh's builder (main() below) and a worktree / fixture still build.
        if isinstance(got, dict) and 'data' in got and not FORCE_BUILD and os.path.isdir(os.path.join(root, '.git')):
            print('qfieldjoin: %s is stale (a src file, the feed or the code changed since it was built); read as it stands. '
                  'Rebuild: py -I tools\\q\\qrefresh.py --run --only oursfields' % name, file=sys.stderr)
            return got['data']
    except Exception:            # noqa: BLE001 - missing / unreadable / old form: build
        pass
    data = build()
    try:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        tmp = '%s.%d.tmp' % (path, os.getpid())
        with open(tmp, 'wb') as f:
            pickle.dump({'key': key, 'data': data}, f, protocol=pickle.HIGHEST_PROTOCOL)
        os.replace(tmp, path)
    except Exception:            # noqa: BLE001 - a cache that cannot be written is only slower
        pass
    return data


def our_fields(root=None, feed_tsv=None, oc=None, readers=None, table=None):
    """-> {(file, full function name): {root: set(offsets)}}, callees included. table = qfieldstructs rows (default: generated now)"""
    import qoursdb
    root = root or ROOT
    if not feed_tsv:
        import qfeedensure          # out\ is scratch: the table is rebuilt through q feed when missing or stale (S111 STRUCTWIDE2), else the main checkout's copy
        feed_tsv = qfeedensure.default_feed(root)
    own = oc is None
    if own:
        ctx = qoursdb.opened(root)
        oc, _info = ctx.__enter__()
    try:
        fns = [(r[0], r[1], r[2], r[3]) for r in oc.execute('select file, name, start, end from fn')]
        edges = collections.defaultdict(list)
        for file, name, callee in oc.execute('select file, name, callee from edge'):
            edges[(file, name)].append(callee)
    finally:
        if own:
            ctx.__exit__(None, None, None)
    if table is None:   # S112 QLOOKFAST: the whole result is one function of this key (the code, src, feed, game offsets, our fn / edge rows): built once per key
        if readers is None:
            _g, readers = game_fields()
        key = _ours_key(root, feed_tsv, readers, fns, edges)
        if key is not None:
            return _cached(OURS_CACHE, root, key, lambda: _our_fields_body(root, feed_tsv, readers, fns, edges, None))
    return _our_fields_body(root, feed_tsv, readers, fns, edges, table)


OURS_CACHE = 'ours_fields.s1.pkl'    # under out\harness\index (qcache_lint row 'ours_fields.s1.pkl')


def _ours_key(root, feed_tsv, readers, fns, edges):
    """our_fields' cache key (None = no cache): the structs key + qfieldjoin's own code closure + our call edges"""
    try:
        import hashlib
        import qcodeclosure
        import qfieldstructs as SS
        return hashlib.sha1((_structs_key(root, feed_tsv, SS.game_offsets(readers), fns) + qcodeclosure.stamp('qfieldjoin.py')
                             + repr(sorted((k, sorted(v)) for k, v in edges.items()))).encode()).hexdigest()
    except Exception:            # noqa: BLE001
        return None


def ours_fields_state(root=None):
    """-> ('fresh' | 'stale' | 'missing', why): qrefresh's check of ours_fields.s1.pkl (S112 QLOOKFAST); the builder is `qfieldjoin.py` (main)"""
    import pickle
    import qfeedensure
    import qoursdb
    root = root or ROOT
    path = os.path.join(root, 'out', 'harness', 'index', OURS_CACHE)
    if not os.path.exists(path):
        return 'missing', 'no %s' % OURS_CACHE
    with qoursdb.opened(root) as (oc, _i):
        fns = [(r[0], r[1], r[2], r[3]) for r in oc.execute('select file, name, start, end from fn')]
        edges = collections.defaultdict(list)
        for file, name, callee in oc.execute('select file, name, callee from edge'):
            edges[(file, name)].append(callee)
    _g, readers = game_fields()
    key = _ours_key(root, qfeedensure.default_feed(root, log=lambda s: None), readers, fns, edges)
    try:
        with open(path, 'rb') as f:
            got = pickle.load(f)
    except Exception as e:       # noqa: BLE001
        return 'stale', 'unreadable (%s)' % type(e).__name__
    return ('fresh', 'key matches') if isinstance(got, dict) and got.get('key') == key else ('stale', 'the code, a src file, the feed, the game offsets or our fn rows changed')


def _our_fields_body(root, feed_tsv, readers, fns, edges, table):
    import qfielduse        # S111 STRUCTWIDE2: the ours store has no function rows for most top-level headers: their functions come from the text brace scan
    fns = fns + qfielduse.extra_fns_of(root, {f[0] for f in fns})
    defined = collections.defaultdict(list)
    for file, name, _s, _e in fns:
        defined[(file, tail(name))].append((file, name))
    if table is None:
        table = struct_rows(root, fns, readers, feed_tsv)[0]
    direct = const_fields(root, fns, table)
    const_direct = {k: {r: set(s) for r, s in v.items()} for k, v in direct.items()}
    for (file, short), rd in feed_reads(feed_tsv).items():
        ks = defined.get((file, short)) or [(file, short)]
        for k in ks:
            merge(direct.setdefault(k, {}), rd)
    import qfieldstructs as SS
    hdrs = sorted({r['file'] for r in table})
    incl = {}

    def headers_of(file):
        if file not in incl:
            try:
                with open(os.path.join(root, file.replace('/', os.sep)), encoding='utf-8', errors='replace') as f:
                    inc = SS.includes_of(f.read())
            except OSError:
                inc = set()
            incl[file] = [h for h in hdrs if os.path.basename(h) in inc]
        return incl[file]
    return close_reads(direct, edges, defined, headers_of, const_direct)


# ---------------------------------------------------------------------------------------------------------------- the join
class Join:
    """game: {function: {root: set}}, ours: {(file, name): {root: set}}, readers: {(root, off): set(function)}; unit_of: {function: unit id}"""

    def __init__(self, game, ours, readers=None, unit_of=None, n=LINK_N):
        self.game, self.ours, self.readers, self.unit_of, self.n = game, ours, readers or {}, unit_of or {}, n
        self.by_unit = collections.defaultdict(list)
        for f, u in self.unit_of.items():
            if f in game:
                self.by_unit[u].append(f)
        self._inv = None

    @classmethod
    def real(cls, root=None):
        import qunits
        game, readers = game_fields()
        uc = qunits.open_units()
        unit_of = dict(uc.execute('select func, unit_id from units'))
        return cls(game, our_fields(root, readers=readers), readers, unit_of)

    def members_fields(self, members):
        acc = {}
        for m in members:
            merge(acc, self.game.get(m, {}))
        return acc

    def links(self, members):
        """-> [{'file', 'func', 'root', 'shared': [off], 'game': the member sharing the most, 'ours': reads of F}] for a unit's / function's members, best first"""
        u = self.members_fields(members)
        if not u:
            return []
        out = []
        for (file, name), f in self.ours.items():
            lk = link_of(f, u, self.n)
            if not lk:
                continue
            root, sh = lk
            best = max(members, key=lambda m: (len(set(sh) & self.game.get(m, {}).get(root, set())), -m))
            out.append({'file': file, 'func': name, 'root': root, 'shared': sh, 'n_unit': len(u.get(root, ())), 'game': best, 'ours': f})
        out.sort(key=lambda x: (-len(x['shared']), x['file'], x['func']))
        return out

    def unread(self, file, name, members):
        """-> [{'root', 'off', 'readers': [function]}] the g: fields the members read that this function of ours (and callees) does not, on its linked root"""
        f = self.ours.get((file, name))
        u = self.members_fields(members)
        if not f or not u:
            return []
        lk = link_of(f, u, self.n)
        if not lk:
            return []
        root = lk[0]
        return [{'root': root, 'off': o, 'readers': sorted(x for x in self.readers.get((root, o), ()) if x in members)} for o in unread_of(f, u, root)]


_JOIN = {}


def real_join(root=None):
    """one Join per process"""
    k = os.path.abspath(root or ROOT)
    if k not in _JOIN:
        _JOIN[k] = Join.real(root)
    return _JOIN[k]


def main(argv):
    import time
    global FORCE_BUILD
    FORCE_BUILD = True      # S115 QTAIL: this is qrefresh's `oursfields` builder: build what is stale
    t0 = time.time()
    j = real_join()
    print('join: %d game functions with g:/K reads, %d functions of ours with reads, %.1f s' % (len(j.game), len(j.ours), time.time() - t0))
    ks = [(k, v) for k, v in j.ours.items() if k[1].endswith('post_from_record::Build')]
    for k, v in ks:
        print(k, {r: len(s) for r, s in v.items()})
    if '--stats' in argv:
        t0 = time.time()
        nl = 0
        ulist = list(j.by_unit.items())
        for u, ms in ulist:
            nl += len(j.links(ms))
        print('links: %d (%d units) in %.1f s' % (nl, len(ulist), time.time() - t0))
    if '--report' in argv:
        report(j)
    return 0


def report(j):
    """the numbers STRUCTWIDE compares before / after: our-side keys, links, render100 units with a link, UNREAD pairs and fields"""
    import qgamediff
    import qourspages
    import qunits
    keys = {(r, o) for f in j.ours.values() for r, s in f.items() for o in s}
    print('our side: %d functions, %d (root, offset) fields keyed on %d roots' % (len(j.ours), len(keys), len({r for r, _o in keys})))
    nl = sum(len(j.links(ms)) for ms in j.by_unit.values())
    pager = qourspages.Pager.real()
    page_units = set().union(*pager.page_units.values()) if pager and pager.page_units else set()
    linked = sum(1 for u in page_units if j.by_unit.get(u) and j.links(j.by_unit[u]))
    pairs = qgamediff.unread_pairs(qunits.open_units(), page_units)
    print('fields links: %d over %d units; render100 units with a fields link (a first site): %d of %d' % (nl, len(j.by_unit), linked, len(page_units)))
    print('UNREAD pairs: %d, field leads: %d' % (len(pairs), sum(len(p['fields']) for p in pairs)))


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
