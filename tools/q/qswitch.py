r"""q switch, the counter chains (S112 QSWITCH): every counter-chain switch of one game function as case value -> target, and the case values
`q decomp` / `q branches` fold into their condition text.

The compiler writes a small switch as a COUNTER CHAIN: `mtctr rS` (often after a bound guard `cmplwi rS,M` + `bgt D`, often with `cmpwi crN,rS,0`),
then a run of counter branches (`bdzf 4*crN+eq,T`, `bdz T`, `bdnz T`, `bdzt` / `bdnzf` / `bdnzt`) mixed with compare branches on rS
(`bne crN,T`, `beq crN,T` after a `cmpwi crN,rS,K`), each taking one case; a closing `b T` or the next instruction ends it. A counter branch
decrements the counter and tests it, so the k-th one sees rS - k. The chain is decoded by SIMULATION, never by a per-form rule: every candidate
value of rS runs through the chain (the counter, the CR bits of the compares on rS, in program order) and the place it leaves the chain is its
case. So `mtctr; cmpwi 0; bdzf x7; bne` reads mode 0 = the fall-through, 1..7 = the bdzf targets, 8 = the bne target.
  values   with a bound guard in front: 0..M (the rest go to the guard's target, the default, or return at a `bgtlr` / `bgelr` guard). The guard
           is `cmplwi crN,rS,M` and a later `bgt` / `bge` / `bgtlr` / `bgelr` on crN in the straight-line window before the mtctr, with nothing
           between that writes crN (a compare, a record form on cr0, a call) or rS. Without one: 0..n (n counter branches) and every compared
           constant, and `other` = every unlisted value that reaches the chain (printed so: a guard the window does not show may stop it).
  naming   the case value is rS as the decomp names it at the chain (`in_r4`); an `addi rS,rX,-K` bias reads as rX (`[in_r3+124]`, value + K).
  not one  a counter branch into the chain itself (a counted loop; a loop head is also a label, which ends the chain), a chain whose first
           branch is not right after the mtctr (only compares or instructions that touch neither rS nor the counter in between), fewer than
           3 distinct exits. A case target before the chain is a case like any other (sub_82450B08 +2DC: a bdzf to the shared exit above it).
Jump tables (`bctr` with the recompiler's resolved cases) are listed by the other half of `q switch` (tools/q/qgx.py cmd_switch); this module
gives their case targets the same decomp notes (case value = index, named by the bound guard's register as the decomp holds it).

The fold (hooks):
  qdecomp.do_cond       a counter branch's condition prints as its case values: `if (in_r4 != 1) {` for `!(bdzf 4*cr6+eq,..)` (decomp_cond)
  qdecomp.render_func   a block that only one case reaches (its target dominates the block, and the target is entered from the switch alone)
                        gets `; [case] in_r4 == 3  (counter switch +38)` under its header (block_notes)
  qbranches.parse       a row in such a block has `(in_r4 == 3)` in front of its `when` (with_case), so the code-first sheets' writes-by-condition
                        block (tools/q/qsheetmap.py) reads real case values too
  qgx.switch_main       `q switch FUNC [--json]` prints these chains after the jump tables (for_addr, print_counter, to_json)
Unit: tools/q/qswitch_selftest.py (planted chains + twins, an off-by-one counter start must fail, the two settled oracles of docs/research/s112).
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qdecomp  # noqa: E402

M32 = 0xFFFFFFFF
CNT = re.compile(r'^bd(nz|z)([ft]?)$')              # bdz bdnz bdzf bdzt bdnzf bdnzt
BI = re.compile(r'^(?:4\*)?(cr[0-7])\+(lt|gt|eq|so)$')
CONDB = {'beq': ('eq', True), 'bne': ('eq', False), 'blt': ('lt', True), 'bge': ('lt', False), 'bnl': ('lt', False),
         'bgt': ('gt', True), 'ble': ('gt', False), 'bng': ('gt', False)}
CMPI = {'cmpwi': True, 'cmplwi': False}             # signed?
MAX_CHAIN = 48          # instructions after the mtctr a chain may span
MAX_BOUND = 64          # a bound guard above this lists no values (not a small switch)
BACK = 16               # instructions before the mtctr searched for the guard / compares
GUARDS = {'bgt': 0, 'bge': 1, 'bgtlr': 0, 'bgelr': 1}      # a bound guard branch on `cmplwi crN,rS,M`: the values kept are 0..M - this
CONDRET = re.compile(r'^b(?:eq|ne|lt|le|gt|ge|nl|ng|so|ns|un|nu)lr$')     # a conditional return: leaves, joins nothing
VOLATILE_CR = ('cr0', 'cr1', 'cr5', 'cr6', 'cr7')          # the CR fields a call clobbers
OTHER = None            # the `other` value in a value set (every value not listed)
OTHER_PROBE = 0x7FFFFFF0
PLANT_START = 0         # qswitch_selftest --plant offbyone: the simulated counter starts one off; the oracle checks must then FAIL
CASENOTE = re.compile(r'^\s*; \[case\] (.+?)  \(')
HEADER = re.compile(r'^\s*@([0-9A-F]{8})\s+\[listing')


def ops_of(ins):
    return qdecomp.split_ops(ins.ops)


def num(s):
    try:
        return int(s, 0)
    except (ValueError, TypeError):
        return None


def mn_of(ins):
    return ins.mn.rstrip('+-')


def target_of(ins):
    o = ops_of(ins)
    return int(o[-1], 16) if o and o[-1].startswith('0x') else None


def dest(ins):
    if ins.mn.startswith(qdecomp.NO_DEST):
        return None
    o = ops_of(ins)
    return o[0] if o and qdecomp.REG_RE.match(o[0]) else None


def cr_of(o):
    return o[0] if o and o[0].startswith('cr') else 'cr0'


def bit_of(tok):
    m = BI.match(tok)
    if m:
        return m.group(1), m.group(2)
    return ('cr0', tok) if tok in ('lt', 'gt', 'eq', 'so') else None


def cr_written(mn, o):
    """the CR field an instruction other than a branch writes, or None: a compare (integer, float, `vcmp*.` -> cr6), a record form (cr0; a
    float one cr1)"""
    if mn.startswith(('cmp', 'fcmp')):
        return cr_of(o)
    if mn.endswith('.'):
        return 'cr6' if mn.startswith('vcmp') else 'cr1' if mn.startswith('f') else 'cr0'
    return None


def flags(v, signed, k):
    a = v - (1 << 32) if signed and v & 0x80000000 else v
    b = k if signed else k & M32
    return {'lt': a < b, 'gt': a > b, 'eq': a == b, 'so': False}


# ---------------------------------------------------------------- decoding (pure: the listing's instructions only)
def _back(insns, labels, m, reg):
    """the straight-line window in front of the mtctr at insns[m] (walked backwards): -> (the registers that hold rS at the mtctr, compares in
    program order [(cr, signed, K) or (cr, None, None) = the field holds something else], bound M or None, guard index or None, default target
    or None (None with a bound = the guard returns))"""
    cur, fwd, written = {reg}, {reg}, set()    # cur: the registers holding rS at the point walked to; fwd: those that still hold it at the mtctr
    cmps, bound, guard, dflt, pend = [], None, None, None, {}     # pend: crN -> (index, mnemonic) of a guard branch below that reads crN
    for j in range(m - 1, max(m - BACK, -1), -1):
        if insns[j + 1].addr in labels:
            break                                    # another path joins between here and the mtctr
        x, mn, o = insns[j], mn_of(insns[j]), ops_of(insns[j])
        if mn in ('b', 'blr', 'bctr') or (mn.endswith('lr') and not CONDRET.match(mn)):
            break
        if mn in ('bl', 'bctrl'):
            for c in VOLATILE_CR:
                cmps.append((c, None, None))
                pend.pop(c, None)
            written.update(f'r{k}' for k in range(0, 13))
            if cur & {f'r{k}' for k in range(0, 13)}:
                break
            continue
        if mn in GUARDS:
            pend[cr_of(o)] = (j, mn)
            continue
        if mn in CMPI and len(o) >= 2 and num(o[-1]) is not None:
            c, g = cr_of(o), pend.pop(cr_of(o), None)
            if o[-2] in cur:
                cmps.append((c, CMPI[mn], num(o[-1])))
                if g is not None and bound is None and not CMPI[mn]:
                    bound = num(o[-1]) - GUARDS[g[1]]
                    guard, dflt = j, (target_of(insns[g[0]]) if not g[1].endswith('lr') else None)
            else:
                cmps.append((c, None, None))
            continue
        c = cr_written(mn, o)
        if c:
            cmps.append((c, None, None))
            pend.pop(c, None)
        if mn.startswith(('mtcr', 'mcrf', 'cr')):
            break                                    # a CR field written another way: the window ends (conservative)
        d = dest(x)
        if d in cur:
            if mn == 'mr' and len(o) == 2:
                cur.discard(d)
                cur.add(o[1])
                if o[1] not in written:
                    fwd.add(o[1])
                written.add(d)
                continue
            break
        if d:
            written.add(d)
    return fwd, cmps[::-1], bound, guard, dflt


def chain_at(insns, labels, m):
    """the counter switch whose `mtctr` is insns[m], or None"""
    o = ops_of(insns[m])
    if not o or not qdecomp.REG_RE.match(o[0]):
        return None
    reg = o[0]
    alias, pre, bound, guard, dflt = _back(insns, labels, m, reg)
    known = set()
    for cr, signed, _k in pre:
        (known.add if signed is not None else known.discard)(cr)
    chain, ncnt, j = [], 0, m + 1
    while j < len(insns) and j <= m + MAX_CHAIN:
        x = insns[j]
        if x.addr in labels:
            break
        mn, o, t = mn_of(x), ops_of(x), target_of(x)
        branched = any(e[0] in ('cnt', 'cond') for e in chain)
        c = CNT.match(mn)
        if mn in CMPI and len(o) >= 2 and o[-2] in alias and num(o[-1]) is not None:
            chain.append(('cmp', j, cr_of(o), CMPI[mn], num(o[-1])))
            known.add(cr_of(o))
        elif c and t is not None:
            if insns[m].addr <= t <= x.addr:
                return None                          # a counted loop, not a switch (a case target before the mtctr is a case)
            bit = bit_of(o[0]) if c.group(2) else None
            if c.group(2) and (bit is None or bit[0] not in known):
                break
            chain.append(('cnt', j, c.group(1), c.group(2), bit, t))
            ncnt += 1
        elif mn in CONDB and t is not None:
            if cr_of(o) not in known:
                break
            chain.append(('cond', j, cr_of(o), CONDB[mn], t))
        elif mn == 'b' and t is not None and branched:
            chain.append(('b', j, t))
            j += 1
            break
        elif not branched and not mn.startswith('b') and dest(x) not in alias and not mn.startswith(('mtctr', 'mfctr', 'mtcr', 'mcrf', 'cr')):
            if cr_written(mn, o):
                known.discard(cr_written(mn, o))
        else:
            break
        j += 1
    while chain and chain[-1][0] == 'cmp':
        chain.pop()
    if not ncnt:
        return None
    fall = insns[chain[-1][1]].addr + 4
    sw = {'kind': 'counter', 'mtctr': insns[m].addr, 'reg': reg, 'pre': pre, 'chain': chain, 'fall': fall, 'bound': bound,
          'guard': insns[guard].addr if guard is not None else None, 'default': dflt, 'default_ret': guard is not None and dflt is None,
          'first': insns[next(e[1] for e in chain if e[0] in ('cnt', 'cond'))].addr,
          'addrs': {insns[m].addr} | {insns[e[1]].addr for e in chain}, 'ncnt': ncnt,
          'kinds': [insns[e[1]].mn.rstrip('+-') for e in chain if e[0] != 'cmp']}
    if bound is not None and 0 <= bound <= MAX_BOUND:
        vals, other = list(range(bound + 1)), False
    else:
        ks = {k for _c, s, k in pre if s is not None} | {e[4] for e in chain if e[0] == 'cmp'}
        vals, other = sorted(set(range(ncnt + 1)) | {k for k in ks if 0 <= k <= 0xFFFF}), True
        sw['bound'], sw['default'], sw['default_ret'] = None, None, False
    rows = [(v, simulate(sw, v)) for v in vals]
    if other:
        rows.append((OTHER, simulate(sw, OTHER_PROBE)))
    if any(r is None for _v, r in rows):
        return None
    sw['rows'] = [{'value': v, 'target': r[0], 'via': insns[r[1]].addr if r[1] is not None else None,
                   'mn': mn_of(insns[r[1]]) if r[1] is not None else None} for v, r in rows]
    if len({r['target'] for r in sw['rows']}) < 3:
        return None
    return sw


def simulate(sw, v):
    """-> (exit target, index of the branch taken or None = the fall-through) for the counter value v, None when a CR bit is unknown"""
    cr = {}
    for c, signed, k in sw['pre']:
        cr[c] = flags(v, signed, k) if signed is not None else None
    ctr = (v + PLANT_START) & M32
    for e in sw['chain']:
        if e[0] == 'cmp':
            cr[e[2]] = flags(v, e[3], e[4])
        elif e[0] == 'cnt':
            _k, j, zn, tf, bit, t = e
            ctr = (ctr - 1) & M32
            ok = ctr == 0 if zn == 'z' else ctr != 0
            if tf:
                f = cr.get(bit[0])
                if f is None:
                    return None
                ok = ok and (f[bit[1]] if tf == 't' else not f[bit[1]])
            if ok:
                return t, j
        elif e[0] == 'cond':
            f = cr.get(e[2])
            if f is None:
                return None
            bit, want = e[3]
            if f[bit] == want:
                return e[4], e[1]
        else:
            return e[2], e[1]
    return sw['fall'], None


def jumps(insns):
    """the jump tables (`bctr` with resolved cases): index -> target, the bound guard's register and compare address"""
    out = []
    for k, ins in enumerate(insns):
        if mn_of(ins) != 'bctr' or not ins.cases:
            continue
        reg, gat = None, None
        for j in range(k - 1, max(k - 40, -1), -1):
            o = ops_of(insns[j])
            if mn_of(insns[j]) in CMPI and len(o) == 3 and any(mn_of(insns[q]).startswith(('bgt', 'bge')) for q in range(j + 1, min(j + 4, k))):
                reg, gat = o[1], insns[j].addr
                break
        out.append({'kind': 'jump', 'first': ins.addr, 'guard': gat, 'reg': reg, 'addrs': {ins.addr},
                    'rows': [{'value': i, 'target': t, 'via': ins.addr, 'mn': 'bctr'} for i, t in enumerate(ins.cases)]})
    return out


def decode(insns, labels):
    """every counter chain and jump table of one listing, in address order"""
    out = []
    for m, ins in enumerate(insns):
        if mn_of(ins) == 'mtctr':
            sw = chain_at(insns, labels, m)
            if sw:
                out.append(sw)
    return sorted(out + jumps(insns), key=lambda s: s['first'])


def table(sw):
    """{case value: target} (the `other` value as None)"""
    return {r['value']: r['target'] for r in sw['rows']}


def by_target(sw):
    g = {}
    for r in sw['rows']:
        g.setdefault(r['target'], set()).add(r['value'])
    return g


# ---------------------------------------------------------------- text
def set_text(name, off, vals, listed):
    """(condition, negation) for `the switch value is one of vals` (counter values; OTHER = every value not listed), the value read as
    name + off; None when it holds for every value"""
    if OTHER in vals:
        rest = sorted(v + off for v in listed if v is not OTHER and v not in vals)
        if not rest:
            return None
        if len(rest) == 1:
            return f'{name} != {rest[0]}', f'{name} == {rest[0]}'
        return f'{name} not in {_set(rest)}', f'{name} in {_set(rest)}'
    src = sorted(v + off for v in vals)
    if not src:
        return None
    if len(src) == 1:
        return f'{name} == {src[0]}', f'{name} != {src[0]}'
    return f'{name} in {_set(src)}', f'{name} not in {_set(src)}'


def _set(vs):
    if len(vs) >= 3 and vs == list(range(vs[0], vs[-1] + 1)):
        return f'{vs[0]}..{vs[-1]}'
    return '{' + ', '.join(map(str, vs)) + '}'


def sel_name(expr):
    """the decomp's expression of the switch value -> (name, off): case value = counter value + off. A negative constant added (`addi -K`,
    the bias) reads as the expression it was taken from"""
    if expr is None:
        return None
    if expr[0] == 'add' and isinstance(expr[2], int) and expr[2] < 0:
        return qdecomp.fmt(expr[1]), -expr[2]
    return qdecomp.fmt(expr), 0


def where(fn, sw):
    return ('counter switch +%X' if sw['kind'] == 'counter' else 'jump table +%X') % (sw['first'] - fn.addr)


# ---------------------------------------------------------------- one decompiled function (qdecomp's Func; blocks built)
def block_at(fn, a):
    for b in fn.blocks:
        if b.start <= a < b.end:
            return b
    return None


def dominators(fn):
    entry = fn.blocks[0].start
    succ = {b.start: [t for _k, t in b.succ] for b in fn.blocks}
    reach, todo = [], [entry]
    seen = {entry}
    while todo:
        s = todo.pop()
        reach.append(s)
        for t in succ.get(s, ()):
            if t not in seen:
                seen.add(t)
                todo.append(t)
    order = sorted(reach)
    dom = {s: set(seen) for s in order}
    dom[entry] = {entry}
    changed = True
    while changed:
        changed = False
        for s in order:
            if s == entry:
                continue
            ps = [p for p, _k in fn.preds.get(s, ()) if p in seen]
            new = {s} | (set.intersection(*[dom[p] for p in ps]) if ps else set())
            if new != dom[s]:
                dom[s], changed = new, True
    return dom


def for_func(fn):
    """-> {'switches', 'branch': {addr: (switch, counter values taken)}, 'notes': {block start: [(switch, values)]}} (cached on fn)"""
    got = getattr(fn, '_qswitch', None)
    if got is not None:
        return got
    sws = decode(fn.insns, fn.labels)
    info = {'switches': sws, 'branch': {}, 'notes': {}}
    if sws and fn.blocks:
        dom = dominators(fn)
        for sw in sws:
            for r in sw['rows']:
                if r['mn'] and r['mn'].startswith('bd'):        # a counter branch: its condition is printed as the values that take it
                    info['branch'].setdefault(r['via'], (sw, set()))[1].add(r['value'])
            own = {b.start for b in (block_at(fn, a) for a in sw['addrs']) if b is not None}
            for t, vals in by_target(sw).items():
                if t not in fn.by_start or not all(p in own for p, _k in fn.preds.get(t, ())) or not fn.preds.get(t):
                    continue
                for s, ds in dom.items():
                    if t in ds:
                        info['notes'].setdefault(s, []).append((sw, vals))
    fn._qswitch = info
    return info


def listed(sw):
    return [r['value'] for r in sw['rows']]


def name_of(fn, sw, ctr=None):
    """(name, off) of the switch value as the decomp holds it: the counter at the chain (ctr given = the state's), the guard register for a jump table"""
    if sw['kind'] == 'counter':
        if ctr is None:
            b = block_at(fn, sw['first'])
            ctr = b.exit.ctr if b is not None and b.exit is not None else None
        return sel_name(ctr)
    if sw['guard'] is None or sw['reg'] is None:
        return None
    b = block_at(fn, sw['guard'])
    return sel_name(b.exit.get(sw['reg'])) if b is not None and b.exit is not None else None


def decomp_cond(c, ins, cur):
    """qdecomp.do_cond hook: (text, negation, struct) of a counter branch as its case values; `cur` (the raw text) when not a decoded chain"""
    info = for_func(c.fn)
    hit = info['branch'].get(ins.addr)
    if hit is None:
        return cur
    sw, vals = hit
    nm = name_of(c.fn, sw, c.st.ctr)
    t = set_text(nm[0], nm[1], vals, listed(sw)) if nm else None
    return (t[0], t[1], None) if t else cur


def block_notes(fn, start, pad):
    """qdecomp.render_func hook: the `; [case] ...` line under the header of a block only one case reaches"""
    info = getattr(fn, '_qswitch', None)
    if info is None:
        info = for_func(fn)
    out = []
    for sw, vals in info['notes'].get(start, ()):
        nm = name_of(fn, sw)
        t = set_text(nm[0], nm[1], vals, listed(sw)) if nm else None
        if t:
            out.append(f'{pad}  ; [case] {t[0]}  ({where(fn, sw)})')
    return out


def with_case(lines, i, when, paths=True):
    """qbranches.parse hook: the row at line i of a decomp listing, in a block with a `; [case] C` note -> `(C) && when`"""
    if not paths:
        return when
    case = None
    for j in range(i, -1, -1):
        if HEADER.match(lines[j]):
            for k in range(j + 1, i + 1):
                m = CASENOTE.match(lines[k])
                if m:
                    case = m.group(1) if case is None else case + ') && (' + m.group(1)
            break
    if case is None:
        return when
    return f'({case})' + (f' && {when}' if when else '')


# ---------------------------------------------------------------- the verb (`q switch FUNC`, called from qgx.switch_main)
def func_of(con, addr):
    f = con.execute('SELECT * FROM funcs WHERE addr = ?', (addr,)).fetchone()
    if f is None or not f['file']:
        return None
    insns, labels, _a, _b = qdecomp.read_listing(os.path.join(qdecomp.GEN, f['file']), f['line'], f['name'], addr)
    if not insns:
        return None
    import qtables
    fn = qdecomp.Func(f['name'], addr, insns, labels, lambda a: qdecomp._lookup(con, a), qtables.image())
    qdecomp.analyse(fn)
    return fn


def for_addr(con, addr):
    """-> the counter switches of the function at addr, each with its rows' effects and names (for printing / json)"""
    fn = func_of(con, addr)
    if fn is None:
        return []
    import qtables
    try:
        dbi = qdecomp.db_index()
    except Exception:  # noqa: BLE001 - names are a convenience
        dbi = {}

    def disp(x):
        e = dbi.get(x)
        return f'sub_{x:08X}' + (f' ({e["name"]})' if e and e.get('name') else '')
    ctx = qtables.Ctx(fn.insns, fn.labels, qtables.image(), lambda x: qdecomp._lookup(con, x), disp)
    out = []
    for sw in for_func(fn)['switches']:
        if sw['kind'] != 'counter':
            continue
        nm = name_of(fn, sw) or (sw['reg'], 0)
        out.append(dict(sw, name=nm[0], off=nm[1], at=sw['mtctr'] - addr, effects={r['target']: ctx.entry_effect(r['target']) for r in sw['rows']},
                        default_effect=ctx.entry_effect(sw['default']) if sw.get('default') is not None else ''))
    return out


def _lab(sw, v):
    return 'other' if v is OTHER else str(v + sw['off'])


def print_counter(func, addr, sws, out=print):
    if not sws:
        out(f'{func}: no counter-chain switch (no `mtctr` + bdzf / bdz / bdnz run)')
        return
    for k, sw in enumerate(sws):
        kinds = {}
        for m in sw['kinds']:
            kinds[m] = kinds.get(m, 0) + 1
        bias = f' (= the counter + {sw["off"]})' if sw['off'] else ''
        guard = '; no bound guard read in front: `other` = an unlisted value that reaches the chain'
        if sw['bound'] is not None:
            guard = f'; guard +{sw["guard"] - addr:X}: counter <=u {sw["bound"]}, else ' + \
                (f'-> @{sw["default"]:08X}' if sw.get('default') is not None else 'returns')
        out(f'{func} counter switch #{k} at +{sw["at"]:X} (mtctr {sw["reg"]}): {" + ".join(f"{n} {m}" for m, n in kinds.items())}, '
            f'case value {sw["name"]}{bias}{guard}')
        for r in sw['rows']:
            via = 'falls through' if r['via'] is None else f'{r["mn"]} +{r["via"] - addr:X}'
            out(f'  {_lab(sw, r["value"]):>8} -> @{r["target"]:08X} +{r["target"] - addr:<5X} {via:<16} {sw["effects"].get(r["target"], "")}'.rstrip())
        if sw['bound'] is not None and sw.get('default'):
            out(f'  {"default":>8} -> @{sw["default"]:08X} +{sw["default"] - addr:<5X} {"guard":<16} {sw["default_effect"]}'.rstrip())


def to_json(sws, addr):
    return [{'at': '+%X' % sw['at'], 'mtctr_reg': sw['reg'], 'value': sw['name'], 'counter_plus': sw['off'], 'bound': sw['bound'],
             'default': '0x%08X' % sw['default'] if sw.get('default') is not None else 'return' if sw.get('default_ret') else None,
             'branches': sw['kinds'],
             'cases': [{'value': _lab(sw, r['value']), 'target': '0x%08X' % r['target'], 'via': '+%X' % (r['via'] - addr) if r['via'] is not None else 'fall-through',
                        'effect': sw['effects'].get(r['target'], '')} for r in sw['rows']]} for sw in sws]
