r"""qshape (S111 lane SHAPECLASS): the shape of a small game function, decided mechanically from `q decomp`, so a deep-read labeller spends thought only on logic.

    py tools/q/qshape.py sub_X [sub_Y ...] [--json]          one `shape:` line per function (and the class counts when several)

Input = the decomp cache entry (qdecomp.decompile: `lines` + `summary`) read back as events by qdecomp_lines.parse_fx (the same text a person reads; no
analysis of the listing is added). Classes, tested in this order, each with its evidence:

  jump-table  an indexed branch (`switch (ctr) -> targets`): the entry and distinct-target counts
  stub        no store, call or field load, no condition: returns a constant, nothing, an argument or this
  forwarder   one callee only (a tail call, or call + `return` of its result; or a vtable call), no condition; the argument changes and any constant
              stores are listed (a plain this-adjust thunk shows `r3=r3-28`)
  getter      loads only (no store, call or condition; at most a pointer load then a field load) and returns what it loaded
  setter      stores of an argument / constant / a plain loaded field (a copy), no condition, no call
  reset       two or more stores, every value a constant (the field list)
  predicate   compares only (no store, no call), returns a bool / the compare result; the constants per field are listed (== and != both count as
              "tested against": the printed `if` is the skip condition, so its polarity says nothing about the function)
  map         compares only, returns constants that are not all 0/1 (a value lookup by field / argument)
  logic       everything else (loops, stack use, calls with work around them, anything the text reader cannot reduce)

`mech` = the class decides the function without reading its body: every class but logic; a jump-table only when its cases do no store and no call.
A function qdecomp cannot build has no shape (None).
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qdecomp_lines as dl  # noqa: E402

CLASSES = ('jump-table', 'stub', 'forwarder', 'getter', 'setter', 'reset', 'predicate', 'map', 'logic')
MAX_INSNS = 100          # a compare-only function above this is read, not labelled
MAX_CONDS = 12
RX_NUM = re.compile(r'^-?(?:0x[0-9A-Fa-f]+|\d+)$')
RX_FLT = re.compile(r'^-?[0-9][0-9a-fA-Fx.e+\-]*(?: \([^)]*\))?(?:\[0x[0-9A-F]+\])?$')
RX_ARG = re.compile(r'^in_[rf]\d+$')
RX_CMP = re.compile(r'^(.*?) (==|!=|<=u|>=u|<u|>u|<=|>=|<|>) (-?0x[0-9A-Fa-f]+|-?\d+)$')
RX_CMPRET = re.compile(r'^(?:subfe\(.*\)|\(rotl32\(cntlzw\(.*\),27\) & 1\)|\(.* (?:==|!=|<u|>u|<=u|>=u|<|>|<=|>=) .*\))$')    # the whole value is a compare result
RX_CTR = re.compile(r'\bbd[nz]')
RX_IFGOTO = re.compile(r'^if \((.*)\) goto @[0-9A-F]{8}')
RX_IFOPEN = re.compile(r'^\s*if \((.*)\) \{')
RX_PLAIN = re.compile(r'^\[([^\[\]]+)\]$')


class Shape:
    def __init__(self, cls, detail='', mech=None):
        self.cls, self.detail = cls, detail
        self.mech = (cls != 'logic') if mech is None else mech

    def line(self):
        return 'shape: %s%s' % (self.cls, ' (%s)' % self.detail if self.detail else '')

    def __repr__(self):
        return self.line()


def _fld(a):
    """in_r3+16 -> r3+16"""
    return re.sub(r'\bin_([rf]\d+)', r'\1', a)


def _const(v):
    v = v.strip()
    return bool(RX_NUM.match(v) or RX_FLT.match(v))


def _paren_end(s, i):
    """index of the `)` closing the `(` at s[i], -1 when it does not close"""
    d = 0
    for j in range(i, len(s)):
        if s[j] == '(':
            d += 1
        elif s[j] == ')':
            d -= 1
            if d == 0:
                return j
    return -1


def _changed_args(args):
    """{'r3': 'in_r3-28', 'r4': 'in_r4'} -> ['r3=r3-28'] (an argument passed through unchanged is not a change)"""
    return ['%s=%s' % (k, _fld(v)) for k, v in args.items() if v != 'in_' + k]


def _vcall_parts(text):
    """`vcall#X *(target)(args)` / `tail *(target)(args)` -> (target, {reg: val})"""
    i = text.index('*(') + 1
    j = _paren_end(text, i)
    k = text.find('(', j)
    e = _paren_end(text, k) if k > 0 else -1
    return text[i + 1:j], dl.reg_args(text[k + 1:e] if e > 0 else '')


def _conds(lines, fx):
    """every condition text of the body: structural `if (c) {`, `if (c) goto`, conditional return / tail"""
    out = []
    for l in lines:
        m = RX_IFOPEN.match(l)
        if m:
            out.append(m.group(1))
    for e in fx.events:
        if e['k'] == 'O':
            m = RX_IFGOTO.match(e['text'])
            if m:
                out.append(m.group(1))
        elif e.get('cond'):
            out.append(e['cond'])
        elif e['k'] == 'V':
            m = re.match(r'^if \((.*?)\) tail \*', e['text'])
            if m:
                out.append(m.group(1))
    return out


def _atoms(cond):
    """the `lhs OP const` atoms of a condition (split on && / ||, outer parens and `!` stripped) -> [(lhs, op, const)]"""
    out = []
    for piece in re.split(r'\s*(?:&&|\|\|)\s*', cond):
        p = piece.strip()
        while p.startswith('!') or (p.startswith('(') and p.endswith(')') and _paren_end(p, 0) == len(p) - 1):
            p = p[1:].strip() if p.startswith('!') else p[1:-1].strip()
        m = RX_CMP.match(p)
        if m:
            out.append((m.group(1).strip(), m.group(2), m.group(3)))
    return out


def _pred_detail(conds, widths):
    """`r3+28 u16 in {7017,7018}; r3+36 u32 >=u 1 <=u 4`: per compared expression the constants it is tested against"""
    by = {}
    for c in conds:
        for lhs, op, k in _atoms(c):
            by.setdefault(lhs, []).append((op, k))
    parts = []
    for lhs, oc in by.items():
        inner = lhs[1:-1] if lhs.startswith('[') and lhs.endswith(']') else lhs
        name = _fld(inner) + (' ' + widths[inner] if inner in widths else '')
        eq = [k for op, k in oc if op in ('==', '!=')]
        rel = ['%s %s' % (op, k) for op, k in oc if op not in ('==', '!=')]
        bits = (['in {%s}' % ','.join(dict.fromkeys(eq))] if eq else []) + ([' '.join(dict.fromkeys(rel))] if rel else [])
        parts.append('%s %s' % (name, ' '.join(bits)))
    if not parts:
        return ''
    return '; '.join(parts[:4]) + ('; +%d more' % (len(parts) - 4) if len(parts) > 4 else '')


def _ret_text(e):
    return ' '.join('%s=%s' % (k, _fld(v)) for k, v in e['vals'].items()) or 'nothing'


def _more(items, n):
    return ', '.join(items[:n]) + ('; +%d more' % (len(items) - n) if len(items) > n else '')


def classify(d):
    """the shape of a decompile() dict {name, addr, insns, lines, summary}"""
    lines = d['lines']
    if any('do {' in l or 'loop back' in l or 'loop head' in l or 'local[' in l for l in lines):
        return Shape('logic', 'loop or stack use')
    fx = dl.parse_fx(d['addr'], lines)
    ev = fx.events
    if any(e['k'] == 'O' and not (e['text'].startswith('goto ') or RX_IFGOTO.match(e['text']) or e['text'].startswith('switch (')) for e in ev):
        return Shape('logic', 'a statement the reader does not reduce')
    if any(e['k'] in ('R', 'W') and 'addr' not in e for e in ev):
        return Shape('logic', 'a load / store the reader does not reduce')
    sw = [e for e in ev if e['k'] == 'O' and e['text'].startswith('switch (')]
    R = [e for e in ev if e['k'] == 'R']
    W = [e for e in ev if e['k'] == 'W']
    C = [e for e in ev if e['k'] in ('C', 'TAIL', 'V')]
    RET = [e for e in ev if e['k'] == 'RET']
    conds = _conds(lines, fx)
    widths = {e['addr']: e['w'] for e in R}
    image_only = all(e['text'].rstrip().endswith('(image)') for e in R)
    rets = [e['vals'].get('r3', e['vals'].get('f1', '')) for e in RET]
    one_ret = len(RET) == 1 and not RET[0].get('cond')

    if sw:
        m = re.findall(r'@([0-9A-F]{8})', sw[0]['text'])
        ctr = re.match(r'^switch \((.*)\) ->', sw[0]['text'])
        pure = not W and not any(e['k'] == 'C' or (e['k'] == 'V' and e['text'].startswith('vcall')) for e in C)
        return Shape('jump-table', '%s%d entries, %d distinct targets%s' % ('on %s; ' % _fld(ctr.group(1)) if ctr else '', len(m), len(set(m)),
                                                                            '' if pure else '; cases store or call'), mech=pure)
    if len(C) > 1:
        return Shape('logic', '%d calls' % len(C))
    if not W and not C and not conds and (not R or image_only):
        if one_ret:
            return Shape('stub', 'returns %s' % _ret_text(RET[0]))
        return Shape('logic', 'no body events')
    if C:
        c = C[0]
        if conds or len(R) > 2:
            return Shape('logic', 'call with branches or many loads')
        stores = []
        for w in W:
            if not (_const(w['val']) or RX_ARG.match(w['val'])):
                return Shape('logic', 'call with stores of computed values')
            stores.append('%s %s=%s' % (_fld(w['addr']), w['w'], _fld(w['val'])))
        if c['k'] == 'V':
            tgt, args = _vcall_parts(c['text'])
            callee, tail = 'via *(%s)' % _fld(tgt), c['text'].lstrip().startswith('tail')
        else:
            callee, args, tail = c['name'], c['args'], c['k'] == 'TAIL'
        if not tail and not (len(RET) == 1 and all(v == 'ret#%X' % c['off'] for v in RET[0]['vals'].values())):
            return Shape('logic', 'call with work around it')
        ch = _changed_args(args)
        return Shape('forwarder', '%s %s%s%s' % ('tail' if tail else 'call+return', callee, '; arg changes: ' + ' '.join(ch) if ch else '; args passed through',
                                                '; stores ' + ', '.join(stores) if stores else ''))
    if not W and not conds and R:
        v = rets[0] if one_ret else ''
        m = RX_PLAIN.match(v)
        if len(R) <= 2 and m and m.group(1) in widths:
            return Shape('getter', '%sload %s %s; returns it' % ('chained ' if len(R) == 2 else '', _fld(m.group(1)), widths[m.group(1)]))
    if W and not conds:
        if not one_ret and RET:
            return Shape('logic', 'stores with branches')
        copies = {e['addr'] for e in R}
        flds, vals = [], []
        for w in W:
            v = w['val']
            m = RX_PLAIN.match(v)
            if not (_const(v) or RX_ARG.match(v) or (m and m.group(1) in copies)):
                return Shape('logic', 'stores a computed value')
            flds.append('%s %s' % (_fld(w['addr']), w['w']))
            vals.append(_fld(v))
        if R and not all(e['addr'] in {w['val'][1:-1] for w in W if RX_PLAIN.match(w['val'])} or e['text'].rstrip().endswith('(image)') for e in R):
            return Shape('logic', 'stores with other loads')
        if RET and any(v and not (v == 'in_r3' or _const(v)) for v in rets):
            return Shape('logic', 'stores, returns a computed value')
        if len(W) == 1:
            return Shape('setter', 'stores %s = %s' % (flds[0], vals[0]))
        if all(_const(w['val']) for w in W):
            return Shape('reset', 'constants to ' + _more(flds, 8))
        return Shape('setter', '%d fields: %s' % (len(W), _more(['%s = %s' % fv for fv in zip(flds, vals)], 6)))
    if not W and RET and len(conds) <= MAX_CONDS and d.get('insns', 0) <= MAX_INSNS and not any(RX_CTR.search(c) for c in conds):
        isb = [v in ('0', '1') or bool(RX_CMPRET.search(v)) for v in rets]
        isc = [_const(v) for v in rets]
        if all(a or b for a, b in zip(isb, isc)) and (conds or any(RX_CMPRET.search(v) for v in rets)):
            det = _pred_detail(conds, widths)
            if all(isb):
                return Shape('predicate', '%s; returns bool' % (det or 'compare ' + _fld(rets[0])[:70]))
            vs = list(dict.fromkeys(v for v, b in zip(rets, isb) if not b or v in ('0', '1')))
            return Shape('map', '%s; returns {%s}' % (det or 'compares', ','.join(vs[:6]) + (',+%d' % (len(vs) - 6) if len(vs) > 6 else '')))
    return Shape('logic')


# ------------------------------------------------------------------ the one entry the sheets / q fn use
class Shaper:
    """shapes of functions by address, through the decomp cache (qdecomp.decompile); built lazily, one index connection.
    cached_only: never builds a decomp (q fn): a function whose decomp is not cached has no shape yet"""

    def __init__(self, con=None, cached_only=False):
        self._con = con
        self.cached_only = cached_only
        self.memo = {}

    def con(self):
        if self._con is None:
            q = __import__('qdecomp')._qmod()
            self._con = q.connect(q.DB)
        return self._con

    def shape(self, addr):
        if addr in self.memo:
            return self.memo[addr]
        import qdecomp
        r = None
        try:
            if self.cached_only:
                f = self.con().execute('SELECT * FROM funcs WHERE addr = ?', (addr,)).fetchone()
                if f is None or not f['file']:
                    raise qdecomp.DecompError('no body')
                cp = qdecomp._cache_path(addr, qdecomp._cached_sha1(os.path.join(qdecomp.GEN, f['file'])))
                if os.path.exists(cp):
                    import json
                    with open(cp, encoding='utf-8') as fh:
                        r = classify(json.load(fh))
            else:
                r = classify(qdecomp.decompile(self.con(), addr))
        except (qdecomp.DecompError, OSError, ValueError, KeyError, IndexError):
            r = None
        self.memo[addr] = r
        return r

    def line(self, addr):
        s = self.shape(addr)
        return s.line() if s else None

    def pages(self, c, uid):
        """the stored page names (qclaimview.page_units) whose members hold unit uid; c = a read store connection"""
        if not hasattr(self, '_pages'):
            import qclaimview
            import qreadsys
            self._pages = {}
            for p in sorted(qreadsys.stored_names(c)):
                for u in qclaimview.page_units(c, p):
                    self._pages.setdefault(u, []).append(p)
        return self._pages.get(uid, [])

    def page_line(self, c, uid):
        return 'page: ' + (', '.join(self.pages(c, uid)) or 'none')


def main(argv):
    import json
    import collections
    names = [a for a in argv if not a.startswith('--')]
    if not names:
        print(__doc__.split('\n\n')[0])
        return 2
    q = __import__('qdecomp')._qmod()
    con = q.connect(q.DB)
    sh = Shaper(con)
    cnt = collections.Counter()
    out = []
    for n in names:
        a, _note = q.resolve(con, n)
        s = sh.shape(a)
        cnt[s.cls if s else 'no decomp'] += 1
        out.append({'func': n, 'addr': '0x%08X' % a, 'shape': s.line() if s else None, 'mech': bool(s and s.mech)})
        if '--json' not in argv:
            print('sub_%08X  %s' % (a, s.line() if s else 'shape: none (no decomp)'))
    if '--json' in argv:
        print(json.dumps(out, indent=1))
    elif len(names) > 1:
        print('classes: ' + ' '.join('%s %d' % kv for kv in cnt.most_common()))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
