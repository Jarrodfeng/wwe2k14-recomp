"""q rcmd [OPCODE | --handler sub_X | --appender sub_X | --gaps] [--json]   (S111 RCMDTABLE): the game's render command stream, one row per opcode.

Rebuilt from the index and the local listings on every call (nothing is cached, nothing is typed in by hand):
  handler   the case of the render-command interpreter sub_82BB53D0 (render_cmd_dispatch) for the opcode: the jump table's entry (the `bctr` cases of
            the generated listing; the bound is the `cmplwi` in front of it), walked from the case label to the interpreter's epilogue: the functions it
            calls (the device getter sub_82BA71A0 is noise and left out), an indirect call (`vcall +K`), the record words it reads (`+16 u32`), the words it
            writes through a record pointer (`*[+20] =`). A case that is `r3 = record; bl X` names X the handler; any other case is `inline`.
  layout    what the handler reads of the record (q decomp's field summary of the handler: `in_r3+N` reads, `[in_r3+N]` writes through a pointer word).
            Every record starts with the common head: +0 the opcode, +4 the list id, +8 the size in 16-byte slots minus one (the replay loop
            sub_82BB5BE8 advances by [record+8] + 1 slots), +12 unused.
  appenders the recorders that WRITE the opcode: every function that loads the command-list manager global 0x8392D9B8 (index `imms`) and stores a
            constant 0..105 at +0 of a record that also gets a +8 store, the record being either the caller's buffer (an entry register not yet
            written, or a register moved from one, `mr r31,r3`; copied into the list afterwards) or a list slot (an `add` with the cursor shifted by 4,
            `rlwinm rX,rY,4,0,27`). A `bl` to a register save helper (__savegprlr_N) is the prologue and clobbers nothing. The +8 constant gives the
            size ((k + 1) * 16 bytes); a register there is `variable`. Callers = the index's call / tail edges into the appender. A whole-image run of
            the same rule over every function that indexes the 68-byte list descriptors (`mulli rX,rY,68`) found no appender outside the loaders
            (S111 RCMDTABLE, 83,012 functions); the loaders are the set this verb reads.
  loop ops  the opcodes the replay loop sub_82BB5BE8 itself compares (`cmpwi rX,K`): 105 ends the replay, 104 ends the list.
  ours      our dispatch row for the opcode in src/nf/replay_native.h (`T(op, Call|Fall|Exit, handler, lr)`: Call = our native call of the handler,
            Fall = the recompiled interpreter, Exit = nothing) and every REX_HOOK_RAW / WWE2K14_NATIVE_FN in src/ on its handler or an appender.
            GAP = our row disagrees with the game's case: the row is missing, Call names another handler than the case's (or the case is inline /
            empty), or Exit for an opcode whose case does something (the replay loop's own 104 / 105 excepted). Fall is never a GAP: it runs the
            game's recompiled interpreter. The rule compares with the case, not with the appenders found: a record nobody was seen appending
            still has to replay as the game does.
  thread    S111 QMISS6: after the opcode rows, one `thread-direct` row per routine render_cmd_thread_main sub_82BB5CC0 calls ITSELF (qrcmd_thread.py: the call site,
            the argument text, the `if` guard, ours). `--thread` prints only those; `--handler sub_X` also finds them (the release drains, the timing bracket).
Format page: docs/formats/render_commands.md. Unit: tools/q/qrcmd_selftest.py (planted interpreter / appenders / replay table, each with its twin);
qrcmd_thread_selftest.py (the thread-direct rows).
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qdecomp  # noqa: E402
import qrcmd_thread  # noqa: E402     S111 QMISS6: the routines the render thread's loop calls itself ("thread-direct" rows)
import qtables  # noqa: E402

DISPATCH = 0x82BB53D0        # render_cmd_dispatch
REPLAY = 0x82BB5BE8          # render_cmd_replay_lists
MGR = 0x8392D9B8             # the command-list manager global (+104 descriptors, +156 thread -> buffer, +32 / +36 indices)
GETTER = 0x82BA71A0          # get_thread_slot_0x408_or_field_132: the device getter most inline cases open with
MAX_OP = 105
ENTRY_REGS = {f'r{i}' for i in range(3, 11)}
VOLATILE = ['r0'] + [f'r{i}' for i in range(3, 13)]
REPO = os.path.dirname(os.path.dirname(HERE))      # the checkout this file sits in (tools/q -> the repo): its src/ is the `ours` side
REPLAY_NATIVE = os.path.join(REPO, 'src', 'nf', 'replay_native.h')
SRC = os.path.join(REPO, 'src')
T_RE = re.compile(r'^\s*T\((\d+),\s*(Call|Fall|Exit),\s*(sub_[0-9A-Fa-f]{8}|nullptr),\s*(0x[0-9A-Fa-f]+|0)\)')
HOOK_RE = re.compile(r'^\s*(REX_HOOK_RAW|REX_HOOK|WWE2K14_NATIVE_FN)\(\s*(sub_[0-9A-Fa-f]{8})\b')
FIELD_RE = re.compile(r'^in_r3\+(\d+)$')
PTRW_RE = re.compile(r'^\[in_r3\+(\d+)\]$')
WIDTH = {'lwz': 'u32', 'lwzx': 'u32', 'ld': 'u64', 'lhz': 'u16', 'lha': 's16', 'lbz': 'u8', 'lfs': 'f32', 'lfd': 'f64'}


class RcmdError(Exception):
    pass


def hx(a):
    return f'0x{a:08X}'


def ops_of(ins):
    return qdecomp.split_ops(ins.ops)


def mem_of(ins):
    """(displacement, base register) of an `OFF(rN)` operand, or None"""
    for tok in ops_of(ins):
        m = qdecomp.MEM_RE.match(tok)
        if m:
            return qdecomp.int_of(m.group(1)), m.group(2)
    return None


# ------------------------------------------------------------------ the interpreter's cases
def dispatch_cases(insns):
    """-> (case targets by opcode, the bound K of `cmplwi rX,K`, the holder register (the `mr rH,r4` of the prologue), the epilogue address)"""
    holder = next((ops_of(i)[0] for i in insns if i.mn == 'mr' and len(ops_of(i)) == 2 and ops_of(i)[1] == 'r4'), None)
    bct = next((k for k, i in enumerate(insns) if i.mn == 'bctr' and i.cases), None)
    if bct is None:
        raise RcmdError('the interpreter listing has no resolved bctr switch')
    kc = next((j for j in range(bct - 1, -1, -1) if insns[j].mn in ('cmplwi', 'cmpwi') and len(ops_of(insns[j])) == 3), None)
    bound = qtables.num(ops_of(insns[kc])[2]) if kc is not None else None
    epi = qtables.target_of(insns[kc + 1]) if kc is not None and kc + 1 < len(insns) else None
    return list(insns[bct].cases), bound, holder, epi


def walk_case(insns, start, holder, epi, getter=GETTER, limit=60):
    """what one case does: {'calls': [addr], 'vcalls': [slot off], 'reads': [(off, width)], 'writes': [ptr field off], 'derefs': [off],
    'passes': [K] (an `addi rD,record,K`: the payload's address handed on), 'r3_record': the first call gets r3 = the record}"""
    pos = {i.addr: k for k, i in enumerate(insns)}
    k = pos.get(start)
    out = {'calls': [], 'vcalls': [], 'reads': [], 'writes': [], 'derefs': [], 'passes': [], 'r3_record': False}
    if k is None:
        return out
    rec, ptr, stack, ctr_slot = set(), {}, {}, None
    first_call = True
    seen = 0
    while k < len(insns) and seen < limit:
        ins = insns[k]
        seen += 1
        if ins.addr == epi and seen > 1:
            break
        o = ops_of(ins)
        mn = ins.mn
        m = mem_of(ins)
        d = qtables.dest(ins)
        if mn in qdecomp.LOADS and m:
            off, b = m
            if b == holder and off == 0 and d:
                rec.add(d)
            elif b in rec:
                out['reads'].append((off, WIDTH.get(mn, qdecomp.LOADS[mn][1])))
                if d:
                    ptr[d] = off
                    if mn == 'ld':
                        stack.setdefault('__ld', {})[d] = off
            elif b in ptr:
                out['derefs'].append(ptr[b])
                if d:
                    ptr.pop(d, None)
            elif b == 'r1' and off in stack and d:
                ptr[d] = stack[off]
            if d and d != holder:
                if not (b == holder and off == 0):
                    rec.discard(d)
                if not (b in rec or (b == 'r1' and off in stack)):
                    ptr.pop(d, None)
            if mn == 'lwz' and len(o) == 2 and b not in rec and d:
                ctr_slot = (d, off)
        elif mn in qdecomp.STORES and m:
            off, b = m
            if b in ptr and off == 0:
                out['writes'].append(ptr[b])
            if b == 'r1' and o and o[0] in stack.get('__ld', {}):
                lo = stack['__ld'][o[0]]
                stack[off], stack[off + 4] = lo, lo + 4
        elif mn == 'bl':
            t = qdecomp.branch_target(ins)
            if t is not None and t != getter:
                if first_call and 'r3' in rec:
                    out['r3_record'] = True
                first_call = False
                out['calls'].append(t)
            for r in VOLATILE:
                rec.discard(r)
                ptr.pop(r, None)
        elif mn == 'bctrl':
            out['vcalls'].append(ctr_slot[1] if ctr_slot else None)
        elif mn == 'mtctr':
            ctr_slot = ctr_slot if ctr_slot and o and o[0] == ctr_slot[0] else None
        elif mn == 'blr':
            break
        elif mn == 'b':
            t = qdecomp.branch_target(ins)
            if t is None or t == epi or t not in pos or t <= ins.addr:
                break
            k = pos[t]
            continue
        elif d:
            if mn == 'mr' and len(o) == 2:
                if o[1] in rec:
                    rec.add(d)
                if o[1] in ptr:
                    ptr[d] = ptr[o[1]]
            else:
                if mn == 'addi' and len(o) == 3 and o[1] in rec and qtables.num(o[2]) is not None:
                    out['passes'].append(qtables.num(o[2]))
                rec.discard(d)
                ptr.pop(d, None)
        k += 1
    return out


def loop_ops(insns):
    """the opcode constants the replay loop compares with (`cmpwi rX,K` with K in the opcode range) -> [(K, compare address, branch target)]"""
    res = []
    for k, i in enumerate(insns):
        if i.mn in ('cmpwi', 'cmplwi') and len(ops_of(i)) == 3:
            v = qtables.num(ops_of(i)[2])
            if v is not None and 100 <= v <= MAX_OP and k + 1 < len(insns) and insns[k + 1].mn.startswith('beq'):
                res.append((v, i.addr, qtables.target_of(insns[k + 1])))
    return res


# ------------------------------------------------------------------ the appenders
def scan_appender(insns, max_op=MAX_OP, helpers=()):
    """-> [{'op', 'site', 'size_slots' (int | None), 'size_reg', 'form'}] for one function's listing (see the module text for the rule).
    `helpers` = the register save / restore helpers (__savegprlr_N ...): a `bl` to one of them is the prologue and clobbers nothing."""
    regs, sums, shift16, buf = {}, {}, set(), set(ENTRY_REGS)
    st0, st8 = [], {}
    for ins in insns:
        o = ops_of(ins)
        mn = ins.mn
        if mn == 'stw' and len(o) == 2:
            m = qdecomp.MEM_RE.match(o[1])
            if m:
                off, b = qdecomp.int_of(m.group(1)), m.group(2)
                if off == 0:
                    slot = b in sums and bool(sums[b] & shift16)
                    entry = b in buf
                    st0.append((ins.addr, regs.get(o[0]), b, sums.get(b), 'buffer' if entry else 'slot' if slot else None))
                elif off == 8:
                    st8.setdefault(b, []).append((ins.addr, o[0], regs.get(o[0])))
                    if b in sums:
                        st8.setdefault(sums[b], []).append((ins.addr, o[0], regs.get(o[0])))
        elif mn == 'stwx' and len(o) == 3:
            key = frozenset(o[1:3])
            st0.append((ins.addr, regs.get(o[0]), None, key, 'slot' if key & shift16 else None))
        d = qtables.dest(ins)
        if mn == 'add' and len(o) == 3:
            sums[o[0]] = frozenset(o[1:3])
        elif d:
            sums.pop(d, None)
        if mn == 'rlwinm' and len(o) == 5 and o[2:] == ['4', '0', '27']:
            shift16.add(o[0])
        elif d:
            shift16.discard(d)
        if not (mn == 'bl' and qdecomp.branch_target(ins) in helpers):
            qtables.const_update(regs, ins, o)
        if d:
            if mn == 'mr' and len(o) == 2 and o[1] in buf:
                buf.add(d)
            else:
                buf.discard(d)
        if mn == 'bctrl' or (mn == 'bl' and qdecomp.branch_target(ins) not in helpers):
            buf.difference_update(VOLATILE)
    res = []
    for site, v, b, key, form in st0:
        if form is None or v is None or not (0 <= v <= max_op):
            continue
        s8 = (st8.get(b) if b else None) or st8.get(key)
        if not s8:
            continue
        res.append({'op': v, 'site': site, 'size_slots': s8[0][2], 'size_reg': s8[0][1], 'form': form})
    return res


def size_text(a):
    return f'{(a["size_slots"] + 1) * 16} B' if a['size_slots'] is not None else f'variable (+8 = {a["size_reg"]})'


# ------------------------------------------------------------------ ours
def replay_rows(text):
    """our dispatch table (src/nf/replay_native.h) -> {op: (kind, handler addr | None, line)}"""
    rows = {}
    for n, line in enumerate(text.split('\n'), 1):
        m = T_RE.match(line)
        if m:
            rows[int(m.group(1))] = (m.group(2), None if m.group(3) == 'nullptr' else int(m.group(3)[4:], 16), n)
    return rows


def hooks_in(root):
    """{addr: ['path:line KIND']} for every REX_HOOK_RAW / REX_HOOK / WWE2K14_NATIVE_FN line (not a comment) under root"""
    out = {}
    for dp, _dn, fns in os.walk(root):
        for fn in fns:
            if not fn.endswith(('.h', '.cpp', '.hpp', '.inc')):
                continue
            p = os.path.join(dp, fn)
            try:
                with open(p, encoding='utf-8', errors='replace') as f:
                    lines = f.read().split('\n')
            except OSError:
                continue
            for n, line in enumerate(lines, 1):
                m = HOOK_RE.match(line)
                if m:
                    rel = os.path.relpath(p, REPO).replace('\\', '/')
                    out.setdefault(int(m.group(2)[4:], 16), []).append(f'{rel}:{n} {m.group(1)}')
    return out


def ours_status(op, game_handler, empty, rows, loop_handled=False):
    """'' when our row agrees with the game's case, else the GAP reason. game_handler = the case's `r3 = record; bl X` target (None: inline or
    no case); empty = the case is the interpreter's epilogue. An opcode the replay loop handles itself never reaches the interpreter: Exit is
    right for it."""
    r = rows.get(op)
    if r is None:
        return 'GAP: no row in our dispatch table'
    kind, h, _n = r
    if kind == 'Call' and h != game_handler:
        game = f'sub_{game_handler:08X}' if game_handler is not None else 'no case' if empty else 'inline'
        return f'GAP: our row calls sub_{h:08X}, the game case {game}' if h is not None else f'GAP: our row is Call without a handler, the game case {game}'
    if kind == 'Exit' and not empty and not loop_handled:
        return 'GAP: our row is Exit for an opcode whose game case does something'
    return ''


# ------------------------------------------------------------------ the table
def handler_layout(con, addr):
    """the record words a handler reads ([(off, width)]) and the pointer words it writes through ([off]), from q decomp's summary"""
    try:
        d = qdecomp.decompile(con, addr)
    except (qdecomp.DecompError, OSError):
        return None, None
    rd = sorted({(int(m.group(1)), x.get('w')) for x in d['summary'].get('reads', []) if (m := FIELD_RE.match(x['addr']))})
    wr = sorted({int(m.group(1)) for x in d['summary'].get('writes', []) if (m := PTRW_RE.match(x['addr']))})
    return rd, wr


def listing_of(con, addr):
    f = con.execute('SELECT * FROM funcs WHERE addr = ?', (addr,)).fetchone()
    if f is None or not f['file']:
        raise RcmdError(f'{hx(addr)} has no generated body')
    return qdecomp.read_listing(os.path.join(qdecomp.GEN, f['file']), f['line'], f['name'], addr)[0]


def build(con, names=None):
    """-> {'ops': [row], 'loop': [...], 'appenders_scanned': N} (one row per opcode 0..bound, plus loop-only opcodes)"""
    names = names if names is not None else {}
    insns = listing_of(con, DISPATCH)
    cases, bound, holder, epi = dispatch_cases(insns)
    loop = loop_ops(listing_of(con, REPLAY))
    loaders = sorted({r[0] for r in con.execute('SELECT func FROM imms WHERE value = ?', (MGR,))})
    helpers = {r[0] for r in con.execute("SELECT addr, name FROM funcs WHERE name LIKE '!_!_%' ESCAPE '!'") if qdecomp.HELPER_RE.match(r[1] or '')}
    apps = {}
    for f in loaders:
        try:
            ins_f = listing_of(con, f)
        except (RcmdError, qdecomp.DecompError, OSError):
            continue
        for a in scan_appender(ins_f, helpers=helpers):
            apps.setdefault(a['op'], []).append(dict(a, func=f))
    callers = {}
    for f in {a['func'] for v in apps.values() for a in v}:
        r = con.execute("SELECT COUNT(*), COUNT(DISTINCT src) FROM edges WHERE dst = ? AND kind IN ('call', 'tail')", (f,)).fetchone()
        callers[f] = (r[0], r[1])
    try:
        with open(REPLAY_NATIVE, encoding='utf-8') as fh:
            rows = replay_rows(fh.read())
    except OSError:
        rows = None                     # no checkout beside this file: ours is not read (never a GAP per opcode)
    hooks = hooks_in(SRC) if os.path.isdir(SRC) else {}
    nops = max(len(cases), max((v for v, _a, _t in loop), default=0) + 1)
    out = []
    for op in range(nops):
        t = cases[op] if op < len(cases) else None
        w = walk_case(insns, t, holder, epi) if t is not None and t != epi else None
        handler = None
        if w and len(w['calls']) == 1 and w['r3_record'] and not w['reads'] and not w['vcalls']:
            handler = w['calls'][0]
        rd, wr = handler_layout(con, handler) if handler else (None, None)
        lp = [(a, tg) for v, a, tg in loop if v == op]
        ap = sorted(apps.get(op, []), key=lambda a: a['func'])
        row = {'op': op, 'case': t, 'empty': t == epi or t is None, 'handler': handler,
               'inline': None if handler or not w or (t == epi) else {k: w[k] for k in ('calls', 'vcalls', 'reads', 'writes', 'derefs', 'passes')},
               'reads': rd, 'writes_through': wr, 'loop': lp,
               'appenders': [dict(a, callers=callers.get(a['func'], (0, 0))) for a in ap],
               'ours_row': rows.get(op) if rows else None,
               'ours': ours_status(op, handler, t == epi or t is None, rows, bool(lp)) if rows is not None and op < len(cases) else '',
               'hooks': sorted({h for f in ([handler] if handler else []) + [a['func'] for a in ap] for h in hooks.get(f, [])})}
        out.append(row)
    op_of_handler = {}
    for r in out:
        if r['handler']:
            op_of_handler.setdefault(r['handler'], []).append(r['op'])
    thread = qrcmd_thread.build(con, names, hooks, op_of_handler, qdecomp.decompile, helpers)
    return {'ops': out, 'bound': bound, 'appenders_scanned': len(loaders), 'loop': loop, 'ours_read': rows is not None, 'thread': thread}


# ------------------------------------------------------------------ printing
def fname(a, names):
    n = names.get(a)
    return f'sub_{a:08X}' + (f' ({n})' if n else '')


def field_text(rd):
    return ' '.join(f'+{o} {w}' for o, w in rd if o >= 16) or 'no payload word'


def row_lines(r, names):
    op = r['op']
    if r['loop'] and r['empty']:
        what = 'replay loop: ' + '; '.join(f'compared at {hx(a)} -> {hx(t) if t else "?"}' for a, t in r['loop'])
    elif r['empty']:
        what = 'no case (the interpreter returns)'
    elif r['handler']:
        what = f'handler {fname(r["handler"], names)}'
    else:
        il = r['inline'] or {}
        bits = [f'calls {", ".join(fname(c, names) for c in il.get("calls", []))}' if il.get('calls') else '',
                f'vcall +{il["vcalls"][0]}' if il.get('vcalls') else '',
                'reads ' + ' '.join(f'+{o} {w}' for o, w in il.get('reads', [])) if il.get('reads') else '',
                'writes *[' + ', '.join(f'+{o}' for o in il.get('writes', [])) + ']' if il.get('writes') else '',
                'passes ' + ', '.join(f'&record+{o}' for o in il.get('passes', [])) if il.get('passes') else '']
        what = 'inline: ' + '; '.join(b for b in bits if b)
    sizes = sorted({size_text(a) for a in r['appenders']})
    head = f'{op:>4}  {("/".join(sizes) if sizes else "-"):<22} {what}'
    lines = [head]
    if r['handler'] and r['reads'] is not None:
        wt = f'; writes through *[{", ".join(f"+{o}" for o in r["writes_through"])}]' if r['writes_through'] else ''
        lines.append(f'        record: {field_text(r["reads"])}{wt}')
    for a in r['appenders']:
        n, nf = a['callers']
        lines.append(f'        appender {fname(a["func"], names)} @{hx(a["site"])} {a["form"]}, {size_text(a)}; {n} call sites in {nf} functions')
    if not r['appenders'] and not r['empty']:
        lines.append('        appender: none found')
    o = r['ours_row']
    ours = (f'ours: {o[0]}' + (f' sub_{o[1]:08X}' if o[1] else '') + f' (replay_native.h:{o[2]})') if o else 'ours: -'
    if r['hooks']:
        ours += '; hooks ' + ', '.join(r['hooks'])
    if r['ours']:
        ours += '  ' + r['ours']
    lines.append('        ' + ours)
    return lines


def to_json(res, names):
    def a_j(a):
        return {'func': f'sub_{a["func"]:08X}', 'name': names.get(a['func']), 'site': hx(a['site']), 'form': a['form'],
                'size_bytes': (a['size_slots'] + 1) * 16 if a['size_slots'] is not None else None, 'size_reg': a['size_reg'],
                'call_sites': a['callers'][0], 'calling_functions': a['callers'][1]}
    ops = []
    for r in res['ops']:
        ops.append({'op': r['op'], 'case': hx(r['case']) if r['case'] else None, 'empty': r['empty'],
                    'handler': f'sub_{r["handler"]:08X}' if r['handler'] else None, 'handler_name': names.get(r['handler']),
                    'inline': None if not r['inline'] else {'calls': [f'sub_{c:08X}' for c in r['inline']['calls']], 'vcalls': r['inline']['vcalls'],
                                                            'reads': [[o, w] for o, w in r['inline']['reads']], 'writes_through': r['inline']['writes'],
                                                            'passes': r['inline']['passes']},
                    'record_reads': [[o, w] for o, w in (r['reads'] or [])], 'writes_through': r['writes_through'] or [],
                    'loop': [[hx(a), hx(t) if t else None] for a, t in r['loop']], 'appenders': [a_j(a) for a in r['appenders']],
                    'ours_row': list(r['ours_row'][:2]) if r['ours_row'] else None, 'ours_hooks': r['hooks'], 'gap': r['ours']})
    return {'dispatch': hx(DISPATCH), 'bound': res['bound'], 'appenders_scanned': res['appenders_scanned'], 'ops': ops}


def main(argv, con):
    import argparse
    ap = argparse.ArgumentParser(prog='q rcmd', description=__doc__.split('\n')[0])
    ap.add_argument('op', nargs='?', type=int, help='one opcode')
    ap.add_argument('--handler', help='the opcodes whose case calls this function')
    ap.add_argument('--appender', help='the opcodes this function records')
    ap.add_argument('--all', action='store_true', help='every opcode (the default)')
    ap.add_argument('--gaps', action='store_true', help='only opcodes with no handler, no appender or a GAP in ours')
    ap.add_argument('--thread', action='store_true', help='only the thread-direct rows: the routines render_cmd_thread_main calls itself')
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    try:
        dbi = qdecomp.db_index()
    except Exception:  # noqa: BLE001 - names are decoration
        dbi = {}
    names = {k: v.get('name') for k, v in dbi.items() if v.get('name')}
    res = build(con, names)
    sel = res['ops']
    import q as qmod

    def addr_of(s):
        try:
            return qmod.resolve(con, s)[0]
        except Exception as ex:  # noqa: BLE001
            raise RcmdError(str(ex))
    if a.op is not None:
        sel = [r for r in sel if r['op'] == a.op]
        if not sel:
            raise RcmdError(f'opcode {a.op}: outside 0..{len(res["ops"]) - 1}')
    if a.handler:
        h = addr_of(a.handler)
        sel = [r for r in sel if r['handler'] == h or (r['inline'] and h in r['inline']['calls'])]
    if a.appender:
        f = addr_of(a.appender)
        sel = [r for r in sel if any(x['func'] == f for x in r['appenders'])]
    if a.gaps:
        sel = [r for r in sel if r['ours'] or (not r['empty'] and not r['appenders']) or (not r['empty'] and not r['handler'] and not r['inline'])]
    tsel = [] if (a.op is not None or a.appender or a.gaps) else res['thread']
    if a.handler:
        tsel = [t for t in res['thread'] if t['func'] == h]
    if a.thread:
        sel, tsel = [], res['thread']
    if a.json:
        out = to_json(dict(res, ops=sel), names)
        out['thread_direct'] = qrcmd_thread.to_json(tsel)
        print(json.dumps(out, indent=1))
        return 0
    n_app = sum(1 for r in res['ops'] if r['appenders'])
    n_empty = sum(1 for r in res['ops'] if r['empty'])
    n_gap = sum(1 for r in res['ops'] if r['ours'])
    print(f'q rcmd: {len(res["ops"])} opcodes (interpreter sub_{DISPATCH:08X}, bound {res["bound"]}; replay loop sub_{REPLAY:08X}); '
          f'{n_empty} with no case, {n_app} with an appender among the {res["appenders_scanned"]} loaders of 0x{MGR:08X}, '
          + (f'{n_gap} GAP in ours; ' if res['ours_read'] else f'ours NOT read ({REPLAY_NATIVE} missing); ') +
          f'showing {len(sel)} opcode rows + {len(tsel)} thread-direct')
    if sel or not tsel:
        print(f'{"op":>4}  {"size":<22} handler')
    for r in sel:
        for ln in row_lines(r, names):
            print(ln)
    if tsel:
        for ln in qrcmd_thread.thread_lines(tsel, names):
            print(ln)
    return 0
