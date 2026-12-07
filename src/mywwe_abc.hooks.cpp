// mywwe_abc.hooks.cpp: the strong definitions of mywwe_abc.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of mywwe_abc.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "mywwe_abc.h"

//@ hook_units: mark replaces=1 wrap=0 lines=6
// ---------------------------------------------------------------------------------------------------------------- the hook
REX_HOOK_RAW(sub_82B32B38) {
  const uint32_t page = ctx.r3.u32;
  __imp__sub_82B32B38(ctx, base);
  if (wwe2k14::roster_abc::AbcOn()) wwe2k14::mywwe_abc::Reorder(ctx, base, page);  // Caller restores ctx after every guest call: r3 / f1 as returned
}
