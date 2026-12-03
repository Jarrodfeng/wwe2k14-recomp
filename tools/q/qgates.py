r"""q gates: the SETTINGS-GATE INDEX (S112 SHAPE-ONLYIN): every branch in the game's code whose condition reads the match rule block
G = 0x8376AAF4 (the constant sub_827D7578 returns) or a small predicate over it, with what the branch skips or picks, joined with the unit /
system that holds it and the match-type words of docs\systems\match_types.md. It answers "X is wrong / missing ONLY in <match type / rule /
arena / mode>": the gates that carry the player's words.

    py tools\q\q.py gates [WORDS ...] [--any] [--fn sub_X] [--word N] [--render] [--limit N] [--json] [--no-rebuild]
    py -I tools\q\qgates.py --build [--only sub_X,sub_Y]      (the whole game: every caller of the getter, 1548 functions; ~30 s with the decomp cache warm)
    py -I tools\q\qgates.py --selftest

WHY: S112 ERRETEST: the Extreme Rules front row was drawn only when G+56 = 1 picks seat table 0x835E4BF0 in sub_8250D030. The field store
(db\fields\s112_render100.json) holds no row for it: the branch tests the RETURN of sub_827D7710(G), not a field. S103 SHD (no mat shadow in a
ladder match): the gate G+24 / G+19 sits in sub_827F6368, a unit outside every render100 system, so no render100 sheet has it.

A GATE (mechanical, no list of ours): a line of `q decomp` of a caller of sub_827D7578 that is a branch (if / while / switch / an inline
`if (...) goto`) whose condition reads [ret#C+OFF] (the decomp writes OFF 0 as a bare [ret#C]: G+0, the type id) with call#C = sub_827D7578
(kind `rule`), or ret#C with call#C a PREDICATE (kind `pred`). A switch's own line names its jump-table slot, not G: its bound test is the gate.
A PREDICATE: a function of at most PRED_MAX bytes that returns and either calls only sub_827D7578 and reads its +OFF, or is passed r3 = G at
the call site and reads [in_r3+OFF]. Its test is its own branch / return lines with G written for the block.
Per gate: function, +offset, the condition with G+OFF written in, `when` + `lines`: the calls / stores of up to 4 of the next 16 lines (up to
the branch's target) and which arm they are on: `runs` (a structured `if (C) {` body: they run when C holds), `skips` (an inline
`if (C) goto / return`: skipped when C holds), `loop` (a loop-back test: C holding repeats the loop; the lines are after it); the table / value
the join after it picks (a `one of:` line naming both arms), unit, systems, db name, and `means` (a LABEL, [L]): the match_types.md rule-table
row of each byte read (values = the types that set it) and, for G+0, the type ids each decoded compare of the test holds for, with their families.
STORE: out\harness\index\gates.s1.json (q fact kind `gate`); rebuilt only by --build (the index's own signature is kept: a stale store says so).
"""
import json
import os
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
VERSION = 2                    # 2 (S112 review): G+0 rows, `when` / `lines` in place of `skips`
G_GETTER = 0x827D7578          # returns the match rule block 0x8376AAF4 (db\claims s111_RAMPMENU / s111_GMBORROW, [C])
PRED_MAX = 160                 # bytes: the type predicates at 0x822BA4F8..0x822BBFA8 are 40..352 bytes; the ones above 160 are left as plain callers
DOC = os.path.join('docs', 'systems', 'match_types.md')
CALL_RE = re.compile(r'\b(?:call|tail)#([0-9A-F]+)\s+sub_([0-9A-F]{8})\b(?:\s*\([^()]*\))?\((.*)\)\s*$')
BR_RE = re.compile(r'^\s*(?:\+([0-9A-F]+)\s+)?(if|\} while|while|switch)\b')
COND_RE = re.compile(r'(?:if|while|switch)\s*\((.*?)\)\s*(?:\{|return\b|goto\b|tail\b|;|//|->|$)')   # lazy: `if (C) goto @T (loop back)` keeps C whole
AT_RE = re.compile(r'//\s*\+([0-9A-F]+)')
TGT_RE = re.compile(r'(?:skips to|else|goto) (@[0-9A-F]+)')
GREF_RE = re.compile(r'\[ret#([0-9A-F]+)(?:\+(\d+))?\]')   # [ret#C+OFF]; the decomp writes OFF 0 as a bare [ret#C]
INREF_RE = re.compile(r'\[in_r3(?:\+(\d+))?\]')
G0_RE = re.compile(r'G\+0(?!\d)\s*(?:([+-])\s*(\d+))?\s*(==|!=|<=u|>=u|<u|>u|<=|>=|<|>)\s*(\d+)\b')
N_TYPES = 119                  # match type ids 0..118 (docs\systems\match_types.md: 119 rows)
STORE_RE = re.compile(r'^\[([^\]]+)\]\s*=')


class GatesError(Exception):
    pass


def use_root(root):
    global ROOT
    ROOT = os.path.abspath(root)


def index_path():
    return os.path.join(ROOT, 'out', 'harness', 'index', 'gates.s1.json')


def idx_dir():
    try:
        import qnames
        return qnames.IDX
    except Exception:   # noqa: BLE001
        return os.path.join(ROOT, 'out', 'harness', 'index')


def connect():
    p = os.path.join(idx_dir(), 'index.db')
    if not os.path.exists(p):
        raise GatesError(f'no code index at {p} (tools\\q\\build_index.py)')
    c = sqlite3.connect('file:%s?mode=ro' % p, uri=True)
    c.row_factory = sqlite3.Row
    return c


def index_sig(con):
    """the code index's own stamp + this builder's code (qcodestamp) + the words page's mtime: a stale store says so"""
    import qcodestamp
    # S112 (SHAPE-CREATE review): index.db's meta has no 'signature' / 'codegen' / 'built' keys, so this read nothing and the store never went
    # stale on a regenerated index; key on the words the code index really carries (as qcreatescale's store does)
    r = con.execute("select value from meta where key in ('codegen_fingerprint', 'image') order by key").fetchall()
    if len(r) < 2:
        raise RuntimeError('qgates: index.db meta lacks codegen_fingerprint / image: the store cannot be keyed on the code index')
    try:
        doc = os.stat(os.path.join(ROOT, DOC)).st_mtime_ns
    except OSError:
        doc = 0
    return '|'.join(str(x[0])[:80] for x in r) + '|' + qcodestamp.stamp('qgates.py') + '|%d' % doc


def callers(con, f):
    return sorted({r[0] for r in con.execute("select src from edges where dst = ? and kind in ('call', 'tail')", (f,))})


def size_of(con, f):
    r = con.execute('select size from funcs where addr = ?', (f,)).fetchone()
    return r[0] if r else 0


def lines_of(con, f, cache):
    if f not in cache:
        import qdecomp
        try:
            cache[f] = qdecomp.decompile(con, f)['lines']
        except Exception:   # noqa: BLE001 - an import / helper / unparsed body has no lines
            cache[f] = None
    return cache[f]


def calls_in(lines):
    """call id -> (callee, args text)"""
    out = {}
    for ln in lines:
        m = CALL_RE.search(ln)
        if m:
            out[m.group(1)] = (int(m.group(2), 16), m.group(3))
    return out


def g_text(s, gids, pids, pname):
    s = GREF_RE.sub(lambda m: 'G+%s' % (m.group(2) or '0') if m.group(1) in gids else m.group(0), s)
    return re.sub(r'\bret#([0-9A-F]+)\b', lambda m: '%s()' % pname[m.group(1)] if m.group(1) in pids else m.group(0), s)


def predicate(con, f, cache, via_arg):
    """-> {'words': [OFF], 'test': text} when f is a settings predicate, else None"""
    if not f or size_of(con, f) > PRED_MAX:
        return None
    ls = lines_of(con, f, cache)
    if not ls or not any('return' in x for x in ls):
        return None
    cs = calls_in(ls)
    gids = {k for k, (t, _a) in cs.items() if t == G_GETTER}
    if via_arg:
        if cs:
            return None
        words = sorted({int(o or 0) for x in ls for o in INREF_RE.findall(x)})
        sub = lambda s: INREF_RE.sub(lambda m: 'G+%s' % (m.group(1) or '0'), s)   # noqa: E731
    else:
        if not gids or any(t != G_GETTER for t, _a in cs.values()):
            return None
        words = sorted({int(o or 0) for x in ls for k, o in GREF_RE.findall(x) if k in gids})
        sub = lambda s: g_text(s, gids, set(), {})   # noqa: E731
    if not words:
        return None
    test = [sub(m.group(1)) for x in ls for m in [COND_RE.search(x) if BR_RE.match(x) else re.search(r'return r3=(.*)$', x)] if m]
    return {'words': words, 'test': '; '.join(test)[:160]}


def skipped(lines, i, target):
    items = []
    for ln in lines[i + 1:i + 16]:
        s = ln.strip()
        if target and s.startswith(target):
            break
        m = CALL_RE.search(s)
        if m:
            items.append('sub_' + m.group(2))
        else:
            m = STORE_RE.match(re.sub(r'^\+[0-9A-F]+\s+', '', s))
            if m:
                items.append('st[%s]' % m.group(1))
        if len(items) >= 4:
            break
    return items


def picked(lines, i, target):
    """the `one of:` line after the branch naming the join's values per arm (sub_8250D030: the seat table)"""
    first = None
    for ln in lines[i + 1:i + 4]:
        m = re.match(r'\s*(@[0-9A-F]+)\b', ln)
        if m:
            first = m.group(1)
            break
    for ln in lines[i + 1:i + 40]:
        if 'one of:' in ln and first and first in ln and (not target or target in ln):
            return ln.strip()[:160]
    return ''


def gates_of(con, f, cache, preds):
    ls = lines_of(con, f, cache)
    if not ls:
        return []
    cs = calls_in(ls)
    gids = {k for k, (t, _a) in cs.items() if t == G_GETTER}
    pkey = {}                                   # call id -> the predicate's key (callee, G passed in r3)
    for k, (t, args) in cs.items():
        m = re.match(r'r3=ret#([0-9A-F]+)\b', args or '')
        key = (t, bool(m and m.group(1) in gids))
        if key not in preds:
            preds[key] = predicate(con, t, cache, key[1]) if t != G_GETTER else None
        if preds[key]:
            pkey[k] = key
    pname = {k: 'sub_%08X' % key[0] for k, key in pkey.items()}
    rows = []
    for i, raw in enumerate(ls):
        inline = re.match(r'^\s*\+([0-9A-F]+)\s+if \(', raw)
        if not (BR_RE.match(raw) or inline):
            continue
        m = COND_RE.search(raw)
        cond = m.group(1) if m else raw.strip()[:80]
        words = {int(o or 0) for k, o in GREF_RE.findall(cond) if k in gids}
        used = list(dict.fromkeys(k for k in re.findall(r'\bret#([0-9A-F]+)\b', cond) if k in pkey))
        if not words and not used:
            continue
        for k in used:
            words.update(preds[pkey[k]]['words'])
        at = AT_RE.search(raw) or BR_RE.match(raw) or inline
        tg = TGT_RE.search(raw)
        target = tg.group(1) if tg else ''
        when = 'loop' if raw.lstrip().startswith('}') or '(loop back)' in raw else 'skips' if inline else 'runs'
        rows.append({'func': 'sub_%08X' % f, 'at': '+%s' % (at.group(1) if at and at.group(1) else '?'), 'kind': 'pred' if used else 'rule',
                     'cond': g_text(cond, gids, set(pkey), pname)[:160], 'words': sorted(words),
                     'preds': [{'fn': pname[k], 'test': preds[pkey[k]]['test']} for k in used],
                     'when': when, 'lines': skipped(ls, i, target), 'picks': picked(ls, i, target)})
    return rows


# ---------------------------------------------------------------- the words (docs\systems\match_types.md)
def ids_in(text):
    out = set()
    for a, b in re.findall(r'(?<![\w+.])(\d{1,3})(?:\.\.(\d{1,3}))?(?![\w.])', text):
        lo, hi = int(a), int(b or a)
        if hi - lo < 40:
            out.update(range(lo, hi + 1))
    return out


def vocabulary(root=None):
    """-> (families [(name, ids)], rows {byte: (values_text, meaning)}) parsed from match_types.md; empty when the page is missing"""
    p = os.path.join(root or ROOT, DOC)
    fam, rows = [], {}
    try:
        text = open(p, encoding='utf-8').read()
    except OSError:
        return fam, rows
    for ln in text.splitlines():
        m = re.match(r'^\| G\+(\d+)(?:, G\+(\d+))? \| (.*?) \| (.*?) \| (.*?) \|\s*$', ln)
        if m:
            for b in (m.group(1), m.group(2)):
                if b:
                    rows[int(b)] = (re.sub(r'[*`]', '', m.group(3))[:160], re.sub(r'[*`]', '', m.group(5))[:120])
        if ln.startswith('- **Predicates:**') or ln.startswith('- **The types as a player meets them**') or (fam and ln.startswith('  ') and ';' in ln):
            body = re.sub(r'\([^)]*\)|[*`]', '', ln.split(':', 1)[-1] if ln.startswith('-') else ln)
            for piece in body.split(';'):
                mm = re.match(r'\s*(?:and\s+)?([A-Za-z][A-Za-z \-\'/]*?)\s+(\d[\d., ]*)\s*$', piece.strip().rstrip('.'))
                if mm and ids_in(mm.group(2)):
                    fam.append((mm.group(1).strip().lower(), ids_in(mm.group(2))))
    return fam, rows


def set_by(values):
    """the type ids a rule row's values column names: the text after each `for` (the value itself, `1 for 77..80`, is not an id)"""
    parts = re.findall(r'\bfor ([^;|]*)', values)
    return ids_in(' '.join(parts)) if parts else set()


def g0_ids(text):
    """-> [(compare text, type ids it holds for)] for each `G+0 [+-N] OP M` compare in the text (the decomp writes `addi -8; cmplwi 11` as
    `G+0-8 <=u 11`); a compare of another shape is not decoded"""
    out = []
    for m in G0_RE.finditer(text):
        d = int(m.group(2) or 0) * (-1 if m.group(1) == '-' else 1)
        op, n = m.group(3), int(m.group(4))
        ids = set()
        for t in range(N_TYPES):
            v = (t + d) & 0xFFFFFFFF if op.endswith('u') else t + d
            o = op.rstrip('u')
            if {'==': v == n, '!=': v != n, '<': v < n, '<=': v <= n, '>': v > n, '>=': v >= n}[o]:
                ids.add(t)
        out.append((m.group(0), ids))
    return out


def span(ids):
    s, out = sorted(ids), []
    for t in s:
        if out and t == out[-1][1] + 1:
            out[-1][1] = t
        else:
            out.append([t, t])
    return ', '.join('%d' % a if a == b else '%d..%d' % (a, b) for a, b in out)


def means(row, fam, rows):
    out = []
    for w in row['words']:
        if w in rows:
            names = sorted({n for n, s in fam if s & set_by(rows[w][0])})
            out.append('G+%d %s (set by: %s)' % (w, rows[w][1], rows[w][0]) + (' = ' + ', '.join(names) if names else ''))
    if 0 in row['words']:
        for txt, ids in g0_ids(' ; '.join([row['cond']] + [p['test'] for p in row['preds']]))[:4]:
            if not ids or len(ids) > N_TYPES // 2:
                rest = set(range(N_TYPES)) - ids
                out.append('G+0 `%s` holds for every type id' % txt + (' except %s' % span(rest) if rest else ''))
                continue
            names = sorted({n for n, s in fam if s & ids})
            out.append('G+0 `%s` holds for type ids %s' % (txt, span(ids)) + (' = ' + ', '.join(names) if names else ''))
    return out


# ---------------------------------------------------------------- build / load
def build(only=None):
    t0 = time.time()
    con = connect()
    import qdrops
    j = qdrops.Join()
    fam, vrows = vocabulary()
    cache, preds = {}, {}
    funcs = only or callers(con, G_GETTER)
    rows = []
    for f in funcs:
        for r in gates_of(con, f, cache, preds):
            g = j.info(f)
            r.update(unit=g.get('unit'), systems=g.get('systems') or [], name=g.get('name') or '', purpose=g.get('purpose') or '')
            r['means'] = means(r, fam, vrows)
            rows.append(r)
    data = {'version': VERSION, 'sig': index_sig(con), 'built': time.strftime('%Y-%m-%d %H:%M:%S'), 'funcs': len(funcs), 'only': bool(only),
            'preds': sorted('sub_%08X' % t for (t, _v), p in preds.items() if p), 'build_s': round(time.time() - t0, 1), 'rows': rows}
    p = index_path()
    os.makedirs(os.path.dirname(p), exist_ok=True)
    tmp = '%s.%d.tmp' % (p, os.getpid())
    with open(tmp, 'w', encoding='utf-8') as fh:
        json.dump(data, fh, indent=0)
    os.replace(tmp, p)
    return data


def load():
    try:
        with open(index_path(), encoding='utf-8') as fh:
            return json.load(fh)
    except (OSError, ValueError):
        return None


def row_text(r):
    return ' '.join([r['func'], r['name'], r['cond'], ' '.join(r['lines']), r['picks'], ' '.join(r['means']), ' '.join(r['systems']), r['purpose']] +
                    ['G+%d' % w for w in r['words']] + [p['fn'] + ' ' + p['test'] for p in r['preds']]).lower()


WHEN = {'runs': 'when it holds, runs', 'skips': 'when it holds, skips', 'loop': 'while it holds, loops; after the loop'}


def lines_text(r):
    return f'{WHEN.get(r.get("when"), "lines")}: ' + (', '.join(r['lines']) or '(nothing named)')


def fact_chunks(path):
    """q fact kind `gate`: [(heading, line, [lines])], one per gate"""
    try:
        with open(path, encoding='utf-8') as fh:
            d = json.load(fh)
    except (OSError, ValueError) as e:
        print(f'q fact: WARNING cannot read {path} ({e}): left out of the index', file=sys.stderr)
        return []
    if d.get('version') != VERSION:
        print(f'q fact: WARNING {path} is version {d.get("version")}, qgates.py writes {VERSION}: py -I tools\\q\\qgates.py --build (left out)', file=sys.stderr)
        return []
    try:
        if d.get('sig') != index_sig(connect()):
            print(f'q fact: WARNING {path} (built {d.get("built", "?")}) is older than the code index: py -I tools\\q\\qgates.py --build', file=sys.stderr)
    except GatesError:
        pass
    out = []
    for n, r in enumerate(d.get('rows', []), 1):   # S112 rule: what the tool read off the listing is [C tool]; the words / names are labels [L]
        body = [f'[C tool] {r["func"]}{r["at"]} {r["name"] or "(no db name)"}: the game branches on the match settings {", ".join("G+%d" % w for w in r["words"])}: {r["cond"]}']
        for p in r['preds']:
            body.append(f'[C tool] predicate {p["fn"]}: {p["test"]}')
        body.append('[C tool] ' + lines_text(r) + (f'; picks: {r["picks"]}' if r['picks'] else ''))
        body.extend('[L] ' + m for m in r['means'])
        body.append(f'unit {r["unit"]} [{", ".join(r["systems"]) or "no system"}]' + (f' [L]: {r["purpose"]}' if r['purpose'] else '') + f' (store built {d.get("built", "?")})')
        out.append((f'settings gate {r["func"]}{r["at"]} on {", ".join("G+%d" % w for w in r["words"])}', n, body))
    return out


def _print(r):
    print(f'{r["func"]}{r["at"]}  {r["name"] or "-"}  [{r["kind"]}] {", ".join("G+%d" % w for w in r["words"])}: {r["cond"]}')
    for p in r['preds']:
        print(f'    predicate {p["fn"]}: {p["test"]}')
    print('    ' + lines_text(r) + (f'   picks: {r["picks"]}' if r['picks'] else ''))
    for m in r['means']:
        print(f'    [L] {m}')
    print(f'    unit {r["unit"]} {",".join(r["systems"]) or "-"}' + (f': {r["purpose"][:110]}' if r['purpose'] else ''))


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(prog='q gates', description=__doc__.split('\n')[0])
    ap.add_argument('words', nargs='*')
    ap.add_argument('--any', action='store_true', help='rank gates by how many of the words they carry (a free-text symptom)')
    ap.add_argument('--fn', help='only the gates of this function')
    ap.add_argument('--word', type=int, help='only the gates reading this byte of G')
    ap.add_argument('--render', action='store_true', help='only gates in units of a render100* system')
    ap.add_argument('--limit', type=int, default=25)
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--no-rebuild', action='store_true', help='never build (the pack): say when there is no store')
    ap.add_argument('--build', action='store_true')
    ap.add_argument('--only', help='with --build: these functions only (comma list), for a proof')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    if a.build:
        d = build([int(x.replace('sub_', ''), 16) for x in a.only.split(',')] if a.only else None)
        print(f'settings-gate index: {len(d["rows"])} gates in {d["funcs"]} functions, {len(d["preds"])} predicates, {d["build_s"]} s -> {index_path()}')
        return 0
    d = load()
    if d is None or d.get('version') != VERSION:
        print(('no settings-gate index yet' if d is None else 'the settings-gate index is version %s, this code writes %d' % (d.get('version'), VERSION)) +
              ': py -I tools\\q\\qgates.py --build (every caller of sub_827D7578; ~30 s with the decomp cache warm)')
        return 1
    try:
        con = connect()
        if d.get('sig') != index_sig(con):
            print(f'(settings-gate index from {d.get("built", "?")}: the code index changed since; qgates.py --build refreshes it)')
    except GatesError:
        pass
    if d.get('only'):
        print('(a proof store: built with --only, not the whole game)')
    rows = d['rows']
    if a.fn:
        rows = [r for r in rows if r['func'].lower() == a.fn.lower()]
    if a.word is not None:
        rows = [r for r in rows if a.word in r['words']]
    if a.render:
        rows = [r for r in rows if any(s.startswith('render100') for s in r['systems'])]
    if a.words:
        ws = sorted({w.lower() for w in a.words if len(w) >= 3})
        phrase = ' '.join(w.lower() for w in a.words)
        if a.any:       # S112 GATETEST: rank by word rarity (tools\q\qrank.py), not a count of matched words
            import qrank
            rows = qrank.rank(rows, a.words, row_text, bonus=lambda r, t: (2.0 if phrase in t else 0.0))
        else:
            rows = [r for r in rows if all(w in row_text(r) for w in ws)]
    if not rows:
        print('no settings gate matches: ' + ' '.join(a.words))
        return 1
    if a.json:
        print(json.dumps(rows[:a.limit], indent=1))
        return 0
    for r in rows[:a.limit]:
        _print(r)
    if len(rows) > a.limit:
        again = list(a.words) + (['--any'] if a.any else []) + (['--fn', a.fn] if a.fn else []) + (['--word', str(a.word)] if a.word is not None else []) + (['--render'] if a.render else [])
        print(f'showing {a.limit} of {len(rows)} gates; all: q gates {" ".join(again)} --limit {len(rows)}')
    return 0


def selftest():
    """planted decomp lines (our own invented text, not game code) through gates_of / vocabulary, each with its twin"""
    fails = []

    class Con:
        def execute(self, q, a=()):
            class R:
                def __init__(s, v):
                    s.v = v

                def fetchone(s):
                    return s.v
            return R((40,) if 'size' in q else None)
    G = 'sub_%08X' % G_GETTER
    lines = {0x82000000: ['@82000000', '  +10  call#10 %s(r3=in_r3)' % G, '  +14  call#14 sub_82000100(r3=ret#10)', 'if (ret#14 == 0) {   // +18, else @82000030',
                          '  @82000020', '} else {', '  @82000030', '}   // join @82000040', '  r10@82000040 = one of: @82000020 0x83000000, @82000030 0x83000010',
                          '  +40  call#40 %s(r3=ret#14)' % G, 'if ([ret#40+19] == 0) {   // +48, skips to @82000060', '    +4C  call#4C sub_82000200(r3=1)', '}'],
             0x82000100: ['@82000100', 'if ([in_r3+56] == 1) {   // +8, skips to @82000110', '}', '  +C  return r3=r3@82000110'],
             0x82000300: ['@82000300', '  +10  call#10 sub_82000400(r3=in_r3)', 'if ([ret#10+19] == 0) {   // +18, skips to @82000330', '}']}
    import qdecomp   # noqa: F401 - the real module must import; lines_of is bypassed by the planted cache
    cache = dict(lines)
    rows = gates_of(Con(), 0x82000000, cache, {})
    pr = [r for r in rows if r['kind'] == 'pred']
    ru = [r for r in rows if r['kind'] == 'rule']
    if not (pr and pr[0]['words'] == [56] and '0x83000010' in pr[0]['picks']):
        fails.append('A: a branch on the return of a predicate of G (G+56) with its picked table: %r' % pr)
    if not (ru and ru[0]['words'] == [19] and ru[0]['lines'] == ['sub_82000200'] and ru[0]['when'] == 'runs'):
        fails.append('B: a branch on G+19 with what it skips: %r' % ru)
    if gates_of(Con(), 0x82000300, cache, {}):
        fails.append('B twin: the same test on the return of ANOTHER getter is no gate')
    # D / E / F (S112 review): a bare [ret#C] is G+0 (the type id); an inline `if (C) goto @T (loop back)` keeps its condition whole; the
    # listed lines say which arm they are on (a structured `if (C) {` body runs when C holds; an inline goto skips them when C holds)
    lines[0x82000500] = ['@82000500', '  +10  call#10 %s(r3=in_r3)' % G, 'if ([ret#10]-8 <=u 11) {   // +1C, skips to @82000540',
                         '    +20  call#20 sub_82000600(r3=1)', '}', '@82000540', '  +50  if ([ret#10+19] != 0) goto @82000580',
                         '  +54  call#54 sub_82000700(r3=2)', '@82000580', '  +58  call#58 sub_82000800(r3=3)',
                         '  +60  if ([ret#10+24] == 0) goto @82000500 (loop back)']
    cache[0x82000500] = lines[0x82000500]
    rows3 = {r['at']: r for r in gates_of(Con(), 0x82000500, cache, {})}
    r0 = rows3.get('+1C')
    if not (r0 and r0['words'] == [0] and r0['cond'] == 'G+0-8 <=u 11' and r0.get('when') == 'runs' and r0.get('lines') == ['sub_82000600']):
        fails.append('D: a branch on the bare [ret#C] (G+0, the type id) with the lines it runs: %r' % r0)
    elif not any('8..19' in m and 'handicap' in m for m in means(r0, *vocabulary())):
        fails.append('D: the G+0 test decodes to type ids 8..19 and their families: %r' % means(r0, *vocabulary()))
    r1, r2 = rows3.get('+50'), rows3.get('+60')
    if not (r1 and r1['cond'] == 'G+19 != 0' and r1.get('when') == 'skips' and r1.get('lines') == ['sub_82000700']):
        fails.append('E: an inline goto skips the lines up to its target when it holds: %r' % r1)
    if not (r2 and r2['cond'] == 'G+24 == 0' and r2.get('when') == 'loop'):
        fails.append('F: an inline loop-back goto keeps its condition whole: %r' % r2)
    fam, rows_v = vocabulary()
    if not any('extreme rules' in n and 77 in s for n, s in fam):
        fails.append('C: match_types.md gives the family extreme rules = 77..80 (page changed? %d families)' % len(fam))
    if 56 not in rows_v:
        fails.append('C: match_types.md has the G+56 rule row')
    import qbrief   # G: the pack cue (qbrief.only_in) fires on an only-in symptom and stays quiet on the other shapes' symptoms (qshapes.py)
    for t in ("wrestler flicker during the in-match ghost effect", "the crowd flickers in the match", "the shadows are wrong in the arena",
              "the controller rumble is too weak", "the uniform tables are not uploaded", "the main-menu crash after the stage push"):
        if qbrief.only_in(t):
            fails.append('G: the only-in cue fires on an ordinary symptom: %r' % t)
    for t in ("the Extreme Rules front row is not drawn", "no shadows on the ring mat in a ladder match", "the crowd is missing in arena 12",
              "the ropes glow in a TLC match", "Royal Rumble seat reuse in the stream-free record"):
        if not qbrief.only_in(t):
            fails.append('G twin: the only-in cue misses %r' % t)
    print('qgates selftest: ' + ('FAILED %d' % len(fails) if fails else 'ok'))
    for f in fails:
        print('  ' + f)
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
