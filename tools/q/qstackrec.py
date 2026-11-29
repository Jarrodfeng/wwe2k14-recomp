r"""Stack-built objects and stack records (S111 QMISS8, R100_B6 / R100_B10 index holes).

The field index (build_fields.py) does not index a store through the stack pointer, so two things were invisible to it:

  1. an object built ON THE STACK: its vptr is a lis / addi pair stored at sp+N (`q class` said "ctors / dtors: none found", `q look vt:` named no builder);
  2. a record built on the stack and handed to a callee by address (`addi r5,r1,80; bl callee`): `q field OFF --writes` never saw its fields written.

Both are answered here from the facts of the slicer (qslice.build_facts: qdecomp's interpreter keeps every store with its address expression, `stk` = the sp
offset of a stack store, and the argument registers at every call), on demand, so no index is rebuilt.

  stack_builders(sl, src, vt, skip)       [{'func', 'site', 'sp'}]: the functions that store the vptr vt at sp+N (a 4-byte store of the constant vt through the
                                          stack pointer), among the functions the code index says build that address (imms), minus `skip` (the constructors)
  record_writes(sl, src, con, callee, off, reg)
                                          for every call site of callee (direct + the indirect callers the runs observed, qcallargs.sites_of) and every argument
                                          register holding a stack address sp+B there: the last store through sp+B+off that comes before the call site
  main(a, parse_num, parse_func)          `q field OFF --writes --record CALLEE [--record-reg rN] [--json]` (qfield.py hooks it)

A hit is a lead (rule 4): "last store before the call" follows listing order, not control flow; a store through a pointer the callee fills is not seen.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qdecomp  # noqa: E402

import qstores  # noqa: E402

M32 = 0xFFFFFFFF
BLOCK = qstores.CALLEES      # {callee: (name, dest register number, size register number)}: memcpy / memmove / memset / zero-fill write a range of the stack record
BLOCK_NAMES = tuple(v[0] + '(' for v in BLOCK.values())
ARG_REGS =tuple('r%d' % i for i in range(3, 11))


class RecordError(Exception):
    pass


def val_text(v):
    """a stored value (an slice expression) -> text: a constant as small decimal / hex, else the decomp's expression text"""
    if v is None:
        return '?'
    if v[0] == 'c' and isinstance(v[1], int):
        n = v[1] & M32
        if n >= 0x80000000 and n - (1 << 32) >= -0x8000:
            return str(n - (1 << 32))
        return str(n) if n <= 0xFFFF else '0x%X' % n
    return qdecomp.fmt(v)


def stack_builders(sl, src, vt, skip=()):
    """the functions that store the vptr vt at sp+N: [{'func': 'sub_X', 'site': '0x..', 'sp': N}], in address order"""
    out = []
    for f in sorted(src.vt_store_funcs(vt)):
        if f in skip:
            continue
        F = sl.facts(f)
        if not F:
            continue
        for s in F['stores']:
            v = s['val']
            if s['stk'] is not None and s['w'] == 4 and v[0] == 'c' and isinstance(v[1], int) and (v[1] & M32) == vt:
                out.append({'func': 'sub_%08X' % f, 'site': '0x%08X' % (f + s['o']), 'sp': s['stk']})
    return out


def builders_for(con, vt):
    """stack_builders for a vtable address, with its own slicer (q vtable: no constructor list to skip, every function that stores vt at sp+N is a builder)"""
    import qslice
    src = qslice.QSource(con)
    return stack_builders(qslice.Slicer(src), src, vt)


def class_lines(rows):
    """the `q class` text of stack_builders' rows"""
    out = ['built on the stack (the vptr is stored at sp+N, so no constructor stores it at this+0): ' + ('' if rows else 'none found')]
    if rows:
        out[0] = out[0].rstrip() + ' ' + str(len(rows)) + ' function(s)'
    for r in rows:
        out.append('  %s  %s  stores the vptr at sp+%d' % (r['func'], r['site'], r['sp']))
    return out


def record_writes(sl, src, con, callee, off, reg=None):
    """-> {'callee', 'off', 'sites': int, 'rows': [...], 'indirect_known': bool}; one row per (call site, argument register holding sp+B)"""
    import qcallargs
    sites, known = qcallargs.sites_of(src, callee, con)
    rows, n_sites = [], 0
    for caller, site, kind in sorted(sites, key=lambda r: (r[0], r[1])):
        n_sites += 1
        F = sl.facts(caller)
        call = F['calls'].get(site - caller) if (F and site) else None
        if call is None:
            continue
        for r in ARG_REGS:
            e = call['regs'].get(r)
            if e is None or (reg and r != reg) or not qdecomp.is_stack(e):
                continue
            base = qdecomp.stack_off(e)
            tgt = base + off
            # the writers of that slot before the call: a store through sp+B+off, or a block write (memcpy / memmove / memset / zero-fill) of the stack range that covers it
            ev = [(s['o'], 'store', s) for s in F['stores'] if s['stk'] == tgt and s['o'] < site - caller]
            for o, c in F['calls'].items():
                blk = BLOCK.get(c.get('t'))
                if blk is None or o >= site - caller:
                    continue
                d, n = c['regs'].get('r%d' % blk[1]), c['regs'].get('r%d' % blk[2])
                if d is not None and n is not None and qdecomp.is_stack(d) and n[0] == 'c' and isinstance(n[1], int) and qdecomp.stack_off(d) <= tgt < qdecomp.stack_off(d) + n[1]:
                    ev.append((o, 'block', c))
            for o, c in F['calls'].items():       # a call before the site that gets the record's own address: it may fill the field (an init function)
                if BLOCK.get(c.get('t')) is None and c.get('t') and o < site - caller and \
                        any(a is not None and qdecomp.is_stack(a) and qdecomp.stack_off(a) == base for rr, a in c['regs'].items() if rr in ARG_REGS):
                    ev.append((o, 'init', c))
            ev.sort(key=lambda x: x[0])
            row = {'caller': 'sub_%08X' % caller, 'site': '0x%08X' % site, 'kind': kind, 'reg': r, 'record_sp': base, 'field_sp': tgt,
                   'store': None, 'width': None, 'value': None, 'earlier_stores': 0, 'block': None}
            if ev:
                o, k, x = ev[-1]
                if k == 'store':
                    row.update(store='0x%08X' % (caller + o), width=x['w'], value=val_text(x['val']))
                elif k == 'init':
                    arg = next(rr for rr in ARG_REGS if x['regs'].get(rr) is not None and qdecomp.is_stack(x['regs'][rr]) and qdecomp.stack_off(x['regs'][rr]) == base)
                    row.update(store='0x%08X' % (caller + o), block='a call that gets the record: sub_%08X(%s=sp+%d) (it may fill the field: q decomp sub_%08X)' % (
                        x['t'], arg, base, x['t']))
                else:
                    blk = BLOCK[x['t']]
                    row.update(store='0x%08X' % (caller + o), block='%s(dest sp+%d, src %s, %d bytes)' % (
                        blk[0], qdecomp.stack_off(x['regs']['r%d' % blk[1]]), val_text(x['regs'].get('r4')), x['regs']['r%d' % blk[2]][1]))
                row['earlier_stores'] = len(ev) - 1
            rows.append(row)
    return {'callee': 'sub_%08X' % callee, 'off': off, 'sites': n_sites, 'rows': rows, 'indirect_known': known}


def print_record(res, reg):
    n_st = sum(1 for r in res['rows'] if r['store'])
    print('stack record of %s, field +%d: %d of %d call sites pass a stack address%s; %d of those rows have a writer of sp+B+%d before the call'
          % (res['callee'], res['off'], len({r['site'] for r in res['rows']}), res['sites'], (' in ' + reg) if reg else '', n_st, res['off']))
    for r in res['rows']:
        head = '  %s  %s  %s=sp+%d  field at sp+%d' % (r['caller'], r['site'], r['reg'], r['record_sp'], r['field_sp'])
        more = ('  (+%d earlier write(s) to the same slot)' % r['earlier_stores']) if r['earlier_stores'] else ''
        if r['block']:
            print('%s  <- %s at %s%s' % (head, ('block write ' if r['block'].startswith(BLOCK_NAMES) else '') + r['block'], r['store'], more))
        elif r['store']:
            print('%s  <- store %s w%d  val %s%s' % (head, r['store'], r['width'], r['value'], more))
        else:
            print('%s  <- no store through that slot before the call (a callee fills it, or the record is not built here)' % head)
    if not res['indirect_known']:
        print('(no run index: the indirect callers the runs observed are not listed)')
    print('-- %d rows. A lead: "the last store before the call" follows listing order, not control flow; the record may also be filled by a callee.' % len(res['rows']))


def main(a, parse_num, parse_func):
    """`q field OFF --writes --record CALLEE`: a is qfield's parsed namespace"""
    if a.reads and not a.writes:
        raise RecordError('--record lists the WRITES of a stack record: add --writes (reads of the record are in the callee: q field OFF --func CALLEE)')
    off = parse_num(a.arg)
    callee = parse_func(a.record)
    import q as qmod
    import qslice
    con = qmod.connect(qmod.DB)
    try:
        src = qslice.QSource(con)
        sl = qslice.Slicer(src)
        res = record_writes(sl, src, con, callee, off, a.record_reg)
    finally:
        con.close()
    if a.json:
        print(json.dumps(res, indent=1))
    else:
        print_record(res, a.record_reg)
    return 0
