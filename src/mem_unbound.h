// wwe2k14 - S113 CPUOUT (docs\research\s113\CPUOUT.md): the unbound layout's boot step. The one sub_8225F0F0 hook (src\mem_plan.h)
// calls Boot first; when it returns false the hook runs the console path (S110 REPLAN) exactly as before. The plan, the addresses and
// the why are in src\mem_unbound_core.h.
// --wwe2k14_mem_unbound (default on): the CYMem heap block in guest virtual memory, pool 1 over the physical memory it gave back.
// Off: the console layout (the backup). --wwe2k14_mem_squeeze=N (test only, ignored when unbound is off): the game's budgets / N.
#pragma once

#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include "mem_unbound_core.h"
#include "native_mem_probe.h"  // wwe2k14::native_mem_probe::Ld32 / St32 (guest big-endian words)

REXCVAR_DECLARE(bool, wwe2k14_mem_unbound);
REXCVAR_DECLARE(int64_t, wwe2k14_mem_squeeze);

REX_EXTERN(__imp__sub_8225F0F0);

namespace wwe2k14::mem_unbound {

// sub_8225F0F0 (r3 = the memory config block 0x8392479C, r4 = the out block: +0 the heap block's address, +4 its size) in the unbound
// layout. Returns true when it ran the original; false = nothing written and the original not run (switch off, a check failed, or no
// guest virtual room): the caller runs the console path.
inline bool Boot(PPCContext& ctx, uint8_t* base) {
  if (!REXCVAR_GET(wwe2k14_mem_unbound)) return false;
  namespace mp = wwe2k14::native_mem_probe;
  const uint32_t cfg = ctx.r3.u32, out = ctx.r4.u32;
  auto rd = [&](uint32_t a, uint32_t* v) {
    *v = mp::Ld32(base, a);
    return true;
  };
  auto wr = [&](uint32_t a, uint32_t v) { mp::St32(base, a, v); };
  const Plan plan = Decide(rd, cfg, SqueezeOf(REXCVAR_GET(wwe2k14_mem_squeeze)));
  if (!plan.ok) {
    REXLOG_WARN("[wwe2k14][memunbound] the console layout kept: {}", plan.why);
    return false;
  }
  // The block from the 64 KB-page virtual heap (0x40000000..0x7F000000): CPU memory only, committed now (the game writes heap headers
  // into it at once, sub_82C2E2F8). Below 0x40000000 it would fail the pointer checks of ours that take 0x40000000 as the floor of a
  // guest object (event_bus.h Readable, cam_gate.h ScenePtrValid, runin.h, flow_probe.h).
  rex::memory::BaseHeap* heap = REX_KERNEL_MEMORY()->LookupHeapByType(false, 0x10000);
  uint32_t block = 0;
  if (!heap || !heap->Alloc(plan.block_bytes, 0x10000, rex::memory::kMemoryAllocationReserve | rex::memory::kMemoryAllocationCommit,
                            rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite, false, &block) ||
      !block) {
    REXLOG_WARN("[wwe2k14][memunbound] the console layout kept: no {} bytes of guest virtual memory for the heap block", plan.block_bytes);
    return false;
  }
  Write(wr, cfg, plan);
  __imp__sub_8225F0F0(ctx, base);
  const uint32_t stub = mp::Ld32(base, out), stub_bytes = mp::Ld32(base, out + 4);
  mp::St32(base, out, block);
  mp::St32(base, out + 4, plan.block_bytes);
  const uint32_t granted = mp::Ld32(base, mpl::kSpanGranted);
  if (FixSpan(rd, wr, plan))
    REXLOG_WARN("[wwe2k14][memunbound] pool 1 reservation granted 0x{:08X} of 0x{:08X}: the pool words set to the range asked", granted,
                plan.span_to);
  REXLOG_INFO("[wwe2k14][memunbound] heap block 0x{:08X} bytes at guest virtual 0x{:08X} (the physical stub: 0x{:08X} bytes at 0x{:08X}, "
              "unused); pool 1 0x{:08X} -> 0x{:08X} at 0x{:08X}; squeeze {}",
              plan.block_bytes, block, stub_bytes, stub, plan.span_from, plan.span_to, mp::Ld32(base, mpl::kSpanBase),
              DescribeSqueeze(plan));
  return true;
}

}  // namespace wwe2k14::mem_unbound
