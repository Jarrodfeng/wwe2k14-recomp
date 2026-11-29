r"""qreadaccessor (S112 lane FUNCREAD): accessor shapes READ FROM THE DECOMP, so a small function whose effect the decomp states in full needs no model.

Jarrod, 2026-11-29: "100% read as token efficient and quickly as possible". Two code-first batches showed it: a D3D getter that packs four floats from
+10464..+10476 into a colour, a setter that remaps a nibble and sets dirty bit 56: the labeller scripted 71 of 78 answers from the decomp's own field /
constant lines. qshape (SHAPECLASS) stops at the plain getter / setter / forwarder; everything with a mask, a shift, a read-modify-write, a guard falls to
`logic`. This module takes exactly those `logic` functions and names the ones whose whole effect is on the page.

An ACCESSOR is a function (decomp text of qdecomp, read back as events by qdecomp_lines.parse_fx) with ALL of:
  - no loop, no stack use (`local[`), no call of any kind (call, tail call, vcall), no switch, no statement the decomp marks `not modelled` / `simplified`;
  - every load and store has an address the reader reduced (field of an argument / of a global / of a loaded pointer);
  - at most MAX_CONDS distinct conditions (a single path, or one guard), at most MAX_INSNS instructions, at most MAX_EFFECTS loads + stores;
  - an effect to state: a store, or a returned value that is computed from what it loaded (otherwise it is a stub / a constant, qshape's classes).
Shapes (class names; `-guard` = one condition decides, the condition is in the detail):
  acc-get        no store: loads fields and returns them, a mask / shift / rotate / float pack or unpack of them, or the address of a field
  acc-get-guard  the same, with one condition (a null test of a pointer chain, a compare)
  acc-set        stores: a field remap (bit insert, nibble, mask, or), a dirty-bit set (`| 0x..`), a constant store, a store of an argument computed on a field
  acc-set-guard  the same, with one condition
The detail is the decomp's own facts in one line: the fields read (`r3+10544 u32`), the stores (`r3+10548 u32 = rlwimi(..,29,0,2)`), the guard, the returned
value. The tool reading (qreadcode.tool_reading) quotes it in `because:`; the model is `tool`, confidence medium at most, and it states HOW the data moves, never
why (the reading's `missing:` says so). A function with a loop or any call is never an accessor (qshape logic stays logic).
AccShaper = qshape.Shaper that answers an accessor shape where qshape says `logic`.
S112 TOOLREAD2: shape_of also answers a FLOW shape (qreadflow.py: a loop-free function of a few conditions and at most two calls, rendered whole from its
decomp) where qshape says logic / predicate / map and no accessor shape fits. ACC holds both kinds, so every consumer that counts an accessor as read by
tool (qreadcode.is_trivial, qreadfunc.share_of, qreadparts, qreadrole_extra, qreadunseen) counts a flow function the same way.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qdecomp_lines as dl  # noqa: E402
import qshape  # noqa: E402
import qreadflow  # noqa: E402

ACC = ('acc-get', 'acc-get-guard', 'acc-set', 'acc-set-guard') + qreadflow.FLOW      # the classes read by tool: accessors and (S112 TOOLREAD2) flow functions
FLOW_FROM = ('logic', 'predicate', 'map')          # the qshape classes a flow rendering may replace (a predicate's detail has the constants, not each path's result)
MAX_CONDS = 1
MAX_INSNS = 48
MAX_EFFECTS = 12
NOT_REDUCED = ('not modelled', '?(simplified', '?carry', 'switch (')
RX_BITS = re.compile(r'rlwimi|rlwinm|rotl32|rldic|<<|>>| & | \| |\bcntlz')
RX_DETAIL_CAP = 300


def _cap(t, n):
    return t if len(t) <= n else t[:n - 3] + '...'


def classify(d):
    """the accessor Shape of a decompile() dict {name, addr, insns, lines}, or None when it is not one (the rules: the module docstring)"""
    lines = d['lines']
    if any('do {' in l or 'loop back' in l or 'loop head' in l or 'local[' in l for l in lines):
        return None
    text = '\n'.join(lines)
    if any(m in text for m in NOT_REDUCED):
        return None
    fx = dl.parse_fx(d['addr'], lines)
    ev = fx.events
    if any(e['k'] in ('C', 'TAIL', 'V') for e in ev):
        return None
    if any(e['k'] == 'O' and not (e['text'].startswith('goto ') or qshape.RX_IFGOTO.match(e['text'])) for e in ev):
        return None
    if any(e['k'] in ('R', 'W') and 'addr' not in e for e in ev):
        return None
    R = [e for e in ev if e['k'] == 'R']
    W = [e for e in ev if e['k'] == 'W']
    RET = [e for e in ev if e['k'] == 'RET']
    conds = list(dict.fromkeys(qshape._conds(lines, fx)))
    insns = d.get('insns') or 0
    if len(conds) > MAX_CONDS or insns > MAX_INSNS or len(R) + len(W) > MAX_EFFECTS or not RET or len(RET) > 3:
        return None
    rets = [qshape._ret_text(e) for e in RET]
    if not W and not any(('[' in r or 'in_r' in r) and r.replace('r3=', '').strip() not in ('in_r3', '0', '1') for r in rets):
        return None                                           # nothing computed from a load: a stub / a constant (qshape's own classes)
    reads = list(dict.fromkeys('%s %s' % (qshape._fld(e['addr']), e['w']) for e in R))
    writes = list(dict.fromkeys('%s %s = %s' % (qshape._fld(e['addr']), e['w'], qshape._fld(e['val'])) for e in W))
    parts = []
    if reads:
        parts.append('reads ' + qshape._more(reads, 6))
    if writes:
        parts.append('stores ' + qshape._more(writes, 5))
    if conds:
        parts.append('guard if (%s)' % qshape._fld(conds[0]))
    parts.append('returns ' + qshape._more(list(dict.fromkeys(qshape._fld(r) for r in rets)), 3))
    tags = []
    if any(e['w'] in ('f32', 'f64') or e['dest'].startswith('f') for e in R) or any(e['w'] in ('f32', 'f64') for e in W):
        tags.append('float')
    if RX_BITS.search(' '.join(e['val'] for e in W) + ' ' + ' '.join(rets)):
        tags.append('bit ops')
    cls = 'acc-%s%s' % ('set' if W else 'get', '-guard' if conds else '')
    return qshape.Shape(cls, _cap('; '.join(parts) + ('; ' + ', '.join(tags) if tags else ''), RX_DETAIL_CAP))


def shape_of(d, reads=None):
    """qshape's shape of a decompile() dict, with an accessor shape in place of `logic` where this module names one, else (S112 TOOLREAD2) a flow shape
    (qreadflow.classify) in place of logic / predicate / map where the decomp renders whole"""
    s = qshape.classify(d)
    if s.cls == 'logic':
        a = classify(d)
        if a is not None:
            return a
    if s.cls in FLOW_FROM:
        f = qreadflow.classify(d, reads)
        if f is not None:
            return f
    return s


class AccShaper(qshape.Shaper):
    """qshape.Shaper whose shape() also answers the accessor shapes (the one decompile per function is the shaper's)"""

    def shape(self, addr):
        if addr in self.memo:
            return self.memo[addr]
        import qdecomp
        if getattr(self, 'reads', None) is None:      # S112 FLOWARGS: the registers a callee reads on entry (one memo for this shaper)
            import qreadflow_args
            self.reads = qreadflow_args.callee_reads(lambda a: qdecomp.decompile(self.con(), a)['lines'])
        try:
            r = shape_of(qdecomp.decompile(self.con(), addr), self.reads)
        except (qdecomp.DecompError, OSError, ValueError, KeyError, IndexError):
            r = None
        self.memo[addr] = r
        return r
