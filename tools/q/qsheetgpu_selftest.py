r"""qsheetgpu selftest: the `gpu:` line and header on in-memory dbs (a stand-in context); the range constant moved off one block changes the result
(the planted twin). py tools/q/qsheetgpu_selftest.py"""
import os
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qsheetgpu as G  # noqa: E402

FAILS = []


def check(ok, what):
    print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        FAILS.append(what)


class Ctx:
    def __init__(self):
        self.ix = sqlite3.connect(':memory:')
        self.ix.execute('create table edges(src integer, dst integer, target integer, site integer, kind text)')
        self.ix.executemany('insert into edges values (?,?,?,?,?)', [
            (0x82100000, 0x82CA0010, 0, 1, 'call'), (0x82100000, 0x82CA0010, 0, 2, 'call'), (0x82100000, 0x82CB0000, 0, 3, 'tail'),
            (0x82100000, 0x82300000, 0, 4, 'call'),                       # not in the layer
            (0x82100000, 0x82D00000, 0, 5, 'call'),                       # one past the end of the layer
            (0x82100000, 0x82CA0020, 0, 6, 'ref')])                        # not a call
        self.ix.execute('create table funcs(addr integer, size integer)')
        self.ix.executemany('insert into funcs values (?,?)', [(0x82CEBA60, 12), (0x82C79530, 400)])
        self.ix.executemany('insert into edges values (?,?,0,?,?)', [(0x82CEBA60, 0x82C79530, 20, 'tail'),        # the memset thunk: its one edge leaves the layer
                                                                    (0x82500000, 0x82CEBA60, 21, 'call'),         # the planted unit: calls ONLY the thunk
                                                                    (0x82600000, 0x82CEBA60, 22, 'call'), (0x82600000, 0x82CA0010, 23, 'call')])   # the twin unit: thunk + real D3D
        self.seen = sqlite3.connect(':memory:')
        self.seen.execute('create table seen(site integer, func integer, target integer, runs integer)')
        self.seen.execute('insert into seen values (7, ?, ?, 1)', (0x82100000, 0x82CC0000))
        self.vc = sqlite3.connect(':memory:')
        self.vc.execute('create table icall(site integer, func integer, status text)')
        self.vc.execute('create table icall_target(site integer, target integer)')
        self.vc.execute('insert into icall values (8, ?, "exact")', (0x82100000,))
        self.vc.execute('insert into icall_target values (8, ?)', (0x82CC0000,))

    def label(self, a):
        if a == 0x82C79530:
            return 'memset(h)'
        return 'draw(h)' if a == 0x82CA0010 else None


c = Ctx()
per = G.calls(c, 0x82100000, 0x821000FF)
cnt = per[0x82100000]
check(cnt == {(0x82CA0010, 'd'): 2, (0x82CB0000, 'd'): 1, (0x82CC0000, 'o'): 1, (0x82CC0000, 'i'): 1}, 'calls: direct (call, tail), observed and static indirect; layer end and non-calls out: %r' % dict(cnt))
ln = G.line(c, cnt)
check(ln.startswith(' gpu: 3 D3D funcs, 5 call sites: 82CA0010 draw(h) x2;') and '82CC0000 x1 obs' in ln and '82CC0000 x1 ind' in ln, 'line: sorted by sites, name shown: %s' % ln)
check(G.header(per) == 'gpu: 5 D3D calls (3 direct, 1 observed indirect, 1 static indirect) from 1 funcs, 3 distinct D3D funcs called', 'header: %s' % G.header(per))
check(G.header({}) is None and not G.calls(c, 0x82200000, 0x822000FF), 'no layer call: no header, no line')
many = {(0x82CA0000 + 4 * i, 'd'): 1 for i in range(11)}
check(G.line(c, many).endswith(' +3 more') and G.line(c, many).count(';') == 7, 'cap: 8 callees then +3 more')
twin = G.calls(c, 0x82100000, 0x821000FF, d3d=(0x82CB0000, 0x82D00000))      # the planted twin: the range moved one block
check(twin != per and (0x82CA0010, 'd') not in twin[0x82100000], 'twin (range off by one block) changes the result')
# SHEETGPU: a layer-window thunk out of the layer (the 12-byte memset tail call) is not a D3D call; the rule is q gapsort's (qgapsort.non_layer_targets)
pm = G.calls(c, 0x82500000, 0x825000FF)
check(pm.drop == {0x82CEBA60: 'thunk out of the layer to sub_82C79530'} and not G.real_calls(pm), 'memset thunk only: dropped, 0 real calls: %r' % pm.drop)
check(G.header(pm, c) == 'gpu: 0 D3D calls (0 direct, 0 observed indirect, 0 static indirect) from 0 funcs, 0 distinct D3D funcs called; not D3D: 82CEBA60 (memset thunk, not D3D)', 'header: %s' % G.header(pm, c))
check(G.line(c, pm[0x82500000], pm.drop) == ' gpu: 0 D3D funcs, 0 call sites: 82CEBA60 (memset thunk, not D3D) x1', 'line: %s' % G.line(c, pm[0x82500000], pm.drop))
old = G.calls(c, 0x82500000, 0x825000FF)
old.drop = {}                                                   # the planted twin: the OLD count, no judgement
check(G.header(old, c).startswith('gpu: 1 D3D calls') and G.header(old, c) != G.header(pm, c), 'twin (old count, no drop) counts the thunk as 1 D3D call')
mx = G.calls(c, 0x82600000, 0x826000FF)
check(G.header(mx, c).startswith('gpu: 1 D3D calls (1 direct') and 'not D3D: 82CEBA60' in G.header(mx, c) and list(G.real_calls(mx)) == [0x82600000], 'mixed unit: only the real call counts: %s' % G.header(mx, c))
print('FAILED %d' % len(FAILS) if FAILS else 'all ok')
sys.exit(1 if FAILS else 0)
