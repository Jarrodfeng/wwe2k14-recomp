"""q cmpchain FUNC [--json]   (S111 STRXREF): a factory that compares a name against string constants and builds one object per match.

The shape (read from the generated listing, qdecomp.read_listing): `lis`/`addi r4,<string>` ; `bl COMPARE` ; `cmpwi crN,r3,0` ; `bne|beq crN,T`. The
callee repeated most often in that shape is COMPARE. A `bne T` leaves the match on the fall-through, a `beq T` on T. Per compare one row:
  string   the text at the address r4 holds at the call (constants folded along the path where no name matched, with the stack words known there)
  new      the allocation: the first call of the match path when its r3 is a constant (the size), and the callee most such paths share
  ctor     the call after it, with the constant arguments r4..r10 (a stack address `addi rN,r1,K` prints as the stack words at K, `?` unknown)
  note     dead / repeat: the same string text compared earlier. DEAD when no path from the earlier match (both edges of every branch, loops
           included) reaches a compare from which the no-match flow comes back to this row, so this row can never be reached with a match;
           `repeat` when one does (a later match overwrites); `repeat?` when the search stopped before it ended (REACH_MAX instructions)
The row's calls (size, ctor) are read along the match path's first line: `b` inside the function followed, conditional branches fallen through, up
to the next compare. A row whose path has no allocation is a `guard` (no constructor). Environment: forward dataflow over the function iterated to
a fixed point (back edges joined), joins keep only the registers / stack words both sides agree on (a word copied from a global on one side is
`?`); a call forgets the stack words at and above any stack address it is handed (the callee may write them).
The unit is tools\\q\\qcmpchain_selftest.py (a planted factory and a twin each). `q tables` points here when it finds this shape and no jump table.
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qdecomp  # noqa: E402
import qtables  # noqa: E402
from qtables import M32, num, ops_of, dest, target_of, is_cond_branch, const_update  # noqa: E402


class CmpChainError(Exception):
    pass


STK_RE = re.compile(r'^(-?\d+)\((r\d+)\)$')
ARG_REGS = [f'r{i}' for i in range(4, 11)]
MAX_PATH = 120
REACH_MAX = 20000       # instructions visited by one match path's reachability search before it gives up (`repeat?`)
MAX_PASSES = 200        # dataflow passes before it reports no fixed point
MIN_COMPARES = 3


class Env:
    """constants by register, stack addresses by register (offset from r1), stack words by offset"""
    __slots__ = ('regs', 'addr', 'mem')

    def __init__(self, regs=None, addr=None, mem=None):
        self.regs, self.addr, self.mem = dict(regs or {}), dict(addr or {}), dict(mem or {})

    def copy(self):
        return Env(self.regs, self.addr, self.mem)

    def meet(self, o):
        """keep what both agree on; True when something was dropped"""
        n = len(self.regs) + len(self.addr) + len(self.mem)
        self.regs = {k: v for k, v in self.regs.items() if o.regs.get(k) == v}
        self.addr = {k: v for k, v in self.addr.items() if o.addr.get(k) == v}
        self.mem = {k: v for k, v in self.mem.items() if o.mem.get(k) == v}
        return len(self.regs) + len(self.addr) + len(self.mem) != n

    def step(self, ins):
        mn, ops = ins.mn, ops_of(ins)
        if mn in ('bl', 'bctrl'):
            handed = [self.addr[r] for r in ARG_REGS + ['r3'] if r in self.addr]
            if handed:                                     # the callee may write the struct it is handed (and beyond)
                lo = min(handed)
                self.mem = {k: v for k, v in self.mem.items() if k + 4 <= lo}
            for r in ['r0'] + [f'r{i}' for i in range(3, 13)]:
                self.addr.pop(r, None)
            const_update(self.regs, ins, ops)
            return
        if mn.startswith('st') and len(ops) == 2:
            m = STK_RE.match(ops[1])
            if m:
                base = self.addr_of(m.group(2))
                if base is not None:
                    off = base + int(m.group(1))
                    for k in range(off - 3, off + 4):      # any store touching the word
                        if k != off and k in self.mem and mn != 'stw':
                            self.mem.pop(k, None)
                    if mn == 'stw' and ops[0] in self.regs:
                        self.mem[off] = self.regs[ops[0]]
                    else:
                        self.mem.pop(off, None)
            return
        d = dest(ins)
        if d is None:
            return
        if mn == 'addi' and len(ops) == 3 and num(ops[2]) is not None and self.addr_of(ops[1]) is not None:
            self.addr[d] = self.addr_of(ops[1]) + num(ops[2])
            self.regs.pop(d, None)
            return
        if mn == 'mr' and len(ops) == 2 and ops[1] in self.addr:
            self.addr[d] = self.addr[ops[1]]
            self.regs.pop(d, None)
            return
        self.addr.pop(d, None)
        const_update(self.regs, ins, ops)

    def addr_of(self, reg):
        return 0 if reg == 'r1' else self.addr.get(reg)

    def arg(self, reg, words):
        if reg in self.regs:
            return self.regs[reg]
        if reg in self.addr:
            off = self.addr[reg]
            return {'stack': off, 'words': [self.mem.get(off + 4 * i) for i in range(words)]}
        return None


def cstring(image, a):
    d = getattr(image, 'data', None)
    base = getattr(image, 'base', qdecomp.IMAGE_BASE)
    if d is None or a is None or a < base or a >= base + len(d):
        return None
    o = a - base
    e = bytes(d[o:o + 200]).find(b'\0')
    raw = bytes(d[o:o + (e if e >= 0 else 200)])
    if not raw or any(b < 0x20 or b >= 0x7F for b in raw):
        return None
    return raw.decode('ascii')


def find_compares(insns):
    """[(call idx, branch idx, cond 'bne'|'beq', target, callee)] for `bl F; cmpwi crN,r3,0; bne|beq crN,T`"""
    out = []
    for k in range(len(insns) - 2):
        c, cmp_, b = insns[k], insns[k + 1], insns[k + 2]
        if c.mn != 'bl' or cmp_.mn not in qtables.CMP_IMM:
            continue
        co = ops_of(cmp_)
        cr, reg, kk = (co if len(co) == 3 else ['cr0'] + co) if len(co) in (2, 3) else (None, None, None)
        mn = b.mn.rstrip('+-')
        if reg != 'r3' or num(kk) != 0 or mn not in ('bne', 'beq') or target_of(b) is None:
            continue
        bo = ops_of(b)
        if (bo[0] if len(bo) == 2 else 'cr0') != cr:
            continue
        out.append((k, k + 2, mn, target_of(b), target_of(c)))
    return out


def shape(insns):
    """(callee, [compares]) of the most repeated compare callee when it repeats at least MIN_COMPARES times, else None"""
    cmps = find_compares(insns)
    count = {}
    for c in cmps:
        count[c[4]] = count.get(c[4], 0) + 1
    if not count:
        return None
    best = max(count, key=lambda x: count[x])
    if count[best] < MIN_COMPARES:
        return None
    return best, [c for c in cmps if c[4] == best]


def hint(insns, image=None):
    """a one-line pointer for q tables, or None"""
    s = shape(insns)
    if not s:
        return None
    return (f'{len(s[1])} compares of one callee sub_{s[0]:08X}, each `cmpwi r3,0` + a branch: a name -> constructor factory; '
            f'`q cmpchain sub_{insns[0].addr:08X}` lists string -> constructor -> constant args')


def succs(insns, pos, k, cmp_by_branch, through=()):
    """the no-match flow successors of instruction k (a compare's match edge is not a flow edge, except through a guard)"""
    ins = insns[k]
    mn = ins.mn.rstrip('+-')
    t = target_of(ins)
    if k in cmp_by_branch and k not in through:
        cond = cmp_by_branch[k]
        return [pos[t]] if cond == 'bne' and t in pos else [k + 1] if cond == 'beq' else []
    if mn == 'b':
        return [pos[t]] if t in pos else []
    if mn in ('blr', 'bctr'):
        return []
    if is_cond_branch(mn):
        return [k + 1] + ([pos[t]] if t in pos else [])
    return [k + 1]


def dataflow(insns, cmp_by_branch, cmp_calls, through=()):
    """-> (env at each compare's call (before it), env after it, backedges, passes or None when no fixed point); the unmatched path only"""
    pos = {i.addr: k for k, i in enumerate(insns)}
    n = len(insns)
    ins_env = [None] * n
    ins_env[0] = Env()
    before, after, back = {}, {}, 0
    for npass in range(1, MAX_PASSES + 1):
        before, after, back, changed = {}, {}, 0, False
        for k in range(n):
            e = ins_env[k]
            if e is None:
                continue
            if k in cmp_calls:
                before[k] = e.copy()
            e = e.copy()
            e.step(insns[k])
            if k in cmp_calls:
                after[k] = e.copy()
            for s in succs(insns, pos, k, cmp_by_branch, through):
                if s >= n:
                    continue
                if s <= k:
                    back += 1
                if ins_env[s] is None:
                    ins_env[s] = e.copy()
                    changed |= s <= k
                elif ins_env[s].meet(e):
                    changed |= s <= k             # a forward edge's change is seen later in this pass; a back edge's needs another
        if not changed:
            return before, after, back, npass
    return before, after, back, None


def reach(insns, pos, start, call_at, cmp_by_branch, through=()):
    """the compares a match path from `start` can reach: ({call index reached}, complete). Every edge of every branch is followed (loops
    included); the search stops at a compare's call (from there the no-match flow decides), at a return or a branch out of the function"""
    hit, seen, todo = set(), set(), [start]
    while todo:
        a = todo.pop()
        if a in seen or a not in pos:
            continue
        k = pos[a]
        if k in call_at and a != start:
            hit.add(k)
            continue
        seen.add(a)
        if len(seen) > REACH_MAX:
            return hit, False
        ins = insns[k]
        mn = ins.mn.rstrip('+-')
        t = target_of(ins)
        if mn == 'b':
            if t in pos:
                todo.append(t)
        elif mn in ('blr', 'bctr'):
            pass
        elif is_cond_branch(mn):
            todo.append(a + 4)
            if t in pos:
                todo.append(t)
        else:
            todo.append(a + 4)                        # a conditional return falls through here too
    return hit, True


def flow_reaches(insns, pos, frm, to, cmp_by_branch, through=()):
    """True when the no-match flow from instruction index `frm` reaches index `to` (back edges included)"""
    seen, todo = set(), [frm]
    while todo:
        k = todo.pop()
        if k == to:
            return True
        if k in seen or k >= len(insns):
            continue
        seen.add(k)
        todo.extend(succs(insns, pos, k, cmp_by_branch, through))
    return False


def walk_match(insns, pos, start, env, stops, words):
    """the match path from `start`: ([(call addr, target, {reg: arg})], leaves) ; leaves = the path ends in a return / tail branch"""
    env = env.copy()
    calls, seen = [], set()
    a = start
    for _ in range(MAX_PATH):
        if a in seen or a not in pos:
            return calls, True
        if a in stops and a != start:
            return calls, False
        seen.add(a)
        ins = insns[pos[a]]
        mn = ins.mn.rstrip('+-')
        if mn == 'bl':
            calls.append((a, target_of(ins), {r: env.arg(r, 4) for r in ['r3'] + ARG_REGS}))
        elif mn == 'bctrl':
            calls.append((a, None, {r: env.arg(r, 4) for r in ['r3'] + ARG_REGS}))
        elif mn == 'b':
            t = target_of(ins)
            if t not in pos:
                return calls, True
            a = t
            continue
        elif mn in ('blr', 'bctr'):
            return calls, True
        env.step(ins)
        a += 4
    return calls, True


def analyse(insns, image, words=4):
    """-> the rows, or None. Pass 1 flows only along each compare's no-match edge; a compare whose match path builds nothing and flows on is a GUARD
    (the later compares are reached only when it matches), so pass 2 lets the flow pass through the guards' match edge too."""
    res = _analyse(insns, image, words, set())
    if res is None:
        return None
    guards = {r['br'] for r in res['rows'] if r['kind'] == 'guard' and not r['leaves']}
    return _analyse(insns, image, words, guards) if guards else res


def _analyse(insns, image, words, through):
    s = shape(insns)
    if not s:
        return None
    callee, cmps = s
    pos = {i.addr: k for k, i in enumerate(insns)}
    cmp_by_branch = {c[1]: c[2] for c in cmps}
    cmp_calls = {c[0] for c in cmps}
    before, after, back, passes = dataflow(insns, cmp_by_branch, cmp_calls, through)
    cont = set()
    for k, br, cond, t, _c in cmps:
        cont.add(t if cond == 'bne' else insns[br].addr + 4)
    stops = cont | {insns[k].addr for k in cmp_calls}
    rows = []
    for k, br, cond, t, _c in cmps:
        env = before.get(k)
        reached = env is not None
        env = env or Env()
        sval = env.regs.get('r4')
        text = cstring(image, sval)
        start = insns[br].addr + 4 if cond == 'bne' else t
        calls, _walk_end = walk_match(insns, pos, start, after.get(k) or Env(), stops, words)
        hit, complete = reach(insns, pos, start, cmp_calls, cmp_by_branch, through)
        rows.append({'at': insns[k].addr, 'k': k, 'string_addr': sval, 'text': text, 'calls': calls, 'leaves': complete and not hit, 'hit': hit,
                     'complete': complete, 'reached': reached, 'cond': cond, 'br': br, 'match_at': start})
    # the allocator: the first call of a match path whose r3 is constant, shared by most paths
    cand = {}
    for r in rows:
        if r['calls'] and isinstance(r['calls'][0][2].get('r3'), int):
            cand[r['calls'][0][1]] = cand.get(r['calls'][0][1], 0) + 1
    alloc = max(cand, key=lambda x: cand[x]) if cand else None
    seen_text = {}
    for i, r in enumerate(rows, 1):
        r['n'] = i
        r['size'] = r['ctor'] = r['args'] = None
        c = r['calls']
        if c and alloc is not None and c[0][1] == alloc:
            r['size'] = c[0][2]['r3']
            if len(c) > 1:
                r['ctor'] = c[1][1]
                r['args'] = {k: v for k, v in c[1][2].items() if k != 'r3' and v is not None}
        r['kind'] = 'ctor' if r['ctor'] is not None else 'guard'
        key = r['text'] if r['text'] is not None else r['string_addr']
        r['note'] = ''
        if key is not None and key in seen_text:
            j = seen_text[key]
            prev = rows[j - 1]
            back_here = any(flow_reaches(insns, pos, h, r['k'], cmp_by_branch, through) for h in prev['hit'])
            r['dead'] = prev['complete'] and not back_here
            if r['dead']:
                r['note'] = (f'DEAD: repeat of #{j}, whose match path leaves the function' if prev['leaves'] else
                             f'DEAD: repeat of #{j}, whose match path only reaches compares past this one')
            elif back_here:
                r['note'] = f'repeat of #{j} (its path flows on to the next compare)'
            else:
                r['note'] = f'repeat? of #{j} (its match path was not followed to its end: {REACH_MAX} instructions)'
        else:
            seen_text[key] = i
            r['dead'] = False
    return {'compare': callee, 'alloc': alloc, 'rows': rows, 'backedges': back, 'passes': passes}


def argtext(v):
    if isinstance(v, dict):
        return f'&sp+{v["stack"]}{{' + ','.join('?' if w is None else str(w) for w in v['words']) + '}'
    return str(v) if v < 1024 else f'{v} (0x{v:X})'


def summary(res):
    rows = res['rows']
    ctors = [r for r in rows if r['kind'] == 'ctor']
    names = {r['text'] if r['text'] is not None else r['string_addr'] for r in ctors}
    live = [r for r in ctors if not r['dead']]
    return {'compares': len(rows), 'distinct_names': len(names), 'dead': sum(1 for r in rows if r['dead']), 'guards': sum(1 for r in rows if r['kind'] == 'guard'),
            'distinct_ctors': len({r['ctor'] for r in live}), 'rows_with_ctor': len(ctors),
            'distinct_builds': len({(r['ctor'], json.dumps(r['args'], sort_keys=True)) for r in live})}


def print_result(res, name, addr, disp, out=print):
    sm = summary(res)
    out(f'q cmpchain {name}  0x{addr:08X}: compare = {disp(res["compare"])}, alloc = {disp(res["alloc"]) if res["alloc"] else "none found"}')
    out(f'  {sm["compares"]} compares, {sm["distinct_names"]} distinct names with a constructor ({sm["dead"]} dead repeat, {sm["guards"]} guard without constructor), '
        f'{sm["distinct_ctors"]} distinct constructors in the live rows ({sm["distinct_builds"]} distinct constructor + constant-args pairs)')
    for r in res['rows']:
        txt = json.dumps(r['text']) if r['text'] is not None else (f'0x{r["string_addr"]:08X}?' if r['string_addr'] else '?')
        if r['kind'] == 'ctor':
            args = ' '.join(f'{k}={argtext(v)}' for k, v in r['args'].items())
            out(f'  #{r["n"]:<2} +0x{r["at"] - addr:03X} {txt:<28} new {r["size"]:<6} ctor {disp(r["ctor"])}  {args}'.rstrip() + (f'   <- {r["note"]}' if r['note'] else ''))
        else:
            cs = ', '.join(disp(c[1]) if c[1] else 'indirect' for c in r['calls']) or 'no call'
            out(f'  #{r["n"]:<2} +0x{r["at"] - addr:03X} {txt:<28} guard: no allocation on the match path (calls {cs}; {"leaves" if r["leaves"] else "flows on"})'
                + (f'   <- {r["note"]}' if r['note'] else ''))
    if res['backedges']:
        out(f'  note: {res["backedges"]} back edges joined by the dataflow ({res["passes"]} passes)' if res.get('passes') else
            f'  WARNING: {res["backedges"]} back edges and no fixed point after {MAX_PASSES} passes: the constants may be stale')


def to_json(res, name, addr):
    def f(v):
        return v if not isinstance(v, int) or v < 1024 else v

    rows = [{'n': r['n'], 'at': f'0x{r["at"]:08X}', 'string': r['text'], 'string_addr': r['string_addr'] and f'0x{r["string_addr"]:08X}', 'kind': r['kind'],
             'new_size': r['size'], 'ctor': r['ctor'] and f'0x{r["ctor"]:08X}', 'args': {k: f(v) for k, v in (r['args'] or {}).items()},
             'dead': r['dead'], 'note': r['note'], 'match_path_leaves': r['leaves']} for r in res['rows']]
    return {'func': name, 'addr': f'0x{addr:08X}', 'compare': f'0x{res["compare"]:08X}', 'alloc': res['alloc'] and f'0x{res["alloc"]:08X}',
            'summary': summary(res), 'rows': rows}


def main(argv, con):
    import argparse
    ap = argparse.ArgumentParser(prog='q cmpchain', description=__doc__.split('\n')[0])
    ap.add_argument('func')
    ap.add_argument('--words', type=int, default=4, help='stack words printed for a struct argument (default 4)')
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    import q as qmod
    try:
        addr = qmod.resolve(con, a.func)[0]
    except Exception as ex:  # noqa: BLE001
        if type(ex).__name__ == 'QError':
            raise CmpChainError(str(ex))
        raise
    f = con.execute('SELECT * FROM funcs WHERE addr = ?', (addr,)).fetchone()
    if f is None or not f['file']:
        raise CmpChainError(f'0x{addr:08X} has no generated body')
    insns, _labels, _a, _b = qdecomp.read_listing(os.path.join(qdecomp.GEN, f['file']), f['line'], f['name'], addr)
    if not insns:
        raise CmpChainError(f'{f["name"]}: no instructions parsed')
    res = analyse(insns, qtables.image(), a.words)
    if res is None:
        raise CmpChainError(f'{f["name"]}: no name-compare chain (needs {MIN_COMPARES}+ `bl F; cmpwi crN,r3,0; bne|beq` with one callee F)')
    try:
        dbi = qdecomp.db_index()
    except Exception:  # noqa: BLE001
        dbi = {}

    def disp(x):
        e = dbi.get(x)
        return f'sub_{x:08X}' + (f' ({e["name"]})' if e and e.get('name') else '')
    if a.json:
        print(json.dumps(to_json(res, f['name'], addr), indent=1))
    else:
        print_result(res, f['name'], addr, disp)
    return 0
