r"""q xdk (S111 lane XDKLIB, RENDER100): which functions of the XDK-linked region belong to which Xbox SDK library, so that the render
reach tools gate on "the D3D layer" and not on an address range that also holds xcompress, the disc cache, image conversion ...
Stored in out/harness/index/xdk.s1.db, table xdk_fn(func, lib, rule, conf, evidence); one row per function of the region
[REG_LO, REG_HI) (a function outside the region has no row). Reached through the lib verb (tools/q/qlib.py):

    py tools/q/q.py lib sub_82CAE7D0      the label of one function, the rule that set it, its confidence
    py tools/q/q.py lib --stats           (after the third-party table) functions / bytes per XDK library, per rule
    py tools/q/q.py read pick --callers-of lib:d3d,xg ...     the gate form (also q rjoin): every function labelled d3d or xg
    py tools/q/q.py read pick --callers-of lib:d3d,xg,-span   the same without the rows a rule set (-span, -only, -shared, -dblow ...)

Labels (LIBS): d3d (the Direct3D device: command buffer, state flush, draws, clears, resolves, tiling), xg (XGraphics: tile / format /
size / convert helpers), xcomp (xcompress / LZX / the XCTD decompressor), file (the disc / cache file layer), image (D3DX: its own code by
its allocator id, with the libpng, zlib, Radiance, pixel converters and image-filter dispatcher it links), xaudio, xapi (XAPI + XAM / XEX wrappers + the C runtime: what the other libraries
call and the game calls too), game (a function the db names with a game name and no rule above labelled), unknown (no evidence).
The region is REG_LO..REG_HI (the C runtime from memcpy to the XAudio objects); outside it a function has no label.

Rules, strongest first (each function gets the first that fits; precision over recall: unknown is a legal answer):
  str    the function's own string references name one library (STR below); two libraries = no label. conf high
  pm4    the function holds a PM4 type-3 header constant (0xC0nnOO00-1, OO in the Xenos opcode set seen in the named d3d_ functions):
         the D3D command-buffer writer. Checked on the index: 55 functions, all inside the d3d block. conf medium
  alloc  the XALLOC attributes word the function passes to the game's XMemAlloc / XMemFree (XMEM) in r4 names ONE allocator id of
         ALLOC_IDS (bits 16-23: 0x80 D3D, 0x81 D3DX, 0x87 XGRAPHICS, 0x93 XFILECACHE, 0x97 XAUDIO2). The value is q callargs' slice
         (qslice / qcallargs over the generated listings): a constant only, never a nearby lis. conf high
  db     the db name carries the library (NAME_RULES): d3d_*, xg_*, lzx_*, zlib_*, the device-struct helpers (device_set_*, cmdbuf_*,
         tiling_*), a CRT / XAM word. conf high / medium by the db entry's confidence; a LOW entry names a library only as 'dblow'
  span   (first pass, over the rules above only) between two consecutive labelled functions of the SAME library (address order,
         gap <= SPAN bytes): the libraries are linked as contiguous object blocks. conf low
  only   every caller of the function is labelled the same library AND lies within ONLY_NEAR bytes (a static helper sits beside its
         callers; a far caller is another library using a public function: XG's functions that only D3DX calls came out image),
         then span again over every label, repeated to a fixpoint (xapi spans only between db / str anchors, gap <= SPAN_XAPI)
  shared a callee of a labelled library function that no rule above labelled: xapi (the runtime they share)
span is the loosest rule (it also takes game-named functions between two anchors: the db names inside the d3d block are device
helpers the llm described by what they write). `q lib FUNC` shows the rule, so a reader can discount it.
The device global is NOT a rule: the index shows no named d3d_ function loading a global (the device arrives as an argument).
The allocator id is the structural anchor instead (S111 XDKLIB review): every XDK library tags its own allocations, so a block edge
is where the tag changes, not where a name or a string happens to sit (the xg block had only two low-confidence db names before it).
Without the generated listings the alloc rule is skipped (meta 'alloc' says why; q lib --stats prints it).
"""
import collections
import glob
import hashlib
import json
import os
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qnames  # noqa: E402

SRC = os.path.dirname(os.path.dirname(HERE))
XDK_DB = os.path.join(qnames.IDX, 'xdk.s1.db')
# Bounds settled from the index (S111 XDKLIB): the C runtime starts at memcpy (82C79000, a page-aligned object start; the code below it
# is game code and a zlib linked into the game), D3D 82CA6CA8-82CCAEE0 (allocator id 0x80), D3DX 82CCB5F0-82CF6xxx (id 0x81, libpng /
# zlib / Radiance inside it), XGraphics 82CF9B70-82D05F9C (id 0x87; one more 0x87 function at 82D0E0D8, the code to 82D1B8B8 between
# them unsettled), the XAudio objects (wave format, query_interface, 'Xbox 360 audio device', id 0x97) 82D1E000-82D3F000; past
# 82D40000 the XMemFree tags still show XDK code (id 0x8C at 82D4C198 / 82D68F18, 0x8A at 8343xxxx) but no D3D id 0x80 (review read).
REG_LO, REG_HI = 0x82C79000, 0x82D40000
SPAN = 0x10000          # the longest gap between two consecutive anchors of ONE library that the span rule fills
SPAN_XAPI = 0x2000
ONLY_NEAR = 0x8000      # the only rule's callers all lie this close: a static helper is linked beside its callers, not in another library
LIBS = ('d3d', 'xg', 'xcomp', 'file', 'image', 'xaudio', 'xapi', 'game', 'unknown')
SPECIFIC = ('d3d', 'xg', 'xcomp', 'file', 'image', 'xaudio')    # the libraries a span / only rule works for
PM4_OPS = frozenset([0x10, 0x21, 0x22, 0x2B, 0x2D, 0x2F, 0x36, 0x3C, 0x3F, 0x40, 0x45, 0x46, 0x48, 0x55, 0x58, 0x5A, 0x60, 0x61, 0x62, 0x63, 0x64])
# the game's XMemAlloc / XMemFree: the XDK libraries' allocations all resolve to them, r4 = the XALLOC attributes (S111 XDKLIB review)
XMEM = (0x8225FB30, 0x8225F778)
# XALLOC allocator id (attributes bits 16-23, the SDK's eXALLOCAllocatorId_*) -> library; XAPI (0x83) is shared by xcomp / xapi: no label
ALLOC_IDS = {0x80: 'd3d', 0x81: 'image', 0x87: 'xg', 0x93: 'file', 0x97: 'xaudio'}
RULES = ('str', 'pm4', 'alloc', 'db', 'dblow', 'only', 'span', 'shared', 'none')

# db name -> library: (regex on the whole name, library); first match wins
NAME_RULES = [(re.compile(p), lib) for p, lib in (
    (r'(^|_)d3d(_|$)', 'd3d'), (r'(^|_)xg(_|$)', 'xg'), (r'(^|_)(lzx|xcompress|xmemcompress|xmemdecompress)(_|$)', 'xcomp'),
    (r'(^|_)(zlib|inflate|deflate|png|radiance)(_|$)', 'image'),
    (r'(^|_)(xaudio|xma|wave_format)(_|$)', 'xaudio'),
    # the device-struct helpers the llm names describe by what they write (device_set_*, cmdbuf_*, tiling_*): D3D by their words
    (r'^(device_|cmdbuf_|tiling_)|(^|_)(cmdbuf|edram|dirty)(_|$)', 'd3d'),
    (r'(^|_)(swizzle|untile|dxt\d?)(_|$)', 'xg'),     # not byteswap_copy* / pixel_format_record*: those sit among D3DX's allocations
    (r'^(crt|xapi|xam|xex)_|(^|_)(xam|xex_header|win32_error|hresult|isleadbyte|extended|extended80|extended12|float_text|stream|frexp|ldexp|modf|fmod|pow|memcpy|memset|memmove|memcmp|strlen|strcmp|strcpy|strncpy|strncmp|strchr|strtol|sprintf|vsnprintf|'
     r'printf|malloc|calloc|realloc|errno|critical_section|atoi|qsort|sqrt|sin|cos|tan|asin|atan2|ceil|floor|fabs|log10|setjmp|longjmp|'
     r'tolower|toupper|isdigit|isalnum|wcscpy_s|strncpy_s|stdio|f64)(_|$)|^ascii_to', 'xapi'),
)]
# string -> library
STR = [(re.compile(p), lib) for p, lib in (
    (r'D3D|\bGPU\b|command buffer|RBBM|PredicationSelect|stereoscopic|\bEDRAM\b|\bPM4\b', 'd3d'),
    (r'Xctd|XMemCompress|XMemDecompress|\bLZX\b|xcompress', 'xcomp'),
    (r'\bPNG\b|libpng|\bIHDR\b|\bPLTE\b|\bgAMA\b|\bsRGB\b|\btRNS\b|RADIANCE|image filter|image size exceeds|row buffer|incorrect data check|'
     r'invalid (block type|distance|code lengths|stored block)|oversubscribed|unknown critical chunk|invalid chunk type', 'image'),
    (r'(?i)cache:\\|DvdCache|\.discn|\$cache\$', 'file'),
    (r'PIX!|xbperfview|xbmovie|crashdump|\{Connect\}|\{Capture', 'd3d'),     # the PIX capture / GPU-hang dump code is the D3D library's own
    (r'(?i)audio device|\bXAudio|\bXMA\b|\bXACT', 'xaudio'),
    (r'\[XAPI|XAPI RETURN', 'xapi'),
)]
MAXSTR = 400


ADDR_RE = re.compile(r'(?:0x|sub_)?[0-9A-Fa-f]{8}')


class XdkError(ValueError):      # a ValueError: q read pick / q rjoin already report one as a usage error
    pass


def take_libs(words):
    """split a gate word list: 'lib:d3d' starts a library list, the following words that are library names ('xg') or rule exclusions
    ('-span') belong to it. -> (labels and '-rule' words, the other words)"""
    labels, rest, mode = [], [], False
    for w in words:
        if w.lower().startswith('lib:'):
            mode = True
            w = w[4:]
            if w:
                labels += parse_labels(w)
            continue
        if mode and (w.lower() in LIBS or w.lower() in ['-' + r for r in RULES]):
            labels.append(w.lower())
            continue
        mode = False
        rest.append(w)
    return labels, rest


def lib_set_of(text, con=None):
    """the functions of the lib: part of a gate text (empty when it has none)"""
    labels, _ = take_libs([w for w in re.split(r'[,\s]+', (text or '').strip()) if w])
    return set(functions_labelled(labels, con)) if labels else set()


def ro(path):
    con = path and qnames.open_ro(path)      # S112 NEWESTOPEN
    if con is None or not path:
        raise XdkError('no file %s' % path)
    return con


def name_lib(name):
    """the library a db name carries (None = not a library name)"""
    n = (name or '').lower()
    for rx, lib in NAME_RULES:
        if rx.search(n):
            return lib
    return None


def str_libs(texts):
    out = collections.Counter()
    for t in texts:
        if not t or len(t) > MAXSTR:
            continue
        for rx, lib in STR:
            if rx.search(t):
                out[lib] += 1
    return out


def is_pm4(v):
    v &= 0xFFFFFFFF
    return (v >> 24) == 0xC0 and ((v >> 8) & 0xFF) in PM4_OPS and (v & 0xFE) == 0 and ((v >> 16) & 0xFF) < 0x40


def db_names(dbdir=None):
    """{addr: (name, confidence)} of db/*.json (every confidence: the rules read the confidence themselves)"""
    out = {}
    for p in sorted(glob.glob(os.path.join(db_dir(dbdir), '*.json'))):
        try:
            ents = json.load(open(p, encoding='utf-8'))
        except (ValueError, OSError):
            continue
        for e in ents:
            try:
                a = int(e['address'], 16)
            except (KeyError, ValueError, TypeError):
                continue
            if e.get('name'):
                old = out.get(a)
                if old is None or (e.get('confidence') in ('high', 'medium') and old[1] not in ('high', 'medium')):
                    out[a] = (e['name'], e.get('confidence'))
    return out


def alloc_lib(words):
    """the one library a set of XALLOC attribute words names (None: none of ALLOC_IDS, or two libraries)"""
    libs = set(ALLOC_IDS.get((w >> 16) & 0xFF) for w in words) - {None}
    return next(iter(libs)) if len(libs) == 1 else None


def classify(funcs, callers, callees, texts, pm4, dbn, lo=REG_LO, hi=REG_HI, span=SPAN, allocs=None):
    """funcs {addr: size} (the region's), callers / callees {addr: set} (call + tail edges, callers from anywhere), texts {addr: [str]},
    pm4 {addr: set of header constants}, dbn {addr: (name, conf)}, allocs {addr: set of XALLOC attribute words passed to XMEM}
    ->  {addr: (lib, rule, conf, evidence)}"""
    res = {}
    game = set()
    inreg = [a for a in sorted(funcs) if lo <= a < hi]

    def put(a, lib, rule, conf, ev):
        if a not in res:
            res[a] = (lib, rule, conf, ev)

    for a in inreg:                                               # str: the function's own strings (the strongest evidence)
        hits = str_libs(texts.get(a, ()))
        if len(hits) == 1:
            lib = next(iter(hits))
            ex = [t for t in texts.get(a, ()) if t and len(t) <= MAXSTR and any(rx.search(t) for rx, l in STR if l == lib)]
            put(a, lib, 'str', 'high', re.sub(r'\s+', ' ', ex[0].strip())[:50] + ' (%d)' % hits[lib])
    for a in inreg:                                               # pm4: the command-buffer writer
        if pm4.get(a):
            put(a, 'd3d', 'pm4', 'medium', 'PM4 header %08X (%d)' % (sorted(pm4[a])[0], len(pm4[a])))
    for a in inreg:                                               # alloc: the allocator id the function tags its memory with
        lib = alloc_lib((allocs or {}).get(a, ()))
        if lib:
            w = sorted((allocs or {})[a])[0]
            put(a, lib, 'alloc', 'high', 'XMemAlloc / XMemFree attributes %08X (allocator id 0x%02X)' % (w, (w >> 16) & 0xFF))
    for a in inreg:                                               # db: the name carries the library
        nm = dbn.get(a)
        if not nm:
            continue
        lib = name_lib(nm[0])
        if lib and nm[1] in ('high', 'medium'):
            put(a, lib, 'db', 'high' if nm[1] == 'high' else 'medium', nm[0][:60])
        elif lib and lib in SPECIFIC:
            put(a, lib, 'dblow', 'low', nm[0][:60])
        elif not lib and nm[1] in ('high', 'medium'):
            game.add(a)

    def labelled(lib=None):
        return [a for a in inreg if a in res and res[a][0] in SPECIFIC and (lib is None or res[a][0] == lib)]

    lab = labelled()                                              # span over the direct evidence first (S111 XDKLIB review): a block
    for x, y in zip(lab, lab[1:]):                                # between two anchors of one library is that library's before the
        if res[x][0] == res[y][0] and funcs[x] + x + span >= y:   # only rule reads callers (XG's functions called by D3DX alone came out image)
            for a in [a for a in inreg if x < a < y]:
                if a not in res:
                    res[a] = (res[x][0], 'span', 'low', 'between %08X and %08X' % (x, y))

    for _ in range(8):
        changed = False
        for a in inreg:                                           # only: every caller is in one library
            if a in res:
                continue
            cs = callers.get(a, ())
            libs = set(res[c][0] if c in res else None for c in cs)
            if not cs or any(abs(c - a) > ONLY_NEAR for c in cs):     # a far caller: a public function another library calls (XG by D3DX)
                continue
            if len(libs) == 1 and (next(iter(libs)) in SPECIFIC or (next(iter(libs)) == 'xapi' and all(res[c][1] != 'shared' for c in cs))):
                lib = next(iter(libs))
                res[a] = (lib, 'only', 'medium', 'all %d caller(s) are %s' % (len(cs), lib))
                changed = True
        lab = labelled()                                          # span: consecutive labelled functions of one library
        for x, y in zip(lab, lab[1:]):
            if res[x][0] != res[y][0] or funcs[x] + x + span < y:
                continue
            for a in [a for a in inreg if x < a < y]:
                if a not in res:
                    res[a] = (res[x][0], 'span', 'low', 'between %08X and %08X' % (x, y))
                    changed = True
        if not changed:
            break
    xa = [a for a in inreg if a in res and res[a][0] == 'xapi' and res[a][1] in ('db', 'str')]
    for x, y in zip(xa, xa[1:]):                                  # span of the runtime: the C runtime is one run of small objects
        if x + funcs[x] + SPAN_XAPI >= y:
            for a in [a for a in inreg if x < a < y]:
                if a not in res:
                    res[a] = ('xapi', 'span', 'low', 'between %08X and %08X' % (x, y))
    for a in inreg:                                               # shared: a callee of a library function, still unlabelled
        if a in res:
            continue
        cs = [c for c in callers.get(a, ()) if c in res and res[c][0] in SPECIFIC]
        if cs:
            res[a] = ('xapi', 'shared', 'low', 'called by %s (%08X ..)' % (res[cs[0]][0], cs[0]))
    for a in inreg:
        if a in res:
            continue
        if a in game:
            res[a] = ('game', 'db', 'medium', dbn[a][0][:60])
        else:
            res[a] = ('unknown', 'none', 'none', '')
    return {a: res[a] for a in inreg}


def gather(ix, dbn, lo=REG_LO, hi=REG_HI):
    """bulk evidence of the region from index.db -> classify() inputs"""
    funcs = {a: s for a, s in ix.execute('select addr,size from funcs')}
    callers = collections.defaultdict(set)
    callees = collections.defaultdict(set)
    for s, d in ix.execute("select src,dst from edges where kind in ('call','tail')"):
        if lo <= d < hi and s != d:
            callers[d].add(s)
        if lo <= s < hi and s != d:
            callees[s].add(d)
    texts = collections.defaultdict(list)
    for f, t in ix.execute('select r.func,s.text from strrefs r join strings s on s.addr=r.addr where r.func>=? and r.func<?', (lo, hi)):
        if t:
            texts[f].append(t)
    pm4 = collections.defaultdict(set)
    for f, v in ix.execute("select func,value from imms where func>=? and func<? and op='lis+ori'", (lo, hi)):
        if is_pm4(v):
            pm4[f].add(v & 0xFFFFFFFF)
    return {a: s for a, s in funcs.items() if lo <= a < hi}, callers, callees, texts, pm4


def alloc_words(ix, lo=REG_LO, hi=REG_HI):
    """-> ({caller: set of XALLOC attribute words}, status): r4 at every direct XMEM call site of a region function, as q callargs reads
    it (qslice over the generated listings; only a constant or a constant set counts). Status 'ok N sites' or why the rule is skipped."""
    try:
        import qcallargs
        import qslice
        src = qslice.QSource(ix)
        sl = qslice.Slicer(src, depth=3, budget=400)
        out = collections.defaultdict(set)
        n = 0
        for fn in XMEM:
            rows, _known = qcallargs.sites_of(src, fn, None)
            for caller, site, _kind in rows:
                if not (lo <= caller < hi) or not site:
                    continue
                F = src.facts(caller)
                call = F['calls'].get(site - caller) if F else None
                e = call['regs'].get('r4') if call else None
                if e is None:
                    continue
                v = qcallargs.value_of(sl, F, e, 'xdk %08X r4' % site)
                if v['kind'] in ('const', 'set'):
                    out[caller].update(x & 0xFFFFFFFF for x in v['values'])
                    n += 1
        return out, 'ok %d sites' % n
    except Exception as e:      # noqa: BLE001 - no generated listings / slice facts here: the alloc rule is skipped, said in meta
        return {}, 'skipped: %s: %s' % (type(e).__name__, str(e)[:120])


def code_stamp():
    """this file's text: a labelling rule changed = a stale xdk.s1.db (S111 XDKLIB review: a db built by an older rule set served on)"""
    with open(os.path.abspath(__file__), 'rb') as fh:
        return hashlib.sha1(fh.read()).hexdigest()[:12]


def db_dir(dbdir=None):
    """the db\\ the names come from: this checkout's, or the main checkout's when this tree has none (a copy of tools\\). xdk.s1.db lives in the
    main checkout's index (qnames.IDX), shared by every checkout: a tree with no db\\ rebuilt it from no names (S115 TRIAGE review)"""
    own = os.path.join(SRC, 'db')
    return dbdir or (own if os.path.isdir(own) else os.path.join(qnames.MAIN, 'db'))


def stamp(dbn_dir=None):
    """the db part is the CONTENT of db\\*.json (qsort.db_fingerprint), never mtimes: a worktree checks the same files out with other mtimes, and
    an mtime key rebuilt the shared xdk.s1.db on every call that alternated between two checkouts (S115 TRIAGE review; qsort's review SORT40)"""
    import qsort
    return '%s|%s|%x-%x|%s|code %s' % (qnames.stamp(), qsort.db_fingerprint(db_dir(dbn_dir))[:12], REG_LO, REG_HI, SPAN, code_stamp())


def build(path=None, verbose=False, dbdir=None):
    t0 = time.time()
    path = path or XDK_DB
    ix = ro(qnames.INDEX_DB)
    dbn = db_names(dbdir)
    funcs, callers, callees, texts, pm4 = gather(ix, dbn)
    allocs, alloc_status = alloc_words(ix)
    res = classify(funcs, callers, callees, texts, pm4, dbn, allocs=allocs)
    tmp = path + '.tmp%d' % os.getpid()
    if os.path.exists(tmp):
        os.remove(tmp)
    w = sqlite3.connect(tmp)
    w.executescript('create table xdk_fn(func integer primary key, lib text, rule text, conf text, evidence text, size integer);'
                    'create index xdk_lib on xdk_fn(lib);create table meta(key text primary key, value text);')
    w.executemany('insert into xdk_fn values (?,?,?,?,?,?)', [(a, *v, funcs[a]) for a, v in sorted(res.items())])
    w.executemany('insert into meta values (?,?)', [('index_stamp', stamp(dbdir)), ('lo', str(REG_LO)), ('hi', str(REG_HI)), ('n', str(len(res))),
                                                    ('alloc', alloc_status)])
    w.commit()
    w.close()
    os.replace(tmp, path)
    if verbose:
        print('xdk.s1.db: %d functions of %08X-%08X, alloc rule %s, %.1f s' % (len(res), REG_LO, REG_HI, alloc_status, time.time() - t0))


def open_xdk(path=None):
    """read-only connection; built when missing or older than the index / the db names"""
    path = path or XDK_DB
    ok = False
    if os.path.exists(path):
        c = sqlite3.connect('file:%s?mode=ro' % path.replace('\\', '/'), uri=True)
        try:
            ok = dict(c.execute('select key,value from meta')).get('index_stamp') == stamp()
        except sqlite3.Error:
            ok = False
        finally:
            c.close()
    if not ok:
        build(path, True)
    return sqlite3.connect('file:%s?mode=ro' % path.replace('\\', '/'), uri=True)


def lookup(func, con=None):
    """-> (lib, rule, conf, evidence) or None (outside the region)"""
    con = con or open_xdk()
    return con.execute('select lib,rule,conf,evidence from xdk_fn where func=?', (func,)).fetchone()


def parse_labels(text):
    """'d3d,xg' -> ['d3d', 'xg'] (also with the 'lib:' prefix); '-span' (a rule of RULES) excludes the rows that rule set;
    raises on an unknown label or rule"""
    out = []
    for w in re.split(r'[,\s]+', (text or '').strip()):
        w = re.sub(r'^lib:', '', w).lower()
        if not w:
            continue
        if w.startswith('-'):
            if w[1:] not in RULES:
                raise XdkError('unknown XDK rule %r after - (one of %s)' % (w[1:], ', '.join(RULES)))
        elif w not in LIBS:
            raise XdkError('unknown XDK library %r (one of %s)' % (w, ', '.join(LIBS)))
        out.append(w)
    return out


def functions_labelled(labels, con=None):
    """the sorted function addresses labelled with any library of `labels`, less the rows set by a '-rule' word of it"""
    labels = parse_labels(','.join(labels)) if not isinstance(labels, str) else parse_labels(labels)
    libs = [w for w in labels if not w.startswith('-')]
    drop = [w[1:] for w in labels if w.startswith('-')]
    if not libs:
        raise XdkError('lib: needs a library name (%s)' % ', '.join(LIBS))
    con = con or open_xdk()
    q = 'select func from xdk_fn where lib in (%s)' % ','.join('?' * len(libs))
    if drop:
        q += ' and rule not in (%s)' % ','.join('?' * len(drop))
    return [a for (a,) in con.execute(q + ' order by func', libs + drop)]


def stats(con=None):
    con = con or open_xdk()
    rows = collections.defaultdict(lambda: [0, 0])
    for lib, rule, size in con.execute('select lib,rule,size from xdk_fn'):
        for key in ((lib, rule), (lib, 'all'), ('ALL', rule), ('ALL', 'all')):
            rows[key][0] += 1
            rows[key][1] += size
    return rows


def print_stats(con=None):
    rows = stats(con)
    con = con or open_xdk()
    meta = dict(con.execute('select key,value from meta'))
    print('\nXDK region %08X-%08X (xdk.s1.db, tools/q/qxdk.py; alloc rule: %s)' % (REG_LO, REG_HI, meta.get('alloc', '?')))
    print('%-8s %-8s %6s %10s' % ('xdk lib', 'rule', 'funcs', 'bytes'))
    for key in sorted(rows, key=lambda k: (k[0] == 'ALL', LIBS.index(k[0]) if k[0] in LIBS else 99, k[1] != 'all', k[1])):
        n, b = rows[key]
        print('%-8s %-8s %6d %10d' % (key[0], key[1], n, b))
