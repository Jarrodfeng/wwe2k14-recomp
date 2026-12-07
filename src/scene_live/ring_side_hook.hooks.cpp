// ring_side_hook.hooks.cpp: the strong definitions of ring_side_hook.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of ring_side_hook.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "ring_side_hook.h"

//@ hook_units: mark replaces=1 wrap=0 lines=4
REX_HOOK_RAW(sub_82609290) {
  rdr_scene::live::ringrecompute::NoteRingSide(ctx.r3.u32);   // S111 RINGLOD: Y, before the original reuses r3
  __imp__sub_82609290(ctx, base);
}
