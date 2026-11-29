r"""qwordsfind (S111 QMISS7): `q words --find-f32 V [--tol T] [--limit N]` = search the game image's data for a float (and a double) value and
name the functions that load it, so nobody scans the image with a scratch script to find "where is 0.1647 kept".

    py tools/q/q.py words --find-f32 0.1647 [--tol 1e-6] [--limit N] [--json]

A word matches when the big-endian f32 at a 4-byte aligned address is within T of V; a double when the 8 bytes at a 4-byte aligned address are (a double
literal is 8-aligned in a compiled image, but a pooled one may sit on a 4 boundary, so both are searched). Default T = half a unit of the last digit typed
(0.1647 -> 5e-5: the game's 42/255 = 0.16470588 is what it means; a bare 1 -> only V's f32 rounding error, |V| * 6e-8). A pure zero / NaN word is never a hit.
Loaders = the index's `imms` rows whose effective value is the word's address (`lis+lfs` / `lis+lfd` = the load; `lis+addi` = its address taken), per word:
the functions, the sites and the op. Without the code index the words are still listed (said). Any 8 bytes are a double too: an f64 hit shows its two
f32 words, and one whose address is loaded only by `lis+lfs` is marked as two floats (a pair 1.75, 0.0 reads as 0.5). The image is the INITIAL data; a
value the game writes at run time is not found.
"""
import array
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

LOAD_OPS = ('lis+lfs', 'lis+lfd')
PER_WORD = 12      # loader functions shown per word


def default_tol(v, text=None):
    """V's f32 rounding error; with the TEXT the user typed (0.1647) and a decimal point or an exponent in it: half a unit of its last digit (a typed 0.1647 is
    the game's 42/255 = 0.16470588, 5e-6 away: the typed digits are all the precision the question has). A bare integer (1) is exact."""
    t = abs(v) * 6e-8
    if text:
        s = text.strip().lower()
        m = re.fullmatch(r'[+-]?(\d*)\.(\d*)(?:e([+-]?\d+))?', s)
        if m:
            t = max(t, 0.5 * 10.0 ** (int(m.group(3) or 0) - len(m.group(2))))
        else:
            m = re.fullmatch(r'[+-]?\d+e([+-]?\d+)', s)
            if m:
                t = max(t, 0.5 * 10.0 ** int(m.group(1)))
    return max(t, 1e-30)


def find(data, base, v, tol=None):
    """-> [{'addr', 'kind': 'f32' | 'f64', 'value'}] in address order. A 4-byte aligned f32 and a 4-byte aligned f64 are both tried at every word."""
    tol = default_tol(v) if tol is None else tol
    lo, hi = v - tol, v + tol
    out = []
    n4 = len(data) // 4 * 4
    fl = array.array('f')
    fl.frombytes(bytes(data[:n4]))
    if sys.byteorder == 'little':
        fl.byteswap()
    for i, f in enumerate(fl):
        if lo <= f <= hi and f != 0:
            out.append({'addr': base + 4 * i, 'kind': 'f32', 'value': f})
    for sh in (0, 4):      # a double on an 8 or a 4 boundary
        n8 = (n4 - sh) // 8 * 8
        if n8 <= 0:
            continue
        dl = array.array('d')
        dl.frombytes(bytes(data[sh:sh + n8]))
        if sys.byteorder == 'little':
            dl.byteswap()
        for i, d in enumerate(dl):
            if lo <= d <= hi and d != 0:
                k = (sh + 8 * i) // 4      # the same 8 bytes as two f32 words: a pair of floats (1.75, 0.0) reads as the double 0.5
                out.append({'addr': base + sh + 8 * i, 'kind': 'f64', 'value': d, 'f32_pair': [fl[k], fl[k + 1]]})
    out.sort(key=lambda h: (h['addr'], h['kind']))
    return out


def loaders(con, addr):
    """-> [(function, site, op)] of every code use of the address as an effective value (index.db imms)"""
    rows = con.execute('SELECT func, site, op FROM imms WHERE value = ? ORDER BY func, site', (addr,)).fetchall()
    return [(r[0], r[1], r[2]) for r in rows]


def fname(con, a):
    r = con.execute('SELECT name FROM funcs WHERE addr = ?', (a,)).fetchone()
    return r[0] if r and r[0] else 'sub_%08X' % a


def attach(con, hits):
    """add 'loaders': [{'func', 'name', 'site', 'op'}] to each hit (con None = no index: 'loaders' = None)"""
    for h in hits:
        if con is None:
            h['loaders'] = None
            continue
        h['loaders'] = [{'func': 'sub_%08X' % f, 'name': fname(con, f), 'site': '0x%08X' % s, 'op': op} for f, s, op in loaders(con, h['addr'])]
    return hits


def print_hits(hits, v, tol, limit, has_index):
    print('f32 / f64 words within %.3g of %.9g: %d' % (tol, v, len(hits)))
    per = PER_WORD if min(len(hits), limit) > 3 else 400      # a few words: every loader
    for h in hits[:limit]:
        ls = h.get('loaders')
        ops = ''
        if ls is not None:
            funcs = []
            for l in ls:
                if l['func'] not in funcs:
                    funcs.append(l['func'])
            kinds = {}
            for l in ls:
                kinds[l['op']] = kinds.get(l['op'], 0) + 1
            ops = ('; %d code uses in %d functions (%s)' % (len(ls), len(funcs), ', '.join('%s x%d' % kv for kv in sorted(kinds.items())))
                   if ls else '; no code use of its address')
        pair = ''
        if h['kind'] == 'f64':
            pair = ' (as two f32 %.6g, %.6g)' % tuple(h['f32_pair'])
            if ls and not any(l['op'] == 'lis+lfd' for l in ls) and any(l['op'] == 'lis+lfs' for l in ls):
                pair += ' [loaded only as f32: two floats, not a double]'
        print('  0x%08X  %s %.9g%s%s' % (h['addr'], h['kind'], h['value'], pair, ops if ls is not None else ''))
        if ls:
            seen = []
            for l in ls:
                if l['func'] in seen:
                    continue
                seen.append(l['func'])
                if len(seen) <= per:
                    print('      %s%s  %s %s' % (l['func'], '  (%s)' % l['name'] if l['name'] != l['func'] else '', l['site'], l['op']))
            if len(seen) > per:
                print('      ... %d more functions (--json lists all, or --limit 3 words or fewer shows them all)' % (len(seen) - per))
    if len(hits) > limit:
        print('  ... %d more words (--limit N)' % (len(hits) - limit))
    if not has_index:
        print('  (no code index: the loaders are not listed)')
    print('  (the image\'s initial data; a value the game writes at run time is not found)')
