r"""q thread: WHICH THREAD runs a game function (S112 QJOBTHREAD). No game run; computed from the index, never hand-written per function.

    py tools/q/q.py thread FUNC [--json]          the threads whose roots reach FUNC, each with how (a direct call chain, a queued job, a draw node's walk key, a task)
    py tools/q/q.py thread --jobs [FUNC] [--json] the job index: every queued job (enqueuer, constructor, callback, queue) and the thread that runs its queue;
                                                  FUNC narrows to the rows that name it
    py tools/q/q.py thread --rebuild ...          rebuild the job index first (it rebuilds by itself when the code / index / image changed)

How it climbs (from FUNC up its callers: the index's call / tail edges [C] and the OBSERVED indirect pairs [L], the same callers `q when` follows):
  * a THREAD ENTRY ends a path: an entry of the game's thread table 0x820018E0 named by its record (CGameMainThread, CGameWorkerThread, CParallelDraw0 /
    CParallelDraw1 ...) [C image], else a function the db names *thread_main|loop|entry|proc (`q when`'s rule) [L];
  * a JOB CALLBACK (tools\q\qjobs.py, the job index) is a root: its thread is the thread of every RUNNER of its queue (the pump sub_82C3BF80's callers),
    so `sub_822A5218` -> `sub_822A5DC8` = "CGameWorkerThread (job of sub_822A5E08 via sub_82372EE8)";
  * a DRAW NODE's slot 1 (`q when`'s nodes: the sub_82C30A10 registrations, render_categories.md) is a root: the colour walk is entered by the keyed walk
    sub_82C30518(key) from each site qjobs lists; the key-0 site (sub_82C3B4B8, the main thread's inline job 0) walks every category; a site with a
    worker's key (sub_82C3B640, CParallelDraw) walks only the categories the match range table gives a key >= 1 (WALKRACE W2-W4). So `sub_822A5E08`
    (slot 1 `sub_822A63C8` of a category-22 node) = "CGameMainThread (category-22 node, key-0 walk)", never CParallelDraw;
  * a TASK UPDATE (`q order`'s task table, no call edge) is a root: the runner sub_82C302A0's thread.
Limits (printed): an indirect call never observed is not followed; a function no caller reaches is a DEAD END (listed: `q when` names its vtable slot), never
a guess; a side walk (render_categories.md passes) that draws a node from inside another node is named, not followed. Depth / size caps are printed when hit.
Selftest: py -I tools\q\qthread_selftest.py
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

DEPTH, CAP, SHOW = 16, 8000, 6


class ThreadError(Exception):
    pass


def fn(a):
    return 'sub_%08X' % a


def cat_text(cats):
    import qwhen
    return qwhen.cat_text(sorted(cats))


class Model:
    """w = a qwhen.World (names, callers, tasks, nodes, doc, runner); idx = qjobs' index dict (jobs, pumps, threads, keyed, match_keys)"""

    def __init__(self, w, idx):
        self.w, self.idx = w, idx
        self.jobs = {}
        for r in idx['jobs']:
            if r.get('callback'):
                self.jobs.setdefault(r['callback'], []).append(r)
        self.table = {int(k): [x['name'] for x in v] for k, v in idx['threads'].items()}
        self.keyed = idx['keyed']
        self.key1 = {c for k, cs in idx['match_keys'].items() if k != '0' for c in cs}
        self._memo = {}

    def thread_names(self, a):
        """-> ([names], mark) when `a` is a thread entry, else None"""
        if a in self.table:
            return self.table[a], 'C'
        import qwhen
        if qwhen.is_thread(self.w, a):
            return [self.w.names[a]], 'L'
        return None

    def node_cats(self, a):
        w = self.w
        if a not in w.nodes and a not in w.doc['slot1']:
            return None
        idx = w.nodes.get(a) or []
        rows = w.doc['slot1'].get(a, [])
        cats = sorted(set(idx) | {c for r in rows for c in r['cats']})
        passes = sorted({p for r in rows for p in r['passes'] if p != 'C'})
        return {'cats': cats, 'mark': 'C' if idx and set(cats) <= set(idx) else 'L', 'passes': passes}


def climb(m, a):
    """-> (roots, dead ends, capped): roots = [{'kind', 'root', 'chain'}] every root above `a` (a path ends at its first root); chain = [(src, site, how, dst)]
    from the root down to a"""
    w = m.w
    prev, frontier, roots, dead, depth = {a: None}, [a], [], [], 0
    while frontier and depth <= DEPTH and len(prev) <= CAP:
        nxt = []
        for g in frontier:
            found = []
            if m.thread_names(g):
                found.append('thread')
            else:
                if g in m.jobs:
                    found.append('job')
                if m.node_cats(g):
                    found.append('node')
                if g in w.tasks:
                    found.append('task')
            for k in found:
                roots.append({'kind': k, 'root': g, 'chain': chain_of(prev, g)})
            if 'thread' in found:
                continue
            ups = w.callers(g)
            if 'node' in found:      # the colour walk calling a node's slot 1 is the node root's own keyed resolution, never an unkeyed path
                ups = [u for u in ups if u[0] != w.walk]
            if not ups and not found:
                dead.append(g)
            for src, site, how in ups:
                if src in prev:
                    continue
                prev[src] = (g, site, how)
                nxt.append(src)
        frontier = nxt
        depth += 1
    return roots, dead, bool(frontier)


def chain_of(prev, x):
    chain = []
    while prev.get(x):
        g, site, how = prev[x]
        chain.append((x, site, how, g))
        x = g
    return chain


def chain_mark(chain):
    return 'C' if all(h in ('call', 'tail') for _s, _x, h, _d in chain) else 'L'


def worst(*ms):
    return 'L' if 'L' in ms else 'C'


def threads(m, a, stack=()):
    """-> {'rows': [{'names', 'how': [str], 'mark', 'chain', 'detail': [str]}], 'dead': [...], 'capped': bool}; memoised per function"""
    if a in m._memo:
        return m._memo[a]
    if a in stack:
        return {'rows': [], 'dead': [], 'capped': False}
    stack = stack + (a,)
    roots, dead, capped = climb(m, a)
    rows = []

    def under(start, how, mark, chain, detail):
        sub = threads(m, start, stack)
        for r in sub['rows']:
            rows.append({'names': r['names'], 'how': [how] + r['how'] if how else r['how'], 'mark': worst(mark, r['mark']), 'chain': chain,
                         'detail': detail + r['detail']})
        return sub

    for rt in roots:
        k, g, ch = rt['kind'], rt['root'], rt['chain']
        cm = chain_mark(ch)
        if k == 'thread':
            names, tm = m.thread_names(g)
            rows.append({'names': names, 'how': [], 'mark': worst(cm, tm), 'chain': ch,
                         'detail': [f"{fn(g)} is the entry of {' / '.join(names)}" + (' (thread table 0x820018E0)' if g in m.table else ' (db name)')]})
        elif k == 'job':
            for j in m.jobs[g]:
                pumps = [p for p in m.idx['pumps'] if p['queue'] == j['queue']]
                how = f"job of {fn(j['enqueuer'])}" + (f" via {fn(j['via'])}" if j.get('via') else '')
                det = f"{fn(j['enqueuer'])} +0x{j['site'] - j['enqueuer']:X} queues callback {fn(g)} ({j['how']}) on {j['queue']}"
                if not pumps:
                    rows.append({'names': ['?'], 'how': [how], 'mark': 'L', 'chain': ch, 'detail': [det + '; no runner of that queue in the index']})
                for p in pumps:
                    under(p['caller'], how, worst(cm, j['mark']), ch, [det + f"; its runner {fn(p['pump'])} is called by {fn(p['caller'])} +0x{p['site'] - p['caller']:X}"])
        elif k == 'node':
            nc = m.node_cats(g)
            cats = set(nc['cats'])
            for s in m.keyed:
                if s['key'] == 0:
                    key, ok = 'key-0 walk', True
                elif s['key'] is None:
                    on = sorted(cats & m.key1)
                    key, ok = 'worker-key walk (key >= 1: match range table categories ' + cat_text(on) + ')', bool(on)
                else:
                    on = sorted(cats & {c for kk, cs in m.idx['match_keys'].items() if kk == str(s['key']) for c in cs})
                    key, ok = f"key-{s['key']} walk", bool(on)
                if not ok:
                    continue
                how = f"category-{cat_text(nc['cats'])} node, {key}"
                det = (f"{fn(g)} is slot 1 of a category-{cat_text(nc['cats'])} draw node ({'index' if nc['mark'] == 'C' else 'render_categories.md'}); the keyed walk "
                       f"sub_82C30518 is called with key {s['key'] if s['key'] is not None else s['key_text']} by {fn(s['caller'])} +0x{s['site'] - s['caller']:X}")
                if nc['passes']:
                    det += f"; also drawn by the side walks {' '.join(nc['passes'])} from inside another node (that node's thread; not followed)"
                under(s['caller'], how, worst(cm, nc['mark']), ch, [det])
        elif k == 'task':
            under(m.w.runner, f'task update {fn(g)}', worst(cm, 'C' if '[U' not in m.w.tasks[g]['group'] else 'L'), ch,
                  [f"{fn(g)} is a task update (group {m.w.tasks[g]['group']}); the runner {fn(m.w.runner)} calls it"])
    seen, uniq = set(), []
    for r in sorted(rows, key=lambda r: (r['mark'] != 'C', len(r['chain']))):
        key = (tuple(r['names']), tuple(r['how']))
        if key not in seen:
            seen.add(key)
            uniq.append(r)
    out = {'rows': uniq, 'dead': dead, 'capped': capped}
    m._memo[a] = out
    return out


def row_text(r):
    return ' / '.join(r['names']) + (f" ({'; then '.join(r['how'])})" if r['how'] else ' (direct calls)')


def summary(m, a):
    """the one line: every thread with how, or `?`"""
    t = threads(m, a)
    if not t['rows']:
        return 'thread ? (no thread entry, job, draw node or task above it' + (f"; {len(t['dead'])} dead end(s): q when for each" if t['dead'] else '') + ')'
    groups = {}
    for r in t['rows']:
        groups.setdefault(' / '.join(r['names']), []).append(r)
    parts = []
    for name, rs in groups.items():
        hows = ['; then '.join(r['how']) if r['how'] else 'direct calls' for r in rs]
        parts.append(f"{name} ({' | '.join(hows[:2])}" + (f' | +{len(hows) - 2} more ways' if len(hows) > 2 else '') + ')')
    return 'thread ' + '; '.join(parts[:SHOW]) + (f' (+{len(parts) - SHOW} more threads: q thread)' if len(parts) > SHOW else '') + (' [capped]' if t['capped'] else '')


def path_text(m, chain, limit=6):
    if not chain:
        return ''
    parts = [fn(chain[0][0])] + [fn(d) for _s, _x, _h, d in chain]
    if len(parts) > limit:
        parts = parts[:2] + ['...'] + parts[-(limit - 3):]
    seen = [h for _s, _x, h, _d in chain if h not in ('call', 'tail')]
    return ' -> '.join(parts) + (f'  [{len(seen)} observed-indirect hop(s)]' if seen else '')


def lines(m, a):
    t = threads(m, a)
    out = [('=', summary(m, a))]
    for r in t['rows'][:SHOW * 2]:
        out.append((r['mark'], row_text(r)))
        for d in r['detail']:
            out.append(('', '  ' + d))
        p = path_text(m, r['chain'])
        if p:
            out.append(('', '  path: ' + p))
    if len(t['rows']) > SHOW * 2:
        out.append(('', f"+{len(t['rows']) - SHOW * 2} more rows (--json)"))
    if t['dead']:
        d = t['dead']
        out.append(('L', f"{len(d)} dead end{'s' if len(d) > 1 else ''} (no caller known: a vtable slot or an indirect call never observed; q when FUNC names the slot): "
                         + ', '.join(fn(x) for x in d[:4]) + (' ...' if len(d) > 4 else '')))
    if t['capped']:
        out.append(('L', f'the climb stopped at its limit (depth {DEPTH}, {CAP} functions): there may be more threads'))
    return out


_MODEL = []


def model(con=None, rebuild=False):
    if not _MODEL or rebuild:
        import qjobs
        import qwhen
        _MODEL[:] = [Model(qwhen.world(), qjobs.load(con, rebuild=rebuild))]
    return _MODEL[0]


def summary_line(a, con=None):
    """for `q when`: the one-line thread answer"""
    return summary(model(con), a)


def jobs_lines(m, only=None):
    out = []
    for r in m.idx['jobs']:
        names = {r.get('callback'), r.get('enqueuer'), r.get('via')}
        if only is not None and only not in names:
            continue
        cb = fn(r['callback']) if r.get('callback') else '?'
        pumps = [p for p in m.idx['pumps'] if p['queue'] == r['queue']]
        th = sorted({row_text(x) for p in pumps for x in threads(m, p['caller'])['rows']}) or ['?']
        out.append(f"[{r['mark']}] {cb:<12} <- {fn(r['enqueuer'])} +0x{r['site'] - r['enqueuer']:X}" + (f" via {fn(r['via'])}" if r.get('via') else '')
                   + f"  queue {r['queue']}  thread {', '.join(th)}  ({r['how']}{'; ' + r['note'] if r.get('note') else ''})")
    return out


def main(argv, con=None):
    ap = argparse.ArgumentParser(prog='q thread')
    ap.add_argument('func', nargs='?')
    ap.add_argument('--jobs', action='store_true')
    ap.add_argument('--rebuild', action='store_true')
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    import qwhen
    ad = None
    if a.func:
        try:
            ad = qwhen.addr_of(a.func)
        except ValueError:
            raise ThreadError(f'{a.func}: give sub_XXXXXXXX or 0xXXXXXXXX')
    elif not a.jobs:
        raise ThreadError('give FUNC, or --jobs')
    import qjobs
    try:
        m = model(con, a.rebuild)
    except qjobs.JobsError as e:
        raise ThreadError(str(e))
    if a.jobs:
        ls = jobs_lines(m, ad)
        if a.json:
            print(json.dumps([r for r in m.idx['jobs'] if ad is None or ad in (r.get('callback'), r.get('enqueuer'), r.get('via'))], indent=1))
            return 0
        print(f"q thread --jobs{' ' + fn(ad) if ad else ''}: {len(ls)} job row(s) (callback <- enqueuer +site [via constructor], queue, the queue's thread)")
        for x in ls:
            print('  ' + x)
        print('  (tools/q/qjobs.py: enqueue sub_82C3C078 sites, job-object constructors of sub_82C3C128, descriptor constructors; store out\\harness\\index\\jobs.s1.json)')
        return 0
    t = threads(m, ad)
    if a.json:
        print(json.dumps({'func': fn(ad), 'summary': summary(m, ad), 'rows': [{'threads': r['names'], 'how': r['how'], 'mark': r['mark'], 'detail': r['detail'],
                                                                                 'path': path_text(m, r['chain'])} for r in t['rows']],
                          'dead': [fn(x) for x in t['dead']], 'capped': t['capped']}, indent=1))
        return 0
    print(f"q thread {fn(ad)} {m.w.names.get(ad, '')}".rstrip())
    for tag, x in lines(m, ad):
        print(f'  {x}' if tag in ('', '=') else f'  [{tag}] {x}')
    print('  (computed: the call graph + observed indirect pairs, the job index (q thread --jobs), the thread table 0x820018E0, the draw-node walk keys; q when FUNC for the frame place)')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except ThreadError as e:
        print(f'q thread: {e}', file=sys.stderr)
        sys.exit(2)
