r"""q drops: the DROP-SITE INDEX (S112 DROPS): every place OUR renderer refuses, drops or leaves unread something the game asked to draw, joined with the
game functions that reach it and the counter that counts it.

    py tools\q\q.py drops [WORDS ...] [--log RUN_LOG] [--rebuild] [--limit N] [--json]
    py -I tools\q\qdrops.py --selftest [--plant no_comment]

WHY: S112 ERFRONT: the Extreme Rules front-row fans were invisible because ReadSingles (crowd_latch_reader.h) filed one world branch under "not replicated"
and LatchFeedLocked (crowd_contrib.cpp) refused every such single; nothing in the library joined "ours refuses world_kind 3" with "the game draws those fans
through sub_8276E7B0". `q fact` now finds those sites (kind `drop`), by the symptom's words.

WHAT IS A SITE (general rules, no per-file list; scanned: src\renderer*, src\scene*, src\assets, and src\crowd_* / scene_* / render* headers; test files left out):
  report   a call of a refusal / report helper: MarkUnread(, NoteDropped(, Report*Rows(, *Refusal*(, Refus*(, a [rdr][PROBLEM] / draw_shortfall line
  counter  an increment (++X, X++, X +=) of a name that says unread / refus / drop / skip / mismatch / unsupported / hole / overbound / shortfall
  comment  a comment that says not replicated / not supported / unsupported / not ported / not handled / not modelled (always), or dropped / refused /
           skipped / not drawn (only with a return / continue / break / goto on the line, or within 3 code lines under a comment line)
Per site: file, enclosing function, the condition line, the game addresses its function's comments cite (nearest first, max 6), the counter / enum label,
and the census text that prints it (the string literal that holds the counter's name, or the label of a name array).
JOIN (mechanical): an address -> the game function that holds it (units.s1.db) -> its db name (db\*.json), its unit, the unit's RENDER100 / system
(read.s2.db system_unit) and best reading purpose (qreadbest.best_row). The indexes of the main checkout (qnames.IDX) are read; none is needed to scan.
STORE: out\harness\index\drops.s1.json, rebuilt by a stat walk when any scanned source (or this file) changed; q fact reads it as kind `drop`.
"""
import bisect
import json
import os
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
VERSION = 1
SCAN_DIRS = re.compile(r'^(renderer\w*|scene\w*|assets)$')
SCAN_TOP = re.compile(r'^(crowd|scene|render|draw)\w*\.(h|cpp|inc)$')
SKIP_NAME = re.compile(r'(selftest|_test|test_|_check_main|_unit)\.', re.I)
EXTS = ('.h', '.cpp', '.inc')
MAX_BYTES = 250_000


class DropsError(Exception):
    pass


def use_root(root):
    global ROOT
    ROOT = os.path.abspath(root)


def index_path():
    return os.path.join(ROOT, 'out', 'harness', 'index', 'drops.s1.json')


def idx_dir():
    try:
        import qnames
        return qnames.IDX
    except Exception:   # noqa: BLE001
        return os.path.join(ROOT, 'out', 'harness', 'index')


def source_files(root=None):
    root = root or ROOT
    src = os.path.join(root, 'src')
    out = []
    for dp, dns, fns in os.walk(src):
        rel = os.path.relpath(dp, src)
        top = rel.split(os.sep)[0]
        if rel == '.':
            ok = lambda f: bool(SCAN_TOP.match(f))   # noqa: E731
        elif SCAN_DIRS.match(top):
            ok = lambda f: True   # noqa: E731
        else:
            dns[:] = []
            continue
        for f in sorted(fns):
            if f.endswith(EXTS) and ok(f) and not SKIP_NAME.search(f):
                p = os.path.join(dp, f)
                try:
                    if os.path.getsize(p) <= MAX_BYTES:   # a bigger file is generated data (shader bytes, tables), never logic
                        out.append(p)
                except OSError:
                    pass
    return sorted(out)


def signature(files):
    import hashlib
    import qcodestamp   # the builder's own code, by content (tools\lint\qcache_lint.py: a stat of this file missed a same-size edit / another worktree's copy)
    h = hashlib.sha1((str(VERSION) + qcodestamp.stamp('qdrops.py')).encode())
    import qcontent     # S115 QTAIL: each file's bytes, not its mtime (a fresh worktree has a new mtime on every file)
    for p in files:
        s = qcontent.stamp(p)
        if s is None:
            continue
        h.update(f'{os.path.relpath(p, ROOT)}|{s}\n'.encode('utf-8', 'replace'))
    return h.hexdigest()


# ---------------------------------------------------------------- the scan
ADDR_RE = re.compile(r'(?<![0-9A-Za-z])(?:sub_|0x)?(8[23][0-9A-Fa-f]{6})(?![0-9A-Za-z])')
CHAR_RE = re.compile(r"'(?:\\[^']*|[^'\\])'")
KEYW = {'if', 'for', 'while', 'switch', 'catch', 'return', 'sizeof', 'else', 'do', 'defined', 'static_assert', 'decltype'}
FN_RE = re.compile(r'([~A-Za-z_][\w:~]*)\s*\(')
HELPER_RE = re.compile(r'\b(MarkUnread|NoteDropped|ReportShortfall\w*|DrawShortfall\w*|ReportUploadRefusal|Report\w*Rows|ReportRefused|\w*Refusal\w*|Refus\w+)\s*\(')
DEF_START = re.compile(r'^\s*(inline|static|void|bool|template|constexpr|virtual|explicit|struct|class|enum|using|typedef|extern)\b')
COUNTER_NAME = re.compile(r'unread|refus|drop|skip|mismatch|unsupported|(?<![A-Za-z])holes?(?![a-z])|over_?bound|shortfall|not_?drawn', re.I)
INC_RE = re.compile(r'(?:\+\+\s*(?:[\w>.\-\[\]]*?[.>])?(\w+)(?:\[[^\]]*\])?)|(?:(\w+)(?:\[[^\]]*\])?\s*(?:\+\+|\+=))')
STRONG_RE = re.compile(r'not\s+replicated|not\s+supported|unsupported|not\s+ported|not\s+handled|not\s+modell?ed', re.I)
WEAK_RE = re.compile(r'\bdropped\b|\brefus(?:ed|es|al)\b|\bskipped\b|\bnot\s+drawn\b|\bnever\s+drawn\b', re.I)
EARLY_RE = re.compile(r'\b(return|continue|break|goto)\b')
COND_RE = re.compile(r'\b(if|else|case|for|while|switch)\b|\?')
K_ARG = re.compile(r'\b(k[A-Z]\w*)')
RULES = ('report', 'counter', 'comment', 'substitute')
# S112 TRONTEST (the black mini-tron screens: `IdleDraw::Black` then `++idle_black`): our renderer draws a SUBSTITUTE (black, a stand-in, a
# placeholder, a fallback) where the game draws its data; S108 ALM listed "drops, caps or substitutes" and the index had only drops
SUBST_NAME = re.compile(r'black|placeholder|stand_?in|fallback|substitut', re.I)
SUBST_ENUM = re.compile(r'::(Black|Placeholder|StandIn|Fallback|Substitute)\b')
TRIGGER_WORDS = ('unread', 'refus', 'notedropped', 'rows(', 'problem', 'shortfall', 'drop', 'skip', 'mismatch', 'unsupported', 'hole', 'bound',
                 'not replicated', 'not supported', 'not ported', 'not handled', 'not modell', 'not model', 'not drawn', 'never drawn',
                 'black', 'placeholder', 'stand', 'fallback', 'substitut')   # a file with none of them holds no site


def tokenize_line(line, in_block):
    if not in_block and '"' not in line and "'" not in line and '/' not in line:
        return line, [], '', False
    code, strs, com = [], [], []
    i, n = 0, len(line)
    while i < n:
        if in_block:
            j = line.find('*/', i)
            if j < 0:
                com.append(line[i:])
                break
            com.append(line[i:j])
            i, in_block = j + 2, False
            continue
        c = line[i]
        if c == '"':
            j = i + 1
            while j < n and line[j] != '"':
                j += 2 if line[j] == '\\' else 1
            strs.append(line[i + 1:j])
            code.append('""')
            i = j + 1
            continue
        if c == "'":
            m = CHAR_RE.match(line, i)
            if m:
                code.append("' '")
                i = m.end()
                continue
        if c == '/' and line.startswith('//', i):
            com.append(line[i + 2:])
            break
        if c == '/' and line.startswith('/*', i):
            in_block = True
            i += 2
            continue
        code.append(c)
        i += 1
    return ''.join(code), strs, ' '.join(com).strip(), in_block


class FileScan:
    """one file: per line (1-based index) the code (strings blanked), its string literals, its comment, the enclosing function"""
    def __init__(self, path, rel, text):
        self.rel = rel
        self.raw = text.splitlines()
        n = len(self.raw)
        self.code, self.strs, self.com = [''] * (n + 1), [[] for _ in range(n + 1)], [''] * (n + 1)
        self.fn = [None] * (n + 1)
        self.funcs = []
        in_block = in_pp = False
        stack, pending = [], ''
        for ln in range(1, n + 1):
            code, strs, com, in_block = tokenize_line(self.raw[ln - 1], in_block)
            self.code[ln], self.strs[ln], self.com[ln] = code, strs, com
            pp = in_pp or code.lstrip().startswith('#')
            in_pp = pp and self.raw[ln - 1].rstrip().endswith('\\')
            cur = next((e for e in stack if e['kind'] == 'func'), None)
            if cur:
                self.fn[ln] = cur
            if pp:
                continue
            for ch in code:
                if ch == '{':
                    stack.append(self._open(stack, pending, ln))
                    if stack[-1]['kind'] == 'func':
                        self.funcs.append(stack[-1])
                    if self.fn[ln] is None:
                        self.fn[ln] = next((e for e in stack if e['kind'] == 'func'), None)
                    pending = ''
                elif ch == '}':
                    if self.fn[ln] is None:
                        self.fn[ln] = next((e for e in stack if e['kind'] == 'func'), None)
                    if stack:
                        e = stack.pop()
                        if e['kind'] == 'func':
                            e['end'] = ln
                    pending = ''
                elif ch == ';':
                    pending = ''
                else:
                    pending += ch
            pending += ' '
        for e in self.funcs:
            e.setdefault('end', n)
        self.strline = [i for i in range(1, n + 1) if self.strs[i]]

    @staticmethod
    def _open(stack, header, ln):
        h = header.strip()
        if any(e['kind'] == 'func' for e in stack):
            return {'kind': 'inner', 'start': ln}
        if re.match(r'(namespace\b|extern\b)', h) or re.search(r'\bnamespace\b', h):
            return {'kind': 'ns', 'start': ln}
        m = re.search(r'\b(?:class|struct|union)\s+(\w+)[^()]*$', h)
        if m:
            return {'kind': 'cls', 'name': m.group(1), 'start': ln}
        if '(' in h and not re.match(r'enum\b', h):
            for fm in FN_RE.finditer(h):
                nm = fm.group(1)
                if nm not in KEYW:
                    cls = next((e['name'] for e in reversed(stack) if e['kind'] == 'cls'), None)
                    if cls and '::' not in nm:
                        nm = cls + '::' + nm
                    return {'kind': 'func', 'name': nm, 'start': ln}
        return {'kind': 'other', 'start': ln}

    def fname(self, ln):
        e = self.fn[ln]
        return e['name'] if e else '(file scope)'


def addrs_in(text):
    out = []
    for m in ADDR_RE.finditer(text):
        a = int(m.group(1), 16)
        if a not in out:
            out.append(a)
    return out


def snake(name):
    s = re.sub(r'(?<=[a-z0-9])(?=[A-Z])', '_', name)
    return s.lower()


def scan_sites(root=None, rules=RULES):
    """-> (sites, files_scanned, scans). A site is one source line; its rules/kinds merge."""
    root = root or ROOT
    scans = {}
    _CENSUS_CACHE.clear()
    del _SKIPPED[:]
    for p in source_files(root):
        rel = os.path.relpath(p, root).replace(os.sep, '/')
        try:
            with open(p, encoding='utf-8', errors='replace') as f:
                text = f.read()
            low = text.lower()
            if not any(w in low for w in TRIGGER_WORDS):   # a file that names none of the rules' words holds no site; kept as text for a census lookup
                _SKIPPED.append((rel, text))
                continue
            scans[rel] = FileScan(p, rel, text)
        except OSError:
            continue
    sites = []
    for rel, fs in scans.items():
        n = len(fs.raw)
        for ln in range(1, n + 1):
            code, com, strs = fs.code[ln], fs.com[ln], fs.strs[ln]
            kinds, counter, label = [], None, None
            if code.lstrip().startswith('#'):
                continue
            if 'report' in rules:
                for m in HELPER_RE.finditer(code):
                    if DEF_START.match(code) and m.start() == code.find(m.group(0)) and not code.lstrip().startswith(('return', 'else')):
                        continue
                    kinds.append('report:' + m.group(1))
                    k = K_ARG.search(code[m.end():])
                    if k and not label:
                        label = k.group(1)
                if any('[rdr][PROBLEM]' in s or s.startswith('draw_shortfall') for s in strs):
                    kinds.append('report:problem_line')
            if 'counter' in rules:
                for m in INC_RE.finditer(code):
                    nm = m.group(1) or m.group(2)
                    if nm and COUNTER_NAME.search(nm):
                        kinds.append('counter:' + nm)
                        counter = counter or nm
            if 'substitute' in rules:   # S112 TRONTEST: a counter or a decision that says we draw a substitute
                for m in INC_RE.finditer(code):
                    nm = m.group(1) or m.group(2)
                    if nm and SUBST_NAME.search(nm):
                        kinds.append('substitute:' + nm)
                        counter = counter or nm
                for m in SUBST_ENUM.finditer(code):
                    if COND_RE.search(code) or '==' in code or '!=' in code:
                        kinds.append('substitute:' + m.group(1).lower())
            if 'comment' in rules and com:
                if STRONG_RE.search(com):
                    kinds.append('comment:' + STRONG_RE.search(com).group(0).lower())
                elif WEAK_RE.search(com) and fs.fn[ln] is not None:   # (a weak word in a file-scope doc comment is prose, not a decision)
                    ok = bool(EARLY_RE.search(code))
                    if not ok and not code.strip():
                        nxt = [fs.code[j] for j in range(ln + 1, min(n, ln + 6) + 1) if fs.code[j].strip()][:3]
                        ok = any(EARLY_RE.search(c) or '++' in c for c in nxt)
                    if ok:
                        kinds.append('comment:' + WEAK_RE.search(com).group(0).lower())
            if not kinds:
                continue
            if label and not counter:
                counter = label
            sites.append({'file': rel, 'line': ln, 'fn': fs.fname(ln), 'kinds': sorted(set(kinds)), 'counter': counter, 'label': label,
                          'code': (fs.raw[ln - 1].strip())[:240]})
    for s in sites:
        _complete(s, scans)
    return sites, len(scans), scans


def _complete(s, scans):
    fs = scans[s['file']]
    ln = s['line']
    # the condition line
    cond_line = ln
    if fs.code[ln].strip() and not COND_RE.search(fs.code[ln]):
        for j in range(ln - 1, max(ln - 7, 0), -1):
            if re.search(r'\b(if|else|case|for|while)\b', fs.code[j]):
                cond_line = j
                break
    s['cond_line'], s['cond'] = cond_line, fs.raw[cond_line - 1].strip()[:200]
    # the game addresses the function's comments (and this line) cite, nearest first
    e = fs.fn[ln]
    lo, hi = (e['start'], e['end']) if e else (max(1, ln - 8), ln + 8)
    cands = []
    for j in range(lo, min(hi, len(fs.raw)) + 1):
        text = fs.com[j] if j != ln else (fs.com[j] + ' ' + fs.raw[j - 1])
        for a in addrs_in(text):
            cands.append((abs(j - ln), j, a))
    cands.sort()
    seen, cited = set(), []
    for d, j, a in cands:
        if a not in seen:
            seen.add(a)
            cited.append({'addr': a, 'at': j})
        if len(cited) >= 6:
            break
    s['cited'] = cited
    # the census: the string literal that holds the counter / the label's name array
    s['census'] = census_for(s, scans)


def census_for(s, scans):
    name, label = s.get('counter'), s.get('label')
    key = (name, label, s['file'] if name and not label else '')
    cache = _CENSUS_CACHE.setdefault(id(scans), {})
    if key not in cache:
        cache[key] = _census_for(s, scans, name, label)
    return cache[key]


_CENSUS_CACHE = {}
_SKIPPED = []


def _census_for(s, scans, name, label):
    if not name:
        if any(k.startswith('report:') for k in s['kinds']):
            return {'text': '[rdr][PROBLEM] draw_shortfall: <kind>: <object>: asked A, given G (renderer/problem.cpp: ProblemCounts draw_shortfall)', 'anchor': 'draw_shortfall', 'key': 'draw_shortfall'}
        return None
    order = [s['file']] + [r for r in scans if r != s['file']]
    if label:
        lab = snake(re.sub(r'^k[A-Z]?[a-z]*', '', label) or label)
        for r in order:
            fs = scans[r]
            for ln in fs.strline:
                if any(x.lower() == lab for x in fs.strs[ln]):
                    near = []
                    for j in range(max(1, ln - 4), min(len(fs.raw), ln + 4) + 1):
                        near += [x.strip() for x in fs.strs[j] if len(x.strip()) > 3 and x.lower() != lab and re.search(r'[A-Za-z]{4}', x) and re.search(r'[^\w]', x.strip())]
                    anchor = re.sub(r'\W+', ' ', near[0]).strip().split(' ')[0] if near else ''
                    return {'text': f'{fs.rel}:{fs.fname(ln)}: label "{lab}"' + (f' in {near[0]!r}' if near else ''), 'anchor': anchor, 'key': lab}
        return None
    for r in order:
        fs = scans[r]
        for ln in fs.strline:
            for x in fs.strs[ln]:
                if name in x:
                    return {'text': f'{fs.rel}:{fs.fname(ln)}: "{x.strip()[:120]}"', 'anchor': '', 'key': name}
    rx = re.compile(r'(?<![\w])' + re.escape(name) + r'(?![\w])')
    for r in order:   # the census names it by a label: `", world_unread " + std::to_string(l.singles_world_unread)` (the last string literal before the name on a line)
        fs = scans[r]
        for ln in fs.strline:
            m = rx.search(fs.raw[ln - 1])
            if m and not re.search(r'(\+\+|\+=)', fs.code[ln]):
                lits = re.findall(r'"((?:\\.|[^"\\])*)"', fs.raw[ln - 1][:m.start()])
                if lits and re.search(r'[A-Za-z]{3}', lits[-1]):
                    lab = lits[-1].strip(' ,:=[]()')
                    return {'text': f'{fs.rel}:{fs.fname(ln)}: printed as "{lits[-1].strip()}" {name}', 'anchor': '', 'key': lab or name}
    for rel, text in _SKIPPED:   # a file with no rule word of its own that prints the counter
        i = text.find(name)
        if i >= 0:
            ln = text.count('\n', 0, i) + 1
            return {'text': f'{rel}:{ln}: "{text[text.rfind(chr(10), 0, i) + 1:text.find(chr(10), i)].strip()[:120]}"', 'anchor': '', 'key': name}
    return None


# ---------------------------------------------------------------- the join
class Join:
    def __init__(self):
        self.ok = False
        self.funcs, self.unit_of, self.names, self.systems = [], {}, {}, {}
        self.rc = None
        self.cache = {}
        d = idx_dir()
        try:
            u = sqlite3.connect('file:%s?mode=ro' % os.path.join(d, 'units.s1.db'), uri=True)
            self.unit_of = {f: uid for f, uid in u.execute('select func, unit_id from units')}
            u.close()
            self.funcs = sorted(self.unit_of)
            import qreadbest
            self.qrb = qreadbest
            self.rc = sqlite3.connect('file:%s?mode=ro' % os.path.join(d, 'read.s2.db'), uri=True)
            self.rc.row_factory = sqlite3.Row
            self.ok = True
        except (sqlite3.Error, OSError, ImportError):
            pass
        self._load_names()

    def _load_names(self):
        import glob
        for p in glob.glob(os.path.join(ROOT, 'db', '*.json')):
            try:
                with open(p, encoding='utf-8-sig') as f:
                    d = json.load(f)
            except (OSError, ValueError):
                continue
            ents = d if isinstance(d, list) else (d.get('functions', []) if isinstance(d, dict) else [])
            base = os.path.basename(p)
            for e in ents:
                if isinstance(e, dict) and e.get('address') and e.get('name'):
                    try:
                        a = int(str(e['address']), 16)
                    except ValueError:
                        continue
                    rank = (base != 'bulk_sonnet.json', {'high': 3, 'medium': 2, 'low': 1}.get(e.get('confidence'), 0))
                    if a not in self.names or rank > self.names[a][0]:
                        self.names[a] = (rank, e['name'], e.get('system') or '')

    def holder(self, addr):
        """the function start holding addr (addr itself when it is one)"""
        if addr in self.unit_of or not self.funcs:
            return addr
        i = bisect.bisect_right(self.funcs, addr) - 1
        if i >= 0 and addr - self.funcs[i] < 0x3000:
            return self.funcs[i]
        return addr

    def info(self, addr):
        if addr in self.cache:
            return self.cache[addr]
        h = self.holder(addr)
        r = {'addr': '0x%08X' % addr, 'func': '0x%08X' % h, 'inside': h != addr, 'name': (self.names.get(h) or (0, None, ''))[1],
             'unit': None, 'system': '', 'systems': [], 'purpose': ''}
        nm = self.names.get(h)
        if nm:
            r['system'] = nm[2]
        uid = self.unit_of.get(h)
        if uid is not None and self.rc is not None:
            r['unit'] = uid
            try:
                b = self.qrb.best_row(self.rc, uid)
                if b:
                    r['purpose'] = (b.get('purpose') or '')[:160]
                    r['system'] = b.get('system') or r['system']
                r['systems'] = sorted(x[0] for x in self.rc.execute('select system from system_unit where unit_id = ?', (uid,)))
            except sqlite3.Error:
                pass
        self.cache[addr] = r
        return r


try:      # S112 QTIMELOG: a rebuild is noted in the call log (tools/q/qcalllog.py)
    from qcalllog import timed as _timed
except ImportError:
    def _timed(_name):
        return lambda f: f


@_timed('drop-site index')
def build(root=None):
    t0 = time.time()
    sites, nfiles, _ = scan_sites(root)
    t1 = time.time()
    j = Join()
    for s in sites:
        s['games'] = [dict(j.info(c['addr']), cited_at=c['at'], cited=('0x%08X' % c['addr'])) for c in s['cited']]
        del s['cited']
    files = source_files(root)
    data = {'version': VERSION, 'sig': signature(files), 'built': time.strftime('%Y-%m-%d %H:%M:%S'), 'files_scanned': nfiles,
            'join': j.ok, 'scan_s': round(t1 - t0, 2), 'join_s': round(time.time() - t1, 2), 'sites': sites}
    p = index_path()
    os.makedirs(os.path.dirname(p), exist_ok=True)
    tmp = '%s.%d.tmp' % (p, os.getpid())
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(data, f, indent=0)
    os.replace(tmp, p)
    return data


def ensure(force=False):
    """the store, rebuilt when any scanned source (or this file) changed (a stat walk). -> (data, rebuilt_seconds or None)"""
    p = index_path()
    sig = signature(source_files())
    if not force:
        import qcontent     # S115 QTAIL: a worktree without the store starts from main's copy (kept when the signature matches)
        qcontent.seed(ROOT, p)
    if not force and os.path.exists(p):
        try:
            with open(p, encoding='utf-8') as f:
                d = json.load(f)
            if d.get('sig') == sig:
                return d, None
        except (OSError, ValueError):
            pass
    t = time.time()
    return build(), time.time() - t


# ---------------------------------------------------------------- q fact
def site_text(s):
    return ' '.join([s['file'], s['fn'], s['cond'], s['code'], ' '.join(s['kinds']), str(s.get('counter') or '')] +
                    [g.get('name') or '' for g in s['games']] + [g.get('purpose') or '' for g in s['games']] + [g.get('system') or '' for g in s['games']]).lower()


def fact_chunks(path):
    """q fact kind `drop`: [(heading, line, [lines])], one per site"""
    try:
        with open(path, encoding='utf-8') as f:
            d = json.load(f)
    except (OSError, ValueError) as e:
        print(f'q fact: WARNING cannot read {path} ({e}): left out of the index', file=sys.stderr)
        return []
    out = []
    for s in d.get('sites', []):
        body = [f'{s["file"]} {s["fn"]}: our renderer refuses / drops / leaves unread (not drawn) something the game asked to draw [{", ".join(s["kinds"])}]',
                f'condition (line {s["cond_line"]}): {s["cond"]}']
        if s['code'] != s['cond']:
            body.append(f'site (line {s["line"]}): {s["code"]}')
        for g in s['games']:
            sysn = ', '.join(x for x in ([g['system']] if g.get('system') else []) + [y for y in g.get('systems', []) if y != g.get('system')])
            body.append(f'game {g["cited"]}' + (f' inside sub_{g["func"][2:]}' if g.get('inside') else '') + f' {g.get("name") or "(no db name)"}'
                        + (f' [unit {g["unit"]}, {sysn}]' if g.get('unit') is not None else (f' [{sysn}]' if sysn else '')) + (f': {g["purpose"]}' if g.get('purpose') else ''))
        c = s.get('census')
        body.append(f'counter: {s.get("counter") or "none"}; census: {c["text"] if c else "no census print found"}')
        out.append((f'drop site {s["file"]} {s["fn"]}', s['line'], body))
    return out


# ---------------------------------------------------------------- the verb
def _print_site(s, full=True):
    print(f'{s["file"]}:{s["line"]}  {s["fn"]}  [{", ".join(s["kinds"])}]')
    print(f'    cond {s["cond_line"]}: {s["cond"]}')
    if s['code'] != s['cond']:
        print(f'    code: {s["code"]}')
    for g in s['games']:
        sysn = ','.join(g.get('systems') or ([g['system']] if g.get('system') else []))
        print(f'    game {g["cited"]}' + (f' (in {g["func"]})' if g.get('inside') else '') + f' {g.get("name") or "-"}' + (f' unit {g["unit"]} {sysn}' if g.get('unit') is not None else '')
              + (f': {g["purpose"][:110]}' if g.get('purpose') else ''))
    c = s.get('census')
    print(f'    counter {s.get("counter") or "-"}; census {c["text"] if c else "none found"}')


def _log_scan(sites, path):
    lines = []
    try:
        with open(path, encoding='utf-8', errors='replace') as f:
            lines = f.read().splitlines()
    except OSError as e:
        raise DropsError(f'cannot read {path}: {e}')
    groups = {}
    for s in sites:
        c = s.get('census')
        if c and c.get('key'):
            groups.setdefault((c['key'], c.get('anchor', '')), []).append(s)
    nonzero = []
    for (key, anchor), ss in groups.items():
        if key == 'draw_shortfall' or not (COUNTER_NAME.search(key) or anchor):   # (a printed label like "off" says nothing of a drop: only drop-worded names, or an enum label under its census anchor)
            continue
        rx = re.compile(r'(?<![\w])' + re.escape(key.replace('_', '_')) + r'\s*[=:]?\s*(\d+)')
        best, line_of = 0, ''
        for ln in lines:
            if key in ln and (not anchor or anchor in ln):
                for m in rx.finditer(ln):
                    v = int(m.group(1))
                    if v > best:
                        best, line_of = v, ln
        if best:
            nonzero.append((key, anchor, best, ss, line_of))
    kinds = {}
    total = 0
    for ln in lines:
        m = re.search(r'\[rdr\]\[PROBLEM\] draw_shortfall: ([^:]+): ([^:]*)', ln)
        if m:
            kinds[m.group(1)] = kinds.get(m.group(1), 0) + 1
        m = re.search(r'ProblemCounts draw_shortfall (\d+)', ln)
        if m:
            total = max(total, int(m.group(1)))
    return nonzero, kinds, total


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(prog='q drops', description=__doc__.split('\n')[0])
    ap.add_argument('words', nargs='*')
    ap.add_argument('--log', metavar='RUN_LOG')
    ap.add_argument('--rebuild', action='store_true')
    ap.add_argument('--limit', type=int, default=25)
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--any', action='store_true', help='rank sites by how many of the words they carry (a free-text symptom), not all words')
    ap.add_argument('--no-rebuild', action='store_true', help='answer from the existing index (q brief: the pack stays under 2 s); say when it is stale')
    a = ap.parse_args(argv)
    if a.no_rebuild and os.path.exists(index_path()):
        with open(index_path(), encoding='utf-8') as f:
            d = json.load(f)
        if d.get('sig') != signature(source_files()):
            print(f'(drop-site index from {d.get("built", "?")}: our source changed since; `q drops --rebuild` refreshes it)')
    else:
        d, took = ensure(a.rebuild)
        if took is not None:
            print(f'(drop-site index rebuilt in {took:.1f} s)')
    sites = d['sites']
    if a.words and a.any:      # S112 (Jarrod: q drops in the probe pack for "not drawn" symptoms): the sites sharing the most symptom words first
        import qrank        # S112 GATETEST: rank by word rarity (tools\q\qrank.py); a site citing a game function breaks ties up
        sites = qrank.rank(sites, a.words, site_text, bonus=lambda s, t: (0.01 if s.get('games') else 0.0))
    elif a.words:
        ws = [w.lower() for w in a.words]
        sites = [s for s in sites if all(w in site_text(s) for w in ws)]
    if a.log:
        nonzero, kinds, total = _log_scan(sites, a.log)
        print(f'{a.log}: {len(nonzero)} drop counters non-zero (of {len(d["sites"])} sites known)')
        for key, anchor, v, ss, line_of in sorted(nonzero, key=lambda t: -t[2]):
            print(f'  {key} = {v}' + (f' (in the "{anchor}" census)' if anchor else '') + f'   {len(ss)} site(s):')
            for s in ss[:4]:
                print(f'      {s["file"]}:{s["line"]} {s["fn"]}: {s["cond"][:100]}')
                for g in s['games'][:2]:
                    print(f'          game {g["cited"]} {g.get("name") or "-"}' + (f' [{g["system"]}]' if g.get('system') else ''))
        if total or kinds:
            print(f'  draw_shortfall: {total} counted; named kinds: ' + ', '.join(f'{k} x{n}' for k, n in sorted(kinds.items(), key=lambda t: -t[1])[:12]) + '   (sites: q drops draw_shortfall)')
        return 0
    if a.json:
        print(json.dumps(sites[:a.limit], indent=1))
        return 0
    for s in sites[:a.limit]:
        _print_site(s)
    if not sites:
        print('no drop site matches: ' + ' '.join(a.words))
        return 1
    if len(sites) > a.limit:
        print(f'showing {a.limit} of {len(sites)} sites; all: q drops {" ".join(a.words)} --limit {len(sites)}')
    return 0


# ---------------------------------------------------------------- selftest
def selftest(plant=None):
    rules = tuple(r for r in RULES if r != plant.replace('no_', '')) if plant else RULES
    fails = []
    # fixture: the two ERFRONT shapes, so the check does not depend on the current state of main's code
    import tempfile
    with tempfile.TemporaryDirectory() as td:
        os.makedirs(os.path.join(td, 'src', 'scene_live'))
        with open(os.path.join(td, 'src', 'scene_live', 'x_reader.h'), 'w') as f:
            f.write('struct R {\n  void ReadSingles(int& out) {\n    // 0x8276E7E4 not drawn\n    if (a >= 128u) w = 3;   // sub_82C334A8: not replicated\n'
                    '    if (w == 3) { MarkUnread(out, kUrWorld3); return; }\n  }\n};\n')
        with open(os.path.join(td, 'src', 'scene_live', 'x_contrib.cpp'), 'w') as f:
            f.write('void C::Latch() {\n  for (auto& s : v) {\n    lstats_.singles_world_unread += (s.hidden == 0 && s.world_kind == 3);\n  }\n}\n'
                    'std::string C::Census() { return " singles_world_unread " + x; }\n')
        sites, _, _ = scan_sites(td, rules)
        cm = [s for s in sites if 'not replicated' in s['code'] and 'sub_82C334A8' in s['code'] and s['fn'].endswith('ReadSingles')]
        if not cm:
            fails.append('fixture: the "not replicated" comment site in ReadSingles is missing')
        elif not any(c['addr'] == 0x82C334A8 for c in cm[0]['cited']):
            fails.append('fixture: the comment site does not cite sub_82C334A8')
        rf = [s for s in sites if s['fn'].endswith('ReadSingles') and any(k == 'report:MarkUnread' for k in s['kinds'])]
        if not rf or rf[0]['label'] != 'kUrWorld3' or not any(c['addr'] == 0x82C334A8 for c in rf[0]['cited']):
            fails.append('fixture: the MarkUnread(kUrWorld3) site is missing or does not cite sub_82C334A8')
        ct = [s for s in sites if s['fn'].endswith('Latch') and s['counter'] == 'singles_world_unread']
        if not ct:
            fails.append('fixture: the singles_world_unread refusal in Latch is missing')
        elif not ct[0].get('census'):
            fails.append('fixture: the counter has no census text')
    # live: main's code, while it still holds the two refusals (the ERFRONT fix removes them: then this part is skipped, not failed)
    sites, _, scans = scan_sites(ROOT, rules)
    lr = scans.get('src/scene_live/crowd_latch_reader.h')
    if lr and any('sub_82C334A8: not replicated' in x for x in lr.raw):
        hit = [s for s in sites if s['file'].endswith('crowd_latch_reader.h') and s['fn'].endswith('ReadSingles') and 'not replicated' in s['code']
               and any(c['addr'] == 0x82C334A8 for c in s['cited'])]
        if not hit:
            fails.append('live: crowd_latch_reader.h ReadSingles "not replicated" site (citing sub_82C334A8) not found')
    cc = scans.get('src/scene_live/crowd_contrib.cpp')
    if cc and any('singles_world_unread +=' in x for x in cc.raw):
        hit = [s for s in sites if s['file'].endswith('crowd_contrib.cpp') and s['fn'].endswith('LatchFeedLocked') and s['counter'] == 'singles_world_unread'
               or s['file'].endswith('crowd_contrib.cpp') and s['fn'].endswith('LatchFeedLocked') and 'world_kind != 3' in s['code']]
        if not hit:
            fails.append('live: crowd_contrib.cpp LatchFeedLocked world_kind refusal not found')
    for f in fails:
        print('FAIL ' + f)
    print('qdrops selftest: ' + ('FAILED %d' % len(fails) if fails else 'ok') + (f' (planted: {plant})' if plant else ''))
    return 1 if fails else 0


if __name__ == '__main__':
    for _s in (sys.stdout, sys.stderr):
        try:
            _s.reconfigure(errors='replace')
        except (AttributeError, ValueError):
            pass
    if '--selftest' in sys.argv:
        pl = sys.argv[sys.argv.index('--plant') + 1] if '--plant' in sys.argv else None
        sys.exit(selftest(pl))
    try:
        sys.exit(main(sys.argv[1:]))
    except DropsError as e:
        print(f'q drops: {e}', file=sys.stderr)
        sys.exit(2)
