"""q strref TEXT|ADDR [--regex] [--limit N] [--json]   (S111 STRXREF): every code site that loads a string's address, or a pointer to it.

TEXT is the exact string (a regex with --regex, or when no string is exactly TEXT); ADDR is the string's own address, a byte inside it, or a DATA WORD
that holds the string's address (the element-name tables: the code loads the word, not the string). Per string the answer has three parts:
  direct     the `lis`+`addi` / `lis`+`ori` pairs that build the string's address (index table strrefs, how = direct / split / short), each with the
             function, the offset inside it and the address of the pair's second instruction
  via word   per data word that holds the address (index table ptrs, kind str): the `lis`+`lwz` loads of that word (strrefs how = ptr@WORD), and the
             sites that build the WORD's own address (imms: `lis`+`addi` of the word, e.g. to index or walk the table it sits in)
  table      the run of consecutive string pointers the word sits in (neighbouring tables merge into one run), and every site that builds an
             address in the run AT OR BELOW the word (`lis`+`addi` / `lis`+`ori`), nearest first, with its distance in bytes: a table base the
             code can index or walk up to the word. The run's first word need not be any table's base, and a table can start inside the run.
A site whose `lis` value is only linear-guessed (op ends in ?) is listed and marked `?`. This image uses `lis` + 16-bit displacement (no r2 / TOC
base; S111 STRXREF review: r2 appears only as a scratch register of six hand-written routines): the index scans exactly that form; a string
loaded through a computed index is seen only as the base it is indexed from, and whether that index reaches the word is the reader's to settle.
The unit is tools\\q\\qstrref_selftest.py (a planted in-memory index and a twin each).
"""
import argparse
import json
import re
import sys



class StrrefError(Exception):
    pass


def h(a):
    return f'0x{a:08X}' if a is not None else '?'


def fname(con, a):
    r = con.execute('SELECT name FROM funcs WHERE addr = ?', (a,)).fetchone()
    return r['name'] if r else h(a)


ADDR_RE = re.compile(r'(?:0x|sub_)?([0-9A-Fa-f]{8})$')
IMG_LO, IMG_HI = 0x82000000, 0x84000000
RUN_MAX = 4096          # the longest run of string pointers followed on either side of a word
ADDR_OPS = ('lis+addi', 'lis+ori', 'lis+addi?', 'lis+ori?')     # the imms ops that build an address (the others load or store at it)


def where(con, site, func, cache={}):
    """'sub_X+0xOFF' for a code address (the function the index recorded for the site)"""
    name = fname(con, func)
    return f'{name}+0x{site - func:X}' if func is not None and site >= func else name


def _funcs(con, a):
    r = con.execute('SELECT addr FROM funcs WHERE addr <= ? AND has_body = 1 ORDER BY addr DESC LIMIT 1', (a,)).fetchone()
    return r['addr'] if r else None


def resolve(con, arg, regex, image=None):
    """-> ([string addr ...], note, {focus word or None}) for the question"""
    m = ADDR_RE.match(arg.strip())
    if m and not regex:
        a = int(m.group(1), 16)
        if con.execute('SELECT 1 FROM strings WHERE addr = ?', (a,)).fetchone():
            return [a], None, None
        p = con.execute("SELECT value FROM ptrs WHERE at = ? AND kind = 'str'", (a,)).fetchone()
        if p:
            return [p['value']], f'{h(a)} is a data word holding the string address {h(p["value"])}', a
        r = con.execute('SELECT addr, text FROM strings WHERE addr <= ? ORDER BY addr DESC LIMIT 1', (a,)).fetchone()
        if r and a < r['addr'] + 2 * len(r['text']) + 2:
            return [r['addr']], f'{h(a)} is inside the string at {h(r["addr"])}', None
        if image is not None:
            w = image(a)
            if w is not None and con.execute('SELECT 1 FROM strings WHERE addr = ?', (w,)).fetchone():
                return [w], f'{h(a)} is a data word holding the string address {h(w)} (not in the index ptrs table)', a
        raise StrrefError(f'{h(a)}: not a string, not a data word holding a string address, not inside a string')
    rows = con.execute('SELECT addr FROM strings WHERE text = ? ORDER BY addr', (arg,)).fetchall()
    if rows and not regex:
        return [r['addr'] for r in rows], None, None
    try:
        rx = re.compile(arg)
    except re.error as e:
        raise StrrefError(f'bad regex: {e}')
    hits = [r['addr'] for r in con.execute('SELECT addr, text FROM strings ORDER BY addr') if rx.search(r['text'])]
    if not hits:
        raise StrrefError(f'no string is /{arg}/' if regex else f'no string is exactly {arg!r} and none matches it as a regex')
    return hits, f'{len(hits)} strings match /{arg}/' if len(hits) > 1 else None, None


def table_run(con, word):
    """(lo, hi) of the consecutive string pointer words around `word` (4-byte stride), from the index ptrs table"""
    have = {r['at'] for r in con.execute("SELECT at FROM ptrs WHERE kind = 'str' AND at BETWEEN ? AND ?", (word - 4 * RUN_MAX, word + 4 * RUN_MAX))}
    lo = hi = word
    while lo - 4 in have:
        lo -= 4
    while hi + 4 in have:
        hi += 4
    return lo, hi


def answer(con, a, focus=None, image=None):
    s = con.execute('SELECT enc, text FROM strings WHERE addr = ?', (a,)).fetchone()
    direct, via = [], {}
    for r in con.execute('SELECT func, site, how, op FROM strrefs WHERE addr = ? ORDER BY site', (a,)):
        row = {'site': r['site'], 'func': r['func'], 'op': r['op'], 'how': r['how']}
        if r['how'].startswith('ptr@'):
            via.setdefault(int(r['how'][4:12], 16), {'loads': [], 'takes': []})['loads'].append(row)
        else:
            direct.append(row)
    for p in con.execute("SELECT at FROM ptrs WHERE value = ? AND kind = 'str' ORDER BY at", (a,)):
        via.setdefault(p['at'], {'loads': [], 'takes': []})
    if focus is not None:
        via.setdefault(focus, {'loads': [], 'takes': []})
    for w, v in via.items():
        lo, hi = table_run(con, w)
        v['table'] = {'lo': lo, 'hi': hi, 'words': (hi - lo) // 4 + 1}
        for r in con.execute(f"SELECT func, site, op, value FROM imms WHERE value BETWEEN ? AND ? AND op IN ({','.join('?' * len(ADDR_OPS))}) "
                             'ORDER BY value DESC, site', (lo, w) + ADDR_OPS):
            v['takes'].append({'site': r['site'], 'func': r['func'], 'op': r['op'], 'value': r['value'], 'below': w - r['value'],
                               'of': 'word' if r['value'] == w else 'run' if r['value'] == lo else 'below'})
    return {'addr': a, 'enc': s['enc'] if s else None, 'text': s['text'] if s else None, 'direct': direct,
            'words': {w: v for w, v in sorted(via.items())}}


def site_text(con, r):
    return f'{where(con, r["site"], r["func"])}  {h(r["site"])}  {r["op"]}'


def print_answer(con, ans, out=print):
    enc = '' if ans['enc'] == 'ascii' else ' [utf16be]'
    out(f'{h(ans["addr"])}{enc} {json.dumps(ans["text"])[:100]}')
    out(f'  direct loads of the string address: {len(ans["direct"])}')
    for r in ans['direct']:
        out(f'      {site_text(con, r)}  ({r["how"]})')
    if not ans['words']:
        out('  no data word in the image holds this address (no pointer path)')
    for w, v in ans['words'].items():
        t = v['table']
        out(f'  data word {h(w)} holds it; `lwz` loads of the word: {len(v["loads"])}')
        for r in v['loads']:
            out(f'      {site_text(con, r)}')
        if t['words'] > 1:
            out(f'      the word sits in a run of {t["words"]} string pointers {h(t["lo"])}..{h(t["hi"])}; sites that build an address in the run at or '
                f'below the word (a base that may be indexed up to it): {len(v["takes"])}')
        else:
            out(f'      sites that take the word\'s address: {len(v["takes"])}')
        for r in v['takes']:
            what = 'the word' if r['of'] == 'word' else f'{r["below"]} bytes below the word' + (', the run start' if r['of'] == 'run' else '')
            out(f'      {site_text(con, r)}  = {h(r["value"])} ({what})')
        if not v['loads'] and not v['takes']:
            out('      no code loads the word or builds an address at or below it in its run (a base outside the run, or unused)')


def main(argv, con):
    ap = argparse.ArgumentParser(prog='q strref', description=__doc__.split('\n')[0])
    ap.add_argument('what', help='the string text, the string address, or the address of a data word holding it')
    ap.add_argument('--regex', action='store_true')
    ap.add_argument('--limit', type=int, default=12, help='strings printed when a regex matches many (default 12)')
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    img = None
    try:
        import qtables
        im = qtables.image()
        img = im.word if getattr(im, 'data', None) is not None else None
    except Exception:  # noqa: BLE001 - the image is a convenience
        img = None
    try:
        addrs, note, focus = resolve(con, a.what, a.regex, img)
    except StrrefError:
        raise
    res = [answer(con, x, focus) for x in addrs[:a.limit]]
    if a.json:
        print(json.dumps({'query': a.what, 'note': note, 'n_strings': len(addrs), 'strings': res}, indent=1, default=lambda x: h(x)))
        return 0
    if note:
        print(note)
    for r in res:
        print_answer(con, r)
    if len(addrs) > a.limit:
        print(f'... {len(addrs) - a.limit} more strings (--limit {len(addrs)})')
    return 0


if __name__ == '__main__':
    sys.exit('run as: py tools\\q\\q.py strref ...')
