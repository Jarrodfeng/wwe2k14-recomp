// roster_abc.hooks.cpp: the strong definitions of roster_abc.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of roster_abc.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "roster_abc.h"

//@ hook_units: mark replaces=1 wrap=0 lines=5
// ---------------------------------------------------------------------------------------------------------------- the hook
REX_HOOK_RAW(sub_82924E00) {
  if (wwe2k14::roster_abc::AbcOn()) wwe2k14::roster_abc::Reorder(ctx, base, ctx.r4.u32);
  __imp__sub_82924E00(ctx, base);
}
