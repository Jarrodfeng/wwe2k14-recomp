// owner_timing.hooks.cpp: the strong definitions of owner_timing.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of owner_timing.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "owner_timing.h"
#include "d3d_textures.h"  // hook_units: defines wwe2k14::d3d_tex::OnDraw (declared only in d3d_layer.h)

//@ hook_units: mark replaces=1 wrap=0 lines=18
// B6: the raw primary-ring writer 0x82CB5560 (advances the software write index without CP_RB_WPTR; callers: the boot set-up 0x82CB7228,
// the tiling worker's bin select 0x82CC94C8, never-seen others): its dwords are seen by the processor at the next WPTR write, so the next
// submit runs the original.
REX_HOOK_RAW(sub_82CB5560) {
  if (wwe2k14::owner_timing::Active()) {
    auto& t = wwe2k14::owner_timing::g_t;
    t.c.raw_ring_writes.fetch_add(1, std::memory_order_relaxed);
    // 3a (lane 231): the boot's own raw write (the call inside the init-idle 0x82CB7228, return address 0x82CB753C) leaves ring_needed alone; the next
    // submit is the boot submit and AnswerBoot decides it. Any other caller (the tiling worker's bin select ...) still wakes the processor.
    if (REXCVAR_GET(wwe2k14_owner_boot_submit_ours) && REXCVAR_GET(wwe2k14_owner_no_ring) && ctx.lr == wwe2k14::owner_boot::kBootRingWriteReturn) {
      t.c.boot_raw_writes.fetch_add(1, std::memory_order_relaxed);
      t.boot_pending.store(true, std::memory_order_release);
    } else {
      t.ring_needed.store(true, std::memory_order_release);
    }
  }
  __imp__sub_82CB5560(ctx, base);
}
