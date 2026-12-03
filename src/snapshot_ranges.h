#pragma once
// S113 SNAPVIRT: which guest ranges the heap snapshot (src/scenario.h SnapshotTick, logs/snap_NNN_NAME_H.bin) holds, and the
// range table at the head of that file. Pure inline: no hook, no cvar, no static (unit: tools/tests/snapshot_ranges_test.cpp).
//
// Why: the game's CPU objects live in its CYMem heaps. On the console layout the heap block sits in the physical view
// 0xA0000000..0xC0000000, the one range the snapshot used to hold; under --wwe2k14_mem_unbound the block is in guest virtual
// memory (0x4xxxxxxx) and the overflow heaps are laid over more of it, so a dump of the physical view alone loses them.
// The structure: the snapshot dumps the physical view (GPU memory and the console layout's heaps, as before) and every CYMem
// heap range outside it, read from the game's own heap descriptors at dump time, and says in its header where each range is.
// The readers map a guest address through that table (tools/snapshot/snap_mem.py HeapFile); a file without the header is
// the old form (the physical view alone, from 0xA0000000).
//
// The game's heap descriptors (CYMem; addresses in docs/research/s113/CPUGROW.md): [0x8392FFE4] = the table (sub_82C2E2F8
// stores 0x8392ED70), 64 slots of 36 bytes (the boot cuts 56; 56..63 are the overflow heaps), +0 the heap's first byte, +4 its
// end (first + bytes). An unused slot is zero.
//
// The file (little-endian header, ours; guest bytes after it stay big-endian as in guest memory):
//   +0 8 bytes kMagic, +8 u32 kVersion, +12 u32 range count N, +16 u32 kHeaderBytes (where the data starts), +20..+31 zero,
//   +32 + 24 * i: u32 guest start, u32 zero, u64 length, u64 file offset. Range i's bytes follow range i-1's.
#include <algorithm>
#include <cstdint>
#include <vector>

namespace wwe2k14::snapshot_ranges {

inline constexpr uint32_t kHeapTablePtr = 0x8392FFE4u;  // [this] = the CYMem heap descriptors (sub_82C2E2F8 stores 0x8392ED70)
inline constexpr uint32_t kHeapSlots = 64;              // descriptor slots the game reserves
inline constexpr uint32_t kDescBytes = 36;              // +0 first byte, +4 end
inline constexpr uint32_t kPhysLo = 0xA0000000u;        // the physical view (64 KB pages), what the old snapshot held
inline constexpr uint64_t kPhysHi = 0xC0000000ull;
inline constexpr uint32_t kAlign = 0x10000u;            // ranges rounded out to the snapshot's 64 KB copy chunks
inline constexpr uint64_t kMaxRangeBytes = 1ull << 30;  // a descriptor wider than this is not a heap (garbage): skipped
inline constexpr uint32_t kMaxRanges = 64;
inline constexpr uint32_t kHeaderBytes = 0x10000u;
inline constexpr uint32_t kEntryAt = 32, kEntryBytes = 24;
inline constexpr uint32_t kVersion = 1;
inline constexpr char kMagic[8] = {'W', '1', '4', 'S', 'N', 'A', 'P', 'H'};

struct Range {
  uint32_t start = 0;
  uint64_t end = 0;  // exclusive
};

// The ranges the heap snapshot holds: the physical view first, then every heap range outside it, rounded out to 64 KB,
// sorted and merged. read(address) returns the guest word (0 when it cannot be read).
template <class Read>
std::vector<Range> HeapRanges(Read read) {
  std::vector<Range> out{{kPhysLo, kPhysHi}};
  const uint32_t table = read(kHeapTablePtr);
  if (table < 0x10000u) return out;
  std::vector<Range> extra;
  for (uint32_t i = 0; i < kHeapSlots; ++i) {
    const uint32_t first = read(table + kDescBytes * i), end = read(table + kDescBytes * i + 4);
    if (first < 0x10000u || end <= first || uint64_t(end - first) > kMaxRangeBytes) continue;
    const Range r{first & ~(kAlign - 1), (uint64_t(end) + kAlign - 1) & ~uint64_t(kAlign - 1)};
    if (r.start >= kPhysLo && r.end <= kPhysHi) continue;  // already in the physical view's range
    extra.push_back(r);
  }
  std::sort(extra.begin(), extra.end(), [](const Range& a, const Range& b) { return a.start < b.start; });
  std::vector<Range> merged;
  for (const Range& r : extra) {
    if (!merged.empty() && r.start <= merged.back().end)
      merged.back().end = std::max(merged.back().end, r.end);
    else
      merged.push_back(r);
  }
  for (const Range& r : merged) {
    if (out.size() >= kMaxRanges) break;
    out.push_back(r);
  }
  return out;
}

inline void Put32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
  for (int k = 0; k < 4; ++k) b[at + k] = uint8_t(v >> (8 * k));
}
inline void Put64(std::vector<uint8_t>& b, size_t at, uint64_t v) {
  for (int k = 0; k < 8; ++k) b[at + k] = uint8_t(v >> (8 * k));
}

// The file's header for these ranges (kHeaderBytes long); the data follows it in the same order.
inline std::vector<uint8_t> EncodeHeader(const std::vector<Range>& ranges) {
  std::vector<uint8_t> h(kHeaderBytes, 0);
  const uint32_t n = uint32_t(std::min<size_t>(ranges.size(), kMaxRanges));
  for (int k = 0; k < 8; ++k) h[k] = uint8_t(kMagic[k]);
  Put32(h, 8, kVersion);
  Put32(h, 12, n);
  Put32(h, 16, kHeaderBytes);
  uint64_t off = kHeaderBytes;
  for (uint32_t i = 0; i < n; ++i) {
    const uint64_t length = ranges[i].end - ranges[i].start;
    Put32(h, kEntryAt + kEntryBytes * i, ranges[i].start);
    Put64(h, kEntryAt + kEntryBytes * i + 8, length);
    Put64(h, kEntryAt + kEntryBytes * i + 16, off);
    off += length;
  }
  return h;
}

}  // namespace wwe2k14::snapshot_ranges
