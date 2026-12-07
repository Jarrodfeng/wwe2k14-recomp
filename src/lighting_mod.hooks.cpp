// lighting_mod.hooks.cpp: the strong definitions of lighting_mod.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of lighting_mod.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "lighting_mod.h"

//@ hook_units: mark replaces=1 wrap=0 lines=20
// SetStageMotionKey (see the header): patch the key in place when a lighting mod matches this arena's key.
REX_HOOK_RAW(sub_827F7BA0) {
  if (wwe2k14::mods::g_lighting_on) wwe2k14::lighting_mod::ApplyArenaKey(base, ctx.r4.u32);
  __imp__sub_827F7BA0(ctx, base);
}

// Light set -> light object copy (see the header): our entrance values over what it just wrote. ctx is not touched after
// the call (the callers keep using the registers the original left).
REX_HOOK_RAW(sub_827F70D0) {
  const uint32_t mgr = ctx.r3.u32, obj = ctx.r4.u32;
  __imp__sub_827F70D0(ctx, base);
  wwe2k14::lighting_mod::OnLightObject(base, mgr, obj);
}

// Entrance state builder (see the header): latch the cue.
REX_HOOK_RAW(sub_8233B418) {
  const uint32_t S = ctx.r5.u32;
  __imp__sub_8233B418(ctx, base);
  wwe2k14::lighting_mod::OnEntranceState(base, S);
}
