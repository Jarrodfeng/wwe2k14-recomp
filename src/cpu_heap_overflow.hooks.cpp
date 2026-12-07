// cpu_heap_overflow.hooks.cpp: the strong definitions of cpu_heap_overflow.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of cpu_heap_overflow.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "cpu_heap_overflow.h"

//@ hook_units: mark replaces=1 wrap=0 lines=47
// sub_82C2D8C0: inside an overflow retry this thread's heap is the overflow heap being asked; otherwise the game's answer.
REX_HOOK_RAW(sub_82C2D8C0) {
  if (wwe2k14::cpu_heap_overflow::t_heap_override >= 0) {
    ctx.r3.u64 = uint32_t(wwe2k14::cpu_heap_overflow::t_heap_override);
    return;  // SKIP-ORIGINAL: only inside an overflow retry, which runs only with --wwe2k14_mem_unbound on
  }
  __imp__sub_82C2D8C0(ctx, base);
}

// sub_82C2F718 (r3 bytes, r4 alignment, r5 tag): the original (its inner sub_82C2F5A8 does not retry on its own), then the retry
// of the whole aligned allocation in the overflow heaps (switch on only).
// TWICE-ORIGINAL: a 0 from a full elastic heap is asked again in the overflow heaps (cpu_heap_overflow::Retry)
REX_HOOK_RAW(sub_82C2F718) {
  namespace cho = wwe2k14::cpu_heap_overflow;
  const cho::Ask ask{ctx.r3.u64, ctx.r4.u64, ctx.r5.u64, cho::AlignedBytes(ctx.r3.u32, ctx.r4.u32),
                     cho::AlignedUnits(ctx.r3.u32, ctx.r4.u32)};
  const bool grow = REXCVAR_GET(wwe2k14_mem_unbound);
  {
    cho::InnerTry inner;
    __imp__sub_82C2F718(ctx, base);
  }
  if (grow) cho::Retry(ctx, base, __imp__sub_82C2F718, ask);
}

// sub_82C2EA70 (r3 = the first heap re-cut; it resets heaps r3..54): names them for the sub_82C2DC88 hook (switch on only).
REX_HOOK_RAW(sub_82C2EA70) {
  namespace cho = wwe2k14::cpu_heap_overflow;
  const cho::ReleaseRange range(REXCVAR_GET(wwe2k14_mem_unbound), ctx.r3.u32, cho::kCommonHeap);
  __imp__sub_82C2EA70(ctx, base);
}

// sub_82C2F000 (r3..r4 = the heaps re-cut, 22..43): names them for the sub_82C2DC88 hook (switch on only). When r4 is heap 55 it
// hands the whole re-cut to sub_82C2EA70 (+2C..+3C) before its own sub_82C2DC88, and that hook names the heaps.
REX_HOOK_RAW(sub_82C2F000) {
  namespace cho = wwe2k14::cpu_heap_overflow;
  const cho::ReleaseRange range(REXCVAR_GET(wwe2k14_mem_unbound) && ctx.r4.u32 != cho::kRestHeap, ctx.r3.u32, ctx.r4.u32);
  __imp__sub_82C2F000(ctx, base);
}

// sub_82C2DC88 (called only by the two re-cuts, first thing): the original enters the 64 heap locks; then, inside a re-cut hook's
// range, the overflow blocks of the heaps being reset are freed under them.
REX_HOOK_RAW(sub_82C2DC88) {
  namespace cho = wwe2k14::cpu_heap_overflow;
  __imp__sub_82C2DC88(ctx, base);
  if (cho::t_release_first >= 0)
    wwe2k14::cpu_heap_overflow::Release(ctx, base, uint32_t(cho::t_release_first), uint32_t(cho::t_release_last));
}
