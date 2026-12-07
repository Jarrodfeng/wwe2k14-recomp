r"""Self-measured compile prices (S115 ADMITDYN; docs\DECISIONS.md 2026-12-06 20:1x): every gated compile / parse records its own peak commit as it
finishes, keyed by kind and unit, and the build share prices the next launch from this record, never from a hand-measured table.

    import admit_peaks
    admit_peaks.record('syntax.worker', 'src/app/app_post_setup.cpp', 1.955, mb=11.7)  # GB: the job's peak commit (proc.py Result.peak_job_commit);
                                                                                        # mb: its include-closure MB (admit_estimate.closure_mb)
    admit_peaks.price('syntax.worker', 'src/app/app_post_setup.cpp')        # -> (1.955, 'own')
    admit_peaks.price('syntax.worker', 'src/new_unit.cpp', mb=3.2)          # -> (an up-front estimate from its closure, 'estimate')
    admit_peaks.price('syntax.worker', 'src/new_unit.cpp')                  # -> (the largest recent peak of the kind, 'kind'), or (None, 'none')
    admit_peaks.price_path('C:/x/out/wt/land_a/src/app/app_post_setup.cpp') # a running compiler's source path -> its unit's last peak, or None

The record: one JSON line per finished launch {"t", "kind", "unit", "gb"[, "mb"]} appended to env WWE_ADMIT_PEAKS, else
%LOCALAPPDATA%\wwe2k14-admit\peaks.jsonl (machine-wide: the main checkout and every worktree compile on the same PC, so they share it).
  * A unit's price is its LAST record: a unit that grew or shrank is re-priced by its next run (the hand table was right only until the code changed:
    S115's split left it at 3.0 / 4.0 GB against real peaks of 2.0 / 1.96 GB all day).
  * A never-seen unit whose include closure was read (mb) is priced by tools\admit\admit_estimate.py: a high-leaning line through the kind's recent
    recorded (mb, peak) units ('estimate', [L fitted]); without a closure or enough points, at the largest peak among the kind's KIND_RECENT most
    recently recorded units ('kind'), so a peak the code no longer has ages out.
  * A kind with no record has no price: tools\admit\admit_py.py Gate runs such a launch alone, and it measures itself.
Units are keyed by their path under the tree root (lower case, forward slashes), so every worktree prices the same unit alike. Over COMPACT_BYTES
the file is rewritten with the last record of each (kind, unit). A torn or foreign line is skipped. Nothing runs at import time.
"""
import json
import os
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.append(HERE)
import admit_estimate as _est   # noqa: E402

KIND_RECENT = 256            # a new unit of a kind is priced from the kind's last 256 recorded units
COMPACT_BYTES = 4 << 20      # past 4 MB the record keeps only the last line of each (kind, unit)
_LOCK = threading.Lock()
_CACHE = {}


def path():
    """the record file: env WWE_ADMIT_PEAKS (tests), else %LOCALAPPDATA%\\wwe2k14-admit\\peaks.jsonl"""
    p = os.environ.get('WWE_ADMIT_PEAKS')
    if p:
        return os.path.abspath(p)
    base = os.environ.get('LOCALAPPDATA') or os.path.join(os.path.expanduser('~'), '.cache')
    return os.path.join(base, 'wwe2k14-admit', 'peaks.jsonl')


def unit_key(unit, root=None):
    """a unit's key: its path under `root` when it lies there, lower case, forward slashes ('' for none)"""
    if not unit:
        return ''
    u = str(unit)
    if root:
        try:
            r = os.path.relpath(os.path.abspath(u), os.path.abspath(str(root)))
            if not r.startswith('..'):
                u = r
        except ValueError:
            pass   # another drive: the full path is the key
    u = u.replace('\\', '/').lower()
    while u.startswith('./'):
        u = u[2:]
    return u


def _load():
    """{(kind, unit): (order, gb, mb or None)}: each pair's LAST record, read from the file (cached on its size and mtime)"""
    p = path()
    try:
        st = os.stat(p)
    except OSError:
        return {}
    sig = (p, st.st_size, st.st_mtime_ns)
    with _LOCK:
        if _CACHE.get('sig') == sig:
            return _CACHE['last']
    last = {}
    try:
        with open(p, encoding='utf-8', errors='replace') as f:
            for seq, ln in enumerate(f):
                try:
                    r = json.loads(ln)
                    k = (str(r['kind']), str(r['unit']))
                    gb = float(r['gb'])
                    mb = float(r['mb']) if r.get('mb') is not None else None
                except (ValueError, KeyError, TypeError, AttributeError):
                    continue   # a torn or foreign line
                if gb <= 0:
                    continue
                last[k] = (seq, gb, mb)   # a unit's price is its LAST record
    except OSError:
        return {}
    with _LOCK:
        _CACHE.update(sig=sig, last=last)
    return last


def price(kind, unit, mb=None):
    """-> (GB, how): (its own last peak, 'own'); a never-seen unit: (an estimate from its closure MB, 'estimate'), else (the largest of its kind's
    recent units, 'kind'); a kind with none: (None, 'none')"""
    last = _load()
    k = (str(kind), unit_key(unit)) if unit else None
    if k is not None and k in last:
        return last[k][1], 'own'
    rec = sorted((v for (kd, _u), v in last.items() if kd == str(kind)), reverse=True)[:KIND_RECENT]
    if not rec:
        return None, 'none'
    est = _est.estimate([(m, g) for _s, g, m in rec if m is not None], mb)
    if est is not None:
        return est, 'estimate'
    return max(g for _s, g, _m in rec), 'kind'


def price_path(src):
    """a running compiler's source path -> the last recorded peak of the unit it names (the longest recorded unit that ends the path, any kind; the
    larger when two kinds hold it), or None when no record names it"""
    if not src:
        return None
    s = unit_key(src)
    best, blen = None, -1
    for (_kd, u), (_seq, gb, _mb) in _load().items():
        if u and (s == u or s.endswith('/' + u)):
            if len(u) > blen or (len(u) == blen and gb > best):
                best, blen = gb, len(u)
    return best


def record(kind, unit, gb, mb=None):
    """append one finished launch's peak (GB of commit) as its unit's new price, with its closure MB when known; compacts the file past COMPACT_BYTES"""
    k = unit_key(unit)
    gb = float(gb)
    if not k or gb <= 0:
        return
    p = path()
    os.makedirs(os.path.dirname(p), exist_ok=True)
    row = {'t': round(time.time(), 1), 'kind': str(kind), 'unit': k, 'gb': round(gb, 4)}
    if mb is not None:
        row['mb'] = round(float(mb), 3)
    with open(p, 'a', encoding='utf-8') as f:
        f.write(json.dumps(row) + '\n')
    try:
        if os.path.getsize(p) > COMPACT_BYTES:
            _compact(p)
    except OSError:
        pass


def _compact(p):
    """rewrite the record with the last line of each (kind, unit), in record order (a temp file + os.replace; an append that races it is lost, and
    that unit's next run records it again)"""
    rows = sorted(_load().items(), key=lambda kv: kv[1][0])
    tmp = '%s.%d.tmp' % (p, os.getpid())
    try:
        with open(tmp, 'w', encoding='utf-8') as f:
            for (kind, unit), (_seq, gb, mb) in rows:
                r = {'kind': kind, 'unit': unit, 'gb': gb}
                if mb is not None:
                    r['mb'] = mb
                f.write(json.dumps(r) + '\n')
        os.replace(tmp, p)
    except OSError:
        try:
            os.remove(tmp)
        except OSError:
            pass
