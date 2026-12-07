// music_singleton.hooks.cpp: the strong definitions of music_singleton.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of music_singleton.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "music_singleton.h"

//@ hook_units: mark replaces=1 wrap=0 lines=17
// GBF-6 (the top of this file): after the game's own track stop, the release the game skips when the music already ended.
REX_HOOK_RAW(sub_82ACCA50) {
  const uint32_t mgr = ctx.r3.u32;
  __imp__sub_82ACCA50(ctx, base);
  const uint64_t r3 = ctx.r3.u64;
  wwe2k14::music_singleton::AfterStop(ctx, base, mgr);
  ctx.r3.u64 = r3;
}

// GBF-6: the same after the game's stop-all.
REX_HOOK_RAW(sub_82ACCC20) {
  const uint32_t mgr = ctx.r3.u32;
  __imp__sub_82ACCC20(ctx, base);
  const uint64_t r3 = ctx.r3.u64;
  wwe2k14::music_singleton::AfterStop(ctx, base, mgr);
  ctx.r3.u64 = r3;
}
