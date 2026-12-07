// wm30_fire.hooks.cpp: the strong definitions of wm30_fire.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of wm30_fire.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "wm30_fire.h"

//@ hook_units: mark replaces=1 wrap=0 lines=16
// The Lua argument reads of our call of sub_82736790 are answered here; every other caller (and every other L) goes to the original.
// The sentinel is compared first (r3 is a plain register read), the atomic only when it matches.
// SKIP-ORIGINAL: the Lua argument reads of our own call of sub_82736790 are answered here (the comment above); every other caller and every other L goes to the original
REX_HOOK_RAW(sub_82C4A538) {
  using namespace wwe2k14::wm30_fire;
  if (ctx.r3.u32 == kFakeL && g_fake_active.load(std::memory_order_relaxed)) {
    const int32_t index = int32_t(ctx.r4.u32);
    int32_t v = 0;  // -5 flag 0, -4 0
    if (index == -6) v = g_arg_bank.load(std::memory_order_relaxed);
    else if (index == -3) v = g_arg_actor.load(std::memory_order_relaxed);
    else if (index == -2) v = g_arg_mode.load(std::memory_order_relaxed);
    ctx.r3.u64 = uint64_t(int64_t(v));
    return;
  }
  __imp__sub_82C4A538(ctx, base);
}
