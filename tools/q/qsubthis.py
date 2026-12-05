r"""qsubthis (S112 lane SUBTHIS): where a vtable slot function's `this` really points, written on the function wherever q shows it to a reader.

Why: a function in the vtable of a SUB-OBJECT (a table the owner's constructor stores at owner+N, not at +0) receives r3 = owner+N. The code-first sheets
said "vtable X slot k" and no more, so readers of the RENDER100 deep pass gave its field offsets relative to the OUTER object (Opus checkers, 4 units:
25475 sub_8334F998 is slot +12 of 0x821B5CF4, which sub_8334E578 stores at +28, so every offset was 28 too low; 9671 SM+20; 9704 panel+44; 10017
sub_828C3120 runs on the mixin at this+28). So the function gets ONE line per (owner, offset):

    receives this = vt 0x821B5D30 object + 28 (vtable 0x821B5CF4 stored at +28 by sub_8334E578, sub_8334E7E8): its [in_r3+K] is that object's +(28+K)

and, when a constructor also stores the same table at +0 of an object of its own, `... also this = its own object (vtable 0x... stored at +0 by sub_X)`.
Several owners / offsets: one line each. None known: nothing is written.

The facts are the field index's and the code index's, never decomp text: qfactkey.IndexFacts (S111 lane B, the EMBED rows): the vtables that hold the
function (slot_types = `q vtable --of`, at most 3), the constructors / destructors of the owner type that store the table at a0+K (K != 0) from a flow-sure
lis+addi of the table address (derive_ctor: the field index's `rows` + `ctors` and the listing's vptr_source), and the field index's `ctors` for the +0 case.

Applied at the reader-facing points only (the pattern of qcallgloss.py):
  qreadcodefirst.compose   every code-first sheet: under each decomp block's `-- sub_X (N B)` line, else under the function's header line in the facts block
  qreadtopup.compose       the top-up sheets (the same `-- sub_X` blocks)
  qdecomp.main             `q decomp` (printed text, not --json): under the header line
  q.py print_fn            `q fn`: after the vtable slot lines
qdecomp.run, qsheet.build, qreaddeep.deep_block stay bare (other tools parse them). annotate() is idempotent.

Selftest: py -I tools\q\qsubthis_selftest.py
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

TAG = 'receives this = '
LINE = TAG + '%s + %d (vtable 0x%08X stored at +%d by %s): its [in_r3+K] is that object\'s +(%d+K)'
OWN = TAG + 'also its own object (vtable 0x%08X stored at +0 by %s)'
BLOCK = re.compile(r'^-- sub_([0-9A-F]{8}) \(')
HDR = re.compile(r'^([0-9A-F]{8}) \d+B \d+i')
MAX_NAMES = 4


class IndexSrc:
    """the real indexes, through qfactkey.IndexFacts (read-only); every answer cached"""

    def __init__(self):
        import qfactkey
        self.ix = qfactkey.IndexFacts()
        self._st, self._emb, self._own, self._cls = {}, {}, {}, {}

    def slot_types(self, f):
        if f not in self._st:
            self._st[f] = self.ix.slot_types(f)
        return self._st[f]

    def embeds(self, inner):
        """[{outer, off, inner, ctor, store}]: the constructors / destructors of an owner type that store the table inner at a0+off (off != 0)"""
        if inner not in self._emb:
            self._emb[inner] = self.ix.embeds(inner=inner)
        return self._emb[inner]

    def own_ctors(self, inner):
        """the functions the field index records storing inner at a0+0 (its constructors / destructors)"""
        if inner not in self._own:
            self._own[inner] = sorted(f for (f,) in self.ix.fcon.execute('select func from ctors where vt=?', (inner,)))
        return self._own[inner]

    def class_name(self, vt):
        if vt not in self._cls:
            r = self.ix.icon.execute('select c.name from rtti_vtable v join rtti_class c on c.td=v.td where v.vt=?', (vt,)).fetchone()
            self._cls[vt] = r[0] if r else None
        return self._cls[vt]


SRC = None       # the source annotate() uses when none is given; the selftest plants its own


def _src():
    global SRC
    if SRC is None:
        try:
            SRC = IndexSrc()
        except Exception:  # noqa: BLE001 - no field index / code index on this machine: nothing is known, so nothing is written
            SRC = False
    return SRC


def _names(fs):
    fs = sorted(set(fs))
    return ', '.join('sub_%08X' % f for f in fs[:MAX_NAMES]) + (' +%d more' % (len(fs) - MAX_NAMES) if len(fs) > MAX_NAMES else '')


def lines_for(func, src=None):
    """-> the `receives this = ...` lines of function func (no indent); [] when it is no slot of a table stored at a non-zero offset"""
    src = src if src is not None else _src()
    if not src:
        return []
    out, seen = [], set()
    for inner in src.slot_types(func):
        groups = {}
        for e in src.embeds(inner):
            if e['inner'] == inner and e['off']:
                groups.setdefault((e['outer'], e['off']), set()).add(e['ctor'])
        if not groups:
            continue
        for (outer, off), ctors in sorted(groups.items()):
            if (outer, off, inner) in seen:
                continue
            seen.add((outer, off, inner))
            cls = src.class_name(outer)
            owner = 'vt 0x%08X object%s' % (outer, (' (%s)' % cls) if cls else '')
            out.append(LINE % (owner, off, inner, off, _names(ctors), off))
        own = src.own_ctors(inner)
        if own:
            out.append(OWN % (inner, _names(own)))
    return out


def annotate(text, src=None):
    """a sheet text with the `receives this` lines: under each `-- sub_X (N B)` decomp block line, and in the facts block under the header line (and its
    `vslot` lines) of a function that has no decomp block in the text. Idempotent."""
    if TAG in text:
        return text
    src = src if src is not None else _src()
    if not src:
        return text
    lines = text.split('\n')
    blocked = {int(m.group(1), 16) for m in (BLOCK.match(ln) for ln in lines) if m}
    out, pending = [], None
    for ln in lines:
        if pending is not None and not ln.startswith(' vslot '):
            out += [' ' + x for x in pending]
            pending = None
        out.append(ln)
        m = BLOCK.match(ln)
        if m:
            out += ['  ' + x for x in lines_for(int(m.group(1), 16), src)]
            continue
        m = HDR.match(ln)
        if m and int(m.group(1), 16) not in blocked:
            got = lines_for(int(m.group(1), 16), src)
            pending = got or None
    if pending:
        out += [' ' + x for x in pending]
    return '\n'.join(out)


def after_header(text, func, src=None):
    """`q decomp` text: the lines under its first line (the header)"""
    if TAG in text:
        return text
    got = lines_for(func, src)
    if not got:
        return text
    head, sep, rest = text.partition('\n')
    return head + '\n' + '\n'.join('  ' + x for x in got) + (sep + rest if sep else '')
