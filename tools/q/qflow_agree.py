r"""qflow_agree (S111 CONSRB lane A): the pass against the other engine. For a fixed sample of functions, every displacement load / store whose base qdecomp roots at an
argument, a call result, an absolute address or a word loaded from a global is compared with the pass's R / W row at that site: the same root class and the same
offset. The two engines must not disagree silently: every disagreement is counted by kind and the first of each kind printed.

    py -I tools\q\qflow_agree.py [N] [--db FILE] [--show K]       (the pass's own selftest runs it with --real)

Kinds: missing-row (qdecomp roots the base, the pass wrote no row), offset (same root, other offset), root (another root), opaque (the pass's value is a phi / loaded
word the walk of C rows cannot name), stack (the pass says stack slot, qdecomp a pointer). Any disagreement fails the unit. The sample: every k-th function of
12..3000 instructions, a share of the larger ones, and PICKED (50 functions chosen in the FLOWPASS review for the mnemonics and shapes the instruction census
named: rotlwi 0, the update and indexed update forms, lvsl / lvsr, switches, bdnz loops, atomics, record forms, rlwimi, mfocrf / mftb, tail bctr, LTCG
reads of registers a direct callee keeps, stack addresses through a phi, slots first read in an inner loop, two over 3000 instructions).
Also the pin: the loads of [0x839294BC] in the flow index through qflow_db.loads_of_global (direct R rows of width 4 + the loads through a phi that carries K).
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qflow_db  # noqa: E402
import qflow_pass as fp  # noqa: E402
import qx7  # noqa: E402

M32 = 0xFFFFFFFF
PIN_ADDR, PIN_LOADS, PIN_FUNCS = 0x839294BC, 851, 497
DFORM = set(fp.LD) | set(fp.ST) | {m + 'u' for m in list(fp.LD) + list(fp.ST)}
PICKED = (      # FLOWPASS review: (function, what it was picked for); the lowest-address functions of 20..6000 instructions with the feature, spread
    (0x8228B798, 'rotlwi 0'), (0x82804AF0, 'rotlwi 0'), (0x82C1E840, 'rotlwi 0'), (0x82F22E90, 'rotlwi 0'),
    (0x824198D8, 'indexed update form'), (0x82CD6FE0, 'indexed update form'), (0x82D11E10, 'indexed update form'), (0x82E21B90, 'indexed update form'),
    (0x8249BBD0, 'update form'), (0x827FEE88, 'update form'), (0x82EA9860, 'update form'),
    (0x822619D8, 'lvsl / lvsr'), (0x8349AF98, 'lvsl / lvsr'), (0x834A0A00, 'lvsl / lvsr'),
    (0x822C7F50, 'switch'), (0x82731158, 'switch'), (0x82DD10D8, 'switch'), (0x83305908, 'switch'),
    (0x824FAB38, 'bdnz loop'), (0x82830190, 'bdnz loop'), (0x82DA6430, 'bdnz loop'),
    (0x82CA2568, 'lwarx / stwcx.'), (0x82D2B4D0, 'lwarx / stwcx.'), (0x82D3DEF8, 'lwarx / stwcx.'),
    (0x8227ED58, 'record form'), (0x82C9D3A0, 'record form'), (0x82E4C360, 'record form'),
    (0x82D8AE08, 'rlwimi'), (0x82EF5690, 'rlwimi'),
    (0x82CC69C8, 'mfocrf / mftb'), (0x8318F588, 'mfocrf / mftb'), (0x82DD5000, 'srawi. / sraw'),
    (0x82552270, 'tail bctr'), (0x82D5D8A8, 'tail bctr'),
    (0x8225F410, 'LTCG kept register'), (0x8262E190, 'LTCG kept register'), (0x829A9550, 'LTCG kept register'), (0x82BC6A18, 'LTCG kept register'),
    (0x82EE5568, 'LTCG kept register'), (0x83334AF0, 'LTCG kept register'), (0x83318600, 'LTCG kept register'),
    (0x822506D8, 'stack address through a phi'), (0x82859810, 'stack address through a phi'), (0x82E27E58, 'stack address through a phi'),
    (0x82CC4B38, 'slot first read in an inner loop'), (0x8252CD38, 'slot first read in an inner loop'), (0x8274E5D8, 'slot first read in an inner loop'),
    (0x8250E470, 'slot first read in an inner loop, rlwimi'),
    (0x8249C180, 'over 3000 instructions'), (0x83069718, 'over 3000 instructions'),
)


def sample(con, n, lo=12, hi=3000):
    """a fixed sample across the image: every k-th function with a body of lo..hi instructions, by address"""
    rows = [r[0] for r in con.execute('SELECT addr FROM funcs WHERE has_body = 1 AND insns BETWEEN ? AND ? ORDER BY addr', (lo, hi))]
    step = max(1, len(rows) // n)
    return rows[::step][:n]


def cls_expr(e, d=0):
    """qdecomp expression -> (root, off) or None"""
    if d > 12 or not isinstance(e, tuple):
        return None
    k = e[0]
    if k == 'in' and re.match(r'^r(\d+)$', e[1]) and 3 <= int(e[1][1:]) <= 10:
        return ('a', int(e[1][1:]) - 3), 0
    if k == 'add':
        x = cls_expr(e[1], d + 1)
        return (x[0], x[1] + e[2]) if x else None
    if k == 'c':
        return ('K',), e[1]
    if k == 'ret' and len(e) > 2 and e[2] == 'r3':
        return ('r', e[1]), 0
    if k == 'ld' and e[2][0] == 'c' and e[1] in (4, 8):
        return ('g', e[2][1]), 0
    return None


class Ours:
    def __init__(self, fa, rows):
        self.fa = fa
        self.at = {}
        self.defs = {}
        self.copy = {}
        for r in rows:
            site, kind, atom, delta, x1, x2, x3 = r
            if kind in ('R', 'W'):
                self.at.setdefault(site, []).append(r)
                if kind == 'R' and x1 >= 4 and not (x3 & 3):
                    self.defs[site] = r
            elif kind == 'C':
                self.copy.setdefault(x1, []).append((atom, delta))

    def roots(self, atom, delta, seen=None, d=0):
        """-> a set of (root, off) the atom + delta may be, or {('opaque',)}"""
        m = re.match(r'^a(\d)$', atom)
        if m:
            return {(('a', int(m.group(1))), delta)}
        if atom == 'K':
            return {(('K',), delta & M32)}
        if atom == 's':
            return {(('s',), delta)}
        m = re.match(r'^r:([0-9A-F]+)$', atom)
        if m:
            return {(('r', int(m.group(1), 16) - self.fa), delta)}
        m = re.match(r'^l:([0-9A-F]+)$', atom)
        if m:
            r = self.defs.get(int(m.group(1), 16))
            if r is not None and r[2] == 'K':
                return {(('g', r[3]), delta)}
            return {(('opaque',), 0)}
        if atom.startswith('p:') and d < 12:
            seen = seen or set()
            if atom in seen:
                return set()
            seen = seen | {atom}
            out = set()
            for a, dd in self.copy.get(atom, []):
                out |= {(r, o + delta) if r[0] != 'K' else (r, (o + delta) & M32) for r, o in self.roots(a, dd, seen, d + 1) if r != ('opaque',)}
                if any(r == ('opaque',) for r, _o in self.roots(a, dd, seen, d + 1)):
                    out.add((('opaque',), 0))
            return out or {(('opaque',), 0)}
        return {(('opaque',), 0)}


def compare(con, n, show=3, out=sys.stdout, funcs=None):
    import qslice
    src = qslice.QSource(con)
    if not funcs:      # across the image, plus the larger functions (loops, many joins), plus the review's picks
        funcs = sample(con, n) + sample(con, max(10, n // 6), 300, 3000)
        funcs += [fa for fa, _why in PICKED if fa not in funcs]
    stats = {'functions': 0, 'no facts': 0, 'sites': 0, 'agree': 0}
    bad = {}
    for fa in funcs:
        try:
            F = src.facts(fa)
        except Exception as e:      # noqa: BLE001 (a qdecomp refusal is counted, not hidden)
            F = None
        if F is None:
            stats['no facts'] += 1
            continue
        stats['functions'] += 1
        ours = Ours(fa, qflow_db.lazy_rows(con, fa))
        for rel, rec in sorted(src.ins(F).items()):
            mn = rec['mn']
            if mn not in DFORM:
                continue
            m = re.match(r'^(r\d+|f\d+),\s*(-?(?:0x)?[0-9a-fA-F]+)\((r\d+)\)$', rec['ops'].replace(' ', ''))
            if not m:
                continue
            e = rec['b'].get(m.group(3))
            c = cls_expr(e) if e is not None else None
            if c is None:
                continue
            disp = int(m.group(2), 0)
            root, off = c
            off = (off + disp) & M32 if root[0] in ('K',) else off + disp
            site = fa + rel
            if root[0] == 'K' and off < 0x10000:
                stats['null page'] = stats.get('null page', 0) + 1      # explained: a constant base below 0x10000 is a null-page access, the pass writes no K row by design
                continue
            stats['sites'] += 1
            rows = ours.at.get(site)
            if not rows:
                kind = 'missing-row'
                detail = 'qdecomp %s %+d; the pass wrote no R / W row' % (root, off)
            else:
                got = set()
                for r in rows:
                    got |= ours.roots(r[2], r[3])
                if (root, off) in got:
                    stats['agree'] += 1
                    continue
                if any(r == ('opaque',) for r, _o in got):
                    kind = 'opaque'
                elif any(r == root for r, _o in got):
                    kind = 'offset'
                elif any(r[0] == 's' for r, _o in got):
                    kind = 'stack'
                else:
                    kind = 'root'
                detail = 'qdecomp %s %+d vs the pass %s' % (root, off, sorted(map(str, got))[:3])
            bad.setdefault(kind, []).append((site, mn, rec['ops'], detail))
    print('agreement: %d functions (%d without qdecomp facts), %d sites rooted by qdecomp (+ %d constant bases below 0x10000: null-page, no row by design), %d agree' % (
        stats['functions'], stats['no facts'], stats['sites'], stats.get('null page', 0), stats['agree']), file=out)
    for kind in sorted(bad):
        rs = bad[kind]
        print('  disagreement %-12s %d' % (kind, len(rs)), file=out)
        for site, mn, ops, detail in rs[:show]:
            print('    0x%08X %s %s: %s' % (site, mn, ops, detail), file=out)
    return stats, bad


def pin(out=sys.stdout):
    """the flow index's R rows of width 4 at 'K' / PIN_ADDR -> (loads, functions); also the field index's, for the difference"""
    c = qflow_db.open_db()
    if c is None:
        print('pin: the flow index is being built (holder %s): re-run' % (qflow_db.holder(),), file=out)
        return None
    # the reverse lookup lane B's walk uses (qflow_db.loads_of_global): a load whose base is a PHI that carries the constant (a join where one path built the
    # global's page and another left a callee-saved register as it came in) is a reader too, also through phis of phis
    rows = qflow_db.loads_of_global(c, PIN_ADDR)
    direct = {(r[0], r[1]) for r in rows if r[2] == 'direct'}
    via = {(r[0], r[1]) for r in rows if r[2] == 'phi' and r[3] == 4}
    cover = [r for r in rows if r[2] == 'cover' or (r[2] == 'phi' and r[3] != 4)]
    loop = [r for r in rows if r[2] == 'phi loop']
    allsites = direct | via
    loads, funcs = len(allsites), len({s[0] for s in allsites})
    print('pin: %d loads of [0x%08X] in %d functions (the note: %d in %d); %d direct R rows at K + %d through a phi that carries K; %d other-width loads '
          'cover it; %d loads on a loop-advanced phi within reach (superset, not counted)' % (
              loads, PIN_ADDR, funcs, PIN_LOADS, PIN_FUNCS, len(direct), len(via - direct), len(cover), len(loop)), file=out)
    try:
        import sqlite3
        f = sqlite3.connect('file:%s?mode=ro' % os.path.join(qx7.IDX, 'fields.s2.db'), uri=True)
        fl, ff = f.execute("SELECT COUNT(*), COUNT(DISTINCT r.func) FROM rows r JOIN roots o ON o.id = r.root WHERE o.text = 'K' AND r.off = ? AND r.rw = 'R' AND r.width = 4",
                           (PIN_ADDR,)).fetchone()
        print('pin: the field index (fields.s2.db) holds %d in %d' % (fl, ff), file=out)
        mine = allsites
        theirs = {(r[0], r[1]) for r in f.execute("SELECT r.func, r.addr FROM rows r JOIN roots o ON o.id = r.root WHERE o.text = 'K' AND r.off = ? AND r.rw = 'R' AND r.width = 4", (PIN_ADDR,))}
        print('pin: only in the flow index %d sites, only in the field index %d sites' % (len(mine - theirs), len(theirs - mine)), file=out)
        for s in sorted(mine - theirs)[:3]:
            print('    flow only: sub_%08X 0x%08X' % s, file=out)
        for s in sorted(theirs - mine)[:3]:
            print('    fields only: sub_%08X 0x%08X' % s, file=out)
    except Exception as e:      # noqa: BLE001
        print('pin: field index not readable (%s)' % e, file=out)
    return loads, funcs


def run(n=300, db=None, show=3):
    if db:
        os.environ['WWE_QFLOW_DB'] = db
    con = qx7._index_con()
    stats, bad = compare(con, n, show)
    rc = 0
    if bad:      # FLOWPASS review: a disagreement printed and passed is no unit
        print('FAIL agreement: %d disagreements (%s)' % (sum(len(v) for v in bad.values()), ', '.join('%s %d' % (k, len(v)) for k, v in sorted(bad.items()))))
        rc = 1
    if not stats['sites']:
        print('FAIL agreement: no site compared')
        rc = 1
    p = pin()
    if p is None or p != (PIN_LOADS, PIN_FUNCS):
        print('FAIL pin: %s, expected (%d, %d)' % (p, PIN_LOADS, PIN_FUNCS))
        rc = 1
    return rc


if __name__ == '__main__':
    a = sys.argv[1:]
    n = int(a[0]) if a and a[0].isdigit() else 300
    sys.exit(run(n, a[a.index('--db') + 1] if '--db' in a else None, int(a[a.index('--show') + 1]) if '--show' in a else 3))
