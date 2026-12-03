// wwe2k14 - S113 GPUGROW (docs\research\s113\GPUGROW.md): every GPU (physical) window is ELASTIC. Pure logic, no SDK includes (unit test
// tools\tests\gpu_window_overflow_test.cpp); the hook, the cvar and the log line are in src\gpu_window_overflow.h.
//
// How the game serves a window allocation (all [C] from the listings; addresses in GPUGROW.md "What I read"):
// - The title allocator sub_8225FB30 hands every physical request to sub_8225F650 (r3 size, r4 attrs) under the request id's lock
//   and the window's lock, and returns its result as it is. sub_8225F650 picks the window (the per-id word at 0x836EE438 + 40 id, or
//   the thread's current id when that word is -1), asks sub_822616C0 for the size inside the window's [min, max) (table 0x836F0C30,
//   60-byte entries, +4 / +8) with the alignment of attrs bits 24..27 and the protect word of attrs bits 28..29, frees the block when
//   its 29-bit address lies below the window's min (+AC), and returns 0 when the window is full: a 360 budget, unchecked by its callers.
// - Everything that later touches the block goes by its ADDRESS, never by the window's range: the free sub_8225F778 (the window
//   lookup sub_8225F590 there is called and its answer dropped), the size query sub_82261730 (MmQueryAllocationSize), and the mode
//   re-cut sub_8225F410 only rewrites the table's ranges (it frees nothing). The physical heap is the one arbiter of which pages are
//   taken.
// - The pool is [[0x836EE410], [0x836EE410] + [0x836EE418]) (window 55's max is that sum, sub_8225F2F8 +F4). It is read at run time:
//   lane CPUOUT grows it.
// The elastic rule: when the window cannot hold the request, the same request is served from the whole pool (the SDK searches top down,
// so it lands at the top: window 55, the pool's remainder, first). The window stays the first choice, so its layout and the room the
// game reads with its free-room probe (sub_8225F628 -> sub_8225ED80, which allocates through sub_822616C0 directly) keep the game's
// meaning; only an allocation that would have failed changes. Below the pool is not the windows' memory (the GPU writeback block, the
// game's other physical allocations): never used.
#pragma once

#include <atomic>
#include <cstdint>

namespace wwe2k14::gpu_window_overflow {

inline constexpr uint32_t kPoolStartWord = 0x836EE410u;  // written by sub_8225F0F0 +180
inline constexpr uint32_t kPoolSizeWord = 0x836EE418u;   // written by sub_8225F0F0 +184
inline constexpr uint32_t kIdWindowWords = 0x836EE438u;  // per id: its window, or -1 = the thread's current id (sub_8225F650 +24..+40)
inline constexpr uint32_t kIdWindowStride = 40u;
inline constexpr uint32_t kProtectWords = 0x835DDB3Cu;  // protect word per attrs bits 28..29 (sub_8225F650 +8C)
inline constexpr uint32_t kPhysMask = 0x1FFFFFFFu;      // the 29-bit physical address the game compares (+AC)
inline constexpr uint32_t kPhysTop = 0x20000000u;
inline constexpr uint32_t kZeroBit = 0x40000000u;  // attrs bit 30: zero the block (+F8)

// The request id: attrs bits 16..23 (sub_8225F650 reads the attrs' second byte, +24).
inline uint32_t IdOf(uint32_t attrs) { return (attrs >> 16) & 0xFFu; }

// The alignment sub_8225EA80 returns for attrs: f = bits 24..27; 1 << f for f 2..15, 4096 for f 0 and 1.
inline uint32_t AlignOf(uint32_t attrs) {
  const uint32_t f = (attrs >> 24) & 15u;
  return f >= 2 ? (1u << f) : 4096u;
}

// The address of the protect word sub_8225F650 passes (rotl(attrs, 6) & 12 = attrs bits 28..29 times 4).
inline uint32_t ProtectWordOf(uint32_t attrs) { return kProtectWords + ((attrs >> 26) & 12u); }

// How the block is zeroed (+F8..+124): none without bit 30; the vector memset sub_822619D8 unless attrs bits 28..29 are 1, then the
// plain memset sub_82C79530.
enum class Zero : uint8_t { kNone = 0, kVector = 1, kPlain = 2 };
inline Zero ZeroOf(uint32_t attrs) {
  if (!(attrs & kZeroBit)) return Zero::kNone;
  return ((attrs >> 28) & 3u) != 1u ? Zero::kVector : Zero::kPlain;
}

// The range the overflow searches: the pool as the game cut it (window 55's convention: min = start, max = start + size).
struct Range {
  bool ok = false;
  uint32_t lo = 0, hi = 0;
};
inline Range PoolRange(uint32_t start, uint32_t size) {
  Range r;
  if (!size || start >= kPhysTop || size > kPhysTop - start) return r;  // not cut yet, or not a physical range
  r.ok = true;
  r.lo = start;
  r.hi = start + size;
  return r;
}

// sub_8225F650's own check (+AC), against the pool's start: a block whose 29-bit address lies below it is given back.
inline bool Accept(uint32_t address, uint32_t lo) { return address && (address & kPhysMask) >= lo; }

// One info line the first time each window overflows: Mark answers true once per window (64 slots; ids above 63 share the last).
struct Seen {
  std::atomic<uint64_t> bits{0};
  bool Mark(uint32_t window) {
    const uint64_t bit = uint64_t(1) << (window < 63u ? window : 63u);
    return !(bits.fetch_or(bit, std::memory_order_relaxed) & bit);
  }
};

}  // namespace wwe2k14::gpu_window_overflow
