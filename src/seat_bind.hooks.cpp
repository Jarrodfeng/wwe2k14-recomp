// seat_bind.hooks.cpp: the strong definitions of seat_bind.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of seat_bind.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "seat_bind.h"

//@ hook_units: mark replaces=1 wrap=0 lines=10
// ---------------------------------------------------------------------------------------------------------------- the hooks
REX_HOOK_RAW(sub_823BC3F0) {  // LB: the previous page
  wwe2k14::seat_bind::OnBumper(base, ctx.r3.u32, -1);
  __imp__sub_823BC3F0(ctx, base);
}

REX_HOOK_RAW(sub_823BC558) {  // RB: the next page
  wwe2k14::seat_bind::OnBumper(base, ctx.r3.u32, +1);
  __imp__sub_823BC558(ctx, base);
}
