r"""The layout layer (S111 LAYOUTLAYER): SETTLED facts about an object's layout, shown beside what `q struct` recovers from the accesses.

`q struct` (qstruct.py) recovers every access to an object (offset, width, readers, writers). That says what the code TOUCHES, never what a
word IS: an embedded object and a pointer both show as a 4-byte word read at the same offset (RCLICKBACK read the legend at HMCl +300 as a
pointer: it is an embedded object; six panel objects in every match; the list record's +188 position map). This layer holds the SETTLED
answer: per object and offset a name, a kind, and the claim that settled it. A settled fact is a lodged claim row, never a guess.

THE CLAIM FORM (documented in tools\handback\lodge_note.py's docstring; grammar tools\q\qfactkey.py, spec parser here). A claims row with
the TYPE column `layout KEY SPEC [LABEL]`:

    ADDRESS | C | CLAIM | evidence: ... | layout vt:0x82046C28+300 embedded:0x820486E8 bottom legend

  KEY    the field key of qfactkey (vt:VT+OFF | g:ADDR+OFF | ctor:sub_X+OFF); the object's own offset, the first element's for an array
  SPEC   one token, no spaces:
           value[:TYPE]            a plain word; TYPE u8 s8 u16 s16 u32 s32 f32 u64 f64 (omitted: width not settled)
           ptr[:0xVT]              a pointer to another object (its class when known)
           embedded:0xVT[:SIZE]    an object stored INSIDE this one: its first word is its own vptr, this+OFF is its `this`
           array:STRIDExCOUNT[:ELEM]   COUNT may be ?; ELEM = value / ptr / rec (a record, no vtable) / 0xVT (embedded objects)
         a trailing *STRIDE says the field is a member of the elements of an outer array of that stride:
           value:u32*5292          the u32 at OFF in every 5292-byte record of an array whose first element starts at OFF - member offset
  LABEL  the name (what q struct prints in place of f_0x12C_u32), at most 80 characters with the spec, no '|'

  The row is a lodged claim: [C] / [L] and its note are kept; an embedded row marked C is accepted only when a constructor of the class stores
  that vptr at this+OFF (qfactkey.check_typed, the same rule as an `embed` row).

THE OVERLAY. q struct prints, under each recovered row, the settled fact(s) of that offset (kind in capitals for EMBEDDED / POINTER, the
label, the mark, the note) and a FLAG when the recovered accesses contradict the settled kind:
  !! CONTRADICTS   width / float-ness differ from the settled value type; a constructor stores a vptr at a word settled as value / ptr (it is
                   an embedded object); a constant that is not a vtable address is stored at the first word of an embedded object; the
                   address of a settled pointer slot is handed to a callee (P: what an embedded object looks like)
  ?  hint          a 4-byte read of the first word of an embedded object is a vptr read (a virtual call), never a pointer to follow
Rows the recovered scan does not reach are listed as "settled, not seen"; an offset inside an embedded object's SIZE is marked as inside it.
`q struct --settled TARGET` prints only the settled facts (no scan: fast, whatever the object's size).

THE SOURCES. (1) every lodged claim row of kind layout (db\claims\*.json, written by lodge_note.py from a note's claims block);
(2) tools\q\layout_overrides.json: a REVIEWED list for facts no claim states ({"rows": [{"key", "spec", "label", "mark", "why", "reviewed"}]},
the same grammar); a row there is a decision and names who reviewed it. Both read the same way; an override is marked `override`.

Known limits: a fact is keyed by ONE vtable (the class the claim names); `q struct` of a derived class does not see the facts keyed on a base
class (ask for the class the fact names; `q class` prints the count); the contradiction flags read only the recovered rows (widths, kinds,
constants, P hand-offs), not the data flow of a loaded value. 0 game runs. Stdlib only."""
import json
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
OVERRIDES = os.path.join(HERE, 'layout_overrides.json')
WIDTHS = {'u8': 1, 's8': 1, 'u16': 2, 's16': 2, 'u32': 4, 's32': 4, 'f32': 4, 'u64': 8, 'f64': 8}
MAX_TEXT = 80


class LayoutError(Exception):
    pass


def _hex(s):
    m = re.fullmatch(r'(?:0x)?([0-9A-Fa-f]{8})', s)
    if not m:
        raise LayoutError('%r is not a vtable address 0x8XXXXXXX' % s)
    return int(m.group(1), 16)


def parse_spec(tok):
    """one SPEC token -> {kind, type, vt, size, stride, count, elem, outer, text}; raises LayoutError naming the grammar line broken"""
    tok = tok.strip()
    if not tok or any(c.isspace() for c in tok) or '|' in tok:
        raise LayoutError('a spec is one token without spaces (value[:TYPE] | ptr[:0xVT] | embedded:0xVT[:SIZE] | array:STRIDExCOUNT[:ELEM]), found %r' % tok)
    m = re.fullmatch(r'(.+?)(?:\*(\d+))?', tok)
    body, outer = m.group(1), (int(m.group(2)) if m.group(2) else None)
    if outer is not None and outer < 4:
        raise LayoutError('the outer stride *%d is not a record size' % outer)
    p = body.split(':')
    d = {'kind': p[0], 'type': None, 'vt': None, 'size': None, 'stride': None, 'count': None, 'elem': None, 'outer': outer, 'text': tok}
    if p[0] == 'value' and len(p) <= 2:
        if len(p) == 2:
            if p[1] not in WIDTHS:
                raise LayoutError('value type %r is not one of %s' % (p[1], ' '.join(sorted(WIDTHS))))
            d['type'] = p[1]
    elif p[0] == 'ptr' and len(p) <= 2:
        if len(p) == 2:
            d['vt'] = _hex(p[1])
    elif p[0] == 'embedded' and 2 <= len(p) <= 3:
        d['vt'] = _hex(p[1])
        if len(p) == 3:
            if not p[2].isdigit() or int(p[2]) < 4:
                raise LayoutError('embedded size %r is not a byte count' % p[2])
            d['size'] = int(p[2])
    elif p[0] == 'array' and 2 <= len(p) <= 3:
        m2 = re.fullmatch(r'(\d+)x(\d+|\?)', p[1])
        if not m2 or int(m2.group(1)) < 1:
            raise LayoutError('array shape %r is not STRIDExCOUNT (COUNT a number or ?)' % p[1])
        d['stride'] = int(m2.group(1))
        d['count'] = None if m2.group(2) == '?' else int(m2.group(2))
        if len(p) == 3:
            e = p[2]
            d['elem'] = e if e in ('value', 'ptr', 'rec') or e in WIDTHS else '0x%08X' % _hex(e)
    else:
        raise LayoutError('spec %r is not value[:TYPE] | ptr[:0xVT] | embedded:0xVT[:SIZE] | array:STRIDExCOUNT[:ELEM] [*OUTERSTRIDE]' % tok)
    return d


def parse_layout_name(name):
    """the NAME of a `layout` TYPE column: `SPEC [LABEL]` -> (spec dict, label or None)"""
    parts = (name or '').split(None, 1)
    if not parts:
        raise LayoutError('a layout row is `layout KEY SPEC [LABEL]`: the SPEC is missing')
    return parse_spec(parts[0]), (parts[1].strip() if len(parts) > 1 else None)


def embedded_by_ctor_call(ix, outer, off, inner):
    """Lodge-time check of an EMBEDDED row marked C whose vptr is not a direct store of the class's own constructor (qfactkey's embed_ok): the
    constructor CALLS a function on this+OFF that stores the vptr `inner` at its own this+0 (q class's subobject relation, qstruct.subobjects:
    a constructor of the class, sub-object constructors called on this+OFF). -> True / False; any failure of the slice machinery = False."""
    try:
        import qslice
        import qstruct
        src = qslice.QSource(ix.icon, use_cache=True)
        sl = qslice.Slicer(src)
        ctors = qstruct.ctors_of(sl, src, outer)
        return any(c == off and v == inner for f, role in ctors if role == 'ctor' for c, v, _cal, _rel in qstruct.ctor_calls_on_this(sl, src, f, outer))
    except Exception:  # noqa: BLE001 - a machine without the generated listing cannot prove it: the row is refused, never accepted unchecked
        return False


def key_parts(key):
    """canonical field key -> (root id, offset): ('vt', 0x82046C28), 300 | ('g', ADDR), off | ('ctor', FUNC), off"""
    m = re.fullmatch(r'vt:0x([0-9A-Fa-f]{8})([+-]\d+)', key)
    if m:
        return ('vt', int(m.group(1), 16)), int(m.group(2))
    m = re.fullmatch(r'g:0x([0-9A-Fa-f]{8})(?:([+-]\d+))?', key)
    if m:
        return ('g', int(m.group(1), 16)), int(m.group(2) or 0)
    m = re.fullmatch(r'ctor:sub_([0-9A-Fa-f]{8})([+-]\d+)', key)
    if m:
        return ('ctor', int(m.group(1), 16)), int(m.group(2))
    raise LayoutError('field key %r is not vt:VT+OFF, g:ADDR+OFF or ctor:sub_X+OFF' % key)


def _note_name(note):
    return os.path.splitext(os.path.basename(note or ''))[0] or '?'


def fact_from_row(r, src):
    """one lodged claim row of kind layout (or an override row) -> the settled fact dict"""
    spec, label = parse_layout_name(r.get('name') if 'name' in r else '%s %s' % (r.get('spec', ''), r.get('label') or ''))
    root, off = key_parts(r['key'])
    return {'key': r['key'], 'root': root, 'off': off, 'spec': spec, 'label': label, 'mark': r.get('mark') or '?',
            'note': _note_name(r.get('note')), 'claim': r.get('claim') or r.get('why') or '', 'src': src,
            'ev': (r.get('evidence') or '')[:70]}


def load_facts(claim_rows, overrides_path=None):
    """-> list of settled facts: the kind-layout rows of `claim_rows` (qfactkey.load_typed) plus the reviewed overrides file. A row that
    does not parse is skipped here (lodge_note refused it at lodge time); an override that does not parse raises (it is a reviewed file)"""
    out = []
    for r in claim_rows:
        if r.get('kind') == 'layout':
            try:
                out.append(fact_from_row(r, r.get('file') or 'claim'))
            except LayoutError:
                continue
    p = OVERRIDES if overrides_path is None else overrides_path
    if p and os.path.exists(p):
        with open(p, encoding='utf-8') as f:
            doc = json.load(f)
        for i, r in enumerate(doc.get('rows', [])):
            if not r.get('reviewed') or not r.get('why'):
                raise LayoutError('%s row %d: an override names who reviewed it and why no claim states it' % (p, i))
            try:
                fct = fact_from_row(r, 'override')
            except LayoutError as e:
                raise LayoutError('%s row %d: %s' % (p, i, e))
            fct['note'] = 'override (%s)' % r['reviewed']
            out.append(fct)
    return out


def target_facts(t, facts):
    """the facts that belong to target `t` (a qstruct.Target): [(outer offset, fact)]. A fact keyed on a subobject's vtable lands at the
    subobject's offset plus its own; a g: fact on a global holding an instance; a ctor: fact on t.ctor_fn"""
    out = []
    subs = [(o, v) for o, v, _f in getattr(t, 'subs', [])]
    for f in facts:
        k, a = f['root']
        if k == 'vt':
            if t.vt == a:
                out.append((f['off'], f))
            for o, v in subs:
                if v == a:
                    out.append((o + f['off'], f))
        elif k == 'g' and a in getattr(t, 'globals', ()):
            out.append((f['off'], f))
        elif k == 'ctor' and a == getattr(t, 'ctor_fn', None):
            out.append((f['off'], f))
    return sorted(out, key=lambda x: (x[0], x[1]['key']))


def kind_word(spec):
    k = spec['kind']
    if k == 'embedded':
        return 'EMBEDDED ' + ('0x%08X' % spec['vt']) + (' (%d bytes)' % spec['size'] if spec['size'] else '')
    if k == 'ptr':
        return 'POINTER' + (' to 0x%08X' % spec['vt'] if spec['vt'] else '')
    if k == 'array':
        e = spec['elem'] or '?'
        return 'ARRAY %d x %s of %s' % (spec['stride'], spec['count'] if spec['count'] is not None else '?', e)
    return 'value' + (' ' + spec['type'] if spec['type'] else '')


def fact_text(f):
    s = f['spec']
    return '%s%s  %s  [%s] %s%s%s' % (kind_word(s), ' (member of a %d-byte record)' % s['outer'] if s['outer'] else '',
                                      f['label'] or '', f['mark'], f['note'], '' if f['src'] != 'override' else ' [override]',
                                      (': ' + f['ev']) if f.get('ev') else '')


def _width(spec):
    if spec['kind'] == 'ptr':
        return 4
    if spec['kind'] == 'value' and spec['type']:
        return WIDTHS[spec['type']]
    if spec['kind'] == 'array' and spec['elem'] in WIDTHS:
        return WIDTHS[spec['elem']]
    return None


def flags_for(row, fact):
    """contradictions between the recovered row and the settled fact -> [(level, text)], level '!!' (contradiction) or '?' (hint)"""
    s, out = fact['spec'], []
    k = s['kind']
    w = _width(s)
    ws = set(row.get('widths') or [])
    kinds = row.get('kinds') or []
    if w is not None and ws and ws != {w}:
        out.append(('!!', 'CONTRADICTS: settled as %d bytes (%s) but accessed with width %s' % (w, s['type'] or k, '/'.join(str(x) for x in sorted(ws)))))
    ft = s['type'] or (s['elem'] if k == 'array' and s['elem'] in WIDTHS else None)
    if ft == 'f32' and kinds and not any(x.startswith('f32') for x in kinds):
        out.append(('!!', 'CONTRADICTS: settled f32 but only accessed as %s' % '/'.join(kinds)))
    if k in ('value', 'ptr') and ft != 'f32' and any(x.startswith('f32') for x in kinds):
        out.append(('!!', 'CONTRADICTS: settled %s but accessed as a float' % (s['type'] or k)))
    if k in ('value', 'ptr') and row.get('subobject'):
        out.append(('!!', 'CONTRADICTS: a constructor stores the vptr %s here: it is an embedded object, not a %s' % (row['subobject'], k)))
    if k == 'embedded':
        bad = [v for v in row.get('values') or [] if not str(v).startswith('0x82')]
        if bad:
            out.append(('!!', 'CONTRADICTS: the constant %s is stored at its first word, which is not a vtable address (a pointer slot?)' % ', '.join(bad[:3])))
        if not row.get('stride') and row.get('reads') and row.get('widths') == [4]:
            out.append(('?', 'its first word is the vptr: a 4-byte read here is a virtual call on the embedded object, not a pointer to follow'))
        if row.get('passed'):
            out.append(('ok', 'this+OFF handed to a callee %d time(s) (P): the address of an embedded object, as expected' % row['passed']))
    if k == 'ptr' and row.get('passed'):
        out.append(('!!', 'CONTRADICTS: this+OFF (the address of the slot) is handed to a callee %d time(s) (P): that is how an embedded object is passed' % row['passed']))
    return out


def annotate(t, rows, facts):
    """fill each recovered row's 'settled' (fact texts) / 'flags' / 'layout_text' (the printed lines); -> (head lines, unseen facts as dicts)"""
    pairs = target_facts(t, facts)
    used = set()
    inside = []
    for c, f in pairs:
        s = f['spec']
        if s['kind'] == 'embedded' and s['size']:
            inside.append((c, c + s['size'], f))
    for r in rows:
        r['settled'], r['flags'], r['layout_text'] = [], [], []
        for c, f in pairs:
            s = f['spec']
            if c != r['off']:
                continue
            if s['outer']:
                if s['outer'] not in (r.get('stride') or []):
                    continue
            elif r.get('stride') and s['kind'] != 'array':
                continue
            used.add(id(f))
            if f['label'] and not str(r.get('name', '')).startswith('['):   # a settled label replaces the generated f_0x12C_u32
                r['name'] = '[%s] %s' % (f['mark'], f['label'])
            r['settled'].append(fact_text(f))
            r['layout_text'].append('settled: ' + fact_text(f))
            for lv, tx in flags_for(r, f):
                if lv == '!!':
                    r['flags'].append(tx)
                r['layout_text'].append('%s %s' % (lv, tx))
        for lo, hi, f in inside:
            if lo < r['off'] < hi and not r.get('stride'):
                r['layout_text'].append('inside the embedded %s at +%d: %s' % ('0x%08X' % f['spec']['vt'], lo, f['label'] or 'object'))
    unseen = [(c, f) for c, f in pairs if id(f) not in used]
    head = []
    if pairs:
        nflag = sum(1 for r in rows if r['flags'])
        head.append('settled: %d facts for this object (%d matched a recovered offset, %d settled-not-seen), %d recovered rows contradict one'
                    % (len(pairs), len(pairs) - len(unseen), len(unseen), nflag))
        for c, f in unseen:
            head.append('  settled, not seen: +%d %s' % (c, fact_text(f)))
    return head, [{'off': c, 'text': fact_text(f), 'key': f['key']} for c, f in unseen]


def settled_lines(t, facts):
    """`q struct --settled`: only the settled facts of the target, by offset"""
    pairs = target_facts(t, facts)
    out = ['q struct --settled %s: %d settled facts' % (t.label, len(pairs))]
    for c, f in pairs:
        out.append('  %-8s %s' % ('+%d' % c, fact_text(f)))
    if not pairs:
        out.append('  (none: no layout row on this class / global / constructor; a fact is keyed by ONE vtable: try the base or the subobject class,'
                   ' q class lists them)')
    return out


def count_line(t, facts, target_text):
    """the one line `q class` prints: how many settled facts this class has (None when none)"""
    n = len(target_facts(t, facts))
    return ('settled layout: %d facts (q struct --settled %s)' % (n, target_text)) if n else None
