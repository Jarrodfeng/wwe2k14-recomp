r"""S111 PAGEFLOW selftest: tools\menus\pageflow.py.

    py -I tools\menus\pageflow_selftest.py

1. A small synthetic layout (Environment-like page 0 with parent -1, Observer-like page 1 with parent root 2, root 2 with +152 = 1,
   default masks A accept / B back, no command records): B on page 0 goes to page 1 through the return link, B on page 1
   leaves to root 2 through its parent. Planted twins, each must change the answer: page 1's parent changed to page 0; page 0's
   parent changed from -1 to 2; page 0's record +112 = 0 (the leave check gives 0: the back stops before its link); a kind 3
   parent (the target is the grandparent); LB on page 0 (in no mask: no page change); the Environment gate with +1684 = 0.
2. The doc comparison: the real menu_ui.md table agrees with every slot the tracer cites; a planted table with a wrong page slot
   gives [doc MISMATCH]; a renamed section 6 gives MISMATCH for every slot.
3. The player's own MnUIHD.pac (skipped when absent), MC_SEQ Q2: B on p2/0 pages 0 / 1 / 2 is not a layout back (masks RB / LB):
   command records 2 -> 3 hand CB_InputCancel to frame slot 32, the frame issues the back, the return link goes to the
   Observer page 3 (frame slot 5 -> sub_82B19660), the close is +828 -> page+48; LB on Environment is refused by the gate
   (+1684 cleared at the enter); B with a change and a NO stays; the Observer B -> root page 4, +152 replays the saved
   return. MatchUp chain of menus.md section 7 mode 2 (p3/0 MatchUp: B -> root 11 with result word 0; A on Simulate / Play).
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import pageflow  # noqa: E402
import uipr  # noqa: E402

FAILS = []


def ok(cond, what):
    print('%s  %s' % ('PASS' if cond else 'FAIL', what))
    if not cond:
        FAILS.append(what)


def page(i, name, node, parent, root=0, kind=0, items=(), rec152=0, rec112=1):
    return {'index': i, 'name': name, 'node': node, 'parent_page': parent, 'parent_item': 0, 'root': root, 'kind': kind,
            'rec112': rec112, 'rec116': -1, 'link_152': rec152, 'link_layout': -1, 'link_page': -1, 'link_flag': 0,
            'items': [{'index': k, 'name': n, 'target_page': t, 'hidden': 0} for k, (n, t) in enumerate(items)]}


def synth(obs_parent=2, env_parent=-1, env112=1, root_kind=0):
    return pageflow.Flow([
        page(0, 'MatchCreator_Environment', 0, env_parent, items=[('x', 0)], rec112=env112),
        page(1, 'MatchCreator_Observer', 1, obs_parent, items=[('Normal', 0)]),
        page(2, None, 2, -1, root=1, rec152=1, kind=root_kind),
        page(3, 'Tab', 3, 2, kind=3),
        page(4, 'UnderTab', 4, 3, items=[('y', 0)])])


def text(res):
    return '\n'.join(s['text'] for s in res['steps'])


def synthetic(table):
    r = pageflow.trace(synth(), 0, ['B'], assume={'s1684': 1}, table=table)
    ok(r['path'] == [0, 1], 'synthetic: B on page 0 (+1684 = 1) goes to page 1 (the return link) %s' % r['path'])
    ok('return link set' in text(r) and 'target page 1 item 0' in text(r), 'synthetic: the link (node 1, item 0) is printed')
    ok(r['mark'] == 'L', 'synthetic: a link from the assumed entry leaves the answer at [L] (%s)' % r['mark'])
    t1 = pageflow.trace(synth(obs_parent=0), 1, ['B'], table=table)
    r1 = pageflow.trace(synth(), 1, ['B'], table=table)
    ok(r1['path'][-1] == 'root page 2 (the layout leaves)', 'synthetic: B on page 1 leaves to root page 2')
    ok(r1['mark'] == 'C', 'synthetic: the parent rule with no assumption is [C] (%s)' % r1['mark'])
    ok(t1['path'] != r1['path'], 'planted twin: a wrong Observer parent link changes the answer (%s vs %s)' % (t1['path'], r1['path']))
    t2 = pageflow.trace(synth(env_parent=2), 0, ['B'], assume={'s1684': 1}, table=table)
    ok(t2['path'] != r['path'], 'planted twin: page 0 with parent 2 (no return link) changes the path (%s)' % t2['path'])
    t3 = pageflow.trace(synth(env112=0), 0, ['B'], assume={'s1684': 1}, table=table)
    ok(t3['path'] == [0, 0] and 'leave check sub_82B49028 = 0' in text(t3),
       'planted twin: record +112 = 0 with parent -1: the leave check gives 0 and the back stops before the return link (%s)' % t3['path'])
    t4 = pageflow.trace(synth(), 4, ['B'], table=table)
    ok(t4['path'][-1] == 'root page 2 (the layout leaves)' and 'parent page 3 has kind 3' in text(t4),
       'planted twin: under a kind 3 parent the back targets the grandparent (%s)' % t4['path'])
    t5 = pageflow.trace(synth(), 0, ['LB'], assume={'s1684': 1}, table=table)
    ok(t5['path'] == [0, 0] and 'in no mask' in text(t5), 'planted twin: LB on page 0 (in no mask) changes nothing (%s)' % t5['path'])
    rr = pageflow.trace(synth(), 0, ['B'], table=table)
    ok(rr['path'] == [0, 0] and 'REFUSED' in text(rr), 'synthetic: +1684 = 0 (cleared at the enter) refuses the layout back')
    ra = pageflow.trace(synth(), 1, ['A'], table=table)
    ok(ra['path'][-1] == 0 and '(node 1, item 0)' in text(ra), 'synthetic: A on the Observer item enters page 0 with layout +152 / +156 = (1, 0)')


def doc_cases(table):
    for f in sorted(pageflow.SLOTS):
        ok(pageflow.doc_check(f, table).startswith('[doc ok'), 'doc table agrees with the tracer for frame slot %d' % f)
    bad = dict(table)
    bad[13] = (17,) + tuple(table[13][1:])
    ok('MISMATCH' in pageflow.doc_check(13, bad), 'planted twin: a doc table with page slot 17 for frame slot 13 is a MISMATCH')
    ok('MISMATCH' in pageflow.doc_check(5, {k: v for k, v in table.items() if k != 5}), 'planted twin: a missing row is a MISMATCH')
    doc = open(pageflow.DOC, encoding='utf-8').read()
    moved = pageflow.doc_table(doc.replace('## 6.', '## 6b.'))
    ok(all('MISMATCH' in pageflow.doc_check(f, moved) for f in pageflow.SLOTS),
       'planted twin: a renamed section 6 makes every slot a MISMATCH (not a silent pass)')


def real(table):
    try:
        path = os.path.join(uipr.pac.GAME, 'pac', 'menu/MnUIHD.pac')
        leaves = dict(uipr.leaves_of_pac(path))
    except Exception as e:  # no game files here
        print('SKIP  the player\'s MnUIHD.pac is not readable (%s)' % type(e).__name__)
        return
    flow = pageflow.adapt(uipr.Layout(leaves['p2/0']))
    for pg in (0, 1, 2):
        r = pageflow.trace(flow, pg, ['B'], table=table)
        t = text(r)
        ok(r['path'] == [pg, 3] and 'event CB_InputCancel' in t and 'in no mask' in t and 'issued by the frame' in t
           and 'target page 3 item 0' in t and 'frame slot 5 (enter): sub_82B19820 -> sub_82B19660' in t
           and 'MISMATCH' not in t, 'MnUIHD p2/0: B on page %d (%s) -> CB_InputCancel -> frame back -> Observer page 3 %s' % (
               pg, flow.pages[pg]['name'], r['path']))
    t0 = text(pageflow.trace(flow, 0, ['B'], table=table))
    ok('+828 = 1' in t0 and 'plain close through page+48' in t0 and 'sub_82B486A8(page 0, current 0) = 1' in t0
       and 'against the target 3 = 0 (+628 == +632 (2))' in t0, 'MnUIHD p2/0: the close is +828 -> page+48 (MC_SEQ step 4)')
    ok('sets session +1684 = 1' in t0 and 'Session +1684 = 1: set by sub_82B185C0' in t0,
       'MnUIHD p2/0: the frame confirms +1684 before the back, and the gate sees it')
    rl = pageflow.trace(flow, 0, ['LB'], table=table)
    ok(rl['path'] == [0, 0] and 'REFUSED' in text(rl) and 'in the back mask' in text(rl),
       'MnUIHD p2/0: LB on Environment is the layout back and the gate refuses it (+1684 cleared at the enter)')
    rlb = pageflow.trace(flow, 0, ['LB'], assume={'s1684': 1}, table=table)
    ok(rlb['path'] == [0, 3], 'planted twin: LB with +1684 = 1 assumed goes through (%s)' % rlb['path'])
    rn = pageflow.trace(flow, 0, ['B'], assume={'changed': 1, 'yes': 0}, table=table)
    ok(rn['path'] == [0, 0], 'MnUIHD p2/0: B with a change and NO to 51121 stays (%s)' % rn['path'])
    ok('sub_82B16738' in text(pageflow.trace(flow, 1, ['B'], table=table)), 'MnUIHD p2/0: the WinCondition refusal condition is printed')
    ok(pageflow.trace(flow, 1, ['B'], table=table)['mark'] == 'L', 'MnUIHD p2/0: the WinCondition frame back stays [L]')
    rn = pageflow.trace(flow, 0, ['B'], no_entry=True, table=table)
    ok(rn['path'] != [0, 3], 'planted twin: no return link (--no-entry) does not reach the Observer')
    ro = pageflow.trace(flow, 0, ['B', 'B'], table=table)
    to = text(ro)
    ok(ro['path'][-1] == 'root page 4 (the layout leaves)' and 'record +152 = 1 replays the SAVED RETURN' in to
       and 'logical 1 is in the back mask' in to,
       'MnUIHD p2/0: B, B ends at the Observer\'s parent root page 4 (B in its back mask) and replays the saved return')
    m = pageflow.adapt(uipr.Layout(leaves['p3/0']))
    rb = pageflow.trace(m, 0, ['B'], table=table)
    ok(rb['path'][-1] == 'root page 11 (the layout leaves)' and 'result word 0 (sub_82866250' in text(rb),
       'MnUIHD p3/0: B on MatchUp -> root page 11 (+152 replays the saved return), result word 0')
    items = {it['name']: it['index'] for it in m.pages[3]['items']}
    ra = text(pageflow.trace(m, 3, ['A'], item=items['Simulate'], table=table))
    ok(re.search(r"item 'Simulate' gives bit 16", ra) is not None, 'MnUIHD p3/0: A on Simulate gives bit 16')
    ra = text(pageflow.trace(m, 3, ['A'], item=items['Play'], table=table))
    ok(re.search(r"item 'Play' gives bit 1: exit 1", ra) is not None, 'MnUIHD p3/0: A on Play gives bit 1, exit 1')


def main():
    table = pageflow.doc_table()
    ok(len(table) >= 25, 'the doc table parses (%d slots)' % len(table))
    synthetic(table)
    doc_cases(table)
    real(table)
    print('pageflow selftest: %d failed' % len(FAILS))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
