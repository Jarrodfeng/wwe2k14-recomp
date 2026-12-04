"""Self-test of qthread / qjobs (S112 QJOBTHREAD): `py -I tools/q/qthread_selftest.py`   (0 game runs; invented functions, then the real index when it is there)

A. A planted world (qwhen.World + a planted job index): a queued job's callback's callee runs on the worker (job of the enqueuer via the constructor);
   a category-22 node's callee runs on the main thread only (key-0 walk), even with an OBSERVED walk -> slot 1 edge; a category-13 node is on both the
   main thread and the parallel draw worker; a function on the main loop's direct path says `direct calls`.
B. Planted twins that must FAIL the same checks: the job edge dropped (no job row), category 22 in the worker's key (the key filter wrong), no node root.
C. The real tree from a COLD job index (built into a temp file, never the shared store): the CAACRASH / CAARACE answers
   sub_822A5218 = "CGameWorkerThread (job of sub_822A5E08 via sub_82372EE8)", sub_822A5E08 = "CGameMainThread (category-22 node, key-0 walk)";
   the job row sub_822A5DC8 <- sub_822A5E08 +0x264 via sub_82372EE8 on [0x8394012C]; the twin with that job row dropped must lose the worker.
Exit 0 = all pass, 1 = a check failed, 2 = a planted twin was NOT caught.
"""
import copy
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qjobs  # noqa: E402
import qthread as T  # noqa: E402
import qwhen as W  # noqa: E402

MAIN, WORKER, PAR, TICK, INLINE = 0x82A00000, 0x82A00100, 0x82A00200, 0x82A00010, 0x82A00020
EM, NS, CB, CTOR, WORK, N13, NWORK = 0x82B00000, 0x82B00100, 0x82B00200, 0x82B00300, 0x82B00400, 0x82B00500, 0x82B00600
PUMP = qjobs.PUMPS[0]
DOC = '''
| Cat | What registers there (builder / slot 1) | Reset | State | Passes | Re-keys | Ours | Marks |
|---|---|---|---|---|---|---|---|
| 4, 5 | nothing | R | - | C | - | - | [C] |
'''


def idx(jobs=True, key1=(13,)):
    return {'jobs': [qjobs.row(CB, EM, EM + 0x40, CTOR, 'Q', 'descriptor sp+80 word 0 -> job +8')] if jobs else [],
            'pumps': [{'pump': PUMP, 'caller': WORKER, 'site': WORKER + 8, 'queue': 'Q'}],
            'threads': {str(MAIN): [{'name': 'CGameMainThread', 'record': 0}], str(WORKER): [{'name': 'CGameWorkerThread', 'record': 20}],
                        str(PAR): [{'name': 'CParallelDraw1', 'record': 40}]},
            'keyed': [{'caller': INLINE, 'site': INLINE + 4, 'key': 0, 'key_text': '0x0'}, {'caller': PAR, 'site': PAR + 4, 'key': None, 'key_text': '[job+32]'}],
            'match_keys': {'0': [c for c in range(0, 71) if c not in key1], '1': list(key1)}}


def world():
    cal = {TICK: [(MAIN, MAIN + 4, 'call')], W.RUNNER: [(TICK, TICK + 4, 'call')], INLINE: [(W.RUNNER, W.RUNNER + 4, 'call')],
           qjobs.WALK_KEYED: [(INLINE, INLINE + 4, 'call'), (PAR, PAR + 4, 'call')], W.WALK: [(qjobs.WALK_KEYED, qjobs.WALK_KEYED + 4, 'tail')],
           PUMP: [(WORKER, WORKER + 8, 'call')],
           EM: [(NS, NS + 0x4C, 'call')], NS: [(W.WALK, W.WALK + 0x100, 'seen in 3 runs')], WORK: [(CB, CB + 8, 'call')], NWORK: [(N13, N13 + 8, 'call')]}
    names = {MAIN: 'game_main_thread_loop', WORKER: 'game_worker_thread_main', PAR: 'parallel_draw_thread_loop'}
    return W.World(names, lambda a: cal.get(a, []), {}, {}, {NS: [22], N13: [13]}, W.parse_doc(DOC))


def checks(m):
    bad = []

    def want(a, text):
        got = T.summary(m, a)
        if got != text:
            bad.append(f'sub_{a:08X}: want {text!r}, got {got!r}')
    want(WORK, 'thread CGameWorkerThread (job of sub_82B00000 via sub_82B00300)')
    want(EM, 'thread CGameMainThread (category-22 node, key-0 walk)')
    want(INLINE, 'thread CGameMainThread (direct calls)')
    s = T.summary(m, NWORK)
    if not ('CGameMainThread (category-13 node, key-0 walk)' in s and 'CParallelDraw1 (category-13 node, worker-key walk' in s):
        bad.append(f'sub_{NWORK:08X}: want the main thread and the worker for a category-13 node, got {s!r}')
    return bad


def real_checks():
    """-> (failures, skipped text or None, the twin caught?)"""
    try:
        w = W.world()
    except Exception as e:      # noqa: BLE001
        return [], f'{type(e).__name__}: {e}', True
    fd, path = tempfile.mkstemp(prefix='qthread_selftest_', suffix='.json')
    os.close(fd)
    try:
        cold = qjobs.load(rebuild=True, path=path)
        again = qjobs.load(path=path)
    except qjobs.JobsError as e:
        return [], str(e), True
    finally:
        try:
            os.remove(path)
        except OSError:
            pass
    bad = []
    if again is not cold:
        bad.append('the job index was not served from its cache on the second load')
    rows = [r for r in cold['jobs'] if r['callback'] == 0x822A5DC8]
    if not (len(rows) == 1 and rows[0]['enqueuer'] == 0x822A5E08 and rows[0]['site'] == 0x822A606C and rows[0]['via'] == 0x82372EE8
            and rows[0]['queue'] == '[0x8394012C]'):
        bad.append(f'job row of sub_822A5DC8: {rows}')
    m = T.Model(w, cold)
    for a, text in ((0x822A5218, 'thread CGameWorkerThread (job of sub_822A5E08 via sub_82372EE8)'),
                    (0x822A5E08, 'thread CGameMainThread (category-22 node, key-0 walk)')):
        got = T.summary(m, a)
        if got != text:
            bad.append(f'sub_{a:08X}: want {text!r}, got {got!r}')
    twin = copy.deepcopy(cold)
    twin['jobs'] = [r for r in twin['jobs'] if r['callback'] != 0x822A5DC8]
    caught = 'CGameWorkerThread' not in T.summary(T.Model(w, twin), 0x822A5218)
    return bad, None, caught


def main():
    fails, missed = [], []
    fails += [f'planted world: {x}' for x in checks(T.Model(world(), idx()))]
    twins = {'job edge dropped (no job row)': T.Model(world(), idx(jobs=False)),
             'category 22 in the worker key (the key filter wrong)': T.Model(world(), idx(key1=(13, 22)))}
    nn = T.Model(world(), idx())
    nn.node_cats = lambda a: None
    twins['no draw-node root'] = nn
    for name, tm in twins.items():
        if not checks(tm):
            missed.append(name)
    rb, skipped, caught = real_checks()
    fails += rb
    if not caught:
        missed.append('real tree: the sub_822A5DC8 job row dropped still answers CGameWorkerThread')
    for f in fails:
        print('FAIL', f)
    for x in missed:
        print('NOT CAUGHT', x)
    n_tw = len(twins) + (0 if skipped else 1)
    print(f"qthread_selftest: planted world {'ok' if not [f for f in fails if f.startswith('planted')] else 'FAILED'}; {n_tw - len(missed)}/{n_tw} planted twins caught; "
          + (f'real tree skipped ({skipped})' if skipped else f"real tree (cold job index) {'ok' if not rb else 'FAILED'}"))
    return 1 if fails else (2 if missed else 0)


if __name__ == '__main__':
    sys.exit(main())
