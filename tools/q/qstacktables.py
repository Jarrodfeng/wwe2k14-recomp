"""q stacktables FUNC [--base N --stride S] [--split HEAD,SUB] [--json]   (S114 PARTGRID): the tables a function builds ON ITS STACK, as rows.

A table builder writes its rows word by word into its own frame (`li rX,K` or a loaded word, then `stw rX,N(r1)`, or `std` through a register
that holds r1 + B) and then picks a row with an index register; `q tables` reads tables in the image and cannot see these. This verb:
  1. walks the function in address order with a small register model: constants (li / lis / ori / addi / mr / rotlwi 0), stack addresses
     (`addi rD,r1,N` = sp+N, `addi rD,rD,K` on one, and the update forms `stwu` / `lwzu` ... that step their base), the entry arguments
     (in_r3 .. in_r10, through `mr`) and the words loaded through
     them (`lwz rD,K(rB)` = [in_r3+K]); a `bl` forgets r0 / r3..r12 (r3 = ret@ADDR), except the prologue's `mflr r12` + `bl __savegprlr_N`.
     At a branch target the state is the one saved at the branches into it (and the fall-through when the instruction before it can fall
     through); registers that disagree are forgotten, so a value set in one arm never leaks into the other. A loop head (a target of a
     backward branch) forgets every register its body writes, except a stack pointer the body only steps (it keeps the table base);
  2. records every store into the frame (stw / sth / stb / std; `std` of a constant 0 = two zero words) with its value; ALL stores of an
     offset are kept, and a table word is the LAST store before the table's read (address order): a default stored first and then
     replaced reads as the replacement, a store after the read (the frame reused) is not the table's. A word stored with two values
     before the read is named under its table ("stored more than once": two branch arms can do that too);
  3. finds the tables: a stack base `addi rB,r1,N` that is then stepped by a constant (`addi rB,rB,S` in a loop: stride S; the row counter =
     the register of the compare that sets the loop's back branch, when the loop adds 1 to it, and its bound when that compare is
     `cmplwi / cmpwi rC,K` (a count-down loop, `addic.` / `bdnz`, names no counter); the word the loop loads through the pointer, called
     the row's KEY only when the loop compares it), or indexed (`mulli rI,rJ,S`, or `slwi` / `rlwinm rI,rJ,K,0,31-K` / `rotlwi rI,rJ,K` =
     stride 2^K (a rotate is that multiply for an index below 2^(32-K): a byte or halfword index), then `add` with sp+N: index rJ, with the
     value it holds when known), or passed as the source of a copy (`bl` with r4 = sp+N and r5 = a constant size: one row);
  4. prints each table as rows of words (a constant, `[in_r3+404]` for a word loaded from an argument, `?` for an unknown register, `-` for
     a word no store wrote); --split HEAD,SUB prints each row as its HEAD header bytes then SUB-byte entries (a record with an array in it).
A table's rows are the words stored before the instruction that reads it (the load through the computed address, the call, the loop),
from its base while a row holds a word that is not unknown. --base N --stride S forces one table (no detection). The stores outside every
table are counted at the end.
Limits: straight code (a store inside a loop is recorded once, with its first value); a register set in a called function is unknown; an
indexed load's own offset (`lwz rD,-4(rT)`: a 1-based index) is not applied to the row numbers.
The unit is tools\\q\\qstacktables_selftest.py (planted listings: a keyed loop table, an indexed table, a shifted index, a copied single row,
the arm twin; and the real re-finds: sub_82A5A348, 11 rows of 212 bytes at sp+304 keyed by word +0 plus the one-row table at sp+80; and
sub_82A52768's six-word table at sp+160 picked by [in_r3+496]).
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qdecomp  # noqa: E402

M32 = 0xFFFFFFFF
SP = 'r1'
SP_VAL = ('sp', 0)
VOLATILE = ['r0'] + [f'r{i}' for i in range(3, 13)]
STORE_W = {'stw': 4, 'sth': 2, 'stb': 1, 'std': 8, 'stwu': 4, 'sthu': 2, 'stbu': 1, 'stdu': 8}
UPDATE_FORMS = ('stwu', 'sthu', 'stbu', 'stdu', 'lwzu', 'lhzu', 'lbzu', 'lhau')   # they step their base register by the offset
UNCOND_END = ('b', 'blr', 'bctr')
MEM_RE = re.compile(r'^(-?(?:0x)?[0-9A-Fa-f]+)\((r\d+)\)$')
COND_RE = re.compile(r'^b(eq|ne|lt|gt|le|ge|nl|ng|so|ns|un|nu)$')


class StackTablesError(Exception):
    pass


def num(s):
    try:
        return int(s, 0)
    except (ValueError, TypeError):
        return None


def sval(v):
    """a word's text: a constant (signed when it reads as a small negative), a stack address, a symbol, or '?'"""
    if v is None:
        return '?'
    if v[0] == 'k':
        x = v[1] & M32
        return str(x - (1 << 32)) if x >= 0xFFFF0000 else str(x) if x < 0x10000 else f'0x{x:X}'
    if v[0] == 'sp':
        return f'sp+{v[1]}'
    return v[1]


def mem(op):
    m = MEM_RE.match(op.strip())
    return (num(m.group(1)), m.group(2)) if m else (None, None)


def ops(ins):
    return qdecomp.split_ops(ins.ops)


def base_mn(ins):
    return ins.mn.rstrip('+-.')


def target(ins):
    o = ops(ins)
    return int(o[-1], 16) if o and o[-1].startswith('0x') else None


def is_cond(ins):
    m = base_mn(ins)
    return bool(COND_RE.match(m)) or m.startswith(('bdz', 'bdnz'))


def shift_of(mn, o):
    """`slwi rD,rS,K` / `rlwinm rD,rS,K,0,31-K` -> K (a multiply by 2^K), else None"""
    if mn == 'slwi' and len(o) == 3 and num(o[2]) is not None:
        return num(o[2])
    if mn == 'rlwinm' and len(o) == 5 and all(num(x) is not None for x in o[2:]):
        k, mb, me = num(o[2]), num(o[3]), num(o[4])
        return k if 0 < k < 16 and mb == 0 and me == 31 - k else None
    if mn == 'rotlwi' and len(o) == 3 and num(o[2]) is not None and 0 < num(o[2]) < 16:
        return num(o[2])                       # the compiler's x4 of a zero-extended byte / halfword index (module docstring 3)
    return None


def merge(states):
    """the registers every incoming state agrees on"""
    states = [s for s in states if s is not None]
    if not states:
        return {}
    out = dict(states[0])
    for s in states[1:]:
        for r in list(out):
            if s.get(r) != out[r]:
                del out[r]
    return out


def step(regs, ins):
    """the register model after `ins` (module docstring 1)"""
    mn, o = base_mn(ins), ops(ins)
    if mn in ('bl', 'bctrl', 'blrl'):
        for r in VOLATILE:
            regs.pop(r, None)
        regs['r3'] = ('sym', f'ret@{ins.addr:08X}')
        return
    if mn in UPDATE_FORMS and len(o) == 2:     # `stwu rS,D(rB)` / `lwzu rD,D(rB)`: rB = rB + D (r1's own frame push is not tracked)
        off, b = mem(o[1])
        base = regs.get(b)
        if b and b != SP:
            if off is not None and base and base[0] == 'sp':
                regs[b] = ('sp', base[1] + off)
            else:
                regs.pop(b, None)
        if mn.startswith('l'):
            regs.pop(o[0], None)
        return
    if not o or not re.match(r'^r\d+$', o[0]) or mn.startswith(('st', 'cmp', 'b', 'mt', 'dcb', 'tw')):
        return
    d, v = o[0], None
    if mn == 'li' and len(o) == 2 and num(o[1]) is not None:
        v = ('k', num(o[1]) & M32)
    elif mn == 'lis' and len(o) == 2 and num(o[1]) is not None:
        v = ('k', (num(o[1]) << 16) & M32)
    elif mn in ('addi', 'addis', 'ori', 'oris') and len(o) == 3 and num(o[2]) is not None:
        k = num(o[2]) << (16 if mn.endswith('is') else 0)
        s = SP_VAL if o[1] == SP else regs.get(o[1])
        if s and s[0] == 'k':
            v = ('k', ((s[1] | (k & M32)) if mn.startswith('or') else (s[1] + k)) & M32)
        elif s and s[0] == 'sp' and mn == 'addi':
            v = ('sp', s[1] + k)
    elif mn == 'mr' and len(o) == 2:
        v = SP_VAL if o[1] == SP else regs.get(o[1])
    elif mn == 'rotlwi' and len(o) == 3 and num(o[2]) == 0:
        v = regs.get(o[1])
    elif mn in ('lwz', 'lhz', 'lbz', 'lha') and len(o) == 2:
        off, b = mem(o[1])
        base = regs.get(b)
        if off is not None and base and base[0] == 'sym':
            v = ('sym', f'[{base[1]}{off:+d}]')
    if v is None:
        regs.pop(d, None)
    else:
        regs[d] = v


def writes_of(ins):
    """the registers `ins` writes (its destination; a call: the volatile ones)"""
    mn, o = base_mn(ins), ops(ins)
    if mn in ('bl', 'bctrl', 'blrl'):
        return set(VOLATILE)
    if mn in UPDATE_FORMS and len(o) == 2:
        b = mem(o[1])[1]
        return ({b} if b else set()) | ({o[0]} if mn.startswith('l') else set())
    if not o or not re.match(r'^r\d+$', o[0]) or mn.startswith(('st', 'cmp', 'b', 'mt', 'dcb', 'tw')):
        return set()
    return {o[0]}


def stepped_reg(ins):
    """the register `ins` only steps by a constant (`addi rB,rB,K`, or an update form's base), else None"""
    mn, o = base_mn(ins), ops(ins)
    if mn == 'addi' and len(o) == 3 and o[0] == o[1] and num(o[2]) is not None:
        return o[0]
    if mn in UPDATE_FORMS and len(o) == 2:
        return mem(o[1])[1]
    return None


def first_load(insns, after, reg, reach=64):
    """the address of the first instruction after `after` that reads memory through `reg` (`lwz rD,K(reg)`, a call taking it in r3..r10
    counts too), within `reach` instructions; `after` itself when none"""
    k = next((i for i, x in enumerate(insns) if x.addr == after), None)
    for x in insns[k + 1:k + 1 + reach] if k is not None else []:
        o = ops(x)
        if base_mn(x).startswith('l') and len(o) == 2 and mem(o[1])[1] == reg:
            return x.addr
        if base_mn(x) == 'bl' or reg in writes_of(x):
            return x.addr
    return after


def is_savegpr(ins, prev):
    """the prologue's `mflr r12` + `bl __savegprlr_N`: it saves registers and sets none"""
    return base_mn(ins) == 'bl' and prev is not None and base_mn(prev) == 'mflr' and ops(prev)[:1] == ['r12']


def walk(insns):
    """-> what the frame holds and how the function addresses it (module docstring 1-3)"""
    regs = {f'r{i}': ('sym', f'in_r{i}') for i in range(3, 11)}
    saved = {}
    stores = {}            # sp offset -> [[value text, width, insn addr], ...]: every store, in address order
    bases, steps, muls, uses, adds, loads = [], [], [], [], [], []
    targets, loop_writes = set(), {}
    for ins in insns:
        t = target(ins)
        if t is not None and (is_cond(ins) or base_mn(ins) == 'b'):
            targets.add(t)
            if t <= ins.addr:      # a back edge: the loop head forgets what the body writes (its value differs per pass)
                body = loop_writes.setdefault(t, {})
                for x in insns:
                    if t <= x.addr <= ins.addr:
                        st = stepped_reg(x)
                        for r in writes_of(x):
                            body[r] = body.get(r, True) and r == st
    prev = None
    for ins in insns:
        if ins.addr in targets and prev is not None:
            falls = base_mn(prev) not in UNCOND_END
            regs = merge(saved.get(ins.addr, []) + ([regs] if falls else []))
        for r, stepped in loop_writes.get(ins.addr, {}).items():
            if not (stepped and regs.get(r, ('',))[0] == 'sp'):      # a stepped stack pointer keeps its entry value (the base)
                regs.pop(r, None)
        mn, o = base_mn(ins), ops(ins)
        if mn in STORE_W and len(o) == 2:
            off, b = mem(o[1])
            base = SP_VAL if b == SP else regs.get(b)
            if off is not None and base and base[0] == 'sp' and not (mn in UPDATE_FORMS and b == SP):
                a = base[1] + off
                v = regs.get(o[0])
                if mn in ('std', 'stdu'):
                    txt = '0' if v and v[0] == 'k' and v[1] == 0 else '?64'
                    for k in (0, 4):
                        stores.setdefault(a + k, []).append([txt, 4, ins.addr])
                else:
                    stores.setdefault(a, []).append([sval(v), STORE_W[mn], ins.addr])
        if mn == 'addi' and len(o) == 3 and o[1] == SP and num(o[2]) is not None:
            bases.append((ins.addr, o[0], num(o[2])))
        if mn == 'addi' and len(o) == 3 and o[0] == o[1] and num(o[2]) is not None:
            if regs.get(o[0], ('',))[0] == 'sp':
                steps.append((ins.addr, o[0], num(o[2]), regs[o[0]][1]))     # the pointer's value BEFORE this step
            elif num(o[2]) == 1:
                adds.append((ins.addr, o[0]))
        if mn == 'mulli' and len(o) == 3 and num(o[2]) is not None:
            muls.append((ins.addr, o[0], o[1], num(o[2]), 'mulli', sval(regs.get(o[1])) if o[1] in regs else None))
        sh = shift_of(mn, o)
        if sh is not None:
            muls.append((ins.addr, o[0], o[1], 1 << sh, mn, sval(regs.get(o[1])) if o[1] in regs else None))
        if mn == 'add' and len(o) == 3:
            for x, y in ((o[1], o[2]), (o[2], o[1])):
                if regs.get(y, ('',))[0] == 'sp':
                    uses.append(('add', ins.addr, x, regs[y][1], first_load(insns, ins.addr, o[0])))
        if mn in ('lwz', 'lhz', 'lbz') and len(o) == 2:
            off, b = mem(o[1])
            if off is not None and b != SP and regs.get(b, ('',))[0] == 'sp':
                loads.append((ins.addr, o[0], b, off))
        if mn == 'bl' and regs.get('r4', ('',))[0] == 'sp' and regs.get('r5', ('',))[0] == 'k':
            uses.append(('copy', ins.addr, regs['r4'][1], regs['r5'][1]))
        if (is_cond(ins) or mn == 'b') and target(ins) is not None:
            saved.setdefault(target(ins), []).append(dict(regs))
        if not is_savegpr(ins, prev):
            step(regs, ins)
        prev = ins
    return {'stores': stores, 'bases': bases, 'steps': steps, 'muls': muls, 'uses': uses, 'adds': adds, 'loads': loads}


def cr_field(ins):
    """the condition field a conditional branch tests ('cr0' when it names none); None for a pure count branch (bdnz / bdz)"""
    for x in ops(ins)[:-1]:
        f = re.search(r'cr[0-7]', x)
        if f:
            return f.group(0)
    return None if base_mn(ins) in ('bdnz', 'bdz') else 'cr0'


def find_loop(insns, step_addr, ptr_reg, adds, loads):
    """the loop around a pointer step: its backward branch; the row counter = the register of the compare that sets that branch's
    condition field, when the loop adds 1 to it, with the bound when the compare is against a constant (a count-down loop names none);
    the word the loop loads through the pointer (row_load), and that word as the row's KEY only when the loop compares the loaded register"""
    by = {i.addr: k for k, i in enumerate(insns)}
    k = by.get(step_addr)
    if k is None:
        return None
    for j in range(k, min(k + 8, len(insns))):
        ins = insns[j]
        t = target(ins)
        if is_cond(ins) and t is not None and t <= step_addr:
            lo, hi = t, ins.addr
            body = insns[by.get(lo, k):j + 1]
            ctr, bound, field = None, None, cr_field(ins)
            for x in reversed(body[:-1]) if field else []:
                xo = ops(x)
                if base_mn(x).startswith('cmp') and xo:
                    named = xo[0].startswith('cr')
                    if (xo[0] if named else 'cr0') != field:
                        continue
                    reg = xo[1] if named and len(xo) > 1 else xo[0]
                    if reg != ptr_reg and any(lo <= a <= hi and r == reg for a, r in adds):
                        ctr = reg
                        bound = num(xo[-1]) if base_mn(x) in ('cmplwi', 'cmpwi') else None
                    break
                if field == 'cr0' and x.mn.endswith('.'):     # a record form (`addic.`) sets cr0: a count-down, no +1 counter
                    break
            key, row_load = None, None
            for a, d, b, off in loads:
                if not (lo <= a <= hi and b == ptr_reg):
                    continue
                row_load = off if row_load is None else row_load
                if key is None and any(base_mn(x).startswith('cmp') and d in ops(x)[-2:] for x in body if x.addr > a):
                    key = off
            return {'head': lo, 'back': hi, 'counter': ctr, 'bound': bound, 'key_off': key, 'row_load': row_load}
    return None


def seen_at(stores, off, before):
    """the stores of sp+off a read at `before` can see: those before it in address order (all of them when there is no read point)"""
    return [s for s in stores.get(off, []) if before is None or s[2] < before]


def build(stores, base, stride, rows, before=None):
    """-> (rows of word texts: the last store before the read, '-' = none; the offsets stored with two values before it)"""
    out, twice = [], []
    for r in range(rows):
        words = []
        for w in range(0, stride, 4):
            s = seen_at(stores, base + r * stride + w, before)
            words.append(s[-1][0] if s else '-')
            if len({x[0] for x in s}) > 1:
                twice.append(base + r * stride + w)
        out.append(words)
    return out, twice


def extent_rows(stores, base, stride, before=None, cap=512):
    """rows from base while each row holds a word stored before `before` (the read) and not every one of them is unknown"""
    n = 0
    while n < cap:
        got = [s[-1] for s in (seen_at(stores, o, before) for o in range(base + n * stride, base + (n + 1) * stride, 4)) if s]
        if not got or all(g[0] in ('?', '?64') for g in got):
            break
        n += 1
    return n


def mul_text(m):
    a, d, s, stride, how, val = m
    return f'{how} {d},{s} x{stride} at {a:08X}' + (f' ({s} = {val})' if val and val != '?' else '')


def analyse(insns, base=None, stride=None):
    """-> {'tables': [{base, stride, rows, how, index, key_off, read, words, overwritten}], 'stores': N, 'loose': [sp offsets in no table]}
    (read = the address of the instruction that reads the table: its words are the stores before it; None for a forced table: the last)"""
    w = walk(insns)
    stores = w['stores']
    tables = []
    if base is not None and stride:
        tables.append({'base': base, 'stride': stride, 'rows': extent_rows(stores, base, stride), 'how': 'forced (--base / --stride)',
                       'index': None, 'key_off': None, 'read': None})
    else:
        seen = set()
        for a, reg, inc, b0 in w['steps']:
            if inc <= 0 or b0 in seen or not any(x == b0 for _a, _r, x in w['bases']):
                continue
            lp = find_loop(insns, a, reg, w['adds'], w['loads'])
            read = lp['head'] if lp else a
            n = lp['bound'] if lp and lp['bound'] else extent_rows(stores, b0, inc, read)
            how = f'pointer {reg} = sp+{b0} stepped +{inc} at {a:08X}'
            if lp:
                how += f'; loop {lp["head"]:08X}..{lp["back"]:08X}'
                if lp['counter']:
                    how += f', row = {lp["counter"]} (+1 a pass' + (f', bound {lp["bound"]})' if lp['bound'] is not None else ')')
                if lp['key_off'] is not None:
                    how += f'; the loop compares word +{lp["key_off"]} of each row (its key)'
                elif lp['row_load'] is not None:
                    how += f'; the loop reads word +{lp["row_load"]} of each row (no compare: not a key search)'
            tables.append({'base': b0, 'stride': inc, 'rows': n, 'how': how, 'key_off': lp['key_off'] if lp else None,
                           'index': lp['counter'] if lp else None, 'read': read})
            seen.add(b0)
        for kind, a, x, b, *rest in w['uses']:
            if kind != 'add':
                continue
            read = rest[0] if rest else a
            m = next((m for m in reversed(w['muls']) if m[1] == x and m[0] <= a), None)
            if not m or m[3] < 4:
                continue
            if b not in seen:
                tables.append({'base': b, 'stride': m[3], 'rows': extent_rows(stores, b, m[3], read), 'index': m[2], 'key_off': None,
                               'read': read, 'how': f'indexed: {mul_text(m)} + sp+{b} at {a:08X}'})
                seen.add(b)
            else:
                for t in tables:
                    if t['base'] == b:
                        t['index'] = t['index'] or m[2]
                        t['how'] += f'; picked by {mul_text(m)}'
        for kind, a, b, size, *_rest in w['uses']:
            if kind == 'copy' and b not in seen and size >= 8 and any((b + k) in stores for k in range(0, size, 4)):
                tables.append({'base': b, 'stride': size, 'rows': 1, 'index': None, 'key_off': None, 'read': a,
                               'how': f'one row: copied from sp+{b}, {size} bytes, by the call at {a:08X}'})
                seen.add(b)
    covered = set()
    for t in tables:
        t['words'], t['overwritten'] = build(stores, t['base'], t['stride'], t['rows'], t['read'])
        covered.update(range(t['base'], t['base'] + t['stride'] * t['rows']))
    return {'tables': sorted(tables, key=lambda t: t['base']), 'stores': len(stores), 'loose': sorted(o for o in stores if o not in covered)}


def print_result(name, addr, r, split):
    print(f'{name}  0x{addr:08X}: {r["stores"]} stack words stored, {len(r["tables"])} table(s)')
    for t in r['tables']:
        print(f'table sp+{t["base"]}: {t["rows"]} row(s) x {t["stride"]} bytes  ({t["how"]})')
        for i, words in enumerate(t['words']):
            if split:
                head, sub = split
                rest = words[head // 4:]
                print(f'  row {i:>3}: head ' + ' '.join(words[:head // 4]))
                for e, k in enumerate(range(0, len(rest), sub // 4)):
                    print(f'           +{head + e * sub:<4} [{e}] ' + ' '.join(rest[k:k + sub // 4]))
            else:
                print(f'  row {i:>3}: ' + ' '.join(words))
        if t['overwritten']:
            print(f'  stored with two values before the read (the last shown): ' + ' '.join(f'sp+{o}' for o in t['overwritten']))
    if r['loose']:
        lo = r['loose']
        print(f'stores in no table: {len(lo)} word(s) at sp+{lo[0]}..sp+{lo[-1]} (--base N --stride S reads them as a table)')


def main(argv, con):
    import argparse
    ap = argparse.ArgumentParser(prog='q stacktables', description=__doc__.split('\n')[0])
    ap.add_argument('func')
    ap.add_argument('--base', type=int, default=None, help='force one table at sp+N (with --stride)')
    ap.add_argument('--stride', type=int, default=None, help='the forced table\'s row size in bytes')
    ap.add_argument('--split', default=None, metavar='HEAD,SUB', help='print each row as HEAD header bytes, then SUB-byte entries')
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    if (a.base is None) != (a.stride is None) or (a.stride is not None and a.stride <= 0):
        raise StackTablesError('--base N and --stride S (> 0) go together')
    split = None
    if a.split:
        m = re.fullmatch(r'(\d+),(\d+)', a.split)
        if not m or int(m.group(1)) % 4 or int(m.group(2)) % 4 or not int(m.group(2)):
            raise StackTablesError('--split HEAD,SUB: two byte counts, multiples of 4 (SUB > 0)')
        split = (int(m.group(1)), int(m.group(2)))
    import q as qmod
    try:
        addr = qmod.resolve(con, a.func)[0]
    except Exception as ex:  # noqa: BLE001
        if type(ex).__name__ == 'QError':
            raise StackTablesError(str(ex))
        raise
    f = con.execute('SELECT * FROM funcs WHERE addr = ?', (addr,)).fetchone()
    if f is None or not f['file']:
        raise StackTablesError(f'0x{addr:08X} has no generated body')
    path = os.path.join(qdecomp.GEN, f['file'])
    if not os.path.exists(path):
        raise StackTablesError(f'generated source {path} is missing (generated\\ is local only)')
    insns, _labels, _a, _b = qdecomp.read_listing(path, f['line'], f['name'], addr)
    if not insns:
        raise StackTablesError(f'{f["name"]}: no instructions parsed')
    r = analyse(insns, a.base, a.stride)
    if a.json:
        print(json.dumps(dict(r, func=f['name'], addr=addr), indent=1))
    else:
        print_result(f['name'], addr, r, split)
    return 0
