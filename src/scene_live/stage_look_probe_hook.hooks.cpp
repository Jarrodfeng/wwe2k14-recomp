// stage_look_probe_hook.hooks.cpp: the strong definitions of stage_look_probe_hook.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of stage_look_probe_hook.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "stage_look_probe_hook.h"

//@ hook_units: mark replaces=1 wrap=0 lines=6
// sub_827F8808 = the rig's second pass over the light objects (see the header). Post-hook: the original, then a bounded read (the cvar is 0 by default).
REX_HOOK_RAW(sub_827F8808) {
  const uint32_t mgr = ctx.r3.u32;  // saved before the call (r3 is the return value afterwards)
  __imp__sub_827F8808(ctx, base);
  if (wwe2k14::gfx_menu::IsDevBuild()) wwe2k14::scene_live::OnRigProbe(base, mgr, wwe2k14::g_guest_frame.load(std::memory_order_relaxed));  // dev builds only; the first call prints "hook alive" even with the cvar 0
}
