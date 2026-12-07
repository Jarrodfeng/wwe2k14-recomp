r"""S115 ADMITDYN: per-launch admission priced from each unit's own recorded peak (tools\admit\admit_peaks.py, tools\admit\admit_py.py Gate).
    py -I tools\admit\gate_test.py      -> exit 0 only when every row PASSes on the real record AND the planted twin FAILs the R1 and R6 rows

0 load: a fake memory reading the test sets, no process scan, a scratch record file (WWE_ADMIT_PEAKS) and a scratch include tree, no compiler
runs; about 2 s. R10-R12: the up-front estimate of a never-seen unit (tools\admit\admit_estimate.py: its #include closure MB on a line through the
kind's recorded (MB, peak) units, leaning high). S115 ADMITDYN review: R14 a plain parse's closure counts its forced header as text; R15 a launch the
scan sees running keeps its admitted price; R16 a launch with no price runs alone whatever the kind of the others.
The planted twin is the hand table's habit: a copy of admit_peaks.py that keeps a unit's FIRST record (priced once, never re-measured). A unit whose
real peak grew from 1.0 to 3.0 GB must be priced at 3.0 (R1), and a launch of it must WAIT while (fake) free memory is below its price above the floor
(R6); the twin prices it at 1.0, admits it at once, and must FAIL both rows.
"""
import importlib.util
import os
import shutil
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import admit_estimate  # noqa: E402
import admit_peaks  # noqa: E402
import admit_py  # noqa: E402

KIND = 'syntax.worker'
PLANT = ("                last[k] = (seq, gb, mb)   # a unit's price is its LAST record",
         "                last.setdefault(k, (seq, gb, mb))   # (plant: the first record kept, a table that is never re-measured)")
FAILS = []


def row(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + ('' if ok else f'  -- {detail}'), flush=True)
    if not ok:
        FAILS.append(name)


class Mem:
    """the fake memory reading: (available physical GB, commit GB left), set by the test"""
    def __init__(self, p, c):
        self.v = (p, c)

    def __call__(self):
        return self.v


def load_twin(tmp):
    src = open(os.path.join(HERE, 'admit_peaks.py'), encoding='utf-8').read()
    if src.count(PLANT[0]) != 1:
        return None
    p = os.path.join(tmp, 'admit_peaks_twin.py')
    with open(p, 'w', encoding='utf-8') as f:
        f.write(src.replace(PLANT[0], PLANT[1]))
    spec = importlib.util.spec_from_file_location('admit_peaks_twin', p)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def gate(book, mem, kind=KIND, want=4):
    g = admit_py.Gate(kind, want, read_mem=mem, scan=lambda: [], book=book, poll_s=0.02, quiet=True)
    g.floor = (4.0, 4.0)
    return g


def rows(book, tag, tmp):
    """every row on one record module (the real one or the twin), each on a fresh record file"""
    os.environ['WWE_ADMIT_PEAKS'] = os.path.join(tmp, tag + '.jsonl')
    os.environ['WWE_ADMIT_LEDGER'] = os.path.join(tmp, tag + '_ledger')   # S115 ADMITLEDGER: each record module's rows reserve in a ledger of their own
    book.record(KIND, 'src/app/big.cpp', 1.0)
    book.record(KIND, 'src/small.cpp', 0.5)
    book.record(KIND, 'src/app/big.cpp', 3.0)   # the unit grew (the code changed): its next run recorded 3.0
    gb, how = book.price(KIND, 'src/app/big.cpp')
    row(f'{tag} R1 a unit whose real peak changed is priced from its NEW record: 3.0 (own)', gb == 3.0 and how == 'own', f'{gb} {how}')
    gb, how = book.price(KIND, 'src/never_seen.cpp')
    row(f'{tag} R2 a never-seen unit of a known kind: the largest recent peak of its kind, 3.0', gb == 3.0 and how == 'kind', f'{gb} {how}')
    gb, how = book.price('cc.unseen_kind', 'src/a.cpp')
    row(f'{tag} R3 a kind that never recorded has no price', gb is None and how == 'none', f'{gb} {how}')
    p = book.price_path('C:/Users/x/repo/out/wt/land_a/src/app/big.cpp')
    row(f'{tag} R4 a running compiler\'s source path (any worktree) is priced by its unit: 3.0', p == 3.0, f'{p}')

    mem = Mem(6.5, 6.5)   # 2.5 GB above the 4 GB floor
    g = gate(book, mem)
    entered = threading.Event()

    def second():
        with g.launch('src/app/big.cpp'):
            entered.set()
    t0 = time.time()
    with g.launch('src/small.cpp'):   # nothing of this gate's running: admitted whatever the memory
        row(f'{tag} R5 a launch with nothing of its gate running starts at once', time.time() - t0 < 1.0, f'{time.time() - t0:.2f} s')
        th = threading.Thread(target=second, daemon=True)
        th.start()
        held = not entered.wait(0.4)
        row(f'{tag} R6 a launch of the grown unit (3.0 GB) WAITS while free memory is 2.0 GB above the floor (6.5 less small.cpp\'s 0.5 not yet seen running)',
            held, 'it started')
        mem.v = (8.0, 8.0)
        went = entered.wait(3.0)
        row(f'{tag} R7 it starts once free memory rises to 3.5 GB above the floor (a build grows when memory frees)', went, 'still waiting')
        th.join(3.0)
    with g.launch('src/small.cpp') as s:
        s.peak_gb(0.7)
    gb, how = book.price(KIND, 'src/small.cpp')
    row(f'{tag} R8 a launch\'s measured peak is recorded as its unit\'s new price: 0.7', gb == 0.7 and how == 'own', f'{gb} {how}')

    g2 = gate(book, Mem(30.0, 30.0), kind='cc.unseen_kind')
    e2 = threading.Event()

    def other():
        with g2.launch('src/b.cpp'):
            e2.set()
    with g2.launch('src/a.cpp') as s:
        th = threading.Thread(target=other, daemon=True)
        th.start()
        alone = not e2.wait(0.3)
        s.peak_gb(1.2)
    went = e2.wait(3.0)
    th.join(3.0)
    gb, how = book.price('cc.unseen_kind', 'src/b.cpp')
    row(f'{tag} R9 a kind with no record runs alone until its first launch has measured itself, then the next is priced from it (1.2, kind)',
        alone and went and gb == 1.2, f'alone {alone} went {went} price {gb} {how}')

    k3 = 'cc.estimate_kind'
    book.record(k3, 'src/e1.cpp', 0.3, mb=0.5)
    book.record(k3, 'src/e2.cpp', 1.0, mb=5.0)
    book.record(k3, 'src/e3.cpp', 2.0, mb=12.0)
    gb, how = book.price(k3, 'src/new.cpp', mb=8.0)
    row(f'{tag} R10 a never-seen unit with a closure is priced by the up-front estimate, leaning high (at or above the 1.43 GB the recorded units interpolate to at 8 MB)',
        how == 'estimate' and gb is not None and gb >= 1.43, f'{gb} {how}')
    gb, how = book.price(k3, 'src/new.cpp')
    row(f'{tag} R11 without a closure it falls back to the largest recent peak of its kind (2.0)', gb == 2.0 and how == 'kind', f'{gb} {how}')

    t = os.path.join(tmp, tag + '_tree')
    os.makedirs(os.path.join(t, 'src'), exist_ok=True)
    os.makedirs(os.path.join(t, 'inc'), exist_ok=True)
    files = {'src/u.cpp': '#include "a.h"\n#include <b.h>\n#include "c.h"\n#include <vector>\n', 'src/a.h': 'x' * 1000, 'inc/b.h': 'y' * 2000,
             'src/c.h': 'z' * 500, 'src/pch.h': '#include "c.h"\n'}
    for rel, body in files.items():
        with open(os.path.join(t, rel), 'w', encoding='utf-8', newline='') as f:
            f.write(body)
    args = ['-I', os.path.join(t, 'inc'), '-include', os.path.join(t, 'src', 'pch.h'), '-c', os.path.join(t, 'src', 'u.cpp')]
    mb = admit_estimate.closure_mb(os.path.join(t, 'src', 'u.cpp'), args, t)
    want = (len(files['src/u.cpp']) + 1000 + 2000) / 1e6
    row(f'{tag} R12 the closure: the unit, its "" and <> headers, less what the forced (PCH) header reaches; an unresolved <vector> not counted',
        mb is not None and abs(mb - want) < 1e-9, f'{mb} want {want}')
    g3 = gate(book, Mem(30.0, 30.0), kind=k3)
    with g3.launch(os.path.join(t, 'src', 'u.cpp'), t, args=args) as s:
        s.peak_gb(0.4)
    rec = book._load().get((k3, 'src/u.cpp'))
    row(f'{tag} R13 a gated launch records its closure MB with its peak (the next fit uses it)', rec is not None and rec[1] == 0.4 and rec[2] is not None
        and abs(rec[2] - round(want, 3)) < 1e-9, f'{rec}')
    k4 = 'cc.seen_kind'
    book.record(k4, 'src/old.cpp', 3.0)
    book.record(k4, 'src/tiny.cpp', 0.5)
    m4 = Mem(7.0, 7.0)   # 3.0 GB above the floor: the new unit's 3.0 GB (its kind's largest) fills it
    g4 = admit_py.Gate(k4, 4, read_mem=m4, scan=lambda: [('C:/x/wt/src/new_a.cpp', 0.0, 0.0, 2.0, 2.0)], book=book, poll_s=0.02, quiet=True)
    g4.floor = (4.0, 4.0)
    e4 = threading.Event()

    def third():
        with g4.launch('src/tiny.cpp'):
            e4.set()
    with g4.launch('src/new_a.cpp'):   # never seen: 3.0 GB (kind); the scan sees its compiler running, and its unit has no record (the name's row: 2.0)
        th = threading.Thread(target=third, daemon=True)
        th.start()
        held4 = not e4.wait(0.4)
    e4.wait(3.0)
    th.join(3.0)
    row(f'{tag} R15 a launch the scan sees running keeps the price it was admitted at (3.0, not the 2.0 name row): a 0.5 GB launch waits at 3.0 GB above the floor',
        held4, 'it started')

    g5 = gate(book, Mem(30.0, 30.0), kind=k4)
    e5 = threading.Event()

    def fourth():
        with g5.launch('src/tiny.cpp'):
            e5.set()
    with g5.launch('src/x.cpp', kind='cc.never_kind'):   # a launch of a kind with no record (no price) in a pool of a priced kind
        th = threading.Thread(target=fourth, daemon=True)
        th.start()
        alone5 = not e5.wait(0.3)
    went5 = e5.wait(3.0)
    th.join(3.0)
    row(f'{tag} R16 a launch with no price runs alone in its pool whatever the other launches\' kind (it is counted at 0 until the scan sees it)',
        alone5 and went5, f'alone {alone5} went {went5}')

    mb2 = admit_estimate.closure_mb(os.path.join(t, 'src', 'u.cpp'), args, t, precompiled=False)
    want2 = want + (500 + len(files['src/pch.h'])) / 1e6
    row(f'{tag} R14 a plain parse (no PCH) counts its forced header as text: the closure adds pch.h and what it reaches', mb2 is not None and abs(mb2 - want2) < 1e-9,
        f'{mb2} want {want2}')


def main():
    for k in ('WWE_BUILD_PARALLEL', 'WWE_NO_ADMIT', 'WWE_ADMIT_FAKE_MEM', 'WWE_ADMIT_LIVE_NAMES'):
        os.environ.pop(k, None)
    tmp = tempfile.mkdtemp(prefix='gate_test_')
    old = os.environ.get('WWE_ADMIT_PEAKS')
    try:
        os.environ['WWE_ALONE_FILE'] = os.path.join(tmp, 'no_pause.lock')
        os.environ['WWE_ADMIT_CONFIG'] = os.path.join(HERE, 'admit.json')
        row('P1 the rule: 3.0 GB does not fit 6.0 free over a 4.0 floor', not admit_py.admit_launch(3.0, 6.0, 6.0, 4.0, 4.0))
        row('P2 the rule: 3.0 GB fits 7.0 free over a 4.0 floor', admit_py.admit_launch(3.0, 7.0, 7.0, 4.0, 4.0))
        row('P3 the rule: physical room is not enough when commit is short', not admit_py.admit_launch(3.0, 20.0, 6.5, 4.0, 4.0))
        rows(admit_peaks, 'real', tmp)
        twin = load_twin(tmp)
        if twin is None:
            row('T0 the planted twin could be made (the LAST-record line is in admit_peaks.py once)', False, 'plant line not found')
        else:
            before = len(FAILS)
            rows(twin, 'twin', tmp)
            got = FAILS[before:]
            del FAILS[before:]
            caught = any(' R1 ' in f for f in got) and any(' R6 ' in f for f in got)
            row('T1 the planted twin (a unit priced at its FIRST record, never re-measured) FAILS R1 and R6 (the detector can fail)', caught, f'twin failed {got}')
    finally:
        os.environ.pop('WWE_ADMIT_LEDGER', None)
        if old is None:
            os.environ.pop('WWE_ADMIT_PEAKS', None)
        else:
            os.environ['WWE_ADMIT_PEAKS'] = old
        shutil.rmtree(tmp, ignore_errors=True)
    print(f'gate_test: {"all PASS" if not FAILS else f"{len(FAILS)} FAIL: " + "; ".join(FAILS)}')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
