// mouse_press.hooks.cpp: the strong definitions of mouse_press.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of mouse_press.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "mouse_press.h"

//@ hook_units: mark replaces=1 wrap=0 lines=9
REX_EXTERN(__imp__sub_823BD788);
// The mixin's per-pad fill (slot +32 of every mixin; r3 = the mixin, r5 = the pad index): the armed press of that mixin.
REX_HOOK_RAW(sub_823BD788) {
  const uint32_t m = ctx.r3.u32, pad = ctx.r5.u32;
  __imp__sub_823BD788(ctx, base);
  const wwe2k14::mouse_press_stand::FillScope in_fill;  // S114 SCRIPTSTAND: an arm made by a step / fill hook continues its source
  wwe2k14::mouse_press::OnFill(ctx, base, m, pad);
  wwe2k14::mouse_creation::OnFill(ctx, base, m, pad);  // S111 WIRE: story / mixin-page notes, the colour square
}
