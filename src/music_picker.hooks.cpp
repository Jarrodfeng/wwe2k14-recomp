// music_picker.hooks.cpp: the strong definitions of music_picker.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of music_picker.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "music_picker.h"
#include "music_preview.h"  // hook_units: defines wwe2k14::entrance_music::OnPreviewFrame (declared only in entrance_music.h)

//@ hook_units: mark replaces=1 wrap=0 lines=10
// The notice routine: a 50303 call opens the picker instead.
// SKIP-ORIGINAL: a 50303 notice opens our music picker instead (the console's "pick the song in the Guide": the comment above); every other notice runs the original
REX_HOOK_RAW(sub_82268C10) {
  if (ctx.r4.u32 == wwe2k14::music_picker::kHintTextId && wwe2k14::music_picker::TryOpen(base, uint32_t(ctx.lr))) {
    ctx.r3.u64 = 0;
    return;  // the picker is the console's "pick the song in the Guide"
  }
  __imp__sub_82268C10(ctx, base);
}


//@ hook_units: after=1da5a5b263dc#2 replaces=0 wrap=0 lines=65
REX_HOOK_RAW(sub_8334B280) {
  __imp__sub_8334B280(ctx, base);
  if (ctx.r3.u32 == 0 && wwe2k14::music_picker::Enabled()) ctx.r3.u64 = 1;  // "the user's music is available": our library
}
REX_HOOK_RAW(sub_8226D850) {
  const uint32_t lr = uint32_t(ctx.lr), list = ctx.r3.u32;
  __imp__sub_8226D850(ctx, base);
  if (lr == 0x83353F78 && ctx.r3.u32 != 0 && wwe2k14::music_picker::Enabled() &&
      wwe2k14::music_picker::CursorValueIs9998(base, list)) {
    ctx.r3.u64 = 0;  // USER PLAYLIST is not locked while our picker serves it
  }
}
REX_HOOK_RAW(sub_8226D870) {
  const uint32_t lr = uint32_t(ctx.lr);
  __imp__sub_8226D870(ctx, base);
  if (lr == 0x83353FC8 && ctx.r3.u32 == 9998 && wwe2k14::music_picker::Enabled()) {
    static std::atomic<int> n{0};
    if (n.fetch_add(1) < 8) REXLOG_INFO("[wwe2k14][music_picker] USER PLAYLIST row applied as the wrestler's music (the game's apply path)");
    ctx.r3.u64 = 9999;  // only this compare: the handler then applies the cursor row (its value, 9998) like any song
  }
}

// Diagnostics only (calls the original first): the MUSIC row's select handler. When the row is USER PLAYLIST the handler's
// object and the music record are dumped, to find what identifies the created entrance in the editor.
REX_HOOK_RAW(sub_83353F30) {
  using namespace wwe2k14::music_picker;
  if (!REXCVAR_GET(wwe2k14_music_picker_trace)) return __imp__sub_83353F30(ctx, base);  // diagnostics only, off by default
  static std::atomic<int> n{0};
  const uint32_t self = ctx.r3.u32;
  uint32_t rec = 0;
  if (Rd(base, self + 44, &rec) && n.load() < 4 && wwe2k14::user_playlist::Enabled()) {
    n.fetch_add(1);
    REXLOG_INFO("[wwe2k14][music_picker] MUSIC row selected: this={:08X} record={:08X} seq={}", self, rec,
                wwe2k14::user_playlist::ReadSeq(base));
    LogDump(base, "row object", self, 0x60);
    LogDump(base, "music record", rec, 0x60);
  }
  __imp__sub_83353F30(ctx, base);
}

// Diagnostics only: the music manager's per-frame track update (sub_82ACDCE8, r3 = the manager). The first times a track
// holds USER PLAYLIST (+292 == 9998, +288 == 0) it is dumped: at an entrance this is where the entering wrestler can show.
REX_HOOK_RAW(sub_82ACDCE8) {
  using namespace wwe2k14::music_picker;
  if (!REXCVAR_GET(wwe2k14_music_picker_trace)) return __imp__sub_82ACDCE8(ctx, base);  // every frame for every player otherwise
  static std::atomic<int> n{0};
  if (n.load() < 3 && wwe2k14::user_playlist::Enabled()) {
    uint32_t list = 0, head = 0;
    if (Rd(base, ctx.r3.u32 + 8, &list) && Rd(base, list + 4, &head)) {
      for (int guard = 0; head && guard < 64; ++guard) {
        uint32_t obj = 0, next = 0, a = 0, b = 0;
        if (!Rd(base, head + 8, &obj) || !Rd(base, head, &next)) break;
        if (obj && Rd(base, obj + 288, &a) && Rd(base, obj + 292, &b) && a == 0 && b == 9998 && n.fetch_add(1) < 3) {
          REXLOG_INFO("[wwe2k14][music_picker] USER PLAYLIST track: manager={:08X} track={:08X} seq={}", ctx.r3.u32, obj,
                      wwe2k14::user_playlist::ReadSeq(base));
          LogDump(base, "track", obj, 0x1A0);
          LogEntranceContext(base);
          break;
        }
        head = next;
      }
    }
  }
  __imp__sub_82ACDCE8(ctx, base);
}
