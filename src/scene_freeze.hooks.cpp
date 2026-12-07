// scene_freeze.hooks.cpp: the strong definitions of scene_freeze.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of scene_freeze.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "scene_freeze.h"

//@ hook_units: mark replaces=1 wrap=0 lines=24
// The in-game sequence manager's "does group r4 run" (vtable 0x8201B7A8 slot 4).
REX_HOOK_RAW(sub_824F5C38) {
  const uint32_t group = ctx.r4.u32;
  __imp__sub_824F5C38(ctx, base);
  if (wwe2k14::freeze::Active() && group < 64 && ((wwe2k14::freeze::kGateMask >> group) & 1)) ctx.r3.u64 = 0;
}

// Bink's millisecond timer: held while the videos are held (photo mode / script freeze), that time taken off after.
REX_HOOK_RAW(sub_8359FBD0) {
  using namespace wwe2k14::freeze;
  __imp__sub_8359FBD0(ctx, base);
  const uint32_t real = ctx.r3.u32;
  std::lock_guard lock(g_bink_mutex);
  if (g_media.load(std::memory_order_relaxed)) {
    if (!g_bink_held) g_bink_held = true, g_bink_hold = real - g_bink_offset;
    ctx.r3.u64 = g_bink_hold;
    return;
  }
  if (g_bink_held) {
    g_bink_held = false;
    g_bink_offset = real - g_bink_hold;
  }
  ctx.r3.u64 = uint32_t(real - g_bink_offset);
}
