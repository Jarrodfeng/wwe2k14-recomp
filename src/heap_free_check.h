// wwe2k14 - S113 diagnostic (DEV ONLY, log only, default off): --wwe2k14_heap_free_check. Before the game's CYMem free sub_82C2E808
// runs, the header of the block it is given is checked against its heap's descriptor, and the first bad frees are logged with the
// caller. Why (docs\research\s113\RECUTFREE.md, HANGSQZ.md): under --wwe2k14_mem_squeeze a CYMem free list was found corrupted twice
// (squeeze 8: heap 0 handed out a live object; squeeze 2: the free's list walk at +0xE8..+0x100 never ended), and which free broke it
// is the question. The game's free (sub_82C2E808, [C rev] CPUGROW / SNAPVIRT claims): heap = the low byte of the header's word +12
// ([buf-4]); descriptor = [0x8392FFE4] + 36 * heap, first byte +0, end +4, 16-byte cells; header at buf - 16: +0 the next block's index
// (low 28 bits), +4 the previous block's index, +8 the next free index (0 = in use), +12 the heap id (our overflow stamp in byte 1).
// A free is bad when: the heap byte is not a laid heap; the header is outside its heap or not on a cell; its index is not in [1, n);
// it is already free (+8 != 0); its next index is not in (index, n]; or its previous index is not below it. The original always runs.
#pragma once

#include <atomic>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include "dev_build.h"         // wwe2k14::IsDevBuild (the switch is DEV ONLY)
#include "native_mem_probe.h"  // wwe2k14::native_mem_probe::Ld32 (guest big-endian words)

REXCVAR_DECLARE(bool, wwe2k14_heap_free_check);

REX_EXTERN(__imp__sub_82C2E808);

namespace wwe2k14::heap_free_check {

inline constexpr uint32_t kDescTablePtr = 0x8392FFE4u;  // [this] = the CYMem descriptor table (sub_82C2E2F8 +12C)
inline constexpr uint32_t kDescStride = 36u;
inline constexpr uint32_t kHeapSlots = 64u;
inline constexpr uint32_t kIndexMask = 0x0FFFFFFFu;
inline std::atomic<uint32_t> g_bad{0};

// Why a free is bad, or nullptr. Pure over the words read.
inline const char* Problem(uint32_t buf, uint32_t heap, uint32_t lo, uint32_t hi, uint32_t w0, uint32_t w4, uint32_t w8, uint32_t* index,
                           uint32_t* cells) {
  *index = 0;
  *cells = 0;
  if (heap >= kHeapSlots) return "heap byte past the 64 slots";
  if (!lo || hi <= lo) return "heap not laid";
  const uint32_t hdr = buf - 16u;
  if (hdr < lo || hdr >= hi) return "header outside its heap";
  if ((hdr - lo) & 15u) return "header not on a cell";
  *index = (hdr - lo) >> 4;
  *cells = (hi - lo) >> 4;
  if (*index < 1 || *index >= *cells) return "index not in [1, n)";
  if (w8 != 0) return "already free (+8 != 0): a double free";
  const uint32_t next = w0 & kIndexMask;
  if (next <= *index || next > *cells) return "next index not in (index, n]";
  if (w4 >= *index) return "previous index not below the block";
  return nullptr;
}

}  // namespace wwe2k14::heap_free_check

REX_HOOK_RAW(sub_82C2E808) {
  namespace hfc = wwe2k14::heap_free_check;
  namespace mp = wwe2k14::native_mem_probe;
  const uint32_t buf = ctx.r3.u32;
  static const bool dev = wwe2k14::IsDevBuild();  // a +dev build (the switch is DEV ONLY; a release build never reads it)
  if (buf >= 16u && dev && REXCVAR_GET(wwe2k14_heap_free_check)) {
    const uint32_t w0 = mp::Ld32(base, buf - 16u), w4 = mp::Ld32(base, buf - 12u), w8 = mp::Ld32(base, buf - 8u);
    const uint32_t w12 = mp::Ld32(base, buf - 4u);
    const uint32_t heap = w12 & 0xFFu;
    const uint32_t d = mp::Ld32(base, hfc::kDescTablePtr) + hfc::kDescStride * (heap < hfc::kHeapSlots ? heap : 0u);
    const uint32_t lo = mp::Ld32(base, d), hi = mp::Ld32(base, d + 4u);
    uint32_t index = 0, cells = 0;
    if (const char* why = hfc::Problem(buf, heap, lo, hi, w0, w4, w8, &index, &cells)) {
      const uint32_t n = hfc::g_bad.fetch_add(1, std::memory_order_relaxed) + 1;
      if (n <= 24 || n % 1000 == 0)
        REXLOG_WARN("[wwe2k14][heapfree] bad free #{}: {}: block 0x{:08X} heap {} (word +12 0x{:08X}) range 0x{:08X}-0x{:08X} index {} of {}; "
                    "header +0 0x{:08X} +4 0x{:08X} +8 0x{:08X}; caller lr 0x{:08X} r1 0x{:08X}",
                    n, why, buf, heap, w12, lo, hi, index, cells, w0, w4, w8, uint32_t(ctx.lr), ctx.r1.u32);
    }
  }
  __imp__sub_82C2E808(ctx, base);
}
