r"""S115 FASTTESTS-A: a test unit exe built by clang++ only when its inputs changed (docs\research\s115\FASTTESTS_A_plan.md).

    import unit_cache
    r = unit_cache.build(exe, srcs, flags)     # -> Result(ok, log, compiled, linked)

Each source is compiled to its own object (out\unit_cache\<name>_<key hash>.o, shared by every unit) with -MD, so clang names every file the object read (the
source, our headers, the system headers). An object is current when its stamp (<obj>.stamp.json) holds the same clang (path, size, mtime), the
same flags and source path, and every file of its depfile still has the content it had (size + mtime first; a file whose size or mtime moved is
re-hashed, so a checkout that only touches mtimes rebuilds nothing). The exe is relinked when any object was rebuilt, the link flags changed, or
the exe is gone. A failed compile deletes the stamp (the next run compiles again). Nothing is cached across different flags or a different clang.
Compile warnings are kept in the stamp and returned again on a cached run, so a check that prints them still prints them.
S115 FASTTESTS-A review: an object is read, compiled and stamped under its own lock (<obj>.lock: two checks at once compile it once), and
no stamp is written when a depfile name is not a file or a file changed after the compile started (the next run compiles again).
S115 UNITOBJS: the unit build scripts' clang++ lines come here through tools\compile\unit_cc.py, which gives every source under src\ ONE shared flag set
(a shared source is one object per set, not one per unit): build() takes a (source, flags) pair per source, compiles a unit's objects in a pool under
the machine's compile share (jobs), compiles only when exe is None, and returns the files the objects read (Result.deps: check_units' header list).
Each real compile appends a line to <obj dir>\compiles.log (time, key, source): tools\compile\unit_objs_prove.py counts them.
S115 TREEOBJS: the compile itself goes through tools\compile\obj_store.py (run from the tree root with the tree's paths relative; the object store shared by
the main checkout and every worktree): an object served from that store appends its line with a 4th column `store` (unit_objs_prove.py counts the lines of
3 columns, the real compiles).

    py -I tools\compile\unit_cache.py --selftest      the cache's own proof (a temp folder, three tiny compiles; the planted twin: a header edit
                                                      must rebuild, a stamp that ignored depfile headers would not)
"""
import hashlib
import json
import msvcrt
import os
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor

if os.path.dirname(os.path.abspath(__file__)) not in sys.path:
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import obj_store   # noqa: E402  S115 TREEOBJS: the object store shared by every tree (a miss of this tree's stamp asks it before compiling)

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
STAMP_VERSION = 1
OBJ_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'out', 'unit_cache'))


class Result:
    def __init__(self, ok, log, compiled, linked, deps=None, built=None):
        self.ok, self.log, self.compiled, self.linked = ok, log, compiled, linked
        self.deps = deps if deps is not None else set()   # S115 UNITOBJS: every file the objects read (their depfiles' names)
        self.built = built or []                             # the sources compiled on this call

    def __repr__(self):
        return 'Result(ok=%s, compiled=%d, linked=%s)' % (self.ok, self.compiled, self.linked)


def _sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def _clang_id(clang):
    st = os.stat(clang)
    return [os.path.normcase(os.path.abspath(clang)), st.st_size, st.st_mtime_ns]


def parse_depfile(text):
    """Make-style depfile -> the prerequisite paths (escaped spaces kept as spaces, continuation lines joined)."""
    text = text.replace('\\\r\n', ' ').replace('\\\n', ' ')
    colon = text.find(': ')
    if colon < 0:
        return []
    body = text[colon + 2:]
    out, cur, i = [], [], 0
    while i < len(body):
        c = body[i]
        if c == '\\' and i + 1 < len(body) and body[i + 1] in ' #':   # clang's escapes: '\ ' and '\#'
            cur.append(body[i + 1])
            i += 2
            continue
        if c == '$' and i + 1 < len(body) and body[i + 1] == '$':   # '$$' = '$'
            cur.append('$')
            i += 2
            continue
        if c in ' \t\r\n':
            if cur:
                out.append(''.join(cur))
                cur = []
        else:
            cur.append(c)
        i += 1
    if cur:
        out.append(''.join(cur))
    return out


def _load(path):
    try:
        with open(path, encoding='utf-8') as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def _save(path, obj):
    tmp = '%s.%d.%d.tmp' % (path, os.getpid(), threading.get_ident())   # (two writers never share a temp name)
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(obj, f)
    os.replace(tmp, path)


def _deps_current(deps):
    """deps = {path: [size, mtime_ns, sha]} -> (current, refreshed deps) ; a moved mtime with the same content is current."""
    fresh = {}
    for p, (size, mtime, sha) in deps.items():
        try:
            st = os.stat(p)
        except OSError:
            return False, None
        if st.st_size == size and st.st_mtime_ns == mtime:
            fresh[p] = [size, mtime, sha]
            continue
        if st.st_size != size or _sha(p) != sha:
            return False, None
        fresh[p] = [st.st_size, st.st_mtime_ns, sha]
    return True, fresh


def _record_deps(dep_path, t0):
    """-> (deps, settled). settled is False when a depfile name is not a file (a name read wrong would never be checked again) or a file's
    mtime is after t0, taken before the compile (an edit clang may not have seen: its new content must not be stamped as compiled)."""
    with open(dep_path, encoding='utf-8', errors='replace') as f:
        paths = parse_depfile(f.read())
    deps, settled = {}, True
    for p in paths:
        p = os.path.normcase(os.path.abspath(p))
        if p in deps:
            continue
        if not os.path.isfile(p):
            settled = False
            continue
        st = os.stat(p)
        if st.st_mtime_ns > t0:
            settled = False
        deps[p] = [st.st_size, st.st_mtime_ns, _sha(p)]
    return deps, settled


class _ObjLock:
    """One builder of an object at a time: a byte lock on <obj>.lock, taken BEFORE the stamp is read. prove.py runs checks side by side and
    stage_fx / screen_planes share objects: without it both compile the same object and the second replaces it under the first one's link."""

    def __init__(self, path, timeout):
        self.path, self.timeout, self.fd = path, timeout, None

    def __enter__(self):
        self.fd = os.open(self.path, os.O_RDWR | os.O_CREAT)
        deadline = time.monotonic() + self.timeout
        while True:
            try:
                os.lseek(self.fd, 0, 0)
                msvcrt.locking(self.fd, msvcrt.LK_NBLCK, 1)
                return self
            except OSError:
                if time.monotonic() > deadline:
                    os.close(self.fd)
                    raise
                time.sleep(0.05)

    def __exit__(self, *exc):
        os.lseek(self.fd, 0, 0)
        msvcrt.locking(self.fd, msvcrt.LK_UNLCK, 1)
        os.close(self.fd)


def _note_compile(obj_dir, kh, src):
    """S115 UNITOBJS: one line per real compile in <obj_dir>\\compiles.log (time, key hash, source), under its own lock (two checks append at once).
    A line that cannot be written costs only the count."""
    log = os.path.join(obj_dir, 'compiles.log')
    try:
        with _ObjLock(log + '.lock', 60):
            with open(log, 'a', encoding='utf-8') as f:
                f.write('%s\t%s\t%s\n' % (time.strftime('%Y-%m-%d %H:%M:%S'), kh, src))
    except OSError:
        pass


def _object(clang, cid, flags, src, obj_dir, timeout, force):
    """One source -> (ok, obj, sha, log, compiled, deps); the stamp read, the compile and the stamp write under the object's lock. deps = the files the
    object read (its depfile's names; from the stamp for a cached object), [] after a failed compile."""
    src = os.path.normcase(os.path.abspath(src))
    key = {'v': STAMP_VERSION, 'clang': cid, 'flags': flags, 'src': src}
    kh = hashlib.sha256(json.dumps(key, sort_keys=True).encode('utf-8')).hexdigest()[:16]
    obj = os.path.join(obj_dir, '%s_%s.o' % (os.path.splitext(os.path.basename(src))[0], kh))
    stamp_path, dep_path = obj + '.stamp.json', obj + '.d'
    with _ObjLock(obj + '.lock', timeout):
        st = None if force else _load(stamp_path)
        if st and st.get('key') == key and os.path.isfile(obj):
            ok, fresh = _deps_current(st.get('deps', {}))
            if ok:
                if fresh != st['deps']:
                    st['deps'] = fresh
                    _save(stamp_path, st)
                return True, obj, st['sha'], st.get('log') or '', False, sorted(fresh)
        if os.path.exists(stamp_path):
            os.remove(stamp_path)
        tmp_obj, tmp_dep = '%s.%d.tmp' % (obj, os.getpid()), '%s.%d.tmp' % (dep_path, os.getpid())
        # t0: a file written before it has mtime <= t0. The file times and this clock tick coarsely (a file written now can carry t0 itself), so
        # clang starts 20 ms (more than a 15.6 ms tick) after t0: anything written once clang runs has mtime > t0.
        t0 = time.time_ns()
        while time.time_ns() < t0 + 20_000_000:
            time.sleep(0.005)
        # S115 TREEOBJS: through the shared object store (an object another tree compiled from the same text and flags is copied, not compiled)
        rc, log, served = obj_store.run(clang, flags + ['-c', src, '-o', tmp_obj, '-MD', '-MF', tmp_dep], root=obj_store.tree_root(src), timeout=timeout)
        if rc or not os.path.isfile(tmp_obj):
            for t in (tmp_obj, tmp_dep):
                if os.path.exists(t):
                    os.remove(t)
            return False, obj, '', log, False, []
        osha = _sha(tmp_obj)
        deps, settled = _record_deps(tmp_dep, t0)
        os.replace(tmp_obj, obj)
        os.replace(tmp_dep, dep_path)
        if settled:   # (not settled: no stamp, so the next run compiles it again)
            _save(stamp_path, {'key': key, 'deps': deps, 'sha': osha, 'log': log})
        _note_compile(obj_dir, kh, src + ('\tstore' if served else ''))   # (served from the store: a 4th column, not counted as a compile)
        return True, obj, osha, log, True, sorted(deps)


def build(exe, srcs, flags, clang=CLANG, link_flags=(), timeout=900, force=False, obj_dir=None, jobs=1):
    """Compile each of srcs to an object and link exe, each step only when its inputs changed. -> Result.
    srcs: paths compiled with flags, or (path, flags) pairs (S115 UNITOBJS: tools\\compile\\unit_cc.py gives a source under src\\ the shared flag set, so
    every unit linking it takes one object). exe None = compile only, no link. jobs > 1: the objects compile in a pool of at most that many, each
    compile admitted as it starts by the machine-wide ledger (obj_store.run, tools\\admit\\admit_ledger.py: S115 ADMITLEDGER). The link line is clang +
    flags + link_flags + the objects."""
    obj_dir = obj_dir or OBJ_DIR   # shared by every unit: the same source with the same flags and clang is one object (stage_fx and screen_planes share two)
    os.makedirs(obj_dir, exist_ok=True)
    if exe:
        exe = os.path.abspath(exe)
        os.makedirs(os.path.dirname(exe), exist_ok=True)   # (S115 review: the exe's folder; pacing_unit's out\tools\unit_cache is new in a fresh worktree)
    if not os.path.isfile(clang):
        return Result(False, '%s not found' % clang, 0, False)
    cid = _clang_id(clang)
    flags = list(flags)
    todo = [(s, flags) if isinstance(s, str) else (s[0], list(s[1])) for s in srcs]

    def one(t):
        return _object(clang, cid, t[1], t[0], obj_dir, timeout, force)
    if jobs > 1 and len(todo) > 1:
        with ThreadPoolExecutor(max_workers=min(jobs, len(todo))) as ex:   # S115 ADMITLEDGER: each compile reserves its own price as it starts (obj_store.run)
            got = list(ex.map(one, todo))
    else:
        got = []
        for t in todo:
            got.append(one(t))
            if not got[-1][0]:
                break
    logs, objs, compiled, deps, built = [], [], 0, set(), []
    for (src, _f), (ok, obj, osha, log, did, dl) in zip(todo, got):
        if not ok:
            return Result(False, log, compiled, False, deps, built)
        if did:
            compiled += 1
            built.append(src)
        if log:
            logs.append(log)
        objs.append((obj, osha))
        deps.update(dl)
    if not exe:
        return Result(True, '\n'.join(logs), compiled, False, deps, built)
    link_key = {'v': STAMP_VERSION, 'clang': cid, 'flags': flags, 'link': list(link_flags), 'objs': [s for _, s in objs]}
    exe_stamp = exe + '.stamp.json'
    st = None if force else _load(exe_stamp)
    if st and st.get('key') == link_key and os.path.isfile(exe):
        return Result(True, '\n'.join(logs), compiled, False, deps, built)
    if os.path.exists(exe_stamp):
        os.remove(exe_stamp)
    if os.path.exists(exe):
        os.remove(exe)
    p = subprocess.run([clang] + flags + list(link_flags) + [o for o, _ in objs] + ['-o', exe], capture_output=True, text=True, timeout=timeout)
    log = (p.stdout + p.stderr).strip()
    if p.returncode or not os.path.isfile(exe):
        return Result(False, '\n'.join(logs + [log]), compiled, False, deps, built)
    if log:
        logs.append(log)
    _save(exe_stamp, {'key': link_key})
    return Result(True, '\n'.join(logs), compiled, True, deps, built)


def _selftest():
    import shutil
    import tempfile
    d = tempfile.mkdtemp(prefix='unit_cache_')
    os.environ['WWE_OBJ_STORE_DIR'] = os.path.join(d, 'store')   # S115 TREEOBJS: the selftest's own object store, never the user's
    os.environ['WWE_ADMIT_PEAKS'] = os.path.join(d, 'peaks.jsonl')   # S115 ADMITLEDGER: its own price record and ledger (d\ledger), never the PC's
    bad = 0

    def check(ok, what):
        nonlocal bad
        print('%s  %s' % ('PASS' if ok else 'FAIL', what))
        bad += 0 if ok else 1
    try:
        h, c = os.path.join(d, 'v.h'), os.path.join(d, 'm.cpp')
        open(h, 'w').write('inline int V() { return 1; }\n')
        open(c, 'w').write('#include "v.h"\nint main() { return V(); }\n')
        exe = os.path.join(d, 'm.exe')
        fl = ['-std=c++20', '-O0', '-D_CRT_SECURE_NO_WARNINGS']
        r = build(exe, [c], fl, obj_dir=d)
        check(r.ok and r.compiled == 1 and r.linked and subprocess.run([exe]).returncode == 1, 'first build compiles, links, runs (exit 1)')
        r = build(exe, [c], fl, obj_dir=d)
        check(r.ok and r.compiled == 0 and not r.linked, 'second build: nothing compiled, nothing linked')
        os.utime(h, None)
        os.utime(h, ns=(os.stat(h).st_atime_ns, os.stat(h).st_mtime_ns + 5_000_000_000))
        r = build(exe, [c], fl, obj_dir=d)
        check(r.ok and r.compiled == 0, 'a header whose mtime moved but content did not: nothing compiled')
        open(h, 'w').write('inline int V() { return 2; }\n')
        r = build(exe, [c], fl, obj_dir=d)
        check(r.ok and r.compiled == 1 and r.linked and subprocess.run([exe]).returncode == 2, 'a header edit (seen only through the depfile) rebuilds: exit 2')
        r = build(exe, [c], fl + ['-DX=1'], obj_dir=d)
        check(r.ok and r.compiled == 1, 'other flags rebuild')
        r = build(os.path.join(d, 'new', 'dir', 'm.exe'), [c], fl, obj_dir=d)
        check(r.ok and r.linked, "an exe whose folder does not exist yet is linked (a fresh worktree's out\\tools\\unit_cache): %s" % r.log[-200:])
        deps = parse_depfile('a.o: C:/Program\\ Files/x.h \\\n  b.h c\\ d.h\n')
        check(deps == ['C:/Program Files/x.h', 'b.h', 'c d.h'], 'the depfile reader keeps escaped spaces and joins continuation lines')
        # S115 FASTTESTS-A review: three ways a stale exe passed. Each row FAILS on the cache before the review fix.
        deps = parse_depfile('a.o: x\\#y.h c$$d.h\n')
        check(deps == ['x#y.h', 'c$d.h'], "the depfile reader undoes clang's escapes of # and $ (\\# and $$)")
        d2 = os.path.join(d, 'hash')
        os.makedirs(d2)
        h2, c2, exe2 = os.path.join(d2, 'a#b.h'), os.path.join(d2, 'n.cpp'), os.path.join(d2, 'n.exe')
        open(h2, 'w').write('inline int W() { return 4; }\n')
        open(c2, 'w').write('#include "a#b.h"\nint main() { return W(); }\n')
        r = build(exe2, [c2], fl, obj_dir=d2)
        open(h2, 'w').write('inline int W() { return 5; }\n')
        r = build(exe2, [c2], fl, obj_dir=d2)
        check(r.ok and r.compiled == 1 and subprocess.run([exe2]).returncode == 5, 'an edit of a header whose name holds # rebuilds (clang writes it as \\#): exit 5')
        d3 = os.path.join(d, 'during')
        os.makedirs(d3)
        h3, c3, exe3 = os.path.join(d3, 'v.h'), os.path.join(d3, 'm.cpp'), os.path.join(d3, 'm.exe')
        open(h3, 'w').write('inline int V() { return 6; }\n')
        open(c3, 'w').write('#include "v.h"\nint main() { return V(); }\n')
        later = time.time_ns() + 60_000_000_000   # the mtime an edit made while clang compiles has: after the compile's start
        os.utime(h3, ns=(later, later))
        r = build(exe3, [c3], fl, obj_dir=d3)
        r = build(exe3, [c3], fl, obj_dir=d3)
        check(r.ok and r.compiled == 1, 'a header changed after the compile started is not stamped: the next build compiles again')
        now = time.time_ns() - 1_000_000_000
        os.utime(h3, ns=(now, now))
        build(exe3, [c3], fl, obj_dir=d3)
        r = build(exe3, [c3], fl, obj_dir=d3)
        check(r.ok and r.compiled == 0, '... and once it is older than a compile, that compile is stamped (nothing compiled after it)')
        d4 = os.path.join(d, 'shared')
        os.makedirs(d4)
        c4 = os.path.join(d4, 's.cpp')
        open(c4, 'w').write('#include <string>\n#include <vector>\nint main() { std::vector<std::string> v{"a"}; return int(v.size()) + 6; }\n')
        gate, got = threading.Barrier(2), {}

        def one(k):
            gate.wait()
            try:
                got[k] = build(os.path.join(d4, 'u%d.exe' % k), [c4], fl, obj_dir=d4)
            except Exception as e:   # (a builder that crashes on the other's files is a failure, not a test error)
                got[k] = Result(False, repr(e), 0, False)
        ts = [threading.Thread(target=one, args=(k,)) for k in (1, 2)]
        for t in ts:
            t.start()
        for t in ts:
            t.join()
        runs = [subprocess.run([os.path.join(d4, 'u%d.exe' % k)]).returncode if got[k].ok else -1 for k in (1, 2)]
        check(all(got[k].ok for k in (1, 2)) and got[1].compiled + got[2].compiled == 1 and runs == [7, 7],
              'two checks building one shared object at once (prove.py: stage_fx + screen_planes): one compiles, the other waits and takes it (%s, exits %s)'
              % ([got[k] for k in (1, 2)], runs))
    finally:
        shutil.rmtree(d, ignore_errors=True)
    print('unit_cache selftest: %s' % ('PASS' if not bad else 'FAIL'))
    return 1 if bad else 0


if __name__ == '__main__':
    if '--selftest' in sys.argv[1:]:
        sys.exit(_selftest())
    print(__doc__)
    sys.exit(2)
