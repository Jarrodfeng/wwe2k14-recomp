r"""qmovie_data (S115 QMOVIE): the readers of `q movie`: every file the tron / movie system reads, from the player's OWN files (read-only).

What is read, and where each row's `at` comes from (every row carries the file and offset it was read from):
  Bink headers      loose `movies\titantron\NNN.bik2`, `movies\season\NNNN.bik2`, `movies\title_logo.bik2` (disc, each DLC pack, the mods folder) at +0; every
                    MOV / MOVT / MVSW / MVSB / MVAB / MOVN / MOVL row of `pac\evt\evtmov*.pac` (and the packs' evtmov_dlcNN.pac) at 0x4000 + sector x 0x800.
                    Header words (little-endian in the file): +0 tag (BIKi / KB2f ...), +4 size - 8, +8 frames, +12 largest frame, +20 width, +24 height,
                    +28 FrameRate, +32 FrameRateDiv, +36 flags (word 9; 0x100000 = an alpha plane), +40 audio tracks. A memory movie is handed to Bink after the
                    game's per-32-bit-word byte swap (sub_82806020 [C], video_tron.md block H row 27): the swapped words are the same values a big-endian reader
                    takes, so the numbers here are what the game's Bink sees. A file stored already word-swapped is read back and marked `stored swapped`.
  MSC sets          `/BATL/MSC%d` (the disc's pac\misc01_Start.pac: BATL/MSC1) then `/DLC%d/MSC1` (the packs' misc_dlcNN.pac), in the game's request order
                    (sub_828047E8 +F4..+110 [C]); each installer replaces the table, so the LAST source that carries a leaf is the one in force
                    (sub_822C34B8 +5C, sub_822C35C0 +60 [C]), except that the leaf 2 installer first frees the arena rows AND sets 0..4
                    (sub_822C42D8 +10 -> sub_822C3758: 0x836F2C34 and the five words from 0x836F2C3C [C]): a source carrying leaf 2 without 400..404 leaves
                    the sets empty (every byte / bit reads 0) [C; L that a source's leaf 2 installs before its own 400..404, the dispatch table 0x83626480's
                    order]. Leaf 2 = the 108-byte arena rows (sub_822C42D8: count LE +4, rows from +12 [C]; key = byte +4,
                    MOVT id = byte +5, stage media = byte +24, pack = byte +33), 400 = set 0 (one byte per id), 401..404 = sets 1..4 (bits).
  table 106         `pac\evt\evtdata.pac` /CSDT/DATA (PACH -> one leaf -> PACH) leaf 106: text rows of integers (column 6 / 7 for movie ids, sub_8231BB60).
  LSD lists 0 / 1   /ENEX/LSD of `pac\DLC.pac` and each pack's DLC_dlcNN.pac (the top pack is cumulative): leaf 0 = MOVIE, 1 = MINI-TRON; LE u16 count, rows
                    of 8 bytes {s16 value, s16 unlock, u32 text id} from +2 (sub_83358B50 [C]).
  PRO words         /CHAR/PRO of `pac\ch\chEtc.pac` (+ chEtc_dlcNN.pac): one leaf per character slot; LE u16 +578 / +594 = movie word default / current,
                    +586 / +602 = mini-tron default / current (record +2 / +18 / +10 / +26; titantron_ids.md, importer test_core.cpp).
  EV tables         `pac\evt\Entrance0N.pac` (+ Entrance_dlcNN.pac): the bank's 0FOP / EV table; header u16 +0x18 = has a command block, u32 +0x1C = its
                    offset from +8; the block: u16 bank +0, u16 count +2, u32 record offset (from +8) +4; 16-byte BE records {kind, start cue, start frame,
                    end cue, end frame, u16 param, u32 param} (sub_82332870 +14..+90 [C], TRONSYNC 3b).
  arena screens     the first PACH of `pac\bg\bgNN.pac` keys 800..814 (and pac\car\parts_ent.pac PACH K for a created arena): the model, through q asset's
                    own readers (qasset.parse_model, qasset_mesh.read_model: stream S2 = the UV, the strips, the cull word +0x8C, the technique word +0x90,
                    the vertex colour bytes); entry 50001 (slot flags), entry 30000 (light sets; tools\assets\stagekey.py).

Nothing here is written but the cache out\harness\index\movie.s1.json (numbers only: header words, ids, island boxes), keyed on each source file's
(size, mtime_ns). A file replaced by one of the same size AND the same mtime is not seen (delete the cache file): a content key would hash GBs of
pacs on every call, and qcontent.stamp memoises on the same (size, mtime_ns) and keys files over 16 MB on them anyway. WWE_QMOVIE_GAME = another game_data folder (extracted\ + dlc\ + mods\ under it: the selftest's planted tree), WWE_QMOVIE_CACHE = another cache file.
"""
import glob
import json
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
for _d in ('wm30', 'arena', 'filecensus', 'assets'):
    _p = os.path.join(ROOT, 'tools', _d)
    if _p not in sys.path:
        sys.path.insert(0, _p)
if HERE not in sys.path:
    sys.path.insert(0, HERE)

CACHE_SCHEMA = 1
BINK_TAGS = (b'BIK', b'KB2')
EVTMOV_TAGS = ('MOV', 'MOVT', 'MVSW', 'MVSB', 'MVAB', 'MOVN', 'MOVL')
ALPHA_FLAG = 0x100000
XCTD = b'\x0f\xf5\x12\xed'


class MovieDataError(Exception):
    pass


# ------------------------------------------------------------------------------------------------------------------------------------ paths

def game_root():
    r"""<checkout with the game>\game_data (extracted\, dlc\, mods\ under it)"""
    e = os.environ.get('WWE_QMOVIE_GAME')
    if e:
        return e
    import qasset
    return qasset.game_dir()


def extracted():
    return os.path.join(game_root(), 'extracted')


def cache_path():
    e = os.environ.get('WWE_QMOVIE_CACHE')
    if e:
        return e
    return os.path.join(os.path.dirname(game_root()), 'out', 'harness', 'index', 'movie.s%d.json' % CACHE_SCHEMA)


def rel(path):
    """a path as printed: relative to game_data"""
    try:
        return os.path.relpath(path, game_root()).replace('/', '\\')
    except ValueError:
        return path


def dlc_packs():
    r"""[(label, folder)] of game_data\dlc\* in name order (the folder holds pac\ and movies\ like the disc)"""
    d = os.path.join(game_root(), 'dlc')
    if not os.path.isdir(d):
        return []
    return [(n, os.path.join(d, n)) for n in sorted(os.listdir(d)) if os.path.isdir(os.path.join(d, n))]


def mods_folder():
    if os.environ.get('WWE_QMOVIE_GAME'):
        return os.path.join(game_root(), 'mods')
    try:
        import qasset_mods
        return qasset_mods.mods_dir(game_root())
    except Exception:       # noqa: BLE001
        return os.path.join(game_root(), 'mods')


def stamp(path):
    try:
        st = os.stat(path)
        return [st.st_size, st.st_mtime_ns]
    except OSError:
        return None


# ------------------------------------------------------------------------------------------------------------------------------------ cache

_CACHE = None


def _code_stamp():
    """the stamp of the code that builds every section (tools\\lint\\qcache_lint.py: a cache keys on its builder's code, not only on CACHE_SCHEMA)"""
    import qcodestamp
    return qcodestamp.stamp('qmovie_data.py')


def _load_cache():
    global _CACHE
    if _CACHE is None:
        code = _code_stamp()
        try:
            with open(cache_path(), encoding='utf-8') as f:
                _CACHE = json.load(f)
            if _CACHE.get('schema') != CACHE_SCHEMA or _CACHE.get('code') != code:
                _CACHE = None
        except (OSError, ValueError):
            _CACHE = None
        if _CACHE is None:
            _CACHE = dict(schema=CACHE_SCHEMA, code=code, sections={})
    return _CACHE


def _save_cache():
    p = cache_path()
    os.makedirs(os.path.dirname(p), exist_ok=True)
    tmp = '%s.tmp%d' % (p, os.getpid())
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(_CACHE, f)
    os.replace(tmp, p)


def cached(section, files, build):
    """build() once per set of source stamps: {name: {stamps: {path: [size, mtime]}, data}}"""
    c = _load_cache()
    st = {rel(p): stamp(p) for p in files}
    hit = c['sections'].get(section)
    if hit and hit.get('stamps') == st:
        return hit['data']
    data = build()
    c['sections'][section] = dict(stamps=st, data=data)
    _save_cache()
    return data


# in-process: each source below is read ONCE per process (S115 QMOVIE2 review: `q movie ids` asked msc / census / table 106 / LSD / PRO once per id,
# 1000 times, and hit q's 120 s timeout), keyed on what selects the files and the cache file (WWE_QMOVIE_GAME, WWE_QMOVIE_CACHE: the selftest's
# planted trees); the selftest clears it with _CACHE before it re-reads a tree planted again in place
_MEMO = {}


def memo(section, build):
    key = (os.environ.get('WWE_QMOVIE_GAME'), os.environ.get('WWE_QMOVIE_CACHE'), section)
    if key not in _MEMO:
        _MEMO[key] = build()
    return _MEMO[key]


# ------------------------------------------------------------------------------------------------------------------------------------ pac helpers

def load(path):
    import pac
    return pac.load(path)


def read_dir(data):
    import qasset
    return qasset.read_dir(data)


def pach_leaves(data, base, at, path='', depth=6):
    """every leaf of the PACH at data[base:] -> [(path 'a/b', decoded bytes, at text)]. at(pos) names a position of THIS buffer; a leaf inside a
    BPE / ZLIB block is named '<block at> dec+0xN'."""
    import pac
    out = []
    count = struct.unpack_from('<I', data, base + 4)[0]
    first = base + 8 + 12 * count
    for i in range(count):
        eid, off, size = struct.unpack_from('<III', data, base + 8 + 12 * i)
        pos = first + off
        raw = data[pos:pos + size]
        dec = pac.decode(raw)
        p = '%s/%d' % (path, eid) if path else str(eid)
        here = at(pos) + (' (%s)' % raw[:4].decode('latin1').strip() if raw[:4] in (b'BPE ', b'ZLIB') else '')
        if dec[:4] == b'PACH' and depth > 0:
            if dec is raw or bytes(dec[:16]) == bytes(raw[:16]):
                out += pach_leaves(data, pos, at, p, depth - 1)
            else:
                out += pach_leaves(dec, 0, (lambda q, h=here: '%s dec+0x%X' % (h, q)), p, depth - 1)
        else:
            out.append((p, dec, here))
    return out


def dir_entries(path):
    """[(tag, name, file offset, size bound, data)] of an EPAC pac's directory (qasset.read_dir), data = the whole pac (XCTD unpacked)"""
    d = load(path)
    return [(t, n, 0x4000 + sec * 0x800, sz * 256, d) for t, n, sec, sz in read_dir(d)], d


def at_file(path, off):
    return '%s+0x%X' % (rel(path), off)


# ------------------------------------------------------------------------------------------------------------------------------------ Bink headers

def word_swap(b):
    n = len(b) // 4 * 4
    return b''.join(b[i:i + 4][::-1] for i in range(0, n, 4))


def bink_header(b):
    """-> dict of the header words, or None when the bytes are not a Bink header (either byte order of the 32-bit words)"""
    b = bytes(b[:48])
    swapped = False
    if b[:3] not in BINK_TAGS:
        s = word_swap(b)
        if s[:3] not in BINK_TAGS:
            return None
        b, swapped = s, True
    if len(b) < 44:
        return None
    w = struct.unpack_from('<10I', b, 4)
    rate, div = w[6], w[7]
    return dict(version=b[:4].decode('latin1'), size=w[0] + 8, frames=w[1], largest=w[2], width=w[4], height=w[5], rate=rate, rate_div=div,
                fps=round(rate / div, 3) if div else None, flags=w[8], alpha=bool(w[8] & ALPHA_FLAG), tracks=w[9], stored_swapped=swapped)


def _loose_rows():
    """[(kind, id, name, path, source)] of every loose Bink file the game (or our mods redirect) can open"""
    rows = []
    roots = [('disc', extracted())] + [('dlc:' + lab, d) for lab, d in dlc_packs()]
    for src, r in roots:
        for f in sorted(glob.glob(os.path.join(r, 'movies', 'titantron', '*'))):
            m = re.match(r'^(\d+)\.bik2$', os.path.basename(f), re.I)
            if m:
                rows.append(('tron', int(m.group(1)), os.path.basename(f), f, src))
        for f in sorted(glob.glob(os.path.join(r, 'movies', 'season', '*'))):
            m = re.match(r'^(\d+)\.bik2$', os.path.basename(f), re.I)
            if m:
                rows.append(('season', int(m.group(1)), os.path.basename(f), f, src))
        t = os.path.join(r, 'movies', 'title_logo.bik2')
        if os.path.isfile(t):
            rows.append(('title', -1, 'title_logo.bik2', t, src))
    md = mods_folder()
    if md and os.path.isdir(os.path.join(md, 'titantron')):
        for f in sorted(glob.glob(os.path.join(md, 'titantron', '*'))):
            m = re.match(r'^(\d+)\.(\w+(\.\w+)?)$', os.path.basename(f))
            if m:
                rows.append(('tron', int(m.group(1)), os.path.basename(f), f, 'mod'))
    return rows


def evtmov_pacs():
    out = sorted(glob.glob(os.path.join(extracted(), 'pac', 'evt', 'evtmov*.pac')))
    for lab, d in dlc_packs():
        out += sorted(glob.glob(os.path.join(d, 'pac', 'evt', 'evtmov*.pac')))
    return out


def _evtmov_rows(path):
    """[(tag, name, offset, size bound, header bytes)] read from the pac without loading a plain (non-XCTD) file whole"""
    with open(path, 'rb') as f:
        head = f.read(0x4000)
        if head[:4] == XCTD:
            d = load(path)
            return [(t, n, 0x4000 + sec * 0x800, sz * 256, bytes(d[0x4000 + sec * 0x800:0x4000 + sec * 0x800 + 48])) for t, n, sec, sz in read_dir(d)], True
        out = []
        for t, n, sec, sz in read_dir(head):
            off = 0x4000 + sec * 0x800
            f.seek(off)
            out.append((t, n, off, sz * 256, f.read(48)))
        return out, False


def census():
    """every Bink file: [dict(kind, id, name, source, at, + header words)] (kind tron / season / title / evtmov; evtmov rows carry tag); once per process"""
    return memo('census', _census)


def _census():
    loose = _loose_rows()
    pacs = evtmov_pacs()

    def build():
        rows = []
        for kind, mid, name, path, src in loose:
            with open(path, 'rb') as f:
                h = bink_header(f.read(48))
            r = dict(kind=kind, id=mid, name=name, source=src, at=at_file(path, 0), bytes=os.path.getsize(path))
            if h:
                r.update(h)
            else:
                r['note'] = 'not a Bink file (played by our tron shim, src\\tron_shim.h, not by the game\'s Bink)' if src == 'mod' else 'not a Bink header'
            rows.append(r)
        for p in pacs:
            src = 'disc' if os.path.commonpath([os.path.abspath(p), os.path.abspath(extracted())]) == os.path.abspath(extracted()) else 'dlc'
            ents, xctd = _evtmov_rows(p)
            for tag, nm, off, bound, hb in ents:
                m = re.match(r'^M(\d+)$', nm)
                r = dict(kind='evtmov', tag=tag, id=int(m.group(1)) if m else -1, name='/%s/%s' % (tag, nm), source=src, at=at_file(p, off) + (' (XCTD unpacked)' if xctd else ''),
                         bytes_bound=bound, pac=rel(p))
                h = bink_header(hb)
                if h:
                    r.update(h)
                    r['bytes'] = h['size']
                else:
                    r['note'] = 'not a Bink header'
                rows.append(r)
        return rows
    return cached('census', [p for _, _, _, p, _ in loose] + pacs, build)


# ------------------------------------------------------------------------------------------------------------------------------------ MSC sets

def msc_sources():
    """[(label, pac path, tag, name)] in the game's request order: /BATL/MSC0..9 then /DLC0..9/MSC1 (sub_828047E8 +F4..+110 [C])"""
    found = []
    pacs = sorted(glob.glob(os.path.join(extracted(), 'pac', 'misc*.pac')))
    for lab, d in dlc_packs():
        pacs += sorted(glob.glob(os.path.join(d, 'pac', 'misc*.pac')))
    for p in pacs:
        with open(p, 'rb') as f:
            head = f.read(0x4000)
        rows = read_dir(load(p)) if head[:4] == XCTD else read_dir(head)
        for t, n, sec, sz in rows:
            if (t == 'BATL' and re.match(r'^MSC\d$', n)) or (re.match(r'^DLC\d$', t) and n == 'MSC1'):
                found.append((p, t, n))

    def order(x):
        p, t, n = x
        return (0, int(n[3])) if t == 'BATL' else (1, int(t[3]))
    return [('/%s/%s' % (t, n), p, t, n) for p, t, n in sorted(found, key=order)]


MSC_LEAVES = (2, 400, 401, 402, 403, 404)


def merge_msc(per_source):
    """[(label, {leaf: (bytes, at)})] in request order -> {leaf: dict(bytes, at, source, sources)}: the last source that carries a leaf wins, and a
    source carrying leaf 2 first clears sets 0..4 (sub_822C42D8 +10 -> sub_822C3758 [C]; its own 400..404 then install after it [L order])"""
    out = {}
    for label, leaves in per_source:
        if 2 in leaves:
            for k in MSC_LEAVES[1:]:
                if k in out and k not in leaves:
                    del out[k]
        for k in sorted(leaves):
            b, at = leaves[k]
            prev = out.get(k, {}).get('sources', [])
            out[k] = dict(bytes=bytes(b), at=at, source=label, sources=prev + [label])
    return out


def msc():
    """{leaf: dict(bytes, at, source, sources [labels that carry it])} for leaves 2, 400..404 (merge_msc: the last source in request order wins;
    a later leaf 2 clears the sets); once per process"""
    return memo('msc', _msc)


def _msc():
    per = []
    for label, p, t, n in msc_sources():
        leaves = {}
        ents, d = dir_entries(p)
        for tag, nm, off, bound, _ in ents:
            if (tag, nm) != (t, n):
                continue
            blob = d[off:off + bound]
            import pac
            dec = pac.decode(blob)
            if dec[:4] != b'PACH':
                continue
            if dec is blob or bytes(dec[:16]) == bytes(blob[:16]):
                lv = pach_leaves(d, off, lambda q, pp=p: at_file(pp, q))
            else:
                lv = pach_leaves(dec, 0, lambda q, pp=p, o=off: '%s dec+0x%X' % (at_file(pp, o), q))
            for path, b, at in lv:
                if path in ('2', '400', '401', '402', '403', '404'):
                    leaves[int(path)] = (bytes(b), at)
        per.append((label + ' in ' + rel(p), leaves))
    return merge_msc(per)


def set0_byte(m, n):
    """sub_822C3168 [C]: byte n for 0 <= n <= 999 inside the leaf, else 0"""
    b = m.get(400, {}).get('bytes', b'')
    return b[n] if 0 <= n <= 999 and n < len(b) else 0


def set_bit(m, s, n):
    """sub_822C31A8 [C]: byte[n >> 3] & (1 << (n & 7)), 0 for n < 0 or past the leaf"""
    b = m.get(400 + s, {}).get('bytes', b'')
    if n < 0 or (n >> 3) >= len(b):
        return 0
    return 1 if b[n >> 3] & (1 << (n & 7)) else 0


def arena_rows(m):
    """{arena key: dict(movt, media, pack, path, at)} from leaf 2 (sub_822C42D8 [C]: count LE +4, 108-byte rows from +12)"""
    lf = m.get(2)
    if not lf:
        return {}
    b = lf['bytes']
    cnt = struct.unpack_from('<I', b, 4)[0] if len(b) >= 8 else 0
    out = {}
    for i in range(cnt):
        o = 12 + 108 * i
        if o + 108 > len(b):
            break
        r = b[o:o + 108]
        out.setdefault(r[4], dict(row=i, movt=r[5], media=r[24], pack=r[33], path=r[8:24].split(b'\0')[0].decode('latin1'), at='%s row %d (+0x%X)' % (lf['at'], i, o)))
    return out


def arena_row(m, a):
    """sub_822C3440 [C]: arena ids 200..249 read row 200"""
    rows = arena_rows(m)
    return rows.get(200 if 200 <= a <= 249 else a)


# ------------------------------------------------------------------------------------------------------------------------------------ table 106, LSD, PRO

def table106():
    """[dict(line, cols, at)] of /CSDT/DATA leaf 106 (text rows of integers); once per process"""
    return memo('table106', _table106)


def _table106():
    p = os.path.join(extracted(), 'pac', 'evt', 'evtdata.pac')
    if not os.path.isfile(p):
        return []
    import pac
    ents, d = dir_entries(p)
    for tag, nm, off, bound, _ in ents:
        if (tag, nm) != ('CSDT', 'DATA'):
            continue
        outer = pac.pach(d[off:off + bound])
        if len(outer) != 1:
            return []
        inner = pac.decode(outer[0][1])
        for path, b, at in pach_leaves(inner, 0, lambda q, o=off: '%s /CSDT/DATA dec+0x%X' % (at_file(p, o), q)):
            if path == '106':
                rows = []
                for i, ln in enumerate(bytes(b).split(b'\0')[0].decode('latin1').splitlines()):
                    try:
                        cols = [int(x) for x in ln.split()]
                    except ValueError:
                        continue
                    if cols:
                        rows.append(dict(line=i, cols=cols, at='%s line %d' % (at, i)))
                return rows
    return []


def _enex_pacs():
    out = [('disc', os.path.join(extracted(), 'pac', 'DLC.pac'))]
    for lab, d in dlc_packs():
        out += [('dlc:' + lab, f) for f in sorted(glob.glob(os.path.join(d, 'pac', 'DLC_dlc*.pac')))]
    return [(lab, p) for lab, p in out if os.path.isfile(p)]


def lsd_lists():
    """{list 0 / 1: dict(rows [dict(row, value, unlock, text, at)], source)} of the TOP source (each pack's list is cumulative); sources = all read;
    once per process"""
    return memo('lsd', _lsd_lists)


def _lsd_lists():
    import pac
    res = {}
    for lab, p in _enex_pacs():
        ents, d = dir_entries(p)
        for tag, nm, off, bound, _ in ents:
            if (tag, nm) != ('ENEX', 'LSD'):
                continue
            blob = d[off:off + bound]
            dec = pac.decode(blob)
            base_at = (lambda q, pp=p: at_file(pp, q)) if bytes(dec[:16]) == bytes(blob[:16]) else (lambda q, pp=p, o=off: '%s dec+0x%X' % (at_file(pp, o), q))
            src = d if bytes(dec[:16]) == bytes(blob[:16]) else dec
            for path, b, at in pach_leaves(src, off if src is d else 0, base_at, depth=0):
                if path in ('0', '1'):
                    cnt = struct.unpack_from('<H', b, 0)[0] if len(b) >= 2 else 0
                    rows = []
                    for r in range(cnt):
                        o = 2 + 8 * r
                        if o + 8 > len(b):
                            break
                        v, u, t = struct.unpack_from('<hhI', b, o)
                        rows.append(dict(row=r, value=v, unlock=u, text=t, at='%s row %d' % (at, r)))
                    res[int(path)] = dict(rows=rows, source=lab + ' ' + rel(p))
    return res


def _chetc_pacs():
    out = [('disc', os.path.join(extracted(), 'pac', 'ch', 'chEtc.pac'))]
    for lab, d in dlc_packs():
        out += [('dlc:' + lab, f) for f in sorted(glob.glob(os.path.join(d, 'pac', 'ch', 'chEtc_dlc*.pac')))]
    return [(lab, p) for lab, p in out if os.path.isfile(p)]


PRO_WORDS = ((578, 'movie default (+2)'), (594, 'movie current (+18)'), (586, 'mini-tron default (+10)'), (602, 'mini-tron current (+26)'))


def pro_words():
    """{slot: dict(words {off: value}, at, source)}; a later pack's slot replaces the disc's; once per process"""
    return memo('pro', _pro_words)


def _pro_words():
    out = {}
    for lab, p in _chetc_pacs():
        ents, d = dir_entries(p)
        for tag, nm, off, bound, _ in ents:
            if (tag, nm) != ('CHAR', 'PRO'):
                continue
            blob = d[off:off + bound]
            if blob[:4] != b'PACH':
                continue
            for path, b, at in pach_leaves(d, off, lambda q, pp=p: at_file(pp, q), depth=0):
                if len(b) >= 604:
                    out[int(path)] = dict(words={o: struct.unpack_from('<H', b, o)[0] for o, _ in PRO_WORDS}, at=at, source=lab)
    return out


# ------------------------------------------------------------------------------------------------------------------------------------ EV tables

def entrance_pacs():
    out = [('disc', p) for p in sorted(glob.glob(os.path.join(extracted(), 'pac', 'evt', 'Entrance0*.pac')))]
    for lab, d in dlc_packs():
        out += [('dlc:' + lab, p) for p in sorted(glob.glob(os.path.join(d, 'pac', 'evt', 'Entrance*.pac')))]
    return out


def ev_directory(d):
    """{entry id: (offset, size bound)} of an Entrance pac (16-byte rows from 0x80C: 8-character id, LE sector from 0x4000, LE size in 256 bytes; tools\\assets\\fop.py)"""
    o, res = 0x80C, {}
    while o + 16 <= 0x4000:
        nm = d[o:o + 8].strip(b' \0')
        if not nm.isdigit():
            break
        st, sz = struct.unpack_from('<II', d, o + 8)
        res[int(nm)] = (0x4000 + st * 0x800, sz * 256)
        o += 16
    return res


def ev_block(b):
    """-> (has block, [dict(kind, start (cue, frame), end (cue, frame), p0, p1, off)], block offset) of a decoded 0FOP / EV table (sub_82332870 [C])"""
    if b[:4] != b'0FOP' or b[8:10] != b'EV':
        raise MovieDataError('not a 0FOP / EV table')
    flag = struct.unpack_from('>H', b, 0x18)[0]
    if not flag:
        return False, [], None
    blk = 8 + struct.unpack_from('>I', b, 0x1C)[0]
    cnt = struct.unpack_from('>H', b, blk + 2)[0]
    ro = 8 + struct.unpack_from('>I', b, blk + 4)[0]
    recs = []
    for k in range(cnt):
        o = ro + 16 * k
        if o + 16 > len(b):
            break
        kind, sc, sf, ec, ef, p0 = struct.unpack_from('>6H', b, o)
        p1 = struct.unpack_from('>I', b, o + 12)[0]
        recs.append(dict(kind=kind, start=[sc, sf], end=[ec, ef], p0=p0, p1=p1, off=o))
    return True, recs, blk


def ev_tables():
    """[dict(bank, source, at, block (bool), records [...])] of every base EV table (entry id < 10000) of the Entrance pacs"""
    pacs = entrance_pacs()

    def build():
        import pac
        out = []
        for lab, p in pacs:
            d = load(p)
            for eid, (off, bound) in sorted(ev_directory(d).items()):
                if eid >= 10000:
                    continue
                try:
                    b = pac.decode(d[off:off + bound])
                    has, recs, blk = ev_block(b)
                except Exception as e:      # noqa: BLE001
                    out.append(dict(bank=eid, source=lab, at=at_file(p, off), error=str(e)[:80]))
                    continue
                comp = d[off:off + 4] in (b'BPE ', b'ZLIB')
                for r in recs:
                    r['at'] = '%s%s+0x%X' % (at_file(p, off), ' dec' if comp else '', r.pop('off'))
                out.append(dict(bank=eid, source=lab, at=at_file(p, off) + (' (BPE)' if comp else ''), block=has, records=recs))
        return out
    return cached('ev', [p for _, p in pacs], build)


# ------------------------------------------------------------------------------------------------------------------------------------ arena screens

SCREEN_KEYS = tuple(range(800, 815))


def arena_pac(arena):
    """('bg', path, PACH index) or ('caen', path, PACH index K)"""
    kind, num = arena
    if kind == 'caen':
        return os.path.join(extracted(), 'pac', 'car', 'parts_ent.pac'), num
    return os.path.join(extracted(), 'pac', 'bg', 'bg%02d.pac' % num), 0


def _pach_at(d, k):
    import qasset
    pos = qasset.pach_positions(d)
    if k >= len(pos):
        raise MovieDataError('the pac has %d PACH(es): no PACH %d' % (len(pos), k))
    return pos[k][0]


def islands(T, UV):
    """UV islands of a triangle list: triangles that share a vertex index are one island -> [dict(tris, box [u0, v0, u1, v1], tri_ids)] (largest first)"""
    parent = list(range(len(UV)))

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x
    for a, b, c in T:
        ra, rb, rc = find(a), find(b), find(c)
        parent[rb] = ra
        parent[find(rc)] = ra
    groups = {}
    for i, (a, b, c) in enumerate(T):
        groups.setdefault(find(a), []).append(i)
    out = []
    for g in groups.values():
        vs = {v for i in g for v in T[i]}
        us = [UV[v][0] for v in vs]
        vv = [UV[v][1] for v in vs]
        out.append(dict(tris=len(g), box=[min(us), min(vv), max(us), max(vv)], tri_ids=g))
    out.sort(key=lambda x: (-x['tris'], x['box']))
    return out


def screen_models(arena, with_tris=False):
    """{key: dict(at, meshes [dict(mesh, verts, effect, samplers, cull, tech, cmin, cmax, uv_min, uv_max, islands [...], (tris_uv))])}, flags {key: tokens},
    light {set 500 present, sky, ground, lights, sets}; numbers only (cached per pac stamp unless with_tris)"""
    path, k = arena_pac(arena)
    if not os.path.isfile(path):
        raise MovieDataError('no %s' % rel(path))

    def build():
        import pac
        import qasset
        import qasset_mesh
        d = load(path)
        base = _pach_at(d, k)
        res = dict(keys={}, flags={}, light=None, pac=rel(path), pach=k)
        entries = {}
        count = struct.unpack_from('<I', d, base + 4)[0]
        first = base + 8 + 12 * count
        for i in range(count):
            eid, off, size = struct.unpack_from('<III', d, base + 8 + 12 * i)
            entries.setdefault(eid, (first + off, size))
        for key in SCREEN_KEYS:
            if key not in entries:
                continue
            pos, size = entries[key]
            raw = d[pos:pos + size]
            dec = pac.decode(raw)
            at = at_file(path, pos) + ' (PACH %d key %d)' % (k, key)
            if dec[:4] != b'JBOY':
                res['keys'][str(key)] = dict(at=at, meshes=[], note='not a model (%r)' % bytes(dec[:4]))
                continue
            pm = qasset.parse_model(dec)
            tech = {m[0]: m[6] for m in pm['mats']}
            mdl = qasset_mesh.read_model(dec, qasset)
            ms = []
            for me in mdl['meshes']:
                g = me['geo']
                row = dict(mesh=me['mesh'], verts=me['verts'], effect=me['effect'], samplers=me['samplers'], cull=me['cull'], tech=tech.get(me['mesh']),
                           cmin=me.get('colour_min'), cmax=me.get('colour_max'), note=me['note'])
                if g is not None and len(g['T']):
                    T = [tuple(int(x) for x in t) for t in g['T']]
                    UV = [(float(u), float(v)) for u, v in g['UV']]
                    isl = islands(T, UV)
                    row['uv_min'] = [min(u for u, _ in UV), min(v for _, v in UV)]
                    row['uv_max'] = [max(u for u, _ in UV), max(v for _, v in UV)]
                    row['tris'] = len(T)
                    row['islands'] = [dict(tris=x['tris'], box=[round(c, 6) for c in x['box']]) for x in isl]
                    if with_tris:
                        row['tris_uv'] = [[list(UV[a]), list(UV[b]), list(UV[c])] for a, b, c in T]
                        for x, y in zip(row['islands'], isl):
                            x['tri_ids'] = y['tri_ids']
                ms.append(row)
            res['keys'][str(key)] = dict(at=at, meshes=ms, note=mdl['note'])
        if 50001 in entries:
            import filecensus_flags
            pos, size = entries[50001]
            fl = filecensus_flags.parse_slot_flags(bytes(pac.decode(d[pos:pos + size])).decode('latin1'))
            res['flags'] = {str(s): ' '.join(sorted(t)) for s, t in fl.items() if s in SCREEN_KEYS or 800 <= s <= 814}
            res['flags_at'] = at_file(path, pos)
        if 30000 in entries:
            res['light'] = light_500(pac.decode(d[entries[30000][0]:entries[30000][0] + entries[30000][1]]), at_file(path, entries[30000][0]))
        return res
    if with_tris:
        return build()
    return cached('screens:%s%d' % arena, [path], build)


def light_500(dec, at):
    """set 500 of the stage key (entry 30000, tools\\assets\\stagekey.py YMKs / eval_set): present, sky, ground, the five light colours"""
    import stagekey
    try:
        k = stagekey.YMKs(bytes(dec))
        sets = k.acts()
        if 500 not in sets:
            return dict(present=False, sets=len(sets), at=at)
        e = stagekey.eval_set(k, 500, 0)
        return dict(present=True, sets=len(sets), sky=[round(x, 4) for x in e['sky']], ground=[round(x, 4) for x in e['ground']],
                    lights=[[round(x, 4) for x in c] for c in e['col']], at=at)
    except Exception as e:      # noqa: BLE001
        return dict(present=None, error=str(e)[:80], at=at)


def bg_arenas():
    """[N] of every pac\\bg\\bgNN.pac"""
    out = []
    for f in glob.glob(os.path.join(extracted(), 'pac', 'bg', 'bg*.pac')):
        m = re.match(r'^bg(\d+)\.pac$', os.path.basename(f), re.I)
        if m:
            out.append(int(m.group(1)))
    return sorted(out)
