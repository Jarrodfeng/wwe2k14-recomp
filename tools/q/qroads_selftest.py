r"""Selftest of qroads (S111 ROADTAG): the road tag of a function, on a PLANTED call graph and on the real index. 0 game runs.

    py -I tools\q\qroads_selftest.py

Planted graph (addresses are made up): match entry M -> B -> C ; editor entry E -> D -> C ; a hub H (callers >= hub) reached from both, with a callee F that only
H reaches ; M also calls G directly. The two roads stay distinct (B only match, D only editor), C on both gets both, the hub is tagged but not walked
through (F is on neither), a coverage scenario gives a ran tag and an unmapped scenario gives none.
Real: `q roads` / `q fn` / `q read unit` / the brief's claims line show sub_822A5380 on the match road and sub_822A5E08 on the editor's, not the same
(CLASH_LIVEPAINT: the docs said "live paint" for both); every entry of tools\q\roads.toml is a function of the index."""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qroads  # noqa: E402

fails = []


def ck(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name)
    if not ok:
        fails.append(name)
        if detail:
            print('     ' + str(detail)[:500])


def q(*args):
    r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'q.py'), *args], capture_output=True, text=True, cwd=os.path.dirname(os.path.dirname(HERE)))
    return r.returncode, r.stdout + r.stderr


M, B, C, E, D, G, H, F = 0x82000100, 0x82000200, 0x82000300, 0x82000400, 0x82000500, 0x82000600, 0x82000700, 0x82000800
table = {'hub': 3, 'scenarios': {'in_ring': ('match', 'in_ring'), 'caw': ('editor:caw', 'edit')},
         'entries': [{'func': M, 'road': 'match', 'stage': 'load', 'mark': 'C', 'source': 'planted'},
                     {'func': E, 'road': 'editor:x', 'stage': 'screen', 'mark': 'C', 'source': 'planted'}]}
HUBCALLERS = [0x82001000, 0x82001100]
edges = [(M, B), (B, C), (E, D), (D, C), (M, G), (C, H), (D, H), (H, F)] + [(a, H) for a in HUBCALLERS]
cov = {B: ['in_ring', 'vp'], 0x82000900: ['caw'], 0x82000A00: ['vp']}
R = qroads.Roads(table, edges, cov)

ck('planted: the match entry and its callee are on match only', R.names(M) == {'match'} and R.names(B) == {'match'} and R.names(G) == {'match'}, (R.of(M), R.of(B)))
ck('planted: the editor entry and its callee are on the editor road only', R.names(E) == {'editor:x'} and R.names(D) == {'editor:x'}, (R.of(E), R.of(D)))
ck('planted: the two roads stay distinct (B and D share no road name)', not (R.names(B) & R.names(D)))
ck('planted: a function both roads reach (C) gets both', R.names(C) == {'match', 'editor:x'}, R.of(C))
ck('planted: a hub (>= hub callers) is tagged by the roads that call it but not walked through (F: no road)',
   R.names(H) == {'match', 'editor:x'} and R.names(F) == frozenset() and H in R.hubs, (R.of(H), R.of(F)))
ck('planted: a function that ran in a mapped scenario has a ran tag, an unmapped scenario (vp) none',
   R.of(0x82000900) == {'editor:caw': {'ran': {'edit'}, 'static': set(), 'via': set()}} and R.names(0x82000A00) == frozenset(), R.of(0x82000900))
ck('planted: ran and static merge (B: ran in_ring + static load)',
   R.of(B)['match']['ran'] == {'in_ring'} and R.of(B)['match']['static'] == {'load'}, R.of(B))
ck('planted: static_only drops the roads a function was merely seen on', R.names(0x82000900, static_only=True) == frozenset() and R.names(B, static_only=True) == {'match'})
ck('planted: the line', R.line(B) == 'roads: match(in_ring; static load)' and R.line(C).startswith('roads: editor:x(static screen) | match(static load)')
   and R.line(0x82000A00).startswith('roads: none known'), (R.line(B), R.line(C)))
ck('planted: the walk follows tail calls and stops at a cycle', qroads.Roads(table, edges + [(C, M)], cov).names(C) == {'match', 'editor:x'})

# ---- the real index
real = qroads.real()
if real is None:
    print('SKIP real-index cases: no index here (py tools\\q\\build_index.py)')
else:
    live, edit = 0x822A5380, 0x822A5E08
    ck('real: sub_822A5380 (the match live paint) is on the match road', real.names(live) == {'match'}, real.of(live))
    ck('real: sub_822A5E08 (the editor edit machine) is on the editor road, not the match road', real.names(edit) == {'editor:create_arena'}, real.of(edit))
    ck('real: the two share no road', not (real.names(live) & real.names(edit)))
    ck('real: sub_822A3DA0 (called by both: the live road with edit flag 0, the editor screen with 1) has both', real.names(0x822A3DA0) == {'match', 'editor:create_arena'},
       real.of(0x822A3DA0))
    import q as qq
    con = qq.connect(qq.DB)
    missing = [e['func'] for e in real.table['entries'] if con.execute('select 1 from funcs where addr=?', (e['func'],)).fetchone() is None]
    ck('real: every entry of roads.toml is a function of the index', not missing, [hex(a) for a in missing])
    rc1, o1 = q('look', 'sub_822A5380', '--where', 'roads:')
    rc2, o2 = q('look', 'sub_822A5E08', '--where', 'roads:')
    l1 = [ln.strip() for ln in o1.splitlines() if ln.strip().startswith('roads:')]
    l2 = [ln.strip() for ln in o2.splitlines() if ln.strip().startswith('roads:')]
    ck('q look sub_822A5380 and q look sub_822A5E08 print different roads lines',
       l1 and l2 and l1[0] != l2[0] and 'match' in l1[0] and 'editor:create_arena' in l2[0] and 'editor' not in l1[0], (l1, l2))
    # the default view shows only the newest claim rows (a cap); the unit's newer editor claims push its match rows out, so {roads: match} is asked of --all
    rc3, o3 = q('read', 'unit', 'sub_822A5380')
    rc3a, o3a = q('read', 'unit', 'sub_822A5380', '--all')
    ck('q read unit prints a roads line and the claim rows carry {roads: ...}', rc3 == 0 and any(ln.strip().startswith('roads:') for ln in o3.splitlines())
       and '{roads: ' in o3 and rc3a == 0 and '{roads: match}' in o3a, o3[:600])
    rc4, o4 = q('roads', 'sub_822A5380')
    ck('q roads sub_822A5380 names the entry that reaches it', rc4 == 0 and 'sub_822A5380 (live_paint)' in o4, o4)
    rc5, o5 = q('roads', '--table')
    ck('q roads --table lists every entry with its source', rc5 == 0 and 'docs/research/s111/CLASH_LIVEPAINT.md' in o5 and o5.count('sub_8') >= len(real.table['entries']), o5[:300])
    sys.path.insert(0, HERE)
    import qclaimview
    ln = qclaimview.line({'address': '0x822A5380', 'function': '0x822A5380', 'offset': '0x0', 'mark': 'C', 'claim': 'x', 'note': 'docs/research/s111/X.md',
                          '_date': '2026-11-28 10:00:00'})
    ck('the brief\'s claims line carries the road next to the function', 'sub_822A5380 {roads: match}' in ln, ln)

print('qroads_selftest: %s' % ('PASS' if not fails else 'FAIL (%d)' % len(fails)))
sys.exit(1 if fails else 0)
