"""qtotals (S111 SILENTCUT): the one wording of a cut list's closing line, and the one test that tells a cut from a whole answer.

The q contract: a list that prints fewer rows than it has says so, with the total and the exact call for the rest:

    shown K of N; the rest: q addr 0x839294BC --limit 854

cut_line() builds that line from the question's argv (the words after `q`; --limit replaced by N). The selftest (tools\\q\\qtotals_selftest.py) uses
says_total() on the output of a verb run with a tiny limit: a verb whose output is shorter than its full answer and holds no such line cuts silently.
Pure text, no index."""
import re

# a closing / total line: `shown K of N`, `N more`, `showing K of N`, `of N`, `N total`, `truncated N`
TOTAL_RE = re.compile(r'\bshow(?:n|ing)\s+[\d,]+\s+of\s+[\d,]+\b|\b[\d,]+\s+more\b|\b[\d,]+\s+total\b|\btruncated\b.*\d|\bof\s+[\d,]+\s+(?:rows|lines|sites|hits|matches|files|functions)\b', re.I)


def with_limit(argv, n):
    """argv without any --limit, then --limit N"""
    out, skip = [], False
    for a in argv:
        if skip:
            skip = False
            continue
        if a == '--limit':
            skip = True
            continue
        if a.startswith('--limit='):
            continue
        out.append(a)
    return out + ['--limit', str(n)]


def _q(a):
    return '"%s"' % a if re.search(r'\s', a) else a


def cut_line(k, n, argv, rest=0):
    """`shown K of N; the rest: q ARGV --limit M` (argv = the words after `q`). M = max(N, rest): an answer with several lists under one --limit passes
    its biggest list as `rest`, so the call for the rest of one list does not cut another (review: q db's evidence said --limit 4 under 18 claims)."""
    return 'shown %d of %d; the rest: q %s' % (k, n, ' '.join(_q(a) for a in with_limit(list(argv or []), max(n, rest))))


def says_total(text):
    return any(TOTAL_RE.search(ln) for ln in text.split('\n'))
