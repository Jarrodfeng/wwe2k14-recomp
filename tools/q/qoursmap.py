r"""q ours map / q ours batch (S111 OURSYMS, RENDER100 step 4): our renderer code as a generated map, and name lookups in batches.

    py tools\q\q.py ours map [--area renderer|host|game|scene|post|assets|adapter] [--full] [--json]
    py tools\q\q.py ours batch NAME1 NAME2 ... | @FILE  [--json]

map: per file of our renderer (src\renderer, renderer_host, renderer_game, renderer_scene, scene_live, scene, post, assets, + renderer_adapter and
     keep_stream.h as area `adapter`; the generated SPIR-V (spv / spirv folders, *_data.inc) is skipped): its line count, what it is (the file's
     leading comment, first sentence), the game addresses it cites (the q pairs table), the cvars it reads (REXCVAR_GET), the files that use its
     symbols, and its types / functions / macros / namespace variables (--full: one line each with its own comment's first sentence, game
     address and the files using it; --json: all of it). The `q ours outline` brace scan (qsym.Src) finds the symbols, so a split part (.inc)
     carries its parent's namespace chain.
batch: for each NAME (a name, `Scope::name`, or a src path): where it is defined (file:line-endline), what it is (the comment above it), the game
     addresses it cites (at the definition or at its declaration in the file pair's other file), how many times and in which files code uses it.
     One pass over a cache, never one search per name. `q multi "ours batch A B C" ...` takes it like any verb.
The map is the index of our renderer: no doc carries a copy of it (docs\ours\renderer.md section 3 says how to ask it).

Cache: out\harness\index\oursmap_syms.pN.pkl (the area files' symbols) and oursmap_ids.pN.pkl (every src file's identifier counts, for the users
lists) under the checkout the tool runs from (a worktree keeps its own), each file keyed by size + mtime_ns: one changed file is re-read alone;
the whole cache is dropped when qoursmap.py or qsym.py (the parser) changes. Written to a temp file and renamed into place (a second process
sees the old file or the new one). Comments and string literals are masked before any identifier count.
"""
import argparse
import collections
import hashlib
import json
import os
import pickle
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
ROOT = os.path.dirname(os.path.dirname(HERE))

SCHEMA = 3
EXTS = ('.h', '.hpp', '.cpp', '.cc', '.inl', '.inc')
SKIP_DIRS = {'__pycache__', 'node_modules', '.git', 'spv', 'spirv'}
MAX_BYTES = 1_500_000
AREAS = collections.OrderedDict([
    ('renderer', ['src/renderer/']),
    ('host', ['src/renderer_host/']),
    ('game', ['src/renderer_game/']),
    ('scene', ['src/renderer_scene/', 'src/scene_live/', 'src/scene/']),
    ('post', ['src/post/']),
    ('assets', ['src/assets/']),
    ('adapter', ['src/renderer_adapter/', 'src/keep_stream.h']),
])


class MapError(Exception):
    pass


# ------------------------------------------------------------------------------------------------------------------ files

def area_of(rel):
    for a, prefixes in AREAS.items():
        for p in prefixes:
            if rel.startswith(p) if p.endswith('/') else rel == p:
                return a
    return None


def walk(root):
    """{rel: 'size:mtime_ns'} of every src C++ file (the generated blobs skipped)"""
    out = {}
    stack = [os.path.join(root, 'src')]
    while stack:
        d = stack.pop()
        try:
            it = list(os.scandir(d))
        except OSError:
            continue
        for e in it:
            if e.is_dir(follow_symlinks=False):
                if e.name not in SKIP_DIRS and not e.name.startswith('.'):
                    stack.append(e.path)
            elif e.name.endswith(EXTS) and not e.name.endswith('_data.inc'):
                try:
                    st = e.stat()
                except OSError:
                    continue
                if st.st_size <= MAX_BYTES:
                    out[os.path.relpath(e.path, root).replace('\\', '/')] = '%d:%d' % (st.st_size, st.st_mtime_ns)
    return out


def cache_path(root, kind):
    return os.path.join(root, 'out', 'harness', 'index', 'oursmap_%s.p%d.pkl' % (kind, SCHEMA))


_CODE = None


def code_stamp():
    """a hash of the parser (this file + qsym.py): a cached record is only as good as the code that made it"""
    global _CODE
    if _CODE is None:
        h = hashlib.sha1()
        for p in (os.path.abspath(__file__), os.path.join(HERE, 'qsym.py')):
            try:
                with open(p, 'rb') as f:
                    h.update(f.read())
            except OSError:
                h.update(p.encode())
        _CODE = h.hexdigest()
    return _CODE


def load_cache(root, kind):
    try:
        with open(cache_path(root, kind), 'rb') as f:
            d = pickle.load(f)
        if isinstance(d, dict) and d.get('schema') == SCHEMA and d.get('code') == code_stamp():
            return d['files']
    except (OSError, pickle.PickleError, EOFError, KeyError, AttributeError, ValueError, TypeError, IndexError):
        pass
    return {}


def save_cache(root, kind, files):
    p = cache_path(root, kind)
    tmp = p + '.tmp%d' % os.getpid()
    try:
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(tmp, 'wb') as f:
            pickle.dump({'schema': SCHEMA, 'code': code_stamp(), 'files': files}, f, protocol=pickle.HIGHEST_PROTOCOL)
        os.replace(tmp, p)     # Windows refuses the rename while another process reads the old file: that run keeps no cache, the next one writes it
    except OSError:
        try:
            os.remove(tmp)
        except OSError:
            pass


# ------------------------------------------------------------------------------------------------------------------ one file

def _clean_comment(lines):
    parts = []
    for ln in lines:
        s = ln.strip()
        s = re.sub(r'^(?:/\*+|\*+/|\*|//+!?<?)\s*', '', s)
        s = re.sub(r'\s*\*+/$', '', s).strip()
        s = re.sub(r'^[-=*#~_ ]{3,}', '', s)       # `// ---- the mailbox ------` -> `the mailbox`
        s = re.sub(r'[-=*#~_ ]{3,}$', '', s).strip()
        if not s or re.fullmatch(r'[-=*/_#~ ]+', s):
            continue
        parts.append(s)
    return ' '.join(parts)


def first_sentence(text, cap=140):
    t = re.sub(r'\s+', ' ', text).strip()
    if not t:
        return ''
    m = re.match(r'^(.*?[.!?])(?:\s|$)', t)
    s = m.group(1) if m else t
    if len(s) > cap:
        s = s[:cap - 3].rstrip() + '...'
    return s


def doc_above(lines, start, open_):
    """the comment right above the definition head (1-based `start`), else the trailing comment on its head / opening line -> first sentence"""
    i = start - 2
    block = []
    while 0 <= i < len(lines):
        s = lines[i].strip()
        if s.startswith('//'):
            block.append(lines[i])
            i -= 1
        elif s.endswith('*/'):
            j = i
            while j >= 0 and '/*' not in lines[j]:
                j -= 1
            if j < 0:
                break
            block.extend(reversed(lines[j:i + 1]))
            i = j - 1
        else:
            break
    if block:
        return first_sentence(_clean_comment(reversed(block)))
    for ln in (open_, start):
        if 1 <= ln <= len(lines):
            m = re.search(r'//\s*(.+)$', lines[ln - 1])
            if m and not re.search(r'["\']\s*//', lines[ln - 1][:m.start()] + '"'):
                return first_sentence(m.group(1))
    return ''


def file_summary(lines):
    i, n = 0, len(lines)
    while i < n:
        s = lines[i].strip()
        if not s or s.startswith('#pragma') or s.startswith('#ifndef') or s.startswith('#define'):
            i += 1
            continue
        break
    block = []
    if i < n and lines[i].strip().startswith('//'):
        while i < n and lines[i].strip().startswith('//'):
            block.append(lines[i])
            i += 1
    elif i < n and lines[i].strip().startswith('/*'):
        while i < n:
            block.append(lines[i])
            if '*/' in lines[i]:
                break
            i += 1
    return first_sentence(_clean_comment(block), 110)


_VAR = re.compile(r'^\s*(?:(?:inline|static|constexpr|extern|const|thread_local|constinit)\s+)+[^=(;{}]*?\b([A-Za-z_]\w*)\s*(?:=|\{|;|\[)')
_ALIAS = re.compile(r'^\s*using\s+([A-Za-z_]\w*)\s*=')
_MACRO = re.compile(r'^\s*#\s*define\s+([A-Za-z_]\w*)')
_GUARD = re.compile(r'(?:_H|_HPP|_H_|_HPP_|_INCLUDED|_INCLUDE)$')
_CVAR = re.compile(r'\bREXCVAR_GET\(\s*([A-Za-z_]\w*)')
_CVAR_DEF = re.compile(r'\bREXCVAR_DEFINE_\w+\(\s*([A-Za-z_]\w*)')
_IDENT = re.compile(r'[A-Za-z_]\w{2,}')


def scan_syms(src):
    """-> the symbol record of one area file: summary, lines, syms [kind, qual, name, line, end, doc, parent kind], cvars"""
    lines = src.lines
    spans = src.spans
    syms = []
    seen = set()

    def add(kind, qual, name, line, end, pk, doc=None):
        key = (kind, qual, line)
        if key in seen or not name:
            return
        seen.add(key)
        syms.append([kind, qual, name, line, end, doc if doc is not None else '', pk])
    for sp in spans:
        if sp['kind'] not in ('type', 'enum', 'func') or not sp['name']:
            continue
        pk = ''
        if sp.get('pidx') is not None:
            pk = spans[sp['pidx']]['kind']
        name = sp['name']
        add({'type': 'type', 'enum': 'enum', 'func': 'func'}[sp['kind']], sp['qual'] or name, name.split('::')[-1], sp['start'], sp['end'], pk,
            doc_above(lines, sp['start'], sp['open']))
    ml = src.mlines
    for i, m in enumerate(ml, 1):
        if not m.strip():
            continue
        mm = _MACRO.match(m)
        if mm:
            nm = mm.group(1)
            if not _GUARD.search(nm):
                add('macro', nm, nm, i, i, '', doc_above(lines, i, i))
            continue
        a = _ALIAS.match(m)
        if a and src.func_at(i) is None:
            add('alias', a.group(1), a.group(1), i, i, '', doc_above(lines, i, i))
            continue
        if '(' in m.split('=')[0] and '=' not in m:
            continue
        v = _VAR.match(m)
        if v and src.func_at(i) is None and src.scope_kind(i) in (None, 'ns'):
            nm = v.group(1)
            chain = []
            sc = src._sc_at[i] if i < len(src._sc_at) else None
            while sc is not None:
                sp = src._spans[sc]
                if sp['kind'] in ('ns', 'type') and sp['name']:
                    chain.append(sp['name'])
                sc = sp['pidx']
            qual = '::'.join(chain[::-1] + [nm])
            add('var', qual, nm, i, i, '', doc_above(lines, i, i))
    syms.sort(key=lambda s: (s[3], s[1]))
    text = src.text
    cvars = sorted(set(_CVAR.findall(text)))
    cdef = sorted(set(_CVAR_DEF.findall(text)))
    ns = {w for k, n in src.seed if k == 'ns' for w in n.split('::') if w}
    ns |= {w for sp in spans if sp['kind'] == 'ns' for w in sp['name'].split('::') if w}
    return {'lines': len(lines), 'summary': file_summary(lines), 'syms': syms, 'cvars': cvars, 'cvar_defs': cdef, 'ns': sorted(ns)}


def scan_ids(masked):
    c = collections.Counter(_IDENT.findall(masked))
    return dict(c)


# ------------------------------------------------------------------------------------------------------------------ the maps

class Map:
    def __init__(self, root, want_ids):
        self.root = root
        self.now = walk(root)
        self.syms = {}        # rel -> record (area files only)
        self.ids = {}         # rel -> {ident: count}
        self.rescanned = 0
        self._load(want_ids)

    def _load(self, want_ids):
        import qsym
        cs = load_cache(self.root, 'syms')
        ci = load_cache(self.root, 'ids') if want_ids else {}
        dirty_s = dirty_i = False
        for rel in [r for r in cs if r not in self.now]:
            del cs[rel]
            dirty_s = True
        for rel in [r for r in ci if r not in self.now]:
            del ci[rel]
            dirty_i = True
        for rel, st in self.now.items():
            need_s = area_of(rel) is not None and (rel not in cs or cs[rel][0] != st)
            need_i = want_ids and (rel not in ci or ci[rel][0] != st)
            if not (need_s or need_i):
                continue
            try:
                with open(os.path.join(self.root, rel), encoding='utf-8', errors='replace') as f:
                    text = f.read()
            except OSError:
                continue
            self.rescanned += 1
            src = qsym.Src(self.root, rel, text)
            if need_s:
                cs[rel] = (st, scan_syms(src))
                dirty_s = True
            if need_i:
                ci[rel] = (st, scan_ids(src.masked))
                dirty_i = True
        if dirty_s:
            save_cache(self.root, 'syms', cs)
        if dirty_i:
            save_cache(self.root, 'ids', ci)
        self.syms = {r: v[1] for r, v in cs.items() if r in self.now}
        self.ids = {r: v[1] for r, v in ci.items() if r in self.now}

    def tdefs(self):
        """Counter: symbol tail -> number of area files that define a symbol of that name"""
        if getattr(self, '_tdefs', None) is None:
            c = collections.Counter()
            for rec in self.syms.values():
                for t in {s[2] for s in rec['syms']}:
                    c[t] += 1
            self._tdefs = c
        return self._tdefs

    def files(self, area=None):
        out = []
        for a in AREAS:
            if area and a != area:
                continue
            out += sorted(r for r in self.syms if area_of(r) == a)
        return out


def pairs_of(root):
    """{file: [(ours, game, off)]} from the q pairs table (empty when it cannot be read)"""
    out = collections.defaultdict(list)
    try:
        import qpairs
        con, _info = qpairs.update(root)
    except Exception:       # noqa: BLE001 - the table is a bonus column, never a reason for the map to fail
        return out
    try:
        # the precise sources only (a comment / code citation, a claim row, a seam row's own why): a seam row is topic-level (every game row of a topic
        # against each ours row of it), which would put forty addresses on a file that names none
        for r in con.execute("SELECT file, ours, game, off FROM pairs WHERE file LIKE 'src/%' AND src IN ('comment', 'code', 'claim', 'seam-why')"):
            out[r[0]].append((r[1], r[2], r[3]))
    finally:
        con.close()
    return out


def stem(rel):
    return os.path.splitext(rel)[0]


def pair_rows(m, pairs, rel):
    """the pairs rows of `rel` and of the other files of its pair (`x.h` + `x.cpp`): a game address cited at a declaration in the header belongs
    to the definition in the .cpp, which is the one the map lists"""
    st = stem(rel)
    out = []
    for r in sorted({rel} | {r for r in m.syms if stem(r) == st}):
        out += pairs.get(r, [])
    return out


def build_users(m):
    """inverted index ident -> [(rel, count)] (the map walks every symbol of every file)"""
    inv = collections.defaultdict(list)
    for rel, ids in m.ids.items():
        for t, c in ids.items():
            inv[t].append((rel, c))
    return inv


def sym_scope(s):
    """the scope word that must also appear in a user file: the enclosing type of a method (a namespace-level name is used unqualified)"""
    parts = s[1].split('::')
    if s[0] == 'func' and len(parts) >= 2 and s[6] == 'type':
        return parts[-2]
    return ''


def game_label(g, off):
    return 'sub_%s%s' % (g, ('+0x' + off) if off else '')


def strip_ns(ns, q):
    """the qualified name without its leading namespaces (`wwe2k14::scene_host::Mailbox::Post` -> `Mailbox::Post`); the types stay"""
    p = q.split('::')
    while len(p) > 1 and p[0] in ns:
        p = p[1:]
    return '::'.join(p)


def file_entry(m, rel, inv, pairs):
    rec = m.syms[rel]
    rows = pairs.get(rel, [])
    own = {rel}
    st = stem(rel)
    stems = {r for r in m.syms if stem(r) == st}
    own |= stems
    by_ours = collections.defaultdict(list)
    for ours, g, off in pair_rows(m, pairs, rel):
        by_ours[ours].append(game_label(g, off))
    syms = []
    users_all = collections.Counter()
    for s in rec['syms']:
        kind, qual, name, line, end, doc, pk = s
        sc = sym_scope(s)
        us = {}
        for r, c in inv.get(name, ()):
            if r in own:
                continue
            if sc and sc not in m.ids[r]:
                continue
            us[r] = c
        if m.tdefs()[name] <= 2 and name != qual.split('::')[-2:][0]:
            for r in us:                     # the file's own used-by: only names no other file also defines (`Post`, `g_plant`, `Handler` would make every file a user)
                users_all[r] += us[r]
        games = sorted(set(by_ours.get(qual, [])))
        syms.append({'kind': kind, 'name': qual, 'short': strip_ns(rec.get('ns', ()), qual), 'line': line, 'end': end, 'doc': doc, 'game': games, 'users': sorted(us, key=lambda r: (-us[r], r))})
    allg = sorted({game_label(g, off) for _o, g, off in rows})
    return {'file': rel, 'area': area_of(rel), 'lines': rec['lines'], 'summary': rec['summary'], 'game': allg, 'cvars': rec['cvars'],
            'cvar_defs': rec['cvar_defs'], 'used_by': [r for r, _c in users_all.most_common()], 'syms': syms}


def build_map(root, area=None, with_pairs=True):
    m = Map(root, True)
    inv = build_users(m)
    pairs = pairs_of(root) if with_pairs else {}
    return [file_entry(m, rel, inv, pairs) for rel in m.files(area)], m


# ------------------------------------------------------------------------------------------------------------------ printing

def short(r, base='src/'):
    return r[len(base):] if r.startswith(base) else r


def cap_list(xs, n):
    xs = list(xs)
    return ' '.join(xs[:n]) + (' (+%d)' % (len(xs) - n) if len(xs) > n else '')


def print_map(entries, full):
    n_sym = sum(len(e['syms']) for e in entries)
    print('q ours map: %d files, %d symbols (areas: %s)' % (len(entries), n_sym, ' '.join(AREAS)))
    print('  game = addresses cited in a comment / code / claim; used by = files holding the same identifier (a name match, not a resolved call: a common name over-counts)')
    cur = None
    for e in entries:
        if e['area'] != cur:
            cur = e['area']
            print('\n## area %s' % cur)
        print('%s  (%d lines)  %s' % (e['file'], e['lines'], e['summary'] or '-'))
        extra = []
        if e['game']:
            extra.append('game: ' + cap_list(e['game'], 6))
        if e['cvars']:
            extra.append('cvars: ' + cap_list(e['cvars'], 6))
        if e['used_by']:
            extra.append('used by: %s' % cap_list((short(r) for r in e['used_by']), 6))
        if extra:
            print('    ' + '   '.join(extra))
        def uniq(kinds):
            seen, out = set(), []
            for s in e['syms']:
                if s['kind'] in kinds and s['short'] not in seen:
                    seen.add(s['short'])
                    out.append(s['short'])
            return out
        types, fns, oth = uniq(('type', 'enum', 'alias')), uniq(('func',)), uniq(('var', 'macro'))
        if not full:
            for lab, xs in (('types', types), ('fns', fns), ('vars/macros', oth)):
                if xs:
                    print('    %s: %s' % (lab, cap_list(xs, 14)))
        else:
            for s in e['syms']:
                tail = ('  ' + s['doc']) if s['doc'] else ''
                g = ('  [%s]' % cap_list(s['game'], 3)) if s['game'] else ''
                u = ('  used by %d: %s' % (len(s['users']), cap_list((short(r) for r in s['users']), 3))) if s['users'] else ''
                print('    %-5s %s:%d-%d%s%s%s' % (s['kind'], s['name'], s['line'], s['end'], tail, g, u))


# ------------------------------------------------------------------------------------------------------------------ batch

def find_syms(m, name):
    """-> [(rel, sym)] of the area files: `Name`, `Scope::Name` (a `::` suffix of the qualified name, else the tail with the Scope word in the qualifier / file)"""
    parts = [p for p in name.split('::') if p]
    if not parts:
        return []
    tail = parts[-1]
    out = []
    for rel in m.files():
        for s in m.syms[rel]['syms']:
            if s[2] != tail and s[1].split('::')[-1] != tail:
                continue
            q = s[1].split('::')
            if len(parts) == 1 or q[-len(parts):] == parts or (parts[0] in q) or parts[0] in rel:
                out.append((rel, s))
    return out


def batch_one(m, inv, pairs, name):
    parts = [p for p in name.split('::') if p]
    d = {'name': name, 'defs': [], 'file': None}
    if '/' in name or name.endswith(EXTS):
        rel = name.replace('\\', '/')
        hit = [r for r in m.files() if r == rel or r.endswith('/' + rel)]
        if hit:
            e = file_entry(m, hit[0], inv, pairs)
            d['file'] = {k: e[k] for k in ('file', 'lines', 'summary', 'game', 'cvars', 'used_by')}
            ns = set(m.syms[hit[0]].get('ns', ()))
            seen, lst = set(), []
            for s in e['syms']:
                p = s['name'].split('::')
                while len(p) > 1 and p[0] in ns:
                    p = p[1:]
                nm = '::'.join(p)
                if nm not in seen:
                    seen.add(nm)
                    lst.append((s['kind'], nm, s['line']))
            d['file']['syms'] = lst
        return d
    found = find_syms(m, name)
    if not found:
        return d
    tail = parts[-1]
    scope_arg = parts[-2] if len(parts) > 1 else ''
    own = set()
    for rel, _s in found:
        own.add(rel)
        own |= {r for r in m.syms if stem(r) == stem(rel)}
    for rel, s in found:
        sc = scope_arg or sym_scope(s)
        users = {}
        for r, c in inv.get(tail, ()):
            if r in own:
                continue
            if sc and sc not in m.ids[r]:
                continue
            users[r] = c
        in_own = sum(m.ids[r].get(tail, 0) for r in own if r in m.ids)
        games = sorted({game_label(g, off) for o, g, off in pair_rows(m, pairs, rel) if o == s[1]})
        d['defs'].append({'file': rel, 'kind': s[0], 'qual': s[1], 'line': s[3], 'end': s[4], 'doc': s[5], 'game': games,
                          'own_refs': in_own, 'users': sorted(users.items(), key=lambda kv: (-kv[1], kv[0]))})
    return d


def print_batch(res):
    for d in res:
        print('== %s' % d['name'])
        if d['file']:
            f = d['file']
            print('  file %s (%d lines)  %s' % (f['file'], f['lines'], f['summary'] or '-'))
            if f['game']:
                print('  game: ' + cap_list(f['game'], 8))
            if f['cvars']:
                print('  cvars: ' + cap_list(f['cvars'], 8))
            print('  used by %d files: %s' % (len(f['used_by']), cap_list((short(r) for r in f['used_by']), 10)))
            print('  symbols: ' + cap_list(('%s:%d' % (k[1], k[2]) for k in f['syms']), 24))
            continue
        if not d['defs']:
            print('  not defined in the renderer map (src\\renderer*, scene*, post, assets): `q ours def %s` searches all our code' % d['name'])
            continue
        for x in d['defs']:
            print('  %-5s %s:%d-%d  %s' % (x['kind'], x['file'], x['line'], x['end'], x['qual']))
            if x['doc']:
                print('        what: ' + x['doc'])
            if x['game']:
                print('        game: ' + cap_list(x['game'], 8))
            us = x['users']
            tot = sum(c for _r, c in us)
            if us:
                print('        used: %d refs in %d other files (+%d in its own file pair): %s' %
                      (tot, len(us), x['own_refs'], cap_list(('%s(%d)' % (short(r), c) for r, c in us), 8)))
            else:
                print('        used: no reference in any other src file (%d in its own file pair)' % x['own_refs'])


def read_names(args):
    names = []
    for a in args:
        if a.startswith('@'):
            try:
                with open(a[1:], encoding='utf-8') as f:
                    for ln in f:
                        ln = ln.split('#', 1)[0]
                        names += ln.split()
            except OSError as e:
                raise MapError('%s: %s' % (a, e))
        else:
            names.append(a)
    return names


# ------------------------------------------------------------------------------------------------------------------ entry

def main(argv, root=ROOT):
    ap = argparse.ArgumentParser(prog='q ours', description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('cmd', choices=('map', 'batch'))
    ap.add_argument('names', nargs='*')
    ap.add_argument('--area', choices=list(AREAS))
    ap.add_argument('--full', action='store_true', help='map: one line per symbol')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--root', default=root)
    ap.add_argument('--no-game', action='store_true', help='skip the q pairs table (the game address columns)')
    ap.add_argument('--db', default=None, help='accepted and ignored')
    ap.add_argument('--limit', type=int, default=30, help='accepted and ignored')
    ap.add_argument('--all', action='store_true', help='accepted and ignored')
    a = ap.parse_args(argv)
    root = os.path.abspath(a.root)
    try:
        if a.cmd == 'map':
            entries, _m = build_map(root, a.area, not a.no_game)
            if a.json:
                print(json.dumps({'files': entries}, indent=1))
            else:
                print_map(entries, a.full)
            return 0
        names = read_names(a.names)
        if not names:
            raise MapError('give names: q ours batch NAME1 NAME2 ... | @FILE')
        m = Map(root, True)
        inv = build_users(m)
        pairs = {} if a.no_game else pairs_of(root)
        res = [batch_one(m, inv, pairs, n) for n in names]
        if a.json:
            print(json.dumps(res, indent=1))
        else:
            print_batch(res)
            print('q ours batch: %d names, %d defined in the map' % (len(names), sum(1 for d in res if d['defs'] or d['file'])))
        return 0
    except MapError as e:
        print('q ours: %s' % e, file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
