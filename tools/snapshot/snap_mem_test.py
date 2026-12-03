"""S113 SNAPVIRT unit: tools/snapshot/snap_mem.py and every snapshot reader's lookup path, on forged dumps (ours: no game
bytes). 0 game runs.

    py -I tools/snapshot/snap_mem_test.py [--forged PATH]

A ranged heap file (the physical view 0xA0000000 and a heap range in guest virtual memory at 0x40000000) and an old one
(the physical view alone, no header) are read through snap_read.py (chains, --pointers-to), pointer_scan.py, flow_dump.py,
snap_find.py, lua_global.py and char_relations.py; det_cross.py's heap-pointer test takes the run log's heap lines.
--forged PATH: the file tools/tests/snapshot_ranges_test.cpp wrote with src/snapshot_ranges.h EncodeHeader (its header must
equal snap_mem.encode_header byte for byte; every word holds its own guest address).
Exit 0 with SNAP MEM UNIT PASSED, 1 with a FAIL line per check.
"""
import contextlib
import gc
import io
import os
import shutil
import struct
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.normpath(os.path.join(HERE, '..'))
for sub in ('snapshot', 'menus', 'analysis', 'determinism'):
    sys.path.insert(0, os.path.join(TOOLS, sub))

import snap_mem  # noqa: E402
import snap_read  # noqa: E402
import pointer_scan  # noqa: E402
import flow_dump  # noqa: E402
import snap_find  # noqa: E402
import lua_global  # noqa: E402
import char_relations  # noqa: E402
import det_cross  # noqa: E402

D_LO, D_HI = 0x835C0000, 0x83A60000
PHYS, VIRT = 0xA0000000, 0x40000000
FAILS = []


def check(ok, what):
    if not ok:
        FAILS.append(what)
        print('FAIL', what)


class Space:
    """Guest words by address, laid into byte arrays per range."""

    def __init__(self, ranges):
        self.r = {start: bytearray(n) for start, n in ranges}

    def put(self, a, raw):
        for start, buf in self.r.items():
            if start <= a and a + len(raw) <= start + len(buf):
                buf[a - start:a - start + len(raw)] = raw
                return
        raise ValueError('0x%08X outside the forged ranges' % a)

    def w32(self, a, v):
        self.put(a, struct.pack('>I', v & 0xFFFFFFFF))


def run_main(mod, argv):
    old = sys.argv
    sys.argv = [mod.__name__] + argv
    out = io.StringIO()
    try:
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()):
            mod.main()
    finally:
        sys.argv = old
    return out.getvalue()


def forge_static(path, base_heap):
    d = Space([(D_LO, D_HI - D_LO)])
    d.w32(0x835C0010, base_heap + 0x100)        # snap_read chain / pointer_scan: a static pointer into the heap
    d.w32(0x839294DC, base_heap + 0x1000)       # flow_dump: the flow table's holder
    d.w32(0x8376F3C0, base_heap + 0x4000)       # char_relations: the record table
    d.put(0x835DDF90 + 2 * 5, struct.pack('>H', 2))  # id 5 -> index 2
    with open(path, 'wb') as f:
        f.write(d.r[D_LO])


def fill_heap(h, base):
    """The objects every reader looks for, laid from base (a heap range's start)."""
    h.w32(base + 0x100, 0x12345678)
    holder, data, recs = base + 0x1000, base + 0x2000, base + 0x3000
    h.w32(holder + 20, data)
    h.w32(data + 4, 1)            # T + 0 count
    h.w32(data + 8, recs)         # T + 4 records
    h.w32(recs + 8, 77)           # menu id
    h.put(recs + 12, struct.pack('>H', 3))
    rec = base + 0x4000 + 204 * 2
    h.put(rec + 70, struct.pack('>5h', 1, 2, 3, 512, -1))
    s = base + 0x400              # Lua TString 'abc' (tt 4 at +4, hash +8, len +12, text +16)
    h.put(s + 4, b'\x04')
    h.w32(s + 8, 0xCAFEBABE)
    h.w32(s + 12, 3)
    h.put(s + 16, b'abc\0')
    node = base + 0x600           # node: value 2.5 (tt 3), key = the TString (tt 4)
    h.put(node, struct.pack('>d', 2.5))
    h.w32(node + 8, 3)
    h.w32(node + 16, s)
    h.w32(node + 24, 4)


def readers(logs, run, name, base, label):
    s = snap_read.Snap(run, name, logs)
    r = snap_read.chain(s, '0x835C0010>0')
    check(r == (0x12345678, base + 0x100), '%s snap_read chain through the heap: %r' % (label, r))
    out = run_main(snap_read, [run, name, '--pointers-to', hex(base + 0x100), hex(base + 0x101)])
    check(('0x%08X -> 0x%08X' % (PHYS + 0x10, base + 0x100)) in out, '%s snap_read --pointers-to: %r' % (label, out))
    res = pointer_scan.scan(s, base + 0x108)
    check((0x835C0010, [8]) in res, '%s pointer_scan static chain: %r' % (label, res[:4]))
    fd = flow_dump.Snap(run, name, logs)
    holder = fd.u32(0x839294DC)
    check(holder == base + 0x1000 and fd.u32(holder + 20) == base + 0x2000, '%s flow_dump holder' % label)
    out = run_main(flow_dump, [run, name])
    check('menu 77 item 3' in out, '%s flow_dump record: %r' % (label, out))
    pre = os.path.join(logs, 'snap_%s_%s' % (run, name))
    out = run_main(char_relations, [pre, '5'])
    check('relations [1, 2, 3, 512, -1]' in out, '%s char_relations: %r' % (label, out))
    out = run_main(lua_global, [pre + '_H.bin', 'abc'])
    check(('TString at 0x%08X' % (base + 0x400)) in out and ('node 0x%08X value 2.5' % (base + 0x600)) in out,
          '%s lua_global: %r' % (label, out))


def main():
    forged = sys.argv[sys.argv.index('--forged') + 1] if '--forged' in sys.argv else None
    tmp = tempfile.mkdtemp(prefix='snap_mem_test_')
    snap_read.LOGS = flow_dump.LOGS = snap_find.LOGS = tmp  # the mains read RUN / NAME from their LOGS folder
    try:
        # 1. the ranged form: objects in guest virtual memory (0x40000000), one physical-view word pointing at them.
        for name, v in (('A', 7), ('B', 9)):
            h = Space([(PHYS, 0x20000), (VIRT, 0x10000)])
            fill_heap(h, VIRT)
            h.w32(PHYS + 0x10, VIRT + 0x100)
            h.w32(VIRT + 0x200, v)
            snap_mem.write_heap_file(os.path.join(tmp, 'snap_9_%s_H.bin' % name), [(PHYS, h.r[PHYS]), (VIRT, h.r[VIRT])])
            forge_static(os.path.join(tmp, 'snap_9_%s_D.bin' % name), VIRT)
        hf = snap_mem.HeapFile(os.path.join(tmp, 'snap_9_A_H.bin'))
        check([r[:2] for r in hf.ranges] == [(PHYS, 0x20000), (VIRT, 0x10000)], 'ranged: the table %r' % hf.ranges)
        check(hf.u32(VIRT + 0x100) == 0x12345678 and hf.u32(PHYS + 0x10) == VIRT + 0x100, 'ranged: words by address')
        check(hf.u32(VIRT + 0x10000) is None and hf.u32(0x50000000) is None and hf.u32(VIRT + 0xFFFE) is None,
              'ranged: outside / straddling a range is None')
        check(hf.address_of(0) is None and hf.address_of(snap_mem.HEADER_BYTES) == PHYS, 'ranged: offsets to addresses')
        hf.close()
        readers(tmp, '9', 'A', VIRT, 'ranged')
        snap_find.LOGS = tmp
        out = run_main(snap_find, ['9', 'A=7', 'B=9'])
        check(('0x%08X  A=7 B=9' % (VIRT + 0x200)) in out and out.startswith('1 match'), 'ranged snap_find: %r' % out)

        # 2. the old form: the physical view alone, raw from 0xA0000000.
        for name, v in (('OA', 7), ('OB', 9)):
            h = Space([(PHYS, 0x20000)])
            fill_heap(h, PHYS + 0x8000)
            h.w32(PHYS + 0x10, PHYS + 0x8100)
            h.w32(PHYS + 0x200, v)
            with open(os.path.join(tmp, 'snap_9_%s_H.bin' % name), 'wb') as f:
                f.write(h.r[PHYS])
            forge_static(os.path.join(tmp, 'snap_9_%s_D.bin' % name), PHYS + 0x8000)
        check(snap_mem.read_ranges(os.path.join(tmp, 'snap_9_OA_H.bin')) == [(PHYS, 0x20000, 0)], 'old: one range')
        readers(tmp, '9', 'OA', PHYS + 0x8000, 'old')
        out = run_main(snap_find, ['9', 'OA=7', 'OB=9'])
        check(('0x%08X  OA=7 OB=9' % (PHYS + 0x200)) in out and out.startswith('1 match'), 'old snap_find: %r' % out)

        # 3. det_cross: heap pointers are the physical view plus the heap lines of the run's log.
        log = os.path.join(tmp, 'wwe2k14_009.log')
        with open(log, 'w', encoding='utf-8') as f:
            f.write('[I] [wwe2k14][memunbound] heap block 0x0BD10000 bytes at guest virtual 0x40000000 (the physical stub)\n')
            f.write('[I] [wwe2k14][heapgrow] overflow heap 56: 128 MB of guest virtual memory at 0x77000000\n')
        heaps = snap_mem.heap_ranges_from_log([log])
        check(heaps == [(PHYS, 0x20000000), (VIRT, 0x0BD10000), (0x77000000, 129 << 20)], 'det: log ranges %r' % heaps)
        p_virt, p_virt2, p_phys = struct.pack('>I', VIRT + 0x40), struct.pack('>I', VIRT + 0x80), struct.pack('>I', PHYS + 4)
        check(det_cross.is_heap_pointer(p_phys) and not det_cross.is_heap_pointer(p_virt), 'det: no log = physical view only')
        check(det_cross.is_heap_pointer(p_virt, heaps) and det_cross.is_heap_pointer(struct.pack('>I', 0x77000010), heaps),
              'det: the log\'s heap ranges are heap pointers')
        check(not det_cross.is_heap_pointer(struct.pack('>I', 0x40000000 + 0x0BD10000), heaps), 'det: past the block')
        cls = det_cross.classify({1: [p_virt]}, {1: [p_virt2]}, 1, 0, True, heaps, heaps)
        check(cls is not None and cls.startswith('layout'), 'det: a moved virtual pointer is layout: %r' % cls)
        cls = det_cross.classify({1: [p_virt]}, {1: [p_virt2]}, 1, 0, True)
        check(cls is not None and cls.startswith('value'), 'det: without the log it stays a value: %r' % cls)

        # 4. the C++ writer's encoder (tools/tests/snapshot_ranges_test.cpp --forge).
        if forged:
            with open(forged, 'rb') as f:
                head = f.read(snap_mem.HEADER_BYTES)
            check(head == snap_mem.encode_header([(PHYS, 0x20000), (VIRT, 0x10000)]), 'forged: header bytes equal')
            hf = snap_mem.HeapFile(forged)
            for a in (PHYS, PHYS + 0x1FFFC, VIRT, VIRT + 0xABC, VIRT + 0xFFFC):
                check(hf.u32(a) == a, 'forged: word 0x%08X = %r' % (a, hf.u32(a)))
            check(hf.u32(VIRT + 0x10000) is None, 'forged: past the last range')
            hf.close()
    finally:
        gc.collect()  # the readers' maps close with their objects (Windows keeps a mapped file)
        shutil.rmtree(tmp, ignore_errors=True)
    if FAILS:
        print('SNAP MEM UNIT FAILED (%d)' % len(FAILS))
        return 1
    print('SNAP MEM UNIT PASSED')
    return 0


if __name__ == '__main__':
    sys.exit(main())
