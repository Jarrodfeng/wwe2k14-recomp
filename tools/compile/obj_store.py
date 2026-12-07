r"""S115 TREEOBJS: ONE content-keyed object store shared by the main checkout and every worktree (docs\research\s115\TREEOBJS.md).

    py -I tools\compile\obj_store.py cc --root TREE [--pch PCH=HEADER] -- <clang++ command>   a compiler launcher (the viewer's ninja rules)
    import obj_store; rc, log, served = obj_store.run(clang, args, root=obj_store.tree_root(src))  (tools\compile\unit_cache.py's compile)
    py -I tools\compile\obj_store.py --selftest     two temp trees, tiny compiles; every key part's planted twin serves a wrong object
    py -I tools\compile\obj_store.py --stats        the store's entries and size

Why: a lane worktree compiled from nothing what main had built (lane CREALBUILD: the rdr viewer's 103 units, 126 s in V1's worktree). The viewer's
ninja tree (out\tools\viewer_obj*) and the unit objects (out\unit_cache) are per tree, and their keys hold absolute paths.

How two trees share an object: the compile runs with the TREE ROOT as its current directory and every path argument under the root written relative
to it. thirdparty\ stays absolute: a worktree has none and takes the main checkout's (build_viewer.ps1, unit_cc.py third_party), so that path is
the same text in both. So the preprocessed text, the arguments AND the object itself (__FILE__ strings, line markers) are the same bytes in every
tree whose files are the same, but for the COFF header's time stamp (the compile's clock, which the linker ignores; the selftest compares the rest).
Not with -g (unit_cc's shared flags carry it; the viewer's do not): CodeView's build info holds the compiling tree's absolute folder, source path and
temp object name, so a served -g object names the tree that compiled it. Debug info only: the code and its line table come from the same text.

Key = sha256 of KEY_VERSION, the compiler (path, size, mtime), every compile argument in that relative form (the output names left out), and the
whole `clang -E` text of the unit under those arguments (every header's CONTENT as the preprocessor resolved it, with its line markers). Nothing in
the key is rewritten: two trees share an entry only when their texts are byte-equal. A precompiled header (`--pch P=H`: a -include-pch P argument)
is keyed by the text of the header H it was made from (-E runs with -include H in its place), never by the .pch file (which holds no unit text).
Why this is not the S95 sccache poison (direct mode, docs\LESSONS.md): direct mode keyed on the source plus a header LIST recorded by an earlier
compile and re-hashed only those paths, so a header added or shadowed in another tree was never looked at. Here nothing is carried from an earlier
compile: every lookup preprocesses this compile afresh, in this tree.

Value = the object and the compile's warnings (replayed on a hit). Stored only after a clean compile whose inputs did not change while it ran: every
file the -E depfile names has mtime <= t0, taken 20 ms before the -E run (a file edited during the compile could otherwise be stored under the old
key), and every file the compile itself read (its own -MD list) is one the -E run read (same_inputs: a header that appeared between the two runs and
shadows an include). Temp file + os.replace. The depfile handed back (ninja's deps, unit_cache's stamp) names every file either run read, every path
absolute, in THIS tree.
Cost on a miss: one -E run more than the plain compile (a fraction of the parse; game_syntax measured 0.35 s of 3.2 s on a game unit).
Store: %USERPROFILE%\.cache\wwe2k14-objs (WWE_OBJ_STORE_DIR). WWE_NO_OBJ_STORE=1 = no lookup and no store (the compile still runs in the relative
form). Size: WWE_OBJ_STORE_GB (default 5); at most once an hour a store write deletes the least recently used entries down to 80 % of it, and any `*.tmp` a killed compile left over an hour ago.
A launcher hit prints `[objstore] served <object>` (tools\assets\viewer_ninja.ps1 counts them).
S115 ADMITLEDGER: a command with one input (a unit, a PCH header) reserves its price (kind cc.obj: the unit's own last peak, else the kind's largest
recent one) in the machine-wide ledger (tools\admit\admit_ledger.py) before its first clang starts, and waits there while memory is short, so a ninja
build runs at the thread count with no -j sizing. The compile runs under tools\compile\proc.py run (a job object) and a clean compile's peak commit is
recorded as the unit's next price. A store hit releases the reservation after its -E run.
"""
import hashlib
import os
import shutil
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
for _d in (HERE, os.path.join(os.path.dirname(HERE), 'admit')):
    if _d not in sys.path:
        sys.path.append(_d)
import proc as _proc   # noqa: E402  S115 ADMITLEDGER: each compile runs under a job object, which reads its peak commit
import admit_ledger as _ledger   # noqa: E402  S115 ADMITLEDGER: each compile reserves its price in the machine-wide ledger first
KEY_VERSION = 'treeobjs-1'
KIND = 'cc.obj'   # S115 ADMITLEDGER: the price kind of a compile through this store (the viewer's units and PCH, unit_cc's objects); a unit is priced by its own last peak
_SLOT = threading.local()   # S115 ADMITLEDGER: the reservation of the command this thread runs (run sets it; _clang hands it a clean compile's peak)
PAIR = {'-I', '-D', '-U', '-Xclang', '-include', '-include-pch', '-isystem', '-iquote', '-idirafter', '-imacros', '-x', '-o', '-MF', '-MT', '-MQ',
        '-target', '-arch'}
PATH_PAIR = {'-I', '-include', '-include-pch', '-isystem', '-iquote', '-idirafter', '-imacros'}
DROP_ALONE = {'-MD', '-MMD', '-MP'}
DROP_PAIR = {'-MF', '-MT', '-MQ'}


def _tag():
    return '%d.%d' % (os.getpid(), threading.get_ident())   # (a temp name no other process or thread of this one shares: unit_cache compiles in a pool)


def store_dir():
    return os.environ.get('WWE_OBJ_STORE_DIR') or os.path.join(os.path.expanduser('~'), '.cache', 'wwe2k14-objs')


def store_on():
    return os.environ.get('WWE_NO_OBJ_STORE', '0') in ('', '0')


def tree_root(path):
    """The checkout holding path: the nearest folder with a .git (a folder in the main checkout, a file in a worktree). None outside any."""
    d = os.path.dirname(os.path.abspath(path))
    while True:
        if os.path.exists(os.path.join(d, '.git')):
            return d
        up = os.path.dirname(d)
        if up == d:
            return None
        d = up


def rel(p, root):
    """An absolute path under root (not under root\\thirdparty) -> relative to root; any other path unchanged."""
    if not root:
        return p
    n, r = os.path.normpath(p), os.path.normpath(root)
    nc, rc = os.path.normcase(n), os.path.normcase(r)
    if not nc.startswith(rc + os.sep) or nc.startswith(os.path.join(rc, 'thirdparty') + os.sep):
        return p
    return n[len(r) + 1:]


def _abs(p, cwd):
    return os.path.normpath(p if os.path.isabs(p) else os.path.join(cwd, p))


def parse(args, cwd):
    """clang arguments (no compiler) -> (flags, inputs, obj, obj_as_given, dep, compile_only). Path values absolute (against cwd); -o, -MD / -MMD / -MP,
    -MF / -MT / -MQ taken out (this module writes the depfile: -MF's file, else <object without its extension>.d after -MD / -MMD, as clang names it);
    -c taken out (compile_only); -Ipath written as -I path."""
    flags, inputs, obj, obj_raw, dep, conly, md = [], [], None, None, None, False, False
    i = 0
    while i < len(args):
        a = args[i]
        if a in PAIR and i + 1 < len(args):
            v, i = args[i + 1], i + 2
            if a == '-o':
                obj, obj_raw = _abs(v, cwd), v
            elif a == '-MF':
                dep = _abs(v, cwd)
            elif a not in DROP_PAIR:
                flags += [a, _abs(v, cwd) if a in PATH_PAIR else v]
            continue
        i += 1
        if a in DROP_ALONE:
            md = md or a in ('-MD', '-MMD')
            continue
        if a == '-c':
            conly = True
        elif a.startswith('-I') and len(a) > 2:
            flags += ['-I', _abs(a[2:], cwd)]
        elif not a.startswith('-'):
            inputs.append(_abs(a, cwd))
        else:
            flags.append(a)
    if md and dep is None and obj:
        dep = os.path.splitext(obj)[0] + '.d'
    return flags, inputs, obj, obj_raw, dep, conly


def rel_flags(flags, root):
    out, i = [], 0
    while i < len(flags):
        a = flags[i]
        if a in PAIR and i + 1 < len(flags):
            out += [a, rel(flags[i + 1], root) if a in PATH_PAIR else flags[i + 1]]
            i += 2
        else:
            out.append(a)
            i += 1
    return out


def pch_swap(flags, pch, header):
    """The -E arguments: -include-pch PCH becomes -include HEADER (the text the PCH was made from, so the key holds it). flags are in relative form."""
    out, i = [], 0
    while i < len(flags):
        if flags[i] == '-include-pch' and i + 1 < len(flags) and os.path.normcase(flags[i + 1]) == os.path.normcase(pch):
            out += ['-include', header]
            i += 2
            continue
        out.append(flags[i])
        i += 1
    return out


def clang_id(clang):
    st = os.stat(clang)
    return '%s|%d|%d' % (os.path.normcase(os.path.abspath(clang)), st.st_size, st.st_mtime_ns)


def key(cid, kargs, text):
    h = hashlib.sha256(('%s\0%s\0%s\0' % (KEY_VERSION, cid, '\0'.join(kargs))).encode('utf-8'))
    h.update(text)
    return h.hexdigest()


def _esc(p):
    return p.replace(' ', '\\ ').replace('#', '\\#').replace('$', '$$')


def write_dep(dep, target, paths):
    tmp = '%s.%s.tmp' % (dep, _tag())
    with open(tmp, 'w', encoding='utf-8') as f:
        f.write('%s: %s\n' % (_esc(target), ' \\\n  '.join(_esc(p) for p in paths)))
    os.replace(tmp, dep)


def _dep_paths(dep_file, cwd):
    if HERE not in sys.path:
        sys.path.insert(0, HERE)
    from unit_cache import parse_depfile   # (here, not at the top: unit_cache imports this module)
    with open(dep_file, encoding='utf-8', errors='replace') as f:
        names = parse_depfile(f.read())
    out, seen = [], set()
    for p in names:
        a = _abs(p, cwd)
        if os.path.normcase(a) not in seen:
            seen.add(os.path.normcase(a))
            out.append(a)
    return out


def settled(paths, t0):
    """True when every input is a file whose mtime is not after t0 (nothing changed under the compile)."""
    for p in paths:
        try:
            if os.stat(p).st_mtime_ns > t0:
                return False
        except OSError:
            return False
    return True


def same_inputs(e_paths, c_paths):
    """True when every file the compile read is one the -E run read. A header that appeared between the two runs (a checkout or a merge in this tree)
    and shadows an include is read by the compile only: its object holds the new header while the key holds the old text, so it is not stored. Its
    file time can be old (a copy that keeps times), so settled() alone does not see it."""
    seen = {os.path.normcase(p) for p in e_paths}
    return all(os.path.normcase(p) in seen for p in c_paths)


def union_paths(a, b):
    out, seen = [], set()
    for p in list(a) + list(b):
        if os.path.normcase(p) not in seen:
            seen.add(os.path.normcase(p))
            out.append(p)
    return out


def _entry(k):
    return os.path.join(store_dir(), k[:2], k + '.o')


def _write_text(path, text):
    with open(path, 'w', encoding='utf-8') as f:
        f.write(text)


def _put(k, obj, log):
    e = _entry(k)
    try:
        os.makedirs(os.path.dirname(e), exist_ok=True)
        tlog, tobj = '%s.%s.tmp' % (e[:-2] + '.log', _tag()), '%s.%s.tmp' % (e, _tag())
        _write_text(tlog, log)
        os.replace(tlog, e[:-2] + '.log')
        shutil.copyfile(obj, tobj)
        os.replace(tobj, e)   # (the object last: an entry is served only once its .o exists, and its log is already there)
    except OSError:
        return False   # (a reader holds the entry open, or the disk is full: the object is still built; only the store misses it)
    _maybe_trim()
    return True


def _get(k, obj):
    """-> the stored warnings when the entry exists and was copied to obj, else None."""
    e = _entry(k)
    if not os.path.isfile(e):
        return None
    tmp = '%s.%s.tmp' % (obj, _tag())
    try:
        shutil.copyfile(e, tmp)
        os.replace(tmp, obj)
        os.utime(e, None)   # (least recently used = the trim's order)
    except OSError:
        if os.path.exists(tmp):
            os.remove(tmp)
        return None
    try:
        with open(e[:-2] + '.log', encoding='utf-8') as f:
            return f.read()
    except OSError:
        return ''


def _maybe_trim():
    stamp = os.path.join(store_dir(), 'trim.stamp')
    try:
        if time.time() - os.path.getmtime(stamp) < 3600:
            return
    except OSError:
        pass
    try:
        _write_text(stamp, '')
        trim()
    except OSError:
        pass


def entries():
    out = []
    sd = store_dir()
    for d in os.listdir(sd) if os.path.isdir(sd) else []:
        p = os.path.join(sd, d)
        if os.path.isdir(p):
            for n in os.listdir(p):
                if n.endswith('.o'):
                    st = os.stat(os.path.join(p, n))
                    out.append((st.st_mtime, st.st_size, os.path.join(p, n)))
    return out


def _drop_stale_tmp(age_s=3600):
    """S115 TREEOBJS review (suspicion 5): a killed compile leaves its `*.tmp` (object, log, depfile) in the store; nothing else removes it."""
    sd, now = store_dir(), time.time()
    for d in os.listdir(sd) if os.path.isdir(sd) else []:
        p = os.path.join(sd, d)
        for n in os.listdir(p) if os.path.isdir(p) else []:
            if n.endswith('.tmp'):
                try:
                    if now - os.stat(os.path.join(p, n)).st_mtime > age_s:
                        os.remove(os.path.join(p, n))
                except OSError:
                    pass


def trim(cap_bytes=None):
    """Delete the least recently used entries until the store is under 80 % of its cap. -> entries deleted. Cap: WWE_OBJ_STORE_GB, default 5 (S115: one
    viewer set is ~100 MB; 20 GB outside out\\ was more than this PC's disk margin should give a cache)."""
    _drop_stale_tmp()
    cap = cap_bytes if cap_bytes is not None else float(os.environ.get('WWE_OBJ_STORE_GB') or 5) * (1 << 30)
    es = sorted(entries())
    total = sum(s for _t, s, _p in es)
    gone = 0
    if total <= cap:
        return 0
    for _t, s, p in es:
        if total <= cap * 0.8:
            break
        for f in (p, p[:-2] + '.log'):
            try:
                os.remove(f)
            except OSError:
                pass
        total -= s
        gone += 1
    return gone


def _clang(cmd, cwd, timeout):
    """one compile (S115 ADMITLEDGER: through proc.run, whose job object reads its peak commit; a clean compile's peak goes to the command's
    reservation). -> (exit code, its output)"""
    r = _proc.run(cmd, timeout=timeout, cwd=cwd, text=False)
    slot = getattr(_SLOT, 'slot', None)
    if slot is not None and r.returncode == 0 and not r.timed_out and r.peak_job_commit:
        slot.peak_gb(r.peak_job_commit / 2**30)
    return r.returncode, ((r.stdout or b'') + (r.stderr or b'')).decode('utf-8', errors='replace').strip()


def _plain(clang, rflags, rin, obj, obj_raw, dep, run_cwd, timeout, conly=True):
    """The compile with no lookup and no store, in the relative form; its own depfile, made absolute. -> (exit code, output, False)"""
    tdep = '%s.%s.cd' % (dep, _tag()) if dep else None
    if obj:
        os.makedirs(os.path.dirname(obj), exist_ok=True)
    cmd = [clang] + rflags + (['-c'] if conly else []) + rin + (['-o', obj] if obj else []) + (['-MD', '-MF', tdep] if tdep else [])
    rc, log = _clang(cmd, run_cwd, timeout)
    if tdep and os.path.isfile(tdep):
        if rc == 0:
            write_dep(dep, obj_raw or obj, _dep_paths(tdep, run_cwd))
        os.remove(tdep)
    return rc, log, False


def run(clang, args, root=None, pch=None, cwd=None, timeout=900):
    """One clang command (args without the compiler) through the store. root: the tree (None = no relative form: the key then holds absolute paths and
    only this tree shares it). pch: (pch file, header) for a -include-pch argument. -> (exit code, clang's output, served from the store).
    S115 ADMITLEDGER: a command with one input runs under its reservation in the machine-wide ledger (kind KIND, the input's path under the root)."""
    cwd = cwd or os.getcwd()
    ins = parse(args, cwd)[1]
    if len(ins) != 1:
        return _run(clang, args, root, pch, cwd, timeout)   # (not one unit, e.g. a link: unreserved, the scan prices it)
    with _ledger.reserve(KIND, ins[0], root=os.path.normpath(root) if root else cwd) as slot:
        _SLOT.slot = slot
        try:
            return _run(clang, args, root, pch, cwd, timeout)
        finally:
            _SLOT.slot = None


def _run(clang, args, root, pch, cwd, timeout):
    flags, inputs, obj, obj_raw, dep, conly = parse(args, cwd)
    root = os.path.normpath(root) if root else None
    run_cwd = root or cwd
    rflags, rin = rel_flags(flags, root), [rel(p, root) for p in inputs]
    t0 = time.time_ns()
    if not (conly and obj and len(inputs) == 1 and store_on()):
        return _plain(clang, rflags, rin, obj, obj_raw, dep, run_cwd, timeout, conly)   # not one cached object (a PCH, a link, the store off)
    pch_r = (rel(_abs(pch[0], cwd), root), rel(_abs(pch[1], cwd), root)) if pch else None
    kflags = pch_swap(rflags, *pch_r) if pch_r else list(rflags)
    if '-include-pch' in kflags:   # a PCH with no --pch header (or behind -Xclang): its content would not be in the -E text, so no lookup and no store
        return _plain(clang, rflags, rin, obj, obj_raw, dep, run_cwd, timeout)
    while time.time_ns() < t0 + 20_000_000:   # (file times tick coarsely: anything written once the -E run starts has mtime > t0)
        time.sleep(0.005)
    edep = '%s.%s.ed' % (obj, _tag())
    os.makedirs(os.path.dirname(obj), exist_ok=True)
    try:
        e = subprocess.run([clang] + kflags + ['-E', '-w', '-MD', '-MF', edep, '-MT', 'x'] + rin, cwd=run_cwd, capture_output=True, timeout=timeout)
        paths = _dep_paths(edep, run_cwd) if e.returncode == 0 and os.path.isfile(edep) else None
    finally:
        if os.path.exists(edep):
            os.remove(edep)
    k = key(clang_id(clang), kflags + ['-c'] + rin, e.stdout) if paths is not None else None
    if k:
        got = _get(k, obj)
        if got is not None:
            if dep:
                write_dep(dep, obj_raw, paths)
            return 0, got, True
    tobj = '%s.%s.tmp' % (obj, _tag())
    tdep = tobj + '.d'
    rc, log = _clang([clang] + rflags + ['-c'] + rin + ['-o', tobj, '-MD', '-MF', tdep], run_cwd, timeout)
    if rc or not os.path.isfile(tobj):
        for t in (tobj, tdep):
            if os.path.exists(t):
                os.remove(t)
        return rc or 1, log, False
    cpaths = _dep_paths(tdep, run_cwd) if os.path.isfile(tdep) else None   # (the files the compile itself read)
    if os.path.exists(tdep):
        os.remove(tdep)
    store = k is not None and cpaths is not None and same_inputs(paths, cpaths)   # (-E failed: no key, nothing stored)
    paths = union_paths(paths or [], cpaths or [])   # (the depfile handed back names every file either run read)
    os.replace(tobj, obj)
    if dep:
        write_dep(dep, obj_raw, paths)
    if store and settled(paths, t0):
        _put(k, obj, log)
    return 0, log, False


def _main(argv):
    root, pch = None, None
    if '--' not in argv:
        print(__doc__)
        return 2
    cut = argv.index('--')
    opts, cmd = argv[:cut], argv[cut + 1:]
    i = 0
    while i < len(opts):
        if opts[i] == '--root' and i + 1 < len(opts):
            root, i = opts[i + 1], i + 2
        elif opts[i] == '--pch' and i + 1 < len(opts) and '=' in opts[i + 1]:
            pch, i = tuple(opts[i + 1].split('=', 1)), i + 2
        else:
            print('obj_store: usage: unknown option %s' % opts[i])
            return 2
    if not cmd:
        print('obj_store: usage: no compiler after --')
        return 2
    clang = shutil.which(cmd[0]) or cmd[0]
    rc, log, served = run(clang, cmd[1:], root=root, pch=pch)
    if log:
        print(log)
    if served:
        print('[objstore] served %s' % parse(cmd[1:], os.getcwd())[3])
    return rc


def _selftest():
    import tempfile
    d = tempfile.mkdtemp(prefix='obj_store_')
    store0 = os.path.join(d, 'store')
    os.environ['WWE_OBJ_STORE_DIR'] = store0
    os.environ.pop('WWE_NO_OBJ_STORE', None)
    os.environ['WWE_ADMIT_PEAKS'] = os.path.join(d, 'peaks.jsonl')   # S115 ADMITLEDGER: the selftest's own price record and ledger (d\ledger), never the PC's
    clang = r'C:\Program Files\LLVM\bin\clang++.exe'
    bad = 0
    g = globals()
    A, B = 'main', os.path.join('main', 'out', 'wt', 'land_x')   # (a worktree lives inside the main checkout, as out\wt\land_*)

    def check(ok, what):
        nonlocal bad
        print('%s  %s' % ('PASS' if ok else 'FAIL', what))
        bad += 0 if ok else 1

    def put(tree, relp, text):
        p = os.path.join(d, tree, relp)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'w') as f:
            f.write(text)
        old = time.time_ns() - 5_000_000_000   # (written "before" the compile: the store's settle rule)
        os.utime(p, ns=(old, old))
        return p

    def tree(name):
        put(name, '.git', 'gitdir: elsewhere\n')
        put(name, os.path.join('src', 'k.h'), 'inline int K() { return 1; }\n')
        put(name, os.path.join('src', 's.cpp'), '#include "k.h"\nconst char* g_where = __FILE__;\nint main() {\n#ifdef PLANT\n  return 100;\n#endif\n  return K();\n}\n')
        put(name, os.path.join('src', 'c.cpp'), 'struct S { char c; int i; };\nint main() { return (int)sizeof(S); }\n')
        put(name, os.path.join('src', 'p.h'), 'inline int P() { return 7; }\n')
        put(name, os.path.join('src', 'u.cpp'), 'int main() { return P(); }\n')
        return os.path.join(d, name)

    def build(t, extra=(), unit='s.cpp', pch=False, root='tree'):
        """-> (exe exit code, served, the depfile's text)"""
        r = t if root == 'tree' else None
        o, exe = os.path.join(t, 'out', unit + '.o'), os.path.join(t, 'out', unit + '.exe')
        for f in (o, exe):
            if os.path.exists(f):
                os.remove(f)
        base = ['-std=c++20', '-O1', '-I', os.path.join(t, 'src')] + list(extra)
        pp = None
        if pch:
            pchf = os.path.join(t, 'out', 'p.pch')
            rc, log, _ = run(clang, base + ['-x', 'c++-header', os.path.join(t, 'src', 'p.h'), '-o', pchf], root=r)
            if rc:
                return -1, False, log
            base += ['-include-pch', pchf]
            pp = (pchf, os.path.join(t, 'src', 'p.h'))
        rc, log, served = run(clang, base + ['-c', os.path.join(t, 'src', unit), '-o', o, '-MD', '-MF', o + '.d'], root=r, pch=pp)
        if rc:
            return -1, served, log
        subprocess.run([clang, o, '-o', exe], capture_output=True)
        return (subprocess.run([exe]).returncode if os.path.isfile(exe) else -2), served, open(o + '.d').read()

    def twin(store, fn, real, body):
        os.environ['WWE_OBJ_STORE_DIR'] = os.path.join(d, store)
        g[fn] = body
        try:
            return real()
        finally:
            g[fn] = g['_real_' + fn]
            os.environ['WWE_OBJ_STORE_DIR'] = store0

    g['_real_key'], g['_real_pch_swap'], g['_real_same_inputs'] = key, pch_swap, same_inputs
    try:
        a, b = tree(A), tree(B)
        check(rel(os.path.join(a, 'src', 'x.h'), a) == os.path.join('src', 'x.h') and rel(os.path.join(a, 'thirdparty', 'x.h'), a) == os.path.join(a, 'thirdparty', 'x.h')
              and rel(r'C:\elsewhere\x.h', a) == r'C:\elsewhere\x.h' and tree_root(os.path.join(b, 'src', 's.cpp')) == b,
              'rel: under the root -> relative; root\\thirdparty and outside paths stay absolute; tree_root finds the worktree, not the checkout around it')
        # 1. two trees, the same files: the second is served, its depfile names its own files
        ra = build(a)
        check(ra[0] == 1 and not ra[1], 'tree A: compiled (not served), exit 1: %s' % (ra[:2],))
        rb = build(b)
        check(rb[0] == 1 and rb[1] and os.path.join(b, 'src', 'k.h') in rb[2] and os.path.join(a, 'src', 'k.h') + ' ' not in rb[2] + ' ',
              "tree B, same files: SERVED from A's compile, exit 1, and its depfile names B's own k.h (absolute), not A's: %s" % (rb[:2],))
        recs = _ledger._peaks._load()
        left = [n for n in os.listdir(_ledger.folder()) if n.startswith('r-')]
        check((KIND, 'src/s.cpp') in recs and recs[(KIND, 'src/s.cpp')][1] > 0 and not left,
              "S115 ADMITLEDGER: A's compile reserved in the ledger, ran under a job object and recorded its own peak (%s GB); no reservation is left (%s)"
              % (recs.get((KIND, 'src/s.cpp'), (0, 0))[1], left))
        # 2. the relative compile makes the same bytes in both trees; an absolute one does not
        oa = open(os.path.join(a, 'out', 's.cpp.o'), 'rb').read()
        os.environ['WWE_NO_OBJ_STORE'] = '1'
        build(b)
        ob = open(os.path.join(b, 'out', 's.cpp.o'), 'rb').read()
        build(b, root=None)
        oabs = open(os.path.join(b, 'out', 's.cpp.o'), 'rb').read()
        del os.environ['WWE_NO_OBJ_STORE']
        def nostamp(o):   # (bytes 4-7 of a COFF object = its TimeDateStamp, the compile's clock: the linker does not use it)
            return o[:4] + b'\0\0\0\0' + o[8:]
        at = next((i for i in range(min(len(oa), len(ob))) if nostamp(oa)[i] != nostamp(ob)[i]), -1)
        check(nostamp(oa) == nostamp(ob) and b'src\\s.cpp' in ob,
              "B compiled with the store off makes A's object byte for byte but the COFF time stamp (__FILE__ = src\\s.cpp, relative): sizes %d %d, first difference at %d"
              % (len(oa), len(ob), at))
        check(nostamp(oabs) != nostamp(oa) and b.encode() in oabs, "its twin (an absolute compile, root None) makes another object: B's absolute path is in its __FILE__ string")
        # 3. a header edit seen only through the preprocessed text; twin: a key without the text serves the stale object
        put(B, os.path.join('src', 'k.h'), 'inline int K() { return 5; }\n')
        rb = build(b)
        check(rb[0] == 5 and not rb[1], 'B edits k.h (reached only through #include): compiled again, exit 5: %s' % (rb[:2],))
        tw = twin('store_t1', 'key', lambda: (build(a), build(b))[1], lambda cid, kargs, text: g['_real_key'](cid, kargs, b''))
        check(tw[1] and tw[0] == 1, "its twin (no -E text in the key) serves A's object to B, whose k.h returns 5: exit %d" % tw[0])
        # 4. a flag that changes the code but not the -E text (-fpack-struct=1: no macro, the same text); twin: a key without the arguments
        rc1, rc2 = build(b, unit='c.cpp'), build(b, ['-fpack-struct=1'], unit='c.cpp')
        check(rc1[0] == 8 and rc2[0] == 5 and not rc2[1], '-fpack-struct=1 (the same -E text, other code) is its own entry: exits %d %d (sizeof), served %s' % (rc1[0], rc2[0], rc2[1]))
        tw = twin('store_t2', 'key', lambda: (build(b, unit='c.cpp'), build(b, ['-fpack-struct=1'], unit='c.cpp'))[1],
                  lambda cid, kargs, text: g['_real_key'](cid, [], text))
        check(tw[1] and tw[0] == 8, 'its twin (the arguments left out of the key) serves the unpacked object to the -fpack-struct=1 compile: exit %d (not 5)' % tw[0])
        rp = build(b, ['-DPLANT'])
        check(rp[0] == 100 and not rp[1], 'a -DPLANT compile is its own entry: exit 100: %s' % (rp[:2],))
        # 5. a precompiled header: keyed by its header's text; twin: the PCH left out of the -E run
        ua, ub = build(a, unit='u.cpp', pch=True), build(b, unit='u.cpp', pch=True)
        check(ua[0] == 7 and ub[0] == 7 and ub[1] and not ua[1], 'a -include-pch unit: A compiles (exit %d), B is served (exit %d, served %s)' % (ua[0], ub[0], ub[1]))
        put(B, os.path.join('src', 'p.h'), 'inline int P() { return 8; }\n')
        ub = build(b, unit='u.cpp', pch=True)
        check(ub[0] == 8 and not ub[1] and os.path.join(b, 'src', 'p.h') in ub[2],
              "B edits the PCH's header: the unit is compiled again (exit %d, served %s), its depfile names the header" % (ub[0], ub[1]))

        def pch_twin():
            g['same_inputs'] = lambda e_paths, c_paths: True   # (the read-list check would also refuse to store it: the compile reads p.h, the -E run did not)
            try:
                put(B, os.path.join('src', 'p.h'), 'inline int P() { return 7; }\n')
                build(a, unit='u.cpp', pch=True)
                put(B, os.path.join('src', 'p.h'), 'inline int P() { return 9; }\n')
                return build(b, unit='u.cpp', pch=True)
            finally:
                g['same_inputs'] = g['_real_same_inputs']
        tw = twin('store_t3', 'pch_swap', pch_twin, lambda flags, pch, header: [f for i, f in enumerate(flags) if f != '-include-pch' and (i == 0 or flags[i - 1] != '-include-pch')])
        check(tw[1] and tw[0] == 7, "its twin (the PCH left out of the -E run, the read-list check off) serves A's object to B, whose header returns 9: exit %d" % tw[0])
        n0 = len(entries())
        pchf = os.path.join(b, 'out', 'p.pch')
        unmapped = [run(clang, ['-std=c++20', '-O1', '-include-pch', pchf, '-c', os.path.join(b, 'src', 'u.cpp'), '-o', os.path.join(b, 'out', 'v.o')], root=b)
                    for _ in range(2)]
        check(all(r[0] == 0 and not r[2] for r in unmapped) and len(entries()) == n0,
              'a -include-pch with no --pch header (its content not in the -E text) is compiled every time and never stored (%d -> %d entries)' % (n0, len(entries())))
        # 6. an input changed while the compile ran is not stored
        n0 = len(entries())
        put(A, os.path.join('src', 'k.h'), 'inline int K() { return 3; }\n')
        later = time.time_ns() + 60_000_000_000
        os.utime(os.path.join(a, 'src', 'k.h'), ns=(later, later))
        r1 = build(a)
        check(r1[0] == 3 and not r1[1] and len(entries()) == n0, 'a header newer than the compile start: built (exit %d) but NOT stored (%d -> %d entries)'
              % (r1[0], n0, len(entries())))
        # 7. a header that appears between the -E run and the compile (a checkout or merge in this tree) and shadows an include, with an OLD file time
        #    (a copy that keeps times: the settle rule does not see it); twin: the compile's own read list not compared with the -E run's
        def shadow_case():
            put(B, os.path.join('inc2', 'k2.h'), 'inline int K2() { return 1; }\n')
            put(B, os.path.join('src', 'w.cpp'), '#include "k2.h"\nint main() { return K2(); }\n')
            sh, o, exe = os.path.join(b, 'inc1', 'k2.h'), os.path.join(b, 'out', 'w.o'), os.path.join(b, 'out', 'w.exe')
            os.makedirs(os.path.dirname(sh), exist_ok=True)
            args = ['-std=c++20', '-O1', '-I', os.path.join(b, 'inc1'), '-I', os.path.join(b, 'inc2'), '-c', os.path.join(b, 'src', 'w.cpp'), '-o', o, '-MD',
                    '-MF', o + '.d']
            real_clang = g['_clang']

            def appear(cmd, cwd, timeout):
                put(B, os.path.join('inc1', 'k2.h'), 'inline int K2() { return 6; }\n')
                return real_clang(cmd, cwd, timeout)
            g['_clang'] = appear
            try:
                run(clang, args, root=b)
            finally:
                g['_clang'] = real_clang
            dep1 = open(o + '.d').read()
            os.remove(sh)
            _rc, _log, served = run(clang, args, root=b)
            if os.path.exists(exe):
                os.remove(exe)
            subprocess.run([clang, o, '-o', exe], capture_output=True)
            return (subprocess.run([exe]).returncode if os.path.isfile(exe) else -2), served, dep1
        sc = shadow_case()
        check(sc[0] == 1 and not sc[1] and os.path.join(b, 'inc1', 'k2.h') in sc[2],
              'a shadowing header that appears between the -E run and the compile: that object is not stored (the next build compiles, exit %d, served %s); '
              'its depfile names the new header' % sc[:2])
        tw = twin('store_t4', 'same_inputs', shadow_case, lambda e_paths, c_paths: True)
        check(tw[1] and tw[0] == 6, "its twin (the compile's own read list not compared) stores the object built from the shadowing header under the old "
              "text's key and serves it once the header is gone: exit %d" % tw[0])
        es = entries()
        gone = trim(1)
        check(es and gone == len(es) and not entries(), 'trim to a 1-byte cap deletes every entry, least recently used first (%d of %d)' % (gone, len(es)))
        check(_main(['--root', a]) == 2, 'the launcher without -- is a usage error (exit 2)')
        pf = parse(['-MMD', '-c', 'x.cpp', '-o', r'o\x.o'], a)
        check(pf[4] == os.path.join(a, 'o', 'x.d') and pf[1] == [os.path.join(a, 'x.cpp')], '-MMD without -MF: the depfile is <object>.d, as clang names it (%s)' % pf[4])
    finally:
        shutil.rmtree(d, ignore_errors=True)
    print('obj_store selftest: %s' % ('PASS' if not bad else 'FAIL'))
    return 1 if bad else 0


if __name__ == '__main__':
    a = sys.argv[1:]
    if a[:1] == ['--selftest']:
        sys.exit(_selftest())
    if a[:1] == ['--stats']:
        es = entries()
        print('obj_store: %s: %d entries, %.1f MB' % (store_dir(), len(es), sum(s for _t, s, _p in es) / 1e6))
        sys.exit(0)
    if a[:1] == ['cc']:
        sys.exit(_main(a[1:]))
    print(__doc__)
    sys.exit(2)
