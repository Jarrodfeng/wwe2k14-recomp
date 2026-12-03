r"""q obj ROOT: one page per game object / global / class (S111 QOBJ-RM, tooling plan item 7): what four calls gave, in one.

    py tools/q/q.py obj ROOT [--range LO-HI] [--limit N] [--claims-limit N] [--pages-limit N] [--no-class] [--no-cache] [--json]

ROOT is what q struct / q class take: `0xVTABLE` | `vt:ADDR` (a class), `g:ADDR` (a global word: the object it points to), `sub_X` /
`ctor:sub_X` (a constructor names its class; a slot function its vtable's class). Re-finds: `q obj g:0x8376AAF0` (the G block of the
M100 W3C note: G+0 / +4 / +8 with the claims lodged about them), `q obj 0x82037A18` (SmartMenu).

Nothing new is derived here; every section is an existing tool's answer, joined on the object:
  names   the db names (db\*.json) of the object's own addresses: the root word, the vtable, the constructors, the globals holding an instance
  class   q class (tools/q/qstruct.py class_of / print_class): vtable slots with db names, ctors / dtors, parents, subobjects, instances.
          Absent for a root with no vtable (a plain global block): said, not an error.
  layout  q struct (struct_of / print_struct): one row per offset, widths, R / W / P counts, constants, strides, readers / writers, a lodged
          field claim's name
  claims  every row of db\claims\*.json (typed or not) that
            NAMED  carries one of the object's addresses (the root word, vtable, constructors, globals holding it, subobject vtables) in
                   its text, evidence, key or address cells (`0x82037A18`, `sub_8282F7C8`, `g:0x8376AAF0+8` all spell one address), or
            ACCESS is about a function that reads / writes a field of the layout (the claim's `function` / `address` cell is one of the
                   layout's readers / writers); its offsets are the layout rows that function touches, and `+N` marks the ones whose
                   offset the claim's own text names (`G+4`, `+0x10`).
          NAMED rows first, then ACCESS rows that name an offset, then the other ACCESS rows. The counts are printed with the cut.
  pages   the docs\formats / docs\systems / docs\modules sections that name any of those addresses (q fact's `mentions` table:
          qfact.documented_in), one line each: file:line and heading

Every row is a lead from the tools above [C tool]; a claim's mark ([C] / [L] / [U]) is its own. 0 game runs.
"""
import contextlib
import glob
import io
import json
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qslice  # noqa: E402
import qstruct  # noqa: E402

REPO = os.path.dirname(os.path.dirname(HERE))
ADDR_RE = re.compile(r'(?<![0-9A-Za-z])(?:sub_|0x)?(8[23][0-9A-Fa-f]{6})(?![0-9A-Za-z])')
SUB_RE = re.compile(r'sub_([0-9A-Fa-f]{8})')
CLAIM_CELLS = ('address', 'function', 'offset', 'mark', 'claim', 'evidence', 'note', 'key', 'name', 'kind', 'text', 'summary')


class ObjError(Exception):
    pass


def load_all_claims(root=None):
    """every dict row of db\\claims\\*.json (typed field claims and the plain address / claim rows), with its file; [] under the blind switch (S111 QBLIND)"""
    import qblind
    if qblind.on():
        return []
    out = []
    for p in sorted(glob.glob(os.path.join(root or REPO, 'db', 'claims', '*.json'))):
        try:
            with open(p, encoding='utf-8') as fh:
                rows = json.load(fh)
        except (OSError, ValueError):
            continue
        for r in rows if isinstance(rows, list) else []:
            if isinstance(r, dict):
                out.append(dict(r, _file=os.path.basename(p)))
    return out


def addr_of(text):
    m = ADDR_RE.search(text or '')
    return int(m.group(1), 16) if m else None


def object_addrs(t, text):
    """{addr: role}: the object's own addresses, the first role kept: the root word / vtable / function the caller gave, the class's vtable, its
    constructors, the globals holding an instance, the subobject vtables"""
    out = {}

    def put(a, role):
        if a is not None and a not in out:
            out[a] = role
    given = addr_of(text)
    put(given, 'the root given' + (' (a global word)' if text.startswith('g:') else ''))
    if t.vt:
        put(t.vt, 'vtable')
    for f, role in t.ctors:
        put(f, role)
    for g in sorted(t.globals):
        put(g, 'a global holding an instance')
    for _o, v, f in t.subs:
        put(v, 'a subobject vtable')
        put(f, 'stores a subobject vptr')
    return out


def accessors(rows):
    """{function addr: sorted offsets of the layout rows it reads / writes}"""
    out = {}
    for r in rows:
        for lab in r['readers'] + r['writers']:
            for m in SUB_RE.finditer(lab):
                out.setdefault(int(m.group(1), 16), set()).add(r['off'])
    return {f: sorted(o) for f, o in out.items()}


def names_offset(blob, off):
    """does the claim's text name this offset (`+4`, `G+4`, `+0x10`, `[0x..]+8`)"""
    return re.search(r'\+(?:%d|0[xX]0*%X)(?![0-9A-Za-z])' % (off, off), blob) is not None


def claim_rows(claims, addrs, acc):
    """-> (named, access_offset, access_other): the claims about the object, each {file, mark, fn, why, claim, offsets}"""
    named, a_off, a_other = [], [], []
    want = set(addrs)
    for c in claims:
        blob = ' '.join(str(c[k]) for k in CLAIM_CELLS if c.get(k) is not None)
        hit = sorted({int(m.group(1), 16) for m in ADDR_RE.finditer(blob)} & want)
        fn = addr_of(str(c.get('function') or c.get('address') or ''))
        row = {'file': c.get('_file', ''), 'mark': c.get('mark'), 'fn': f'sub_{fn:08X}' if fn else None,
               'claim': re.sub(r'\s+', ' ', str(c.get('claim') or c.get('summary') or c.get('text') or c.get('name') or ''))}
        if hit:
            row.update(why='names ' + ', '.join(f'0x{a:08X} ({addrs[a]})' for a in hit[:3]) + (f' +{len(hit) - 3}' if len(hit) > 3 else ''),
                       offsets=[], key=c.get('key'))
            named.append(row)
        elif fn in acc:
            offs = acc[fn]
            marked = [o for o in offs if names_offset(blob, o)]
            row.update(why=f'about sub_{fn:08X}, which accesses the layout at ' + ', '.join(f'+{o}' for o in offs[:6]) + (f' +{len(offs) - 6}' if len(offs) > 6 else ''),
                       offsets=marked, key=c.get('key'))
            (a_off if marked else a_other).append(row)
    return named, a_off, a_other


def pages_one_connection(kinds=('format', 'system', 'module')):
    """(fn, close): fn(addr) answers what qfact.documented_in(addr) answers (the same SQL, the same error row), over ONE qfact.connect(). documented_in connects
    for every address and a connect is a stat walk of src\\ and the library files (qdrops.ensure) + the signature: 0.24 s x the 8-16 addresses of an object (S112 QOBJFAST)"""
    import qblind
    import qfact
    state = {}

    def fn(addr):
        if qblind.on():
            return []
        try:
            if 'con' not in state:
                state['con'] = qfact.connect()[0]
            rows = state['con'].execute('SELECT kind, file, heading, MIN(line) AS line FROM mentions WHERE addr = ? '
                                        'GROUP BY kind, file, heading ORDER BY CASE kind WHEN \'format\' THEN 0 WHEN \'system\' '
                                        'THEN 1 ELSE 2 END, file, line', (addr,)).fetchall()
            return [dict(r) for r in rows if r['kind'] in kinds]
        except Exception as e:   # noqa: BLE001 - as qfact.documented_in: a library problem is a row, never a failure
            return [{'kind': 'error', 'file': '', 'heading': f'library index unavailable: {e!r}', 'line': 0}]

    def close():
        con = state.pop('con', None)
        if con is not None:
            con.close()
    return fn, close


def build(src, text, resolve=None, claims=None, names=None, pages_fn=None, lo=None, hi=None, want_class=True):
    """the whole page as data: (dict, the struct pieces for printing). claims / names / pages_fn are injectable (the selftest plants them)."""
    t0 = time.time()
    claims_all = load_all_claims() if claims is None else claims
    typed = [c for c in claims_all if c.get('kind')]
    names = qstruct.db_names() if names is None else names
    t, rows, al, sc = qstruct.struct_of(src, text, resolve, claims=typed)
    addrs = object_addrs(t, text)
    acc = accessors(rows)
    named, a_off, a_other = claim_rows(claims_all, addrs, acc)
    cls, cls_note = None, None
    if want_class:
        if t.vt is None:
            cls_note = f'no class: {text} has no vtable (a plain object / global block); the layout below is all of it'
        else:
            try:
                _t, cls = qstruct.class_of(src, text, resolve, names)
            except qstruct.StructError as e:
                cls_note = str(e)
    pages_close = None
    if pages_fn is None:
        pages_fn, pages_close = pages_one_connection()
    pages, seen = [], set()
    try:
        for a in list(addrs)[:16]:
            for p in pages_fn(a):
                k = (p['file'], p['heading'])
                if k in seen:
                    continue
                seen.add(k)
                pages.append(dict(p, addr=f'0x{a:08X}'))
    finally:
        if pages_close:
            pages_close()
    shown = [r for r in rows if (lo is None or r['off'] >= lo) and (hi is None or r['off'] <= hi)]
    return {'target': t.js(), 'addresses': [{'addr': f'0x{a:08X}', 'role': role, 'name': names.get(a)} for a, role in addrs.items()],
            'class': cls, 'class_note': cls_note, 'rows': shown, 'rows_total': len(rows),
            'claims': {'named': named, 'access_offset': a_off, 'access_other': a_other},
            'pages': pages, 'seconds': round(time.time() - t0, 2)}, (t, rows, al, sc, lo, hi)


def captured(fn, *a, **k):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        fn(*a, **k)
    return buf.getvalue().splitlines()


def cut_block(lines, is_row, limit, what):
    """keep the first `limit` lines that satisfy is_row (the others of the block are counted, the call for the rest is said)"""
    out, n, skipped = [], 0, 0
    for ln in lines:
        if is_row(ln):
            n += 1
            if n > limit:
                skipped += 1
                continue
        out.append(ln)
    if skipped:
        i = max(j for j, ln in enumerate(out) if is_row(ln))
        out.insert(i + 1, f'  ... {skipped} more {what} (--limit N shows more; --range LO-HI picks offsets)')
    return out


def claim_line(c, mark_offsets=False):
    claim = c['claim'] if len(c['claim']) <= 170 else c['claim'][:167] + '...'
    off = f"  [offset named: {', '.join('+' + str(o) for o in c['offsets'])}]" if c['offsets'] else ''
    return f"  {c['file'].replace('.json', '')} [{c.get('mark') or '-'}] {c['fn'] or ''}  {c['why']}{off}\n      {claim}"


def render(d, parts, text, limit, claims_limit, pages_limit):
    t, rows, al, sc, lo, hi = parts
    print(f'q obj {text}: {d["target"].get("label", text) if isinstance(d["target"], dict) else text}')
    print('== names (db): the object\'s own addresses')
    for x in d['addresses']:
        print(f'  {x["addr"]}  {x["role"]}' + (f'  {x["name"]}' if x['name'] else '  (no db name)'))
    print('== class (q class)')
    if d['class'] is not None:
        lines = captured(qstruct.print_class, d['class'], 0.0)
        for ln in cut_block(lines, lambda s: re.match(r'  s\d+ ', s) is not None, limit, 'slots'):
            print(ln)
    else:
        print('  ' + (d['class_note'] or 'skipped (--no-class)'))
    print('== layout (q struct)')
    lines = captured(qstruct.print_struct, t, rows, al, sc, d['seconds'], lo, hi)
    for ln in cut_block(lines, lambda s: re.match(r'  [+-]\d', s) is not None, limit, 'field rows'):
        print(ln)
    import qblind
    if qblind.on():        # S111 blind_leak_scan: under the blind switch the claims and pages sections are our own library: not printed at all (not even their 0-count headers)
        print(f'({d["seconds"]:.1f} s)')
        return
    c = d['claims']
    tot = len(c['named']) + len(c['access_offset']) + len(c['access_other'])
    print(f'== claims (db\\claims): {tot} about this object: {len(c["named"])} name one of its addresses, {len(c["access_offset"])} are about a function that '
          f'accesses it and name an offset, {len(c["access_other"])} about an accessing function without an offset')
    shown = 0
    for title, key in (('NAMED', 'named'), ('ACCESS, offset named', 'access_offset'), ('ACCESS', 'access_other')):
        for r in c[key]:
            if shown >= claims_limit:
                break
            if shown == 0 or r is c[key][0]:
                print(f' -- {title}')
            print(claim_line(r))
            shown += 1
    if tot > shown:
        print(f'  ... {tot - shown} more claims (--claims-limit N)')
    print(f'== pages naming it (q fact: docs\\formats / systems / modules): {len(d["pages"])}')
    for p in d['pages'][:pages_limit]:
        print(f'  {p["file"]}:{p["line"]}  [{p["kind"]}]  {p["heading"]}  (names {p["addr"]})')
    if len(d['pages']) > pages_limit:
        print(f'  ... {len(d["pages"]) - pages_limit} more pages (--pages-limit N)')
    print(f'({d["seconds"]:.1f} s)')


def main(argv, con):
    import argparse
    ap = argparse.ArgumentParser(prog='q obj', description=__doc__.split('\n')[0])
    ap.add_argument('target', help='0xVTABLE | vt:ADDR | g:ADDR | sub_X | ctor:sub_X')
    ap.add_argument('--range', help='only the layout offsets LO-HI')
    ap.add_argument('--limit', type=int, default=60, help='layout rows / class slots shown (default 60)')
    ap.add_argument('--claims-limit', type=int, default=25)
    ap.add_argument('--pages-limit', type=int, default=12)
    ap.add_argument('--no-class', action='store_true')
    ap.add_argument('--no-cache', action='store_true')
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    lo, hi = qstruct._range(a.range) if a.range else (None, None)
    src = qslice.QSource(con, use_cache=not a.no_cache)
    d, parts = build(src, a.target, qstruct._resolver(con), lo=lo, hi=hi, want_class=not a.no_class)
    if a.json:
        print(json.dumps(d, indent=1, default=str))
        return 0
    render(d, parts, a.target, a.limit, a.claims_limit, a.pages_limit)
    return 0
