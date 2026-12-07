r"""An up-front memory estimate for a unit with no recorded peak (S115 ADMITDYN, Jarrod 2026-12-06 20:2x: "I wish it could do a super lightweight
estimate of the ram requirement from the get go").

    mb = admit_estimate.closure_mb(unit_path, args, base)    # MB of headers the unit reaches past what its forced includes (the PCH header) reach
    gb = admit_estimate.estimate(points, mb)                  # points = [(mb, peak GB)] of the kind's recorded units -> a HIGH-leaning GB, or None

The feature: a #include regex scan (no clang, no -E), "" resolved from the including file's folder then the -I / -isystem / -imsvc folders of the
unit's own compile line, <> from those folders; an include that resolves nowhere (the compiler's own std / Windows headers) is not counted. The bytes the
forced includes (`-include X`, `-Xclang -include -Xclang X`: CMake's cmake_pch.hxx) reach are taken off: the PCH holds them. Conditional blocks are
not evaluated (more bytes = a higher estimate, the safe side). Each file's include list is read once per process.
The rate: a least-squares line peak = a + b * MB through the kind's recorded units that carry their MB (admit_peaks records it with each peak), moved
up by its largest under-estimate on those units, then x MARGIN; None (the caller falls back to the kind's largest recent peak) with fewer than
MIN_POINTS units, no spread in MB, or a slope that is not positive.
[L fitted] on docs\research\s115\ADMITPEAK.md's eight measured compiles, leave-one-out (each unit estimated from a line through the other seven):
1 of 8 under, by 0.033 GB (asset_load.cpp 0.639 for 0.672); the rest 0.15-1.09 GB over (docs\research\s115\ADMITDYN.md section 4).
"""
import os
import re
import statistics
import threading

MARGIN = 1.10
MIN_POINTS = 3
INC = re.compile(r'^[ \t]*#[ \t]*include[ \t]*([<"])([^>"\r\n]+)[>"]', re.M)
_INCS = {}
_LOCK = threading.Lock()


def inputs(args, base=None):
    """(include folders, forced includes) of a compile line (a list); relative paths are taken from `base`"""
    dirs, forced = [], []
    a = [str(x) for x in (args or [])]
    i = 0
    while i < len(a):
        x = a[i]
        if x in ('-I', '-isystem', '-imsvc', '/I', '-iquote') and i + 1 < len(a):
            dirs.append(a[i + 1])
            i += 2
            continue
        if x.startswith(('-I', '/I')) and len(x) > 2:
            dirs.append(x[2:])
        elif x.startswith('-isystem') and len(x) > 8:
            dirs.append(x[8:])
        elif x == '-include' and i + 1 < len(a):
            forced.append(a[i + 1])
            i += 2
            continue
        elif x == '-Xclang' and i + 3 < len(a) and a[i + 1] == '-include' and a[i + 2] == '-Xclang':
            forced.append(a[i + 3])
            i += 4
            continue
        i += 1
    fix = (lambda p: p if os.path.isabs(p) or not base else os.path.join(str(base), p))
    return [fix(d) for d in dirs], [fix(f) for f in forced]


def _includes(path):
    with _LOCK:
        got = _INCS.get(path)
    if got is None:
        try:
            with open(path, encoding='utf-8', errors='replace') as f:
                got = INC.findall(f.read())
        except OSError:
            got = []
        with _LOCK:
            _INCS[path] = got
    return got


def _closure(starts, dirs):
    seen, stack = set(), [os.path.normpath(s) for s in starts]
    while stack:
        p = stack.pop()
        if p in seen:
            continue
        seen.add(p)
        here = os.path.dirname(p)
        for kind, name in _includes(p):
            for d in ([here] if kind == '"' else []) + dirs:
                q = os.path.normpath(os.path.join(d, name))
                if os.path.isfile(q):
                    if q not in seen:
                        stack.append(q)
                    break
    return seen


def closure_mb(unit, args, base=None, precompiled=True):
    """MB (10^6 bytes) of the text the parse reads: the files the unit reaches by #include, less what its forced includes reach when they are a PCH
    (precompiled); a parse without a PCH reads its forced includes as text, so they and what they reach are counted (S115 ADMITDYN review). None when
    the unit cannot be read."""
    u = str(unit) if os.path.isabs(str(unit)) or not base else os.path.join(str(base), str(unit))
    if not os.path.isfile(u):
        return None
    dirs, forced = inputs(args, base)
    forced = [f for f in forced if os.path.isfile(f)]
    pch = _closure(forced, dirs) if (forced and precompiled) else set()
    starts = [u] if precompiled else [u] + forced
    total = 0
    for p in _closure(starts, dirs) - pch:
        try:
            total += os.path.getsize(p)
        except OSError:
            pass
    return total / 1e6


def fit(points):
    """[(mb, gb)] -> (a, b, shift) of the high-leaning line, or None (too few points, no spread, slope not positive)"""
    pts = [(float(x), float(y)) for x, y in points if x is not None and y is not None]
    if len(pts) < MIN_POINTS:
        return None
    xs, ys = [p[0] for p in pts], [p[1] for p in pts]
    mx, my = statistics.mean(xs), statistics.mean(ys)
    sxx = sum((x - mx) ** 2 for x in xs)
    if sxx <= 1e-12:
        return None
    b = sum((x - mx) * (y - my) for x, y in pts) / sxx
    if b <= 0:
        return None
    a = my - b * mx
    shift = max(0.0, max(y - (a + b * x) for x, y in pts))
    return a, b, shift


def estimate(points, mb):
    """a HIGH-leaning peak (GB) for a unit of `mb` closure MB from the kind's recorded (mb, gb) points, or None"""
    if mb is None:
        return None
    f = fit(points)
    if f is None:
        return None
    a, b, shift = f
    return max(0.0, (a + b * float(mb) + shift) * MARGIN)
