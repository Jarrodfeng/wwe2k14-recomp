// entrance_preread.hooks.cpp: the strong definitions of entrance_preread.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of entrance_preread.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "entrance_preread.h"

//@ hook_units: mark replaces=1 wrap=0 lines=7
// sub_82C35FC0 (r3 = a row's path): the original; then, at sub_827E48E0's gate only, the slot's buffer sized by the row (switch on only).
REX_HOOK_RAW(sub_82C35FC0) {
  const bool grow = REXCVAR_GET(wwe2k14_mem_unbound);
  const uint32_t return_address = uint32_t(ctx.lr);
  __imp__sub_82C35FC0(ctx, base);
  if (grow) wwe2k14::entrance_preread::AtGateLookup(ctx, base, return_address);
}
