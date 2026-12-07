r"""S115 REACHGUARD: the planted twin of the reach guard of `batch_tool plan KIND --sheets DIR --expect N [--accept "WHO; WHEN; COST"]` (tools\harness\reach_guard.py).
docs\LESSONS.md "Size the reach before scaling a mapping pass": the tron gather reached 3,955 units against the plan's 300-450 and was scaled unflagged.

  py -I tools\harness\reach_guard_selftest.py       (also run by `py -I tools\harness\batch_tool.py --selftest`, through cases())

Through the real hook (batch_tool.plan, the pilot gate in its production order) on a planted gather folder of code-first sheets with `page:` lines and tier columns:
  1 a multi-batch plan with no estimate is refused (exit 2, no prompt)
  2 estimate 400, reach 3,955, before the pilot ran: the pilot prompt prints, with the reach printout (by family, inside vs pulled in, cost not measured yet)
  3 the same plan after measure GO and a passing pilot verdict: REFUSED (exit 3), batch 02 withheld; the printout carries the reach by family, the share inside the
    entries' own system, and the projected cost from the planted pilot transcript's tokens per unit
  4 a changed estimate is refused (the estimate is set once)
  5 an acceptance line missing its cost is refused
  6 the same plan with the acceptance line: every batch prints (exit 0)
  7 the reach grows past the accepted reach: held again
  8 estimate 400, reach 600 (1.5x), GO and pilot pass: every batch prints, no refusal
Every planted path lives in a temp folder; the pilot folder, the read store and the transcript root are pointed there for the run and put back after."""
import json
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'q'))
sys.path.insert(0, HERE)

HEAD = 'code-first sheet (unit %d): q\n# unit %d  1 funcs\npage: %s\ndeep read\n'


def _gather(path, lists):
    """lists: [[(unit, page, tier tag)]] -> batch_list_NN files and one sheet per unit"""
    os.makedirs(path)
    for nn, rows in enumerate(lists, 1):
        for u, page, _t in rows:
            with open(os.path.join(path, '%d.txt' % u), 'w') as f:
                f.write(HEAD % (u, u, page))
        with open(os.path.join(path, 'batch_list_%02d' % nn), 'w') as f:
            f.write(''.join('%d.txt\tunit %d\t10 B\t%s\tdepth 1\n' % (u, u, t) for u, _p, t in rows))


def _tron_lists(n_total):
    """pilot batch 01: 13 units (10 entries on page tron, 3 dispatchers on arena); batch 02: the rest (110 tron, 228 menus dispatchers, 900 arena, the remainder no page)"""
    pilot = [(u, 'tron', 'tier 1: entry, fan 3') for u in range(1, 11)] + [(u, 'arena', 'tier 1: dispatcher, fan 9') for u in range(11, 14)]
    rest, u = [], 14
    for n, page, tag in ((110, 'tron', 'tier 4: fan 0'), (228, 'menus', 'tier 1: dispatcher, fan 12'), (900, 'arena', 'tier 4: fan 1')):
        for _ in range(n):
            if len(pilot) + len(rest) >= n_total:
                break
            rest.append((u, page, tag))
            u += 1
    while len(pilot) + len(rest) < n_total:
        rest.append((u, 'none', 'tier 4: fan 0'))
        u += 1
    return [pilot, rest]


def _transcript(root, kind, folder):
    """a planted subagent transcript of the pilot reader: 13,000 work tokens (input 1,000 + output 2,000 + cache writes 10,000) on 13 units = 1,000 a unit"""
    sub = os.path.join(root, 'sess1', 'subagents')
    os.makedirs(sub)
    lines = [{'type': 'user', 'message': {'role': 'user', 'content': 'label batch_list_01 in %s as batch %s_01' % (folder, kind)}},
             {'type': 'assistant', 'message': {'id': 'm1', 'usage': {'input_tokens': 600, 'output_tokens': 1200, 'cache_creation_input_tokens': 6000, 'cache_read_input_tokens': 50000}}},
             {'type': 'assistant', 'message': {'id': 'm2', 'usage': {'input_tokens': 400, 'output_tokens': 800, 'cache_creation_input_tokens': 4000, 'cache_read_input_tokens': 90000}}}]
    with open(os.path.join(sub, 'agent-pilot.jsonl'), 'w') as f:
        f.write(''.join(json.dumps(j) + '\n' for j in lines))


def cases(expect, collect, d):
    import batch_tool
    import pilot_gate
    try:
        import reach_guard
    except ImportError as e:            # the old batch_tool: no guard at all
        reach_guard = None
        expect('reach guard: tools\\harness\\reach_guard.py exists', False, e)
    gate, pil, db, tr = (os.path.join(d, n) for n in ('rg_gate', 'rg_pil', 'rg_none.db', 'rg_transcripts'))
    saved = (pilot_gate.PILOT_DIR, batch_tool.READ_DB, getattr(reach_guard, 'TRANSCRIPTS', None))
    pilot_gate.PILOT_DIR, batch_tool.READ_DB = pil, db
    if reach_guard:
        reach_guard.TRANSCRIPTS = tr

    def run(*a, **k):
        try:
            return collect(batch_tool.plan, *a, gate_dir=gate, **k)
        except TypeError as e:          # the old plan() takes no expect / accept
            return None, 'TypeError: %s' % e

    def release(kind):                  # measure GO for the pilot batch and a passing blind audit: what releases batches 02+ without the guard
        os.makedirs(gate, exist_ok=True)
        with open(batch_tool.verdict_path(kind + '_01', gate), 'w') as f:
            f.write('GO\n')
        pilot_gate.write_verdict(kind, 10, 0, 0, pilot_dir=pil, out=lambda s: None)
    try:
        big = os.path.join(d, 'rg', 'cfA')
        _gather(big, _tron_lists(3955))
        _transcript(tr, 'reachQ', big)
        # 1
        code, text = run('reachQ', big)
        expect('reach 1: a multi-batch plan with no estimate is refused (exit 2, no prompt)', code == 2 and '--expect' in text and 'as batch' not in text, text)
        # 2
        code, text = run('reachQ', big, expect=400)
        expect('reach 2: estimate 400, reach 3955, pilot not run: the pilot prompt prints with the reach printout, batch 02 withheld',
               code == 0 and 'as batch reachQ_01' in text and 'as batch reachQ_02' not in text and 'REACH: 3955 units against the plan\'s estimate of 400' in text, text)
        # 3
        release('reachQ')
        code, text = run('reachQ', big)
        expect('reach 3: GO and a passing pilot, reach 9.9x the estimate: REFUSED (exit 3), batch 02 withheld',
               code == 3 and 'REFUSED' in text and 'as batch reachQ_01' in text and 'as batch reachQ_02' not in text, text)
        expect('reach 3: the printout gives the reach by family (tron 120, arena 903, menus 228, none 2704)',
               'none 2704' in text and 'arena 903' in text and 'menus 228' in text and 'tron 120' in text, text)
        expect('reach 3: the share inside the entries\' own system (tron: 120 = 3 %) vs pulled in through shared dispatchers (3835 = 97 %, 231 dispatcher units)',
               'inside the entries\' own system (tron): 120 units (3 %)' in text and 'pulled in through shared dispatchers: 3835 units (97 %' in text and '231 dispatcher units' in text, text)
        expect('reach 3: the projected cost = the pilot transcript\'s 13,000 work tokens / 13 units = 1,000 a unit x 3,955 = 3,955,000 tokens',
               '1,000 tokens a unit' in text and '3,955,000 tokens' in text, text)
        # 4
        code, text = run('reachQ', big, expect=4000)
        expect('reach 4: a changed estimate is refused (exit 2; set once)', code == 2 and 'set once' in text and 'as batch' not in text, text)
        # 5
        code, text = run('reachQ', big, accept='Jarrod; 2026-12-06 14:20')
        expect('reach 5: an acceptance line without its cost is refused (exit 2)', code == 2 and 'WHO; WHEN; COST' in text and 'as batch' not in text, text)
        # 6
        code, text = run('reachQ', big, accept='Jarrod; 2026-12-06 14:20; ~3.96M tokens')
        expect('reach 6: with the acceptance line every batch prints (exit 0)', code == 0 and 'as batch reachQ_02' in text and 'REFUSED' not in text
               and 'accepted by Jarrod' in text, text)
        code, text = run('reachQ', big)
        expect('reach 6: the acceptance is kept in the plan record (a later plan prints every batch)', code == 0 and 'as batch reachQ_02' in text, text)
        # 7
        with open(os.path.join(big, '9000.txt'), 'w') as f:
            f.write(HEAD % (9000, 9000, 'none'))
        with open(os.path.join(big, 'batch_list_03'), 'w') as f:
            f.write('9000.txt\tunit 9000\t10 B\ttier 4: fan 0\tdepth 4\n')
        code, text = run('reachQ', big)
        expect('reach 7: the reach grew past the accepted 3955: held again (exit 3)', code == 3 and 'REFUSED' in text and 'as batch reachQ_02' not in text, text)
        # 8
        small = os.path.join(d, 'rg', 'cfS')
        _gather(small, _tron_lists(600))
        code, text = run('reachS', small, expect=400)
        release('reachS')
        code, text = run('reachS', small)
        expect('reach 8: estimate 400, reach 600 (1.5x), GO and pilot pass: every batch prints, no refusal',
               code == 0 and 'as batch reachS_02' in text and 'REFUSED' not in text, text)
    finally:
        pilot_gate.PILOT_DIR, batch_tool.READ_DB = saved[0], saved[1]
        if reach_guard:
            reach_guard.TRANSCRIPTS = saved[2]


def main():
    ok = [True]

    def expect(name, cond, detail=''):
        print('%s  %s%s' % ('ok  ' if cond else 'FAIL', name, '' if cond else '   <- ' + str(detail)[-1500:]))
        ok[0] = ok[0] and bool(cond)

    def collect(fn, *a, **k):
        buf = []
        code = fn(*a, out=buf.append, **k)
        return code, '\n'.join(buf)
    with tempfile.TemporaryDirectory() as d:
        cases(expect, collect, d)
    print('reach_guard selftest ' + ('PASSED' if ok[0] else 'FAILED'))
    return 0 if ok[0] else 1


if __name__ == '__main__':
    sys.exit(main())
