"""Read guest words / follow pointer chains in --wwe2k14_snapshot_trigger snapshots (Session 27 item 2).

  py tools/menus/snap_read.py RUN NAME[,NAME...] CHAIN [CHAIN ...]
     CHAIN = 0xADDR[>OFF[>OFF...]] as in states.toml (each '>' dereferences, then adds OFF; decimal or 0x)
  py tools/menus/snap_read.py RUN NAME --pointers-to 0xLO 0xHI [--static]
     every word (heap, or with --static the image data) whose value lies in [LO, HI): who points into an object.

Snapshots: logs/snap_RUN_NAME_D.bin (guest 0x835C0000..0x83A60000) and _H.bin (the physical view 0xA0000000..0xC0000000
and, since S113 SNAPVIRT, every CYMem heap range outside it: tools/snapshot/snap_mem.py reads either form). Local only.
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'snapshot'))
import snap_mem  # noqa: E402

ROOT = os.path.normpath(os.path.join(os.path.dirname(__file__), '..', '..'))
LOGS = os.path.join(ROOT, 'out', 'build', 'win-amd64-release', 'logs')
D_LO, D_HI = 0x835C0000, 0x83A60000


class Snap:
    def __init__(self, run, name, logs=None):
        logs = logs or LOGS
        self.d = np.memmap(os.path.join(logs, f'snap_{run}_{name}_D.bin'), dtype=np.uint8, mode='r')
        self.heap = snap_mem.HeapFile(os.path.join(logs, f'snap_{run}_{name}_H.bin'))

    def u32(self, a):
        if D_LO <= a < D_HI - 3:
            return int.from_bytes(bytes(self.d[a - D_LO:a - D_LO + 4]), 'big')
        return self.heap.u32(a)

    def segments(self):
        """(guest base, big-endian words) of every heap range."""
        return [(r[0], self.heap.words(r)) for r in self.heap.ranges]


def chain(s, text):
    parts = text.split('>')
    a = int(parts[0], 0)
    for off in parts[1:]:
        v = s.u32(a)
        if v is None:
            return None
        a = v + int(off, 0)
    return s.u32(a), a


def main():
    run, names = sys.argv[1], sys.argv[2].split(',')
    if len(sys.argv) > 3 and sys.argv[3] == '--pointers-to':
        lo, hi = int(sys.argv[4], 0), int(sys.argv[5], 0)
        static = '--static' in sys.argv
        for n in names:
            s = Snap(run, n)
            segs = [(D_LO, np.frombuffer(s.d[:len(s.d) // 4 * 4], dtype='>u4'))] if static else s.segments()
            found = []
            for base, w in segs:
                idx = np.nonzero((w >= lo) & (w < hi))[0]
                found += [(base + int(i) * 4, int(w[i])) for i in idx]
            print(f'{n}: {len(found)} word(s) pointing into [{lo:#x}, {hi:#x})')
            for a, v in found[:60]:
                print(f'  0x{a:08X} -> 0x{v:08X}')
        return
    for n in names:
        s = Snap(run, n)
        out = []
        for c in sys.argv[3:]:
            r = chain(s, c)
            out.append(f'{c} = ' + ('unreadable' if r is None or r[0] is None else f'{r[0]} (0x{r[0]:08X} @0x{r[1]:08X})'))
        print(f'{n}: ' + ' | '.join(out))


if __name__ == '__main__':
    main()
