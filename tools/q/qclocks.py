r"""q clocks: the CLOCK-SITE INDEX (S112 SHAPE-TIMING, docs\research\s112\SHAPE_TIMING.md): every place OUR scene code picks which frame's data a record
carries, or derives time itself, joined with the game functions its comments cite and the db\seams topics whose rows cite its file. 0 game runs.

    py tools\q\q.py clocks [WORDS ...] [--kind own|pick|stamp|lint] [--rebuild] [--no-rebuild] [--limit N] [--json]
    py tools\q\q.py clocks --scan-file PATH --as REL     one file (a `git show REV:FILE` copy) scanned as if it sat at REL; nothing stored
    py -I tools\q\qclocks.py --selftest

WHY: S111 CUTSTUTTER: record r drew latch r's camera over latch r - 1's palettes (one shifted frame at every cut). Our code says which period each record input
carries in one vocabulary (latch_period.h OfPalette::Pick and wrestler_contrib.h PickLimit = latch r - 1; inputs_core.h HookFrameOfRecord / kHookToRecord /
kPaletteLead = the hook-clock stamp), and a latch read that goes through none of it is the record's own latch r. Nothing listed those sites: the render-clock lint
lists private clocks (W / F / A / T / S findings) but not the period a value is picked from. `q fact` finds these rows as kind `clock`, by the symptom's words.

ROWS (general rules, no per-file list):
  pick    a line that picks a value through a period: `<name>period_.Pick(` / `<name>period_->Pick(` (latch_period.h OfPalette) or `PickLimit(`: record r takes latch r - 1's value
  stamp   a line that uses the hook-clock conversion: `HookFrameOfRecord(`, `kHookToRecord`, `kPaletteLead`, `period::kLead`: a stamp / tag, record r = hook r - 1
  own     in a latch function (name Latch* / Take* / OnLatch* / *AtLatch*) of a file that names a period rule, a `Read*(` call when the function picks
          nothing through a period (no pick line in its body): the value is read at the record's own latch r [L rule: the read may be a stamp-only value].
          Not own: a read whose value a later call of the function hands on WITH the hook stamp (`submit_(.., buf_.data(), hook)`): a tagged value,
          picked later elsewhere (inputs_contrib.h LatchPalettes -> wrestler_contrib PickLimit). A decision stamp (`Capture(kInX, hook)`) tags nothing.
  lint    a tools\lint\render_clock_lint.py site that is not perf (marked ctl / lookup / present / dev / game, or unmarked): a private clock (W wall clock, F frame
          difference / latch / modulus / age window, A accumulator, T blend factor, S shader time)
Scanned for pick / stamp / own: src\scene_live and src\renderer_scene (test files left out); lint rows: the lint's own scope (its SRC_DIRS).
Per row: file, line, enclosing function, the code line, the game addresses the function's comments cite (nearest first, max 6, joined to db name / unit /
system / purpose by qdrops.Join), the seam topics whose ours rows cite the file.
STORE: out\harness\index\clocks.s1.json (WWE_QCLOCKS_STORE = another file). Its key (signature): VERSION, the code stamp of this file, qdrops.py and the
lint, the root, and a stat of every input a row reads (the scanned sources, db\seams\*.json, db\*.json names, the join's units.s1.db / read.s2.db).
Built by `q clocks` only when MISSING (S112 QAUDIT: an existing store is read as it stands, said stale) / `--rebuild` / qrefresh; `q fact` and `q clocks --no-rebuild` (the pack) only READ it (store_state / store_warning).
"""
import argparse
import hashlib
import json
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qdrops as D  # noqa: E402  (FileScan, addrs_in, Join, SKIP_NAME, EXTS, MAX_BYTES: one tokenizer and one game join for both indexes)

ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
VERSION = 1
SCAN_DIRS = ('src/scene_live', 'src/renderer_scene')
PICK_RE = re.compile(r'\b\w*period_\s*(?:\.|->)\s*Pick\s*\(|\bPickLimit\s*\(')
STAMP_RE = re.compile(r'\bHookFrameOfRecord\s*\(|\bkHookToRecord\b|\bkPaletteLead\b|\bperiod::kLead\b')
LATCH_FN = re.compile(r'(?:^|::)(?:Latch\w*|Take\w*|OnLatch\w*|\w+AtLatch\w*)$')
READ_RE = re.compile(r'\b(Read\w*)\s*\(')
STAMP_VAR = re.compile(r'\b(\w+)\s*=(?!=)')   # on a stamp line: the name the stamp is kept in (`const uint64_t hook = HookFrameOfRecord(frame)`)
ROOT_ID = re.compile(r'(?<![\w.>:])([A-Za-z_]\w*)\b(?!\s*(?:::|\())')   # a name's root: not a member (after . -> ::), not a namespace, not a call
CPP_WORDS = {'const', 'auto', 'return', 'if', 'else', 'for', 'while', 'switch', 'true', 'false', 'nullptr', 'static', 'void', 'bool', 'int', 'unsigned',
             'float', 'double', 'char', 'size_t', 'int8_t', 'int16_t', 'int32_t', 'int64_t', 'uint8_t', 'uint16_t', 'uint32_t', 'uint64_t', 'std', 'sizeof', 'this'}
CITE_SPAN = 15
KIND_RANK = {'own': 0, 'lint': 1, 'pick': 2, 'stamp': 3}   # equal word scores: a value read at its own latch first (the lead), the period rules after (the context)
MEANING = {
    'pick': 'record r takes the value read at latch r - 1 (the latch whose palettes it takes: latch_period.h OfPalette / PickLimit)',
    'stamp': 'a stamp in the hook clock: record r carries hook frame r - 1 (inputs_core.h HookFrameOfRecord / kHookToRecord / kPaletteLead)',
    'own': 'read at the record\'s OWN latch r and picked through no period: period r, while the palettes are period r - 1 [L rule]',
    'lint': 'a private clock of ours (tools\\lint\\render_clock_lint.py)',
}
WORDS = 'clock timing frame period latch late lag flicker stale'


class ClocksError(Exception):
    pass


def use_root(root):
    global ROOT
    ROOT = os.path.abspath(root)
    D.use_root(root)


def index_path():
    return os.environ.get('WWE_QCLOCKS_STORE') or os.path.join(ROOT, 'out', 'harness', 'index', 'clocks.s1.json')


def _lint():
    p = os.path.normpath(os.path.join(HERE, '..', 'lint'))
    if p not in sys.path:
        sys.path.insert(0, p)
    import render_clock_lint as L
    return L


def source_files(root=None):
    root = root or ROOT
    out = []
    for d in SCAN_DIRS:
        for dp, _dn, fns in os.walk(os.path.join(root, d)):
            for f in sorted(fns):
                p = os.path.join(dp, f)
                if f.endswith(D.EXTS) and not D.SKIP_NAME.search(f):
                    try:
                        if os.path.getsize(p) <= D.MAX_BYTES:
                            out.append(os.path.normpath(p))
                    except OSError:
                        pass
    L = _lint()
    out += [os.path.normpath(os.path.join(root, p)) for p, _sh in L.scan_files(root)]
    return sorted(set(out))


def key_files(root=None):
    """the inputs a row reads besides the scanned sources: the db\\seams topics (seam_index), the function names (db\\*.json) and the join's
    unit / reading stores (qdrops.Join: units.s1.db, read.s2.db)"""
    import glob
    root = root or ROOT
    out = sorted(glob.glob(os.path.join(root, 'db', 'seams', '*.json'))) + sorted(glob.glob(os.path.join(root, 'db', '*.json')))
    return [os.path.normpath(p) for p in out] + [os.path.normpath(os.path.join(D.idx_dir(), n)) for n in ('units.s1.db', 'read.s2.db')]


def signature(files, root=None):
    import qcodestamp
    root = root or ROOT
    h = hashlib.sha1((str(VERSION) + qcodestamp.stamp('qclocks.py', 'qdrops.py', '../lint/render_clock_lint.py') + '|' + os.path.normcase(os.path.abspath(root))).encode())
    for p in list(files) + key_files(root):
        try:
            st = os.stat(p)
        except OSError:
            h.update(f'{p}|absent\n'.encode('utf-8', 'replace'))
            continue
        h.update(f'{os.path.normcase(p)}|{st.st_size}|{st.st_mtime_ns}\n'.encode('utf-8', 'replace'))
    return h.hexdigest()


def _cited(fs, ln):
    e = fs.fn[ln]   # the comments near the site inside its function (a latch function runs to hundreds of lines: its far comments name other reads)
    lo, hi = (max(e['start'], ln - CITE_SPAN), min(e['end'], ln + CITE_SPAN)) if e else (max(1, ln - 8), ln + 8)
    cands = []
    for j in range(lo, min(hi, len(fs.raw)) + 1):
        text = fs.com[j] if j != ln else (fs.com[j] + ' ' + fs.raw[j - 1])
        for a in D.addrs_in(text):
            cands.append((abs(j - ln), j, a))
    seen, out = set(), []
    for _d, j, a in sorted(cands):
        if a not in seen:
            seen.add(a)
            out.append({'addr': a, 'at': j})
        if len(out) >= 6:
            break
    return out


def _call_args(code):
    """the argument text of every call on a line (balanced parentheses); `if (` / `for (` / `while (` / `switch (` / `return (` are no calls"""
    out = []
    for m in re.finditer(r'\b(\w+)\s*\(', code):
        if m.group(1) in CPP_WORDS:
            continue
        i = j = m.end()
        depth = 1
        while j < len(code) and depth:
            depth += {'(': 1, ')': -1}.get(code[j], 0)
            j += 1
        out.append(code[i:j - 1] if depth == 0 else code[i:])
    return out


def _params(code):
    m = re.search(r'\(([^()]*)\)', code)
    return {re.findall(r'\w+', p)[-1] for p in m.group(1).split(',') if re.findall(r'\w+', p)} if m else set()


def _tagged(fs, f, j, m):
    """is the value read at line j (READ_RE match m) handed on, later in f, by a call that also passes the hook stamp? (a tagged value: picked later, elsewhere)"""
    stamps = set()
    for k in range(f['start'], f['end'] + 1):
        if STAMP_RE.search(fs.code[k]):
            v = STAMP_VAR.search(fs.code[k])
            if v:
                stamps.add(v.group(1))
    if not stamps:
        return False
    code = fs.code[j]
    args = _call_args(code[m.start():])
    reader = set(ROOT_ID.findall(args[0].split(',')[0])) if args else set()
    outs = set(ROOT_ID.findall(code)) - _params(fs.code[f['start']]) - stamps - CPP_WORDS - reader - {m.group(1)}
    if not outs:
        return False
    for k in range(j + 1, f['end'] + 1):
        for a in _call_args(fs.code[k]):
            ids = set(ROOT_ID.findall(a))
            if ids & stamps and ids & outs:
                return True
    return False


def period_rows(rel, text):
    """-> the pick / stamp / own rows of one file (rel = its repo path)"""
    fs = D.FileScan(rel, rel, text)
    n = len(fs.raw)
    names_rule = any(PICK_RE.search(fs.code[i]) or STAMP_RE.search(fs.code[i]) for i in range(1, n + 1))
    rows = []
    for ln in range(1, n + 1):
        code = fs.code[ln]
        if code.lstrip().startswith('#'):
            continue
        if PICK_RE.search(code):
            rows.append(_row(fs, ln, 'pick'))
        elif STAMP_RE.search(code):
            rows.append(_row(fs, ln, 'stamp'))
    if names_rule:
        def picks(f):
            return any(PICK_RE.search(fs.code[j]) for j in range(f['start'], f['end'] + 1))

        def callers(f):   # the functions of this file whose body calls f by its short name (Latch -> Take)
            rx = re.compile(r'(?<![\w:.>])' + re.escape(f['name'].split('::')[-1]) + r'\s*\(')
            return [g for g in fs.funcs if g is not f and any(rx.search(fs.code[j]) for j in range(g['start'] + 1, g['end'] + 1))]
        for e in fs.funcs:
            if not LATCH_FN.search(e['name']):
                continue
            body = range(e['start'], e['end'] + 1)
            if picks(e) or any(picks(g) for g in callers(e)):   # picked here, or by the latch that calls it (the read moves into a Pick there)
                continue
            for j in body:
                m = READ_RE.search(fs.code[j])
                if m and not STAMP_RE.search(fs.code[j]) and not D.DEF_START.match(fs.code[j]) and not _tagged(fs, e, j, m):
                    r = _row(fs, j, 'own')
                    r['read'] = m.group(1)
                    rows.append(r)
    return rows


def _row(fs, ln, kind, cls='', msg=''):
    return {'file': fs.rel, 'line': ln, 'fn': fs.fname(ln), 'kind': kind, 'cls': cls, 'msg': msg,
            'code': fs.raw[ln - 1].strip()[:240] if ln <= len(fs.raw) else '', 'cited': _cited(fs, ln) if ln <= len(fs.raw) else []}


def lint_rows(root):
    L = _lint()
    sys.path.insert(0, os.path.normpath(os.path.join(HERE, '..', 'split')))
    from read_unit import read_path, line_map
    rows = []
    for rel, sh in L.scan_files(root):
        text = read_path(os.path.join(root, rel), header_only=True)   # as render_clock_lint lint_tree: a hooks part is its own row file
        res = L.lint_text(rel, text, sh)
        keep = [s for s in res['sites'] if s.get('cls') != 'perf']
        if not keep:
            continue
        fs = D.FileScan(rel, rel, text)
        lm = line_map(os.path.join(root, rel), header_only=True)
        for s in keep:
            rows.append(cite_own(root, lm, _row(fs, s['line'], 'lint', cls=('%s/%s' % (s['state'], s.get('cls') or '-')), msg='[%s] %s' % (s['kind'], s['msg']))))
    return rows


def cite_own(root, lm, row):
    """S115 TIPGREEN4: a lint row is found on the parent's EXPANDED text (its split parts read back in place: renderer.cpp, binder.h), so
    its line can lie past the parent's own end; the row cites the file that holds the line and that file's own line (read_unit line_map)."""
    if 1 <= row['line'] <= len(lm):
        f, n = lm[row['line'] - 1]
        row['file'] = os.path.relpath(str(f), root).replace(os.sep, '/')
        row['line'] = n
    return row


def seam_index(root):
    import glob
    by_file = {}
    for p in glob.glob(os.path.join(root, 'db', 'seams', '*.json')):
        try:
            with open(p, encoding='utf-8') as f:
                d = json.load(f)
        except (OSError, ValueError):
            continue
        for o in d.get('ours', []):
            path = str(o.get('path') or '').replace('\\', '/')
            if path and d.get('topic') not in by_file.setdefault(path, []):
                by_file[path].append(d.get('topic'))
    return by_file


def scan(root=None):
    root = root or ROOT
    rows = []
    for p in source_files(root):
        rel = os.path.relpath(p, root).replace(os.sep, '/')
        if not rel.startswith(SCAN_DIRS):
            continue
        try:
            with open(p, encoding='utf-8', errors='replace') as f:
                rows += period_rows(rel, f.read())
        except OSError:
            continue
    rows += lint_rows(root)
    return rows


def finish(rows, root=None):
    j = D.Join()
    seams = seam_index(root or ROOT)
    for r in rows:
        r['games'] = [dict(j.info(c['addr']), cited_at=c['at'], cited=('0x%08X' % c['addr'])) for c in r.pop('cited', [])]
        r['seams'] = seams.get(r['file'], [])
    return rows, j.ok


try:      # S112 QTIMELOG: a rebuild is noted in the call log (tools/q/qcalllog.py)
    from qcalllog import timed as _timed
except ImportError:
    def _timed(_name):
        return lambda f: f


@_timed('clock-site store')
def build(root=None):
    t0 = time.time()
    rows, ok = finish(scan(root), root)
    files = source_files(root)
    data = {'version': VERSION, 'sig': signature(files), 'built': time.strftime('%Y-%m-%d %H:%M:%S'), 'join': ok, 'build_s': round(time.time() - t0, 2), 'rows': rows}
    p = index_path()
    os.makedirs(os.path.dirname(p), exist_ok=True)
    tmp = '%s.%d.tmp' % (p, os.getpid())
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(data, f, indent=0)
    os.replace(tmp, p)
    return data


def store_state(path=None, root=None):
    """-> (fresh / stale / missing, why). Reads the store and the key of its inputs as they stand; never builds anything (q fact, qrefresh)."""
    path, root = path or index_path(), root or ROOT
    if not os.path.exists(path):
        return 'missing', 'no clocks.s1.json'
    try:
        with open(path, encoding='utf-8') as f:
            d = json.load(f)
    except (OSError, ValueError) as e:
        return 'stale', f'unreadable ({e})'
    if d.get('version') != VERSION:
        return 'stale', f'version {d.get("version")}, qclocks.py writes {VERSION}'
    if d.get('sig') != signature(source_files(root), root):
        return 'stale', 'a scanned source, a seam / name file, the join\'s index or qclocks / qdrops / the lint changed since it was built (qclocks.signature)'
    return 'fresh', 'the key of its code and inputs matches'


def store_warning(path=None, root=None):
    """q fact: one line when the store is missing or stale, None when fresh (q fact never builds it)"""
    st, why = store_state(path, root)
    if st == 'fresh':
        return None
    how = 'py tools\\q\\q.py clocks --rebuild, or qrefresh'
    return f'clock rows left out: {why} ({how})' if st == 'missing' else f'clock rows read from a {st} clocks.s1.json: {why} ({how})'


def ensure(force=False, no_rebuild=False):
    """the verb's store -> (data, rebuilt_seconds or None, stale). S112 QAUDIT (2026-12-03, Jarrod: "Build all three"): a store that EXISTS is read
    as it stands (said stale when its key differs; agents calling `q clocks` without --no-rebuild paid ~6 s inline rebuilds); qrefresh's `clocks`
    store rebuilds it detached. Only a MISSING store is built here (unless no_rebuild); --rebuild (force) still rebuilds."""
    p = index_path()
    sig = signature(source_files())
    if not force and os.path.exists(p):
        try:
            with open(p, encoding='utf-8') as f:
                d = json.load(f)
            return d, None, d.get('sig') != sig
        except (OSError, ValueError):
            pass
    if no_rebuild and not os.path.exists(p):
        raise ClocksError(f'no clock-site store at {p}: run `py tools\\q\\q.py clocks --rebuild`')
    t = time.time()
    return build(), time.time() - t, False


# ---------------------------------------------------------------- q fact
def row_text(r):
    return '\n'.join(_body(r)).replace(WORDS, '')   # the kind's own search words are on every row: they rank nothing


def _body(r):
    body = [f'{r["file"]} {r["fn"]}: {MEANING[r["kind"]]} [{r["kind"]}{" " + r["cls"] if r.get("cls") else ""}] ({WORDS})',
            f'site (line {r["line"]}): {r["code"]}']
    if r.get('msg'):
        body.append('lint: ' + r['msg'])
    if r.get('read'):
        body.append(f'the read: {r["read"]}')
    for g in r.get('games', []):
        body.append(f'game {g["cited"]}' + (f' inside sub_{g["func"][2:]}' if g.get('inside') else '') + f' {g.get("name") or "(no db name)"}'
                    + (f' [unit {g["unit"]}, {g.get("system") or ""}]' if g.get('unit') is not None else '') + (f': {g["purpose"]}' if g.get('purpose') else ''))
    body.append('seams citing this file: ' + (', '.join(r['seams']) if r.get('seams') else 'none') + ' (the game\'s side: q seam TOPIC)')
    return body


def fact_chunks(path):
    """q fact kind `clock`: [(heading, line, [lines])], one per row"""
    try:
        with open(path, encoding='utf-8') as f:
            d = json.load(f)
    except (OSError, ValueError) as e:
        print(f'q fact: WARNING cannot read {path} ({e}): left out of the index', file=sys.stderr)
        return []
    return [(f'clock site {r["file"]} {r["fn"]}', r['line'], _body(r)) for r in d.get('rows', [])]


# ---------------------------------------------------------------- the verb
def _rank(rows, words):
    if not words:
        return rows
    ws = [w.lower() for w in words]
    scored = []
    for i, r in enumerate(rows):
        t = row_text(r).lower()
        s = sum(1 for w in ws if re.search(r'\b' + re.escape(w), t))
        if s:
            scored.append((-s, KIND_RANK[r['kind']], i, r))
    return [r for _s, _k, _i, r in sorted(scored)]


def main(argv=None):
    ap = argparse.ArgumentParser(prog='q clocks', description=__doc__.split('\n')[0])
    ap.add_argument('words', nargs='*')
    ap.add_argument('--kind', choices=('own', 'pick', 'stamp', 'lint'), default=None)
    ap.add_argument('--rebuild', action='store_true')
    ap.add_argument('--no-rebuild', action='store_true', help='answer from the existing store (q brief); say when it is stale')
    ap.add_argument('--limit', type=int, default=20)
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--scan-file', default=None, help='scan this one file (pick / stamp / own rows), nothing stored')
    ap.add_argument('--as', dest='as_rel', default=None, help='with --scan-file: the repo path the file stands for')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args(argv)
    if a.selftest:
        return 0 if selftest() else 1
    if a.scan_file:
        with open(a.scan_file, encoding='utf-8', errors='replace') as f:
            rows = period_rows((a.as_rel or a.scan_file).replace('\\', '/'), f.read())
        for r in rows:
            r.pop('cited', None)
        stale, rebuilt = False, None
    else:
        d, rebuilt, stale = ensure(force=a.rebuild, no_rebuild=a.no_rebuild)
        rows = d['rows']
    if a.kind:
        rows = [r for r in rows if r['kind'] == a.kind]
    rows = _rank(rows, a.words)
    total = len(rows)
    if a.json:
        print(json.dumps({'rows': rows[:a.limit], 'total': total}, indent=1))
        return 0
    if stale:
        print('clocks: the store is STALE (a scanned source changed since it was built): `py tools\\q\\q.py clocks --rebuild`')
    for r in rows[:a.limit]:
        print(f'{r["file"]}:{r["line"]}  {r["fn"]}  [{r["kind"]}{" " + r["cls"] if r.get("cls") else ""}]')
        for b in _body(r)[1:]:
            print('    ' + b)
    tail = '' if total <= a.limit else f'; all: q clocks {" ".join(a.words)} --limit {total}'.replace('  ', ' ')
    print(f'showing {min(total, a.limit)} of {total} clock sites' + (f' (rebuilt in {rebuilt:.1f} s)' if rebuilt else '') + tail)
    return 0


# ---------------------------------------------------------------- selftest
PLANT_OLD = '''#include "latch_period.h"
struct C {
  void Take(uint64_t frame, Frame& f) {
    const uint64_t hook = scene_inputs::HookFrameOfRecord(frame);
    f.have_camera = scene_inputs::ReadSceneCameraOrDraw(read_, frame, f.camera);   // sub_823C79A8 hands the block
  }
};
'''
PLANT_NEW = '''#include "latch_period.h"
struct C {
  void Take(uint64_t frame, Frame& f) {
    const uint64_t hook = scene_inputs::HookFrameOfRecord(frame);
    LatchCamera now;
    now.have = scene_inputs::ReadSceneCameraOrDraw(read_, frame, now.camera);   // sub_823C79A8 hands the block
    const LatchCamera rec = cam_period_.Pick(frame, now);
  }
};
'''
PLANT_TAGGED = '''#include "latch_period.h"
struct P {
  void LatchPalettes(uint64_t record_frame) {
    const uint64_t hook = scene_inputs::HookFrameOfRecord(record_frame);
    for (const T& t : targets_) {
      if (scene_inputs::ReadPalette(read_, t.skel, t.count, buf_, raw_)) {
        submit_(t.skel, t.count, buf_.data(), hook);
      }
    }
  }
};
'''


def selftest():
    ok = True

    def check(name, cond, got=None):
        nonlocal ok
        print(('ok   ' if cond else 'FAIL ') + name + ('' if cond else f'  got {got!r}'))
        ok = ok and bool(cond)
    old = period_rows('src/scene_live/x_contrib.h', PLANT_OLD)
    new = period_rows('src/scene_live/x_contrib.h', PLANT_NEW)
    own_old = [r for r in old if r['kind'] == 'own']
    check('A1 the old camera take (no period pick in Take): one own row at the camera read', len(own_old) == 1 and own_old[0]['read'] == 'ReadSceneCameraOrDraw' and own_old[0]['fn'] == 'C::Take', old)
    check('A2 its function comment cite reaches the row (0x823C79A8)', own_old and own_old[0]['cited'] and own_old[0]['cited'][0]['addr'] == 0x823C79A8, own_old)
    check('A3 the stamp line is a stamp row, not an own row', any(r['kind'] == 'stamp' and r['line'] == 4 for r in old), old)
    check('B1 the fixed take (cam_period_.Pick): no own row', not [r for r in new if r['kind'] == 'own'], new)
    check('B2 the pick line is a pick row', any(r['kind'] == 'pick' and 'Pick' in r['code'] for r in new), new)
    check('C1 a file naming no period rule gives no own row', not period_rows('src/scene_live/y.h', PLANT_OLD.replace('HookFrameOfRecord', 'Other')), None)
    import subprocess
    try:   # the past bug (S111 CUTSTUTTER): its fix commit's parent has the camera read at Take's own latch
        rev = subprocess.run(['git', '-C', ROOT, 'log', '--format=%h', '-S', 'latch_period.h', '--reverse', '--', 'src/scene_live/inputs_contrib.h'],
                             capture_output=True, text=True, timeout=30).stdout.split()
        if rev:
            txt = subprocess.run(['git', '-C', ROOT, 'show', rev[0] + '^:src/scene_live/inputs_contrib.h'], capture_output=True, text=True, timeout=30,
                                 encoding='utf-8', errors='replace').stdout
            rows = period_rows('src/scene_live/inputs_contrib.h', txt)
            cam = [r for r in rows if r['kind'] == 'own' and r.get('read') == 'ReadSceneCameraOrDraw']
            check('R1 re-find CUTSTUTTER at %s^: the camera read in InputsContributor::Take is an own row' % rev[0], cam and cam[0]['fn'].endswith('Take'), [(r['fn'], r.get('read')) for r in rows if r['kind'] == 'own'])
            with open(os.path.join(ROOT, 'src', 'scene_live', 'inputs_contrib.h'), encoding='utf-8', errors='replace') as f:
                now = period_rows('src/scene_live/inputs_contrib.h', f.read())
            check('R2 the file as it stands: no own camera row (the fix picks it through cam_period_)', not [r for r in now if r['kind'] == 'own' and r.get('read') == 'ReadSceneCameraOrDraw'],
                  [(r['fn'], r.get('read')) for r in now if r['kind'] == 'own'])
            # R3 (S112 SHAPE-TIMING review): the re-find as the verb answers it: the whole store (every other file as it stands) with the pre-fix file, ranked by CUTSTUTTER's words
            tip = [r for r in scan(ROOT) if r['file'] != 'src/scene_live/inputs_contrib.h']
            ranked = _rank(finish(tip + rows)[0], 'one shifted half unloaded frame at every camera cut'.split())
            check('R3 CUTSTUTTER\'s words rank the pre-fix camera read FIRST of the whole store', ranked and ranked[0]['kind'] == 'own' and ranked[0].get('read') == 'ReadSceneCameraOrDraw'
                  and ranked[0]['fn'].endswith('Take'), [(r['kind'], r['file'], r['fn'], r.get('read')) for r in ranked[:3]])
        check('R0 git history reaches the CUTSTUTTER fix commit (no history = no re-find: a FAIL, never a skip)', bool(rev), rev)
    except (OSError, subprocess.SubprocessError) as e:
        check('R0 git ran', False, repr(e))
    # D: a latch read whose value is handed on WITH the hook stamp is a tagged value (picked later, elsewhere: inputs_contrib.h LatchPalettes -> wrestler_contrib PickLimit): no own row
    tagged = period_rows('src/scene_live/x_contrib.h', PLANT_TAGGED)
    check('D1 a read submitted with the hook stamp (a tagged value) is no own row', not [r for r in tagged if r['kind'] == 'own'], [(r['fn'], r.get('read')) for r in tagged if r['kind'] == 'own'])
    untagged = period_rows('src/scene_live/x_contrib.h', PLANT_TAGGED.replace('buf_.data(), hook)', 'buf_.data())'))
    check('D2 twin: the same read handed on without the stamp stays an own row', [r for r in untagged if r['kind'] == 'own' and r.get('read') == 'ReadPalette'], untagged)
    stamped = period_rows('src/scene_live/x_contrib.h', PLANT_OLD.replace('f.camera);   // sub_823C79A8 hands the block\n',
                                                                          'f.camera);   // sub_823C79A8 hands the block\n    if (f.have_camera) scene_inputs::Capture(kInCamera, hook);\n'))
    check('D3 a decision stamp after the read (Capture(.., hook)) does not tag it: the own row stays', [r for r in stamped if r['kind'] == 'own' and r.get('read') == 'ReadSceneCameraOrDraw'], stamped)
    # P: a period object reached through a pointer is a pick (crowd_contrib.cpp `period_->Pick(`)
    ptr = period_rows('src/scene_live/z.cpp', 'void Latch(F& f) {\n  take = period_->Pick(f.guest_frame, w);\n}\n')
    check('P1 `period_->Pick(` is a pick row', [r for r in ptr if r['kind'] == 'pick'], ptr)
    # F (S115 TIPGREEN4): a lint row cites the file that holds its line, at that file's own line (never parent:N past the parent's end)
    import tempfile as _tf
    sys.path.insert(0, os.path.normpath(os.path.join(HERE, '..', 'split')))
    from read_unit import line_map
    td = _tf.mkdtemp(prefix='qclocks_cite_')
    os.makedirs(os.path.join(td, 'src'))
    with open(os.path.join(td, 'src', 'p.cpp'), 'w', newline='\n') as f:
        f.write('a\n#include "p_part.inc"  // split: part\nz\n')
    with open(os.path.join(td, 'src', 'p_part.inc'), 'w', newline='\n') as f:
        f.write('b\nc\n')
    lm = line_map(os.path.join(td, 'src', 'p.cpp'))
    r = cite_own(td, lm, {'file': 'src/p.cpp', 'line': 3})
    check('F1 a row on expanded line 3 (the part\'s 2nd line) cites src/p_part.inc:2', (r['file'], r['line']) == ('src/p_part.inc', 2), r)
    r = cite_own(td, lm, {'file': 'src/p.cpp', 'line': 4})
    check('F2 a row after the part cites the parent\'s own line (src/p.cpp:3)', (r['file'], r['line']) == ('src/p.cpp', 3), r)
    import shutil
    shutil.rmtree(td, ignore_errors=True)
    lens = {}
    past = []
    for r in lint_rows(ROOT):
        if r['file'] not in lens:
            with open(os.path.join(ROOT, *r['file'].split('/')), encoding='utf-8', errors='replace') as f:
                lens[r['file']] = len(f.read().split('\n'))
        if r['line'] > lens[r['file']]:
            past.append('%s:%d' % (r['file'], r['line']))
    check('F3 the tree: no lint row cites a line past its file\'s end', not past, past[:5])
    # E: q fact never builds this store (S112 rule: the pack hook's 15 s; q clocks --rebuild / qrefresh build it); the store's own state is read, never made
    import tempfile
    import qclocks as Q   # the module q fact imports (this file runs as __main__)
    import qbranches
    import qcreatescale
    import qfact
    tmp = tempfile.mkdtemp(prefix='qclocks_')
    built = []
    keep = Q.build, Q.index_path, D.ensure, qbranches.store_warning, qcreatescale.store_warning
    Q.build = lambda root=None: built.append(1) or {'rows': []}
    Q.index_path = lambda: os.path.join(tmp, 'absent.json')
    D.ensure = lambda force=False: (None, None)          # the drop store's own rebuild is not this test's (qrefresh check_fact stubs the same three)
    qbranches.store_warning = lambda path: None
    qcreatescale.store_warning = lambda path, root=None: None
    try:
        qfact.source_files()
    finally:
        Q.build, Q.index_path, D.ensure, qbranches.store_warning, qcreatescale.store_warning = keep
    check('E1 q fact (qfact.source_files) never builds the clock store', not built, built)
    p = os.path.join(tmp, 'clocks.s1.json')
    check('E2 store_state: no store = missing', store_state(p)[0] == 'missing', store_state(p))
    with open(p, 'w', encoding='utf-8') as f:
        json.dump({'version': VERSION, 'sig': signature(source_files()), 'rows': []}, f)
    check('E3 store_state: the key of the inputs as they stand = fresh', store_state(p)[0] == 'fresh', store_state(p))
    with open(p, 'w', encoding='utf-8') as f:
        json.dump({'version': VERSION, 'sig': 'built-from-other-inputs', 'rows': []}, f)
    check('E4 store_state: another key = stale, and q fact gets one warning line', store_state(p)[0] == 'stale' and 'stale' in (store_warning(p) or ''), store_state(p))
    seams = [k for k in key_files() if os.sep + 'seams' + os.sep in k]
    check('E5 the key reads the inputs besides the scanned sources: the db\\seams topics and the join\'s name / unit / reading files', seams and
          any(k.endswith('units.s1.db') for k in key_files()) and any(k.endswith('read.s2.db') for k in key_files()), key_files()[:3])
    os.remove(p)
    os.rmdir(tmp)
    print('selftest: ' + ('PASS' if ok else 'FAIL'))
    return ok


if __name__ == '__main__':
    sys.exit(main())
