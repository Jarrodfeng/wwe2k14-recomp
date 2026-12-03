"""The one holdout switch of the sealed pack exam (S111 EXAMHOLDOUT): leave named notes out of everything `q brief` can show from them.

`WWE_QROUTE_EXCLUDE` holds comma-separated note stems (a note's file name without its extension). When it is set, three readers drop what comes
from those notes: the route cards (qroute.Router.route), the lodged claim rows (qclaimview.all_rows: the `claims` section and the route's claims
block) and the fact chunks (qfact._run: the note's own .md and its db\\claims\\s<N>_<STEM>.json). The variable is inherited by the subprocesses
`q brief` starts, so one setting in the exam covers a whole pack. Unset or empty: every function here says "nothing excluded".

    py -I tools\\q\\qholdout.py --selftest
"""
import os
import re
import sys

ENV = 'WWE_QROUTE_EXCLUDE'
HERE = os.path.dirname(os.path.abspath(__file__))


def stem_of(note):
    """the stem qclaimview._stem gives (the same rule, kept here so qclaimview can import this module)"""
    return os.path.splitext(os.path.basename(str(note or '?').replace('\\', '/')))[0]


FILE = os.path.join(HERE, '..', '..', 'out', 'harness', 'qholdout.txt')


def file_stems(path=FILE, now=None):
    """S111 blind re-find: a live probe's own q calls cannot carry an environment variable, so a file holds the stems for a short window.
    Line 1 = expiry as unix seconds, line 2 = comma-separated stems. Expired, missing or unreadable: nothing excluded."""
    import time
    try:
        with open(path, encoding='utf-8') as fh:
            exp, val = (fh.read().splitlines() + ['', ''])[:2]
        if float(exp) > (time.time() if now is None else now):
            return {s for s in val.split(',') if s}
    except (OSError, ValueError):
        pass
    return set()


def stems():
    """the set of excluded stems of this process: the variable when it is set (even empty), else the live holdout file"""
    if ENV in os.environ:
        return {s for s in os.environ[ENV].split(',') if s}
    return file_stems()


def env_value(notes):
    """the variable's value for a list of note paths"""
    return ','.join(sorted({stem_of(n) for n in notes}))


def any_note(note_stems):
    """True when one of a card's note stems is excluded"""
    ex = stems()
    return bool(ex) and any(n in ex for n in note_stems)


def row_excluded(row):
    """a lodged claim row (its `note` field)"""
    ex = stems()
    return bool(ex) and stem_of(row.get('note')) in ex


def chunk_excluded(file, text):
    """a fact chunk: the note's own file, its lodged claim file db\\claims\\s<N>_<STEM>.json, or a claim chunk whose `note:` line names the note"""
    ex = stems()
    if not ex:
        return False
    base = stem_of(file)
    if base in ex:
        return True
    m = re.fullmatch(r's\d+_(.+)', base)
    if m and m.group(1) in ex and str(file).replace('\\', '/').split('/')[-2:-1] == ['claims']:
        return True
    for m in re.finditer(r'^note: (\S+)', str(text), re.M):
        if stem_of(m.group(1)) in ex:
            return True
    return bool(_cite_rx(frozenset(ex)).search(str(text)))


_CITE = {}


def _cite_rx(ex):
    """S112 guard rail 1: a page / db row / summary chunk that CITES an excluded note (its path, STEM.md, or the bare stem when it is
    5+ characters and so cannot be an ordinary word) is excluded too, so a hit-rate run counts only answers the new mapping produced."""
    rx = _CITE.get(ex)
    if rx is None:
        longs = sorted((s for s in ex if len(s) >= 5 and not s.isdigit()), key=len, reverse=True)
        alls = sorted(ex, key=len, reverse=True)
        parts = []
        if alls:
            parts.append(r'(?:[\\/](?:%s)(?:\.md)?(?![\w-]))|(?:(?<![\w-])(?:%s)\.md)' % ('|'.join(map(re.escape, alls)), '|'.join(map(re.escape, alls))))
        if longs:
            parts.append(r'(?<![\w-])(?:%s)(?![\w-])' % '|'.join(map(re.escape, longs)))
        # S112 22:3x: a short stem (RLV, A2, DTP) leaked: ring.md cites "RLV row 12". Short stems with a capital letter match as a whole
        # case-sensitive token too; that over-hides a little (an "A2" grid cell), which only makes a hit-rate run harder, never easier.
        shorts = sorted((s for s in ex if len(s) < 5 and re.search(r'[A-Z]', s)), key=len, reverse=True)
        if shorts:
            parts.append(r'(?<![\w-])(?:%s)(?![\w-])' % '|'.join(map(re.escape, shorts)))
        rx = re.compile('|'.join(parts) if parts else r'(?!x)x')
        _CITE[ex] = rx
    return rx


def selftest():
    fails = []
    old = os.environ.pop(ENV, None)
    try:
        import tempfile
        import time
        tf = os.path.join(tempfile.mkdtemp(prefix='qholdout_'), 'h.txt')
        with open(tf, 'w', encoding='utf-8') as fh:
            fh.write('%d\nAAA,BBB\n' % (time.time() + 60))
        if file_stems(tf) != {'AAA', 'BBB'} or file_stems(tf, now=time.time() + 120) or file_stems(tf + '.none'):
            fails.append('file_stems (live / expired / missing)')
        os.environ[ENV] = ''
        if row_excluded({'note': 'docs/research/s111/AAA.md'}) or any_note(['AAA']) or chunk_excluded('docs/research/s111/AAA.md', ''):
            fails.append('unset variable excludes something')
        os.environ[ENV] = env_value(['docs/research/s111/AAA.md', 'docs\\renderer\\BBB.md'])
        if os.environ[ENV] != 'AAA,BBB':
            fails.append('env_value %r' % os.environ[ENV])
        if not (row_excluded({'note': 'docs/research/s111/AAA.md'}) and not row_excluded({'note': 'docs/research/s111/CCC.md'})):
            fails.append('row_excluded')
        if not (any_note(['x', 'BBB']) and not any_note(['x'])):
            fails.append('any_note')
        if not (chunk_excluded('docs/research/s111/AAA.md', '') and chunk_excluded('db/claims/s111_BBB.json', '')
                and chunk_excluded('db/other.json', '0x1 [x] c\nnote: docs/renderer/AAA.md (t)') and not chunk_excluded('db/claims/s111_CCC.json', 'note: docs/x/CCC.md')
                and not chunk_excluded('db/x/s111_BBB.json', '')):
            fails.append('chunk_excluded')
        os.environ[ENV] = 'FIXSTORY,S-2'
        if not (chunk_excluded('docs/systems/x.md', 'the gate (FIXSTORY, review)') and chunk_excluded('docs/systems/x.md', 'see s101/S-2.md')
                and chunk_excluded('docs/systems/x.md', 'an S-2 row') and not chunk_excluded('docs/systems/x.md', 'FIXSTORY2 says')
                and not chunk_excluded('docs/systems/x.md', 'an s-2 row')):
            fails.append('citation of an excluded note (S112)')
    finally:
        os.environ.pop(ENV, None)
        if old is not None:
            os.environ[ENV] = old
    print('qholdout selftest: %s' % ('PASS' if not fails else 'FAIL ' + '; '.join(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(selftest() if '--selftest' in sys.argv else 2)
