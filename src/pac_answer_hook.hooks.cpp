// pac_answer_hook.hooks.cpp: the strong definitions of pac_answer_hook.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of pac_answer_hook.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "pac_answer_hook.h"

//@ hook_units: mark replaces=1 wrap=0 lines=5
REX_HOOK_RAW(sub_82C51D20) {
  const uint32_t path = ctx.r4.u32, out = ctx.r5.u32;
  __imp__sub_82C51D20(ctx, base);
  if (ctx.r3.u32 == 1) wwe2k14::pac_answer_hook::OnLookup(base, path, out);
}
