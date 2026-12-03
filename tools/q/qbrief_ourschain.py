r"""q brief's decision chain for OUR top site (S112 lever 5, 2026-12-03; Jarrod: "I expect almost all visual errors to be our code").

    py -I tools\q\qbrief_ourschain.py --fn NAME --site FILE:LINE [--site FILE:LINE] [--hops 3]

For each site (a drop / substitute row q drops printed, in the function NAME): the site's line, then where each name in it is set inside
the function (the last `name = ...` / declaration above the site), hop by hop (up to --hops), and the bodies of OUR functions called on
those lines (q ours fn finds them; each body capped). STAGEBLACK (the stage screens black in matches) took a probe 19 turns, 2.5 min, to walk
`how != IdleDraw::Black` -> `how = IdleDrawFor(entrance, goes)` -> `entrance = stage_look::Entrance(ctx.t)` -> Entrance's body: this prints that
walk. Text only (no parser): a line it cannot place is left out, never guessed; the probe reads past it.
"""
import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
MAX_DEFS = 10          # definition lines shown per site
MAX_BODIES = 3         # callee bodies shown per site
BODY_CAP = 24          # lines of one callee body
WORD = re.compile(r'[A-Za-z_]\w*')
CALL = re.compile(r'((?:[A-Za-z_]\w*::)*[A-Za-z_]\w*)\s*\(')
SKIP = set('''if else for while switch return case break continue do sizeof static_cast reinterpret_cast const_cast dynamic_cast const auto bool int
unsigned signed char short long float double void uint8_t uint16_t uint32_t uint64_t int8_t int16_t int32_t int64_t size_t true false nullptr
std this new delete static inline constexpr struct class enum namespace using typename template operator and or not memory_order_relaxed
load store min max move assign push_back emplace_back begin end size empty data front back insert erase find count at reset get'''.split())
FN_HEAD = re.compile(r'^== function (\S+)\s+(\S+?):(\d+)-(\d+)')


def q(*args, timeout=30):
    try:
        r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'q.py')] + list(args), cwd=ROOT, capture_output=True, text=True,
                           encoding='utf-8', errors='replace', timeout=timeout)
        return r.stdout
    except Exception:
        return ''


def fn_ranges(name):
    """-> [(qualified name, path, first, last)] from q ours fn NAME"""
    out = []
    for ln in q('ours', 'fn', name).splitlines():
        m = FN_HEAD.match(ln)
        if m:
            out.append((m.group(1), m.group(2).replace('\\', '/'), int(m.group(3)), int(m.group(4))))
    return out


def read(path):
    try:
        with open(os.path.join(ROOT, path), encoding='utf-8', errors='replace') as f:
            return f.read().splitlines()
    except OSError:
        return []


def code_of(line):
    return line.split('//', 1)[0]


def names_in(text):
    return [w for w in dict.fromkeys(WORD.findall(code_of(text))) if w not in SKIP and not w.isupper() and len(w) > 1]


def def_line(lines, lo, hi, name):
    """the last line in [lo, hi) (0-based) that sets `name`: a declaration `T name =` / `T name(` / `T name;` or an assignment `name =`"""
    decl = re.compile(r'(?:[\w:<>,*&\s]+?)[\s*&]%s\s*(?:=(?!=)|\(|\{|;|\[)' % re.escape(name))
    asg = re.compile(r'(?<![\w.>])%s\s*(?:[+\-*/|&]?=)(?!=)' % re.escape(name))
    for i in range(hi - 1, lo - 1, -1):
        c = code_of(lines[i])
        if name not in c:
            continue
        if asg.search(c) or (decl.search(' ' + c) and not c.lstrip().startswith(('if', 'return', 'for', 'while'))):
            return i
    return None


def chain(path, line, fn_lo, fn_hi, hops):
    """-> [(line_no, text)] definition lines, in the order found (the site's own names first)"""
    lines = read(path)
    if not lines or not (1 <= line <= len(lines)):
        return [], lines
    got, seen_lines, frontier = [], {line - 1}, [line - 1]
    seen_names = set()
    for _hop in range(hops):
        nxt = []
        for i in frontier:
            for nm in names_in(lines[i]):
                if nm in seen_names:
                    continue
                seen_names.add(nm)
                d = def_line(lines, fn_lo - 1, i, nm)
                if d is not None and d not in seen_lines:
                    seen_lines.add(d)
                    got.append((d + 1, lines[d].strip()))
                    nxt.append(d)
                    if len(got) >= MAX_DEFS:
                        return got, lines
        frontier = nxt
        if not frontier:
            break
    return got, lines


def callees(texts, own_fn):
    """our functions called on these lines, in order (qualified names first: they are the most specific)"""
    seen = []
    for t in texts:
        for m in CALL.finditer(code_of(t)):
            nm = m.group(1)
            base = nm.split('::')[-1]
            if base in SKIP or base == own_fn.split('::')[-1] or nm in seen or base[0].islower() and '::' not in nm:
                continue
            seen.append(nm)
    return seen


def main(argv):
    ap = argparse.ArgumentParser(prog='qbrief_ourschain')
    ap.add_argument('--fn', required=True)
    ap.add_argument('--site', action='append', required=True)
    ap.add_argument('--hops', type=int, default=3)
    a = ap.parse_args(argv)
    ranges = fn_ranges(a.fn)
    for s in a.site:
        path, _, ln = s.rpartition(':')
        path, ln = path.replace('\\', '/'), int(ln)
        own = next((r for r in ranges if r[1] == path and r[2] <= ln <= r[3]), None)
        if own is None:
            print('%s:%d  %s: no function range from q ours fn (the chain needs it)' % (path, ln, a.fn))
            continue
        defs, lines = chain(path, ln, own[2], own[3], a.hops)
        print('%s:%d  in %s (%s:%d-%d): where its names are set [our code; text read, hop by hop]' % (path, ln, own[0], path, own[2], own[3]))
        print('  site %d: %s' % (ln, lines[ln - 1].strip()[:220]))
        for d, t in defs:
            print('  set  %d: %s' % (d, t[:220]))
        shown = 0
        for c in callees([t for _, t in defs] + [lines[ln - 1]], own[0]):
            if shown >= MAX_BODIES:
                break
            rr = fn_ranges(c)
            if len(rr) != 1:          # not ours, or ambiguous: left out, never guessed
                continue
            qn, p, lo, hi = rr[0]
            body = read(p)[lo - 1:hi]
            print('  body of %s (%s:%d-%d)%s:' % (qn, p, lo, hi, ', first %d lines' % BODY_CAP if len(body) > BODY_CAP else ''))
            for k, t in enumerate(body[:BODY_CAP]):
                print('    %d: %s' % (lo + k, t.rstrip()[:200]))
            shown += 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
