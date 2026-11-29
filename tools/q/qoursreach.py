"""qoursreach (S111 OURS100, lane R OURSRANK): which draw families reach one of OUR functions, and the visibility rank that gives.

  py tools\\q\\qoursreach.py FUNC [FUNC ...]     family set + rank + one path from a seed, per definition of each name
  py tools\\q\\qoursreach.py --seeds             the seeds read from the code (rows of rf::Classes, the hooks AttachFrameHooks pushes, the post pass)
  py tools\\q\\qoursreach.py --stats             functions per rank (rank 10 = unreached: counted here, listed by --rank 10)
  py tools\\q\\qoursreach.py --rank N            every function of rank N (all of them, never cut)
  options: --root DIR (default: this checkout)  --config FILE (default tools\\q\\ours_rank.toml)  --json

Mechanism (docs\\research\\s111\\OURS100.md section 3a; no captures, no run logs):
  1. SEEDS are read from our code: every `{"name", Family::X, &ApplyX}` row of the classes_files (record_frame_classes.cpp and the file of
     c::kCRows), every `frame.stage_hooks.push_back(h.MEMBER.get())` of AttachFrameHooks (the member's type read from frame_hooks.h), and the
     post pass (its class, proved by one anchor line in front_end.cpp). A seed the code no longer has (renamed, moved) is an ANCHOR error (exit 2):
     never a silent empty family.
  2. REACH is a forward walk over call edges found by text (the names followed by `(` in a function body, as `q ours callees`; a scoped name
     keeps its scope, an unscoped one prefers the caller's own class, then its own file, then every definition when there are at most
     ambiguous_cap of them). Over-approximation, never resolved to a symbol. One DECLARED edge: every seed reaches the sink (FrontEnd::Record),
     because the appliers fill the frame and the front-end's Record consumes it; no call edge says so.
  3. WEIGHT is data: tools\\q\\ours_rank.toml. rank = best weight over the seeds that reach the function; `all` (every seed reaches it) =
     all_rank; none reaches it = unreached (rank 10), printed, never dropped.
Python API for later lanes: build(root, cfg) -> Reach; Reach.lookup(name) -> rows; Reach.rank_rows().
"""
import argparse
import json
import os
import re
import sys
import tomllib

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import qsym  # noqa: E402

DEFAULT_CONFIG = os.path.join(HERE, 'ours_rank.toml')
ROW_RX = re.compile(r'\{\s*"(\w+)"\s*,\s*(?:\w+::)*Family::(\w+)\s*,\s*&?\s*([\w:]+)\s*\}')
PUSH_RX = re.compile(r'stage_hooks\s*\.\s*push_back\s*\(\s*\w+\s*(?:\.|->)\s*(\w+)\s*(?:\.\s*get\s*\(\s*\)|\.\s*release\s*\(\s*\))?\s*\)')
UPTR_RX = re.compile(r'unique_ptr\s*<\s*(?:\w+::)*(\w+)\s*>\s+(\w+)\s*;')
CALL_RX = re.compile(r'(?<![\w])([A-Za-z_][\w:]*)\s*\(')


class AnchorError(Exception):
    """a seed the code no longer has (or a config line naming something that is not there): never a silent empty family"""


def load_config(path=None):
    with open(path or DEFAULT_CONFIG, 'rb') as f:
        return tomllib.load(f)


def _tail(name):
    return re.split(r'::', name.split('(')[0])[-1].lstrip('~')


class Fn:
    __slots__ = ('id', 'qual', 'tail', 'cls', 'rel', 'start', 'end', 'calls')

    def __init__(self, i, qual, rel, start, end, calls):
        self.id, self.qual, self.rel, self.start, self.end, self.calls = i, qual, rel, start, end, calls
        self.tail = _tail(qual)
        self.cls = qual.rsplit('::', 1)[0] if '::' in qual else ''


def _files(root, dirs):
    out = []
    for d in dirs:
        for dp, dn, fn in os.walk(os.path.join(root, d)):
            dn[:] = [x for x in dn if x not in qsym.SKIP]
            for f in fn:
                if f.endswith(qsym.CPP):
                    out.append(os.path.relpath(os.path.join(dp, f), root).replace('\\', '/'))
    return sorted(out)


def _calls(src, sp):
    seen = {}
    for i in range(sp['open'], sp['end'] + 1):
        ml = src.mlines[i - 1] if i - 1 < len(src.mlines) else ''
        for m in CALL_RX.finditer(ml):
            nm = m.group(1)
            if nm.split('::')[-1] in qsym.CONTROL or nm in qsym.KEYWORDS:
                continue
            member = ml[:m.start()].rstrip().endswith(('.', '->'))
            seen[(nm, member)] = True
    return list(seen)


class Reach:
    def __init__(self, root, cfg):
        self.root, self.cfg = root, cfg
        self.fns = []
        self.by_tail = {}
        self.srcs = {}
        self.type_tails = set()
        self.seeds = []         # dicts: name kind family entries(list of Fn) why
        self.ambiguous = {}
        self._scan()
        self.edges = [self._edges_of(f) for f in self.fns]
        self._read_seeds()
        self._walk()

    # ---- the graph
    def _scan(self):
        for rel in _files(self.root, self.cfg['source']['dirs']):
            src = qsym.Src(self.root, rel)
            self.srcs[rel] = src
            for sp in src.spans:
                if sp['kind'] == 'type' and sp['name']:
                    self.type_tails.add(sp['name'].split('::')[-1])
                if sp['kind'] != 'func' or not sp['name']:
                    continue
                fn = Fn(len(self.fns), sp['qual'] or sp['name'], rel, sp['start'], sp['end'], _calls(src, sp))
                if not fn.tail:
                    continue
                self.fns.append(fn)
                self.by_tail.setdefault(fn.tail, []).append(fn)

    def _resolve(self, caller, nm, member):
        parts = nm.split('::')
        cands = self.by_tail.get(parts[-1], [])
        if not cands:
            return []
        if len(parts) > 1:
            q = '::'.join(p for p in parts if p)
            return [c for c in cands if c.qual == q or c.qual.endswith('::' + q)]
        if member:
            cands = [c for c in cands if self.is_method(c)]      # `x.f()` / `p->f()` can only be a method
        else:
            same = [c for c in cands if caller.cls and c.cls == caller.cls]
            if same:
                return same
            cands = [c for c in cands if not self.is_method(c)]  # a bare `f()` is a free function (or the caller's own class: above)
            same = [c for c in cands if c.rel == caller.rel]
            if same:
                return same
        if len(cands) > int(self.cfg['source'].get('ambiguous_cap', 8)):
            self.ambiguous[parts[-1]] = len(cands)
            return []
        return cands

    def is_method(self, f):
        return bool(f.cls) and f.cls.split('::')[-1] in self.type_tails

    def _edges_of(self, f):
        out = set()
        for nm, member in f.calls:
            for c in self._resolve(f, nm, member):
                if c.id != f.id:
                    out.add(c.id)
        return sorted(out)

    def find(self, name):
        parts = [p for p in name.split('::') if p]
        q = '::'.join(parts)
        return [f for f in self.by_tail.get(parts[-1], []) if f.qual == q or f.qual.endswith('::' + q)] if parts else []

    # ---- the seeds, read from the code
    def _src_of(self, rel):
        s = self.srcs.get(rel) or qsym.Src(self.root, rel)
        if not s.text:
            raise AnchorError(f'ANCHOR: {rel} is missing or empty (named by ours_rank.toml)')
        return s

    def _entries(self, apply_name, why):
        ents = self.find(apply_name)
        if not ents:
            raise AnchorError(f'ANCHOR: seed function {apply_name} ({why}) has no definition in {self.cfg["source"]["dirs"]}: renamed or moved? the family would be empty')
        return ents

    def _read_seeds(self):
        cfg, w = self.cfg, self.cfg['weights']
        n_rows = 0
        for rel in cfg['source']['classes_files']:
            text = _strip_comments(self._src_of(rel).text)
            for m in ROW_RX.finditer(text):
                name, fam, ap = m.groups()
                if fam not in w:
                    raise AnchorError(f'ANCHOR: row "{name}" of {rel} has Family::{fam}, which ours_rank.toml [weights] does not list')
                self.seeds.append({'name': name, 'kind': 'row', 'family': fam, 'entries': self._entries(ap, f'row "{name}" of {rel}'), 'why': f'{rel} row "{name}" -> {ap}'})
                n_rows += 1
            if not ROW_RX.search(text):
                raise AnchorError(f'ANCHOR: {rel} holds no ClassEntry row {{"name", Family::X, &Apply}} (the rows moved?)')
        # the stage hooks
        hs = self._src_of(cfg['source']['hooks_file'])
        fn_name = cfg['source']['hooks_fn']
        spans = [sp for sp in hs.spans if sp['kind'] == 'func' and _tail(sp['name']) == fn_name]
        if not spans:
            raise AnchorError(f'ANCHOR: {fn_name} is not defined in {cfg["source"]["hooks_file"]}')
        body = '\n'.join(hs.mlines[spans[0]['open'] - 1:spans[0]['end']])
        members = PUSH_RX.findall(body)
        if not members:
            raise AnchorError(f'ANCHOR: {fn_name} pushes no stage hook (`frame.stage_hooks.push_back(h.MEMBER.get())`): the hook seeds are gone')
        header = self._src_of(cfg['source']['hooks_header'])
        types = {mem: ty for ty, mem in UPTR_RX.findall(header.masked)}
        for mem in members:
            fam = cfg.get('hooks', {}).get(mem)
            if fam is None:
                raise AnchorError(f'ANCHOR: {fn_name} pushes hook member {mem}, which ours_rank.toml [hooks] does not map to a family')
            if fam not in w:
                raise AnchorError(f'ANCHOR: [hooks] {mem} -> {fam}: not in [weights]')
            ty = types.get(mem)
            if not ty:
                raise AnchorError(f'ANCHOR: member {mem} has no `unique_ptr<TYPE> {mem};` in {cfg["source"]["hooks_header"]}')
            ents = [f for f in self.fns if f.cls.split('::')[-1] == ty]
            if not ents:
                raise AnchorError(f'ANCHOR: hook type {ty} (member {mem}) has no method definition in {cfg["source"]["dirs"]}')
            self.seeds.append({'name': mem, 'kind': 'hook', 'family': fam, 'entries': ents, 'why': f'{fn_name} pushes {mem} ({ty}::*)'})
        for mem in cfg.get('hooks', {}):
            if mem not in members:
                raise AnchorError(f'ANCHOR: ours_rank.toml [hooks] names {mem}, which {fn_name} no longer pushes')
        # the post pass
        po = cfg.get('post')
        if po:
            if po['anchor_text'] not in self._src_of(po['anchor_file']).masked:
                raise AnchorError(f'ANCHOR: `{po["anchor_text"]}` is not in {po["anchor_file"]}: the post pass is no longer called there')
            ents = [f for f in self.fns if f.cls.split('::')[-1] == po['class']]
            if not ents:
                raise AnchorError(f'ANCHOR: post pass class {po["class"]} has no method definition')
            self.seeds.append({'name': 'post', 'kind': 'post', 'family': po['family'], 'entries': ents, 'why': f'{po["class"]}::* (anchor {po["anchor_text"]})'})
        self.sink = self.find(cfg['source']['sink']) if cfg['source'].get('sink') else []
        if cfg['source'].get('sink') and not self.sink:
            raise AnchorError(f'ANCHOR: sink function {cfg["source"]["sink"]} has no definition')

    # ---- the walk
    def _walk(self):
        self.reach = []         # per seed: {fn id: parent id or None}
        for s in self.seeds:
            par = {}
            todo = []
            for e in s['entries']:
                par[e.id] = None
                todo.append(e.id)
            for e in self.sink:
                if e.id not in par:
                    par[e.id] = -1      # the declared edge
                    todo.append(e.id)
            while todo:
                cur = todo.pop()
                for nx in self.edges[cur]:
                    if nx not in par:
                        par[nx] = cur
                        todo.append(nx)
            self.reach.append(par)

    def verdict(self, f):
        """-> (families list or ['all'] or [], rank, [seed idx])"""
        w = self.cfg['weights']
        idx = [i for i, par in enumerate(self.reach) if f.id in par]
        if not idx:
            return [], int(w['unreached']), idx
        if len(idx) == len(self.seeds):
            return ['all'], int(w['all_rank']), idx
        fams = sorted({self.seeds[i]['family'] for i in idx})
        return fams, min(int(w[x]) for x in fams), idx

    def path(self, f, seed_i):
        par, out, cur = self.reach[seed_i], [], f.id
        while cur is not None and cur != -1:
            out.append(self.fns[cur].qual)
            cur = par[cur]
        out.reverse()
        return out

    def row(self, f):
        fams, rank, idx = self.verdict(f)
        best = min(idx, key=lambda i: (int(self.cfg['weights'][self.seeds[i]['family']]), len(self.path(f, i)))) if idx else None
        return {'function': f.qual, 'file': f.rel, 'line': f.start, 'family': fams or ['unreached'], 'rank': rank,
                'seeds': [self.seeds[i]['name'] for i in idx], 'paths': {self.seeds[i]['name']: self.path(f, i) for i in idx}, 'path':self.path(f, best) if best is not None else []}

    def lookup(self, name):
        return [self.row(f) for f in self.find(name)]

    def rank_rows(self):
        return [self.row(f) for f in self.fns]


def _strip_comments(text):
    return re.sub(r'//[^\n]*', '', re.sub(r'/\*.*?\*/', '', text, flags=re.S))


def build(root, cfg=None):
    return Reach(root, cfg or load_config())


def _print_row(r):
    print(f'{r["function"]}  {r["file"]}:{r["line"]}   family {",".join(r["family"])}   rank {r["rank"]}')
    if r['path']:
        p = r['path']
        print('    via ' + ' > '.join(p if len(p) <= 6 else p[:3] + ['...'] + p[-2:]) + f'   (seeds reaching it: {len(r["seeds"])})')


def main(argv=None):
    ap = argparse.ArgumentParser(prog='qoursreach', description=__doc__.split('\n')[0])
    ap.add_argument('names', nargs='*')
    ap.add_argument('--root', default=os.path.dirname(os.path.dirname(HERE)))
    ap.add_argument('--config', default=None)
    ap.add_argument('--seeds', action='store_true')
    ap.add_argument('--stats', action='store_true')
    ap.add_argument('--rank', type=int, default=None)
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    try:
        r = build(a.root, load_config(a.config))
    except AnchorError as e:
        print(e, file=sys.stderr)
        return 2
    if a.seeds:
        for s in r.seeds:
            print(f'seed {s["name"]:<12} {s["kind"]:<5} family {s["family"]:<10} rank {r.cfg["weights"][s["family"]]}  entries {len(s["entries"])}  {s["why"]}')
        print(f'sink (declared edge from every seed): {", ".join(f.qual for f in r.sink) or "none"}')
        print(f'{len(r.seeds)} seeds, {len(r.fns)} functions, {sum(len(e) for e in r.edges)} edges, ambiguous names not followed: {len(r.ambiguous)}')
    rows = None
    if a.stats or a.rank is not None:
        rows = r.rank_rows()
    if a.stats:
        cnt = {}
        for x in rows:
            cnt[x['rank']] = cnt.get(x['rank'], 0) + 1
        for k in sorted(cnt):
            print(f'rank {k:>2}: {cnt[k]} functions' + ('  (unreached: printed by --rank %d, never dropped)' % k if k == int(r.cfg['weights']['unreached']) else ''))
        print(f'{len(rows)} functions; ambiguous unscoped names not followed ({len(r.ambiguous)}): ' + ', '.join(sorted(r.ambiguous)[:12]) + (' ...' if len(r.ambiguous) > 12 else ''))
    if a.rank is not None:
        sel = [x for x in rows if x['rank'] == a.rank]
        if a.json:
            print(json.dumps(sel, indent=1))
        else:
            for x in sel:
                print(f'{x["rank"]:>2}  {",".join(x["family"]):<22} {x["function"]}  {x["file"]}:{x["line"]}')
            print(f'{len(sel)} functions of rank {a.rank}')
    for n in a.names:
        got = r.lookup(n)
        if not got:
            print(f'{n}: no function definition by that name in {r.cfg["source"]["dirs"]} (text brace scan; q ours def {n})')
            continue
        if a.json:
            print(json.dumps(got, indent=1))
        else:
            for x in got:
                _print_row(x)
    return 0


if __name__ == '__main__':
    sys.exit(main())
