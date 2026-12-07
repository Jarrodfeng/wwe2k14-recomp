// jukebox_header.hooks.cpp: the strong definitions of jukebox_header.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of jukebox_header.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "jukebox_header.h"

//@ hook_units: mark replaces=1 wrap=0 lines=9
// The UI node walker: the game's elements, then (on the open jukebox page's node only) our header copies inside the node's draw.
REX_HOOK_RAW(sub_82B3F260) {
  const uint32_t node = ctx.r3.u32;
  __imp__sub_82B3F260(ctx, base);
  if (wwe2k14::jukebox_custom::g_obj.load(std::memory_order_relaxed) == 0) return;
  const PPCContext saved = ctx;
  wwe2k14::jukebox_header::AfterWalk(ctx, base, node);
  ctx = saved;
}
