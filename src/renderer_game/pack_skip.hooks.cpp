// pack_skip.hooks.cpp: the strong definitions of pack_skip.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of pack_skip.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "pack_skip.h"

//@ hook_units: mark replaces=1 wrap=0 lines=10
// SKIP-ORIGINAL: the DXT encode of an untiled buffer at the three repack sites (R4 / R5 / R6) does not run; every other caller runs the original
REX_HOOK_RAW(sub_82CFD8F0) {
  const wwe2k14::pack_skip::Site s = wwe2k14::pack_skip::EncodeSite(uint32_t(ctx.lr));
  if (s != wwe2k14::pack_skip::Site::None) {
    wwe2k14::pack_skip::Note(wwe2k14::pack_skip::g_encodes_skipped, "encode", s);
    return;
  }
  __imp__sub_82CFD8F0(ctx, base);
}

