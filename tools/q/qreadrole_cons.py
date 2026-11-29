r"""qreadrole_cons (S112 lane CONSUMERCLOSE): the TEXT CONSUMER set as a fixpoint over the call graph, and its cache.

A function is a text consumer when, on some path of its listing, one of its OWN argument registers (r3..r10 as received, possibly through `mr` moves into other registers) reaches,
unchanged, the id register of a call to a known consumer (a `bl`, a tail `b`, or a `bctrl` at a GetString site: r4 = the id, r3 = the text manager). The register that carries the id is
recorded: consumers = {function address: frozenset of the registers at which a CALLER passes the id, or None = unknown (any argument register: the seeds the old rule listed)}.
The seeds are GetString (r4), the observed GetString callers, the functions holding a static GetString site and the static callers of sub_82C38588 / sub_82C38648; each round adds the
static callers (index edges call / tail) of the consumers that changed, until no function is added or widened. No list of setters: sub_829529E8, sub_8281B040 ... are found by
what they do with their argument.

Known limits: the walk follows every path (an unconditional `b` followed, a conditional branch both ways) but keeps no memory: an argument stored in a record and loaded later is not
forwarded; the state is the register map only (a path-explosion cap, MAX_STATES, ends a very big function with what it found so far).
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import qreadrole_ids as I  # noqa: E402

ID_REG = 'r4'                                   # GetString(this, id)
VOLATILE = frozenset(['r0'] + ['r%d' % i for i in range(3, 13)])
HELPER_RE = re.compile(r'^__(save|rest)(gpr|fpr|vmx)')     # the register save / restore helpers (qdecomp.HELPER_RE)
HELPER_KILL = frozenset(['r0', 'r11', 'r12'])               # what a helper call writes (qfnfacts.HELPER_KILL)
MAX_STATES = 6000                               # (instruction, register map) states one function's walk visits
MAX_ROUNDS = 40
CACHE_NAME = 'consumers.s1.%s.json'


def forwards(insns, consumers, sites, helpers=frozenset()):
    """{own argument register}: the registers of this function, as received, that reach the id register of a call to a consumer of `consumers` ({addr: regs | None}) or a
    `bctrl` at an address of `sites` (insns with .addr .mn .ops); helpers = the addresses of the register save helpers (a `bl` to one writes r0 / r11 / r12 only)"""
    idx_of = {i.addr: n for n, i in enumerate(insns)}
    found = set()
    work = [(0, frozenset((r, r) for r in sorted(I.ARGS)))]
    seen = set()
    while work and len(seen) < MAX_STATES:
        k, st = work.pop()
        while k < len(insns) and len(seen) < MAX_STATES:
            if (k, st) in seen:
                break
            seen.add((k, st))
            ins = insns[k]
            mn = ins.mn
            ops = [o.strip() for o in (ins.ops or '').split(',')]
            d = dict(st)
            if mn == 'bl' and (I._addr(ops[0]) in helpers or (k > 0 and insns[k - 1].mn == 'mflr')):
                # a register save helper: `mflr r12; bl __savegprlr_N` (all 24331 `bl` right after `mflr` in the listings call one), and `addi r12,r1,-N;
                # bl __savefpr_N / __savevmx_N` (1051 calls, not after mflr: CONSUMERCLOSE review). They keep r3..r10 as they are
                st = frozenset((r, o) for r, o in d.items() if r not in HELPER_KILL)
                k += 1
                continue
            if mn == 'bl' or mn == 'b':
                a = I._addr(ops[0])
                tgt = idx_of.get(a)
                if mn == 'b' and tgt is not None:
                    k = tgt
                    continue
                want = consumers.get(a) if a in consumers else None
                for r in (want or ()):
                    if r in d:
                        found.add(d[r])
                if mn == 'b':
                    break                                       # a tail call out of the function (or a branch we cannot place): the path ends
                st = frozenset((r, o) for r, o in d.items() if r not in VOLATILE)
                k += 1
                continue
            if mn == 'bctrl':
                if ins.addr in sites and ID_REG in d:
                    found.add(d[ID_REG])
                st = frozenset((r, o) for r, o in d.items() if r not in VOLATILE)
                k += 1
                continue
            if mn in ('blr', 'bctr'):
                break
            if mn.startswith('b') and not mn.endswith(('lr', 'ctr')):          # a conditional branch (bne, bdnz ...): the target path as well
                t = idx_of.get(I._addr(ops[-1]))
                if t is not None:
                    work.append((t, st))
                k += 1
                continue
            if mn.startswith('b'):                                              # bnelr / beqctr ...: a conditional return, the fall through goes on
                k += 1
                continue
            if mn == 'mr' and len(ops) == 2:
                if ops[1] in d:
                    d[ops[0]] = d[ops[1]]
                else:
                    d.pop(ops[0], None)
                st = frozenset(d.items())
            elif ops and ops[0] in d and not mn.startswith(I.NO_WRITE):
                d.pop(ops[0])
                st = frozenset(d.items())
            k += 1
    return found


def closure(seed, sites, seed_funcs, callers_of, listing, helpers=frozenset()):
    """-> {consumer: frozenset of id registers | None}: seed {addr: regs | None}; seed_funcs = the functions to read first (the holders of a GetString site, the observed callers, the
    wrapper callers); callers_of(addr) -> the static callers; listing(addr) -> insns. A seed (or a found function) whose walk finds forwarded registers gets exactly those"""
    cons = dict(seed)
    changed = set()

    def read(f):
        regs = forwards(listing(f), cons, sites, helpers)
        if regs:
            new = frozenset(regs) | (cons[f] if cons.get(f) else frozenset())
            if cons.get(f) != new:
                cons[f] = new
                changed.add(f)
    for f in sorted(seed_funcs):
        read(f)
    rounds = 0
    frontier = set(changed) | {a for a, r in cons.items() if r}
    while frontier and rounds < MAX_ROUNDS:
        rounds += 1
        changed.clear()
        cand = set()
        for c in frontier:
            cand.update(callers_of(c))
        for f in sorted(cand):
            read(f)
        frontier = set(changed)
    return cons


def func_of(ix, site):
    r = ix.execute('select addr from funcs where addr<=? order by addr desc limit 1', (site,)).fetchone()
    return r[0] if r else None


def build(ix, observed, static, listing):
    """-> (consumers, sites) from the observed GetString callers [(func, site, runs)], the static sites (an iterable of addresses) and the index; listing(addr) -> insns"""
    seed = {I.GETSTRING: frozenset([ID_REG])}
    seed_funcs = set()
    sites = set(static)
    for f, s, _r in observed:
        seed.setdefault(f, None)
        seed_funcs.add(f)
        if s:
            sites.add(s)
    for s in static:
        f = func_of(ix, s)
        if f:
            seed_funcs.add(f)               # a holder of a static site is a consumer only when its walk forwards an argument (the observed callers stay, as before)
    for w in I.WRAPPERS:
        seed[w] = I.WRAPPER_REGS            # (sub_82C38648 is a `b` into sub_82C38588)
        seed_funcs.add(w)
        for (s,) in ix.execute("select distinct src from edges where dst=? and kind in ('call','tail')", (w,)):
            seed.setdefault(s, None)
            seed_funcs.add(s)

    def callers_of(a):
        return [s for (s,) in ix.execute("select distinct src from edges where dst=? and kind in ('call','tail')", (a,))]
    helpers = frozenset(a for a, n in ix.execute("select addr, name from funcs where name like '!_!_%' escape '!'") if HELPER_RE.match(n or ''))
    return closure(seed, sites, seed_funcs, callers_of, listing, helpers), sites


def _stat(p):
    try:
        st = os.stat(p)
        return [int(st.st_mtime), st.st_size]
    except (OSError, TypeError):
        return None


def key_of(static):
    """the inputs the set depends on: the index, the seen table, the vcall table (when static sites join), and the code that builds it"""
    import qcodestamp
    import qnames
    import qseen
    return {'index': _stat(qnames.INDEX_DB), 'seen': _stat(qseen.SEEN_DB), 'vcall': _stat(qseen.vdb_file()) if static else None, 'static': bool(static),
            'src': qcodestamp.stamp('qreadrole_cons.py', 'qreadrole_ids.py', 'qreadrole_extra.py')}


def cached(ix, static, make):
    """-> (consumers, sites): the cache file of out\\harness\\index for this key, else make() -> (consumers, sites), written back"""
    import qnames
    key = key_of(static)
    p = os.path.join(qnames.IDX, CACHE_NAME % ('static' if static else 'seen'))
    try:
        with open(p, encoding='utf-8') as f:
            d = json.load(f)
        if d.get('key') == key:
            return ({int(a): (frozenset(r) if r is not None else None) for a, r in d['cons'].items()}, set(d['sites']))
    except (OSError, ValueError, KeyError):
        pass
    cons, sites = make()
    try:
        with open(p + '.tmp', 'w', encoding='utf-8') as f:
            json.dump({'key': key, 'cons': {str(a): (sorted(r) if r is not None else None) for a, r in cons.items()}, 'sites': sorted(sites)}, f)
        os.replace(p + '.tmp', p)
    except OSError:
        pass
    return cons, sites
