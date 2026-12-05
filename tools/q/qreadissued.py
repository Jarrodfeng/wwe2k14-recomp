r"""qreadissued (S112 lane DEEPINFER): which units were GIVEN their code, and the rule that makes a reading count as deep-read from that, not from a flag.

    py tools/q/q.py read issued --dir DIR [--db PATH] [--dry]     back-fill: record every sheet of DIR that carries a deep block, issued at the file's mtime

Jarrod, 2026-11-29: "if flags and such are incorrectly marking our understanding as poor there not ideal". The `--deep` flag of `q read store` was a promise
by the labeller; the tool KNOWS which units it gave a decomp block (qreadweak.write / qreadunits.write with deep N). Every such write records one row per
sheet in the read store (additive table deep_issued: unit_id, kind 'deep', issued_at, outdir, tokens) in ONE short transaction; no other table is touched.

`tokens` = the DECOMP-ONLY tokens of that sheet: what the deep block (from its `deep read` line to the end) names that the rest of the same sheet does not:
a field offset (+N / +0xN, N >= 4), an absolute address / function address (0x.., 8xxxxxxx, sub_8xxxxxxx; all one kind), a number of the block's `constants:` line
(>= 16), a callee / function name with an underscore (>= 8 chars) in the block's lines. A labeller that read only the header, strings or callees of the sheet cites
none of them.

Deep-read rule (qreadcode.code_read_sets): the unit's BEST reading (qreadbest) is a MODEL reading (not `tool`), medium / high, not refuted by a probe, stored at or
after a deep sheet was issued for that unit, and its `because:` text cites at least one decomp-only token of an issued sheet. The `--deep` flag is no longer
needed (kept: it is only reported). classify() names the cases a reader of the coverage output must see:
  deep         counted
  noflag       counted though stored without --deep (the flag was forgotten)
  nocite       a sheet was issued, the reading came after, but it cites nothing of the block (read from headers / strings / callees)
  flag_nosheet stored with --deep but no deep sheet issued before it: NOT counted
  notread      S112 TOPUPNOTREAD: the best reading names a function it did not read (`sub_X (not read)`, qnotread.of_reading): NOT counted, the unit is open
               (`q topup` sends those functions); S112 TOPUPBOUND (qreadbound.notread): only a member of the unit itself or an orphan counts, a member of
               another unit is that unit's business, as in `q topup`
"""
import json
import os
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

KIND = 'deep'
MARK = 'deep read'
CF_HEAD = 'code-first sheet'                  # first line of a code-first sheet (qreadcodefirst.py)
CF_FACTS = 'facts the code does not show'     # the line that ends its decomp block
CONF = ('medium', 'high')
TABLE = ('create table if not exists deep_issued(unit_id integer, kind text, issued_at text, outdir text, tokens text);'
         'create index if not exists deep_issued_u on deep_issued(unit_id);')
OFF = re.compile(r'\+\s?(0x[0-9a-fA-F]+|\d+)\b')
HEX = re.compile(r'\b0x[0-9a-fA-F]{3,}\b|\b8[0-9A-Fa-f]{7}\b|\bsub_([0-9A-Fa-f]{8})\b')
NUM = re.compile(r'\b(0x[0-9a-fA-F]+|\d+)\b')
NAME = re.compile(r'\b[A-Za-z][A-Za-z0-9]*_[A-Za-z0-9_]{6,}\b')
CODE_OFF = re.compile(r'^\s*\+[0-9A-Fa-f]+(?=\s)|//\s*\+[0-9A-Fa-f]+,')       # the decomp's own instruction offsets (`+34  r3 = ..`, `// +4C, skips`) are hex code positions, not fields
SKIP_NAME =re.compile(r'^(sub_[0-9A-Fa-f]{8}|in_r\d+|ret_?\w*|__\w+|wwe2k14_recomp\w*)$')
POS = re.compile(r'\+\s?(?:0x)?([0-9A-Fa-f]+)\b')                             # a `+N` as a reading writes it, read as a HEX code position ('p:%x')


def positions(lines):
    """the decomp's own instruction positions (CODE_OFF: `+34  r3 = ..`, `// +4C,`) of block lines -> {'p:34', 'p:4c'} (S111 POSTOK: a block with no field,
    address, constant or callee, e.g. a 7-instruction predicate, still has its positions; before, no reading of such a block could ever count as read)"""
    out = set()
    for ln in lines:
        for m in CODE_OFF.finditer(ln):
            out.add('p:%x' % int(m.group(0).split('+')[1].rstrip(','), 16))
    return out


def _int(s):
    return int(s, 16) if s.lower().startswith('0x') else int(s)


def _tok_common(text):
    """offsets, addresses, names of one text -> set of 'o:N' / 'a:N' / 'n:name'"""
    out = set()
    for m in OFF.finditer(text):
        v = _int(m.group(1))
        if v >= 4:
            out.add('o:%d' % v)
    for m in HEX.finditer(text):
        s = m.group(0)
        s = m.group(1) if m.group(1) else s
        out.add('a:%d' % (int(s, 16)))
    for m in NAME.finditer(text):
        if not SKIP_NAME.match(m.group(0)):
            out.add('n:' + m.group(0))
    return out


def split_sheet(text):
    """-> (rest, deep block) of a sheet text; the block starts at the last line that begins with `deep read`; ('text', '') when it has none.
    A code-first sheet (qreadcodefirst.py: first line starts with CF_HEAD) has its block FIRST: it runs from `deep read` to the CF_FACTS line, the rest is the
    lines around it."""
    if text.startswith(CF_HEAD):
        i = text.find('\n' + MARK)
        j = text.find('\n' + CF_FACTS, i + 1) if i >= 0 else -1
        if i >= 0 and j > i:
            return text[:i + 1] + text[j + 1:], text[i + 1:j]
    i = text.rfind('\n' + MARK)
    if i < 0:
        return text, ''
    return text[:i], text[i + 1:]


def sheet_tokens(text):
    """the decomp-only tokens of a sheet text (sorted list; empty when no deep block)"""
    rest, deep = split_sheet(text)
    if not deep:
        return []
    raw = [ln for ln in deep.split('\n')[1:] if not ln.lstrip().startswith(';') and 'listing generated' not in ln]
    lines = [CODE_OFF.sub('', ln) for ln in raw]
    body = '\n'.join(lines)
    toks = _tok_common(body) | positions(raw)
    for ln in lines:
        if ln.strip().startswith('constants:'):
            for m in NUM.finditer(ln.split(':', 1)[1]):
                if _int(m.group(1)) >= 16:
                    toks.add('c:%d' % _int(m.group(1)))
    return sorted(toks - tokens_of(rest))


def tokens_of(text):
    """every token kind of a free text (a sheet's rest, or a reading's because:): offsets, addresses, names, plain numbers"""
    out = _tok_common(text)
    for m in NUM.finditer(text):
        v = _int(m.group(1))
        if v >= 16:
            out.add('c:%d' % v)
    for m in POS.finditer(text):
        out.add('p:%x' % int(m.group(1), 16))
    return out


def cited(because, issued_tokens):
    """the issued decomp-only tokens a reading's because: text cites"""
    return tokens_of(because or '') & set(issued_tokens)


# ------------------------------------------------------------------------------------------------------------------ the table
def _connect(db=None):
    import qread
    path = db or qread.READ_DB
    if not os.path.exists(path):
        qread.open_rw(path).close()
    return sqlite3.connect(path, timeout=30)


def record(units, outdir, db=None, when=None, mtimes=False, files=None):
    """one deep_issued row per unit whose sheet DIR/U.txt carries a deep block (tokens from the file); ONE short transaction; idempotent per (unit, outdir, issued_at)
    -> number of rows written. mtimes: issued_at = the file's mtime (back-fill), else `when` or now. files [(unit, file name)]: the sheets of a unit in several parts
    (U_1.txt ..): one row per unit with the union of the parts' tokens, and (S112 FUNCREAD, qreadfunc.py) one deep_issued_func row per function block of every sheet."""
    import qreadfunc
    rows, texts = {}, []
    now = when or time.strftime('%Y-%m-%d %H:%M:%S')
    for u, name in (files if files is not None else [(u, '%d.txt' % u) for u in units]):
        p = os.path.join(outdir, name)
        if not os.path.isfile(p):
            continue
        with open(p, encoding='utf-8', errors='replace') as fh:
            text = fh.read()
        if MARK not in text:
            continue
        at = time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(os.path.getmtime(p))) if mtimes else now
        prev = rows.get(u)
        rows[u] = (u, KIND, at if not prev else min(at, prev[2]), os.path.abspath(outdir), sorted(set(sheet_tokens(text)) | (set(prev[4]) if prev else set())))
        texts.append((u, text, at))
    if not rows:
        return 0
    c = _connect(db)
    n = 0
    try:
        c.executescript(TABLE + qreadfunc.FTABLE)
        c.execute('begin immediate')
        for r in rows.values():
            tk = json.dumps(r[4], separators=(',', ':'))
            if not c.execute('select 1 from deep_issued where unit_id=? and outdir=? and issued_at=?', (r[0], r[3], r[2])).fetchone():
                c.execute('insert into deep_issued values (?,?,?,?,?)', (r[0], r[1], r[2], r[3], tk))
                n += 1
            else:
                c.execute('update deep_issued set tokens=? where unit_id=? and outdir=? and issued_at=?', (tk, r[0], r[3], r[2]))      # the same issue again: tokens refreshed
        for u, text, at in texts:
            qreadfunc.record_funcs(c, u, text, rows[u][2], os.path.abspath(outdir))
        c.commit()
    finally:
        c.close()
    return n


def load(c):
    """{unit: [(issued_at, tokens list)]}; {} when the table does not exist yet"""
    try:
        cur = c.execute('select unit_id, issued_at, tokens from deep_issued where kind=?', (KIND,))
        out = {}
        for u, at, tk in cur:
            out.setdefault(u, []).append((at or '', json.loads(tk or '[]')))
        return out
    except sqlite3.OperationalError:
        return {}


# ------------------------------------------------------------------------------------------------------------------ the rule
def classify(c):
    """-> dict(deep, tool, noflag, nocite, flag_nosheet, notread: sets of unit ids) from the read store connection c"""
    import qreadbest
    import qreadbound
    import qreadcode
    per = {}
    for r in qreadbest.rows(c):
        per.setdefault(r['unit_id'], []).append(r)
    iss = load(c)
    out = {k: set() for k in ('deep', 'tool', 'noflag', 'nocite', 'flag_nosheet', 'notread')}
    for u, rs in per.items():
        b = qreadbest.ranked(rs)[0]
        if any(r.get('model') == qreadcode.TOOL_MODEL and r.get('batch') == qreadcode.TOOL_BATCH and r.get('confidence') in CONF for r in rs):
            out['tool'].add(u)
        if b.get('model') == qreadcode.TOOL_MODEL or b.get('confidence') not in CONF or qreadbest.tier(b) < 0:
            continue
        before = [(at, tk) for at, tk in iss.get(u, []) if at <= (b.get('when_') or '')]
        if not before:
            if b.get('deep'):
                out['flag_nosheet'].add(u)
            continue
        toks = set()
        for _at, tk in before:
            toks.update(tk)
        if qreadbound.notread(b):          # S112 TOPUPBOUND: only names of the unit's own members and orphans keep it open
            out['notread'].add(u)
        elif cited(b.get('because'), toks):
            out['deep'].add(u)
            if not b.get('deep'):
                out['noflag'].add(u)
        else:
            out['nocite'].add(u)
    return out


def render(d, members=None):
    """the coverage lines that make a wrong flag / a reading that does not cite its code visible"""
    def n(k):
        return len(d[k] & members) if members is not None else len(d[k])
    return ['== deep-read rule (qreadissued.py): best reading is a model reading, medium / high, not refuted, stored after a deep sheet was issued, and its because: cites'
            ' a token only the decomp block of that sheet has (offset, address, constant, callee name)',
            '  deep-read %d (of them %d stored WITHOUT --deep); deep sheet issued but the reading does not cite its code %d; stored with --deep but no deep sheet issued before it'
            ' %d (not counted); the reading names a function it did not read %d (not counted: `q topup` sends them)'
            % (n('deep'), n('noflag'), n('nocite'), n('flag_nosheet'), n('notread') if 'notread' in d else 0)]


def main(rest):
    import qread

    def opt(flag):
        return rest[rest.index(flag) + 1] if flag in rest and rest.index(flag) + 1 < len(rest) else None
    if '--funcs' in rest:                                     # S112 FUNCREAD: the per-function rows of the sheets already issued
        import qreadfunc
        w, rd, gone = qreadfunc.backfill(opt('--db'))
        print('funcs: %d per-function rows written from %d sheets still on disk with their block unchanged (%d issued sheets gone or changed); a second call adds none' % (w, rd, gone))
        return 0
    d = opt('--dir')
    if not d or not os.path.isdir(d):
        raise qread.ReadError('q read issued --dir DIR [--db PATH] [--dry]: DIR holds the sheets (NN.txt, or NN_K.txt parts) of a `pick ... --decomp N` run')
    files = sorted((int(f.split('.')[0].split('_')[0]), f) for f in os.listdir(d) if re.fullmatch(r'\d+(_\d+)?\.txt', f))
    units = sorted({u for u, _f in files})
    carry = sum(1 for _u, f in files if MARK in open(os.path.join(d, f), encoding='utf-8', errors='replace').read())
    if '--dry' in rest:
        print('dry: %d of %d sheets carry a deep block; nothing recorded' % (carry, len(files)))
        return 0
    w = record(units, d, opt('--db'), mtimes=True, files=files)
    print('issued: %d of %d sheets carry a deep block; %d new rows recorded at their file mtime (a second call adds none)' % (carry, len(files), w))
    return 0
