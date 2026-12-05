r"""qnotread (S112 lane TOPUPNOTREAD): the functions a stored reading itself says it did NOT read (`sub_X (not read)` in its purpose / because / missing text).

A code reader or checker that stores `listing needed: no` can still write, in its purpose, "sub_8296D780, sub_8296D808 (not read)" or "Not read: sub_82270DB8, ...":
those are open reads (CLAUDE.md "Mapping a system", step 2: every unit read deep with nothing left open). Before this, `q topup` (qreadtopup.py) selected only units
whose reading said `listing needed: yes` and the deep-read rule (qreadissued.classify) counted such a unit as read (S112 RENDER100: 67 of 267 units, about 200 functions).

names(text) -> [addr] the functions the text says were not read, in text order, each once. The shapes the stored readings use (RENDER100 r100correct):
  a list right before the marker     sub_A, sub_B / sub_C (not read)       sub_A not read       sub_A, sub_B are helpers (not read)      sub_A (both calls, not read)
  hex-suffix shorthand               sub_8284B700, BDC8, BF98 (not read) = sub_8284B700, sub_8284BDC8, sub_8284BF98 (the short form replaces the address's tail)
  a bare address in the list         sub_82250688 / 822515B0 / 82251600 are getters (not read)
  a range                            cluster 7 sub_8234FB58..sub_8234FEA8 (not read): its two ENDS (the interior has no name in the text)
  clusters in one list               cluster 1 sub_A..sub_B, cluster 2 sub_C/sub_D (not read)
A list run may also take in a function the reader described just before (sub_A (what it does), sub_B (not read)): the top-up then gives one function more, never fewer.
  the marker inside a parenthesis    sub_827D5808 (vt 0x820337C4 slot +4, not read; ...)  and  (sub_82403430..sub_82403AE8, not read beyond rows)
  a list after the marker            Not read: sub_82270DB8, sub_82271A08.
The marker is `not read` (also `not read beyond ..`, `not read in detail`, `bodies not read`); `does / do / did not read` and `not ready` are not it. A list must start
with a sub_X name; up to four lowercase words ("are helpers", "calls") may stand between the list and the marker. A sentence that names no function ("others (not read)",
"the 184 alone functions not read") gives none: there is nothing to list.
of_reading(row) -> the names of a reading's purpose, because and missing.
Selftest: py -I tools\q\qnotread_selftest.py
"""
import re

MARK = re.compile(r'(?<![A-Za-z])(?<!does )(?<!do )(?<!did )not\s+read\b', re.I)
_FULL = r'sub_[0-9A-Fa-f]{8}'
_ITEM = r'(?:sub_[0-9A-Fa-f]{8}|\b8[0-9A-Fa-f]{7}|\b[0-9A-F]{3,4})\b(?:\s*\([^()]*\))?'
_SEP = r'(?:\s*(?:,|/|\.\.|\band\b|\bor\b)\s*(?:(?:and\s+)?cluster\s+\d+\s*)?)'      # "cluster 1 sub_A..sub_B, cluster 2 sub_C/sub_D (not read)": one list
_RUN = r'(%s(?:\s*\([^()]*\))?(?:%s%s)*)' % (_FULL, _SEP, _ITEM)
BEFORE = re.compile(_RUN + r'\)?(?:,?\s*(?:and\s+)?(?:others|the rest))?(?:\s+[a-z][a-z0-9-]*){0,4}\s*[,:]?\s*$')
AFTER = re.compile(r'\s*:\s*' + _RUN)
TOKEN = re.compile(r'sub_([0-9A-Fa-f]{8})|\b(8[0-9A-Fa-f]{7})\b|\b([0-9A-F]{3,4})\b')
PARENS = re.compile(r'\([^()]*\)')
WINDOW = 400        # how far back a list may start


def _addrs(run):
    """the addresses of one list run, the hex-suffix shorthand expanded; the parentheticals of the run (descriptions) left out"""
    out, prev = [], None
    for m in TOKEN.finditer(PARENS.sub(' ', run)):
        if m.group(1) or m.group(2):
            prev = (m.group(1) or m.group(2)).upper()
        elif prev is not None:
            prev = prev[:8 - len(m.group(3))] + m.group(3)
        else:
            continue
        out.append(int(prev, 16))
    return out


def _before(text, at):
    """the list that ends right before the marker at `at`: first the text as it is (the list inside the marker's own parenthesis), else the text cut at the
    parenthesis the marker stands in (the list before it)"""
    pre = text[max(0, at - WINDOW):at]
    m = BEFORE.search(pre)
    if m:
        return _addrs(m.group(1))
    depth, k = 0, len(pre) - 1
    while k >= 0:
        ch = pre[k]
        if ch == ')':
            depth += 1
        elif ch == '(':
            if depth == 0:
                break
            depth -= 1
        k -= 1
    if k < 0:
        return []
    m = BEFORE.search(pre[:k])
    return _addrs(m.group(1)) if m else []


def names(text):
    """[addr] the functions the text says were not read (module doc), in text order, each once"""
    seen = []
    for mk in MARK.finditer(text or ''):
        got = _before(text, mk.start())
        ma = AFTER.match(text, mk.end())
        if ma:
            got += _addrs(ma.group(1))
        for a in got:
            if a not in seen:
                seen.append(a)
    return seen


def of_reading(row):
    """[addr] the not-read functions of a reading (dict with purpose / because / missing)"""
    seen = []
    for k in ('purpose', 'because', 'missing'):
        for a in names(row.get(k) or ''):
            if a not in seen:
                seen.append(a)
    return seen
