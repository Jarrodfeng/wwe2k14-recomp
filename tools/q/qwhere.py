"""q --where REGEX [--context N] on ANY verb (S111 QWHERE): keep only the output lines that match, with N lines around each.

  q decomp sub_X --where "stw.*1056"          the matching instruction lines only
  q multi "decomp sub_X --where stw.*1056" "field 268 --writes --where sub_8283"      works per question inside multi
  q field 268 --writes --where sub_8283 --context 1

Why it exists: the habit hook refuses `q ... | head` / `| tail`, so probes saved a whole decomp / a 4943-access field list to a scratch file and grepped it
(the same cut, two extra calls and a re-read). The filter runs INSIDE the call, once, whatever the verb.

Kept whatever the REGEX says (the verb's header and totals): the first line; a line starting `== ` / `-- ` / `... ` / `q: ` / `WARNING`; a line at column 0
that reads like a total (`322 accesses in 266 functions`, `showing 6 of 126`, `truncated`, `N more`; a numbered source listing line `357<TAB>files = ...`
never is). The last line is always

  where: shown K of M lines (REGEX); the rest: <the same call without --where>

--json: the one JSON document keeps every non-list key (the totals); each list of rows is filtered to the rows whose JSON text matches; a `where` key says
shown K of M rows. stderr passes through untouched. A verb that prints through a subprocess straight to the terminal is not filtered (none does).

Where it hooks: q.main() calls run() first, ONE seam that every verb and every `q multi` question passes (decomp / asm / field are hand-written in q.py, so the
verb loader qverbs.dispatch alone does not see them). Pure text, no index: the unit is tools\\q\\qwhere_selftest.py.
"""
import contextlib
import io
import json
import re
import sys

# S111 QMISS6: `(+44 more)` at the end of a data row (field --values) is that row's own tail, not a total: a count not preceded by `+` / a digit
# review: a column-0 note that STARTS `(+N more` is a cut note (q text ID: `(+3 more tables of lang 1 hold this id: --all)`), not a row tail
TOTAL_RE = re.compile(r'^(?=\S).*(?:(?<![+\d])\b\d[\d,]*\s+(?:more|total|accesses|functions|callers|lines|rows|hits|sites|matches|files)\b|\b(?:total|showing|truncated)\b)'
                      r'|^\(\+\d[\d,]*\s+more\b', re.I)
HEAD_RE = re.compile(r'^(?:== |-- |\.\.\. |q: |WARNING)')
# review: a numbered source listing line (ours body `357<TAB>files = load(sdk)`, q show `131      lines = ...`) is data: its code may start with
# files / lines / total, which TOTAL_RE read as a count. A total puts ONE space after its count (`322 accesses in 266 functions`).
LISTING_RE = re.compile(r'^\d+(?:\t| {2,})')

_ACTIVE = [False]
LIFT_OFF = [False]       # the selftest's planted twin: the old order (the verb's own default cut runs first, the filter sees the cut list)
COST_LIMITS = ('q consumers',)      # a --limit that is work done (functions read), not rows shown: --where does not lift it
LIFT_DEST = re.compile(r'(?:^|_)limit$')     # the row caps: `limit`, and `claims_limit` / `pages_limit` (q obj); top_limit (q.py, default None) is never an int unless typed
CALLEE_BUDGET = 5.0      # seconds of callee decomps per decomp --where (the 8 largest functions decompile in 5-11 s each, measured S111 review)


def _typed(opts, user_argv):
    """True when the caller typed one of the option strings, `--opt V`, `--opt=V` or an argparse abbreviation (`--lim 5`)."""
    for a in user_argv:
        k = a.split('=', 1)[0]
        if len(k) > 2 and k.startswith('--') and any(o == k or (o.startswith('--') and o.startswith(k)) for o in opts):
            return True
    return False


def _lift_limits(user_argv):
    """S111 QMISS6: under --where the filter is the cut. Every argparse verb that has a row cap (`limit`, `*_limit`) the caller did not type gets it lifted
    (q vcall 0x34 --where X showed 60 sites, THEN filtered them). One seam instead of a rule in each verb: argparse's parse_known_args is wrapped for the call.
    Review: each cap is checked on its own option strings (`--claims-limit 3` keeps that one, lifts `limit`); an abbreviation the caller typed (`--lim 5`) counts.
    -> the original parse_known_args (the caller restores it)."""
    import argparse
    orig = argparse.ArgumentParser.parse_known_args

    def lifted(self, args=None, namespace=None):
        ns, rest = orig(self, args, namespace)
        if LIFT_OFF[0] or self.prog in COST_LIMITS:
            return ns, rest
        caps = {'limit': ['--limit']}
        for act in self._actions:
            if LIFT_DEST.search(act.dest) and act.option_strings:
                caps.setdefault(act.dest, []).extend(act.option_strings)
        for dest, opts in caps.items():
            v = getattr(ns, dest, None)
            if isinstance(v, int) and not isinstance(v, bool) and not _typed(opts, user_argv):
                setattr(ns, dest, 1 << 30)
        return ns, rest
    argparse.ArgumentParser.parse_known_args = lifted
    return orig


def active():
    """True while a --where call runs: a verb that cuts long output by default (asm) prints it whole then, the filter is the cut."""
    return _ACTIVE[0]


class WhereError(ValueError):
    pass


def split_args(argv):
    """-> (argv without --where / --context, regex, context) or (argv, None, 0). `--where=R` and `--where R` both."""
    out, rx, ctx, i = [], None, 0, 0
    if not argv or argv[0] == 'multi' or not any(a == '--where' or a.startswith('--where=') for a in argv):
        return list(argv), None, 0
    while i < len(argv):
        a = argv[i]
        if a == '--where' or a == '--context':
            if i + 1 >= len(argv):
                raise WhereError(f'{a} needs a value')
            if a == '--where':
                rx = argv[i + 1]
            else:
                try:
                    ctx = int(argv[i + 1])
                except ValueError:
                    raise WhereError(f'--context wants a number, got {argv[i + 1]!r}')
            i += 2
        elif a.startswith('--where=') or a.startswith('--context='):
            k, v = a.split('=', 1)
            if k == '--where':
                rx = v
            else:
                try:
                    ctx = int(v)
                except ValueError:
                    raise WhereError(f'--context wants a number, got {v!r}')
            i += 1
        else:
            out.append(a)
            i += 1
    return out, rx, max(0, ctx)


def quote_word(w):
    """One argv word as it must be typed to come back as one word (q multi's shlex and a shell both read it): a word with a space or a quote is wrapped.
    S111 QFIX5: the rest-call line printed `q ours text a b` for the word `a b`, a different question when pasted."""
    if w and not any(c.isspace() or c in '\'"' for c in w):
        return w
    return f'"{w}"' if '"' not in w else f"'{w}'"


def _is_keep(i, ln):
    return i == 0 or bool(HEAD_RE.match(ln)) or (bool(TOTAL_RE.match(ln)) and not LISTING_RE.match(ln))


def _indent(ln):
    return len(ln) - len(ln.lstrip(' '))


def _structure(lines, i, keep):
    """S111 QMISS6: the structure a hit sits in (decomp): every enclosing line of smaller indent (the `if (...) {` and `@block` headers up to the top), and for a hit
    that names `ret#N` the call line `call#N` / `vcall#N` that makes the value."""
    d, j = _indent(lines[i]), i
    while d > 0 and j > 0:
        j -= 1
        if lines[j].strip() and _indent(lines[j]) < d:
            keep.add(j)
            d = _indent(lines[j])
    for n in re.findall(r'\bret#(\w+)', lines[i]):
        for k, ln in enumerate(lines):
            if re.search(r'\bv?call#%s\b' % re.escape(n), ln):
                keep.add(k)
                break


def filter_text(text, rx, ctx, rest_call, structure=False):
    """The filtered text (ends with the where: line). structure=True (decomp): a hit also keeps its enclosing branch / block lines and its call line."""
    pat = re.compile(rx)
    lines = text.split('\n')
    if lines and lines[-1] == '':
        lines.pop()
    keep = set()
    for i, ln in enumerate(lines):
        if _is_keep(i, ln):
            keep.add(i)
        if pat.search(ln):
            keep.update(range(max(0, i - ctx), min(len(lines), i + ctx + 1)))
            if structure:
                _structure(lines, i, keep)
    out = [lines[i] for i in sorted(keep)]
    out.append(f'where: shown {len(keep)} of {len(lines)} lines ({rx}); the rest: {rest_call}')
    return '\n'.join(out) + '\n'


def callee_hits(text, rx, args, qmain, cap=8, budget=CALLEE_BUDGET, clock=None):
    """S111 QMISS6 (decomp): when the function itself has few hits the rule may live in a callee. The `calls:` line names them; each callee's own decomp is
    read (same arguments) and counted. -> a line to print, or ''.
    Review: the reads stop once `budget` seconds are spent (checked before each callee; one large callee decompiles in up to ~11 s, so the worst call is about
    budget + 11 s instead of 8 x 11 s); the callees left unread are named."""
    import time
    clock = clock or time.monotonic
    t0 = clock()
    pat = re.compile(rx)
    own = sum(1 for ln in text.split('\n')[1:] if pat.search(ln) and not ln.startswith(('calls:', ';')))
    m = re.search(r'^calls:\s+(.*)$', text, re.M)
    if own > 2 or not m:
        return ''
    me = args[1] if len(args) > 1 else ''
    subs = []
    for s in re.findall(r'\bsub_[0-9A-Fa-f]{8}\b', m.group(1)):
        if s not in subs and s != me:
            subs.append(s)
    found, unread = [], []
    for s in subs[:cap]:
        if clock() - t0 > budget:
            unread.append(s)
            continue
        b = _Buf()
        try:
            with contextlib.redirect_stdout(b), contextlib.redirect_stderr(io.StringIO()):
                qmain(['decomp', s] + [a for a in args[2:]])
        except (SystemExit, Exception):      # noqa: BLE001 - a callee that cannot be read is simply not listed
            continue
        n = sum(1 for ln in b.getvalue().split('\n')[1:] if pat.search(ln) and not ln.startswith(('calls:', ';')))
        if n:
            found.append(f'{s} ({n} lines)')
    left = (f'; not read ({budget:g} s budget): ' + ', '.join(unread)) if unread else ''
    if not found and not left:
        return ''
    return (f'where: only {own} hit(s) in this function; the callees whose own decomp matches ({rx}): ' + (', '.join(found) or 'none of those read')
            + left + f'; each: q decomp SUB --where {quote_word(rx)}')


def _walk(o, pat, tot):
    """Filter every list of rows in a JSON value; tot = [shown, total]."""
    if isinstance(o, dict):
        return {k: _walk(v, pat, tot) for k, v in o.items()}
    if isinstance(o, list) and o and all(isinstance(x, (dict, list, str)) for x in o):
        kept = [x for x in o if pat.search(json.dumps(x, ensure_ascii=False))]
        tot[0] += len(kept)
        tot[1] += len(o)
        return kept
    return o


def filter_json(text, rx, rest_call):
    pat = re.compile(rx)
    try:
        doc = json.loads(text)
    except ValueError:
        return None
    tot = [0, 0]
    doc2 = _walk(doc, pat, tot)
    note = {'shown': tot[0], 'of': tot[1], 'regex': rx, 'rest': rest_call}
    if isinstance(doc2, dict):
        doc2['where'] = note
    else:
        print(f'where: shown {tot[0]} of {tot[1]} rows ({rx}); the rest: {rest_call}', file=sys.stderr)
    return json.dumps(doc2, indent=1, ensure_ascii=False) + '\n'


class _Buf(io.StringIO):
    def reconfigure(self, **kw):      # q.py's own sys.stdout.reconfigure(errors='replace') calls
        pass


def run(argv, qmain):
    """None when argv has no --where (the caller goes on); else the exit code of qmain(argv without --where) with its stdout filtered."""
    try:
        args, rx, ctx = split_args(argv)
    except WhereError as e:
        print(f'q: {e}', file=sys.stderr)
        return 2
    if rx is None:
        return None
    try:
        re.compile(rx)
    except re.error as e:
        print(f'q: --where {rx!r} is not a regular expression: {e}', file=sys.stderr)
        return 2
    rest_call = 'q ' + ' '.join(quote_word(x) for x in args)
    buf = _Buf()
    _ACTIVE[0] = True
    orig = _lift_limits(args)
    try:
        with contextlib.redirect_stdout(buf):
            rc = qmain(args)
    finally:
        _ACTIVE[0] = False
        if orig is not None:
            import argparse
            argparse.ArgumentParser.parse_known_args = orig
    text = buf.getvalue()
    res = filter_json(text, rx, rest_call) if '--json' in args and text.lstrip().startswith(('{', '[')) else None
    is_decomp = args[:1] == ['decomp'] and '--json' not in args
    if res is None:
        res = filter_text(text, rx, ctx, rest_call, structure=is_decomp)
        if is_decomp and rc in (0, None):
            extra = callee_hits(text, rx, args, qmain)
            if extra:
                res += extra + '\n'
    try:
        sys.stdout.write(res)
    except BrokenPipeError:
        return 0
    return 0 if rc is None else rc
