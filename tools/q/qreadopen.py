r"""q read open (S111 R100OPEN): every stored system page ends with a `Next to read or observe:` list (what is not known yet).
This collects them as numbered rows, folds near-identical items across pages, tags each row with the KIND of answer it needs,
and keeps a status per row (open / answered with the note + claim that answered it / unreachable with why).

    py tools/q/q.py read open [--page REGEX] [--where REGEX] [--kind K] [--all] [--json]   the OPEN rows (default); --all adds answered / unreachable
    py tools/q/q.py read open done N|KEY --note NOTE --claim CLAIM                         mark a row answered (the probe note + the claim in it)
    py tools/q/q.py read open unreachable N|KEY --why TEXT                                 mark a row unreachable (named why)
    py tools/q/q.py read open reopen N|KEY                                                 clear a status

Numbers: every row of the page set (any status) numbered in page-name order; the 8-hex KEY is the hash of the row's normalized text and
survives a renumbering (use it in notes). Status lives in table open_status of read.s2.db (the store itself; never rebuilt).
Kinds (simple text rules, first match wins): ours (a cross-check vs our code), runtime (a value at run time), layout (a field / layout from
code), owner (a caller / reader / owner / identity from code), other.
"""
import hashlib
import json
import os
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadsys  # noqa: E402

KINDS = ('ours', 'runtime', 'layout', 'owner', 'other')
KIND_RULES = (
    ('ours', r'\bours?\b|cross-?check|\bvs\.?\b|\bcompare|against our|agrees? with|feed bar'),
    ('runtime', r'run[- ]?time|at run|\b(?:recorded|real|live) (?:run|session)|\bobserv\w*|per frame|each frame|how often|how many|actual value|live value|'
                r'\b(?:size|dimensions?|resolution|width|height)\b.{0,30}\b(?:target|texture|buffer|surface|render)|'
                r'\b(?:target|texture|buffer|surface)\b.{0,30}\b(?:size|dimensions?|resolution)\b|which value|what value|when (?:does|is|it)'),
    ('layout', r'field map|\blayout|\bfields?\b|\bstruct\w*|\boffsets?\b|\+\s?\d+|\bstride|\brecord (?:format|layout)|\bformat of|'
               r'\bbytes\b|\bwhat each\b|\bmeaning of\b|\bmembers?\b|dispatch table|command numbers?|\bop(?:code)?s?\b|op codes|\brecord tags?\b'),
    ('owner', r'\bcallers?\b|\bcallees?\b|\bconsumers?\b|\bwhich (?:code|renderer|function|pass|node|reader|class|object|module)|\bwho\b|'
              r'\breads? (?:it|them|the)|\bwrites?\b|\bowner|\bbelongs?\b|\bwhat (?:object|class|kind)|\bclass\b|\bname of\b|\bnamed\b|'
              r'\bsingleton|\bwhat (?:slots?|the global|this|that)\b|\bwhat \S+ (?:is|are|does|do)\b|\bwhether\b|\bwhich\b|'
              r'\bwhat\b.{0,60}\b(?:is|are|does|do|draws?|controls?|means?|mean|holds?|selects?|stand for)\b|\bidentify\b|\bstrings?\b'),
)
KIND_RX = [(k, re.compile(p, re.I)) for k, p in KIND_RULES]

STATUS_TABLE = ('create table if not exists open_status(key text primary key, status text, note text, claim text, why text, '
                'text text, when_ text)')

UNIT_LIST = re.compile(r'\bunits?\s+((?:\d+(?:\s*(?:,|and|/|&|\+)\s*)?)+)', re.I)
ADDR = re.compile(r'(?<![0-9A-Za-z_])(?:0x|vt|sub_)?(8[0-9A-Fa-f]{7})(?![0-9A-Za-z_])')
STOP = frozenset('the a an of to in is are and or for on by with at as it its this that which what whether be from not how does do'.split())


# ---------------------------------------------------------------- parse
def parse_open(explain):
    """the `Next to read or observe:` bullets at the end of a stored explanation -> [text]"""
    i = explain.rfind(qreadsys.OPEN_HEAD)
    if i < 0:
        return []
    out = []
    for ln in explain[i + len(qreadsys.OPEN_HEAD):].splitlines():
        s = ln.strip()
        if s.startswith('- '):
            out.append(s[2:].strip())
        elif s and out:
            out[-1] += ' ' + s                    # a wrapped bullet
    return [x for x in out if x]


def units_of(text):
    u = []
    for m in UNIT_LIST.finditer(text):
        u.extend(int(x) for x in re.findall(r'\d+', m.group(1)))
    return sorted(set(u))


def addrs_of(text):
    return sorted({m.group(1).upper() for m in ADDR.finditer(text)})


def kind_of(text):
    for k, rx in KIND_RX:
        if rx.search(text):
            return k
    return 'other'


def norm_tokens(text):
    t = re.sub(r'\b(?:0x|vt|sub_)(?=8[0-9a-f]{7}\b)', '', text.lower())
    return [w for w in re.findall(r'[a-z0-9_]+', t) if w not in STOP]


def norm_key(text):
    return hashlib.sha1(' '.join(norm_tokens(text)).encode()).hexdigest()[:8]


def jaccard(a, b):
    a, b = set(a), set(b)
    return len(a & b) / len(a | b) if a and b else 0.0


def same_item(x, y, thresh):
    """near-identical: token Jaccard >= thresh, or the same address set (non-empty) with Jaccard >= thresh - 0.25"""
    j = jaccard(norm_tokens(x['text']), norm_tokens(y['text']))
    if j >= thresh:
        return True
    return bool(x['addrs']) and x['addrs'] == y['addrs'] and j >= thresh - 0.25


def dedup(items, thresh=0.75):
    """items [{page,pos,text,..}] in page order -> rows: the first item of each near-identical group + also [(page,text)] of the others"""
    n = len(items)
    parent = list(range(n))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    for i in range(n):
        for j in range(i + 1, n):
            if items[i]['page'] != items[j]['page'] and same_item(items[i], items[j], thresh):
                parent[find(j)] = find(i)
    groups = {}
    for i in range(n):
        groups.setdefault(find(i), []).append(items[i])
    rows = []
    for g in groups.values():
        first = dict(g[0])
        first['also'] = [(o['page'], o['text']) for o in g[1:]]
        first['pages'] = sorted({o['page'] for o in g})
        first['units'] = sorted({u for o in g for u in o['units']})
        first['addrs'] = sorted({a for o in g for a in o['addrs']})
        rows.append(first)
    rows.sort(key=lambda r: (r['page'], r['pos']))
    return rows


# ---------------------------------------------------------------- collect + status
def collect(c, thresh=0.75):
    """-> rows (numbered 1..N over every stored page, any status), each with key, kind, units, addrs, also"""
    names = qreadsys.stored_names(c)
    items = []
    for nm in names:
        r = c.execute('select explain from system_read where system=? order by id desc limit 1', (nm,)).fetchone()
        for pos, t in enumerate(parse_open(r[0] if r else '')):
            items.append({'page': nm, 'pos': pos, 'text': t, 'units': units_of(t), 'addrs': addrs_of(t)})
    rows = dedup(items, thresh)
    seen = set()
    for i, r in enumerate(rows, 1):
        r['n'] = i
        k = norm_key(r['text'])
        while k in seen:                             # two different items that normalize alike: keep the keys apart
            k = hashlib.sha1((k + str(i)).encode()).hexdigest()[:8]
        seen.add(k)
        r['key'] = k
        r['kind'] = kind_of(r['text'])
    return rows


def status_map(c):
    try:
        return {r[0]: dict(zip(('status', 'note', 'claim', 'why', 'text', 'when'), r[1:])) for r in
                c.execute('select key,status,note,claim,why,text,when_ from open_status')}
    except sqlite3.Error:
        return {}


def mark(path, key, status, note='', claim='', why='', text=''):
    c = qread.open_rw(path)
    c.execute(STATUS_TABLE)
    if status == 'open':
        c.execute('delete from open_status where key=?', (key,))
    else:
        c.execute('insert or replace into open_status(key,status,note,claim,why,text,when_) values (?,?,?,?,?,?,?)',
                  (key, status, note, claim, why, text, time.strftime('%Y-%m-%d %H:%M:%S')))
    c.commit()
    c.close()


def with_status(rows, st):
    for r in rows:
        s = st.get(r['key'])
        r['status'] = s['status'] if s else 'open'
        r['answer'] = s
    return rows


def totals(rows):
    d = sum(1 for r in rows if r['status'] == 'answered')
    u = sum(1 for r in rows if r['status'] == 'unreachable')
    return d, u, len(rows)


def line(r):
    s = '#%d %s [%s] %s%s: %s' % (r['n'], r['key'], r['kind'], r['pages'][0], (' +%d' % (len(r['pages']) - 1)) if len(r['pages']) > 1 else '', r['text'])
    ex = []
    if r['units']:
        ex.append('units ' + ','.join(map(str, r['units'])))
    if r['addrs']:
        ex.append('addrs ' + ','.join(r['addrs']))
    if r['status'] != 'open':
        a = r['answer'] or {}
        ex.append('%s: %s' % (r['status'], a.get('note') + ' / ' + a.get('claim') if r['status'] == 'answered' else a.get('why')))
    return s + ('   | ' + '; '.join(ex) if ex else '')


# ---------------------------------------------------------------- command line
def main(rest, path=None):
    def opt(flag, default=None):
        return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else default
    pos = [x for i, x in enumerate(rest) if not x.startswith('--') and (i == 0 or not rest[i - 1].startswith('--'))]
    sub = pos[0] if pos and pos[0] in ('done', 'unreachable', 'reopen') else None
    c = qread.open_ro(path)
    if c is None:
        print('nothing stored yet')
        return 0
    allrows = with_status(collect(c), status_map(c))
    scope = [r for r in allrows if not opt('--page') or any(re.search(opt('--page'), p) for p in r['pages'])]     # numbers stay the global ones
    c.close()
    if sub:
        if len(pos) < 2:
            raise qread.ReadError('q read open %s N|KEY ...' % sub)
        ref = pos[1].lstrip('#')
        hit = [r for r in allrows if r['key'] == ref or (ref.isdigit() and r['n'] == int(ref))]
        if len(hit) != 1:
            raise qread.ReadError('q read open %s: %r matches %d rows (a number of the full list, or an 8-hex key)' % (sub, pos[1], len(hit)))
        r = hit[0]
        if sub == 'done':
            if not (opt('--note') and opt('--claim')):
                raise qread.ReadError('q read open done N|KEY --note NOTE --claim CLAIM (both: the note and the claim in it that answered the row)')
            mark(path, r['key'], 'answered', note=opt('--note'), claim=opt('--claim'), text=r['text'])
        elif sub == 'unreachable':
            if not opt('--why'):
                raise qread.ReadError('q read open unreachable N|KEY --why TEXT')
            mark(path, r['key'], 'unreachable', why=opt('--why'), text=r['text'])
        else:
            mark(path, r['key'], 'open')
        print('row #%d %s: %s' % (r['n'], r['key'], {'done': 'answered', 'unreachable': 'unreachable', 'reopen': 'open'}[sub]))
        return 0
    shown = [r for r in scope if ('--all' in rest or r['status'] == 'open') and (not opt('--kind') or r['kind'] == opt('--kind'))]
    d, u, t = totals(scope)
    if '--json' in rest:
        print(json.dumps({'rows': [{k: r[k] for k in ('n', 'key', 'kind', 'status', 'page', 'pages', 'text', 'units', 'addrs', 'also', 'answer')} for r in shown],
                          'done': d, 'unreachable': u, 'total': t}, indent=1))
        return 0
    for r in shown:
        print(line(r))
    kinds = {}
    for r in scope:
        if r['status'] == 'open':
            kinds[r['kind']] = kinds.get(r['kind'], 0) + 1
    print('done %d / total %d  (answered %d, unreachable %d, open %d: %s; %d near-identical items folded into these rows)' %
          (d + u, t, d, u, t - d - u, ' '.join('%s %d' % kv for kv in sorted(kinds.items())) or 'none', sum(len(r['also']) for r in scope)))
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except qread.ReadError as e:
        print('q: %s' % e, file=sys.stderr)
        sys.exit(2)
