r"""qreadrole_names (S112 lane ROLESHEET3): where a PAGE'S NAME lives when it is not in the page's own unit. Two role-sheet sections, from the index, the listings and the image.

A blind audit of 20 menu role readings found every miss on an option / list page naming one widget or one row instead of the page. The page's name sat in two places the sheet did not look:
  constructed by name  the FACTORY that builds the page compares a name string, then calls the page's constructor (the options factory sub_82B127D0: a chain of
                       `lis/addi r4,<name>; bl strcmp; cmpwi r3,0; bne next; li r3,SIZE; bl alloc; ...; mr r4,r31; bl CTOR`). The page's own unit never holds the name.
                       Rule: for each call site of a function of the unit from OUTSIDE it, read the caller's listing; going back from the call at most MAX_BACK instructions
                       (stopping at a return or an unconditional `b`: the end of the previous block) the nearest `bl` to a strcmp-like function (its label says strcmp /
                       stricmp / strncmp ...) with an argument r3 / r4 set by `lis` + `addi` to a string of the index is the compare; that string is the name.
                       A call with no such compare before it gives nothing. A switch on a name (no strcmp call) is not read.
  text-id tables       an ABSOLUTE table (`lis rX,H; addi rY,rX,L`, or `lis` + a load with displacement) that the unit's functions form the address of, whose words at that
                       address start a RUN of >= MIN_RUN consecutive words that are text ids (ids of the string tables, >= MIN_ID). One id-looking word is never a table
                       (offsets and bit masks equal ids by chance: 33825 = 0x8421), so a run of several is demanded. The run stops at the first word that is not an id.
compose (qreadrole) prints the dict keys named_builds / id_tables that unit_names fills. Pure functions take the listing, the string / label lookups and the image words.
"""
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

MAX_BACK = 16           # instructions searched back from the constructor call for the compare
MAX_ARG_BACK = 8        # instructions searched back from the compare call for the lis / addi of its string
MIN_RUN = 2             # consecutive text-id words that make a table
MIN_ID = 1000
MAX_RUN = 64            # words read from a table address
MAX_SITES = 400         # outside call sites read per unit
MAX_NAMES = 12
MAX_TABLES = 8
MAX_SHOW = 10           # resolved texts printed per table
CMP_RX = re.compile(r'(?:^|_)(?:str(?:n|case|i)?cmp|stricmp|strncmp|strcasecmp|wcscmp|compare_?str)', re.I)
LOAD_OPS = ('lwz', 'lhz', 'lha', 'lbz', 'lfs', 'lfd')


def _int(s):
    try:
        return int(s.strip(), 0)
    except ValueError:
        return None


def _ops(ins):
    return [o.strip() for o in (ins.ops or '').split(',')]


def _target(ins):
    m = re.search(r'([0-9A-Fa-f]{8})\b', ins.ops or '')
    if m:
        return int(m.group(1), 16)
    v = _int((ins.ops or '').split(',')[0])
    return v & 0xFFFFFFFF if v is not None else None


def _sx16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def addr_of(hi, lo):
    """the absolute address `lis rX,hi` + `addi rY,rX,lo` form (hi, lo as the listing prints them)"""
    return ((hi & 0xFFFF) << 16) + _sx16(lo) & 0xFFFFFFFF


# ---------------------------------------------------------------- section 1: constructed by name
def string_arg(insns, k, string_at):
    """-> the string passed to the call at insns[k] (r4 then r3): the nearest `addi rA,rB,L` into r4 / r3 within MAX_ARG_BACK instructions, with `lis rB,H` before it
    (a `li`-built or computed pointer is not read); None when no string of string_at (addr -> text or None) is there"""
    for want in ('r4', 'r3'):
        for j in range(k - 1, max(-1, k - 1 - MAX_ARG_BACK), -1):
            ins = insns[j]
            o = _ops(ins)
            if ins.mn in ('bl', 'blr', 'b') or (o and o[0] == want and ins.mn not in ('addi',)):
                break
            if ins.mn == 'addi' and len(o) == 3 and o[0] == want:
                lo = _int(o[2])
                for m in range(j - 1, max(-1, j - 1 - MAX_ARG_BACK), -1):
                    p = _ops(insns[m])
                    if insns[m].mn == 'lis' and len(p) == 2 and p[0] == o[1]:
                        hi = _int(p[1])
                        if hi is not None and lo is not None:
                            t = string_at(addr_of(hi, lo))
                            if t:
                                return t
                        break
                break
    return None


def compare_before(insns, k, is_cmp, string_at, max_back=MAX_BACK):
    """-> the string the nearest compare call before insns[k] (a call) compares against, or None. The scan goes back up to max_back instructions and stops at a return or an
    unconditional `b` (the end of the previous block); the nearest `bl` to a function is_cmp(addr) says is a string compare is the one"""
    for j in range(k - 1, max(-1, k - 1 - max_back), -1):
        ins = insns[j]
        if ins.mn in ('blr', 'b'):
            return None
        if ins.mn == 'bl' and is_cmp(_target(ins)):
            return string_arg(insns, j, string_at)
    return None


def named_builds(sites, listing_of, is_cmp, string_at, max_back=MAX_BACK):
    """-> [(callee, caller, name, n_sites)] sites first: sites = [(caller function, call site address, callee)] of calls into the unit from outside; listing_of(caller) -> insns;
    a site counts when compare_before finds a name. The same (callee, caller, name) is counted once with its number of sites."""
    cache, got = {}, collections.Counter()
    for caller, site, callee in sites:
        if caller not in cache:
            cache[caller] = listing_of(caller) or []
        insns = cache[caller]
        k = next((n for n, i in enumerate(insns) if i.addr == site), None)
        if k is None:
            continue
        name = compare_before(insns, k, is_cmp, string_at, max_back)
        if name:
            got[(callee, caller, name)] += 1
    return [(c, f, n, v) for (c, f, n), v in sorted(got.items(), key=lambda kv: (-kv[1], kv[0]))]


def named_lines(rows, label, n_more=0):
    """the lines of the `== constructed by name` section; rows from named_builds, label(addr) -> name"""
    out = ['== constructed by name (%d: a function of this unit is called from outside right after the caller compared a name string: a FACTORY that builds this page by its '
           'name. On an options / list / menu page that name is the subject)' % (len(rows) + n_more)]
    for c, f, name, n in rows:
        out.append('  %s <- %s after comparing "%s"%s' % (label(c), label(f), re.sub(r'\s+', ' ', name)[:80], ' x%d' % n if n > 1 else ''))
    if n_more:
        out.append('  (%d more not shown)' % n_more)
    return out


# ---------------------------------------------------------------- section 2: text-id tables
def table_bases(insns):
    """[(address, site)]: absolute addresses one function's listing forms: `lis rX,H` then `addi rY,rX,L` or a load `lwz rD,L(rX)` of that rX (the register's value is dropped when
    another instruction writes it)"""
    hi, out = {}, []
    for ins in insns:
        o = _ops(ins)
        mn = ins.mn
        if mn == 'lis' and len(o) == 2 and _int(o[1]) is not None:
            hi[o[0]] = _int(o[1])
            continue
        if mn == 'addi' and len(o) == 3 and o[1] in hi and _int(o[2]) is not None:
            out.append((addr_of(hi[o[1]], _int(o[2])), ins.addr))
        elif mn in LOAD_OPS and len(o) == 2:
            m = re.match(r'(-?\w+)\((r\d+)\)$', o[1])
            if m and m.group(2) in hi and _int(m.group(1)) is not None:
                out.append((addr_of(hi[m.group(2)], _int(m.group(1))), ins.addr))
        if o and o[0].startswith('r') and not mn.startswith(('st', 'cmp', 'b', 'mt', 'tw', 'dcb', 'sync')):
            hi.pop(o[0], None)
    return out


def id_run(words_at, base, texts, min_id=MIN_ID, max_run=MAX_RUN):
    """-> [(id, text)]: the consecutive words from `base` (words_at(addr) -> int or None) that are ids of texts ({id: text}); stops at the first that is not"""
    run = []
    for n in range(max_run):
        w = words_at(base + 4 * n)
        if w is None or w < min_id or w not in texts:
            break
        run.append((w, texts[w]))
    return run


def id_tables(listings, words_at, texts, min_run=MIN_RUN):
    """-> [(base, [(id, text)], [functions])] longest first: listings {function: insns}; a table is an absolute base some function forms whose words start a run of >= min_run text ids
    with at least 2 DIFFERENT ids (a repeated word is padding, not a table)"""
    seen = {}
    for f, insns in sorted(listings.items()):
        for a, _site in table_bases(insns):
            seen.setdefault(a, set()).add(f)
    out = []
    for a, fs in seen.items():
        run = id_run(words_at, a, texts)
        if len(run) >= min_run and len({i for i, _t in run}) >= 2:
            out.append((a, run, sorted(fs)))
    return sorted(out, key=lambda r: (-len(r[1]), r[0]))


def table_lines(tables, label, n_more=0):
    """lines of the `== text-id tables` section; tables from id_tables"""
    out = ['== text-id tables (%d: absolute tables the unit\'s functions address whose words are a run of text ids, as `q text ID` resolves them; a lone id-looking word is never listed. '
           'On an options / list / help page these are the rows or the title: name the page, then its rows)' % (len(tables) + n_more)]
    for a, run, fs in tables:
        out.append('  table 0x%08X: %d ids, read by %s' % (a, len(run), ', '.join(label(f) for f in fs[:4]) + (' +%d' % (len(fs) - 4) if len(fs) > 4 else '')))
        out += ['    %d "%s"' % (i, re.sub(r'\s+', ' ', t)[:70]) for i, t in run[:MAX_SHOW]]
        if len(run) > MAX_SHOW:
            out.append('    (%d more ids in the run)' % (len(run) - MAX_SHOW))
    if n_more:
        out.append('  (%d more tables not shown)' % n_more)
    return out


# ---------------------------------------------------------------- the real facts
def unit_names(ctx, uid, table, lk):
    """-> dict(named_builds, n_named_more, id_tables, n_tables_more) of one unit from the real index; ctx = qsheet.Ctx, table = qreadfunc.unit_table rows, lk = qreadrole_extra.Lookups"""
    import qreadgpu
    lo, hi = ctx.units.execute('select lo,hi from unit where unit_id=?', (uid,)).fetchone()
    members = {a for a, _n, _c in table}
    cmps = {}

    def is_cmp(a):
        if a not in cmps:
            lab = ctx.label(a) if a else None
            cmps[a] = bool(lab and CMP_RX.search(lab))
        return cmps[a]

    def string_at(a):
        r = ctx.ix.execute('select text from strings where addr=?', (a,)).fetchone()
        return r[0] if r and r[0] else None
    sites = [(s, site, d) for s, site, d in ctx.ix.execute("select src, site, dst from edges where dst between ? and ? and kind in ('call','tail')", (lo, hi))
             if d in members and s not in members][:MAX_SITES]
    rows = named_builds(sites, lk.listing, is_cmp, string_at)
    data = qreadgpu._image()

    def words_at(a):
        w = qreadgpu._words(data, a, 1) if data else None
        return w[0] if w else None
    listings = {a: lk.listing(a) for a in sorted(members)}
    tabs = id_tables(listings, words_at, lk.texts()) if lk.texts() else []
    return {'named_builds': rows[:MAX_NAMES], 'n_named_more': max(0, len(rows) - MAX_NAMES), 'id_tables': tabs[:MAX_TABLES], 'n_tables_more': max(0, len(tabs) - MAX_TABLES)}
