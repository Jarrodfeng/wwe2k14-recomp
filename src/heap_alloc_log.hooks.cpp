// heap_alloc_log.hooks.cpp: the strong definitions of heap_alloc_log.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of heap_alloc_log.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "heap_alloc_log.h"

//@ hook_units: mark replaces=1 wrap=0 lines=23
// sub_82C2DCD8 (r3 = bytes, r4 = tag): the original, the overflow retry of a full heap (S113 CPUGROW, src\cpu_heap_overflow.h;
// --wwe2k14_mem_unbound), then the log (its switch on only).
// TWICE-ORIGINAL: a 0 from a full elastic heap is asked again in the overflow heaps (cpu_heap_overflow::Retry)
REX_HOOK_RAW(sub_82C2DCD8) {
  const uint32_t bytes = ctx.r3.u32, tag = ctx.r4.u32, caller = uint32_t(ctx.lr);
  const wwe2k14::cpu_heap_overflow::Ask ask{ctx.r3.u64, ctx.r4.u64, ctx.r5.u64, bytes};
  const bool grow = REXCVAR_GET(wwe2k14_mem_unbound);
  __imp__sub_82C2DCD8(ctx, base);
  if (grow) wwe2k14::cpu_heap_overflow::Retry(ctx, base, __imp__sub_82C2DCD8, ask);
  wwe2k14::heap_alloc_log::After(ctx, base, 'A', bytes, tag, caller);
}

// sub_82C2F5A8 (r3 = 16-byte units, r4 = tag): the original, the overflow retry of a full heap (not inside sub_82C2F718's first try:
// that one is retried whole), then the log (its switch on only).
// TWICE-ORIGINAL: a 0 from a full elastic heap is asked again in the overflow heaps (cpu_heap_overflow::Retry)
REX_HOOK_RAW(sub_82C2F5A8) {
  const uint32_t units = ctx.r3.u32, tag = ctx.r4.u32, caller = uint32_t(ctx.lr);
  const wwe2k14::cpu_heap_overflow::Ask ask{ctx.r3.u64, ctx.r4.u64, ctx.r5.u64, wwe2k14::cpu_heap_overflow::UnitBytes(units)};
  const bool grow = REXCVAR_GET(wwe2k14_mem_unbound);
  __imp__sub_82C2F5A8(ctx, base);
  if (grow) wwe2k14::cpu_heap_overflow::Retry(ctx, base, __imp__sub_82C2F5A8, ask);
  wwe2k14::heap_alloc_log::After(ctx, base, 'B', units * 16u, tag, caller);
}
