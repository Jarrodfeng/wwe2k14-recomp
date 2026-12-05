r"""q pach (S111 PACHTABLE): the game's PACH {leaf id, handler} tables, each row with the pac it is passed for and the global it fills.

    py tools/q/q.py pach [--holder ADDR | --pac NAME | --handler sub_X | --leaf N] [--shape] [--rebuild] [--json]

The game loads the leaves of a pac through a table of 8-byte rows {u32 leaf id, u32 handler}, sorted by leaf id. The walker
(sub_834245D8) reads the table pointer at [reader+48] and the row count at [reader+52]; the reader is made by sub_83424528(this,
name, table, count, flag), so EVERY direct call site of sub_83424528 whose table (r5) and count (r6) are constants names one table:
`q callargs sub_83424528 r4 r5 r6` is the source (an in-process call of qcallargs). The rows are read from the image
(out/harness/index/image.bin, initial values); the pac is the name string(s) the site passes (r4, e.g. a /BATL/XXXX path: the pac
file behind it is not mapped here).  A site whose r5 / r6 are the ctor's own fields of its `this` ([in_r3 + 48] / [in_r3 + 52]:
sub_828047E8+0x14C, the follow-up request) re-passes the table of the reader it runs on: its function's vtable(s) (q vtable --of)
name the class, and the tables are those of the constant sites whose object is given that vtable (the word stored at +0 of the
ctor's r3 after the call); every other store of that vtable is listed when it is neither such a builder nor one of the class's
own slots.  Per distinct handler: the holder global(s) = the absolute address at the root of its field writes ([0xADDR],
[[0xADDR]+4], an indexed [(i << 2)+2205588448] the summary prints in decimal); a handler with none of its own is followed ONE
call level, each holder marked with the callee it came from (via sub_Y); a callee called from more than VIA_MAX_CALLERS
functions is a shared utility (the allocator, the thread table) and is not followed (named as not followed).
--shape also lists runs found by SHAPE only (>= 3 sorted {id < 0x10000, function start} rows in the image) that no reader call
site passes: a cross-check that no reader table is missed, NOT PACH tables (0x820664F0 is the UIPR command-opcode table, 0x8200F580
a {mask, fn} panel action table), each with the first q fact that names its address.
Not stated by the handlers' text, so not listed: the record size (read it in the handler: q decomp HANDLER).
Cached beside the q index (pach.s1.json; the key is the size and mtime of image.bin, index.db and the modules in DEPS);
--rebuild ignores it. Errors: `q pach: ...` on stderr, exit 2.
"""
import argparse
import array
import hashlib
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

BASE = 0x82000000
CTOR = 0x83424528          # the reader constructor: r3 this, r4 name, r5 table, r6 count, r7 flag
MIN_SHAPE = 3
MAX_KEY = 0x10000
CAP = 6                    # holders shown per row
PLANT = os.environ.get('WWE_QPACH_PLANT', '')      # selftest only: 'nosort' / 'nofunc' switch ONE shape rule off so its planted twin is seen to fail
ABS_RE = re.compile(r'0x(8[0-9A-Fa-f]{7})')
DEC_RE = re.compile(r'(?<![\w@#])(\d{10})(?!\w)')      # a global the decomp summary folded into an indexed address, printed in decimal
SUB_RE = re.compile(r'sub_([0-9A-F]{8})')
VIA_MAX_CALLERS = 8        # a callee called from more functions is a shared utility (sub_82C2DCD8: 1911, sub_82C2D940: 467): its globals are not the leaf's
COPY_DEFS = ('[in_r3 + 48]', '[in_r3 + 52]')       # r5 / r6 of a site re-passing the table of the reader it runs on (the ctor's own +48 / +52)
DEPS = ('qpach.py', 'qcallargs.py', 'qslice.py', 'qdecomp.py', 'qdecomp_phi.py', 'qswitch.py', 'qdecomp_range.py', 'qvtable.py', 'qwords.py')


class PachError(Exception):
    pass


# ---- pure parts (the selftest drives these) ---------------------------------------------------------------------------------------------------------
def words_of(data):
    a = array.array('I')
    a.frombytes(data[:len(data) // 4 * 4])
    if sys.byteorder == 'little':
        a.byteswap()
    return a


def shape_tables(words, funcs, base=BASE, min_rows=MIN_SHAPE):
    """-> [(start_addr, [(leaf, handler)])]: maximal runs of rows {id < 0x10000 strictly ascending, function start}"""
    out = []
    n = len(words)
    i = 0
    while i + 1 < n:
        k, h = words[i], words[i + 1]
        if k < MAX_KEY and (PLANT == 'nofunc' or h in funcs):
            rows = [(k, h)]
            j = i + 2
            while j + 1 < n:
                k2, h2 = words[j], words[j + 1]
                if k2 >= MAX_KEY or not (PLANT == 'nofunc' or h2 in funcs) or (PLANT != 'nosort' and k2 <= rows[-1][0]):
                    break
                rows.append((k2, h2))
                j += 2
            if len(rows) >= min_rows:
                out.append((base + 4 * i, rows))
                i = j
                continue
        i += 1
    return out


def holders_of(write_addrs):
    """the absolute globals at the root of field writes ('[0x836F2C20]+4' -> 0x836F2C20; '[(i << 2)+2205588448]' -> 0x83769BE0), first-seen order,
    no duplicates; the leftmost absolute address of a write is its root"""
    seen = []
    for s in write_addrs:
        c = [(m.start(), int(m.group(1), 16)) for m in ABS_RE.finditer(s)]
        c += [(m.start(), int(m.group(1))) for m in DEC_RE.finditer(s) if BASE <= int(m.group(1)) < 0x90000000]
        if c:
            a = min(c)[1]
            if a not in seen:
                seen.append(a)
    return seen


def via_pick(cands, ncallers, cap=VIA_MAX_CALLERS):
    """cands = [(callee, [holders])] in call order -> (taken [(callee, [holders])], skipped [callee]): a callee called from more than `cap`
    functions is a shared utility whose globals are not the leaf's (skipped = such callees that had holders)"""
    taken, skipped = [], []
    for sub, hs in cands:
        if ncallers.get(sub, 0) > cap:
            if hs:
                skipped.append(sub)
        elif hs:
            taken.append((sub, hs))
    return taken, skipped


def site_class(lines, rel):
    """the vtable word the caller stores at +0 of the object it built at the ctor call at +rel (`[OBJ] = 0xV` after `call#REL sub_83424528(r3=OBJ, ...)`
    in the decomp lines), or None: the object keeps the ctor's own 0x821C2AAC"""
    call = re.compile(r'\+%X\s+call#%X sub_%08X(?: \([^)]*\))?\(r3=([^,)]+)' % (rel, rel, CTOR))
    store = None
    for ln in lines:
        if store is None:
            m = call.search(ln)
            if m:
                store = re.compile(r'\[%s\] = 0x([0-9A-Fa-f]{8})\b' % re.escape(m.group(1).strip()))
            continue
        m = store.search(ln)
        if m:
            return int(m.group(1), 16)
    return None


def cstr(data, a, base=BASE, maxlen=40):
    o = a - base
    if o < 0 or o >= len(data):
        return None
    e = data.find(b'\0', o, o + maxlen + 1)
    if e - o < 3 or e < 0:
        return None
    b = data[o:e]
    return b.decode('ascii') if all(32 <= c < 127 for c in b) else None


# ---- the index --------------------------------------------------------------------------------------------------------------------------------------
def image_path():
    import qwords
    p = qwords.image_path()
    if not p:
        raise PachError('no game image (out/harness/index/image.bin): build the q index first (py tools\\q\\build_index.py)')
    return p


def _stamp(p):
    st = os.stat(p)
    return [os.path.basename(p), st.st_size, st.st_mtime_ns]


def cache_key(img_path, db_path):
    mods = [os.path.join(HERE, m) for m in DEPS]
    return json.dumps([_stamp(img_path), _stamp(db_path)] + [_stamp(p) for p in mods if os.path.exists(p)])


def holders_of_func(con, addr, cache):
    import qdecomp
    if addr in cache:
        return cache[addr]
    try:
        s = qdecomp.decompile(con, addr)['summary']
    except qdecomp.DecompError as e:
        cache[addr] = ([], [], [], f'no decomp ({e})')
        return cache[addr]
    own = holders_of([w['addr'] for w in s['writes']])
    taken, skipped = [], []
    if not own:
        cands, ncall = [], {}
        for c in s['calls']:
            m = SUB_RE.search(c)
            if not m or f'sub_{m.group(1)}' in ncall:
                continue
            sub = int(m.group(1), 16)
            try:
                cs = qdecomp.decompile(con, sub)['summary']
            except qdecomp.DecompError:
                continue
            name = f'sub_{sub:08X}'
            cands.append((name, holders_of([w['addr'] for w in cs['writes']])))
            ncall[name] = con.execute("SELECT COUNT(DISTINCT src) FROM edges WHERE dst = ? AND kind IN ('call', 'tail')", (sub,)).fetchone()[0]
        taken, skipped = via_pick(cands, ncall)
    cache[addr] = (own, taken, skipped, '')
    return cache[addr]


def copy_resolve(con, img, s, tables, builders):
    """a site re-passing its own reader's table -> {site, classes, tables, unchecked} (tables empty when no constant site builds that class)"""
    import qvtable
    vts = sorted({int(p['vtable'], 16) for p in qvtable.of_func(con, img, s['caller_addr'])['points']})
    found = [t for t in sorted(tables) if set(tables[t]['classes']) & set(vts)]
    unchecked = []
    for vt in vts:
        slots = {w for _slot, _at, w in qvtable.read_table(con, img, vt)}
        for (f,) in con.execute("SELECT DISTINCT func FROM imms WHERE value = ? AND op LIKE 'lis+%'", (vt,)):
            if f not in slots and f not in builders.get(vt, set()) and f'sub_{f:08X}' not in unchecked:
                unchecked.append(f'sub_{f:08X}')
    return {'classes': vts, 'tables': found, 'unchecked': unchecked}


def build(con):
    import qcallargs
    import qdecomp
    import qslice
    import qvtable
    img_path = image_path()
    with open(img_path, 'rb') as f:
        data = f.read()
    words = words_of(data)
    img = qvtable.Img(img_path)
    funcs = {r[0] for r in con.execute('SELECT addr FROM funcs')}
    src = qslice.QSource(con)
    res = qcallargs.callargs(src, CTOR, ['r4', 'r5', 'r6'], con=con, indirect=False)
    lines_of = {}

    def klass(s):
        ca = s['caller_addr']
        if ca not in lines_of:
            try:
                lines_of[ca] = qdecomp.decompile(con, ca)['lines']
            except qdecomp.DecompError:
                lines_of[ca] = []
        return site_class(lines_of[ca], s['rel']) if s['rel'] is not None else None
    tables, opaque, copies, builders = {}, [], [], {}
    for s in res['sites']:
        a = s['args']
        site = f'{s["caller"]}+0x{s["rel"]:X}' if s['rel'] is not None else s['caller']
        if a['r5']['kind'] != 'const' or a['r6']['kind'] != 'const':
            if (a['r5'].get('def'), a['r6'].get('def')) == COPY_DEFS:
                copies.append((site, s))
            else:
                opaque.append(site)
            continue
        t, n = a['r5']['values'][0], a['r6']['values'][0]
        names = [cstr(data, v) for v in a['r4']['values']] if a['r4']['kind'] in ('const', 'set') else []
        e = tables.setdefault(t, {'addr': t, 'count': n, 'pacs': [], 'sites': [], 'classes': []})
        e['count'] = max(e['count'], n)
        for nm in names:
            if nm and nm not in e['pacs']:
                e['pacs'].append(nm)
        e['sites'].append(site)
        v = klass(s)
        if v is not None:
            if v not in e['classes']:
                e['classes'].append(v)
            builders.setdefault(v, set()).add(s['caller_addr'])
    copy_sites = []
    for site, s in copies:
        c = copy_resolve(con, img, s, tables, builders)
        if not c['tables']:
            opaque.append(site)
            continue
        c['site'] = site
        for t in c['tables']:
            tables[t]['sites'].append(site + ' (copy)')
        copy_sites.append(c)
    hcache = {}
    for t in sorted(tables):
        e = tables[t]
        e['rows'] = []
        for i in range(e['count']):
            o = (t - BASE) + 8 * i
            leaf, h = words[o // 4], words[o // 4 + 1]
            row = {'leaf': leaf, 'handler': h, 'is_func': h in funcs}
            if h in funcs:
                own, via, skipped, note = holders_of_func(con, h, hcache)
                allh = list(own)
                for _sub, hs in via:
                    allh += [x for x in hs if x not in allh]
                row['holders'], row['via'], row['skipped'] = allh, [[sub, hs] for sub, hs in via], skipped
                if note:
                    row['note'] = note
            e['rows'].append(row)
    passed = sorted(tables.values(), key=lambda e: e['addr'])
    covered = set()
    for e in passed:
        covered.update(range(e['addr'], e['addr'] + 8 * e['count'], 8))
    shape_only = []
    for start, rows in shape_tables(words, funcs):
        if start not in covered and not any(start + 8 * i in covered for i in range(len(rows))):
            shape_only.append({'addr': start, 'count': len(rows), 'rows': [{'leaf': k, 'handler': h} for k, h in rows]})
    return {'tables': passed, 'opaque_sites': opaque, 'copy_sites': copy_sites, 'shape_only': shape_only}


def load(con, rebuild=False):
    import q as qm
    img_path = image_path()
    d = os.path.dirname(qm.DB)
    key = cache_key(img_path, qm.DB)
    cp = os.path.join(d, 'pach.s1.json')
    if not rebuild:
        try:
            with open(cp, encoding='utf-8') as fh:
                c = json.load(fh)
            if c.get('key') == key:
                return c['res']
        except (OSError, ValueError, KeyError, TypeError):
            pass
    res = build(con)
    tmp = f'{cp}.{os.getpid()}.tmp'
    try:
        with open(tmp, 'w', encoding='utf-8') as fh:
            json.dump({'key': key, 'res': res}, fh)
        os.replace(tmp, cp)
    except OSError:
        pass
    return res


# ---- the query --------------------------------------------------------------------------------------------------------------------------------------
def parse_addr(s):
    m = re.fullmatch(r'(?:g:)?(?:sub_|0[xX])?([0-9A-Fa-f]{8})', s.strip())
    if not m:
        raise PachError(f'{s}: not an address (8 hex digits: 0x83..., g:0x83..., sub_82...)')
    return int(m.group(1), 16)


def select(res, holder=None, pac=None, handler=None, leaf=None):
    out = []
    for t in res['tables']:
        if pac and not any(pac.lower() in p.lower() for p in t['pacs']):
            continue
        rows = [r for r in t['rows']
                if (holder is None or holder in r.get('holders', []))
                and (handler is None or r['handler'] == handler)
                and (leaf is None or r['leaf'] == leaf)]
        if rows:
            out.append((t, rows))
    return out


def fact_lines(addrs):
    """{addr: 'FILE:LINE text'} of the first q fact naming each address (the shape-only finds); {} when the library index is unavailable"""
    out = {}
    try:
        import qfact
        fc, _ = qfact.connect()
    except Exception:  # noqa: BLE001  (the library index is optional here: the finds print without it)
        return out
    try:
        for a in addrs:
            r = qfact.search(fc, [f'0x{a:08X}'], limit=1)
            if r['hits']:
                h = r['hits'][0]
                ln = h['lines'][0] if h['lines'] else {'line': h['line'], 'text': h['heading']}
                t = ln['text']
                out[a] = f'{h["file"]}:{ln["line"]} ' + (t[:117] + '...' if len(t) > 120 else t)
    finally:
        fc.close()
    return out


def holder_text(r, cap=CAP):
    """'holder A, B' | 'holder A (via sub_X); B (via sub_Y)' | 'no holder global found', +N more past `cap`, the utilities not followed"""
    hl = r.get('holders', [])
    groups = [(sub, hs) for sub, hs in r.get('via') or []] or [(None, hl)]
    seen, out, printed = set(), [], 0
    for sub, hs in groups:
        new = [h for h in hs if h not in seen]
        seen.update(new)
        room = cap - printed
        if not new or room <= 0:
            continue
        out.append(', '.join(f'0x{h:08X}' for h in new[:room]) + (f' (via {sub})' if sub else ''))
        printed += min(room, len(new))
    s = ('holder ' + '; '.join(out)) if out else 'no holder global found'
    if len(hl) > printed:
        s += f' +{len(hl) - printed} more (q pach --handler sub_{r["handler"]:08X} --json)'
    if r.get('skipped'):
        s += f'  [shared utilities not followed: {", ".join(r["skipped"])}]'
    return s


def print_result(res, sel, con, flt, shape):
    import qvtable
    names = qvtable.db_names()

    def fn(a):
        r = con.execute('SELECT name FROM funcs WHERE addr = ?', (a,)).fetchone()
        n = r['name'] if r else f'0x{a:08X}'
        return n + (f' [{names[a]}]' if a in names else '')
    total = sum(len(t['rows']) for t in res['tables'])
    cps = res.get('copy_sites', [])
    print(f'q pach: {len(res["tables"])} tables passed to the PACH reader (sub_83424528 call sites with constant table and count), {total} rows; '
          f'{len(cps)} call site(s) re-pass the table of the reader they run on; {len(res["opaque_sites"])} pass an unresolved table; '
          f'{len(res["shape_only"])} sorted {{id, function}} run(s) found by shape, not passed to the reader'
          + (f'; filter: {flt}' if flt else ''))
    nrows = 0
    for t, rows in sel:
        nrows += len(rows)
        print(f'table 0x{t["addr"]:08X}  {t["count"]} rows  pac name(s): {", ".join(t["pacs"]) or "? (formed at runtime)"}  passed at: {", ".join(t["sites"])}')
        for r in rows:
            print(f'  leaf {r["leaf"]:>4}  at 0x{t["addr"] + 8 * t["rows"].index(r):08X}  handler {fn(r["handler"]) if r["is_func"] else "0x%08X (not a function start)" % r["handler"]}'
                  f'  ->  {holder_text(r)}' + (f'  [{r["note"]}]' if r.get('note') else ''))
    if not sel:
        print('  no row matches' + (f' ({flt})' if flt else ''))
    print(f'{nrows} row(s) shown in {len(sel)} table(s)')
    for c in cps:
        print(f'copy site {c["site"]}: r5 / r6 = this+48 / this+52, the table of the reader it runs on (class {", ".join(f"0x{v:08X}" for v in c["classes"])}) '
              f'= table(s) {", ".join(f"0x{t:08X}" for t in c["tables"])}'
              + (f'; stores of that vtable not checked: {", ".join(c["unchecked"])}' if c['unchecked']
                 else '; every other store of that vtable is a builder above or one of its own slots'))
    if shape:
        print(f'found by shape only ({len(res["shape_only"])}): sorted {{id, function}} runs in the image, not passed to the reader: NOT known to be PACH '
              'tables (a cross-check that no reader table is missed)')
        for s in res['shape_only']:
            print(f'  0x{s["addr"]:08X}  {s["count"]} rows  id {s["rows"][0]["leaf"]}..{s["rows"][-1]["leaf"]}  first function {fn(s["rows"][0]["handler"])}'
                  + (f'  | named: {s["named"]}' if s.get('named') else '  | no q fact names it'))
    elif res['shape_only']:
        print(f'({len(res["shape_only"])} sorted {{id, function}} run(s) found by shape, not passed to the reader: q pach --shape)')
    if res['opaque_sites']:
        print('register-passed call sites (the table is a runtime value): ' + ', '.join(res['opaque_sites']))


def main(argv, con, resolve):
    ap = argparse.ArgumentParser(prog='q pach', description=__doc__.split('\n\n')[0])
    ap.add_argument('--holder', metavar='ADDR', help='the rows whose handler stores into this global (0x836F2C20 / g:0x836F2C20)')
    ap.add_argument('--pac', metavar='NAME', help='the tables passed for a pac name containing NAME (e.g. MSC1)')
    ap.add_argument('--handler', metavar='sub_X', help='the rows whose handler is this function')
    ap.add_argument('--leaf', type=lambda x: int(x, 0), help='only this leaf id')
    ap.add_argument('--shape', action='store_true', help='also list tables found by shape only')
    ap.add_argument('--rebuild', action='store_true')
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    res = load(con, a.rebuild)
    h = parse_addr(a.holder) if a.holder else None
    hd = None
    if a.handler:
        hd = resolve(con, a.handler)[0]
    flt = ' '.join(x for x in (f'holder 0x{h:08X}' if h else '', f'pac {a.pac}' if a.pac else '', f'handler 0x{hd:08X}' if hd else '',
                               f'leaf {a.leaf}' if a.leaf is not None else '') if x)
    sel = select(res, h, a.pac, hd, a.leaf)
    if a.shape:
        named = fact_lines([s['addr'] for s in res['shape_only']])
        for s in res['shape_only']:
            s['named'] = named.get(s['addr'])
    if a.json:
        print(json.dumps({'tables': [dict(t, rows=rows) for t, rows in sel], 'opaque_sites': res['opaque_sites'], 'copy_sites': res.get('copy_sites', []),
                          'shape_only': res['shape_only'] if a.shape else len(res['shape_only'])}, indent=1))
        return 0
    print_result(res, sel, con, flt, a.shape)
    return 0
