// mode_pick.hooks.cpp: the strong definitions of mode_pick.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of mode_pick.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "mode_pick.h"

//@ hook_units: mark replaces=1 wrap=0 lines=6
// S110 ENTPICK: the entrance controller's update (vslot +64 of 0x820033E8, run by sub_823BE6D8 while C+16 == 2; r3 = C): the pending pick is
// taken before the update of the frame its first page would be built (EntranceTake); otherwise one atomic read.
REX_HOOK_RAW(sub_8226B730) {
  wwe2k14::mode_pick::EntranceTake(ctx, base);
  __imp__sub_8226B730(ctx, base);
}
