r"""qreadflow (S112 lane TOOLREAD2): a small branched function READ WHOLE FROM ITS DECOMP, rendered as the decomp's own steps, so it needs no model.

Jarrod, 2026-11-29: "Tool reading more sounds good and token effecient just make sure it sets us up well too". qshape names the plain shapes and qreadaccessor
the call-free functions with at most one condition; a predicate of two tests, a guarded tail call, a destructor that frees one buffer and a second one when a
flag bit is set all stay `logic` (or a `predicate` whose detail lists the tested constants but not which result each path returns), though their decomp states
their whole effect in a few lines. This module renders exactly those functions as the decomp's steps in program order inside their `if` blocks, and refuses
every function it cannot render completely.

A FLOW function is a decomp (qdecomp text, read back as events by qdecomp_lines.parse_fx) with ALL of:
  - every body line is one the renderer knows: a block label, an `if (C) {   // +N, skips to|else @X` frame, `} else {`, `}`, an event `+N ...`, or a join
    (`one of:`) of a FLOAT register whose every value is its entry value or a callee's (f1 is never written here: the reading says so);
  - no loop, no stack use, no switch, no goto, no join of an integer register, no named definition (`NAME@LOC = EXPR`), no `?` mark (simplified / opaque /
    carry), no condition on a condition register (`cr0.lt`), no statement the reader does not reduce, every load / store at a reduced address;
  - no field is named again after a store to it or after a call (the decomp names a value by the address it was loaded from, not by its version: `[r3+104]`
    after `[r3+104] = ..` or after a call that may change it would be ambiguous);
  - at most MAX_CONDS distinct conditions, MAX_CALLS calls (call, tail, vcall), MAX_INSNS instructions, MAX_STEPS rendered steps, at least one return / tail;
  - the whole rendering fits in CAP characters: a function whose rendering would be cut is NOT a flow function (a reading is never truncated).
The rendering (`steps:`) is the decomp's code, forward only: `if (C) { .. }` blocks as the decomp nests them (an empty block is dropped, an empty then-part
with an else becomes `if (!(C))`), each step where it stands, the first return / tail that runs ends the function. Loads are not steps: `reads` lists the fields,
each value appears where it is used. Call arguments equal to the entry register (`r5=r5`) are folded into `rN.. passed through`.
The nesting is kept on purpose: it is the reading form (qdecomp_lines.parse_fx gives each event the OR of the paths that reach it since S111 PARSEFX;
before it, the guard after two nested then-blocks that return and skip to the same label was wrong, sub_828ED218, TOOLREAD2), so this module never renders flat guards.
Classes: flow-ret (no store, no call: a decision that returns values), flow-set (stores, no call), flow-call (one or two calls). The tool reading quotes the
rendering in `because:`; what it leaves open is why (the game meaning of the fields and constants) and, for flow-call, what each callee does (its own reading).
Not here (TOOLREAD2 rejected them): a jump table (its cases are blocks a one-line rendering cannot name), a loop / table walk (the decomp's loop condition is a
`?(simplified` mark, so the bound is not on the page), a function of three or more calls (an orchestrator: its meaning is in the callees).
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qdecomp_lines as dl  # noqa: E402
import qshape  # noqa: E402
import qreadflow_args as qa  # noqa: E402

FLOW = ('flow-ret', 'flow-set', 'flow-call')
MAX_CONDS = 4
MAX_CALLS = 2
MAX_INSNS = 64
MAX_STEPS = 10
CAP = 400
RX_LABEL = re.compile(r'^@[0-9A-F]{8}  \[listing :\d+\]$')
RX_IF = re.compile(r'^if \((.*)\) \{   // \+[0-9A-F]+, (?:skips to|else) @[0-9A-F]{8}$')
RX_FPHI = re.compile(r'^(f\d+)@[0-9A-F+\-]+ = one of: (.*)$')
RX_LOAD = re.compile(r'^[rf]\d+ = \w+ \[')
RX_CALL = re.compile(r'^(?:if \(.*?\) )?(?:call#|tail |vcall#)')
RX_CR = re.compile(r'\bcr\d')
RX_FRET = re.compile(r'^ret#[0-9A-F]+\.(f\d+)$')
OPEN, ELSE, CLOSE = 'open', 'else', 'close'


def _fpass(reg, v):
    """v is the entry value of float register reg or a callee's same register (this function never writes it)"""
    v = v.strip()
    m = RX_FRET.match(v)
    return v == 'in_' + reg or bool(m and m.group(1) == reg)


def _bracket_key(rest, i):
    j = dl.match_bracket(rest, i)
    return rest[i:j + 1] if j > 0 else None


def _scan(lines):
    """-> (tokens, float join names) or None: the body as [(OPEN, cond) | (ELSE,) | (CLOSE,) | ('ev', text)] when every line is a known form and no value is
    named again after a store to it or a call (the rules: the module docstring)"""
    toks, fphis, loaded, stale = [], set(), set(), set()
    for raw in lines:
        s = raw.strip()
        if not s or s.startswith(';'):
            continue
        if '?' in s or 'not modelled' in s or RX_CR.search(s) or any(k in s for k in stale):
            return None
        if RX_LABEL.match(s):
            continue
        if s == '}':
            toks.append((CLOSE,))
            continue
        if s == '} else {':
            toks.append((ELSE,))
            continue
        m = RX_IF.match(s)
        if m:
            toks.append((OPEN, m.group(1)))
            continue
        m = RX_FPHI.match(s)
        if m:
            items = dl.PHI_ITEM_RE.findall(m.group(2))
            if not items or not all(_fpass(m.group(1), v) for _l, v in items):
                return None
            fphis.add(s.split(' = ')[0])
            continue
        m = dl.EV_RE.match(raw)
        if not m:
            return None
        rest = m.group(2).strip()
        if dl.DEF_RE.match(rest):
            return None
        if RX_LOAD.match(rest):
            k = _bracket_key(rest, rest.index('['))
            if k is None:
                return None
            loaded.add(k)
        elif rest.startswith('['):
            k = _bracket_key(rest, 0)
            if k is None:
                return None
            stale.add(k)
        elif RX_CALL.match(rest):
            stale |= loaded
        toks.append(('ev', rest))
    return toks, fphis


def _open_of_last(text):
    """index of the `(` that opens the argument list ending the text, -1 when the text does not end in one (an argument that is itself `(a & 1)` is inside it)"""
    if not text.endswith(')'):
        return -1
    d = 0
    for j in range(len(text) - 1, -1, -1):
        d += (text[j] == ')') - (text[j] == '(')
        if d == 0:
            return j
    return -1


def _args(text, rd=None, mark=False):
    """`call#1C sub_X(r3=in_r3, r4=in_r4, r5=1)` -> `call#1C sub_X(r3=r3, r5=1; r4 passed through)`: entry registers passed on unchanged are folded.
    rd (S112 FLOWARGS): the registers the callee reads on entry (qreadflow_args.callee_reads): only those are shown, a leftover register is not an input;
    mark: the callee could not be decoded, every argument stays and the list says `args?`"""
    i = _open_of_last(text)
    if i < 0:
        return qshape._fld(text)
    args = dl.reg_args(text[i + 1:-1])
    if not args:
        return qshape._fld(text)
    if rd is not None:
        args = {k: v for k, v in args.items() if k in rd}
    keep = ['%s=%s' % (k, qshape._fld(v)) for k, v in args.items() if v != 'in_' + k or k == 'r3']
    same = [k for k, v in args.items() if v == 'in_' + k and k != 'r3']
    inner = ', '.join(keep) + ('; %s passed through' % ' '.join(same) if same else '') + ('; args?' if mark else '')
    return qshape._fld(text[:i]) + '(' + inner + ')'


def _ret_text(e, fphis):
    keep, drop = [], False
    for k, v in e['vals'].items():
        if v in fphis or (k.startswith('f') and _fpass(k, v)):
            drop = True
            continue
        keep.append('%s=%s' % (k, qshape._fld(v)))
    return ('if (%s) ' % qshape._fld(e['cond']) if e.get('cond') else '') + 'return ' + (', '.join(keep) or 'nothing'), drop


def _prune(toks):
    """drop empty blocks: `if (C) { }` goes, `if (C) { } else { X }` becomes `if (!(C)) { X }`, `} else { }` becomes `}`"""
    changed = True
    while changed:
        changed = False
        for i in range(len(toks) - 1):
            a, b = toks[i], toks[i + 1]
            if a[0] == OPEN and b[0] == CLOSE:
                del toks[i:i + 2]
                changed = True
                break
            if a[0] == OPEN and b[0] == ELSE:
                toks[i:i + 2] = [(OPEN, '!(%s)' % a[1])]
                changed = True
                break
            if a[0] == ELSE and b[0] == CLOSE:
                toks[i:i + 2] = [(CLOSE,)]
                changed = True
                break
    return toks


def _join(toks):
    out = ''
    for t in toks:
        if t[0] == OPEN:
            out += 'if (%s) { ' % qshape._fld(t[1])
        elif t[0] == ELSE:
            out = out.rstrip('; ') + ' } else { '
        elif t[0] == CLOSE:
            out = out.rstrip('; ') + ' }; '
        else:
            out += t[1] + '; '
    return out.rstrip('; ').strip()


def classify(d, reads=None):
    """the flow Shape of a decompile() dict {addr, insns, lines}, or None when it is not one (the rules: the module docstring).
    reads (S112 FLOWARGS): addr -> the registers that function reads on entry, or None when it cannot be decoded (qreadflow_args.callee_reads); with it a call
    shows only the registers its callee reads, `args?` when the callee is unknown; without it every printed argument is listed as before"""
    lines = d['lines']
    if any('do {' in l or 'loop back' in l or 'loop head' in l or 'local[' in l or 'switch (' in l or 'goto ' in l for l in lines):
        return None
    if (d.get('insns') or 0) > MAX_INSNS:
        return None
    sc = _scan(lines)
    if sc is None:
        return None
    toks, fphis = sc
    fx = dl.parse_fx(d['addr'], lines)
    evs = [t for t in toks if t[0] == 'ev']
    if fx.defs or len(fx.events) != len(evs) or any(e['k'] == 'O' for e in fx.events) or any(e['k'] in ('R', 'W') and 'addr' not in e for e in fx.events):
        return None
    calls = [e for e in fx.events if e['k'] in ('C', 'TAIL', 'V')]
    W = [e for e in fx.events if e['k'] == 'W']
    ends = [e for e in fx.events if e['k'] in ('RET', 'TAIL') or (e['k'] == 'V' and 'tail *' in e['text'])]
    conds = list(dict.fromkeys(qshape._conds(lines, fx)))
    if len(conds) > MAX_CONDS or len(calls) > MAX_CALLS or not ends:
        return None
    out, dropped, k, nsteps = [], False, 0, 0
    for t in toks:
        if t[0] != 'ev':
            out.append(t)
            continue
        e = fx.events[k]
        k += 1
        if e['k'] == 'R':
            continue
        nsteps += 1
        if e['k'] == 'W':
            bit, ok = qa.decode_insert(e['addr'], e['val'])
            if ok:
                out.append(('ev', '[%s] %s (other bits kept, %s)' % (qshape._fld(e['addr']), bit, e['w'])))
            else:
                out.append(('ev', '[%s] = %s (%s)' % (qshape._fld(e['addr']), qshape._fld(e['val']), e['w'])))
        elif e['k'] == 'RET':
            txt, dr = _ret_text(e, fphis)
            dropped = dropped or dr
            out.append(('ev', txt))
        else:
            rd = reads(e['target']) if reads is not None and e.get('target') is not None else None
            out.append(('ev', _args(e['text'], rd, reads is not None and rd is None)))
    if nsteps > MAX_STEPS:
        return None
    rds = list(dict.fromkeys('%s %s' % (qshape._fld(e['addr']), e['w']) for e in fx.events if e['k'] == 'R'))
    cls = 'flow-call' if calls else ('flow-set' if W else 'flow-ret')
    detail = '%ssteps: %s%s' % ('reads ' + ', '.join(rds) + '; ' if rds else '', qa.decode_cntlz(_join(_prune(out))), '; f1 never written here' if dropped else '')
    if len(detail) > CAP:
        return None
    return qshape.Shape(cls, detail)
