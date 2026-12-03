"""S113 SNAPVIRT: read a heap snapshot (logs/snap_RUN_NAME_H.bin, src/scenario.h SnapshotTick) by guest address, wherever
the game's heaps were. The one reader of the file's form: tools/menus/snap_read.py, pointer_scan.py, flow_dump.py (and
flow_graph.py through it), snap_find.py, tools/analysis/lua_global.py and char_relations.py map addresses through it.

Two forms of the file:
  ranged (S113 on)  a 64 KB header, then the bytes of each guest range back to back (src/snapshot_ranges.h EncodeHeader):
                    +0 8 bytes 'W14SNAPH', +8 u32 version 1, +12 u32 range count N, +16 u32 header bytes (data start),
                    +32 + 24 * i: u32 guest start, u32 0, u64 length, u64 file offset (little-endian: ours). The writer
                    puts the physical view 0xA0000000..0xC0000000 first, then every CYMem heap range outside it (the heap
                    block in guest virtual memory under --wwe2k14_mem_unbound, the overflow heaps), merged.
  old               the 512 MB of 0xA0000000..0xC0000000 raw, no header (snapshots taken before S113 SNAPVIRT).
Guest bytes stay big-endian. Raw dumps are game memory: local only, never committed.

det_cross.py (raw det dumps carry no ranges) takes the heap ranges from the run's log: heap_ranges_from_log.
"""
import mmap
import os
import re
import struct

MAGIC = b'W14SNAPH'
VERSION = 1
PHYS_LO, PHYS_HI = 0xA0000000, 0xC0000000
PHYS_RANGES = [(PHYS_LO, PHYS_HI - PHYS_LO)]
HEADER_BYTES = 0x10000
ENTRY_AT, ENTRY_BYTES = 32, 24


def parse_header(head, file_size):
    """[(guest start, length, file offset)] of a heap file from its first bytes; the old form is one range at
    0xA0000000 as long as the file."""
    if bytes(head[:8]) != MAGIC:
        return [(PHYS_LO, file_size, 0)]
    version, n, data_at = struct.unpack_from('<III', head, 8)
    if version != VERSION:
        raise ValueError('heap snapshot version %d (this reader knows %d)' % (version, VERSION))
    if ENTRY_AT + ENTRY_BYTES * n > min(data_at, len(head)):
        raise ValueError('heap snapshot header: %d ranges do not fit its %d bytes' % (n, data_at))
    out = []
    for i in range(n):
        start, _zero, length, off = struct.unpack_from('<IIQQ', head, ENTRY_AT + ENTRY_BYTES * i)
        if off < data_at or off + length > file_size:
            raise ValueError('heap snapshot range %d (0x%08X, %d bytes at %d) is past the file\'s end (%d)'
                             % (i, start, length, off, file_size))
        out.append((start, length, off))
    return out


def read_ranges(path):
    with open(path, 'rb') as f:
        return parse_header(f.read(HEADER_BYTES), os.path.getsize(path))


def encode_header(ranges):
    """The header for [(guest start, length)], as src/snapshot_ranges.h EncodeHeader writes it."""
    h = bytearray(HEADER_BYTES)
    h[0:8] = MAGIC
    struct.pack_into('<III', h, 8, VERSION, len(ranges), HEADER_BYTES)
    off = HEADER_BYTES
    for i, (start, length) in enumerate(ranges):
        struct.pack_into('<IIQQ', h, ENTRY_AT + ENTRY_BYTES * i, start, 0, length, off)
        off += length
    return bytes(h)


def write_heap_file(path, pieces):
    """A ranged heap file from [(guest start, bytes)] (forged dumps for units)."""
    with open(path, 'wb') as f:
        f.write(encode_header([(s, len(b)) for s, b in pieces]))
        for _, b in pieces:
            f.write(b)


def in_ranges(u, ranges):
    """u inside any (start, length[, offset]) range."""
    return any(r[0] <= u < r[0] + r[1] for r in ranges)


class HeapFile:
    """One heap snapshot, read by guest address. .ranges = [(guest start, length, file offset)]; .m = the file's bytes
    (mmap: .find and slices work)."""

    def __init__(self, path):
        self.path = path
        self.f = open(path, 'rb')
        size = os.fstat(self.f.fileno()).st_size
        self.m = mmap.mmap(self.f.fileno(), 0, access=mmap.ACCESS_READ) if size else b''
        self.ranges = parse_header(self.m[:HEADER_BYTES], size)

    def offset_of(self, a, n=1):
        """File offset of guest [a, a + n), or None when no range holds all of it."""
        for start, length, off in self.ranges:
            if start <= a and a + n <= start + length:
                return off + (a - start)
        return None

    def address_of(self, off):
        """Guest address of a file offset, or None (the header, or past the data)."""
        for start, length, o in self.ranges:
            if o <= off < o + length:
                return start + (off - o)
        return None

    def bytes(self, a, n):
        o = self.offset_of(a, n)
        return None if o is None else self.m[o:o + n]

    def u32(self, a):
        b = self.bytes(a, 4)
        return None if b is None else struct.unpack('>I', b)[0]

    def contains(self, a):
        return self.offset_of(a) is not None

    def words(self, rng, dtype='>u4'):
        """A numpy view of one range (start, length, offset) as big-endian words of dtype's width."""
        import numpy as np
        start, length, off = rng
        width = np.dtype(dtype).itemsize
        return np.memmap(self.path, dtype=dtype, mode='r', offset=off, shape=(length // width,))

    def close(self):
        if isinstance(self.m, mmap.mmap):
            self.m.close()
        self.f.close()


# The run log's heap lines (src/mem_unbound.h: the heap block; src/cpu_heap_overflow.h: each overflow heap). Their wording is
# read here: a change to either line's text must change these patterns.
LOG_BLOCK = re.compile(r'\[memunbound\] heap block 0x([0-9A-Fa-f]+) bytes at guest virtual 0x([0-9A-Fa-f]+)')
LOG_OVERFLOW = re.compile(r'\[heapgrow\] overflow heap \d+: (\d+) MB of guest virtual memory at 0x([0-9A-Fa-f]+)')


def heap_ranges_from_log(paths):
    """[(start, length)] where a run's CYMem objects can live: the physical view, then the heap block and every overflow
    heap its log names (an overflow heap's MB count is rounded down in the line: one MB is added)."""
    out = list(PHYS_RANGES)
    for p in paths or []:
        if not p or not os.path.exists(p):
            continue
        with open(p, encoding='utf-8', errors='replace') as f:
            for line in f:
                m = LOG_BLOCK.search(line)
                if m:
                    out.append((int(m.group(2), 16), int(m.group(1), 16)))
                    continue
                m = LOG_OVERFLOW.search(line)
                if m:
                    out.append((int(m.group(2), 16), (int(m.group(1)) + 1) << 20))
    return out
