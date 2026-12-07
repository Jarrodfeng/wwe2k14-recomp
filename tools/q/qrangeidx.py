r"""S115 QTAIL2: the index `q range --loads / --stores / --calls` reads instead of every function's listing.

Why: `q range 0x82000000 0x84000000 --loads N` read the listing of each of 83,282 functions (~210 s in S112, past q's 120 s watchdog;
22 s once qrange reads a generated file's functions together). The listing only changes with the code index (codegen), so which displacement each
function loads / stores and which function it calls directly is kept once, next to index.db:

    rangemem.s1.db   m(kind 'L' | 'S' | 'C', val, func)   one row per function and distinct load displacement / store displacement / direct call target
                     bad(func)                             the functions whose listing cannot be read (q range counts them "without a readable listing")
                     meta(k, v)                            key = index.db's codegen_fingerprint + image + this code's closure stamp (qcodeclosure)

The rows are made by qrange's own matchers (qrange.hits_of over qdecomp.read_listing), so a function is a candidate exactly when the per-function
scan would list it; qrange then reads only the candidates' listings for the matching instructions it prints (the output is the scan's, unchanged).
A missing or stale index is never built by a reader: q range scans as before (one stderr line names the build) and the library refresh
(tools\q\qrefresh.py store `rangemem`) builds it:   py -I tools\q\qrangeidx.py --build      (~25 s)      --state: fresh / stale / missing.
Selftest: py -I tools\q\qrangeidx.py --selftest (a planted index.db + generated files; the index's candidates = the scan's; a changed key = stale).
"""
import os
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

NAME = 'rangemem.s1.db'
KINDS = {'loads': 'L', 'stores': 'S', 'calls': 'C'}


def idx_dir():
    try:
        import qnames
        return qnames.IDX
    except Exception:   # noqa: BLE001
        return os.path.join(os.path.dirname(os.path.dirname(HERE)), 'out', 'harness', 'index')


def path():
    return os.environ.get('WWE_QRANGEIDX_DB') or os.path.join(idx_dir(), NAME)


def key(con):
    """the code index's own codegen / image words + this code's closure stamp; None when the index carries no such words"""
    import qcodeclosure
    try:
        r = con.execute("select value from meta where key in ('codegen_fingerprint', 'image') order by key").fetchall()
    except sqlite3.Error:
        return None
    if len(r) < 2:
        return None
    return '|'.join(str(x[0]) for x in r) + '|' + qcodeclosure.stamp('qrangeidx.py')


def _stored_key(p):
    try:
        c = sqlite3.connect('file:%s?mode=ro' % p, uri=True)
        try:
            row = c.execute("select v from meta where k = 'key'").fetchone()
        finally:
            c.close()
        return row[0] if row else None
    except sqlite3.Error:
        return None


def state(con, p=None):
    p = p or path()
    if not os.path.exists(p):
        return 'missing', 'no %s' % NAME
    k = key(con)
    if k is None:
        return 'stale', 'index.db carries no codegen_fingerprint / image: the index cannot be keyed'
    return ('fresh', 'key matches the code index and this code') if _stored_key(p) == k else ('stale', 'the code index (codegen) or qrangeidx / qrange / qdecomp changed')


def rows_of(con, gen):
    """yield (kind, val, func) and ('bad', None, func) over every function of the code index, reading each generated file's functions together"""
    import qdecomp
    import qrange
    fs = con.execute('SELECT addr, name, file, line FROM funcs').fetchall()
    for a, name, file, line in sorted(fs, key=lambda r: (r[2] or '', r[3] or 0, r[0])):
        if not file:
            yield 'bad', None, a
            continue
        try:
            insns = qdecomp.read_listing(os.path.join(gen, file), line, name, a)[0]
        except (qdecomp.DecompError, OSError):
            yield 'bad', None, a
            continue
        seen = set()
        for i in insns:
            if i.mn in qdecomp.LOADS or i.mn in qdecomp.STORES:
                d = qrange.disp_of(i.ops)
                if d is not None:
                    seen.add(('L' if i.mn in qdecomp.LOADS else 'S', d))
            if i.mn in ('bl', 'b'):
                t = qdecomp.branch_target(i)
                if t is not None:
                    seen.add(('C', t))
        for k, v in seen:
            yield k, v, a


def build(con, gen=None, p=None):
    """-> seconds. Written to a temp file and moved in place (a reader never sees half an index)"""
    import qdecomp
    gen = gen or qdecomp.GEN
    p = p or path()
    k = key(con)
    if k is None:
        raise RuntimeError('index.db carries no codegen_fingerprint / image: the range index cannot be keyed')
    t0 = time.time()
    tmp = '%s.%d.tmp' % (p, os.getpid())
    if os.path.exists(tmp):
        os.remove(tmp)
    out = sqlite3.connect(tmp)
    try:
        out.execute('create table m(kind text, val integer, func integer)')
        out.execute('create table bad(func integer primary key)')
        out.execute('create table meta(k text primary key, v text)')
        batch, bad = [], []
        for kind, val, func in rows_of(con, gen):
            if kind == 'bad':
                bad.append((func,))
            else:
                batch.append((kind, val, func))
                if len(batch) >= 100000:
                    out.executemany('insert into m values (?,?,?)', batch)
                    batch = []
        out.executemany('insert into m values (?,?,?)', batch)
        out.executemany('insert or ignore into bad values (?)', bad)
        out.execute('create index i_m on m(kind, val, func)')
        out.execute("insert into meta values ('key', ?)", (k,))
        out.execute("insert into meta values ('built', ?)", (time.strftime('%Y-%m-%d %H:%M:%S'),))
        out.commit()
    finally:
        out.close()
    os.replace(tmp, p)
    return time.time() - t0


def candidates(con, lo, hi, want, p=None):
    """want = {'loads': OFF, 'stores': OFF, 'calls': ADDR} (the filters given) -> (set of functions in [lo, hi) that hold ALL of them, set of
    functions without a readable listing in [lo, hi)), or None when the index is missing / stale (the caller scans)"""
    p = p or path()
    if not os.path.exists(p) or _stored_key(p) != key(con):
        return None
    c = sqlite3.connect('file:%s?mode=ro' % p, uri=True)
    try:
        got = None
        for name, val in want.items():
            s = {r[0] for r in c.execute('SELECT func FROM m WHERE kind = ? AND val = ? AND func >= ? AND func < ?', (KINDS[name], val, lo, hi))}
            got = s if got is None else got & s
        bad = {r[0] for r in c.execute('SELECT func FROM bad WHERE func >= ? AND func < ?', (lo, hi))}
    finally:
        c.close()
    return (got or set()), bad


# ------------------------------------------------------------------ selftest
def selftest():
    import shutil
    import tempfile
    import qrange
    fails = []
    d = tempfile.mkdtemp(prefix='qrangeidx_')
    try:
        gen = os.path.join(d, 'gen')
        os.makedirs(gen)
        # two generated files, functions interleaved by address (as the real split is); a function with no listing
        bodies = {
            0x82000000: ('a.cpp', ['lwz r11,1056(r3)', 'stw r4,8(r3)', 'bl 0x82000300']),
            0x82000100: ('b.cpp', ['lwz r10,0x420(r31)', 'blr']),
            0x82000200: ('a.cpp', ['lwzx r3,r4,r5', 'stw r3,1056(r1)', 'b 0x82000100']),
            0x82000300: ('b.cpp', ['lbz r3,12(r4)', 'blr']),
        }
        files = {}
        for a, (f, ins) in sorted(bodies.items()):
            ls = files.setdefault(f, [])
            ls.append('DEFINE_REX_FUNC(sub_%08X) {' % a)
            ls += ['\t// %s' % x for x in ins]
            ls.append('}')
        lines_of = {}
        for f, ls in files.items():
            with open(os.path.join(gen, f), 'w', newline='\n') as fh:
                fh.write('\n'.join(ls) + '\n')
            lines_of[f] = ls
        con = sqlite3.connect(':memory:')
        con.execute('create table funcs(addr integer, name text, file text, line integer, size integer)')
        con.execute('create table meta(key text, value text)')
        con.executemany("insert into meta values (?, ?)", [('codegen_fingerprint', 'cg1'), ('image', 'img1')])
        for a, (f, _ins) in bodies.items():
            con.execute('insert into funcs values (?,?,?,?,?)', (a, 'sub_%08X' % a, f, lines_of[f].index('DEFINE_REX_FUNC(sub_%08X) {' % a) + 1, 16))
        con.execute('insert into funcs values (?,?,?,?,?)', (0x82000400, 'sub_82000400', None, None, 8))
        p = os.path.join(d, NAME)
        if state(con, p)[0] != 'missing':
            fails.append('no index: not "missing"')
        build(con, gen, p)
        if state(con, p)[0] != 'fresh':
            fails.append('a just-built index is not fresh: %s' % (state(con, p),))
        for want in ({'loads': 1056}, {'stores': 1056}, {'stores': 8}, {'calls': 0x82000100}, {'calls': 0x82000300, 'loads': 1056}, {'loads': 12}, {'loads': 99}):
            args = dict(loads=want.get('loads'), stores=want.get('stores'), calls=want.get('calls'))
            n, res, nolist = qrange.scan(con, 0x82000000, 0x83000000, gen=gen, **args)
            cand, bad = candidates(con, 0x82000000, 0x83000000, want, p)
            if cand != {r['addr'] for r in res} or len(bad) != nolist:
                fails.append('%s: index %s / %d bad, scan %s / %d' % (want, sorted(cand), len(bad), sorted(r['addr'] for r in res), nolist))
        con.execute("update meta set value = 'cg2' where key = 'codegen_fingerprint'")
        if state(con, p)[0] != 'stale' or candidates(con, 0x82000000, 0x83000000, {'loads': 1056}, p) is not None:
            fails.append('a regenerated code index (new codegen) did not make the index stale / unread')
    finally:
        shutil.rmtree(d, ignore_errors=True)
    for f in fails:
        print('FAIL', f)
    print('qrangeidx selftest: %s' % ('PASS' if not fails else '%d FAIL' % len(fails)))
    return 1 if fails else 0


def main(argv):
    if '--selftest' in argv:
        return selftest()
    ip = os.path.join(idx_dir(), 'index.db')
    if not os.path.exists(ip):
        print('qrangeidx: no code index at %s (tools\\q\\build_index.py)' % ip)
        return 2
    con = sqlite3.connect('file:%s?mode=ro' % ip, uri=True)
    if '--state' in argv:
        st, why = state(con)
        print('%s: %s' % (st, why))
        return 0
    if '--build' in argv:
        secs = build(con)
        print('qrangeidx: built %s in %.0f s' % (path(), secs))
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
