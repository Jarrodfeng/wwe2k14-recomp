// picture_hooks.hooks.cpp: the strong definitions of picture_hooks.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of picture_hooks.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "picture_hooks.h"

//@ hook_units: mark replaces=1 wrap=0 lines=12
REX_HOOK_RAW(sub_822951F0) {
  const uint32_t pair = ctx.r3.u32, site = uint32_t(ctx.lr) - 4;   // (the call site of the creator: lr is the return address, one instruction past the `bl`)
  __imp__sub_822951F0(ctx, base);
  wwe2k14::picture_tap::OnBorn(pair, site);
}

REX_HOOK_RAW(sub_82BAF210) {
  const bool on = wwe2k14::picture_tap::Active();
  const uint32_t manager = ctx.r3.u32, key = on ? wwe2k14::picture_tap::KeyOfPtr(ctx.r4.u32) : 0u;   // (read before the original: it stores the next counter into the slot, not the key word, but nothing is assumed)
  __imp__sub_82BAF210(ctx, base);
  if (on) wwe2k14::picture_tap::OnSlotFreed(manager, key, ctx.r3.u32);
}
