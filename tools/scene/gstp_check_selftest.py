#!/usr/bin/env python3
r"""S115 TIPGREEN3: gstp_check.py --selftest, the reader's offline proof against the WRITER's own format strings. 0 game runs, no host_rig run.

  py -I tools\scene\gstp_check.py --selftest        (or this file directly: py -I tools\scene\gstp_check_selftest.py [--root DIR])

check.py's log_readers row runs a reader's --selftest when a [tag] literal it names changes in src\. This one reads the four Log(...) format
strings gstp_check parses from src\renderer\renderer_parts\gpu_time.inc (Renderer::Impl::LogGpuWindow: the [rdr][gpu][groups] header, the
per-pass line, the per-group line, and the [rdr][gpu][passes] per-step line), renders them with C printf's conversions, and feeds the text
to gstp_check.parse and gstp_check.judge:
  clean     a capture-shaped table whose groups add up: every line parsed (1 header, 1 pass, the six MUST groups, 1 step) and judge says nothing
  twins     each must make judge FAIL: chain broken > 0, a frame whose groups did not add up, a group's ms that breaks the per-pass sum,
            the per-step table off by more than 5 %, and the header with one phrase the reader keys on renamed (the header is then not read)
A format string whose number of conversions changed, or that is no longer in the file, FAILS naming it: the reader's regexes and this
selftest's values are then updated together. Exit 0 = all pass, 1 = a failure."""
import argparse
import contextlib
import io
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import gstp_check as gc  # noqa: E402

WRITER = os.path.join('src', 'renderer', 'renderer_parts', 'gpu_time.inc')
LOG_CALL = re.compile(r'\bLog\(\s*((?:"(?:[^"\\]|\\.)*"\s*)+)')
LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')
SPEC = re.compile(r'%(%|[-+ #0]*\d*(?:\.\d+)?(?:ll|l|z|h)?[sdufx])')
# the four lines: (name, what identifies its format string, the number of conversions gstp_check's regex and the values below are written for)
LINES = (('head', lambda f: f.startswith('[rdr][gpu][groups] %s: group GPU table over'), 12),
         ('pass', lambda f: f.startswith('[rdr][gpu][groups] %s %s #%u') and 'its own stamp span' in f, 15),
         ('group', lambda f: f.startswith('[rdr][gpu][groups]   %s:'), 8),
         ('step', lambda f: f.startswith('[rdr][gpu][passes] %s %s #%u'), 14))
GROUPS = (('arena', 0.5), ('wrestler', 0.5), ('ring', 0.3), ('props', 0.3), ('screens', 0.2), ('crowd', 0.2))   # 2.0 ms, the pass's span


def formats(text):
    """{name: the format string} of the writer's Log calls gstp_check reads (adjacent literals joined)."""
    out = {}
    for m in LOG_CALL.finditer(text):
        f = ''.join(LITERAL.findall(m.group(1)))
        for name, match, _ in LINES:
            if name not in out and match(f):
                out[name] = f
    return out


def render(fmt, values):
    """C printf of fmt with values (only the conversions the writer uses: s, d / u / llu / zu, .Nf, %%)."""
    vals = list(values)

    def one(m):
        spec = m.group(1)
        if spec == '%':
            return '%'
        v = vals.pop(0)
        conv = spec[-1]
        if conv == 's':
            return str(v)
        if conv in 'du':
            return '%d' % int(v)
        prec = re.search(r'\.(\d+)', spec)
        return '%.*f' % (int(prec.group(1)) if prec else 6, float(v))
    s = SPEC.sub(one, fmt)
    if vals:
        raise ValueError('%d values left over' % len(vals))
    return s


def table(fmts, broken=0, sumbad=0, ring_ms=0.3, step_us=2000, rename=None):
    """The text a host_rig run with --gpu-group-stamps 1 logs (one colour pass, its six groups, its per-step row), as the writer formats it."""
    head = fmts['head'] if rename is None else fmts['head'].replace(rename[0], rename[1])
    lines = [render(head, ('summary', 30, 1, 12.0, 0, broken, 0, 0, 100, 100, 100.0, sumbad)),
             render(fmts['pass'], ('colour', 'pass', 0, 3, 1280, 720, 5, 'OFF', 2.0, 2.0, 30, 100.0, 100.0, 6.0, 0.0))]
    for name, ms in GROUPS:
        ms = ring_ms if name == 'ring' else ms
        lines.append(render(fmts['group'], (name, ms * 1000, ms * 1100, 30, 30, 10.0, ms, 100.0 * ms / 2.0)))
    lines.append(render(fmts['step'], ('colour', 'pass', 0, 3, 1280, 720, 5, step_us, step_us * 1.05, 30, 30, 2.0, 'OFF', 30)))
    return '\n'.join('[wwe2k14] ' + x for x in lines) + '\n'


def judged(text):
    """(parse result, gstp_check's failures) of one log text through parse + judge (its PASS / FAIL lines swallowed)."""
    del gc.FAILS[:]
    res = gc.parse(text)
    with contextlib.redirect_stdout(io.StringIO()):
        gc.judge(res, 'min run 1')
    return res, list(gc.FAILS)


def main(root=None):
    root = os.path.abspath(root or gc.ROOT)
    bad = []

    def say(ok, msg):
        print(('PASS ' if ok else 'FAIL ') + msg)
        if not ok:
            bad.append(msg)

    path = os.path.join(root, WRITER)
    try:
        text = open(path, encoding='utf-8', errors='replace').read()
    except OSError as e:
        print('FAIL gstp_check selftest: cannot read the writer %s (%s)' % (WRITER, e))
        return 1
    fmts = formats(text)
    for name, _, n in LINES:
        if name not in fmts:
            say(False, 'writer: the %s line\'s Log format string is not in %s (gstp_check\'s regexes read it)' % (name, WRITER))
            continue
        got = len([s for s in SPEC.findall(fmts[name]) if s != '%'])
        say(got == n, 'writer: the %s line has %d conversions (gstp_check and this selftest are written for %d)' % (name, got, n))
    if bad:
        print('gstp_check selftest: FAIL (%d)' % len(bad))
        return 1
    res, fails = judged(table(fmts))
    names = {g['name'] for p in res['passes'] for g in p['groups']}
    say(res['head'] is not None and len(res['passes']) == 1 and len(res['steps']) == 1 and all(n in names for n in gc.MUST),
        'clean: the writer\'s lines are read (header %s, %d pass(es), groups %s, %d step row(s))' %
        ('yes' if res['head'] else 'NO', len(res['passes']), sorted(names), len(res['steps'])))
    say(not fails, 'clean: judge passes the table (%s)' % ('; '.join(fails[:2]) or 'no failure'))
    twins = (('chain broken 2', dict(broken=2)),
             ('a frame whose groups did not add up', dict(sumbad=1)),
             ('ring 0.6 ms: the groups add up to 2.3 ms against a 2.0 ms span', dict(ring_ms=0.6)),
             ('the per-step mean 2.5 ms against the 2.0 ms span', dict(step_us=2500)),
             ('the header\'s "chain broken" renamed', dict(rename=('chain broken', 'chain lost'))))
    for what, kw in twins:
        _, fails = judged(table(fmts, **kw))
        say(bool(fails), 'twin %s: judge FAILS it (%s)' % (what, (fails[0][:110] if fails else 'it PASSED')))
    print('gstp_check selftest: %s' % ('PASS' if not bad else 'FAIL (%d)' % len(bad)))
    return 1 if bad else 0


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=gc.ROOT)
    ap.add_argument('--selftest', action='store_true', help='the same run (check.py\'s log_readers row calls every reader naming the tag with --selftest)')
    sys.exit(main(ap.parse_args().root))
