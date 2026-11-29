"""Selftest of qreadvote (S111 lane PAGEVOTE): the page vote of a read unit and the slim sheet.

    py -I tools/q/qreadvote_selftest.py

Planted call graph (units): pages a = 1..5, b = 6..8. Unit 100 is called by 1 2 3 4 6 (4 of 5 paged callers on a: strong a); 101 by 1 and 6 (split);
102 by 200 only (no page: none); 103 by 1 alone (one paged caller: split, not strong); 104 by 6 7 8 and calls 1 (strong b); 105 by 1 2 3 4 5 6 7 (5 of 7:
split); 106 calls 6 7 8 and has no caller (callees only: split, never strong). The twin (WWE_QREADVOTE_PLANT=nocallers, caller pages ignored) must FAIL the
strong cases; this file runs itself under the plant and expects a failing exit. The guard part plants an honest batch that confirms strong proposals
(qreadguard must pass it) and the same batch with the page words and the becauses stripped (it must still be refused: the guard was not loosened).
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qreadvote as V  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


EDGES = [(1, 100), (2, 100), (3, 100), (4, 100), (6, 100), (1, 101), (6, 101), (200, 102), (1, 103), (6, 104), (7, 104), (8, 104), (104, 1),
         (1, 105), (2, 105), (3, 105), (4, 105), (5, 105), (6, 105), (7, 105), (106, 6), (106, 7), (106, 8)]
BY = {u: {'a'} for u in range(1, 6)}
BY.update({u: {'b'} for u in range(6, 9)})


def run(plant=None):
    callers, callees = V.neighbours(EDGES)
    return {u: V.vote(u, callers, callees, BY, '', plant) for u in (100, 101, 102, 103, 104, 105, 106)}


def honest_batch(n=30, page='match'):
    return [{'unit_id': 7000 + i * 3, 'purpose': 'helper %d of its own kind: reads field %d and returns it' % (i, i * 7), 'confidence': 'medium',
             'because': 'proposed: %s (callers %d/%d on page): its callers %s' % (page, 3 + i, 4 + i, 'name %s' % page),
             'system': page, 'system_raw': page} for i in range(n)]


def main():
    r = run()
    check(r[100]['strength'] == 'strong' and r[100]['page'] == 'a' and r[100]['callers_on'] == 4 and r[100]['callers_paged'] == 5,
          'strong: 4 of 5 paged callers on a -> proposed a (%s)' % r[100].get('line'))
    check(r[100]['line'].startswith('proposed: a (callers 4/5 on page'), 'the strong line names the page and the caller counts: %s' % r[100]['line'])
    check(r[101]['strength'] == 'split' and r[101]['line'].startswith('proposed: none (split: '), 'split: one caller on a, one on b -> none (split: ...): %s' % r[101]['line'])
    check(r[102]['strength'] == 'none' and r[102]['line'].startswith('proposed: none (no caller'), 'none: the only caller is on no page: %s' % r[102]['line'])
    check(r[103]['strength'] == 'split', 'a single paged caller is a split, not a strong vote (MIN_PAGED_CALLERS)')
    check(r[104]['strength'] == 'strong' and r[104]['page'] == 'b' and r[104]['callees_on'] == 0 and ' callees 0/1 ' in r[104]['line'],
          'strong b; its callee on a is counted in the line, not in the decision: %s' % r[104]['line'])
    check(r[105]['strength'] == 'split' and 'a 5' in r[105]['line'] and 'b 2' in r[105]['line'], '5 of 7 paged callers on a (< 80 %%): split with the counts: %s' % r[105]['line'])
    check(r[106]['strength'] == 'split' and r[106]['page'] is None, 'callees alone never make a strong vote: %s' % r[106]['line'])
    check(V.word_match('render100_draw_record', 'a redraw of the data into the GPU') is False and V.word_match('render100_draw_record', 'the draw call of a record') is True,
          'word match: a word of the page name at a word start (draw), the render100 prefix is not a word')
    check(V.word_match('ui', 'the ui layer') and not V.word_match('ui', 'a guide to quit'), 'word match: a short word (ui) matches whole words only')
    check(V.word_match('create_superstar', 'builds a superstars list') and not V.word_match('menus', 'a matching table'), 'word match: create_superstar by "superstar"; menus not in "matching"')
    cl, ce = V.neighbours(EDGES)
    check(V.vote(100, cl, ce, BY, 'xyz', '')['word'] is False and V.vote(100, cl, ce, BY, 'the a page', '')['word'] is True, 'the strong line carries the word match of the reading (page `a` as a whole word)')
    nl = V.neighbour_line('callers', {1, 2, 6, 200}, BY)
    check(nl == 'callers 4 units: a 2 (1 2); b 1 (6); (no page) 1 (200)', 'neighbour_line groups the units by page, the no-page group last: %s' % nl)
    sheet = '# unit 5  00000000..00000010  2 funcs  1 with a name\ngame names: none\nread: x (high, m, b)\n  system: a\n82000000 16B 4i db f\n str 1: "s"\n in unit 82000010\n fld this: reads +4\n82000010 8B 2i\n out outside 1: g\ncannot see: stuff\n'
    s = V.slim_text(sheet, ['callers 1 units: a 1 (1)', 'proposed: a (callers 1/1 on page)'])
    check(s.splitlines() == ['# unit 5  00000000..00000010  2 funcs  1 with a name', 'game names: none', 'read: x (high, m, b)', '  system: a', 'callers 1 units: a 1 (1)',
                             'proposed: a (callers 1/1 on page)', '82000000 16B 4i db f', ' str 1: "s"', '82000010 8B 2i'], 'slim: header, read lines, neighbours, proposed, function lines and strings; no in / out / fld / footer: %s' % s.splitlines())
    check('proposed:' in V.with_lines(sheet, ['proposed: a']).splitlines()[4] and ' fld this: reads +4' in V.with_lines(sheet, ['proposed: a']).splitlines(), 'with_lines (--vote without --slim): the proposed line after the header, the rest kept')
    # the twin
    t = run('nocallers')
    check(t[100]['strength'] != 'strong' and t[104]['strength'] != 'strong', 'twin (caller pages ignored): the strong cases are no longer strong (%s / %s)' % (t[100]['strength'], t[104]['strength']))
    if os.environ.get('WWE_QREADVOTE_PLANT') == 'nocallers':
        check(False, 'PLANT nocallers active in this run: the strong cases above must have failed')
    # the guard: an honest batch that confirms strong proposals passes; the stripped twin is still refused
    import qreadguard
    refused, lines = qreadguard.check(honest_batch(), None)
    check(not refused, 'qreadguard passes an honest batch of 30 blocks that confirms strong `match` proposals, each quoting its own counts: %s' % lines)
    mixed = honest_batch(30) + [{'unit_id': 9000 + i, 'purpose': 'x', 'confidence': 'low', 'because': '', 'system': 'unknown', 'system_raw': 'unknown'} for i in range(10)]
    check(not qreadguard.check(mixed, None)[0], 'a mixed batch (30 confirms, 10 honest unknowns) passes')
    bad = [dict(b, because='', purpose='helper') for b in honest_batch()]
    check(qreadguard.check(bad, None)[0], 'the same batch with no because and one purpose is still refused (guard unchanged)')
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    rc = main()
    if not os.environ.get('WWE_QREADVOTE_PLANT') and '--no-twin' not in sys.argv:
        env = dict(os.environ, WWE_QREADVOTE_PLANT='nocallers')
        p = subprocess.run([sys.executable, '-I', os.path.abspath(__file__), '--no-twin'], env=env, capture_output=True, text=True)
        tw = p.returncode != 0 and 'FAIL  strong: 4 of 5' in p.stdout
        print('%s  the twin (caller pages ignored) FAILS this selftest (exit %d)' % ('ok  ' if tw else 'FAIL', p.returncode))
        if not tw:
            rc = 1
    sys.exit(rc)
