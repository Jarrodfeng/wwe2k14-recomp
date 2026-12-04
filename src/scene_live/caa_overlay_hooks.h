// wwe2k14 - S112 CAAFLASH (docs\research\s112\CAAFLASH.md): the Create-an-Arena placement overlay's two bind notes, the game's own rule for WHICH picture sits at pixel fetch 14. Included once,
// from wwe2k14_app.h beside the other scene_live game hooks (main.cpp's unit, both builds, Android too). The store, its reader and the raster rule (OnRaster) are src\scene_live\caa_overlay.h
// (pure; tools\scene\caa_overlay_unit.cpp runs it).
// The encoder (r3 of both) binds fetch 14 in exactly two places:
//   sub_822B79B8  the placement raster: when its bind block runs it toggles the buffer word +80 (0 <-> 1) and binds the buffer it just cleared and filled; a call that skips the block leaves +80 as it was
//   sub_822B5298  the close (sub_822A5D70; placement open runs it too, just before sub_822B7C18 makes the NEW, unwritten buffers): binds the encoder's default +76 (cleared to 0 by its constructor)
// Each hook runs the original first, then notes the bind. Nothing of the game's own changes.
#pragma once
#include <rex/hook.h>
#include <rex/ppc/context.h>

#include <cstdint>

#include "../guest_mem.h"   // scenario::U32
#include "caa_overlay.h"    // caaoverlay::OnRaster / NoteDefaultBound, kEncToggle

REX_EXTERN(__imp__sub_822B79B8);  // the placement raster (r3 = the encoder, r4 = the argument picture)
REX_EXTERN(__imp__sub_822B5298);  // the placement close (r3 = the encoder)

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
