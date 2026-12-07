// jukebox_header_art.hooks.cpp: the strong definitions of jukebox_header_art.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of jukebox_header_art.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "jukebox_header_art.h"

//@ hook_units: mark replaces=1 wrap=0 lines=5
// The project reader's destructor: our pack, when it belongs to this reader, is freed first (the page's own pictures go in this call).
REX_HOOK_RAW(sub_82B4D120) {
  wwe2k14::jukebox_header_art::BeforeReaderGone(ctx, base, ctx.r3.u32);
  __imp__sub_82B4D120(ctx, base);
}
