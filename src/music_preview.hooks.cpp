// music_preview.hooks.cpp: the strong definitions of music_preview.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of music_preview.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "music_preview.h"

//@ hook_units: mark replaces=1 wrap=0 lines=20
REX_HOOK_RAW(sub_8334C138) {
  uint32_t r4 = ctx.r4.u32;
  wwe2k14::music_seen::Note(int32_t(r4));
  wwe2k14::music_picker::LogSetSong(base, ctx.r3.u32, int32_t(r4), ctx.r5.u32);  // lane 291: the playlist-name argument (KEY trace)
  wwe2k14::music_preview::OnSet(base, ctx.r3.u32, int32_t(r4), r4);
  ctx.r4.u64 = r4;
  __imp__sub_8334C138(ctx, base);
}
REX_HOOK_RAW(sub_8334C1E0) {
  wwe2k14::music_preview::OnStop("the game stopped its preview");
  __imp__sub_8334C1E0(ctx, base);
}
REX_HOOK_RAW(sub_8334C1F8) {
  wwe2k14::music_preview::OnStop("the preview was shut down");
  __imp__sub_8334C1F8(ctx, base);
}
REX_HOOK_RAW(sub_8334C0C8) {
  wwe2k14::music_preview::OnStop("the preview object was destroyed");
  __imp__sub_8334C0C8(ctx, base);
}
