r"""q cmpswitch FUNC [--json] (S111 QMISS7, R100_B8): a switch the compiler wrote as a COMPARE-AND-BRANCH TREE (no jump table): case value -> target block -> the
constants / calls / stores that block makes.

`q tables` lists jump tables, straight `cmpwi`+`beq` chains on one register, `bdzf` chains and constant-table loads; it does not see a binary-search tree whose
nodes subtract (`addis r11,r11,-6184 ; addic. r11,r11,-3 ; beq`) or compare with `lis`/`ori` constants (`cmpw r11,r10`) and split with `bgt` / `blt`. The converter
factory sub_82CE0598 is one: 40 format words, 34 classes.

How: the selector is the register the function compares most often against a constant (the left register of `cmpwi / cmplwi / cmpw / cmplw`). From its first
compare the walk keeps `selector = W + delta` along each path (delta moves by `addi` / `addis` / `addic[.]` / `subi` / `mr`; any other write to the register
forgets it) and the constants of the other registers (`li` / `lis` / `ori` / `addi`). At a compare of W + delta with the constant K a taken `beq` (a fall
through of `bne`) is the case W = K - delta; the other edge, and both edges of `bgt` / `blt` / `ble` / `bge`, go on. The case block is read straight on (a `b` is
followed, a conditional branch walked past, at most 60 instructions, a `blr` ends it) for: the call targets with their constant r3..r6 (the allocation size and the
callee), the stores of a known constant (`stw r11,0(r31)` with r11 = the vtable address) and the address constants (>= 0x82000000) it builds. Cases with the same
target print as one row; the summary counts the cases, the distinct targets and the distinct stored constants.
Limits: one selector register per function; a selector that is copied into a second register and compared there is followed by `mr` only; a case whose block is
reached by a range test alone (no equality) is not a case value; a compare against a loaded value is not a constant (ignored). The default is the path that ends
without a case. The unit is tools\q\qcmpswitch_selftest.py (a planted tree with a subtract node and a twin each).
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qdecomp  # noqa: E402
import qtables  # noqa: E402
from qtables import M32, num, ops_of, dest, target_of, const_update  # noqa: E402


class CmpSwitchError(Exception):
    pass


CMPS = ('cmpwi', 'cmplwi', 'cmpw', 'cmplw')
MIN_CASES = 4
MAX_STEPS = 40000
BLOCK_MAX = 60
CALL_ARGS = ('r3', 'r4', 'r5', 'r6')


def cmp_parts(ins):
    """(crN, left reg, right operand text) of a compare instruction, or None"""
    if ins.mn not in CMPS:
        return None
    o = ops_of(ins)
    if len(o) == 2:
        o = ['cr0'] + o
    return (o[0], o[1], o[2]) if len(o) == 3 else None


def selector_reg(insns):
    """the register compared most often (as the left operand), with at least MIN_CASES compares; None when there is none"""
    count = {}
    for ins in insns:
        c = cmp_parts(ins)
        if c:
            count[c[1]] = count.get(c[1], 0) + 1
    if not count:
        return None
    best = max(count, key=lambda r: count[r])
    return best if count[best] >= MIN_CASES else None


def cond_of(ins):
    """('eq' | 'ne' | 'lt' | ..., crN) of a conditional branch, else None"""
    mn = ins.mn.rstrip('+-')
    if not mn.startswith('b') or mn in ('b', 'bl', 'blr', 'bctr', 'bctrl') or mn.endswith(('lr', 'ctr')) or mn.startswith(('bdz', 'bdnz')):
        return None
    c = mn[1:]
    if c not in ('eq', 'ne', 'lt', 'gt', 'le', 'ge', 'nl', 'ng'):
        return None
    o = ops_of(ins)
    return c, (o[0] if len(o) == 2 else 'cr0')


class State:
    """sel: {reg: delta} (the register holds W + delta); consts: {reg: value}; crs: {crN: (delta, const) of the last compare of W + delta with const}"""
    __slots__ = ('sel', 'consts', 'crs')

    def __init__(self, sel=None, consts=None, crs=None):
        self.sel, self.consts, self.crs = dict(sel or {}), dict(consts or {}), dict(crs or {})

    def copy(self):
        return State(self.sel, self.consts, self.crs)

    def key(self):
        return tuple(sorted(self.sel.items()))


def step(st, ins, root):
    """apply one non-branch instruction to the state; `root` is the selector register (a first compare of it starts the tracking)"""
    mn, o = ins.mn, ops_of(ins)
    c = cmp_parts(ins)
    if c:
        cr, ra, rb = c
        if ra == root and ra not in st.sel and ra not in st.consts:
            st.sel[ra] = 0
        k = None
        if mn.endswith('i'):
            k = num(rb)
        elif rb in st.consts:
            k = st.consts[rb]
        if ra in st.sel and k is not None:
            st.crs[cr] = (st.sel[ra], k & M32)
        else:
            st.crs.pop(cr, None)
        return
    if mn in ('bl', 'bctrl'):
        for r in ['r0'] + [f'r{i}' for i in range(3, 13)]:
            st.sel.pop(r, None)
        const_update(st.consts, ins, o)
        st.crs.clear()
        return
    d = dest(ins)
    if d is None:
        return
    if mn in ('addi', 'addis', 'addic', 'addic.', 'subi', 'subic', 'subic.', 'subis') and len(o) == 3 and o[1] in st.sel and num(o[2]) is not None:
        k = num(o[2])
        k = k << 16 if mn.endswith('is') else k
        k = -k if mn.startswith('sub') else k
        st.sel[d] = (st.sel[o[1]] + k) & M32
        st.consts.pop(d, None)
        if mn.endswith('.'):
            st.crs['cr0'] = (st.sel[d], 0)
        return
    if mn in ('mr', 'mr.') and len(o) == 2 and o[1] in st.sel:
        st.sel[d] = st.sel[o[1]]
        st.consts.pop(d, None)
        if mn.endswith('.'):
            st.crs['cr0'] = (st.sel[d], 0)
        return
    if mn == 'mr.' and len(o) == 2 and o[1] in st.consts:
        st.crs.pop('cr0', None)
    st.sel.pop(d, None)
    if d == 'cr0' or mn.endswith('.'):
        st.crs.pop('cr0', None)
    const_update(st.consts, ins, o)


def extract(insns):
    """-> {'root': reg, 'cases': [(value, target addr)], 'steps': n, 'truncated': bool} or None (no selector)"""
    root = selector_reg(insns)
    if root is None:
        return None
    pos = {i.addr: k for k, i in enumerate(insns)}
    cases, case_set = [], set()
    seen = set()
    todo = [(0, State())]
    steps = 0
    case_targets = set()
    while todo and steps < MAX_STEPS:
        k, st = todo.pop()
        while 0 <= k < len(insns) and steps < MAX_STEPS:
            vk = (k, st.key())
            if vk in seen:
                break
            seen.add(vk)
            steps += 1
            ins = insns[k]
            mn = ins.mn.rstrip('+-')
            cd = cond_of(ins)
            if cd is not None:
                cond, cr = cd
                t = target_of(ins)
                tk = pos.get(t)
                rec = st.crs.get(cr)
                if cond in ('eq', 'ne') and rec is not None:
                    value = (rec[1] - rec[0]) & M32
                    case_k = tk if cond == 'eq' else k + 1
                    other_k = k + 1 if cond == 'eq' else tk
                    if case_k is not None and (value, insns[case_k].addr) not in case_set and value not in {c[0] for c in cases}:
                        case_set.add((value, insns[case_k].addr))
                        cases.append((value, insns[case_k].addr))
                    if case_k is not None:
                        case_targets.add(insns[case_k].addr)
                    if other_k is None:
                        break
                    k = other_k
                    st = st.copy()
                    continue
                if tk is not None:
                    todo.append((tk, st.copy()))
                k += 1
                continue
            if mn == 'b':
                t = target_of(ins)
                tk = pos.get(t)
                if tk is None:
                    break
                k = tk
                continue
            if mn in ('blr', 'bctr'):
                break
            step(st, ins, root)
            k += 1
    cases = [c for c in cases]
    return {'root': root, 'cases': cases, 'steps': steps, 'truncated': bool(todo)}


def block_summary(insns, pos, start, con_has_func=None):
    """what the case block at `start` does on its straight-line walk: {'calls': [(target, {reg: const})], 'stores': [(text, value)], 'addrs': [values >= 0x82000000]}"""
    consts = {}
    calls, stores, addrs = [], [], []
    k, n, seen = pos.get(start), 0, set()
    while k is not None and 0 <= k < len(insns) and n < BLOCK_MAX and k not in seen:
        seen.add(k)
        n += 1
        ins = insns[k]
        mn = ins.mn.rstrip('+-')
        o = ops_of(ins)
        if mn == 'b':
            k = pos.get(target_of(ins))
            continue
        if mn in ('blr', 'bctr'):
            break
        if mn == 'bl':
            calls.append((target_of(ins), {r: consts[r] for r in CALL_ARGS if r in consts}))
        elif mn.startswith('st') and len(o) == 2 and o[0] in consts:
            stores.append((o[1], consts[o[0]]))
        st = State(consts=consts)
        if cond_of(ins) is None:
            const_update(consts, ins, o)
            d = dest(ins)
            if d in consts and consts[d] >= 0x82000000 and consts[d] < 0x84000000 and mn in ('addi', 'ori', 'addis', 'lis') and consts[d] not in addrs:
                if mn != 'lis':
                    addrs.append(consts[d])
        del st
        k += 1
    return {'calls': calls, 'stores': stores, 'addrs': addrs}


def analyse(insns, is_func=None):
    """-> {'root', 'rows': [{'values': [..], 'target', 'calls', 'stores', 'addrs', 'const'}], 'cases', 'targets', 'consts'} or None"""
    ex = extract(insns)
    if ex is None or len(ex['cases']) < MIN_CASES:
        return None
    pos = {i.addr: k for k, i in enumerate(insns)}
    by = {}
    for v, t in ex['cases']:
        by.setdefault(t, []).append(v)
    rows = []
    for t in sorted(by):
        s = block_summary(insns, pos, t)
        stored = [v for _o, v in s['stores'] if 0x82000000 <= v < 0x84000000]
        rows.append({'values': sorted(by[t]), 'target': t, 'calls': s['calls'], 'stores': s['stores'], 'addrs': s['addrs'],
                     'const': stored[0] if stored else (s['addrs'][-1] if s['addrs'] else None)})
    consts = {r['const'] for r in rows if r['const'] is not None}
    return {'root': ex['root'], 'rows': rows, 'cases': len(ex['cases']), 'targets': len(rows), 'consts': len(consts), 'steps': ex['steps'], 'truncated': ex['truncated']}


def hint(insns):
    """a one-line pointer for q tables, or None"""
    ex = extract(insns)
    if ex is None or len(ex['cases']) < MIN_CASES:
        return None
    return (f'{len(ex["cases"])} cases on {ex["root"]} in a compare-and-branch tree (no jump table): `q cmpswitch sub_{insns[0].addr:08X}` lists case value -> target block '
            f'-> the constant / vtable it stores')


def print_result(res, name, addr, disp, flag=lambda a: ''):
    print(f'q cmpswitch {name}  0x{addr:08X}: selector {res["root"]}, {res["cases"]} case values -> {res["targets"]} target blocks -> {res["consts"]} distinct stored constants'
          + ('  (the walk was cut at the step cap)' if res['truncated'] else ''))
    for r in res['rows']:
        vals = ' / '.join(f'0x{v:08X}' for v in r['values'])
        parts = []
        for t, args in r['calls']:
            a = ' '.join(f'{k}={v if v < 1024 else hex(v)}' for k, v in args.items())
            parts.append(f'calls {disp(t) if t else "indirect"}' + (f'({a})' if a else ''))
        for text, v in r['stores']:
            parts.append(f'stores {text} = 0x{v:08X}{flag(v)}')
        if not r['stores'] and r['addrs']:
            parts.append('builds ' + ', '.join(f'0x{v:08X}{flag(v)}' for v in r['addrs']))
        print(f'  {vals:<34} -> 0x{r["target"]:08X}  ' + '; '.join(parts))


def to_json(res, name, addr):
    return {'func': name, 'addr': f'0x{addr:08X}', 'selector': res['root'], 'cases': res['cases'], 'targets': res['targets'], 'stored_constants': res['consts'],
            'rows': [{'values': [f'0x{v:08X}' for v in r['values']], 'target': f'0x{r["target"]:08X}', 'const': r['const'] and f'0x{r["const"]:08X}',
                      'calls': [{'target': t and f'0x{t:08X}', 'args': a} for t, a in r['calls']], 'stores': [{'at': t, 'value': f'0x{v:08X}'} for t, v in r['stores']]}
                     for r in res['rows']]}


def main(argv, con):
    import argparse
    ap = argparse.ArgumentParser(prog='q cmpswitch', description=__doc__.split('\n')[0])
    ap.add_argument('func')
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    import q as qmod
    try:
        addr = qmod.resolve(con, a.func)[0]
    except Exception as ex:  # noqa: BLE001
        if type(ex).__name__ == 'QError':
            raise CmpSwitchError(str(ex))
        raise
    f = con.execute('SELECT * FROM funcs WHERE addr = ?', (addr,)).fetchone()
    if f is None or not f['file']:
        raise CmpSwitchError(f'0x{addr:08X} has no generated body')
    insns, _labels, _a, _b = qdecomp.read_listing(os.path.join(qdecomp.GEN, f['file']), f['line'], f['name'], addr)
    if not insns:
        raise CmpSwitchError(f'{f["name"]}: no instructions parsed')
    res = analyse(insns)
    if res is None:
        raise CmpSwitchError(f'{f["name"]}: no compare-and-branch switch (needs {MIN_CASES}+ equality cases on one register compared with constants)')
    try:
        dbi = qdecomp.db_index()
    except Exception:  # noqa: BLE001
        dbi = {}

    def disp(x):
        e = dbi.get(x)
        return f'sub_{x:08X}' + (f' ({e["name"]})' if e and e.get('name') else '')

    def flag(v):
        return ' (vtable)' if con.execute('SELECT 1 FROM funcs WHERE addr = ?', (qmod_word(v),)).fetchone() else ''

    def qmod_word(v):
        w = qtables.image().word(v)
        return w if w is not None else -1
    if a.json:
        print(json.dumps(to_json(res, f['name'], addr), indent=1))
    else:
        print_result(res, f['name'], addr, disp, flag)
    return 0
