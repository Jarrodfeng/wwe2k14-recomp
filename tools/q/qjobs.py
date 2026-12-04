r"""qjobs: the JOB INDEX of `q thread` (S112 QJOBTHREAD). Which function a queued job calls back, who queues it, on which queue, and who runs that queue.
Library only (the verb is `q thread`, tools\q\qthread.py). No game run; computed from the index, the listing (q decomp / q callargs) and the image.

The game's one job queue mechanism, settled from the code [C]:
  * ENQUEUE `sub_82C3C078(queue r3, callback r4, arg r5)` stores r4 / r5 in a new node's +8 / +12 and appends it to the queue (q decomp sub_82C3C078
    +0x70 / +0x78 / +0x98). Every one of its direct call sites passes the queue `[0x8394012C]` today; the index keeps the queue as the site's r3 text.
  * PUMP `sub_82C3BF80(queue r3)` calls the head node's +8 with its +12 (q decomp sub_82C3BF80 +0x28). Its callers are the queue's RUNNERS; the
    runner's thread is found by `q thread` (the thread table below), so a queue's thread is never written here by hand.
  * TRAMPOLINE `sub_82C3BE08` is the callback the job-object base constructor `sub_82C3C128` queues with r5 = the object: it calls the object's vtable
    slot 1 (`[[r3]+4]`, q decomp sub_82C3BE08 +0x20). A constructor that calls the base constructor and then stores its vptr gives the run slot.
  * DESCRIPTOR RUNNERS: a run slot that calls the object's +8, else +12, with +16 (`sub_822A1890`, vtable 0x8200C450 slot 1; q decomp sub_822A1890
    +0x10..+0x34). The callback is then the constant the constructor (inline: `[obj+8] = 0x8...`) or the constructor's caller (a stack descriptor
    `{word 0 -> +8, word 1 -> +12, word 2 -> +16}` passed in r4, copied by `[in_r3+8] = [in_r4]`, e.g. `sub_82372EE8`) stores there.
One row per (enqueuer, callback): {'callback', 'enqueuer', 'site', 'via', 'queue', 'how', 'mark', 'note'}; a site whose callback is not a constant is kept
with callback None and the value text in 'note' (never guessed).

Also decoded here from the image (the answers' other inputs, cached with the jobs):
  * THREAD TABLE 0x820018E0: 20-byte records {stack size, entry, priority, affinity, name pointer} (db/frame_pacing.json engine_thread_table): entry -> names;
  * the KEYED WALK `sub_82C30518(key r3)` -> the colour walk: its call sites with the key each passes (q callargs sub_82C30518 r3: 0 at sub_82C3B4B8, the
    running job's key at sub_82C3B640; WALKRACE W1 / W2: job 0 runs inline on the main thread, so a non-constant key is a worker's key >= 1);
  * the MATCH RANGE TABLE 0x83625190 (installed by sub_827B2068 +80; WALKRACE W4): 16-byte rows {key, first category, list, weight}, ended by list -1:
    the categories a key >= 1 walk records. With the null table key 0 records every category and a worker none (WALKRACE W3).

Store: out\harness\index\jobs.s1.json, keyed on this code's stamp (qcodestamp) and index.db / image.bin (size, mtime); built by itself on first use.
Selftest: py -I tools\q\qthread_selftest.py
"""
import json
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qcodestamp  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
STORE_NAME = 'jobs.s1.json'
ENQUEUE = 0x82C3C078
PUMPS = (0x82C3BF80,)
TRAMPOLINE = 0x82C3BE08
RUN_SLOT = 1                                  # the trampoline calls [[obj]+4]
DESC_RUNNERS = {0x822A1890: (8, 12)}          # run slot -> (first callback word, second callback word) of the job object
THREAD_TABLE, THREAD_REC, THREAD_MAX = 0x820018E0, 20, 64
WALK_KEYED = 0x82C30518
MATCH_TABLE, MATCH_ROWS, LAST_CAT = 0x83625190, 32, 70
IMAGE_BASE = 0x82000000

CALL_RX = re.compile(r'^\s*\+([0-9A-F]+)\s+(?:call#[0-9A-F]+|tail)\s+sub_([0-9A-F]{8})(?: \([^)]*\))?\((.*)\)\s*$')
STORE_RX = re.compile(r'^\s*\+([0-9A-F]+)\s+\[(.+?)\] = (.+?)\s+\((u32|s32)\)\s*$')
LOCAL_RX = re.compile(r'^\s*\+([0-9A-F]+)\s+local\[sp\+(\d+)\] = (.+?)\s+\(([^()]*)\)\s*$')
INT_RX = re.compile(r'^(-?\d+|0x[0-9A-Fa-f]+)$')


class JobsError(Exception):
    pass


def fn(a):
    return 'sub_%08X' % a


def store_path():
    return os.path.join(ROOT, 'out', 'harness', 'index', STORE_NAME)


def code_stamp():
    return qcodestamp.stamp('qjobs.py', 'qdecomp.py', 'qcallargs.py', 'qslice.py')


def _stat(p):
    try:
        s = os.stat(p)
        return [s.st_size, s.st_mtime_ns]
    except OSError:
        return None


def key_of(db):
    d = os.path.dirname(db)
    return {'code': code_stamp(), 'index': _stat(db), 'image': _stat(os.path.join(d, 'image.bin'))}


# ------------------------------------------------------------------ parsing the decomp lines
def split_args(s):
    from qlisting import split_args as sa
    out = {}
    for a in sa(s):
        k, _, v = a.partition('=')
        out[k.strip()] = v.strip()
    return out


def calls_in(lines, target):
    """-> [(offset, {reg: text})] the direct calls of `target` in a decomp body"""
    out = []
    for ln in lines:
        m = CALL_RX.match(ln)
        if m and int(m.group(2), 16) == target:
            out.append((int(m.group(1), 16), split_args(m.group(3))))
    return out


def stores_in(lines, after=-1):
    """-> [(offset, dest text, value text)] the u32 stores after offset `after`"""
    out = []
    for ln in lines:
        m = STORE_RX.match(ln)
        if m and int(m.group(1), 16) > after:
            out.append((int(m.group(1), 16), m.group(2).strip(), m.group(3).strip()))
    return out


def local_word(lines, slot, before):
    """the value text of the last `local[sp+slot] = V` before offset `before` (None = no store seen)"""
    best = None
    for ln in lines:
        m = LOCAL_RX.match(ln)
        if m and int(m.group(2)) == slot and int(m.group(1), 16) < before:
            best = m.group(3).strip()
    return best


def const(v):
    return int(v, 0) if v is not None and INT_RX.match(v) else None


def field(base, off):
    return base if off == 0 else f'{base}+{off}'


# ------------------------------------------------------------------ the build
class Src:
    """the real sources: decomp lines, direct callers, callargs, image words (a test plants its own with the same four methods)"""

    def __init__(self, con, image):
        import qslice
        self.con, self.image = con, image
        self.qs = qslice.QSource(con)
        self._d = {}

    def lines(self, a):
        if a not in self._d:
            import qdecomp
            try:
                self._d[a] = qdecomp.decompile(self.con, a)['lines']
            except Exception:      # noqa: BLE001 - no body: no rows from it
                self._d[a] = []
        return self._d[a]

    def callers(self, a):
        return sorted({(r[0], r[1]) for r in self.con.execute("SELECT src, site FROM edges WHERE dst = ? AND kind IN ('call', 'tail')", (a,))})

    def args(self, a, regs):
        import qcallargs
        res = qcallargs.callargs(self.qs, a, regs, con=self.con, indirect=False)
        out = []
        for s in res['sites']:
            vals = {}
            for r in regs:
                x = s['args'][r]
                vals[r] = ('0x%X' % x['values'][0]) if x['kind'] == 'const' else (x['unknown'][0] if x.get('unknown') else '?')
            out.append((s['caller_addr'], s['site'], vals))
        return out

    def word(self, a):
        o = a - IMAGE_BASE
        if a & 3 or o < 0 or o + 4 > len(self.image):
            return None
        return struct.unpack('>I', self.image[o:o + 4])[0]

    def cstr(self, a):
        o = a - IMAGE_BASE
        if o < 0 or o >= len(self.image):
            return None
        chunk = self.image[o:o + 64]
        n = chunk.find(b'\0')
        if n < 2 or any(c < 32 or c > 126 for c in chunk[:n]):
            return None
        return chunk[:n].decode('ascii')


def row(callback, enqueuer, site, via, queue, how, mark='C', note=''):
    return {'callback': callback, 'enqueuer': enqueuer, 'site': site, 'via': via, 'queue': queue, 'how': how, 'mark': mark, 'note': note}


def object_rows(src, base, queue):
    """the jobs a job-object base constructor `base` queues (callback = the trampoline): one per constructor of a job class, or per caller of a
    descriptor constructor"""
    out = []
    for c, site in src.callers(base):
        ls = src.lines(c)
        for off, a in calls_in(ls, base):
            obj = a.get('r3', '?')
            vts = [const(v) for _o, d, v in stores_in(ls, off) if d == obj and const(v)]
            if not vts:
                out.append(row(None, c, site, base, queue, 'job object', 'L', f'no vptr stored on {obj} after the base constructor'))
                continue
            vt = vts[0]
            run = src.word(vt + 4 * RUN_SLOT)
            if run not in DESC_RUNNERS:
                out.append(row(run, c, site, base, queue, f'slot {RUN_SLOT} of vtable 0x{vt:08X}'))
                continue
            w1, w2 = DESC_RUNNERS[run]
            st = stores_in(ls, off)
            inline = {o: [const(v) for _o, d, v in st if d == field(obj, o)] for o in (w1, w2)}
            cbs = [(o, [x for x in v if x][-1]) for o, v in inline.items() if any(v)]
            if cbs:
                for o, cb in cbs:
                    out.append(row(cb, c, site, None, queue, f'+{o} of a vtable 0x{vt:08X} job (run slot {fn(run)}), stored inline'))
                continue
            copies = {o: v for o in (w1, w2) for _o, d, v in st if d == field(obj, o) and v.startswith('[in_r4')}
            if not copies:
                out.append(row(None, c, site, base, queue, f'vtable 0x{vt:08X} job (run slot {fn(run)})', 'L', 'no constant or descriptor copy at +8 / +12'))
                continue
            out += descriptor_rows(src, c, (w1, w2), copies, vt, run, queue)
    return out


def descriptor_rows(src, ctor, words, copies, vt, run, queue):
    """the callers of a descriptor constructor: the descriptor's words they store on their stack -> the callbacks"""
    out = []

    def word_off(v):      # '[in_r4]' -> 0, '[in_r4+4]' -> 4
        m = re.match(r'^\[in_r4(?:\+(\d+))?\]$', v)
        return int(m.group(1) or 0) if m else None

    for d, site in src.callers(ctor):
        ls = src.lines(d)
        for off, a in calls_in(ls, ctor):
            m = re.match(r'^&?(?:local\[)?sp\+(\d+)\]?$', a.get('r4', ''))
            if not m:
                out.append(row(None, d, site, ctor, queue, 'descriptor', 'L', f"r4 = {a.get('r4', '?')} (not a stack descriptor)"))
                continue
            base = int(m.group(1))
            got = []
            for o in words:
                wo = word_off(copies.get(o, ''))
                if wo is None:
                    continue
                v = local_word(ls, base + wo, off)
                got.append((o, v, const(v)))
            cbs = [(o, c) for o, _v, c in got if c]
            if not cbs:
                out.append(row(None, d, site, ctor, queue, f'descriptor sp+{base}', 'L', 'word values: ' + ', '.join(f'+{o} = {v}' for o, v, _c in got)))
            for o, cb in cbs:
                out.append(row(cb, d, site, ctor, queue, f'descriptor sp+{base} word {o - words[0]} -> job +{o} (vtable 0x{vt:08X}, run slot {fn(run)})'))
    return out


def thread_table(src):
    """-> {entry: [name]} from the image's thread table (a zero entry is skipped)"""
    out = {}
    for i in range(THREAD_MAX):
        rec = THREAD_TABLE + THREAD_REC * i
        ent, nm = src.word(rec + 4), src.word(rec + 16)
        name = src.cstr(nm) if nm else None
        if name is None:
            break
        if ent:
            out.setdefault(ent, []).append({'name': name, 'record': rec})
    return out


def match_key_cats(src):
    """-> {key: [categories]} of the match range table (rows to list -1)"""
    rows = []
    for i in range(MATCH_ROWS):
        a = MATCH_TABLE + 16 * i
        k, first, lst = src.word(a), src.word(a + 4), src.word(a + 8)
        if lst is None or lst == 0xFFFFFFFF:
            break
        rows.append((k, first))
    out = {}
    for i, (k, first) in enumerate(rows):
        last = rows[i + 1][1] - 1 if i + 1 < len(rows) else LAST_CAT
        out.setdefault(str(k), []).extend(range(first, last + 1))
    return out


def build(src):
    """-> the index dict (no key)"""
    rows = []
    for c, site, a in src.args(ENQUEUE, ['r3', 'r4', 'r5']):
        q = a['r3']
        cb = const(a['r4'])
        if cb is None:
            rows.append(row(None, c, site, None, q, 'r4', 'L', f"r4 = {a['r4']}"))
        elif cb == TRAMPOLINE:
            rows += object_rows(src, c, q)
        else:
            rows.append(row(cb, c, site, None, q, 'r4 of the enqueue'))
    pumps = []
    for p in PUMPS:
        for c, site, a in src.args(p, ['r3']):
            pumps.append({'pump': p, 'caller': c, 'site': site, 'queue': a['r3']})
    keyed = [{'caller': c, 'site': site, 'key': const(a['r3']), 'key_text': a['r3']} for c, site, a in src.args(WALK_KEYED, ['r3'])]
    return {'jobs': rows, 'pumps': pumps, 'threads': {str(k): v for k, v in thread_table(src).items()}, 'keyed': keyed, 'match_keys': match_key_cats(src)}


_MEMO = {}


def load(con=None, rebuild=False, path=None):
    """-> the index (cached on disk; rebuilt when the code / index.db / image.bin changed)"""
    import q as qm
    path = path or store_path()
    if path in _MEMO and not rebuild:
        return _MEMO[path]
    key = key_of(qm.DB)
    if not rebuild:
        try:
            with open(path, encoding='utf-8') as f:
                got = json.load(f)
            if got.get('key') == key:
                _MEMO[path] = got
                return got
        except (OSError, ValueError):
            pass
    if key['index'] is None:
        raise JobsError('no code index (out\\harness\\index\\index.db): py tools\\q\\build_index.py')
    con = con or qm.connect(qm.DB)
    try:
        with open(os.path.join(os.path.dirname(qm.DB), 'image.bin'), 'rb') as f:
            image = f.read()
    except OSError as e:
        raise JobsError(f'cannot read the game image ({e})')
    got = build(Src(con, image))
    got['key'] = key
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = path + '.%d.tmp' % os.getpid()
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(got, f, indent=0)
    os.replace(tmp, path)
    _MEMO[path] = got
    return got
