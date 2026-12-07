// load_turbo_preload.hooks.cpp: the strong definitions of load_turbo_preload.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of load_turbo_preload.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "load_turbo_preload.h"

//@ hook_units: mark replaces=1 wrap=0 lines=4
REX_HOOK_RAW(sub_82851888) {
  __imp__sub_82851888(ctx, base);
  wwe2k14::g_load_turbo.OnSequenceExitAnswer(ctx.r3.u32, wwe2k14::g_guest_frame.load(std::memory_order_relaxed));
}
