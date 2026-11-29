r"""qpagesize (S111 lane PAGESIZE): the size a stored system page may have, and how a long page enters the route index.

A system page is a plain-language explanation of a few paragraphs (.claude\agents\system-writer.md), not a fold of every claim. EXAMDROP found pages of
96-370 KB; the cause was not the model's paragraphs (4-5 paragraphs, 4-12 KB) but the two MECHANICAL blocks `q read page-build --apply` appended to the
explain text on every run: `Corrected since the last page:` (every contradicts-page item since the page, one line each: 43 KB on engine) and `Members:`
(every member unit with its purpose, 2379 lines on engine). Each block is one blank-line-free "paragraph", so q route made it ONE giant card.

The format (the limits below are the format; qreadnew --apply enforces them):
  prose      at most MAX_PARAS paragraphs and MAX_PROSE_BYTES bytes: over it, --apply refuses with "condense: page over the limit" and stores nothing
  Corrected  at most MAX_CORR lines of MAX_LINE characters, the rest one line "(+N more: q read system NAME --writer)"
  Members    at most MAX_MEM lines (the units with most [C] claims), the rest one line "(+N more units: q read members NAME)"
  route card a page-prose card is at most CARD_MAX characters (long paragraphs split at sentence ends; every part keeps its own `unit N` citations, so
             the units that vote are the same); the mechanical blocks are not cards (their units are already the page's members).
"""
import re

MAX_PARAS = 8
MAX_PROSE_BYTES = 14000
MAX_CORR = 8
MAX_LINE = 240
MAX_MEM = 12
CARD_MAX = 1200
CORR_HEAD = 'Corrected since the last page:'
MEM_HEAD = 'Members:'
OPEN_HEAD = 'Next to read or observe:'


class OverLimit(Exception):
    """the prose of an assembled page is over the format's limit (message starts "condense: page over the limit")"""


def over_limit(paras):
    """-> an error text when the prose paragraphs are over the format's limit, else ''"""
    n, b = len(paras), sum(len(p.encode('utf-8')) for p in paras) + 2 * max(len(paras) - 1, 0)
    if n > MAX_PARAS or b > MAX_PROSE_BYTES:
        return ('condense: page over the limit (%d paragraphs, %d bytes; the format allows %d paragraphs and %d bytes). Rewrite the marked paragraphs '
                'shorter and DROP / merge paragraphs instead of adding NEW: ones' % (n, b, MAX_PARAS, MAX_PROSE_BYTES))
    return ''


def _cut(s, n=MAX_LINE):
    s = ' '.join(s.split())
    return s if len(s) <= n else s[:n - 3] + '...'


def capped_corrected(lines, name):
    """the Corrected lines cut to MAX_CORR lines of MAX_LINE characters, the rest counted"""
    out = [_cut(x) for x in lines[:MAX_CORR]]
    if len(lines) > MAX_CORR:
        out.append('(+%d more: q read system %s --writer)' % (len(lines) - MAX_CORR, name))
    return out


def capped_members(rows, name):
    """rows: [(unit, line text, c_count)] in page order -> at most MAX_MEM lines (most [C] claims first, then page order), the rest counted"""
    top = sorted(range(len(rows)), key=lambda i: (-rows[i][2], i))[:MAX_MEM]
    out = [_cut(rows[i][1]) for i in sorted(top)]
    if len(rows) > MAX_MEM:
        out.append('(+%d more units: q read members %s)' % (len(rows) - MAX_MEM, name))
    return out


def prose_of(explain):
    """the explain text without the mechanical blocks (Corrected / Members run on to the open list or the end)"""
    out, skip = [], False
    for ln in (explain or '').split('\n'):
        if ln.startswith(CORR_HEAD) or ln.startswith(MEM_HEAD):
            skip = True
        elif ln.startswith(OPEN_HEAD):
            skip = False
        if not skip:
            out.append(ln)
    return '\n'.join(out)


def split_card(par, cap=CARD_MAX):
    """a paragraph as one or more texts of at most `cap` characters, cut at sentence ends (a single sentence over the cap is cut at a space)"""
    par = par.strip()
    if len(par) <= cap:
        return [par]
    parts, cur = [], ''
    for s in re.split(r'(?<=[.!?])\s+|\n(?=- )', par):
        while len(s) > cap:
            k = s.rfind(' ', 0, cap)
            k = k if k > 0 else cap
            if cur:
                parts.append(cur)
                cur = ''
            parts.append(s[:k])
            s = s[k:].strip()
        if cur and len(cur) + 1 + len(s) > cap:
            parts.append(cur)
            cur = ''
        cur = (cur + ' ' + s).strip()
    if cur:
        parts.append(cur)
    return parts


def page_cards(explain, cap=CARD_MAX):
    """the route-index texts of one stored page: its prose paragraphs (40+ characters), each split to at most `cap` characters"""
    out = []
    for par in re.split(r'\n\s*\n', prose_of(explain)):
        par = par.strip()
        if len(par) < 40:
            continue
        out.extend(p for p in split_card(par, cap) if len(p) >= 40)
    return out
