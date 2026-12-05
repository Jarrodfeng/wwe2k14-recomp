r"""q elem writes (S112 QELEMWRITES): every write of a menu layout ELEMENT's run-time layout words (+120 x / +124 y / +128 z offset,
+132 / +136 scale: docs\formats\yxmlbin.md "The run-time words") through the return of an element getter, per function, with the value
the listing stores, the condition path, whether the function is on a DRAW path, and the element it targets. "Does this element move /
grow at run time?" is one lookup (the JUKELEGEND lesson: the legend's build code squeezes, its per-frame draw sub_8293D2A0 moves
bottom_line's +120 every frame; a review that read only the build missed it).

    py tools\q\q.py elem writes [--field 120,124] [--name ELEMENT] [--in FUNC] [--draw | --build] [--limit N | --all] [--json]
    py tools\q\q.py elem writes --rebuild          rebuild the store now (it is rebuilt by itself when the code or the indexes change)

How a row is found [C tool, read mechanically]:
  1. the field index (tools\q\build_fields.py, `q field OFF --writes`): stores to +OFF whose base is `r:SITE`, the return value of the call
     at SITE, where SITE calls an element getter (index.db edges): sub_823BF6B8 (element by number), sub_823BE9A0 (group, child),
     sub_823C3078 (by name);
  2. the function's blind `q decomp` listing read by tools\q\qbranches.py's parser: the store row at that address (target, value as the
     listing renders it, its `when` path) and the getter's call row (its layout / number arguments);
  3. the element: layout `[[0x839294B4]+OFF]` = the menu manager's slot (tools\q\qlayslots.py), the number a constant, a phi of constants,
     or `ret#HH` of a picker whose return is a constant or its own stack table (`local[sp+N] = C` rows); names read from the player's pacs
     at query time (nothing from the game is stored in the repo);
  4. the path: DRAW = the function reaches the element draw dispatch sub_823C54C8 (layout_element_draw_dispatch) within 4 direct calls
     (tools\q\qreach.py, chain shown); DRAW-CALLER = it does not, a direct caller does; OTHER = neither (a build / layout / input path,
     or reached only through vcalls: the walk follows direct calls only).
Not found by this verb: a store through an element pointer passed into a helper (base a0, not r:SITE), an element kept in an object
field, indexed stores, layout RECORD words (sub_823BF640's 124-byte records: +80..+88 offsets, +108..+120 colour).
Store: out\harness\index\elemwrites.s1.json, keyed on this code's stamp (qcodestamp) and the field index signature; the first call
after a change builds it (~1-2 min: one blind decomp per candidate function, capped, 6 at a time). Selftest: tools\q\qelem_selftest.py.
"""
import argparse
import json
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qcodestamp  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
VERSION = 1
STORE_NAME = 'elemwrites.s1.json'
FIELDS = {120: 'x', 124: 'y', 128: 'z', 132: 'sx', 136: 'sy'}
GETTERS = {0x823BF6B8: 'number', 0x823BE9A0: 'group', 0x823C3078: 'name'}
DISPATCH = 0x823C54C8
DEPTH = 4
CALLERS_MAX = 40
LIMIT = 40
MANAGER_RX = re.compile(r'^\[\[0x839294B4\]\+(\d+)\]$')
RET_RX = re.compile(r'^ret#([0-9A-F]+)$')
PHI_RX = re.compile(r'^[rf]\d+@[0-9A-F]+\{(.*)\}$')
INT_RX = re.compile(r'^(-?\d+|0x[0-9A-Fa-f]+)$')
LOCAL_RX = re.compile(r'local\[sp\+(\d+)\] = (-?\d+)\b')
SPREAD_RX = re.compile(r'sp\+(\d+)\)*\]$')
STR_RX = re.compile(r'^0x(8[23][0-9A-Fa-f]{6})$')


class ElemError(Exception):
    pass


def store_path():
    return os.path.join(ROOT, 'out', 'harness', 'index', STORE_NAME)


def code_stamp():
    return qcodestamp.stamp('qelem.py', 'qbranches.py', 'qlisting.py', 'qdecomp.py', 'qdecomp_phi.py', 'qswitch.py', 'qreach.py', 'build_fields.py')


def fn(a):
    return 'sub_%08X' % a


# ---------------------------------------------------------------- build
def _field_db():
    import qfield
    import build_fields as bf
    ns = argparse.Namespace(root=None, gen=None, image=None, db=None, no_rebuild=False, rebuild=False)
    con = qfield.open_db(ns, quiet=True)
    _gen, _image, db = bf.default_paths(None, None)
    return con, db, bf.current_signature(db)


def _index_db(field_db):
    import qpublish
    con = qpublish.open_ro(os.path.join(os.path.dirname(field_db), 'index.db'))
    if con is None:
        raise ElemError('no code index (out\\harness\\index\\index.db): py tools\\q\\build_index.py')
    return con


def _args_of(text):
    """'sub_X(r3=a, r4=b)' -> {'r3': 'a', ...}"""
    from qlisting import split_args
    m = re.match(r'^sub_[0-9A-F]+\((.*)\)$', text)
    out = {}
    for a in split_args(m.group(1)) if m else []:
        k, _, v = a.partition('=')
        out[k.strip()] = v.strip()
    return out


def _consts(expr):
    """a constant or a phi of constants -> [ints], else None"""
    e = expr.strip()
    if INT_RX.match(e):
        return [int(e, 0)]
    m = PHI_RX.match(e)
    if m:
        vs = [v.strip() for v in m.group(1).split(' | ')]
        if vs and all(INT_RX.match(v) for v in vs):
            return sorted({int(v, 0) for v in vs})
    return None


def picker_values(text):
    """the non-negative numbers a picker returns: its return's constants and the constant stack table its return reads"""
    import qbranches
    from qlisting import split_args
    vals = set()
    rows = qbranches.parse(text)[0] if qbranches.HDR_OK(text) else []
    for r in rows:
        if r['kind'] != 'return':
            continue
        v = next((x[3:].strip() for x in split_args(r['text']) if x.startswith('r3=')), None)
        if v is None:
            continue
        ph = PHI_RX.match(v)
        parts = [p.strip() for p in ph.group(1).split(' | ')] if ph else [v]
        for p in parts:
            if INT_RX.match(p):
                if int(p, 0) >= 0:
                    vals.add(int(p, 0))
                continue
            sp = SPREAD_RX.search(p)
            if sp:
                base = int(sp.group(1))
                table = {int(o): int(c) for o, c in LOCAL_RX.findall(text)}
                k = base
                while k in table:
                    if table[k] >= 0:
                        vals.add(table[k])
                    k += 4
    return sorted(vals)


def _path_of(g, f, ix):
    import qreach
    r = qreach.walk(g, [f], DISPATCH, DEPTH)
    if r['found']:
        p = qreach.paths(r, g, [f], DISPATCH, 1)[0]
        return 'draw', None, [(fn(a), off) for a, off, _k in p] + [(fn(DISPATCH), None)]
    callers = [s for (s,) in ix.execute("select distinct src from edges where dst=? and kind in ('call','tail') and src is not null order by src", (f,))]
    for c in callers[:CALLERS_MAX]:
        r = qreach.walk(g, [c], DISPATCH, DEPTH)
        if r['found']:
            p = qreach.paths(r, g, [c], DISPATCH, 1)[0]
            return 'draw-caller', fn(c), [(fn(a), off) for a, off, _k in p] + [(fn(DISPATCH), None)]
    return 'other', None, []


def build(say=None):
    import qbranches
    import qlisting
    import qreach
    t0 = time.time()
    fc, fdb, sig = _field_db()
    ix = _index_db(fdb)
    getter_at = {s: d for s, d in ix.execute("select site, dst from edges where kind='call' and dst in (%s)" % ','.join(str(g) for g in GETTERS))}
    q = ("select r.func, r.addr, r.off, r.width, r.fl, ro.text from rows r join roots ro on ro.id=r.root where r.rw='W' and r.off in (%s) "
         "and ro.text like 'r:%%' order by r.func, r.addr" % ','.join(str(o) for o in FIELDS))
    hits = [(f, a, o, w, fl, int(t[2:], 16)) for f, a, o, w, fl, t in fc.execute(q) if int(t[2:], 16) in getter_at]
    fns = sorted({h[0] for h in hits})
    if say:
        say('q elem: building %s: %d stores in %d functions to read (one blind decomp each, ~1-2 min) ...' % (STORE_NAME, len(hits), len(fns)))
    texts = dict(zip(fns, qlisting.qmulti(['decomp %s' % fn(f) for f in fns])))
    parsed = {f: qbranches.parse(texts[f])[0] if qbranches.HDR_OK(texts[f]) else None for f in fns}
    g = qreach.Graph(ix)
    funcs, pickers = {}, set()
    for f, a, o, w, fl, site in hits:
        rows = parsed.get(f) or []
        at, cat = '+%X' % (a - f), '+%X' % (site - f)
        st = next((r for r in rows if r['at'] == at and r['kind'] == 'store'), None)
        cl = next((r for r in rows if r['at'] == cat and r['kind'] == 'call'), None)
        target, value = None, None
        if st:
            m = re.match(r'^\[(.*?)\] = (.*) \((\w+)\)$', st['text'])
            target, value = (m.group(1), m.group(2)) if m else (None, st['text'])
        args = _args_of(cl['text']) if cl else {}
        el = {'getter': fn(getter_at[site]), 'how': GETTERS[getter_at[site]], 'call_at': cat, 'layout': args.get('r3')}
        if el['how'] == 'number':
            el['number'] = args.get('r4')
            rm = RET_RX.match(args.get('r4') or '')
            if rm:
                pc = next((r for r in rows if r['at'] == '+' + rm.group(1) and r['kind'] == 'call'), None)
                pm = re.match(r'^(sub_[0-9A-F]+)\(', pc['text']) if pc else None
                if pm:
                    el['picker'] = pm.group(1)
                    pickers.add(pm.group(1))
            else:
                el['numbers'] = _consts(args.get('r4') or '')
        elif el['how'] == 'group':
            el['group'], el['child'] = args.get('r4'), args.get('r5')
        else:
            el['name_args'] = [args.get('r4'), args.get('r5')]
        d = funcs.setdefault(fn(f), {'name': g.name.get(f) if g.name.get(f) != fn(f) else None, 'rows': []})
        d['rows'].append({'at': at, 'field': o, 'width': w, 'float': bool(fl), 'target': target, 'value': value,
                          'when': st.get('when') if st else None, 'listing': bool(st), 'element': el})
    ptexts = dict(zip(sorted(pickers), qlisting.qmulti(['decomp %s' % p for p in sorted(pickers)]))) if pickers else {}
    pvals = {p: picker_values(t) for p, t in ptexts.items()}
    for name, d in funcs.items():
        for r in d['rows']:
            p = r['element'].get('picker')
            if p:
                r['element']['numbers'] = pvals.get(p) or None
        d['path'], d['via'], d['chain'] = _path_of(g, int(name[4:], 16), ix)
    data = {'version': VERSION, 'stamp': code_stamp(), 'sig': sig, 'built': time.strftime('%Y-%m-%d %H:%M:%S'),
            'fields': sorted(FIELDS), 'secs': round(time.time() - t0, 1), 'stores': len(hits), 'funcs': funcs}
    p = store_path()
    os.makedirs(os.path.dirname(p), exist_ok=True)
    tmp = '%s.%d.tmp' % (p, os.getpid())
    with open(tmp, 'w', encoding='utf-8') as fh:
        json.dump(data, fh)
    os.replace(tmp, p)
    if say:
        say('q elem: built %s: %d stores in %d functions, %.0f s' % (STORE_NAME, len(hits), len(funcs), data['secs']))
    return data


def load(rebuild=False):
    say = (lambda s: print(s, file=sys.stderr))
    if not rebuild:
        try:
            with open(store_path(), encoding='utf-8') as fh:
                d = json.load(fh)
            if d.get('version') == VERSION and d.get('stamp') == code_stamp():
                import build_fields as bf
                _g, _i, db = bf.default_paths(None, None)
                if d.get('sig') == bf.current_signature(db) and bf.current_signature(db) == bf.signature(*bf.default_paths(None, None)[:2]):
                    return d
        except (OSError, ValueError):
            pass
    return build(say)


# ---------------------------------------------------------------- element names (the player's pacs, at query time)
class Names:
    def __init__(self):
        self.err, self.lays, self.img, self.pacs = None, {}, None, None
        try:
            import qlayslots as L
            self.L = L
            self.img, self.pacs = L.Image(), L.Pacs()
        except Exception as e:      # noqa: BLE001 - names are a courtesy: the rows stand without them
            self.err = str(e)

    def slot(self, layout):
        m = MANAGER_RX.match(layout or '')
        if not m or self.err:
            return None
        try:
            s, what = self.L.slot_of_offset(int(m.group(1)))
        except Exception:      # noqa: BLE001
            return None
        return s if what == 'layout' else None

    def layout(self, s):
        if s not in self.lays:
            try:
                r = self.L.resolve(self.img, self.pacs, s)
                self.lays[s] = (r['path'], self.L.layout_of(self.pacs, r))
            except Exception as e:      # noqa: BLE001
                self.lays[s] = (None, None)
                self.err = self.err or str(e)
        return self.lays[s]

    def cstr(self, expr):
        m = STR_RX.match(expr or '')
        if not m or self.img is None:
            return None
        try:
            return self.img.cstr(int(m.group(1), 16))
        except Exception:      # noqa: BLE001
            return None

    def element(self, el):
        """-> (where text, [(number, name)])"""
        s = self.slot(el.get('layout'))
        path, lay = self.layout(s) if s is not None else (None, None)
        where = 'slot %d %s' % (s, path) if s is not None else 'layout %s' % (el.get('layout') or '?')

        def nm(i):
            if lay is None or not (0 <= i < len(lay['elements'])):
                return None
            e = lay['elements'][i]
            return e['name'] + ('|' + e['name2'] if e['name2'] else '')
        if el['how'] == 'number':
            nums = el.get('numbers')
            return where, [(i, nm(i)) for i in nums] if nums else []
        if el['how'] == 'group':
            g, c = _consts(el.get('group') or ''), _consts(el.get('child') or '')
            if lay is None or not g or not c:
                return where, []
            out = []
            for gi in g:
                for ci in c:
                    i = self.L.group_element(lay, gi, ci)
                    if i is not None:
                        out.append((i, nm(i)))
            return where, out
        parts = [self.cstr(a) for a in el.get('name_args') or []]
        if parts and parts[0] is not None:
            return where, [(None, ''.join(p for p in parts if p))]
        return where, []


def element_text(el, where, named):
    if named:
        body = ' | '.join(('#%d%s' % (i, ' ' + n if n else '')) if i is not None else n for i, n in named)
    elif el['how'] == 'number':
        body = 'number %s' % (el.get('number') or '?')
    elif el['how'] == 'group':
        body = 'group %s child %s' % (el.get('group') or '?', el.get('child') or '?')
    else:
        body = 'name args %s' % ', '.join(a or '?' for a in el.get('name_args') or [])
    src = ''
    if el.get('picker'):
        src = ' (number = %s of %s)' % (el.get('number'), el['picker'])
    return '%s: %s%s' % (where, body, src)


# ---------------------------------------------------------------- the verb
def _parse(argv):
    ap = argparse.ArgumentParser(prog='q elem writes', description='every write of a layout element\'s run-time position / scale words')
    ap.add_argument('what', nargs='?', default='writes')
    ap.add_argument('--field', help='comma list of offsets (default all: %s)' % ','.join(str(o) for o in sorted(FIELDS)))
    ap.add_argument('--name', help='only writes whose target element has this name (as q layout prints it; the part before | matches too)')
    ap.add_argument('--in', dest='func', help='only this function (sub_X)')
    ap.add_argument('--draw', action='store_true', help='only DRAW / DRAW-CALLER functions')
    ap.add_argument('--build', action='store_true', help='only OTHER functions (not on a draw path by direct calls)')
    ap.add_argument('--limit', type=int, default=LIMIT)
    ap.add_argument('--all', action='store_true')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--rebuild', action='store_true')
    a = ap.parse_args(argv)
    if a.what != 'writes':
        raise ElemError("unknown form %r: q elem writes [...] (the only form)" % a.what)
    if a.draw and a.build:
        raise ElemError('--draw and --build exclude each other')
    return a


def select(data, a, names):
    want = None
    if a.field:
        try:
            want = {int(x, 0) for x in a.field.split(',') if x.strip()}
        except ValueError:
            raise ElemError('--field: offsets such as 120,124')
        bad = sorted(want - set(FIELDS))
        if bad:
            raise ElemError('--field %s: the store holds %s (the run-time position / scale words); other words: q field OFF --writes --values'
                            % (','.join(map(str, bad)), ','.join(map(str, sorted(FIELDS)))))
    only = None
    if a.func:
        m = re.match(r'^(?:sub_)?(?:0x)?([0-9A-Fa-f]{8})$', a.func.strip())
        if not m:
            raise ElemError('--in: sub_XXXXXXXX')
        only = 'sub_%s' % m.group(1).upper()
    out = []
    for f in sorted(data['funcs']):
        d = data['funcs'][f]
        if only and f != only:
            continue
        if a.draw and d['path'] == 'other':
            continue
        if a.build and d['path'] != 'other':
            continue
        for r in d['rows']:
            if want and r['field'] not in want:
                continue
            where, named = names.element(r['element'])
            if a.name:
                n = a.name.lower()
                if not any(nm and (nm.lower() == n or nm.lower().split('|')[0] == n) for _i, nm in named):
                    continue
            out.append((f, d, r, where, named))
    return out


def main(argv):
    a = _parse(argv)
    data = load(a.rebuild)
    names = Names()
    rows = select(data, a, names)
    nf = len({f for f, *_ in rows})
    by = {}
    for f, d, *_ in rows:
        by[f] = d['path']
    counts = {k: sum(1 for v in by.values() if v == k) for k in ('draw', 'draw-caller', 'other')}
    if a.json:
        print(json.dumps({'built': data['built'], 'fields': data['fields'], 'functions': nf, 'writes': len(rows), 'paths': counts,
                          'rows': [{'func': f, 'name': d['name'], 'path': d['path'], 'via': d['via'], 'chain': d['chain'], 'at': r['at'],
                                    'addr': '0x%08X' % (int(f[4:], 16) + int(r['at'][1:], 16)), 'field': r['field'], 'label': FIELDS[r['field']],
                                    'target': r['target'], 'value': r['value'], 'when': r['when'], 'element': r['element'], 'where': where,
                                    'names': [{'number': i, 'name': n} for i, n in named]} for f, d, r, where, named in rows]}, indent=1))
        return 0 if rows else 1
    print('q elem writes [C tool]: stores to a layout element\'s run-time words (%s) through an element getter\'s return; path DRAW = the function '
          'reaches the element draw dispatch sub_823C54C8 within %d direct calls, DRAW-CALLER = a direct caller does, OTHER = neither'
          % (', '.join('+%d %s' % (o, n) for o, n in sorted(FIELDS.items())), DEPTH))
    cap = len(rows) if a.all else a.limit
    shown, cur = 0, None
    for f, d, r, where, named in rows:
        if shown >= cap:
            break
        if f != cur:
            cur = f
            chain = ' -> '.join(('%s +%X' % (x, off) if off is not None else x) for x, off in d['chain'])
            via = ' via caller %s' % d['via'] if d['via'] else ''
            print('%s%s  %s%s%s' % (f, ' (%s)' % d['name'] if d['name'] else '', d['path'].upper(), via, ('  ' + chain) if chain else ''))
        val = '[%s] = %s' % (r['target'], r['value']) if r['listing'] else '(no store row at this address in the listing; field index w%d%s)' % (
            r['width'], 'f' if r['float'] else '')
        when = r['when'] or ''
        if len(when) > 140:
            when = when[:137] + '...'
        print('  %s  +%d %-2s  %s   element %s%s' % (r['at'], r['field'], FIELDS[r['field']], val, element_text(r['element'], where, named),
                                                 ('   when ' + when) if when else ''))
        shown += 1
    if names.err:
        print('q elem: element names left out (%s)' % names.err, file=sys.stderr)
    print('-- %d writes in %d functions (draw %d, draw-caller %d, other %d); store %s built %s' % (
        len(rows), nf, counts['draw'], counts['draw-caller'], counts['other'], STORE_NAME, data['built']), file=sys.stderr)
    if shown < len(rows):
        print('-- showing %d of %d writes; all: %s --all, or narrow: --name ELEMENT / --in FUNC / --field OFF / --draw / --build' % (
            shown, len(rows), re.sub(r'\s+--limit\s+\d+', '', 'q elem ' + ' '.join(argv)).strip()), file=sys.stderr)
    if not rows:
        print('q elem: no write matches (the store holds %d stores in %d functions)' % (data['stores'], len(data['funcs'])), file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except ElemError as e:
        print('q elem: %s' % e, file=sys.stderr)
        sys.exit(2)
