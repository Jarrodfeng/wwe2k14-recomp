"""qlisting (S112 BRANCHES): the listing-reading helpers tools\\q\\qfieldsheet.py and tools\\q\\qbranches.py share, factored out of qfieldsheet.

  * qmulti(questions): `q --blind multi` chunks, capped (tools\\harness\\capped.py: 4 GB cap, a chunk that dies alone is retried one by one), 6 in parallel;
  * the line shapes of a blind `q decomp` listing (HDR header, PFX `+HH ` offset prefix, STORE `[x] = v (type)`, CONST);
  * the condition paths: enclosing() (the `if (C) {` lines around a line, `} else {` negated), phi_values() (a `rN@HHHH = one of:` line ->
    [(value, "@block")]), when_text() (the innermost-2 rule with the phi path kept first), split_args().
"""
import math
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
ENV = dict(os.environ, WWE_Q_BLIND="1")
CAPPED = os.path.join(ROOT, "tools", "harness", "capped.py")


# ---------------------------------------------------------------- q, blind, capped, chunked
def _chunk_run(questions, timeout=150):
    cmd = [sys.executable, "-I", CAPPED, "4", str(timeout), ROOT, "--", "py", "tools/q/q.py", "--blind", "multi"] + questions
    r = subprocess.run(cmd, cwd=ROOT, env=ENV, capture_output=True, text=True, encoding="utf-8", errors="replace")
    out = {}
    cur, buf = None, []
    for ln in r.stdout.splitlines():
        m = re.match(r"^== \[(\d+)/\d+\] q ", ln)
        if m:
            cur, buf = int(m.group(1)), []
            continue
        m = re.match(r"^-- \[(\d+)/\d+\] exit (\d+)", ln)
        if m and cur is not None and int(m.group(1)) == cur:
            out[cur - 1] = "\n".join(buf)
            cur = None
            continue
        if cur is not None:
            buf.append(ln)
    return out


def qmulti(questions, threads=6):
    """-> list of answer texts ('' where a question died); a dead chunk is retried one by one."""
    n = len(questions)
    if not n:
        return []
    size = min(60, max(8, math.ceil(n / float(threads))))
    chunks = [(i, questions[i:i + size]) for i in range(0, n, size)]
    res = [None] * n

    def work(c):
        i0, qs = c
        got = _chunk_run(qs)
        for k in range(len(qs)):
            if k not in got:
                one = _chunk_run([qs[k]], 60)
                got[k] = one.get(0, "")
        return i0, got

    with ThreadPoolExecutor(threads) as ex:
        for i0, got in ex.map(work, chunks):
            for k, t in got.items():
                res[i0 + k] = t
    return [t or "" for t in res]


# ---------------------------------------------------------------- listing line shapes
HDR = re.compile(r"^sub_[0-9A-F]+\s+0x[0-9A-F]+\s+size (\d+) \((\d+) insns\)")
PFX = re.compile(r"^\s*\+([0-9A-F]+)\s+(.*)$")
CMT = re.compile(r"//\s*\+([0-9A-F]+)")
CONST = re.compile(r"^(-?\d+|0x[0-9A-Fa-f]+|-?\d+\.\d+)$")
STORE = re.compile(r"^\[(.+?)\] = (.*?)\s+\((\w+)\)\s*$")
IFRX = re.compile(r"^(\s*)if \((.*)\) \{\s*(//.*)?$")
PHIVAL = re.compile(r"@([0-9A-F]{8}) (.*?)(?=, @[0-9A-F]{8} |, \+\d+ more|$)")


def split_args(s):
    out, depth, cur = [], 0, ""
    for ch in s:
        if ch in "([":
            depth += 1
        elif ch in ")]":
            depth -= 1
        if ch == "," and depth == 0:
            out.append(cur.strip())
            cur = ""
        else:
            cur += ch
    if cur.strip():
        out.append(cur.strip())
    return out


def tr(t):
    t = re.sub(r"in_r3\+(\d+)", r"p+\1", t)
    t = re.sub(r"ret#[0-9A-F]+\+(\d+)", r"obj+\1", t)
    return t.replace("?,", "").replace(",?", "").replace("skips: ?", "skips: (nothing named)").replace("runs: ?", "runs: (nothing named)")


# ---------------------------------------------------------------- condition paths
def _ind(s):
    return len(s) - len(s.lstrip())


def enclosing(lines, i):
    """the conditions of the `if (C) {` lines enclosing line i, outermost first; inside `} else {` the condition is negated"""
    cur, out, skip = _ind(lines[i]), [], None
    for j in range(i - 1, -1, -1):
        l = lines[j]
        if not l.strip():
            continue
        n = _ind(l)
        m = IFRX.match(l)
        if skip is not None:
            if n == skip[0] and (l.strip() == "do {" if skip[1] == "loop" else m):     # a `} while` closes a `do {`, never an if
                if skip[1] == "else":
                    out.append("!(%s)" % m.group(2))
                    cur = n
                skip = None
            continue
        if n >= cur:
            continue
        s = l.strip()
        if m:
            out.append("(%s)" % m.group(2))
            cur = n
        elif s.startswith("} else"):
            skip = (n, "else")
        elif s.startswith("} while"):    # S112 BRANCHES review: a loop above the line; before, its `}` waited for an `if` and lost the ifs around both
            skip = (n, "loop")
        elif s.startswith("}"):
            skip = (n, "closed")
    return out[::-1]


def phi_values(lines, name):
    for l in lines:
        s = l.strip()
        if s.startswith(name + " = one of: "):
            return [(m.group(2).strip(), "@" + m.group(1)) for m in PHIVAL.finditer(s[len(name) + 11:])]
    return None


def when_text(path, guard, conv=tr):
    # a phi value keeps its own block path (innermost 2) and the store's innermost guard; a plain store its innermost 2 guards
    sel = (path[-2:] + guard[-1:]) if path else guard[-2:]
    seen = []
    for c in sel:
        if c not in seen:
            seen.append(c)
    return " && ".join(conv(c) for c in seen) or None


# ---------------------------------------------------------------- the edges into a join (S112 BRANCHES review; qbranches selects, qfieldsheet phi stores)
# Polarity, read against the asm: `if (C) {   // +X, skips to @T` / `else @T` = the branch past the body is on !C, the body RUNS when C
# (sub_8276E7B0 +34 `beq cr6` past `if (ret#28 != 0)`); an inline `+X  if (C) goto @T` jumps when C (sub_8296FF10 +44 `beq`, `ret#3C == 0`).
LABEL = re.compile(r"^\s*@([0-9A-F]{8})\s+\[listing")
EXIT = re.compile(r"^(?:if \(.*\) )?(?:return\b|tail\b|goto @([0-9A-F]{8})|switch \(.*\) -> (.*))")
IFTGT = re.compile(r"//\s*\+[0-9A-F]+, (?:skips to|else) @([0-9A-F]{8})")
WHILE = re.compile(r"^\} while \((.*)\);")
JOIN = re.compile(r"^\}\s+// join @([0-9A-F]{8})")
TARGET = re.compile(r"(?:goto|skips to|else|join) @([0-9A-F]{8})")


def targets(lines):
    """every block some line branches to (goto, skip / else target, join, switch case): a block other edges may enter"""
    out = set(TARGET.findall("\n".join(lines)))
    for l in lines:
        m = PFX.match(l)
        e = EXIT.match(m.group(2).strip()) if m else None
        if e and e.group(2):
            out.update(re.findall(r"@([0-9A-F]{8})", e.group(2)))
    return out


def next_label(lines, k):
    for j in range(k + 1, len(lines)):
        m = LABEL.match(lines[j])
        if m:
            return m.group(1)
    return None


def flow_from(lines, k):
    """[(block, edge condition or None)] of a block whose own lines end before line k with no branch of its own; None = not read"""
    while k < len(lines):
        l, s = lines[k], lines[k].strip()
        if not s or s == "}":
            k += 1
            continue
        lm, im, wm, jm = LABEL.match(l), IFRX.match(l), WHILE.match(s), JOIN.match(s)
        if lm:
            return [(lm.group(1), None)]
        if im:
            t = IFTGT.search(l)
            return [(next_label(lines, k), "(%s)" % im.group(2)), (t.group(1), "!(%s)" % im.group(2))] if t else None
        if s == "do {":
            return [(next_label(lines, k), None)]
        if wm:      # the last block of a loop body: back to the head, or out
            n = _ind(l)
            do = next((j for j in range(k - 1, -1, -1) if _ind(lines[j]) == n and lines[j].strip() == "do {"), None)
            return [(next_label(lines, do), "(%s)" % wm.group(1)), (next_label(lines, k), "!(%s)" % wm.group(1))] if do is not None else None
        if s == "} else {":     # the then-part's last block: its goto to the join is not printed
            n = _ind(l)
            end = next((lines[j].strip() for j in range(k + 1, len(lines)) if _ind(lines[j]) == n and lines[j].strip().startswith("}")), "")
            j2 = JOIN.match(end)
            return [(j2.group(1), None)] if j2 else None
        if jm:
            return [(jm.group(1), None)]
        return None
    return None


def successors(lines, bj):
    """[(block, edge condition or None)] of the block labelled at line bj, from its last line; [] after a return; None = not read"""
    ind, k, last = _ind(lines[bj]), bj + 1, None
    while k < len(lines) and (not lines[k].strip() or _ind(lines[k]) > ind):
        m = PFX.match(lines[k])
        if m:
            last = m.group(2).strip()
        k += 1
    if last is not None:
        if last.startswith("goto @"):
            return [(last[6:14], None)]
        g = re.match(r"^if \((.*)\) goto @([0-9A-F]{8})", last)
        if g:
            return [(g.group(2), "(%s)" % g.group(1)), (next_label(lines, k - 1), "!(%s)" % g.group(1))]
        if last.startswith("return") or last.startswith("tail "):
            return []
        if EXIT.match(last):     # a switch, a conditional return / tail: not read
            return None
    return flow_from(lines, k)


def edge_cond(lines, bj, join, targeted):
    """the condition of the edge on which the block at line bj hands its value straight to @join (None: every edge); False when the
    listing does not say it exactly (no edge to the join, an edge not read, or another edge into a block other lines branch to,
    which may carry the value to the join too: q decomp flattens a chain of joins to the blocks before them)"""
    if bj is None:
        return False
    succ = successors(lines, bj)
    if not succ or any(t is None for t, _c in succ):
        return False
    hits = [c for t, c in succ if t == join]
    if not hits or any(t != join and t in targeted for t, _c in succ):
        return False
    return None if len(hits) == len(succ) else hits[0]
