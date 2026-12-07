// heap_free_check.hooks.cpp: the strong definitions of heap_free_check.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of heap_free_check.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "heap_free_check.h"

//@ hook_units: mark replaces=1 wrap=0 lines=22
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
