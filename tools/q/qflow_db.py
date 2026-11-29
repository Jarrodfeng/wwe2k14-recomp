r"""qflow_db (S111 CONSRB lane A): the whole-image FLOW INDEX, out\harness\index\flow.s<VERSION>.<stamp>.db (game-derived: never commit).

    py -I tools/q/qflow_db.py build | info | rows FUNC | loads ADDR

Tables:  meta(key, value)   version, stamp, fingerprint (qx7._fingerprint()), built, seconds, files, funcs, rows per kind
         ev(func, site, kind, atom, delta, x1, x2, x3)   qflow_pass.summary's rows; x1 holds an integer or an atom text
Indexes: ev(func, atom)   the walk's one select per fact
         ev(kind, atom, delta)   reverse lookups: R rows at 'K' / G (who loads a global), R rows at an offset, V rows of a table
         ev(kind, x1, x2)   H rows by cell (who stores into [G] / a field), B rows by destination
         ev(site)
The file name carries the code stamp (sha1 of qflow_pass.py + qcomputed.py + this file, 8 hex digits): a worktree with a changed pass builds its own
file and never invalidates another checkout's. Build: <= 3 below-normal workers (qx7.workers()), temp file then os.replace, under a lock file (the
build_fields.acquire_lock pattern). A query never starts a second build and never waits for one: open_db(wait=False) returns None when the current file
is missing and the lock is held (the caller then runs lazily or exits 75, docs\research\s111\CONSRB.md section 5). At build the files of other stamps
past the two newest are swept once they are an hour old (each is ~640 MB; the disk is shared), the build's own process runs below normal too. The helper
set / tables / copiers the pass is given come from index.db (funcs named __save* / __rest*, tables) and stores.s2.db (thunks to memcpy / memmove).
The reverse lookup of a global word is loads_of_global(): the direct R rows at 'K', the wider / narrower loads that cover it, and the loads through a
phi that carries the constant (followed through phis of phis): a walk that reads only the direct rows misses the other two.
"""
import glob
import hashlib
import os
import re
import sqlite3
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qflow_pass  # noqa: E402
import qx7  # noqa: E402

VERSION = 1
EXIT_BUILDING = 75
COPIERS = {0x82C79000: (4, 3, 5), 0x82C79DB0: (4, 3, 5)}      # memcpy, memmove: (src reg, dest reg, size reg); thunks to them are added from stores.s2.db
SWEEP_AGE = 3600      # another checkout's file younger than this is in use: never swept
KEEP = 3              # this stamp's file + the two newest others


def stamp():
    """-> the 8-hex code stamp of the pass + the linear-form helpers it uses + this builder"""
    h = hashlib.sha1()
    for n in ('qflow_pass.py', 'qcomputed.py', 'qflow_db.py'):
        with open(os.path.join(HERE, n), 'rb') as f:
            h.update(f.read())
    h.update(str(VERSION).encode())
    return h.hexdigest()[:8]


def db_name():
    return 'flow.s%d.%s.db' % (VERSION, stamp())


def db_path():
    return os.environ.get('WWE_QFLOW_DB') or os.path.join(qx7.IDX, db_name())


def _copiers(index_dir=None):
    out = dict(COPIERS)
    p = os.path.join(index_dir or qx7.IDX, 'stores.s2.db')
    try:
        c = sqlite3.connect('file:%s?mode=ro' % p, uri=True)
        try:
            for f, t in c.execute('SELECT func, target FROM thunks').fetchall():
                if t in out:
                    out[f] = out[t]
        finally:
            c.close()
    except sqlite3.Error:
        pass
    return out


def _context(index_con):
    helpers = {r[0]: r[1] for r in index_con.execute("SELECT addr, name FROM funcs WHERE name GLOB '__save*' OR name GLOB '__rest*'")}
    tables = frozenset(r[0] for r in index_con.execute('SELECT start FROM tables'))
    return helpers, tables, _copiers()


_W = {}


def _below_normal():
    try:
        import ctypes
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x00004000)      # BELOW_NORMAL
    except Exception:
        pass


def _init(helpers, tables, copiers):
    _W['ctx'] = (helpers, tables, copiers)
    _below_normal()


def scan_text(text, ctx, only=None):
    """-> [(func, site, kind, atom, delta, x1, x2, x3)] of every function in one generated .cpp's text (only = one function address)"""
    helpers, tables, copiers = ctx
    lines = text.split('\n')
    out, i, n = [], 0, len(lines)
    while i < n:
        m = qx7.DEF_RE.match(lines[i])
        if not m:
            i += 1
            continue
        fa = int(m.group(1), 16)
        if only is not None and fa != only:
            i += 1
            continue
        insns, j = qx7._read_body(lines, i, fa)
        i = j + 1
        if not insns:
            continue
        for r in qflow_pass.summary(fa, insns, helpers, tables, copiers):
            out.append((fa,) + r)
        if only is not None:
            break
    return out


def scan_file(path):
    with open(path, encoding='utf-8', errors='replace') as f:
        text = f.read()
    return scan_text(text, _W['ctx'])


def lazy_rows(index_con, func):
    """-> qflow_pass.summary of one function read from the listing now (no index file): the walk's fallback for forward hops"""
    r = index_con.execute('SELECT file FROM funcs WHERE addr = ? AND has_body = 1', (func,)).fetchone()
    if not r or not r[0]:
        return []
    with open(os.path.join(qx7.GEN, r[0]), encoding='utf-8', errors='replace') as f:
        text = f.read()
    return [x[1:] for x in scan_text(text, _context(index_con), only=func)]


def _sweep(path):
    d = os.path.dirname(path)
    mine = os.path.basename(path)
    old = []
    for f in os.listdir(d):
        if re.match(r'^flow\.s\d+\.[0-9a-f]{8}\.db$', f) and f != mine:
            fp = os.path.join(d, f)
            old.append((os.path.getmtime(fp), fp))
    old.sort(reverse=True)
    for k, (mt, fp) in enumerate(old):
        if k >= KEEP - 1 and time.time() - mt > SWEEP_AGE:      # past the two newest others and not in use
            try:
                os.remove(fp)
            except OSError:
                pass
    for f in os.listdir(d):
        if re.match(r'^flow\.s\d+\.[0-9a-f]{8}\.db\.\d+\.tmp$', f):
            fp = os.path.join(d, f)
            if time.time() - os.path.getmtime(fp) > SWEEP_AGE:
                try:
                    os.remove(fp)
                except OSError:
                    pass


def build(path=None, gen=None, jobs=None, quiet=False, files=None, index_con=None):
    """scan every generated recomp .cpp into the index (atomic) -> path; prints seconds, rows per kind and the file size"""
    from concurrent.futures import ProcessPoolExecutor
    path = path or db_path()
    gen = gen or qx7.GEN
    t0 = time.time()
    _below_normal()      # the inserts and the four indexes run in this process
    con = index_con or qx7._index_con()
    ctx = _context(con)
    files = files or sorted(glob.glob(os.path.join(gen, 'wwe2k14_recomp.*.cpp')))
    if not files:
        raise qx7.XError('no generated .cpp under %s (generated\\ is local only)' % gen)
    tmp = '%s.%d.tmp' % (path, os.getpid())
    if os.path.exists(tmp):
        os.remove(tmp)
    try:
        out = sqlite3.connect(tmp)
        out.executescript('PRAGMA journal_mode=OFF; PRAGMA synchronous=OFF;'
                          'CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT);'
                          'CREATE TABLE ev(func INTEGER, site INTEGER, kind TEXT, atom TEXT, delta INTEGER, x1, x2, x3);')
        jobs = jobs or min(qx7.workers(), 3)
        funcs = set()
        with ProcessPoolExecutor(max_workers=jobs, initializer=_init, initargs=ctx) as ex:
            for rows in ex.map(scan_file, files, chunksize=2):
                out.executemany('INSERT INTO ev VALUES (?,?,?,?,?,?,?,?)', rows)
                funcs.update(r[0] for r in rows)
        out.executescript('CREATE INDEX ev_fa ON ev(func, atom); CREATE INDEX ev_kad ON ev(kind, atom, delta);'
                          'CREATE INDEX ev_kx ON ev(kind, x1, x2); CREATE INDEX ev_site ON ev(site);')
        per = dict(out.execute('SELECT kind, COUNT(*) FROM ev GROUP BY kind').fetchall())
        meta = [('version', str(VERSION)), ('stamp', stamp()), ('fingerprint', qx7._fingerprint()), ('built', time.strftime('%Y-%m-%d %H:%M')),
                ('seconds', '%.1f' % (time.time() - t0)), ('files', str(len(files))), ('funcs', str(len(funcs))), ('rows', str(sum(per.values())))]
        meta += [('rows_' + k, str(v)) for k, v in sorted(per.items())]
        out.executemany('INSERT INTO meta VALUES (?,?)', meta)
        out.commit()
        out.close()
        for k in range(40):      # Windows refuses the rename while another process has the old file open
            try:
                os.replace(tmp, path)
                break
            except PermissionError:
                if k == 39:
                    raise
                time.sleep(0.25)
    except BaseException:
        try:
            os.remove(tmp)
        except OSError:
            pass
        raise
    if path == db_path():
        _sweep(path)
    if not quiet:
        print('q: built %s: %d rows (%s), %d functions, %d files, %.1f s, %.1f MB' % (
            path, sum(per.values()), ' '.join('%s %d' % kv for kv in sorted(per.items())), len(funcs), len(files), time.time() - t0,
            os.path.getsize(path) / 1e6), file=sys.stderr)
    return path


def is_stale(path):
    if not os.path.exists(path):
        return True
    try:
        c = sqlite3.connect('file:%s?mode=ro' % path, uri=True)
        try:
            meta = dict(c.execute('SELECT key, value FROM meta').fetchall())
        finally:
            c.close()
    except sqlite3.Error:
        return True
    if meta.get('version') != str(VERSION):
        return True
    return path == db_path() and (meta.get('stamp') != stamp() or (meta.get('fingerprint') != qx7._fingerprint() and os.path.isdir(qx7.GEN)))


def holder():
    """-> (pid, 'HH:MM') of the process building the current file, or None"""
    lk = db_path() + '.lock'
    try:
        import build_fields as bf
        pid = bf._read_pid(lk)
        if pid is None or bf.lock_is_stale(lk):
            return None
        return pid, time.strftime('%H:%M', time.localtime(os.path.getmtime(lk)))
    except Exception:
        return None


def open_db(path=None, wait=False):
    """-> a read-only connection to the current index; builds it when it is missing and no build is running; None when another process holds the build
    lock and wait is False (a query never waits for a build and never starts a second one)"""
    import build_fields as bf
    path = path or db_path()
    if is_stale(path):
        t0 = time.time()
        while True:
            try:
                lk = bf.acquire_lock(path)
            except bf.Busy:
                if not wait:
                    return None
                if time.time() - t0 > 900:
                    raise qx7.XError('another process has been building %s for over 15 min' % path)
                time.sleep(1)
                continue
            try:
                if is_stale(path):
                    build(path)
            finally:
                bf.release_lock(lk)
            break
    c = sqlite3.connect('file:%s?mode=ro' % path, uri=True)
    c.row_factory = sqlite3.Row
    return c


def rows_of(c, func, atom=None):
    if atom is None:
        return c.execute('SELECT site, kind, atom, delta, x1, x2, x3 FROM ev WHERE func = ? ORDER BY site', (func,)).fetchall()
    return c.execute('SELECT site, kind, atom, delta, x1, x2, x3 FROM ev WHERE func = ? AND atom = ? ORDER BY site', (func, atom)).fetchall()


PHI_REACH = 0x10000      # a C row's constant at most this far from the word: a lis base plus a 16-bit displacement
PHI_BASES = 16           # more constants than this reach one phi: a loop advances it ('phi loop')


def loads_of_global(c, addr, width=4):
    """every load that reads the word [addr, addr + width) -> [(func, site, how, load width, stride)], how:
        'direct'   an R row at 'K' / addr of that width (what fields.s2.db counts)
        'cover'    an R row at 'K' whose bytes overlap the word: an 8-byte / vector / narrower load (the pointer read whole or in part)
        'phi'      an R row on a phi atom whose C rows carry 'K' (one path built the global's page, another came in another way), also through phis of
                   phis: the phi's constant + the load's offset lands on the word
        'phi loop' an R row on a phi that a loop advances (more than PHI_BASES constants reach it): every load on it within PHI_REACH of the word
    An indexed R row (stride != 0) at 'K' counts only when its constant part is the word itself (an index into a table below the word: computed.s2.db).
    Lane B's walk takes every row this returns as a reader of the global; one that reads only the direct rows misses the loads through a join (the pin of
    0x839294BC: 850 direct + 1 through a phi)."""
    out = []
    for func, site, delta, w, stride in c.execute("SELECT func, site, delta, x1, x2 FROM ev WHERE kind = 'R' AND atom = 'K' AND delta BETWEEN ? AND ?",
                                                  (addr - 15, addr + width - 1)):
        if delta + w <= addr or (stride and delta != addr):
            continue
        out.append((func, site, 'direct' if (delta == addr and w == width) else 'cover', w, stride))
    bases = {}
    todo = [(func, phi, delta) for func, phi, delta in c.execute(
        "SELECT func, x1, delta FROM ev WHERE kind = 'C' AND atom = 'K' AND delta BETWEEN ? AND ?", (addr - PHI_REACH, addr + PHI_REACH))]
    while todo:
        func, phi, base = todo.pop()
        bs = bases.setdefault((func, phi), set())
        if base in bs or len(bs) > PHI_BASES or abs(qflow_pass.s32(base - addr)) > PHI_REACH:
            continue
        bs.add(base)
        loop = len(bs) > PHI_BASES
        for site, kind, delta, x1, x2 in c.execute('SELECT site, kind, delta, x1, x2 FROM ev WHERE func = ? AND atom = ?', (func, phi)):
            if kind == 'C' and not loop:
                todo.append((func, x1, (base + delta) & 0xFFFFFFFF))
            elif kind == 'R':
                lo = (base + delta) & 0xFFFFFFFF
                if loop and abs(qflow_pass.s32(lo - addr)) <= PHI_REACH:
                    out.append((func, site, 'phi loop', x1, x2))
                elif lo + x1 > addr and lo < addr + width and (not x2 or lo == addr):
                    out.append((func, site, 'phi', x1, x2))
    return sorted(set(out))


def main(argv):
    if argv and argv[0] == 'build':
        import build_fields as bf
        path = db_path()
        try:
            lk = bf.acquire_lock(path)
        except bf.Busy as e:
            print('flow index is being built by pid %s: re-run' % e, file=sys.stderr)
            return EXIT_BUILDING
        try:
            build(path)
        finally:
            bf.release_lock(lk)
        return 0
    if argv and argv[0] == 'info':
        c = sqlite3.connect('file:%s?mode=ro' % db_path(), uri=True)
        meta = dict(c.execute('SELECT key, value FROM meta').fetchall())
        print(meta)
        print('file %s, %.1f MB' % (db_path(), os.path.getsize(db_path()) / 1e6))
        return 0
    if argv and argv[0] == 'loads' and len(argv) >= 2:
        c = open_db()
        if c is None:
            print('flow index is being built: re-run', file=sys.stderr)
            return EXIT_BUILDING
        rows = loads_of_global(c, int(argv[1], 16))
        for func, site, how, w, stride in rows:
            print('sub_%08X 0x%08X %-6s width %d%s' % (func, site, how, w, ' stride %d' % stride if stride else ''))
        print('%d loads in %d functions' % (len(rows), len({r[0] for r in rows})))
        return 0
    if argv and argv[0] == 'rows' and len(argv) >= 2:
        c = open_db()
        if c is None:
            print('flow index is being built: re-run', file=sys.stderr)
            return EXIT_BUILDING
        for r in rows_of(c, int(argv[1].replace('sub_', ''), 16)):
            print(tuple(r))
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
