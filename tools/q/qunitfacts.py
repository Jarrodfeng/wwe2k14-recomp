r"""qunitfacts (lane UNITFACTS): `q unitfacts` prints the facts of EVERY function of a unit in one call, so an audit does not script them one function at a time.

    py tools\q\q.py unitfacts UNIT_ID|sub_X [--blind] [--json]

UNIT_ID = the unit's id (digits); sub_X / 0xADDR / 8 hex digits = a function address, its unit is used. One block per member function, biggest first:
address, size, instructions, shape class (qshape), its strings (strrefs), the text ids it passes to a text consumer with their text (qreadrole_ids.passed_ids through
qreadrole_extra.Lookups; when no consumer is known the immediates equal to an id, marked as chance-prone), the absolute addresses its decomp header reads with the words the
image holds (qreadgpu.image_values), its outside callers (unit, call sites; observed indirect callers marked obs), its callees outside the unit, its D3D calls (qsheetgpu),
the classes its strings / vtables name (qreadrole_extra.merge_classes). Then a unit footer: lo / hi / n_funcs, the units that call into it.
--blind: nothing our own readings or labels produced: no db / game names, no stored purpose, no page, no `q read` text; every function is a raw sub_ address. The facts are
the game's own (index tables, string tables, the image). Without --blind the db label of a function and the unit's stored purpose / system are added.
"""
import argparse
import collections
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

MAX_STRINGS = 12
STR_CHARS = 90
MAX_IDS = 12
MAX_CALLEES = 12
MAX_UNITS = 8
MAX_SITES = 4
MAX_READS = 12
EDGE_KINDS = ("call", "tail")
TEXT_OPS = ('li', 'lis+ori')
MIN_TEXT_ID = 1000


class UnitFactsError(Exception):
    pass


def parse_target(s):
    """('unit', id) for digits of up to 6 figures, else ('addr', address) for sub_X / 0xX / hex; UnitFactsError otherwise"""
    t = s.strip()
    if re.fullmatch(r'\d{1,6}', t):
        return 'unit', int(t)
    m = re.fullmatch(r'(?:sub_|0x)?([0-9A-Fa-f]{6,8})', t)
    if not m:
        raise UnitFactsError('q unitfacts: %r is neither a unit id nor a function address (sub_82ABCDEF)' % s)
    return 'addr', int(m.group(1), 16)


def clean(t, n=STR_CHARS):
    return re.sub(r'\s+', ' ', t or '').strip()[:n]


class Deps:
    """what the facts need besides the two index connections; the real run fills it (real_deps), a test plants its own.
    texts {id: text}; consumers () -> (set, set); listing (addr) -> insns; vtmap {vt: class}; shape (addr) -> (cls | None); header (addr) -> block lines; image bytes;
    gpu {func: Counter {(callee, how): sites}}; observed (addr) -> [(func, site, runs)]; label (addr) -> name | None; purpose (uid) -> str"""

    def __init__(self, texts=None, consumers=None, listing=None, vtmap=None, shape=None, header=None, image=None, gpu=None, observed=None, label=None, purpose=None):
        self.texts = texts or {}
        self.consumers = consumers or (lambda: (set(), set()))
        self.listing = listing or (lambda a: [])
        self.vtmap = vtmap or {}
        self.shape = shape or (lambda a: None)
        self.header = header or (lambda a: [])
        self.image = image
        self.gpu = gpu or {}
        self.observed = observed or (lambda a: [])
        self.label = label or (lambda a: None)
        self.purpose = purpose or (lambda u: '')


def unit_of_addr(units, ix, a):
    r = units.execute('select unit_id from units where func=?', (a,)).fetchone()
    if r:
        return r[0]
    import qnames
    o = qnames.owner(ix, a)
    r = units.execute('select unit_id from units where func=?', (o,)).fetchone() if o else None
    return r[0] if r else None


def collect(ix, units, uid, d):
    """-> dict(unit, lo, hi, n_funcs, funcs [per function dicts, biggest first], callers_in [(unit, sites)]) of unit uid; d = Deps"""
    import qreadrole_extra
    import qreadrole_ids
    import qreadgpu
    u = units.execute('select lo,hi,n_funcs from unit where unit_id=?', (uid,)).fetchone()
    if not u:
        raise UnitFactsError('q unitfacts: no unit %s' % uid)
    lo, hi, nf = u
    members = sorted(r[0] for r in units.execute('select func from units where unit_id=?', (uid,)))
    mset = set(members)
    size = {a: (s, i) for a, s, i in ix.execute('select addr,size,insns from funcs where addr between ? and ?', (lo, hi)) if a in mset}
    strs = collections.defaultdict(list)
    for f, t in ix.execute('select r.func, s.text from strrefs r left join strings s on s.addr=r.addr where r.func between ? and ? order by r.func, r.addr', (lo, hi)):
        if f in mset and t and clean(t) and clean(t) not in strs[f]:
            strs[f].append(clean(t))
    imms = ix.execute('select func, site, value, op from imms where func between ? and ?', (lo, hi)).fetchall()
    slots = ix.execute('select vt, func from rtti_slot where func between ? and ?', (lo, hi)).fetchall()
    cons, sites = d.consumers()
    use_cons = bool(cons) and len(cons) > len(qreadrole_ids.WRAPPERS) + 1
    unit_cache = {}

    def unit_of(a):
        if a not in unit_cache:
            unit_cache[a] = unit_of_addr(units, ix, a)
        return unit_cache[a]

    funcs = []
    callers_in = collections.Counter()
    for a in sorted(mset, key=lambda x: (-size.get(x, (0, 0))[0], x)):
        sz, ni = size.get(a, (0, 0))
        mine = [r for r in imms if r[0] == a]
        cand = [r for r in mine if r[3] in TEXT_OPS and r[2] in d.texts]
        if cand and use_cons:
            tids = qreadrole_ids.text_ids_of(qreadrole_ids.passed_ids(d.listing(a), cons, sites, d.texts), d.texts)
            chance = False
        elif cand:
            tids, chance = qreadrole_extra.text_ids_chance(mine, {a}, d.texts), True
        else:
            tids, chance = [], False
        cls = qreadrole_extra.merge_classes(qreadrole_ids.classes_of_strings(strs.get(a, [])), qreadrole_extra.classes_of(mine, [s for s in slots if s[1] == a], {a}, d.vtmap))
        image = []
        blk = d.header(a)
        if blk:
            for ln in qreadgpu.image_values(list(blk), d.image):
                if ln.strip().startswith('image values'):
                    image.append(ln.split(': ', 1)[1] if ': ' in ln else ln.strip())
        outer = collections.defaultdict(list)
        for s, site in ix.execute("select src, site from edges where dst=? and kind in ('call','tail')", (a,)):
            if s not in mset and s != a:
                outer[unit_of(s)].append((s, site, 'd'))
        for fn, site, runs in d.observed(a):
            if fn not in mset:
                outer[unit_of(fn)].append((fn, site, 'obs x%s' % runs))
        for un, rows in outer.items():
            callers_in[un] += len(rows)
        callees = collections.Counter()
        for dst, in ix.execute("select dst from edges where src=? and kind in ('call','tail')", (a,)):
            if dst not in mset:
                callees[dst] += 1
        gpu = collections.Counter()
        for (callee, how), n in d.gpu.get(a, {}).items():
            gpu[(callee, how)] += n
        funcs.append({'addr': a, 'size': sz, 'insns': ni, 'shape': d.shape(a), 'strings': strs.get(a, []), 'text_ids': [(i, n, t) for i, n, t in tids], 'text_chance': chance,
                      'image_values': image, 'callers': {k: v for k, v in outer.items()}, 'callees': dict(callees), 'd3d': dict(gpu), 'classes': [list(c) for c in cls],
                      'label': d.label(a)})
    return {'unit': uid, 'lo': lo, 'hi': hi, 'n_funcs': nf, 'funcs': funcs, 'callers_in': sorted(callers_in.items(), key=lambda kv: (-kv[1], str(kv[0]))), 'purpose': d.purpose(uid)}


def sub(a):
    return 'sub_%08X' % a


def lines(r, blind):
    """the printed text of collect()'s result; blind: no label, no purpose (nothing our readings produced)"""
    out = ['== unit %s  %d functions' % (r['unit'], len(r['funcs']))]
    if not blind and r.get('purpose'):
        out.append('stored purpose: ' + r['purpose'])
    for f in r['funcs']:
        a = f['addr']
        nm = '' if blind or not f.get('label') else '  ' + f['label']
        out.append('-- %s  %dB  %di  shape %s%s' % (sub(a), f['size'], f['insns'], f['shape'] or '-', nm))
        s = f['strings']
        out.append('   strings: ' + (' | '.join('"%s"' % x for x in s[:MAX_STRINGS]) + (' (+%d more)' % (len(s) - MAX_STRINGS) if len(s) > MAX_STRINGS else '') if s else 'none'))
        if f['text_ids']:
            out.append('   text ids%s: ' % (' (chance: no text consumer known)' if f['text_chance'] else '') +
                       '; '.join('%d x%d "%s"' % (i, n, clean(t, 70)) for i, n, t in f['text_ids'][:MAX_IDS]))
        else:
            out.append('   text ids: none')
        out.append('   reads: ' + ('; '.join(f['image_values'][:MAX_READS]) if f['image_values'] else 'none'))
        cs = sorted(f['callers'].items(), key=lambda kv: (-len(kv[1]), str(kv[0])))
        parts = []
        for un, rows in cs[:MAX_UNITS]:
            rows = sorted(rows)
            parts.append('unit %s x%d (%s%s)' % (un if un is not None else '-', len(rows), ' '.join('%s@%08X%s' % (sub(s), site or 0, '' if how == 'd' else ' ' + how) for s, site, how in rows[:MAX_SITES]),
                                              ' ...' if len(rows) > MAX_SITES else ''))
        out.append('   callers outside: ' + ('; '.join(parts) + (' (+%d more units)' % (len(cs) - MAX_UNITS) if len(cs) > MAX_UNITS else '') if parts else 'none'))
        ce = sorted(f['callees'].items(), key=lambda kv: (-kv[1], kv[0]))
        out.append('   callees outside: ' + (' '.join('%s x%d' % (sub(x), n) for x, n in ce[:MAX_CALLEES]) + (' (+%d more)' % (len(ce) - MAX_CALLEES) if len(ce) > MAX_CALLEES else '') if ce else 'none'))
        g = sorted(f['d3d'].items(), key=lambda kv: (-kv[1], kv[0]))
        out.append('   d3d: ' + ('%d call sites: ' % sum(f['d3d'].values()) + ' '.join('%s x%d%s' % (sub(x), n, '' if h == 'd' else ' ' + h) for (x, h), n in g[:MAX_CALLEES]) if g else 'none'))
        out.append('   classes: ' + ('; '.join('%s: %s' % (c, t) for c, t in f['classes']) if f['classes'] else 'none'))
    ci = r['callers_in']
    out.append('== footer: unit %s  lo %08X  hi %08X  n_funcs %s' % (r['unit'], r['lo'], r['hi'], r['n_funcs']))
    out.append('callers-in units (call sites into the unit from outside): ' + (' '.join('%s x%d' % (un if un is not None else '-', n) for un, n in ci[:MAX_UNITS * 2]) if ci else 'none'))
    if not blind and r.get('system'):
        out.append('page: ' + r['system'])
    return out


def jsonable(r, blind):
    fs = []
    for f in r['funcs']:
        g = dict(f)
        g['addr'] = sub(f['addr'])
        g['callers'] = {str(k): [[sub(s), site, how] for s, site, how in v] for k, v in f['callers'].items()}
        g['callees'] = {sub(k): v for k, v in f['callees'].items()}
        g['d3d'] = ['%s %s x%d' % (sub(c), h, n) for (c, h), n in f['d3d'].items()]
        if blind:
            g.pop('label', None)
        fs.append(g)
    o = dict(r, funcs=fs, callers_in=[[str(u), n] for u, n in r['callers_in']])
    if blind:
        o.pop('purpose', None)
        o.pop('system', None)
    return o


def real_deps(ix, units, blind):
    import qnames
    import qreaddeep
    import qreadrole_extra
    import qseen
    import qsheet
    import qsheetgpu
    import qshape
    lk = qreadrole_extra.Lookups(ix)
    con = qreaddeep.connect()
    sh = qshape.Shaper(con)

    def shape(a):
        try:
            s = sh.shape(a)
        except Exception:
            return None
        return s.cls if s else None

    def header(a):
        return qreaddeep.func_block(con, a, omit_body=True)

    def observed(a):
        try:
            return [(f, s, n) for f, s, n in qseen.callers_of(a)]
        except (qseen.SeenError, OSError):
            return []
    cx = types_ns(ix=ix, seen=qsheet.ro(qseen.SEEN_DB), vc=qsheet.ro(qseen.vdb_file()))
    d = Deps(texts=lk.texts(), consumers=lk.consumers, listing=lk.listing, vtmap=lk.vtmap(), shape=shape, header=header, observed=observed)
    d.gpu_ctx = (cx, qsheetgpu)
    d.blind = blind
    return d


def types_ns(**kw):
    import types
    return types.SimpleNamespace(**kw)


def attach_gpu(d, lo, hi):
    cx, qsheetgpu = d.gpu_ctx
    d.gpu = qsheetgpu.real_calls(qsheetgpu.calls(cx, lo, hi, xdk=qsheetgpu.xdk_for(cx)))


def blind_of(a):
    """S111 QBLIND review: unitfacts' own --blind and q's one switch (q --blind / WWE_Q_BLIND=1) are the same thing. q.main strips --blind from the
    words before the verb sees them (qblind.take), so the switch is read here; --blind stays for a direct call of main()."""
    import qblind
    return bool(a.blind) or qblind.on()


def main(argv):
    ap = argparse.ArgumentParser(prog='q unitfacts', add_help=False)
    ap.add_argument('target', nargs='?')
    ap.add_argument('--blind', action='store_true')
    ap.add_argument('--json', action='store_true')
    a, rest = ap.parse_known_args(argv)
    if rest or not a.target:
        raise UnitFactsError('q unitfacts: usage: unitfacts UNIT_ID|sub_X [--blind] [--json]')
    a.blind = blind_of(a)
    import qnames
    import qsheet
    import qunits
    ix = qsheet.ro(qnames.INDEX_DB)
    units = qsheet.ro(qunits.UNITS_DB)
    kind, v = parse_target(a.target)
    uid = v if kind == 'unit' else unit_of_addr(units, ix, v)
    if uid is None:
        raise UnitFactsError('q unitfacts: sub_%08X is in no unit' % v)
    lo, hi = units.execute('select lo,hi from unit where unit_id=?', (uid,)).fetchone() or (None, None)
    if lo is None:
        raise UnitFactsError('q unitfacts: no unit %s' % uid)
    d = real_deps(ix, units, a.blind)
    attach_gpu(d, lo, hi)
    if not a.blind:
        import qread
        import qreadbest
        c = qread.open_ro()
        try:
            b = qreadbest.best_row(c, uid) if c is not None else None
        finally:
            if c is not None:
                c.close()
        d.purpose = lambda u: clean(b.get('purpose'), 300) if b else ''
        d.system = (b.get('system') or b.get('system_from') or '') if b else ''
        cx = qsheet.Ctx()
        d.label = cx.label
    r = collect(ix, units, uid, d)
    if not a.blind:
        r['system'] = getattr(d, 'system', '')
    if a.json:
        print(json.dumps(jsonable(r, a.blind), default=str))
    else:
        print('\n'.join(lines(r, a.blind)))
    return 0
