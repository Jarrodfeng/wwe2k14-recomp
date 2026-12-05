r"""q exam (S112 lane EXAM): the sealed exam of CLAUDE.md's mapping definition of done. Questions are written from the CODE by an agent that never
sees the library, the answer keys are sealed, the answers come from the LIBRARY alone (q refuses code verbs while the switch is on,
tools\q\qlibonly.py), and a tool grades them mechanically. A failed question names the unit and function it came from: the settle-probe targets.

    py tools\q\q.py exam make NAME --system PREFIX --n N [--seed S] [--funcs K] [--body-lines L] [--force]
        samples N units of the systems whose name starts with PREFIX (read.s2.db system_unit), weighted to the core (qprio's tiers: entries /
        dispatchers 8, units our code touches 4, cited 2, rest 1; times 1 + log2(1 + unit bytes / 1024)); writes out\exam\NAME\sheets\UNIT.txt
        (CODE ONLY: the q decomp of the unit's K biggest functions with --raw-names --facts none: no stored reading, no db name, no note) and
        out\exam\NAME\writer_prompt.md (the question writer's brief).
    py tools\q\q.py exam seal NAME FILE [--force]
        the writer's JSON file -> sealed.json (the keys, never shown to an answerer) + questions.json (no keys). Every question is checked
        (kind, unit of this exam, function of that unit, answer parseable for its kind, the answer not in the question text); one bad
        question refuses the whole file, nothing written.
    py tools\q\q.py exam lock NAME [--minutes 30] [--dir PATH]   the library-only window for the answerer's own q calls (scope PATH, default
        the current folder; it must be inside a git worktree, never the main checkout: qlibonly.scope_refusal); one line per answerer;
        exam unlock [--dir PATH] removes that line (all without --dir). Both are refused under the switch (an answerer cannot unlock itself).
    py tools\q\q.py exam ask NAME           the answerer's rules + the questions of the current round (refused unless the switch is on)
    py tools\q\q.py exam answer NAME FILE   store the answers ({"answers": [{"id", "answer", "seconds"?, "source"?}]}; refused unless the switch is on)
    py tools\q\q.py exam grade NAME [--failed FILE] [--json]
        mechanical compare (address / offset / number exact, choice exact, list as a set); the score, per page, and per failed question its unit
        and function; --failed FILE writes the failed units one per line for `q topup --units @FILE` / a probe brief.
    py tools\q\q.py exam reask NAME         the next round: only the questions the last grade failed (after the library changed)
    py tools\q\q.py exam status NAME

Files: out\exam\NAME\ (main checkout; WWE_QEXAM_DIR overrides the root for the selftest): meta.json, sheets\, writer_prompt.md, sealed.json,
questions.json, state.json (round, asked ids), answers.json (per round), grade_rN.json.
Selftest (planted system, end to end; planted twins: the switch off, keys leaked into questions.json): py -I tools\q\qexam_selftest.py
"""
import json
import math
import os
import random
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qlibonly  # noqa: E402

KINDS = ('address', 'offset', 'number', 'choice', 'list')
ITEM_KINDS = ('address', 'offset', 'number', 'text')
TIER_W = {1: 8.0, 2: 4.0, 3: 2.0, 4: 1.0}
FUNCS = 2
BODY_LINES = 300
NAME_RX = re.compile(r'^[A-Za-z0-9_-]+$')
ADDR_RX = re.compile(r'(?<![0-9A-Za-z])(?:sub_|0x|0X)?0*([0-9A-Fa-f]{8})(?![0-9A-Fa-f])')
NUM_RX = re.compile(r'[-+]?0[xX][0-9A-Fa-f]+|[-+]?(?:\d+\.\d*|\.\d+)(?:[eE][-+]?\d+)?|[-+]?\d+(?:[eE][-+]?\d+)?')
PLANT = ''          # selftest twin only: 'leak' = seal writes the keys into questions.json too (the selftest must catch it)
SOURCE = None       # selftest: a planted source (units / members / decomp / rank); None = the real indexes


class ExamError(Exception):
    pass


# ---------------------------------------------------------------------------------------------------------------- paths
def root():
    return os.environ.get('WWE_QEXAM_DIR') or os.path.join(qlibonly.main_root(), 'out', 'exam')


def exam_dir(name, must=True):
    if not NAME_RX.match(name or ''):
        raise ExamError('exam NAME: letters, digits, _ and - only (got %r)' % name)
    d = os.path.join(root(), name)
    if must and not os.path.isfile(os.path.join(d, 'meta.json')):
        raise ExamError('no exam %s (q exam make %s --system PREFIX --n N)' % (name, name))
    return d


def jload(path, default=None):
    try:
        with open(path, encoding='utf-8') as fh:
            return json.load(fh)
    except FileNotFoundError:
        if default is not None:
            return default
        raise ExamError('missing %s' % path)
    except ValueError as e:
        raise ExamError('%s: not JSON (%s)' % (path, e))


def jsave(path, obj):
    tmp = path + '.tmp'
    with open(tmp, 'w', encoding='utf-8') as fh:
        json.dump(obj, fh, indent=1)
    os.replace(tmp, path)


# ---------------------------------------------------------------------------------------------------------------- the source
class RealSource:
    """the real indexes: read.s2.db system_unit (units, pages, reach depth), units.s1.db + index.db (members, sizes), qdecomp (the code), qprio (tiers)"""

    def __init__(self):
        import qdecomp
        import qread
        import qunits
        import sqlite3
        self.rc = sqlite3.connect('file:%s?mode=ro' % qread.READ_DB.replace('\\', '/'), uri=True)
        self.un = qunits.open_units()
        q = qdecomp._qmod()
        self.con = q.connect(q.DB)
        self.qdecomp = qdecomp

    def units(self, prefix):
        """{unit: {'pages': set, 'depth': int | None}}"""
        out = {}
        for sy, u, via in self.rc.execute("select system, unit_id, via from system_unit where system like ? escape '\\'",
                                          (prefix.replace('_', '\\_') + '%',)):
            e = out.setdefault(u, {'pages': set(), 'depth': None})
            e['pages'].add(sy)
            m = re.match(r'depth (\d+)', via or '')
            if m:
                d = int(m.group(1))
                e['depth'] = d if e['depth'] is None else min(d, e['depth'])
        return out

    def members(self, uid):
        """[(size, addr)] size desc"""
        mem = [r[0] for r in self.un.execute('select func from units where unit_id=?', (uid,))]
        if not mem:
            return []
        sz = {}
        for i in range(0, len(mem), 500):
            part = mem[i:i + 500]
            sz.update({a: s for a, s in self.con.execute('select addr,size from funcs where addr in (%s)' % ','.join('?' * len(part)), part)})
        return sorted(((sz.get(a) or 0, a) for a in mem), key=lambda x: (-x[0], x[1]))

    def decomp(self, addr):
        import types
        ns = types.SimpleNamespace(fields=False, callers=0, no_cache=False, json=False, raw_names=True, facts='none', range=None)
        try:
            return self.qdecomp.run(self.con, addr, ns)
        except self.qdecomp.DecompError as e:
            return 'sub_%08X: no decomp (%s)' % (addr, e)

    def rank(self, units, reach):
        import qprio
        return qprio.rank(units, qprio.real_index(units), reach)


def source():
    return SOURCE if SOURCE is not None else RealSource()


# ---------------------------------------------------------------------------------------------------------------- make
def weight(tier, nbytes):
    return TIER_W.get(tier, 1.0) * (1.0 + math.log2(1.0 + nbytes / 1024.0))


def sample(info, n, seed):
    """info [{unit, weight}] -> the n units drawn without replacement, weighted (Efraimidis-Spirakis keys, seeded), in unit order"""
    rng = random.Random(seed)
    keyed = sorted(((rng.random() ** (1.0 / max(e['weight'], 1e-9)), e['unit']) for e in sorted(info, key=lambda e: e['unit'])), reverse=True)
    return sorted(u for _k, u in keyed[:n])


def cut_body(text, addr, lines):
    t = text.split('\n')
    if len(t) <= lines:
        return text
    return '\n'.join(t[:lines] + ['... %d more lines (%d in all): py tools\\q\\q.py decomp sub_%08X --raw-names --facts none' % (len(t) - lines, len(t), addr)])


def sheet_text(name, uid, mem, funcs, src, body_lines):
    out = ['exam %s, unit %d: CODE ONLY (q decomp --raw-names --facts none; no reading, no db name, no note). Write 1-2 questions from this code '
           '(the rules: writer_prompt.md beside the sheets folder).' % (name, uid),
           'members: %d functions, %d bytes: %s' % (len(mem), sum(s for s, _a in mem), ' '.join('sub_%08X' % a for _s, a in sorted(mem, key=lambda x: x[1])))]
    for s, a in mem[:funcs]:
        out.append('')
        out.append('-- sub_%08X (%d B)' % (a, s))
        out.append(cut_body(src.decomp(a), a, body_lines))
    return '\n'.join(out) + '\n'


WRITER = r"""# Exam {name}: the question writer's brief (code only)

You write the questions of a sealed exam that tests whether our LIBRARY (the stored readings and pages of the system) knows this code.
You see ONLY the code: the sheets in {sheets} (one per unit: the q decomp of the unit's biggest functions, names stripped).
Do NOT open the library or anything written about the code: no q read / fact / db / note / find / ours, nothing under docs\, db\, src\ or
docs\research. Only these sheets, and `py tools\q\q.py decomp sub_X --raw-names --facts none` (or `asm`) for a function a sheet names or cuts.

Per sheet write 1 or 2 questions. Each answer is MECHANICALLY gradeable and is about what the code DOES that matters to the system: a decision
(the field or flag it tests, the constant it compares with), the field it writes, the function it hands the work to, a count, a table size, an
enum value, which of several behaviours it has. Not trivia: no register numbers, stack offsets, listing line numbers, prologue / frame sizes,
instruction counts. Prefer questions a good written description of the unit would answer.

Kinds (the answer's form):
  address  a game function or global address            "answer": "0x82BA7238" (or "sub_82BA7238")
  offset   a field offset of a struct / object          "answer": "0x4C" (or 76; 0x = hex, else decimal)
  number   a constant / count / enum value / float      "answer": "60" / "0x10" / "0.5"
  choice   one of 2-5 listed options                    "options": ["...", "..."], "answer": the option's exact text
  list     a short exact list, 2-6 items, graded as a set   "answer": ["0x10", "0x14"], "items": "address" | "offset" | "number" | "text"
Rules: the question must not contain its answer; it may name its function by address (sub_X) and says in words what is asked (the answerer
sees the unit id and your text, never the code). Each question carries its unit and the function (sub_X) it comes from.

Write ONE JSON file (anywhere outside the checkout):
{{"questions": [
  {{"unit": {u0}, "func": "sub_XXXXXXXX", "kind": "offset", "q": "...", "answer": "0x4C"}},
  {{"unit": {u0}, "func": "sub_XXXXXXXX", "kind": "choice", "q": "...", "options": ["...", "...", "..."], "answer": "..."}}
]}}
Then seal it:  py tools\q\q.py exam seal {name} FILE
It checks every question and refuses the whole file on any bad one (it says which and why); fix and seal again. Then delete your file and do
not quote any answer in your hand-back: the keys stay sealed in out\exam\{name}\sealed.json.

Units ({n}): {units}
"""


def cmd_make(rest):
    name = _pos(rest, 0, 'exam make NAME --system PREFIX --n N [--seed S]')
    prefix, n = _opt(rest, '--system'), _opt(rest, '--n')
    if not prefix or not n or not n.isdigit() or int(n) < 1:
        raise ExamError('exam make NAME --system PREFIX --n N [--seed S] [--funcs K] [--body-lines L] [--force]')
    n = int(n)
    seed = int(_opt(rest, '--seed') or int(time.time()) % 100000)
    funcs = int(_opt(rest, '--funcs') or FUNCS)
    body_lines = int(_opt(rest, '--body-lines') or BODY_LINES)
    d = exam_dir(name, must=False)
    if os.path.exists(os.path.join(d, 'meta.json')) and '--force' not in rest:
        raise ExamError('exam %s exists (%s); --force makes it again (its sealed questions stay unless you delete them)' % (name, d))
    src = source()
    units = src.units(prefix)
    if not units:
        raise ExamError('no unit of a system starting with %r (read.s2.db system_unit)' % prefix)
    depth = {u: (e['depth'] if e['depth'] is not None else 99) for u, e in units.items()}
    reach = {'depth': depth, 'entry': {u for u, dd in depth.items() if dd == 0}, 'fan': {}}
    mems = {u: src.members(u) for u in units}
    have = sorted(u for u in units if mems[u])
    ranked = src.rank(have, reach)
    info = []
    for u, tag in ranked:
        m = re.match(r'tier (\d)', tag)
        tier = int(m.group(1)) if m else 4
        nb = sum(s for s, _a in mems[u])
        info.append({'unit': u, 'tier': tier, 'tag': tag, 'bytes': nb, 'weight': round(weight(tier, nb), 4)})
    pick = sample(info, n, seed)
    by = {e['unit']: e for e in info}
    os.makedirs(os.path.join(d, 'sheets'), exist_ok=True)
    rows = []
    for u in pick:
        txt = sheet_text(name, u, mems[u], funcs, src, body_lines)
        with open(os.path.join(d, 'sheets', '%d.txt' % u), 'w', encoding='utf-8') as fh:
            fh.write(txt)
        e = by[u]
        rows.append(dict(e, pages=sorted(units[u]['pages']), funcs=['sub_%08X' % a for _s, a in mems[u][:funcs]],
                         members=['sub_%08X' % a for _s, a in mems[u]]))
    meta = {'name': name, 'system': prefix, 'n': n, 'seed': seed, 'funcs': funcs, 'made': time.strftime('%Y-%m-%d %H:%M'),
            'population': len(have), 'units': rows}
    jsave(os.path.join(d, 'meta.json'), meta)
    with open(os.path.join(d, 'writer_prompt.md'), 'w', encoding='utf-8') as fh:
        fh.write(WRITER.format(name=name, sheets=os.path.join(d, 'sheets'), n=len(pick), u0=pick[0] if pick else 0, units=' '.join(map(str, pick))))
    tiers = {}
    for r in rows:
        tiers[r['tier']] = tiers.get(r['tier'], 0) + 1
    print('exam %s: %d of %d units of %s* (seed %d; tiers %s), %d code-only sheets in %s' % (
        name, len(pick), len(have), prefix, seed, ', '.join('%d: %d' % kv for kv in sorted(tiers.items())), len(rows), os.path.join(d, 'sheets')))
    print('writer brief: %s' % os.path.join(d, 'writer_prompt.md'))
    print('next: a writer agent that never sees the library writes the questions and runs  py tools\\q\\q.py exam seal %s FILE' % name)
    return 0


# ---------------------------------------------------------------------------------------------------------------- answers: parse and compare
def parse_addr(v):
    if isinstance(v, int) and not isinstance(v, bool):      # a JSON number: the address itself
        return v if 0 <= v < 1 << 32 else None
    m = ADDR_RX.search(str(v if v is not None else ''))
    return int(m.group(1), 16) if m else None


def parse_num(v):
    if isinstance(v, bool):
        return None
    if isinstance(v, (int, float)):
        return v
    m = NUM_RX.search(str(v if v is not None else ''))
    if not m:
        return None
    t = m.group(0)
    if re.match(r'[-+]?0[xX]', t):
        return int(t, 16)
    if re.search(r'[.eE]', t):
        return float(t)
    return int(t)


def norm_text(v):
    return re.sub(r'\s+', ' ', str(v)).strip().strip('.;,').strip().lower()


def norm_item(v, kind):
    if kind == 'address':
        return parse_addr(v)
    if kind in ('offset', 'number'):
        return parse_num(v)
    if kind == 'text':
        return norm_text(v)
    s = str(v).strip()                      # auto: a whole address / number token is a value, anything else is text
    if ADDR_RX.fullmatch(s):
        return parse_addr(s)
    if NUM_RX.fullmatch(s):
        return parse_num(s)
    return norm_text(s)


def split_list(v, kind=None):
    """a list answer's items; a string splits on , ; newline (and on ' and ' for value items: 'sub_A and sub_B')"""
    if isinstance(v, list):
        return [x for x in v if str(x).strip()]
    rx = r'\s*[,;\n]\s*' if kind == 'text' else r'\s*[,;\n]\s*|\s+and\s+'
    return [x for x in re.split(rx, str(v or '')) if x.strip()]


def num_eq(a, b):
    """equal numbers; two integers also when they are one 32-bit pattern (-1 == 0xFFFFFFFF: the code compares words)"""
    if a is None or b is None:
        return False
    if isinstance(a, int) and isinstance(b, int):
        return a == b or (-(1 << 31) <= min(a, b) and max(a, b) < (1 << 32) and (a - b) % (1 << 32) == 0)
    return math.isclose(float(a), float(b), rel_tol=1e-6, abs_tol=1e-9)


def strict(v, kind):
    """a writer's key must BE one value of its kind (the answerer's text is searched; the key is not: "4C" is no offset, not 4)"""
    if isinstance(v, (int, float)) and not isinstance(v, bool):
        return True
    s = str(v).strip()
    if kind == 'address':
        return bool(ADDR_RX.fullmatch(s))
    return bool(NUM_RX.fullmatch(s) or (re.fullmatch(r'[-+]?(?:\d+\.\d*|\.\d+|\d+)[fF]', s)))


def choice_index(v, options):
    s = str(v if v is not None else '').strip()
    t = norm_text(s)
    for i, o in enumerate(options):          # the option's own text first (an option may be one letter or the word "none")
        if norm_text(o) == t:
            return i
    m = re.fullmatch(r'\(?([A-Za-z])\)?[.)]?', s)
    if m and len(options) <= 26 and len(s) <= 3:
        i = ord(m.group(1).lower()) - ord('a')
        if 0 <= i < len(options):
            return i
    m = re.fullmatch(r'\(?([A-Za-z])[.):]\s+(.+)', s, re.S)      # "b) the text": the letter and the text must name the same option
    if m:
        i = ord(m.group(1).lower()) - ord('a')
        if 0 <= i < len(options) and norm_text(options[i]) == norm_text(m.group(2)):
            return i
    return None


def key_of(q):
    """the writer's answer -> the sealed key (a JSON value) for its kind; ExamError when it does not parse"""
    k, a = q['kind'], q.get('answer')
    if a is None or (isinstance(a, str) and not a.strip()):
        raise ExamError('no answer')
    if k == 'address':
        v = parse_addr(a)
        if v is None or not strict(a, k):
            raise ExamError('answer %r is not one address (0x82XXXXXX / sub_82XXXXXX)' % a)
        return v
    if k == 'offset':
        v = parse_num(a)
        if not isinstance(v, int) or not strict(a, k):
            raise ExamError('answer %r is not one integer offset (0x = hex, else decimal)' % a)
        return v
    if k == 'number':
        v = parse_num(a)
        if v is None or not strict(a, k):
            raise ExamError('answer %r is not one number' % a)
        return v
    if k == 'choice':
        opts = q.get('options')
        if not isinstance(opts, list) or not 2 <= len(opts) <= 8 or len({norm_text(o) for o in opts}) != len(opts):
            raise ExamError('choice needs 2-8 distinct options')
        i = choice_index(a, opts)
        if i is None:
            raise ExamError('answer %r is not one of the options' % a)
        return i
    ik = q.get('items')
    if ik is not None and ik not in ITEM_KINDS:
        raise ExamError('items must be one of %s' % (ITEM_KINDS,))
    items = split_list(a, ik)
    vals = [norm_item(x, ik) for x in items]
    if not 1 <= len(vals) <= 8 or any(v is None for v in vals) or (ik in ('address', 'offset', 'number') and not all(strict(x, ik) for x in items)):
        raise ExamError('list answer needs 1-8 parseable items, each one value of its kind (got %r)' % (a,))
    return sorted(set(vals), key=lambda x: (str(type(x)), x))


def judge(q, key, given):
    """-> (passed, why)"""
    k = q['kind']
    if k == 'choice' and given is not None and choice_index(given, q['options']) is not None:
        pass                                 # an option's own text ("none") is an answer, never "no answer"
    elif given is None or (isinstance(given, str) and given.strip().lower() in ('', 'unknown', '?', 'n/a', 'none')):
        return False, 'no answer'
    if k == 'address':
        v = parse_addr(given)
        return v == key, ('given %s' % ('0x%08X' % v if v is not None else 'no address'))
    if k in ('offset', 'number'):
        v = parse_num(given)
        return num_eq(v, key), 'given %s' % (v,)
    if k == 'choice':
        i = choice_index(given, q['options'])
        return i == key, 'given %s' % ('option %s' % chr(ord('a') + i) if i is not None else 'no option')
    vals = {norm_item(x, q.get('items')) for x in split_list(given, q.get('items'))}
    want = set(key)
    if vals == want:
        return True, 'given the set'
    if all(isinstance(x, (int, float)) for x in vals | want) and len(vals) == len(want):
        ok = all(any(num_eq(a, b) for b in want) for a in vals) and all(any(num_eq(a, b) for a in vals) for b in want)     # both ways: two given values near one key value is not the set
        return ok, 'given %s' % sorted(vals, key=str)
    return False, 'given %s (missing %s, extra %s)' % (sorted(vals, key=str), sorted(want - vals, key=str), sorted(vals - want, key=str))


def show_key(q, key):
    k = q['kind']
    if k == 'address':
        return '0x%08X' % key
    if k == 'offset':
        return '0x%X (%d)' % (key, key)
    if k == 'choice':
        return '%s) %s' % (chr(ord('a') + key), q['options'][key])
    if k == 'list':
        return '[%s]' % ', '.join(('0x%X' % x) if isinstance(x, int) and (q.get('items') in ('address', 'offset') or x >= 0x10000) else str(x) for x in key)
    return str(key)


def _tokens(text):
    out = []
    for t in re.findall(r'[A-Za-z0-9_.+-]+', str(text)):
        t = t.strip('.')
        if ADDR_RX.fullmatch(t):
            out.append(parse_addr(t))
        elif NUM_RX.fullmatch(t):
            out.append(parse_num(t))
    return out


def leaks(q, key):
    """True when the question text holds its own answer (a value >= 10 among its tokens; a choice never leaks this way)"""
    k = q['kind']
    if k == 'choice':
        return False
    vals = key if k == 'list' else [key]
    toks = _tokens(q.get('q', ''))
    for v in vals:
        if isinstance(v, (int, float)) and abs(v) >= 10 and any(num_eq(v, t) for t in toks):
            return True
    texts = [v for v in vals if isinstance(v, str)]          # text items: a leak only when the question names every one of them
    return bool(texts) and all(re.search(r'(?<!\w)%s(?!\w)' % re.escape(v), norm_text(q.get('q', ''))) for v in texts)


# ---------------------------------------------------------------------------------------------------------------- seal / ask / answer
def cmd_seal(rest):
    name = _pos(rest, 0, 'exam seal NAME FILE')
    path = _pos(rest, 1, 'exam seal NAME FILE')
    d = exam_dir(name)
    meta = jload(os.path.join(d, 'meta.json'))
    if os.path.exists(os.path.join(d, 'sealed.json')) and '--force' not in rest:
        raise ExamError('exam %s is already sealed; --force replaces its questions (and drops its answers and grades)' % name)
    doc = jload(path)
    qs = doc.get('questions') if isinstance(doc, dict) else doc
    if not isinstance(qs, list) or not qs:
        raise ExamError('%s: {"questions": [...]} with at least one question' % path)
    units = {r['unit']: r for r in meta['units']}
    errs, sealed, per = [], [], {}
    for i, q in enumerate(qs, 1):
        lab = 'question %d' % i
        try:
            if not isinstance(q, dict):
                raise ExamError('not an object')
            if q.get('kind') not in KINDS:
                raise ExamError('kind must be one of %s' % (KINDS,))
            if not str(q.get('q') or '').strip():
                raise ExamError('no question text (q)')
            try:
                u = int(q.get('unit'))
            except (TypeError, ValueError):
                raise ExamError('unit %r is not a unit id' % q.get('unit'))
            if u not in units:
                raise ExamError('unit %d is not a unit of this exam' % u)
            f = parse_addr(q.get('func'))
            if f is None or 'sub_%08X' % f not in units[u]['members']:
                raise ExamError('func %r is not a function of unit %d' % (q.get('func'), u))
            key = key_of(q)
            if leaks(q, key):
                raise ExamError('the question text holds its own answer')
            per[u] = per.get(u, 0) + 1
            if per[u] > 2:
                raise ExamError('unit %d: more than 2 questions' % u)
            row = {'id': 'Q%02d' % i, 'unit': u, 'func': 'sub_%08X' % f, 'kind': q['kind'], 'q': str(q['q']).strip()}
            if q['kind'] == 'choice':
                row['options'] = [str(o) for o in q['options']]
            if q['kind'] == 'list' and q.get('items'):
                row['items'] = q['items']
            row['key'] = key
            row['answer_raw'] = q.get('answer')
            sealed.append(row)
        except ExamError as e:
            errs.append('%s (unit %s): %s' % (lab, q.get('unit') if isinstance(q, dict) else '?', e))
    if errs:
        print('REFUSED: %d of %d questions are bad; nothing sealed:' % (len(errs), len(qs)))
        for e in errs:
            print('  ' + e)
        return 1
    pub = []
    for r in sealed:
        p = {k: v for k, v in r.items() if k not in ('key', 'answer_raw', 'func')}
        if PLANT == 'leak':
            p['answer'] = r['answer_raw']
        pub.append(p)
    jsave(os.path.join(d, 'sealed.json'), {'name': name, 'sealed': time.strftime('%Y-%m-%d %H:%M'), 'questions': sealed})
    jsave(os.path.join(d, 'questions.json'), {'name': name, 'questions': pub})
    jsave(os.path.join(d, 'state.json'), {'round': 1, 'asked': [r['id'] for r in sealed]})
    for f in os.listdir(d):
        if f == 'answers.json' or re.fullmatch(r'grade_r\d+\.json', f):
            os.remove(os.path.join(d, f))
    none = sorted(set(units) - set(per))
    print('sealed %d questions over %d units (%s)%s; keys in %s, the answerer gets only questions.json' % (
        len(sealed), len(per), ', '.join('%s %d' % (k, sum(1 for r in sealed if r['kind'] == k)) for k in KINDS if any(r['kind'] == k for r in sealed)),
        '; %d units have no question: %s' % (len(none), ' '.join(map(str, none))) if none else '', os.path.join(d, 'sealed.json')))
    return 0


RULES = r"""RULES (library only): answer from the LIBRARY alone: q read show UNIT | q read unit UNIT | q read system NAME | q read members PAGE | q fact WORDS |
q db FUNC | q note NAME | q show docs\FILE:N-M, and the docs\systems / docs\renderer pages. Never read code: no decomp / asm / look / branches /
callers / ours / find, no src\ or generated\ file; never open out\exam\ (the sealed keys and the code sheets live there). q refuses the code verbs
while the switch is on. When the library does not hold the answer, answer "unknown": a failed question is a settle target, not a penalty to dodge.
Answers: one JSON file {"answers": [{"id": "Q01", "answer": "...", "seconds": 4, "source": "q read show 1234"}]}
  address "0x82XXXXXX" or "sub_82XXXXXX" | offset "0x1A0" or 416 | number "60" / "0.25" | choice the option's letter or text | list ["a", "b"] (a set)
Store: py tools\q\q.py exam answer {name} FILE"""


def _ask_view(name, d, ids):
    pub = {p['id']: p for p in jload(os.path.join(d, 'questions.json'))['questions']}
    st = jload(os.path.join(d, 'state.json'))
    print('exam %s, round %d: %d question(s)' % (name, st['round'], len(ids)))
    print(RULES.replace('{name}', name))
    print()
    for i in ids:
        p = pub[i]
        print('%s (unit %d) [%s] %s' % (i, p['unit'], p['kind'], p['q']))
        for k, o in enumerate(p.get('options') or []):
            print('     %s) %s' % (chr(ord('a') + k), o))
        if p.get('items'):
            print('     (a list of %s values)' % p['items'])


def _need_switch(what):
    if not qlibonly.on():
        raise ExamError('%s needs the library-only switch on: py tools\\q\\q.py exam lock NAME --minutes 30 (scope: this folder), or %s=1' % (what, qlibonly.ENV))


def cmd_ask(rest):
    name = _pos(rest, 0, 'exam ask NAME')
    d = exam_dir(name)
    if not os.path.exists(os.path.join(d, 'questions.json')):
        raise ExamError('exam %s is not sealed yet' % name)
    _need_switch('exam ask')
    _ask_view(name, d, jload(os.path.join(d, 'state.json'))['asked'])
    return 0


def cmd_answer(rest):
    name = _pos(rest, 0, 'exam answer NAME FILE')
    path = _pos(rest, 1, 'exam answer NAME FILE')
    d = exam_dir(name)
    _need_switch('exam answer')
    st = jload(os.path.join(d, 'state.json'))
    doc = jload(path)
    ans = doc.get('answers') if isinstance(doc, dict) else doc
    if not isinstance(ans, list):
        raise ExamError('%s: {"answers": [{"id": "Q01", "answer": ...}]}' % path)
    asked = set(st['asked'])
    store = jload(os.path.join(d, 'answers.json'), {})
    rnd = store.setdefault(str(st['round']), {})
    bad, n = [], 0
    for a in ans:
        if not isinstance(a, dict) or a.get('id') not in asked:
            bad.append(str(a.get('id') if isinstance(a, dict) else a))
            continue
        sec = a.get('seconds')
        rnd[a['id']] = {'answer': a.get('answer'), 'seconds': sec if isinstance(sec, (int, float)) else None, 'source': a.get('source'),
                        'when': time.strftime('%Y-%m-%d %H:%M:%S'), 'library_only': True}
        n += 1
    jsave(os.path.join(d, 'answers.json'), store)
    print('stored %d answer(s) for round %d (%d of %d asked answered)%s' % (
        n, st['round'], len(set(rnd) & asked), len(asked), '; not asked this round, skipped: %s' % ' '.join(bad) if bad else ''))
    return 0


# ---------------------------------------------------------------------------------------------------------------- grade / reask
def grade(name):
    d = exam_dir(name)
    sealed = {r['id']: r for r in jload(os.path.join(d, 'sealed.json'))['questions']}
    st = jload(os.path.join(d, 'state.json'))
    rnd = jload(os.path.join(d, 'answers.json'), {}).get(str(st['round']), {})
    res = []
    for i in st['asked']:
        q = sealed[i]
        a = rnd.get(i)
        ok, why = judge(q, q['key'], a['answer'] if a else None)
        res.append({'id': i, 'pass': bool(ok), 'why': why, 'given': a['answer'] if a else None, 'seconds': a.get('seconds') if a else None})
    g = {'round': st['round'], 'when': time.strftime('%Y-%m-%d %H:%M'), 'results': res}
    jsave(os.path.join(d, 'grade_r%d.json' % st['round']), g)
    return d, sealed, st, g


def cmd_grade(rest):
    name = _pos(rest, 0, 'exam grade NAME [--failed FILE] [--json]')
    d, sealed, st, g = grade(name)
    meta = jload(os.path.join(d, 'meta.json'))
    pages = {r['unit']: r.get('pages') or [] for r in meta['units']}
    res = g['results']
    failed = [r for r in res if not r['pass']]
    ever = set()
    for f in os.listdir(d):
        if re.fullmatch(r'grade_r\d+\.json', f):
            ever |= {r['id'] for r in jload(os.path.join(d, f))['results'] if r['pass']}
    units = sorted({sealed[r['id']]['unit'] for r in failed})
    if _opt(rest, '--failed'):
        with open(_opt(rest, '--failed'), 'w', encoding='utf-8') as fh:
            fh.write(''.join('%d\n' % u for u in units))
    if '--json' in rest:
        print(json.dumps({'name': name, 'round': st['round'], 'passed': len(res) - len(failed), 'asked': len(res), 'passed_ever': len(ever),
                          'total': len(sealed), 'failed': [dict(r, unit=sealed[r['id']]['unit'], func=sealed[r['id']]['func'], kind=sealed[r['id']]['kind'],
                                                                 q=sealed[r['id']]['q'], expected=show_key(sealed[r['id']], sealed[r['id']]['key'])) for r in failed],
                          'failed_units': units}, indent=1))
        return 0
    secs = sorted(r['seconds'] for r in res if isinstance(r.get('seconds'), (int, float)))
    answered = sum(1 for r in res if r['why'] != 'no answer')
    print('exam %s round %d: %d of %d passed (%.0f%%); answered %d; %s; over every round %d of %d questions passed' % (
        name, st['round'], len(res) - len(failed), len(res), 100.0 * (len(res) - len(failed)) / max(1, len(res)), answered,
        ('median %.1f s per answer (%d timed)' % (secs[len(secs) // 2], len(secs))) if secs else 'no answer timed', len(ever), len(sealed)))
    pp = {}
    for r in res:
        for p in pages.get(sealed[r['id']]['unit']) or ['?']:
            a = pp.setdefault(p, [0, 0])
            a[0] += r['pass']
            a[1] += 1
    print('per page: ' + ', '.join('%s %d/%d' % (p, a[0], a[1]) for p, a in sorted(pp.items())))
    if failed:
        print('FAILED (each names the unit and function it came from: the settle-probe targets):')
        for r in failed:
            q = sealed[r['id']]
            print('  %s unit %d %s [%s] expected %s; %s: %s' % (r['id'], q['unit'], q['func'], q['kind'], show_key(q, q['key']), r['why'], q['q']))
        print('units to settle (%d): %s' % (len(units), ' '.join(map(str, units))))
        if _opt(rest, '--failed'):
            print('unit list: %s   (py tools\\q\\q.py topup --units @%s ; a probe brief names the questions above)' % (_opt(rest, '--failed'), _opt(rest, '--failed')))
        print('after the library changed: py tools\\q\\q.py exam reask %s' % name)
    return 0


def cmd_reask(rest):
    name = _pos(rest, 0, 'exam reask NAME')
    d = exam_dir(name)
    st = jload(os.path.join(d, 'state.json'))
    gp = os.path.join(d, 'grade_r%d.json' % st['round'])
    if not os.path.exists(gp):
        raise ExamError('round %d is not graded yet: py tools\\q\\q.py exam grade %s' % (st['round'], name))
    failed = [r['id'] for r in jload(gp)['results'] if not r['pass']]
    if not failed:
        print('exam %s: round %d failed nothing; nothing to re-ask' % (name, st['round']))
        return 0
    st = {'round': st['round'] + 1, 'asked': failed}
    jsave(os.path.join(d, 'state.json'), st)
    _ask_view(name, d, failed)
    return 0


def cmd_status(rest):
    name = _pos(rest, 0, 'exam status NAME')
    d = exam_dir(name)
    meta = jload(os.path.join(d, 'meta.json'))
    st = jload(os.path.join(d, 'state.json'), {})
    rnd = jload(os.path.join(d, 'answers.json'), {}).get(str(st.get('round')), {})
    print('exam %s: %d units of %s* (seed %d, made %s); %s; switch %s' % (
        name, len(meta['units']), meta['system'], meta['seed'], meta['made'],
        ('round %d, %d asked, %d answered, graded %s' % (st['round'], len(st['asked']), len(set(rnd) & set(st['asked'])),
                                                        'yes' if os.path.exists(os.path.join(d, 'grade_r%d.json' % st['round'])) else 'no')) if st else 'not sealed',
        'ON' if qlibonly.on() else 'off'))
    return 0


def cmd_lock(rest):
    _pos(rest, 0, 'exam lock NAME [--minutes 30] [--dir PATH]')
    mins = float(_opt(rest, '--minutes') or 30)
    scope = _opt(rest, '--dir') or os.getcwd()
    try:
        exp = qlibonly.write_window(mins, scope)
    except ValueError as e:
        raise ExamError('exam lock REFUSED: %s' % e)
    print('library-only window ON until %s for q calls under %s (%s); q exam unlock --dir %s ends it (from outside the window)' % (
        time.strftime('%H:%M', time.localtime(exp)), os.path.realpath(scope), qlibonly.FILE, os.path.realpath(scope)))
    return 0


def cmd_unlock(rest):
    scope = _opt(rest, '--dir')
    n = qlibonly.clear_window(scope)
    print('library-only window: %d line(s) removed%s' % (n, ' (%s)' % scope if scope else ' (all)'))
    return 0


# ---------------------------------------------------------------------------------------------------------------- cli
def _pos(rest, i, usage):
    p = [x for k, x in enumerate(rest) if not x.startswith('--') and (k == 0 or not rest[k - 1].startswith('--') or rest[k - 1] in ('--force', '--json'))]
    if len(p) <= i:
        raise ExamError(usage)
    return p[i]


def _opt(rest, flag):
    return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else None


CMDS = {'make': cmd_make, 'seal': cmd_seal, 'ask': cmd_ask, 'answer': cmd_answer, 'grade': cmd_grade, 'reask': cmd_reask, 'status': cmd_status,
        'lock': cmd_lock, 'unlock': cmd_unlock}


def main(argv):
    if not argv or argv[0] in ('-h', '--help') or argv[0] not in CMDS:
        print(__doc__)
        return 0 if argv and argv[0] in ('-h', '--help') else 2
    return CMDS[argv[0]](argv[1:])


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
