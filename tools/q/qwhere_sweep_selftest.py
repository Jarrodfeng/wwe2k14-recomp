"""qwhere_sweep_selftest: every q verb takes `--where`, and every argparse row cap (`limit`, `*_limit`) is lifted under it, so the filter runs BEFORE the cut
(S111 QMISS6, the sweep behind QWHERE). 0 game runs. Not seen here (review): a verb that parses its own arguments (`noparse`: q read curiosities --limit 40,
q sort --limit 50 still cut first), cuts with no option (a per-file or a constant cap; q ours lifts its per-file cuts itself under --where), and the parts of
q look (each its own q.py process, at its default limits).

Each verb is run in its own process (a verb that hangs costs 40 s, not the sweep) through the production seam, qwhere.run: `q VERB --where ZZ_NOPE`.
The probe sits on argparse's parse_known_args (inside the seam's own wrapper), so it sees what the verb's parser really receives and what it
returns, then stops the verb before it works:
  refused     the parser rejected the call because of --where / an unrecognised argument         -> FAIL
  cut-first   the parser kept a `limit` below 1<<30 (the verb would cut its list, THEN the filter sees the rest)  -> FAIL
  lifted      the parser has a `limit` and --where lifted it (the filter is the cut)             -> ok
  no-limit    a parser without a limit                                                           -> ok
  cost-limit  a `limit` that is work done (functions read), not rows shown: left alone (qwhere.COST_LIMITS) -> ok
  noparse     the verb never reached argparse (hand-written arguments); --where was stripped by the seam -> ok
  unverifiable the parser needs a typed positional the probe cannot invent                       -> listed, ok
A required positional is given a dummy (0x82000000) so a missing target is not mistaken for a refusal.
PLANTED TWIN: `vcall` run with qwhere.LIFT_OFF (the old order: the verb's own default cut first) must come out cut-first, or the sweep cannot see the fault.
Exit 1 = a check failed."""
import argparse
import contextlib
import io
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
SKIP = ('multi', 'missed', 'note')       # multi runs other verbs; missed / note write a log line
BIG = 1 << 30
fails = []


def check(what, ok, detail=''):
    print('%s %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else '  ' + str(detail)[:400]))
    if not ok:
        fails.append(what)


class _Stop(Exception):
    pass


def probe_one(verb, lift=True):
    import qwhere
    import q as qmod
    qwhere.LIFT_OFF[0] = not lift
    seen = []
    err = io.StringIO()

    def probe_main(args):
        inner = argparse.ArgumentParser.parse_known_args      # the seam's lifting wrapper (qwhere.run installed it just before this call)

        def rec(self, a=None, ns=None):
            try:
                with contextlib.redirect_stderr(err):
                    r = inner(self, a, ns)
            except SystemExit:
                msg = err.getvalue()
                if '--where' in msg or 'unrecognized' in msg:
                    seen.append(('refused', self.prog, msg.strip().split('\n')[-1]))
                    raise _Stop()
                dummies = ['0x82000000' for x in self._actions if not x.option_strings and x.nargs not in ('?', '*') and x.dest != 'help'
                           and not isinstance(x, argparse._SubParsersAction)]
                try:
                    with contextlib.redirect_stderr(io.StringIO()):
                        r = inner(self, list(a if a is not None else sys.argv[1:]) + dummies, ns)
                except SystemExit:
                    seen.append(('unverifiable', self.prog, ''))
                    raise _Stop()
            caps = {k: v for k, v in vars(r[0]).items() if (k == 'limit' or k.endswith('_limit')) and isinstance(v, int) and not isinstance(v, bool)}
            if not caps:
                seen.append(('no-limit', self.prog, ''))
            elif self.prog in qwhere.COST_LIMITS:
                seen.append(('cost-limit', self.prog, caps))
            else:
                cut = {k: v for k, v in caps.items() if v < BIG}
                seen.append(('cut-first', self.prog, cut) if cut else ('lifted', self.prog, caps))
            raise _Stop()
        argparse.ArgumentParser.parse_known_args = rec
        try:
            return qmod.main(args)
        finally:
            argparse.ArgumentParser.parse_known_args = inner
    out = io.StringIO()
    try:
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()):
            qwhere.run([verb, '--where', 'ZZ_NOPE'], probe_main)
    except _Stop:
        pass
    except SystemExit:
        pass
    except BaseException as e:      # noqa: BLE001 - a verb that cannot start without its arguments is `noparse`
        return ('noparse', verb, type(e).__name__)
    return seen[0] if seen else ('noparse', verb, '')


def one_main(argv):
    verb = argv[0]
    st = probe_one(verb, lift='--no-lift' not in argv)
    print('RESULT ' + json.dumps(list(st)))
    return 0


def sweep_one(verb, no_lift=False):
    cmd = [sys.executable, '-I', os.path.abspath(__file__), '--one', verb] + (['--no-lift'] if no_lift else [])
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=40, stdin=subprocess.DEVNULL)
    except subprocess.TimeoutExpired:
        return ('noparse', verb, 'timeout 40 s')
    for ln in r.stdout.split('\n'):
        if ln.startswith('RESULT '):
            return tuple(json.loads(ln[7:]))
    return ('noparse', verb, 'no result: ' + (r.stderr.strip().split('\n') or [''])[-1][:100])


def main():
    import q as qmod
    verbs = [v for v in qmod.VERBS if v not in SKIP]
    tally = {}
    for v in verbs:
        st = sweep_one(v)
        tally.setdefault(st[0], []).append(v)
        if st[0] in ('refused', 'cut-first'):
            check('%s: --where %s' % (v, st[0]), False, st)
    check('no verb refuses --where or cuts before the filter (%d verbs swept)' % len(verbs), not tally.get('refused') and not tally.get('cut-first'), tally)
    print('sweep: ' + '; '.join('%s %d' % (k, len(x)) for k, x in sorted(tally.items())))
    print('  lifted: ' + ' '.join(tally.get('lifted', [])))
    print('  noparse: ' + ' '.join(tally.get('noparse', [])))
    check('the sweep reaches the argparse verbs it should (vcall, struct, field, find, nodes are not noparse)',
          all(v not in tally.get('noparse', []) for v in ('vcall', 'struct', 'field', 'find', 'nodes')), tally.get('noparse'))
    check('struct accepts --where', 'struct' not in tally.get('refused', []) and 'struct' not in tally.get('cut-first', []))
    check('obj (--claims-limit / --pages-limit besides --limit) is lifted, not noparse', 'obj' in tally.get('lifted', []), tally)
    twin = sweep_one('vcall', no_lift=True)
    check('PLANTED TWIN: vcall with the old order (the verb cuts first) is seen as cut-first', twin[0] == 'cut-first', twin)
    now = sweep_one('vcall')
    check('vcall with the seam as built is lifted', now[0] == 'lifted', now)
    print('qwhere sweep selftest: %d problems' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    if sys.argv[1:2] == ['--one']:
        sys.exit(one_main(sys.argv[2:]))
    sys.exit(main())
