r"""qreadflow_args (S112 lane FLOWARGS): what qreadflow shows of a call's arguments, and two bit idioms it decodes.

1. The registers a callee READS ON ENTRY. The decomp prints every call with the argument registers the caller still held (`r10=0x820335B4`, `r9=(in_r4 & 1)`),
   whether the callee reads them or not, so a flow reading listed leftovers as if they were inputs (sub_827D40D0). The callee's own decomp names an entry value
   `in_rN` wherever it is used before being written, so the set of `in_rN` names in the callee's lines is what it reads; an `in_rN` that only feeds an argument
   of a deeper call counts only when THAT callee reads the register (the same rule, recursive, MAX_DEPTH deep; a cycle, a depth limit, an undecodable callee or a
   virtual / indirect call keeps every argument, so the set is never smaller than the truth).
   `callee_reads(decompile)` -> f(addr) -> frozenset of 'r3' / 'f1' names, or None when the callee cannot be decoded (the caller then marks `args?`).
2. `decode_cntlz(text)`: `(rotl32(cntlzw(X),27) & 1)` and `(cntlzw(X) >> 5 & 1)` are `(X == 0)`; no other form.
3. `decode_insert(addr, val)`: `rlwimi([A],SRC,sh,mb,mb)` stored back into [A] (one destination bit) is `bit MASK = SRC bit N`; any other rlwimi stays as printed.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qdecomp_lines as dl  # noqa: E402
import qshape  # noqa: E402

MAX_DEPTH = 3
RX_IN = re.compile(r'\bin_([rf]\d+)\b')
RX_CNT_ROTL = '(rotl32(cntlzw('
RX_CNT_SHIFT = '(cntlzw('
FORMS = ((RX_CNT_ROTL, ',27) & 1)'), (RX_CNT_SHIFT, ' >> 5 & 1)'))     # (what opens the form, what follows the closing `)` of cntlzw(X))


def _split_call(rest):
    """`call#1C sub_X(r3=..)` / `if (C) tail sub_X(..)` -> (text before the argument list, name, {reg: value}) or None"""
    m = dl.CALL_RE.match(rest) or dl.TAIL_RE.match(rest)
    if not m:
        return None
    name = m.group(2)
    i = rest.index(name + '(') + len(name)
    j = qshape._paren_end(rest, i)
    if j != len(rest) - 1:
        return None
    return rest[:i], name, dl.reg_args(rest[i + 1:j])


def callee_reads(decompile):
    """decompile(addr) -> a list of decomp body lines (or raises / returns None). Returns f(addr, depth) -> frozenset of entry registers read, or None."""
    memo, busy = {}, set()

    def reads(addr, depth=MAX_DEPTH):
        if addr is None:
            return None
        if addr in memo:
            return memo[addr]
        if addr in busy or depth < 0:
            return None
        busy.add(addr)
        try:
            try:
                lines = decompile(addr)
            except Exception:                       # any failure to decode is "cannot decode", never a guess
                lines = None
            out = None
            if lines:
                out = set()
                for raw in lines:
                    s = raw.strip()
                    if not s or s.startswith(';'):
                        continue
                    m = dl.EV_RE.match(raw)
                    sc = _split_call(m.group(2).strip()) if m else None
                    if sc is None:
                        out.update(RX_IN.findall(s))
                        continue
                    head, name, args = sc
                    out.update(RX_IN.findall(head))
                    sub = dl.SUB_RE.match(name)
                    rd = reads(int(sub.group(1), 16), depth - 1) if sub else None
                    for k, v in args.items():
                        if rd is None or k in rd:
                            out.update(RX_IN.findall(v))
                out = frozenset(out)
        finally:
            busy.discard(addr)
        if depth == MAX_DEPTH:                      # only a full-depth answer is final; a shallow one may have been cut by the depth limit
            memo[addr] = out
        return out

    return lambda addr: reads(addr)


def decode_cntlz(text):
    """`(rotl32(cntlzw(X),27) & 1)` and `(cntlzw(X) >> 5 & 1)` -> `(X == 0)` (balanced X); anything else is left as printed"""
    pos = 0
    while True:
        found = [(text.find(t, pos), t, tail) for t, tail in FORMS if text.find(t, pos) >= 0]
        if not found:
            return text
        i, t, tail = min(found)
        p = i + len(t) - 1                          # the `(` after cntlzw
        e = qshape._paren_end(text, p)
        if e > 0 and text.startswith(tail, e + 1):
            text = text[:i] + '(%s == 0)' % text[p + 1:e] + text[e + 1 + len(tail):]
            pos = i
        else:
            pos = i + 1


def decode_insert(addr, val):
    """the stored value `rlwimi([addr],SRC,sh,mb,me)` with ONE destination bit (mb == me) -> (text, True): `bit 0x200000 = r4 bit 0`; else (val, False)"""
    if not val.startswith('rlwimi(') or qshape._paren_end(val, 6) != len(val) - 1:
        return val, False
    parts = dl.split_top(val[7:-1])
    if len(parts) != 5 or parts[0].strip() != '[%s]' % addr:
        return val, False
    try:
        sh, mb, me = (int(x.strip(), 0) for x in parts[2:])
    except ValueError:
        return val, False
    if not (0 <= sh < 32 and 0 <= mb == me < 32):
        return val, False
    src = qshape._fld(parts[1].strip())
    if not re.match(r'^(?:[rf]\d+|\[[^\]]*\])$', src):
        src = '(%s)' % src
    return 'bit 0x%X = %s bit %d' % (1 << (31 - mb), src, (31 - mb - sh) % 32), True
