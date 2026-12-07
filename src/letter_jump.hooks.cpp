// letter_jump.hooks.cpp: the strong definitions of letter_jump.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of letter_jump.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "letter_jump.h"

//@ hook_units: mark replaces=1 wrap=0 lines=10
// ---------------------------------------------------------------------------------------------------------------- the hooks
REX_HOOK_RAW(sub_823BC468) {  // LT
  wwe2k14::letter_jump::OnTrigger(ctx, base, ctx.r3.u32, -1);
  __imp__sub_823BC468(ctx, base);
}

REX_HOOK_RAW(sub_823BC5D0) {  // RT
  wwe2k14::letter_jump::OnTrigger(ctx, base, ctx.r3.u32, +1);
  __imp__sub_823BC5D0(ctx, base);
}
