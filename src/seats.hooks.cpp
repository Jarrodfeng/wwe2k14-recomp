// seats.hooks.cpp: the strong definitions of seats.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of seats.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "seats.h"

//@ hook_units: mark replaces=1 wrap=0 lines=30
// ---------------------------------------------------------------------------------------------------------------- the hooks
// (pre / post each; none changes what a game with no import sees: Ready() / g_active gate every one)
REX_HOOK_RAW(sub_827E0CD8) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_827E0CD8(ctx, base);
  wwe2k14::seats::OnDsbd(base, self);
}

REX_HOOK_RAW(sub_822701D0) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_822701D0(ctx, base);
  wwe2k14::seats::OnBin(ctx, base, self);
}

REX_HOOK_RAW(sub_8231B330) {
  wwe2k14::seats::OnTable102(ctx);
  __imp__sub_8231B330(ctx, base);
}

// SKIP-ORIGINAL: OnTextFind answers a seat's name (or the DOWNLOADED page title) with our guest string when the owner is the text manager's; every other lookup runs the original
REX_HOOK_RAW(sub_82C38588) {
  if (wwe2k14::seats::OnTextFind(ctx, base)) return;
  __imp__sub_82C38588(ctx, base);
}

// SKIP-ORIGINAL: HideFrameSeat answers 0 (not offered) for a frame seat with no occupant; every other id runs the original
REX_HOOK_RAW(sub_82817598) {
  if (wwe2k14::seats::HideFrameSeat(ctx)) return;
  __imp__sub_82817598(ctx, base);
}
