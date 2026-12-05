// wwe2k14 - S112 MEMPROBE (docs\research\s112\MEMPROBE.md): the answer of the game's ranged free-memory probe (sub_8225ED80, reached
// through sub_8225F628 from every character build's spec-power component, sub_825AB5E0) worked out from the free page runs of the
// parent physical heap, instead of measured by allocating and freeing ~27 blocks (each a host commit, each free a GPU invalidation
// pass, with the game's 255 window locks held meanwhile). Pure logic, no SDK includes; the SDK side (the page runs and the range the
// SDK would search) is src\native_mem_probe_room.h. Unit test: tools\tests\native_mem_probe_test.cpp checks Answer against a page-
// for-page model of the SDK's top-down search (BaseHeap::AllocRange) driven by the S100 probe's own sequence (native_mem_probe.h Run).
//
// What the probe measures (native_mem_probe.h Run, the game's order):
//   pass 1: 1 MB blocks (64 KB aligned) kept until one fails, then 64 KB blocks until one fails; out[1] = (n1MB * 16 + n64KB) << 16
//           when the 64 KB loop fails; a loop that reaches its cap (512 / 16) leaves out[1] at 0;
//   pass 2 (after freeing them all): out[0] = the largest 64 KB multiple that fits, up to 481 MB.
// The SDK places each block top-down at the highest 64 KB-aligned base whose pages are all free, inside the page range it searches.
// So in each free run [first, last] (clipped to that range) the 1 MB blocks stack down from the top, contiguous and aligned, and the
// 64 KB pass fills what is left below the lowest one (above the top one fewer than 64 KB remain). The largest fitting block of a run
// starts at its first aligned page. Every count follows from the runs; nothing is allocated.
#pragma once

#include <cstddef>
#include <cstdint>

namespace wwe2k14::native_mem_probe {

inline constexpr uint32_t kUnitBytes = 0x10000u;  // the probe's 64 KB unit (its alignment and its pass-2 step)
inline constexpr uint32_t kBigCap = 512u, kSmallCap = 16u;  // pass 1's loop caps (the game's)
inline constexpr uint32_t kMaxSearchUnits = 481u * 16u;     // pass 2's ceiling: 480 MB + the 1 MB refinement (Run's kMaxUnits)

// One run of free pages of the parent physical heap, page numbers inclusive.
struct FreeRun {
  uint32_t first = 0, last = 0;
};

// The search the probe's allocations would reach, in pages of the parent heap (BaseHeap::AllocRange's own terms).
struct Shape {
  uint32_t low_page = 0, high_page = 0;  // the inclusive page range the SDK searches
  uint32_t stride = 16;                  // the 64 KB alignment in pages: a block starts on a multiple of it
  uint32_t mb_pages = 256;                  // a 1 MB block in pages
  uint32_t unit_pages = 16;                 // a 64 KB block in pages (pass 2's unit)
  uint32_t max_units = kMaxSearchUnits;  // the most 64 KB units a request may ask and still reach the search
  bool big_reaches = true;               // a 1 MB request reaches the search (not refused by the fast fail first)
  bool small_reaches = true;             // a 64 KB request reaches it
};

// The two words the probe writes: out[0] (the largest block, bytes) and out[1] (pass 1's count word).
struct Room {
  uint32_t largest = 0, counted = 0;
};

// The block sizes must be whole multiples of the alignment (true for 4 KB and 64 KB pages): the stacking rule above needs it.
inline bool ShapeOk(const Shape& s) {
  return s.stride && s.mb_pages && s.unit_pages && s.mb_pages % s.stride == 0 && s.unit_pages % s.stride == 0 && s.low_page <= s.high_page;
}

inline uint64_t AlignUpPages(uint64_t v, uint64_t a) { return (v + a - 1) / a * a; }

// How many blocks of `pages` the top-down search stacks into the free pages [first, last]; *lowest = the base of the last one.
inline uint32_t Stack(uint32_t first, uint32_t last, uint32_t pages, uint32_t stride, uint32_t* lowest) {
  const uint64_t end = uint64_t(last) + 1, lo = AlignUpPages(first, stride);
  if (end < pages) return 0;
  const uint64_t top = (end - pages) / stride * stride;
  if (top < lo) return 0;
  const uint64_t n = (top - lo) / pages + 1;
  if (lowest) *lowest = uint32_t(top - uint64_t(pages) * (n - 1));
  return uint32_t(n);
}

// The probe's answer from the free runs inside (or overlapping) the searched range. Runs may come in any order.
inline Room Answer(const Shape& s, const FreeRun* runs, size_t count) {
  Room room;
  if (!ShapeOk(s)) return room;
  uint64_t n1 = 0, n2 = 0;
  uint64_t best = 0;
  for (size_t i = 0; i < count; ++i) {
    uint32_t first = runs[i].first, last = runs[i].last;
    if (last < s.low_page || first > s.high_page || last < first) continue;
    if (first < s.low_page) first = s.low_page;
    if (last > s.high_page) last = s.high_page;
    const uint64_t lo = AlignUpPages(first, s.stride);
    if (uint64_t(last) + 1 > lo) {
      const uint64_t units = (uint64_t(last) + 1 - lo) / s.unit_pages;
      if (units > best) best = units;
    }
    uint32_t rest_last = last;
    bool rest = true;
    if (s.big_reaches) {
      uint32_t lowest = 0;
      const uint32_t c = Stack(first, last, s.mb_pages, s.stride, &lowest);
      n1 += c;
      if (c) {
        rest = lowest > first;
        rest_last = lowest - 1;
      }
    }
    if (s.small_reaches && rest) n2 += Stack(first, rest_last, s.unit_pages, s.stride, nullptr);
  }
  room.largest = uint32_t((best < s.max_units ? best : s.max_units) * kUnitBytes);
  // Pass 1, as Run: the 1 MB loop fails unless it reaches its cap; only then does the 64 KB loop run, and only its failure writes.
  const uint64_t big_done = s.big_reaches ? n1 : 0;
  if (big_done < kBigCap) {
    const uint64_t small_done = s.small_reaches ? (n2 < kSmallCap ? n2 : kSmallCap) : 0;
    if (small_done < kSmallCap) room.counted = uint32_t(((big_done << 4) + small_done) << 16);
  }
  return room;
}

}  // namespace wwe2k14::native_mem_probe
