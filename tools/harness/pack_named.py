r"""pack_named: the "named facts" block of the pack hook (S112 PACKPUSH). Push, not pull: the facts of everything a brief NAMES are
pre-run through q and put in front of the agent, each fact with its source and trust.

    import pack_named
    text = pack_named.block(prompt)            # '' when the prompt names nothing q knows, or is a blind audit

What is extracted (pure text, no model): units ("unit 13271", "units 13265..13289", "units 25960, 730 and ..."), function addresses
(sub_8XXXXXXX, 0x8XXXXXXX), screens (the names `q screens --mouse` lists, whole word), vtables (a 0x82xxxxxx that is no function but a
`q vtable` table). A bare 8-hex word, "+N" field offsets and any address q does not know are skipped.
What is pre-run (each capped): unit -> `q unitfacts` (header + 3 biggest functions + footer) and the stored best reading with its trust
(model, confidence, audit verdict, claim-check counts; read straight from the read db); function -> `q fn` (shape, roads, claim rows, docs,
coverage) + the `q decomp --fields` HEADER (fields read / written, calls; never the body); screen -> `q screens --mouse --screen NAME`
and, when tools\q\qscreens_input.py exists, `q screens --input NAME`; vtable -> `q vtable ADDR --slots 8 --no-summary`.
Budget: BYTE_CAP for the block; entities ranked by how often (then how early) the prompt names them; what is cut is listed by name with the
call that gets it. Time: DEADLINE seconds for all jobs together (run in parallel); a job not done is listed as cut. Cache: per entity,
keyed on the index stamp (size + mtime of out\harness\index and db\claims), under out\briefs\named_cache.
Blind: a prompt that says BLIND / READAUDIT / --blind gets NOTHING (a pack must not unblind an audit).
"""
import concurrent.futures
import hashlib
import os
import re
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
Q = os.path.join(ROOT, 'tools', 'q', 'q.py')
BYTE_CAP = 12000
DEADLINE = 40
CALL_TIMEOUT = 38
PER_KIND_CAP = {'unit': 3200, 'fn': 3000, 'screen': 1600, 'vtable': 1000}
MAX_ENTITIES = 14
RANGE_EXPAND = 4         # "units A..B": the first four of the range are pre-run, the rest listed as cut

BLIND = re.compile(r'\b(?:BLIND|READAUDIT|READ_AUDIT)\b|--blind\b')
UNIT_RUN = re.compile(r'\bunits?\s+#?(\d{1,6}(?:\s*(?:,|and|&|/|\.\.|-|–|→)\s*#?\d{1,6})*)', re.I)
UNIT_NUM = re.compile(r'\d{1,6}')
FN = re.compile(r'\bsub_([0-9A-Fa-f]{8})\b|\b0x(8[0-9A-Fa-f]{7})\b')


def _stamp_files():
    out = []
    for d in (os.path.join(ROOT, 'out', 'harness', 'index'), os.path.join(ROOT, 'db', 'claims')):
        try:
            for n in sorted(os.listdir(d)):
                p = os.path.join(d, n)
                if os.path.isfile(p):
                    s = os.stat(p)
                    out.append('%s:%d:%d' % (n, s.st_size, int(s.st_mtime)))
        except OSError:
            out.append('missing:' + d)
    return out


def index_stamp():
    return hashlib.md5('|'.join(_stamp_files()).encode()).hexdigest()[:12]


# ---------------------------------------------------------------- extract
def extract(prompt, screens=()):
    """-> ranked [(kind, key, count)], kind in unit | fn | screen; key = unit id int / 'XXXXXXXX' upper hex / screen name.
    A 0x82 address may be a vtable: the gatherer decides (fn first, then vtable)."""
    found = {}      # (kind, key) -> [count, first position]

    def add(kind, key, pos):
        e = found.setdefault((kind, key), [0, pos])
        e[0] += 1
        e[1] = min(e[1], pos)
    for m in UNIT_RUN.finditer(prompt):
        txt = m.group(1)
        ids = []
        if '..' in txt and re.fullmatch(r'\s*\d+\s*\.\.\s*\d+\s*', txt):
            a, b = [int(x) for x in UNIT_NUM.findall(txt)]
            ids = list(range(a, min(b, a + 5000) + 1)) if a <= b else [a, b]
            ids = ids[:RANGE_EXPAND] if len(ids) > RANGE_EXPAND else ids
        else:
            ids = [int(x) for x in UNIT_NUM.findall(txt)]
        for i in ids:
            add('unit', i, m.start())
    for m in FN.finditer(prompt):
        add('fn', (m.group(1) or m.group(2)).upper(), m.start())
    low = prompt.lower()
    for s in screens:
        if len(s) < 4:
            continue
        for m in re.finditer(r'(?<![\w:])' + re.escape(s.lower()) + r'(?![\w:])', low):
            add('screen', s, m.start())
    return [(k, v, c) for (k, v), (c, p) in sorted(found.items(), key=lambda kv: (-kv[1][0], kv[1][1]))]


def range_rest(prompt):
    """the units of a 'A..B' range that extract() did not expand: [(a, b)] for the cut list"""
    out = []
    for m in UNIT_RUN.finditer(prompt):
        r = re.fullmatch(r'\s*(\d+)\s*\.\.\s*(\d+)\s*', m.group(1))
        if r and int(r.group(2)) - int(r.group(1)) + 1 > RANGE_EXPAND:
            out.append((int(r.group(1)) + RANGE_EXPAND, int(r.group(2))))
    return out


# ---------------------------------------------------------------- run q (swappable in the selftest)
def run_q(args):
    """-> (rc, text). The real runner."""
    try:
        r = subprocess.run([sys.executable, '-I', Q] + list(args), cwd=ROOT, capture_output=True, text=True,
                           encoding='utf-8', errors='replace', timeout=CALL_TIMEOUT)
    except Exception as e:
        return 99, type(e).__name__
    return r.returncode, r.stdout


def _cut(s, n):
    s = s.rstrip()
    return s if len(s) <= n else s[:n - 3] + '...'


def reading_lines(uid):
    """the stored best reading of a unit with its trust, from the read db (the real reader; the selftest swaps it)"""
    sys.path.insert(0, os.path.join(ROOT, 'tools', 'q'))
    try:
        import qread
        import qreadbest
        import qreadverify
        import qreadclaim
        c = qread.open_ro(None)
        if c is None:
            return []
        try:
            r = qreadbest.best_row(c, uid)
        finally:
            c.close()
        if not r:
            return ['reading: none stored for unit %d' % uid]
        ver = r.get('verdict') or 'none'
        lines = ['reading [reader model, not a fact unless audited]: %s batch %s, confidence %s, audit %s, system %s, %s reading(s) stored'
                 % (r.get('model') or '?', r.get('batch') or '?', r.get('confidence') or '?', ver, r.get('system') or '?', r.get('n', '?')),
                 '  purpose%s: %s' % (' (role reading %s batch %s, confidence %s)' % (r.get('purpose_model') or '?', r.get('purpose_batch') or '?', r.get('purpose_conf') or '?')
                                     if r.get('purpose_model') else '', _cut(r.get('purpose') or '', 420))]
        if r.get('missing'):
            lines.append('  missing: ' + _cut(r['missing'], 160))
        for x in qreadverify.show_lines(uid)[:2]:
            lines.append(_cut(x, 220))
        cl = [x for x in qreadclaim.show_lines(uid)]
        if cl and 'no claim rows' not in cl[0] and 'none checked' not in cl[0]:
            n = len(cl)
            ref = sum(1 for x in cl if ': REFUTED' in x)
            lines.append('  claim checks of the readings: %d rows, %d refuted (q read claims)' % (n, ref))
        return lines
    except Exception as e:
        return ['reading: unavailable (%s)' % type(e).__name__]
    finally:
        try:
            sys.path.remove(os.path.join(ROOT, 'tools', 'q'))
        except ValueError:
            pass


# ---------------------------------------------------------------- per kind
def g_unit(uid, run, reader):
    rc, txt = run(['unitfacts', str(uid)])
    if rc != 0 or not txt.strip():
        return None
    out = ['-- unit %d  [tool: q unitfacts = index facts; the purpose line there is the stored reading]' % uid]
    blocks = 0
    skipping = False
    for ln in txt.splitlines():
        if ln.startswith('-- sub_'):
            blocks += 1
            skipping = blocks > 3
        elif ln.startswith('== footer') or ln.startswith('callers-in') or ln.startswith('page:'):
            skipping = False
        if skipping or ln.startswith('xdk.') or ln.startswith('== unit'):
            if ln.startswith('== unit'):
                out.append(_cut(ln, 160))
            continue
        if re.match(r'\s+\w[\w ]*:\s*none\s*$', ln):
            continue
        out.append(_cut(ln, 230))
    out += reader(uid)
    return '\n'.join(out)


def g_fn(key, run, reader=None):
    a = 'sub_' + key
    rc, txt = run(['fn', a])
    if rc != 0 or not txt.strip():
        return None
    out = ['-- %s  [tool: q fn; claim rows are [C] lodged in db\\claims]' % a]
    docs = 0
    for ln in txt.splitlines():
        s = ln.strip()
        if s.startswith('documented in:'):
            docs += 1
            if docs > 2:
                continue
        elif not re.match(r'(sub_|roads:|shape:|claims:|claim:|callers:|coverage:)', s):
            continue
        out.append(_cut(ln, 150 if s.startswith(('documented', 'coverage', 'roads')) else 260))
    rc2, t2 = run(['decomp', a, '--fields'])
    if rc2 == 0:
        out.append('   [tool: q decomp --fields header, not the body]')
        for ln in t2.splitlines():
            if ln.startswith(';') or re.match(r'(fields read|fields written|calls):', ln):
                out.append('   ' + _cut(ln, 320))
    return '\n'.join(out)


def g_vtable(key, run, reader=None):
    rc, txt = run(['vtable', '0x' + key, '--slots', '8', '--no-summary'])
    if rc != 0 or not txt.strip():
        return None
    return '\n'.join(['-- vtable 0x%s  [tool: q vtable]' % key] + [_cut(x, 200) for x in txt.splitlines()[:10]])


def g_screen(name, run, reader=None):
    rc, txt = run(['screens', '--mouse', '--screen', re.escape(name)])
    if rc != 0 or not txt.strip():
        return None
    out = ['-- screen %s  [tool: q screens --mouse]' % name] + [_cut(x, 200) for x in txt.splitlines()[:8]]
    if os.path.isfile(os.path.join(ROOT, 'tools', 'q', 'qscreens_input.py')):     # lane SCREENINPUT: skip silently when absent
        rc, t2 = run(['screens', '--input', name])
        if rc == 0 and t2.strip():
            out += ['   [tool: q screens --input]'] + [_cut(x, 200) for x in t2.splitlines()[:8]]
    return '\n'.join(out)


def screen_names(run):
    rc, txt = run(['screens', '--mouse'])
    names = []
    if rc == 0:
        for ln in txt.splitlines():
            w = ln.split(None, 1)
            if w and re.fullmatch(r'[\w:.\-]+', w[0]) and not w[0].startswith(('shown', 'mouse')):
                names.append(w[0])
    return names


def call_for(kind, key):
    return {'unit': 'py tools\\q\\q.py unitfacts %s && py tools\\q\\q.py read show %s' % (key, key),
            'fn': 'py tools\\q\\q.py fn sub_%s' % key,
            'vtable': 'py tools\\q\\q.py vtable 0x%s' % key,
            'screen': 'py tools\\q\\q.py screens --mouse --screen %s' % key}[kind]


# ---------------------------------------------------------------- cache
class Cache:
    def __init__(self, root=None, stamp=None):
        self.dir = os.path.join(root or os.path.join(ROOT, 'out', 'briefs', 'named_cache'), stamp or index_stamp())

    def path(self, kind, key):
        return os.path.join(self.dir, '%s_%s.txt' % (kind, re.sub(r'[^\w.\-]', '_', str(key))))

    def get(self, kind, key):
        try:
            with open(self.path(kind, key), encoding='utf-8') as f:
                return f.read()
        except OSError:
            return None

    def put(self, kind, key, text):
        try:
            os.makedirs(self.dir, exist_ok=True)
            with open(self.path(kind, key), 'w', encoding='utf-8') as f:
                f.write(text)
        except OSError:
            pass


# ---------------------------------------------------------------- the block
def gather(kind, key, run, reader):
    """-> (kind, key, text or None). fn: an address q does not know as a function is tried as a vtable (0x82 only), else None."""
    if kind == 'unit':
        return kind, key, g_unit(key, run, reader)
    if kind == 'fn':
        t = g_fn(key, run)
        if t is None and key.startswith('82'):
            k2 = 'vtable'
            t = g_vtable(key, run)
            return k2, key, t
        return kind, key, t
    return kind, key, g_screen(key, run)


def block(prompt, run=None, reader=None, cache=None, byte_cap=BYTE_CAP, deadline=DEADLINE):
    if not prompt or BLIND.search(prompt):
        return ''
    run = run or run_q
    reader = reader or reading_lines
    cache = cache if cache is not None else Cache()
    t0 = time.time()
    # screens: the name list is itself cached
    names = cache.get('screens', 'names')
    if names is None:
        names = '\n'.join(screen_names(run))
        cache.put('screens', 'names', names)
    ents = extract(prompt, [n for n in names.splitlines() if n])[:MAX_ENTITIES]
    rest = range_rest(prompt)
    if not ents:
        return ''
    results = {}
    todo = []
    for kind, key, cnt in ents:
        got = cache.get(kind, key)
        if got is None and kind == 'fn':
            got = cache.get('vtable', key)
        if got is not None:
            results[(kind, key)] = got
        else:
            todo.append((kind, key))
    if todo:
        ex = concurrent.futures.ThreadPoolExecutor(max_workers=4)
        futs = {ex.submit(gather, k, v, run, reader): (k, v) for k, v in todo}
        try:
            for f in concurrent.futures.as_completed(futs, timeout=max(1, deadline - (time.time() - t0))):
                try:
                    k, v, t = f.result()
                except Exception:
                    continue
                if t is None:
                    results[futs[f]] = ''           # unknown to q: skipped, remembered
                    cache.put(futs[f][0], futs[f][1], '')
                else:
                    results[futs[f]] = t
                    cache.put(k, v, t)
        except concurrent.futures.TimeoutError:
            pass
        ex.shutdown(wait=False, cancel_futures=True)
    head = ('== Named facts (pushed by the pack hook: everything this brief names, pre-run through q; sources and trust on every item;\n'
            '   [C] = a lodged claim, "reading" = a reader model\'s word (trust marks beside it), "tool" = index facts. Not blind-safe: audits get none.)\n')
    used = len(head.encode('utf-8'))
    parts, cut = [], []
    for kind, key, cnt in ents:
        t = results.get((kind, key))
        if t == '':
            continue                                  # unknown: skipped
        if t is None:
            cut.append((kind, key, 'not done in %ds' % deadline))
            continue
        t = _cut(t, PER_KIND_CAP.get(kind, 2000)) if len(t) > PER_KIND_CAP.get(kind, 2000) else t
        if t.startswith('-- vtable'):
            kind = 'vtable'
        n = len(t.encode('utf-8')) + 1
        if used + n > byte_cap - 600:
            cut.append((kind, key, 'over the %d B cap' % byte_cap))
            continue
        parts.append(t)
        used += n
    if not parts:
        return ''
    foot = []
    if cut or rest:
        foot.append('== Cut from the named facts (the call that gets each):')
        for kind, key, why in cut:
            foot.append('   %s %s (%s): %s' % (kind, key, why, call_for(kind, key)))
        for a, b in rest:
            foot.append('   units %d..%d (range not expanded): py tools\\q\\q.py unitfacts N' % (a, b))
    return head + '\n'.join(parts) + '\n' + '\n'.join(foot) + ('\n' if foot else '')
