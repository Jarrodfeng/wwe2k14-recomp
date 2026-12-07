// seat_attires.hooks.cpp: the strong definitions of seat_attires.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of seat_attires.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "seat_attires.h"

//@ hook_units: mark replaces=1 wrap=0 lines=17
// (pre hooks: each runs the original after; nothing changes for an id the redirect does not take)
REX_HOOK_RAW(sub_822CE570) {
  wwe2k14::seat_attires::Redirect(ctx, base);
  __imp__sub_822CE570(ctx, base);
}
REX_HOOK_RAW(sub_822CE610) {
  wwe2k14::seat_attires::Redirect(ctx, base);
  __imp__sub_822CE610(ctx, base);
}
REX_HOOK_RAW(sub_822CE670) {
  wwe2k14::seat_attires::Redirect(ctx, base);
  __imp__sub_822CE670(ctx, base);
}
REX_HOOK_RAW(sub_822CE7B0) {
  wwe2k14::seat_attires::Redirect(ctx, base);
  __imp__sub_822CE7B0(ctx, base);
}
