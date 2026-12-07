r"""qincl_graph: our include graph for `q incl` (S115 QINCL; the HUBSPLIT / HUBSPLIT2 / LONGPOLE scratch hubs.py / sim.py / b5.py made a tool).

Nodes: every C / C++ file under src\ tools\ probes\ equiv\ (.h .hpp .inl .inc .cpp .cc .c). Edges: its QUOTED includes, every #if branch taken (an upper
bound), read by cvar_shard's blanking and directive reader (the lines cvar_shard.scan_text reads, with hook_units' directives_kept installed), resolved
from the includer's folder, then src\, then the root (the HUBSPLIT rule). A game unit also has an edge to its forced include (the PCH header:
src/pch_main.h for the main group, hook_units.main_group; src/pch_units.h for the rest), so a forced header is a node like any other.
Units: every .cpp / .cc / .c. Kind `game` = CMakeLists.txt's game target (cvar_pp.cmake_sources; the PC off, coverage and Android builds compile this one
list, every if(ANDROID) / if(WIN32) branch counted), `viewer` = the other src\ units (S115 STREAMDEL: what the game target does not compile is the frame
viewer's), `host` = units under tools\ probes\ equiv\ (host rigs, tests).
The walk of one unit is hook_units.files_reached (this Graph serves its scan / resolve); the per-header unit sets of the whole tree are one pass of unit
bitmasks over the strongly connected components (the same closure, every unit at once: 1,000+ walks would not fit the ~10 s budget).
Churn: commits in the 30 days before now (before the commit's own time with --rev) per file, `git log --no-merges` read by census.parse_git_log.
Cache: <root>\out\harness\index\incl.s1.json, each file's include targets and line count keyed by (mtime_ns, size) on disk or by blob id at a revision,
and the churn per (commit, day); a changed file is re-read, nothing else.
"""
import json
import os
import posixpath
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
for _d in ('compile', 'handback', 'admit'):
    _p = os.path.join(TOOLS, _d)
    if _p not in sys.path:
        sys.path.insert(0, _p)
import cvar_shard as cs  # noqa: E402
import hook_units as hu  # noqa: E402  (installs directives_kept into cvar_shard: a condition keeps its strings)
import cvar_pp  # noqa: E402
import census  # noqa: E402

TOPS = ('src', 'tools', 'probes', 'equiv')
EXT = ('.h', '.hpp', '.inl', '.inc', '.cpp', '.cc', '.c')
UNIT_EXT = ('.cpp', '.cc', '.c')
HEADER_EXT = ('.h', '.hpp', '.inl', '.inc')
PCH_MAIN, PCH_UNITS = 'src/pch_main.h', 'src/pch_units.h'
CACHE_REL = 'out/harness/index/incl.s1.json'
CACHE_V = 1
KINDS = ('game', 'viewer', 'host')
SKIP_DIRS = {'__pycache__', '.git', 'node_modules'}
INC_LINE = re.compile(r'#\s*include\s*"([^"\n]+)"')


class InclError(Exception):
    pass


def include_targets(text):
    """the quoted include targets of one text in order, every #if branch taken: the include directives cvar_shard.scan_text reads (its blank / directives)"""
    out = []
    for s0, e, d in cs.directives(text, cs.blank(text)):
        if re.match(r'include\b', d):
            m = INC_LINE.search(text[s0:e])
            if m:
                out.append(m.group(1).replace('\\', '/'))
    return out


def line_count(text):
    return text.count('\n') + (1 if text and not text.endswith('\n') else 0)


def _git(root, *args, inp=None):
    r = subprocess.run(['git', '-C', root] + list(args), capture_output=True, input=inp)
    if r.returncode != 0:
        raise InclError('git %s: %s' % (' '.join(args[:3]), r.stderr.decode('utf-8', 'replace').strip()[:300]))
    return r.stdout


# ------------------------------------------------------------------------------------------------------------------------------ sources
class DiskSource:
    """the working tree at root"""

    def __init__(self, root):
        self.root = root
        self.rev = None
        self.label = 'working tree %s' % root

    def listing(self):
        """{rel: ('d', mtime_ns, size)}"""
        out = {}
        for top in TOPS:
            base = os.path.join(self.root, top)
            for dp, dn, fn in os.walk(base):
                dn[:] = sorted(d for d in dn if d not in SKIP_DIRS)
                for f in fn:
                    if f.endswith(EXT):
                        p = os.path.join(dp, f)
                        try:
                            st = os.stat(p)
                        except OSError:
                            continue
                        out[os.path.relpath(p, self.root).replace('\\', '/')] = ('d', st.st_mtime_ns, st.st_size)
        return out

    def texts(self, rels):
        out = {}
        for rel in rels:
            try:
                with open(os.path.join(self.root, rel), encoding='utf-8', errors='surrogateescape', newline='') as f:
                    out[rel] = f.read()
            except OSError:
                out[rel] = ''
        return out

    def cmake(self):
        return self.texts(['CMakeLists.txt'])['CMakeLists.txt']

    def abspath(self, rel):
        return os.path.join(self.root, rel)


class RevSource:
    """the tree of commit REV (git ls-tree / cat-file --batch: nothing is checked out)"""

    def __init__(self, root, rev):
        self.root = root
        self.rev = _git(root, 'rev-parse', '--verify', rev + '^{commit}').decode().strip()
        self.label = 'commit %s (%s)' % (self.rev[:10], rev)
        self._list = None

    def listing(self):
        if self._list is None:
            raw = _git(self.root, 'ls-tree', '-r', '-l', '-z', self.rev, '--', *TOPS, 'CMakeLists.txt')
            out = {}
            for rec in raw.decode('utf-8', 'surrogateescape').split('\0'):
                if not rec:
                    continue
                meta, path = rec.split('\t', 1)
                mode, typ, sha, size = meta.split()
                if typ == 'blob':
                    out[path] = ('b', sha, int(size) if size.isdigit() else 0)
            self._list = out
        return {k: v for k, v in self._list.items() if k.endswith(EXT)}

    def texts(self, rels):
        self.listing()
        rels = [r for r in rels if r in self._list]
        if not rels:
            return {}
        raw = _git(self.root, 'cat-file', '--batch', inp=''.join(self._list[r][1] + '\n' for r in rels).encode())
        out, pos = {}, 0
        for r in rels:
            nl = raw.index(b'\n', pos)
            head = raw[pos:nl].split()
            n = int(head[2])
            out[r] = raw[nl + 1:nl + 1 + n].decode('utf-8', 'surrogateescape')
            pos = nl + 1 + n + 1
        return out

    def cmake(self):
        return self.texts(['CMakeLists.txt']).get('CMakeLists.txt', '')

    def abspath(self, rel):
        return None


# ------------------------------------------------------------------------------------------------------------------------------ cache
def _store_path(root):
    return os.path.join(root, *CACHE_REL.split('/'))


def _load_store(root):
    try:
        with open(_store_path(root), encoding='utf-8') as f:
            d = json.load(f)
        if d.get('v') == CACHE_V:
            return d
    except (OSError, ValueError):
        pass
    return {'v': CACHE_V, 'disk': {}, 'blob': {}, 'churn': {}}


def _save_store(root, d):
    p = _store_path(root)
    try:
        os.makedirs(os.path.dirname(p), exist_ok=True)
        tmp = p + '.%d.tmp' % os.getpid()
        with open(tmp, 'w', encoding='utf-8') as f:
            json.dump(d, f, separators=(',', ':'))
        os.replace(tmp, p)
    except OSError:
        pass


def read_files(source, store):
    """{rel: (size, lines, [include targets])} of every file of the source; re-reads only what the store does not hold. -> (files, changed)"""
    listing = source.listing()
    disk, blob = store.setdefault('disk', {}), store.setdefault('blob', {})
    files, need = {}, []
    for rel, key in listing.items():
        if key[0] == 'd':
            hit = disk.get(rel)
            if hit and hit[0] == key[1] and hit[1] == key[2]:
                files[rel] = (key[2], hit[2], hit[3])
                continue
        else:
            hit = blob.get(key[1])
            if hit:
                files[rel] = (key[2], hit[0], hit[1])
                continue
        need.append(rel)
    if need:
        for rel, text in source.texts(need).items():
            key = listing[rel]
            ent = (key[2], line_count(text), include_targets(text))
            files[rel] = ent
            if key[0] == 'd':
                disk[rel] = [key[1], key[2], ent[1], ent[2]]
            else:
                blob[key[1]] = [ent[1], ent[2]]
    if listing and next(iter(listing.values()))[0] == 'd':
        for rel in [r for r in disk if r not in listing]:
            del disk[rel]
    return files, bool(need)


def churn30(root, source, store, override=None):
    """{rel: commits in the 30 days before now (before the commit's time with --rev)}, merges left out (census.parse_git_log)"""
    if override is not None:
        return dict(override)
    try:
        sha = source.rev or _git(root, 'rev-parse', 'HEAD').decode().strip()
        now = int(_git(root, 'show', '-s', '--format=%ct', sha).decode().strip()) if source.rev else int(time.time())
    except InclError:
        return {}
    key = '%s@%d' % (sha, now // 86400)
    ch = store.setdefault('churn', {})
    if key in ch:
        return ch[key]
    text = _git(root, 'log', '--no-merges', '--since=%d' % (now - 30 * 86400), '--format=@%ct', '--name-only', sha).decode('utf-8', 'replace')
    got, _c = census.parse_git_log(text, now)
    res = {f: c[0] for f, c in got.items() if c[0]}
    store['churn'] = {k: v for k, v in ch.items() if k.split('@')[0] == sha and k != key}   # keep one day per commit at most
    store['churn'][key] = res
    store['_dirty'] = True
    return res


# ------------------------------------------------------------------------------------------------------------------------------ the graph
class Graph:
    """the include graph of one tree. hook_units.files_reached walks it (scan / resolve below are the Tree interface it uses)."""

    def __init__(self, files, cmake_text, label, churn, source=None, adj=None, forced=None):
        self.files, self.label, self.churn, self.source = files, label, churn, source
        self.names = set(files)
        self.cmake_text = cmake_text
        self.game = set(cvar_pp.cmake_sources(cmake_text)) & self.names
        self.main = hu.main_group(cmake_text) & self.game
        self.units = sorted(f for f in files if f.endswith(UNIT_EXT))
        self.kind = {u: ('game' if u in self.game else 'viewer' if u.startswith('src/') else 'host') for u in self.units}
        if adj is None:
            adj, forced = {}, {}
            for f, (_s, _l, targets) in files.items():
                out = []
                for t in targets:
                    r = self.resolve_target(f, t)
                    if r and r not in out and r != f:
                        out.append(r)
                adj[f] = out
            for u in self.game:
                pch = PCH_MAIN if u in self.main else PCH_UNITS
                if pch in self.names and pch not in adj[u]:
                    adj[u] = [pch] + adj[u]
                    forced[u] = pch
        self.adj = adj
        self.forced = forced or {}
        self._masks = None

    # -- resolution
    def resolve_target(self, includer, target):
        d = posixpath.dirname(includer)
        for cand in (posixpath.join(d, target), 'src/' + target, target):
            c = posixpath.normpath(cand)
            if c in self.names:
                return c
        return None

    def find(self, arg):
        """a repo path, or a unique path suffix / file name"""
        a = arg.replace('\\', '/').strip()
        a = a[2:] if a.startswith('./') else a
        if a in self.names:
            return a
        c = [f for f in self.names if f.endswith('/' + a)]
        if len(c) == 1:
            return c[0]
        if not c:
            c = [f for f in self.names if posixpath.basename(f) == posixpath.basename(a)]
            if len(c) == 1:
                return c[0]
        if not c:
            raise InclError('no file %s in %s' % (arg, self.label))
        raise InclError('%s is ambiguous: %s' % (arg, ', '.join(sorted(c)[:8]) + (' ...' if len(c) > 8 else '')))

    # -- the Tree interface of hook_units.files_reached
    def scan(self, rel):
        return [(t, ()) for t in self.adj.get(rel, ())], []

    def resolve(self, includer, target):
        return target

    def closure(self, unit):
        return hu.files_reached(self, [unit])

    # -- edits
    def with_edits(self, edits):
        """a copy with edits [(+|-, includer, target)] applied to the edges. InclError on a drop of an edge that is not there."""
        adj = {k: list(v) for k, v in self.adj.items()}
        for op, a, b in edits:
            if op == '-':
                if b not in adj.get(a, ()):
                    raise InclError('-%s:%s: %s does not include %s (its includes: %s)' % (a, b, a, b, ', '.join(adj.get(a, ())[:12]) or 'none'))
                adj[a].remove(b)
            else:
                if b not in adj.setdefault(a, []):
                    adj[a].append(b)
        return Graph(self.files, self.cmake_text, self.label + ' + edits', self.churn, self.source, adj, self.forced)

    # -- every unit at once
    def masks(self):
        """{file: bitmask of the units (index in self.units) that reach it}"""
        if self._masks is not None:
            return self._masks
        bit = {u: 1 << i for i, u in enumerate(self.units)}
        mask = {f: bit.get(f, 0) for f in self.adj}
        for comp in sccs_topo(self.adj):
            m = 0
            for f in comp:
                m |= mask[f]
            members = set(comp) if len(comp) > 1 else None
            for f in comp:
                mask[f] = m
            for f in comp:
                for t in self.adj[f]:
                    if members is None or t not in members:
                        mask[t] |= m
        self._masks = mask
        return mask

    def kind_mask(self, kind):
        m = 0
        for i, u in enumerate(self.units):
            if kind is None or self.kind[u] == kind:
                m |= 1 << i
        return m

    def reach_count(self, f, kind='game'):
        return (self.masks().get(f, 0) & self.kind_mask_cached(kind)).bit_count()

    def kind_mask_cached(self, kind):
        c = self.__dict__.setdefault('_km', {})
        if kind not in c:
            c[kind] = self.kind_mask(kind)
        return c[kind]

    def units_of(self, mask):
        return [u for i, u in enumerate(self.units) if mask >> i & 1]

    def includers(self, f):
        return sorted(a for a, v in self.adj.items() if f in v)

    def chain(self, unit, target):
        """one shortest include chain unit -> ... -> target (BFS), or None"""
        prev, work, k = {unit: None}, [unit], 0
        while k < len(work):
            f = work[k]
            k += 1
            if f == target:
                out = []
                while f is not None:
                    out.append(f)
                    f = prev[f]
                return out[::-1]
            for t in self.adj.get(f, ()):
                if t not in prev:
                    prev[t] = f
                    work.append(t)
        return None


def sccs_topo(adj):
    """the strongly connected components, sources first (Tarjan, iterative; Tarjan emits sinks first)"""
    index, low, on, stack, out = {}, {}, set(), [], []
    n = 0
    for s in adj:
        if s in index:
            continue
        work = [(s, iter(adj.get(s, ())))]
        index[s] = low[s] = n
        n += 1
        stack.append(s)
        on.add(s)
        while work:
            v, it = work[-1]
            for w in it:
                if w not in index:
                    index[w] = low[w] = n
                    n += 1
                    stack.append(w)
                    on.add(w)
                    work.append((w, iter(adj.get(w, ()))))
                    break
                if w in on and index[w] < low[v]:
                    low[v] = index[w]
            else:
                work.pop()
                if work and low[v] < low[work[-1][0]]:
                    low[work[-1][0]] = low[v]
                if low[v] == index[v]:
                    comp = []
                    while True:
                        w = stack.pop()
                        on.discard(w)
                        comp.append(w)
                        if w == v:
                            break
                    out.append(comp)
    return out[::-1]


def dominators(root, adj):
    """(reverse postorder, {node: immediate dominator}) of the nodes root reaches (Cooper / Harvey / Kennedy). A node X is dominated by H when every
    include path from root to X passes H: cutting H's own includes drops X from root's closure (hubs.py's `closure(u, cut=h)`)."""
    post, seen, work = [], {root}, [(root, iter(adj.get(root, ())))]
    while work:
        v, it = work[-1]
        for t in it:
            if t not in seen:
                seen.add(t)
                work.append((t, iter(adj.get(t, ()))))
                break
        else:
            work.pop()
            post.append(v)
    po = {v: i for i, v in enumerate(post)}
    rpo = post[::-1]
    preds = {v: [] for v in rpo}
    for v in rpo:
        for t in adj.get(v, ()):
            preds[t].append(v)
    idom = {root: root}
    changed = True
    while changed:
        changed = False
        for v in rpo[1:]:
            new = None
            for p in preds[v]:
                if p not in idom:
                    continue
                if new is None:
                    new = p
                    continue
                a, b = p, new
                while a != b:
                    while po[a] < po[b]:
                        a = idom[a]
                    while po[b] < po[a]:
                        b = idom[b]
                new = a
            if idom.get(v) != new:
                idom[v] = new
                changed = True
    return rpo, idom


def carried(graph, kind='game'):
    """{header H: (unit-rebuilds a month H carries for others, {X: units that reach X only through H})}: per unit of `kind`, each node X it reaches only
    through H adds churn30(X) (the HUBSPLIT 'carried' column, by dominators instead of one re-walk per header and unit)."""
    tot, by = {}, {}
    ch = graph.churn
    for u in graph.units:
        if graph.kind[u] != kind and kind is not None:
            continue
        rpo, idom = dominators(u, graph.adj)
        for x in rpo[1:]:
            c = ch.get(x, 0)
            a = idom[x]
            while a != u:
                if c:
                    tot[a] = tot.get(a, 0) + c
                d = by.setdefault(a, {})
                d[x] = d.get(x, 0) + 1
                a = idom[a]
    return {h: (tot.get(h, 0), by.get(h, {})) for h in set(tot) | set(by)}


def load(root, rev=None, churn_override=None, use_cache=True):
    """the Graph of the working tree at root, or of commit rev"""
    source = RevSource(root, rev) if rev else DiskSource(root)
    store = _load_store(root) if use_cache else {'v': CACHE_V, 'disk': {}, 'blob': {}, 'churn': {}}
    files, changed = read_files(source, store)
    ch = churn30(root, source, store, churn_override)
    if (store.pop('_dirty', False) or changed) and use_cache:
        _save_store(root, store)
    cm = source.cmake()
    if not cm:
        raise InclError('no CMakeLists.txt in %s' % source.label)
    return Graph(files, cm, source.label, ch, source)
