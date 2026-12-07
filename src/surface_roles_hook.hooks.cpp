// surface_roles_hook.hooks.cpp: the strong definitions of surface_roles_hook.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of surface_roles_hook.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "surface_roles_hook.h"

//@ hook_units: mark replaces=1 wrap=0 lines=9
REX_HOOK_RAW(sub_82CA88E0) {
  rdr_adapter::roles::Created c;
  c.call_site = uint32_t(ctx.lr) - 4;
  c.width = ctx.r3.u32;
  c.height = ctx.r4.u32;
  c.format_word = ctx.r5.u32;
  __imp__sub_82CA88E0(ctx, base);
  if (const uint32_t header = ctx.r3.u32) rdr_adapter::roles::Global().Note(header, c);
}
