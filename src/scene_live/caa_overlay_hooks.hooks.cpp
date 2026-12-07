// caa_overlay_hooks.hooks.cpp: the strong definitions of caa_overlay_hooks.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of caa_overlay_hooks.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "caa_overlay_hooks.h"

//@ hook_units: mark replaces=1 wrap=0 lines=14
REX_HOOK_RAW(sub_822B79B8) {
  namespace co = rdr_scene::live::caaoverlay;
  const uint32_t enc = ctx.r3.u32;   // read before the original (it does not keep r3)
  const bool ok = enc >= 0x10000u && enc < 0xC0000000u;
  const uint32_t before = ok ? wwe2k14::scenario::U32(enc + co::kEncToggle) : 0u;
  __imp__sub_822B79B8(ctx, base);
  if (ok) co::OnRaster(enc, before, wwe2k14::scenario::U32(enc + co::kEncToggle));   // the bind block ran (+80 moved): a placement buffer is at fetch 14
}

REX_HOOK_RAW(sub_822B5298) {
  const uint32_t enc = ctx.r3.u32;
  __imp__sub_822B5298(ctx, base);
  rdr_scene::live::caaoverlay::NoteDefaultBound(enc);   // the encoder's default (all zero) is at fetch 14
}
