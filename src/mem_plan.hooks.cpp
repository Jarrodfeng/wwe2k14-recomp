// mem_plan.hooks.cpp: the strong definitions of mem_plan.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of mem_plan.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "mem_plan.h"

//@ hook_units: mark replaces=1 wrap=0 lines=36
REX_HOOK_RAW(sub_8225F0F0) {
  namespace plan_ns = wwe2k14::mem_plan;
  namespace mp = wwe2k14::native_mem_probe;
  // SKIP-ORIGINAL: Boot ran the original itself (src\mem_unbound.h Boot calls __imp__sub_8225F0F0 once on the path that returns true)
  if (wwe2k14::mem_unbound::Boot(ctx, base)) return;
  if (!REXCVAR_GET(wwe2k14_mem_plan)) {
    __imp__sub_8225F0F0(ctx, base);
    return;
  }
  const uint32_t out = ctx.r4.u32;
  auto rd = [&](uint32_t a, uint32_t* v) {
    *v = mp::Ld32(base, a);
    return true;
  };
  auto wr = [&](uint32_t a, uint32_t v) { mp::St32(base, a, v); };
  const plan_ns::Plan plan = plan_ns::Apply(rd, wr, ctx.r3.u32);
  __imp__sub_8225F0F0(ctx, base);
  if (!plan.ok) {
    REXLOG_WARN("[wwe2k14][memplan] every budget left at the game's sizes: {}", plan.why);
    return;
  }
  const uint32_t block_granted = mp::Ld32(base, out + 4);
  const uint32_t span_granted = mp::Ld32(base, plan_ns::kSpanGranted);
  if (block_granted < plan.block_to || span_granted < plan.span_to) {
    plan_ns::Restore(wr, plan);
    REXLOG_WARN("[wwe2k14][memplan] heap block asked 0x{:08X} granted 0x{:08X}, window span asked 0x{:08X} granted 0x{:08X}: every "
                "budget put back at the game's sizes",
                plan.block_to, block_granted, plan.span_to, span_granted);
    return;
  }
  REXLOG_INFO("[wwe2k14][memplan] {}; {} words in {} tables; heap block 0x{:08X} -> 0x{:08X} at 0x{:08X} (+{} KB), window span "
              "0x{:08X} -> 0x{:08X} at 0x{:08X} (+{} KB); {} KB left free above 0x01000000",
              plan_ns::Describe(), plan.words, plan_ns::kTableCount, plan.block_from, plan.block_to, mp::Ld32(base, out),
              plan.heap_added_kb, plan.span_from, plan.span_to, mp::Ld32(base, plan_ns::kSpanBase), plan.window_added_kb,
              plan.free_kb);
}
