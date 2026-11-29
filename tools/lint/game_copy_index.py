r"""S111 RULE1LINT: the player's own game tables, as a set of WINDOW HASHES (never the text), for tools\lint\game_copy_lint.py.

A window = RUN consecutive entries of one table of the game's data (RUN = 9, "more than 8"). The tables:
  - the string tables of the player's string.pac (every language, + the newest DLC string pack) and the /CSDT captions of evtdata.pac, in record order;
  - the image (out\harness\index\image.bin, base 0x82000000, .rdata and .data): every run of >= RUN consecutive words that each point at a printable NUL-ended string
    (a pointer table: the on-screen keyboard's character table is one), and every run of >= RUN NUL-padded strings that follow each other in memory (a string pool).
An entry is its token list (tokens(): a word of letters / digits, or one punctuation character; case-folded; whitespace, the backtick and `|` dropped, so a markdown
table cell, a code span and a space-separated row all read the same). A window's hash is the polynomial hash of its entries' tokens joined. A window is kept when it has
>= MIN_DISTINCT distinct entries and is not all digits or a counting run (0 1 2 3 ..., a b c d ...: nobody's data). Each window is also kept in a WORDS-ONLY form (letters and
digits, no punctuation tokens) so a copy separated by commas, dashes or bullets reads alike. The index holds hashes and table labels (an image address or a pack
entry name), no entry text: it lives in out\ (never committed), keyed by the size + mtime of the image and the packs.
0 game runs; reads the player's files only."""
import gzip
import os
import pickle
import re
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
RUN = 9
MIN_DISTINCT = 7
MAX_TOKENS = 1500
HEAD = 4   # a window's first HEAD tokens key the length lookup (every window holds >= RUN tokens)
VERSION = 5
BASE = 0x82000000
MASK = (1 << 64) - 1
P = 1000003
WORD = re.compile(r'[^\W_]+')
TOKEN = re.compile(r'[^\W_]+|[^\s`|\w]|_')
PRINT = re.compile(rb'(?:[\x20-\x7e\t\n]|[\xc2-\xf4][\x80-\xbf]+)+')
POOL = re.compile(rb'(?:[\x20-\x7e\t\n]|[\xc2-\xf4][\x80-\xbf]+)+(?=\x00)')
MAX_STR = 96


class IndexError_(RuntimeError):
    """the index cannot be built (the player's files are missing): the lint is BLOCKED, never a pass"""


def tokens(s, words=False):
    """the tokens of a string; words=True keeps only the letter / digit words (the second form: a doc that separates entries with commas, dashes or bullets)."""
    return (WORD.findall if words else TOKEN.findall)(s.casefold())


_TID = {}


def tid(t, words=False):
    k = ('w', t) if words else t   # the two forms hash apart: a words-only window never equals a full one by accident
    v = _TID.get(k)
    if v is None:
        v = _TID[k] = zlib.crc32(t.encode('utf-8', 'replace')) + (1 if not words else 0x40000001)
    return v


def poly(ids):
    h = 0
    for x in ids:
        h = (h * P + x) & MASK
    return h


def add_windows(win, first, srcs, label, entries):
    """entries: list of strings in table order. A window of RUN consecutive non-empty entries; see the module text for what is kept."""
    si = len(srcs)
    srcs.append(label)
    n = 0
    for words in (False, True):
        toks = [tuple(tokens(e, words)) for e in entries]
        toks = [t for t in toks if t]
        for i in range(len(toks) - RUN + 1):
            w = toks[i:i + RUN]
            if len(set(w)) < MIN_DISTINCT:
                continue
            flat = [x for t in w for x in t]
            if len(flat) > MAX_TOKENS or all(x.isdigit() for x in flat):
                continue
            if all(len(x) == 1 for x in flat) and all(abs(ord(b) - ord(a)) == 1 and (ord(b) > ord(a)) == (ord(flat[1]) > ord(flat[0])) for a, b in zip(flat, flat[1:])):
                continue   # a b c d ... (the alphabet, a counting run): no information in it, every doc has one
            ids = [tid(x, words) for x in flat]
            win.setdefault(poly(ids), si)
            first.setdefault(poly(ids[:HEAD]), set()).add(len(ids))
            n += 1
    return n


# ------------------------------------------------------------------------------------------------------------------------- the image
def _sections(img):
    """[(name, lo, hi)] of the PE section table at the head of the image (virtual addresses), [] when there is none."""
    try:
        e = struct.unpack_from('<I', img, 0x3C)[0]
        if img[e:e + 4] != b'PE\0\0':
            return []
        ns = struct.unpack_from('<H', img, e + 6)[0]
        oh = struct.unpack_from('<H', img, e + 20)[0]
        so = e + 24 + oh
        out = []
        for i in range(ns):
            h = img[so + 40 * i:so + 40 * i + 40]
            va = BASE + struct.unpack_from('<I', h, 12)[0]
            out.append((h[:8].rstrip(b'\0').decode('ascii', 'replace'), va, va + struct.unpack_from('<I', h, 8)[0]))
        return out
    except (struct.error, IndexError):
        return []


def data_ranges(img):
    """[(lo, hi)] byte offsets of the image's data: .rdata and .data when the section table is there, else the whole image."""
    secs = [(lo - BASE, min(hi - BASE, len(img))) for n, lo, hi in _sections(img) if n in ('.rdata', '.data')]
    return secs or [(0, len(img))]


def _str_at(img, o):
    e = img.find(b'\0', o, o + MAX_STR + 1)
    if e <= o:
        return None
    b = img[o:e]
    if PRINT.fullmatch(b) is None:
        return None
    try:
        return b.decode('utf-8')
    except UnicodeDecodeError:
        return None


def image_tables(img):
    """[(label, [strings])]: the pointer tables and the string pools of the image (>= RUN entries each)."""
    import numpy as np
    out = []
    ranges = data_ranges(img)
    n4 = len(img) // 4
    words = np.frombuffer(img, dtype='>u4', count=n4)
    cache = {}

    def target(w):
        if w not in cache:
            o = int(w) - BASE
            cache[w] = _str_at(img, o) if any(lo <= o < hi for lo, hi in ranges) else None
        return cache[w]

    for lo, hi in ranges:
        a, b = (lo + 3) // 4, hi // 4
        seg = words[a:b]
        cand = np.nonzero((seg >= BASE) & (seg < BASE + len(img)))[0]
        if not len(cand):
            continue
        run, prev, start = [], None, 0   # the strings of the current run of consecutive pointer words; the last word index; the run's first

        def flush():
            if len(run) >= RUN:
                out.append(('image pointer table at 0x%08X' % (BASE + (a + start) * 4), list(run)))
            del run[:]

        for ci in cand.tolist():
            s = target(seg[ci])
            if s is None:
                flush()
                prev = None
                continue
            if run and prev is not None and ci == prev + 1:
                run.append(s)
            else:
                flush()
                run.append(s)
                start = ci
            prev = ci
        flush()
    for lo, hi in ranges:
        chain, last_end, chain_at = [], -1, 0
        for m in POOL.finditer(img, lo, hi):
            s0, e0 = m.start(), m.end()
            if s0 == 0 or img[s0 - 1] != 0:
                continue
            try:
                st = m.group().decode('utf-8')
            except UnicodeDecodeError:
                continue
            if chain and 1 <= s0 - last_end <= 4:
                chain.append(st)
            else:
                if len(chain) >= RUN:
                    out.append(('image string pool at 0x%08X' % (BASE + chain_at), chain))
                chain, chain_at = [st], s0
            last_end = e0
        if len(chain) >= RUN:
            out.append(('image string pool at 0x%08X' % (BASE + chain_at), chain))
    return out


# ------------------------------------------------------------------------------------------------------------------------- the packs
def pack_tables():
    """[(label, [strings])]: every string table of the player's string packs and every /CSDT caption list of evtdata.pac (record order)."""
    sys.path.insert(0, os.path.join(REPO, 'tools', 'q'))
    import qgx
    pac = qgx._wm30_pac()
    out = []
    for label, path in qgx.string_pacs():
        if not os.path.exists(path):
            continue
        data = pac.load(path)
        for nm, st, sz in qgx.epac_dir(data):
            try:
                leaves = list(pac.walk(qgx.epac_entry(data, st, sz)))
            except Exception:
                continue
            for k, (_p, leaf) in enumerate(leaves):
                t = qgx.parse_text_table(leaf)
                if t:
                    out.append(('%s:%s#%d' % (label, nm, k), list(t.values())))
    ev = qgx.evtdata_pac()
    if os.path.exists(ev):
        data = pac.load(ev)
        for nm, st, sz in qgx.epac_dir(data):
            if not re.fullmatch(r'[A-Z]\d{3}', nm):
                continue
            try:
                leaves = list(pac.walk(qgx.epac_entry(data, st, sz)))
                recs = qgx.csdt_records(leaves[0][1])
            except Exception:
                continue
            out.append(('evtdata.pac:%s' % nm, [r['text'] for r in recs]))
    return out


def sources():
    """the player's files the index is built from: [path]; the image first (None when missing)."""
    sys.path.insert(0, os.path.join(REPO, 'tools', 'q'))
    import qgx
    import qwords
    img = qwords.image_path(REPO)
    srcs = []
    try:
        srcs = [p for _l, p in qgx.string_pacs()] + [qgx.evtdata_pac()]
    except Exception:
        pass
    return img, [p for p in srcs if os.path.exists(p)]


def _stamp(paths):
    return [[os.path.basename(p), os.path.getsize(p), int(os.path.getmtime(p))] for p in paths]


def cache_path():
    sys.path.insert(0, os.path.join(REPO, 'tools', 'q'))
    import qgx
    main = os.path.dirname(os.path.dirname(qgx._game_root()))
    return os.path.join(main, 'out', 'harness', 'index', 'game_copy_windows.pkl.gz')


# ------------------------------------------------------------------------------------------------------------------------- the index
class Index:
    """windows: {hash: table label index}; first: {hash of a window's first HEAD tokens: lengths in tokens}"""

    def __init__(self, win, first, srcs, stamp=None):
        self.win, self.first, self.srcs, self.stamp = win, first, srcs, stamp
        import numpy as np
        self.keys = np.array(sorted(first), dtype=np.uint64)
        self.q = pow(P, -1, 1 << 64)

    def find(self, rows):
        """rows: [(line number, text)] of ONE run of added lines. -> [(first line, token count, label, first 3 tokens)], one per merged match.
        The hash of tokens i..i+L is the sum of id_k * P^(i+L-1-k) mod 2^64 = P^(i+L-1) * (C[i+L] - C[i]), C = prefix sums of id_k * P^-k (all in numpy uint64: wraps)."""
        out = []
        for words in (False, True):   # the full token form, then the words-only form (a copy separated by commas / dashes / bullets)
            out += self._find(rows, words)
        seen, res = set(), []
        for r in sorted(out):
            if (r[0], r[2]) not in seen:   # one report per line and table
                seen.add((r[0], r[2]))
                res.append(r)
        return res

    def _find(self, rows, words):
        import numpy as np
        toks, lines = [], []
        for n, t in rows:
            for x in tokens(t, words):
                toks.append(x)
                lines.append(n)
        n = len(toks)
        if n < HEAD or not len(self.keys):
            return []
        ids = np.array([tid(x, words) for x in toks], dtype=np.uint64)
        with np.errstate(over='ignore'):
            pp = np.cumprod(np.full(n, P, dtype=np.uint64))   # P^1 .. P^n
            pp = np.concatenate([np.ones(1, dtype=np.uint64), pp])   # P^0 .. P^n
            qp = np.cumprod(np.full(n, self.q, dtype=np.uint64))
            qp = np.concatenate([np.ones(1, dtype=np.uint64), qp])   # Q^0 .. Q^n
            C = np.concatenate([np.zeros(1, dtype=np.uint64), np.cumsum(ids * qp[:n], dtype=np.uint64)])
            h4 = (C[HEAD:] - C[:n + 1 - HEAD]) * pp[HEAD - 1:n]   # i = 0 .. n-HEAD
        pos = np.minimum(np.searchsorted(self.keys, h4), len(self.keys) - 1)
        cand = np.nonzero(self.keys[pos] == h4)[0].tolist()
        hits = []
        for i in cand:
            for L in self.first[int(h4[i])]:
                if i + L <= n:
                    with np.errstate(over='ignore'):
                        h = int((C[i + L] - C[i]) * pp[i + L - 1])
                    si = self.win.get(h)
                    if si is not None:
                        hits.append((i, i + L, si))
        hits.sort()
        out, cur = [], None
        for a, b, si in hits:
            if cur and a <= cur[1]:
                cur[1] = max(cur[1], b)
            else:
                cur = [a, b, si]
                out.append(cur)
        return [(lines[a], b - a, self.srcs[si], ' '.join(toks[a:a + 3])) for a, b, si in out]


def build(image_bytes=None, packs=True, extra=None):
    """-> Index from the image bytes (None = no image table), the player's packs (packs=True) and extra [(label, [entries])] (the selftest's planted tables)."""
    win, first, srcs = {}, {}, []
    tabs = []
    if image_bytes is not None:
        tabs += image_tables(image_bytes)
    if packs:
        tabs += pack_tables()
    tabs += list(extra or [])
    for label, entries in tabs:
        add_windows(win, first, srcs, label, entries)
    return Index(win, {k: tuple(sorted(v)) for k, v in first.items()}, srcs)


def load(rebuild=False):
    """the player's index (cached in out\\harness\\index\\game_copy_windows.pkl.gz). IndexError_ when the image or the packs are missing."""
    img, packs = sources()
    if not img or not packs:
        raise IndexError_('the player\'s files are missing (%s)' % ('no out\\harness\\index\\image.bin' if not img else 'no string.pac / evtdata.pac'))
    stamp = [VERSION, RUN, MIN_DISTINCT] + _stamp([img] + packs)
    cp = cache_path()
    if not rebuild and os.path.exists(cp):
        try:
            with gzip.open(cp, 'rb') as f:
                d = pickle.load(f)
            if d.get('stamp') == stamp:
                return Index(d['win'], d['first'], d['srcs'], stamp)
        except Exception:
            pass
    with open(img, 'rb') as f:
        data = f.read()
    ix = build(data, True)
    ix.stamp = stamp
    tmp = cp + '.tmp%d' % os.getpid()
    try:
        os.makedirs(os.path.dirname(cp), exist_ok=True)
        with gzip.open(tmp, 'wb') as f:
            pickle.dump({'stamp': stamp, 'win': ix.win, 'first': ix.first, 'srcs': ix.srcs}, f, protocol=4)
        os.replace(tmp, cp)
    except OSError:
        pass
    return ix
