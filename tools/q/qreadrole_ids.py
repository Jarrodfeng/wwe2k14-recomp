r"""qreadrole_ids (S112 lane ROLESHEET2): which immediates of a unit are really TEXT IDS, and which class names the unit's strings carry. Pure functions plus two small loaders.

text ids  A number that equals an id of the string tables is not evidence (a loop bound, a motion id: 15001 is both "TAUNT 01" and a move id). An immediate counts only when it
          REACHES a text consumer: `li rD,N` (or `lis rS,H` + `ori rD,rS,L`, rD = rS or another register), then, following the listing in order (an unconditional `b` is followed, a conditional branch
          falls through, `mr` copies the value), the first call: a `bl` to a text consumer, or a `bctrl` at a site observed to call GetString, with the value still in an argument
          register r3..r10 and not overwritten in between. Text consumers = GetString `sub_822563F8` (a virtual, slot +24 of the text manager: its call sites are the OBSERVED ones,
          qseen, and the ones the vcall index names it a target of, S111 GLOBCLASS),
          `sub_82C38588` / `sub_82C38648` (static callers from the index), and every function seen calling GetString (the setters that take an id: sub_823BEA38 ...).
          CONSUMERCLOSE: the set is closed over the call graph (qreadrole_cons: a function that forwards its own argument register into a consumer's id register is one, with
          that register recorded; passed_ids takes {consumer: id registers | None}), a value kept in a saved register goes on through a non-consumer call, and ids kept in a local
          stack array and loaded by index count (_stack_words).
          Known limit: an id stored into a record and looked up later, or passed through a second wrapper, is not found; the section says it is the ids that reach a consumer.
classes   `Class::member` tokens of the unit's own strings (assert / signature text such as "CCharSD::Action 2" or "enum X CMenuLayoutReader::ReadEndProcess(...)"): the game's own
          classes carry no RTTI in the index (only Havok does), these strings are where their names are.
"""
import collections
import re

ARGS = frozenset('r%d' % i for i in range(3, 11))
VOLATILE = frozenset(['r0'] + ['r%d' % i for i in range(3, 13)])
STACK_RX = re.compile(r'(-?\d+)\(r1\)$')
MAX_STEPS = 40
GETSTRING = 0x822563F8
WRAPPERS = (0x82C38588, 0x82C38648)
WRAPPER_REGS = frozenset(['r5'])      # sub_82C38588(r3 = table owner, r4 = group, r5 = id): its binary search compares r5 with the id keys
HEX8 = re.compile(r'([0-9A-Fa-f]{8})\b')
NO_WRITE = ('st', 'cmp', 'mt', 'sync', 'nop', 'dcb', 'tw', 'isync', 'eieio', 'lwsync')
CLASS_RX = re.compile(r'\b([A-Za-z_]\w*)::(?=[~A-Za-z_])')
CLASS_SKIP = {'std', 'rex'}


def _int(s):
    try:
        return int(s.strip(), 0)
    except ValueError:
        return None


def _addr(s):
    m = HEX8.search(s or '')
    return int(m.group(1), 16) if m else None


def _id_regs(consumers, a):
    """the registers a call of `a` takes the id in: the consumer's own (CONSUMERCLOSE) when `consumers` is a dict that knows them, else any argument register"""
    return (consumers.get(a) if isinstance(consumers, dict) else None) or ARGS


def _reaches(insns, idx_of, k, reg, consumers, sites):
    """True when the value in `reg`, set by insns[k-1], is still in an argument register at the next call and that call is a text consumer"""
    regs = {reg}
    steps, visited = 0, set()
    while k < len(insns) and steps < MAX_STEPS and k not in visited:
        visited.add(k)
        steps += 1
        ins = insns[k]
        mn, ops = ins.mn, [o.strip() for o in (ins.ops or '').split(',')]
        if mn == 'bl':
            a = _addr(ops[0])
            if a in consumers and regs & _id_regs(consumers, a):      # CONSUMERCLOSE: at the consumer's own id register when known
                return True
            regs = regs - VOLATILE          # the call clobbers the volatile registers; a value kept in a saved register (r14..r31) goes on to the next call
            if not regs:
                return False
            k += 1
            continue
        if mn == 'bctrl':
            if regs & ARGS and ins.addr in sites:
                return True
            regs = regs - VOLATILE
            if not regs:
                return False
            k += 1
            continue
        if mn.startswith('b') and (mn.endswith('lr') or mn.endswith('ctr')):     # a return / indirect jump (blr, bnelr, bctr, ...); S111 SCREENJOIN: NOT mtctr / mtlr,
            return False                                                       # which set up a virtual call (lwz +24; mtctr; bctrl) and write no general register
        if mn == 'b':
            a = _addr(ops[0])
            k = idx_of.get(a)
            if k is None:                       # out of the function: a tail call (CONSUMERCLOSE review: qreadrole_cons.forwards counts one into a consumer, so does this)
                return bool(a in consumers and regs & _id_regs(consumers, a))
            continue
        if mn.startswith('b'):
            k += 1
            continue
        if mn == 'mr' and len(ops) == 2:
            if ops[1] in regs:
                regs.add(ops[0])
            else:
                regs.discard(ops[0])
        elif not mn.startswith(NO_WRITE) and ops and ops[0] in regs:
            regs.discard(ops[0])
        if not regs:
            return False
        k += 1
    return False


def passed_ids(insns, consumers, sites=frozenset(), ids=None):
    """[(value, address of the loading instruction)]: the immediates of one function's listing (insns with .addr .mn .ops) that reach a call of a consumer in `consumers` (addresses)
    or a `bctrl` whose address is in `sites`; ids (the string tables' ids, a container) ends a stack array's run at its first word that is no id (_stack_words)"""
    idx_of = {i.addr: n for n, i in enumerate(insns)}
    out = []
    for n, ins in enumerate(insns):
        ops = [o.strip() for o in (ins.ops or '').split(',')]
        val = reg = None
        k = n + 1
        if ins.mn == 'li' and len(ops) == 2:
            val, reg = _int(ops[1]), ops[0]
        elif ins.mn == 'lis' and len(ops) == 2:
            for m in range(n + 1, min(n + 4, len(insns))):
                o2 = [o.strip() for o in (insns[m].ops or '').split(',')]
                if insns[m].mn == 'ori' and len(o2) == 3 and o2[1] == ops[0]:      # S111 GLOBCLASS: the ori may write another register (lis r11,0; ori r29,r11,41025)
                    hi, lo = _int(ops[1]), _int(o2[2])
                    if hi is not None and lo is not None:
                        val, reg, k = ((hi & 0xFFFF) << 16) | (lo & 0xFFFF), o2[0], m + 1
                    break
                if o2 and o2[0] == ops[0] and not insns[m].mn.startswith(NO_WRITE):      # S111 GLOBCLASS review: the lis register rewritten before the ori
                    break
        if val is not None and val > 0 and _reaches(insns, idx_of, k, reg, consumers, sites):
            out.append((val, ins.addr))
    out += _stack_words(insns, idx_of, consumers, sites, ids)
    return out


def _stack_words(insns, idx_of, consumers, sites, ids=None):
    """CONSUMERCLOSE: [(value, address of its `li`)] the ids a function keeps in a local array and loads by index: `li rS,N; stw rS,off(r1)` words (the latest store before the load, listing
    order), then `addi rB,r1,base; lwzx rD,rI,rB` (the words of the run from `base` up) or `lwz rD,off(r1)` (that word), rD reaching a consumer (sub_833C71A0: the 6360..6363 tab titles).
    No branches are followed here; the caller keeps only the values that are ids of the string tables. With `ids` the run ends at its first word that is no id (CONSUMERCLOSE
    review: sub_82A69FC8's 22048..22051 sit below a local array of colours 255 255 255 255 100 ..., and 100 is an id)."""
    lis, stores, base, out = {}, {}, {}, []
    for n, ins in enumerate(insns):
        mn, ops = ins.mn, [o.strip() for o in (ins.ops or '').split(',')]
        if not ops or not ops[0]:
            continue
        if mn == 'li' and len(ops) == 2 and _int(ops[1]) is not None:
            lis[ops[0]] = (_int(ops[1]), ins.addr)
            base.pop(ops[0], None)
            continue
        m = STACK_RX.match(ops[1]) if len(ops) == 2 else None
        if mn == 'stw' and m:
            if ops[0] in lis:
                stores[int(m.group(1))] = lis[ops[0]]
            else:
                stores.pop(int(m.group(1)), None)
            continue
        if mn == 'addi' and len(ops) == 3 and ops[1] == 'r1' and _int(ops[2]) is not None:
            base[ops[0]] = _int(ops[2])
            lis.pop(ops[0], None)
            continue
        words = None
        if mn == 'lwzx' and len(ops) == 3:
            b = base.get(ops[2], base.get(ops[1]))
            if b is not None and b in stores:
                words = []
                while b in stores and (ids is None or stores[b][0] in ids):
                    words.append(stores[b])
                    b += 4
        elif mn == 'lwz' and m and int(m.group(1)) in stores:
            words = [stores[int(m.group(1))]]
        if words and _reaches(insns, idx_of, n + 1, ops[0], consumers, sites):
            out += words
        if mn == 'mr' and len(ops) == 2 and ops[1] in lis:
            lis[ops[0]] = lis[ops[1]]
        elif not mn.startswith(NO_WRITE):
            lis.pop(ops[0], None)
        if not mn.startswith(NO_WRITE):
            base.pop(ops[0], None)
    return out


def text_ids_of(passed, texts):
    """[(id, uses, text)] most used first: passed [(value, site)]; only values that are an id of `texts` ({id: text})"""
    uses = collections.Counter(v for v, _s in set(passed) if v in texts)
    return [(v, c, texts[v]) for v, c in sorted(uses.items(), key=lambda kv: (-kv[1], kv[0]))]


def classes_of_strings(strings):
    """Counter {class name: strings that name it}: the `Class::member` tokens of the unit's strings (a class once per string)"""
    n = collections.Counter()
    for s in strings:
        for c in set(CLASS_RX.findall(s or '')):
            if c not in CLASS_SKIP:
                n[c] += 1
    return n


def consumers_of(ix, observed, static=(), listing=None):
    """-> (consumers {function address: frozenset of id registers | None = any argument register}, GetString call sites): observed = [(func, site, runs)] of
    qseen.callers_of(GETSTRING); static = the indirect sites the vcall index names GetString a target of (S111 GLOBCLASS: the text manager's slot +24 calls; a candidate set
    may name another slot function too); static callers of the wrappers from the index edges. With `listing` (addr -> insns) the set is closed over the call graph
    (CONSUMERCLOSE, qreadrole_cons.build: a function that forwards its own argument into a consumer is one)"""
    if listing is not None:
        import qreadrole_cons
        return qreadrole_cons.build(ix, observed, set(static), listing)
    cons = {GETSTRING: frozenset(['r4']), **{w: WRAPPER_REGS for w in WRAPPERS}}
    sites = set(static)
    for f, s, _r in observed:
        cons.setdefault(f, None)
        if s:
            sites.add(s)
    for w in WRAPPERS:
        for (s,) in ix.execute("select distinct src from edges where dst=? and kind in ('call','tail')", (w,)):
            cons.setdefault(s, None)
    return cons, sites
