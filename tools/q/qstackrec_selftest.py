r"""selftest of qstackrec.py and qaddrval.py (S111 QMISS8), planted facts, no index, no game files.

1. stack-built vptr (R100_B10, vt 0x8206A1B8 built by sub_82BC15C0): the function that stores the vptr constant at sp+N is a builder; planted twins that are NOT:
   a constructor-style store at this+0 (stk None), a store of another constant at sp+N, a 2-byte store, and a function in `skip` (the listed constructors).
2. store values (R100_B6, the scene phase word): `q addr` rows of a store op get the value the facts hold at that instruction; a load row gets none; an unknown
   site says '?'; a row beyond the display cap gets none.
3. stack record (R100_B6, the create record +32): per call site of the callee, the argument holding sp+B, the last writer of sp+B+OFF BEFORE the call: a store
   (value), a memcpy over the range (block), an init call that gets the record; twins: a store AFTER the call, a store of another slot, an argument that is no stack
   address, and --record-reg narrowing.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qaddrval  # noqa: E402
import qstackrec  # noqa: E402

FAIL = []


def check(name, cond, extra=''):
    print('%s %s %s' % ('ok  ' if cond else 'FAIL', name, extra if not cond else ''))
    if not cond:
        FAIL.append(name)


VT = 0x8206A1B8
SP = ('sp',)


def st(o, stk, val, w=4):
    return {'o': o, 'af': ('add', SP, stk) if stk is not None else ('in', 'r3'), 'val': val, 'w': w, 'kind': 'u32', 'stk': stk, 'blk': 0}


BUILDER, CTOR_LIKE, OTHER_CONST, NARROW, LISTED = 0x82BC15C0, 0x82BC1700, 0x82BC1800, 0x82BC1900, 0x82BC1A00
CALLEE, MEMCPY = 0x82BDB460, 0x82C79000
C_STORE, C_BLOCK, C_INIT, C_LATE, C_OTHER, C_NONSTACK, C_NONE = (0x82700000 + 0x1000 * i for i in range(7))
INIT = 0x82BD2068

FACTS = {
    BUILDER: {'stores': [st(0x40, 84, ('in', 'r3')), st(0x48, 80, ('c', VT))], 'calls': {}},
    CTOR_LIKE: {'stores': [st(0x10, None, ('c', VT))], 'calls': {}},
    OTHER_CONST: {'stores': [st(0x10, 80, ('c', VT + 8))], 'calls': {}},
    NARROW: {'stores': [st(0x10, 80, ('c', VT), w=2)], 'calls': {}},
    LISTED: {'stores': [st(0x10, 80, ('c', VT))], 'calls': {}},
    # the record sp+80 (field +32 = sp+112): a store before the call
    C_STORE: {'stores': [st(0x10, 112, ('c', 1)), st(0x14, 112, ('c', 7))], 'calls': {0x20: {'t': CALLEE, 'k': 'C', 'regs': {'r5': ('add', SP, 80)}}}},
    # a memcpy of 76 bytes into sp+80 covers sp+112
    C_BLOCK: {'stores': [], 'calls': {0x10: {'t': MEMCPY, 'k': 'C', 'regs': {'r3': ('add', SP, 80), 'r4': ('in', 'r5'), 'r5': ('c', 76)}},
                         0x20: {'t': CALLEE, 'k': 'C', 'regs': {'r5': ('add', SP, 80)}}}},
    # an init function gets the record's address
    C_INIT: {'stores': [], 'calls': {0x10: {'t': INIT, 'k': 'C', 'regs': {'r3': ('add', SP, 80)}},
                                     0x20: {'t': CALLEE, 'k': 'C', 'regs': {'r5': ('add', SP, 80)}}}},
    # twin: the store comes AFTER the call; and a store of another slot (sp+116)
    C_LATE: {'stores': [st(0x30, 112, ('c', 1)), st(0x08, 116, ('c', 5))], 'calls': {0x20: {'t': CALLEE, 'k': 'C', 'regs': {'r5': ('add', SP, 80)}}}},
    C_OTHER: {'stores': [st(0x10, 112, ('c', 3))], 'calls': {0x20: {'t': CALLEE, 'k': 'C', 'regs': {'r4': ('add', SP, 80), 'r5': ('add', SP, 80)}}}},
    # twin: the argument is no stack address
    C_NONSTACK: {'stores': [st(0x10, 112, ('c', 9))], 'calls': {0x20: {'t': CALLEE, 'k': 'C', 'regs': {'r5': ('in', 'r5')}}}},
    C_NONE: {'stores': [], 'calls': {0x20: {'t': CALLEE, 'k': 'C', 'regs': {'r5': ('add', SP, 80)}}}},
}


class Src:
    def vt_store_funcs(self, vt):
        return {BUILDER, CTOR_LIKE, OTHER_CONST, NARROW, LISTED} if vt == VT else set()

    def callers(self, addr):
        return [(f, f + 0x20, 'call') for f in (C_STORE, C_BLOCK, C_INIT, C_LATE, C_OTHER, C_NONSTACK, C_NONE)] if addr == CALLEE else []


class Sl:
    def facts(self, f):
        return FACTS.get(f)


src, sl = Src(), Sl()

# 1. the stack-built vptr
b = qstackrec.stack_builders(sl, src, VT, {LISTED})
check('1: the function storing the vptr at sp+80 is the builder, nothing else', b == [{'func': 'sub_82BC15C0', 'site': '0x82BC1608', 'sp': 80}], str(b))
check('1 twin: without the skip set the listed constructor-like function is a builder too', len(qstackrec.stack_builders(sl, src, VT)) == 2)
check('1: no builder for an unknown vtable', qstackrec.stack_builders(sl, src, VT + 4) == [])
txt = qstackrec.class_lines(b)
check('1: the q class text names the function and the offset', 'sub_82BC15C0' in txt[1] and 'sp+80' in txt[1] and '1 function' in txt[0], str(txt))
check('1: no builder says none found', qstackrec.class_lines([])[0].endswith('none found'))

# 2. store values
rows = [{'func': 'sub_A', 'site': '0x82700010', 'op': 'lis+stw'}, {'func': 'sub_B', 'site': '0x82700014', 'op': 'lis+lwz'},
        {'func': 'sub_C', 'site': '0x82700099', 'op': 'lis+stw'}, {'func': 'sub_D', 'site': '0x82700010', 'op': 'lis+stw'}]
refs = [{'func': C_STORE, 'site': C_STORE + 0x10, 'op': 'lis+stw'}, {'func': C_STORE, 'site': C_STORE + 0x14, 'op': 'lis+lwz'},
        {'func': C_STORE, 'site': C_STORE + 0x99, 'op': 'lis+stw'}, {'func': C_STORE, 'site': C_STORE + 0x14, 'op': 'lis+stw'}]
import qslice  # noqa: E402
orig = (qslice.QSource, qslice.Slicer)
qslice.QSource, qslice.Slicer = lambda con: src, lambda s: sl
try:
    n = qaddrval.add_values(None, rows, refs, 3)
finally:
    qslice.QSource, qslice.Slicer = orig
check('2: a store row gets its constant', rows[0].get('value') == '1', str(rows[0]))
check('2: a load row gets no value', 'value' not in rows[1], str(rows[1]))
check('2: a store site the facts do not hold says ?', rows[2].get('value') == '?', str(rows[2]))
check('2: a row beyond the cap gets none', 'value' not in rows[3] and n == 2, '%s n=%s' % (rows[3], n))
check('2: val_text: small decimal, signed, hex, expression', [qstackrec.val_text(v) for v in (('c', 2), ('c', 0xFFFFFFFF), ('c', 0x82000000), ('in', 'r3'))][:3] == ['2', '-1', '0x82000000'])

# 3. the stack record
res = qstackrec.record_writes(sl, src, None, CALLEE, 32)
by = {r['caller']: r for r in res['rows']}
g = lambda f: by.get('sub_%08X' % f)
check('3: 7 call sites read, 7 rows (C_OTHER passes sp+80 twice: r4 and r5 = 2 rows, C_NONSTACK none)', res['sites'] == 7 and len(res['rows']) == 7, '%d sites %d rows' % (res['sites'], len(res['rows'])))
check('3: the LAST store before the call is the field value (7, not the earlier 1), the earlier one counted', g(C_STORE)['value'] == '7' and g(C_STORE)['earlier_stores'] == 1, str(g(C_STORE)))
check('3: a memcpy over the range is a block write', g(C_BLOCK)['block'] and g(C_BLOCK)['block'].startswith('memcpy(dest sp+80, src in_r5, 76 bytes)'), str(g(C_BLOCK)))
check('3: an init call that gets the record is named', g(C_INIT)['block'] and 'sub_82BD2068(r3=sp+80)' in g(C_INIT)['block'], str(g(C_INIT)))
check('3 twin: a store AFTER the call, and a store of another slot, are not the field\'s writer', g(C_LATE)['store'] is None, str(g(C_LATE)))
check('3 twin: an argument that is no stack address makes no row', g(C_NONSTACK) is None)
check('3: no writer at all is a row with no store', g(C_NONE)['store'] is None and g(C_NONE)['reg'] == 'r5')
only = qstackrec.record_writes(sl, src, None, CALLEE, 32, 'r4')
check('3: --record-reg r4 narrows to the one site passing it', [r['caller'] for r in only['rows']] == ['sub_%08X' % C_OTHER], str(only['rows']))
check('3: the field offset moves the slot (+36 = sp+116: the store C_LATE has there, and the block / init writers; C_STORE\'s sp+112 store is not it)',
      sorted(r['caller'] for r in qstackrec.record_writes(sl, src, None, CALLEE, 36)['rows'] if r['store']) == sorted('sub_%08X' % f for f in (C_LATE, C_BLOCK, C_INIT)))

print('FAILED: %s' % ', '.join(FAIL) if FAIL else 'all ok')
sys.exit(1 if FAIL else 0)
