// entrance_music.hooks.cpp: the strong definitions of entrance_music.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of entrance_music.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "entrance_music.h"
#include "music_preview.h"  // hook_units: defines wwe2k14::entrance_music::OnPreviewFrame (declared only in entrance_music.h)

//@ hook_units: mark replaces=1 wrap=0 lines=44
// The music event name builder (see the top of this file).
REX_HOOK_RAW(sub_82ACFDE0) {
  using namespace wwe2k14::entrance_music;
  const uint32_t name = ctx.r3.u32, lr = uint32_t(ctx.lr);
  __imp__sub_82ACFDE0(ctx, base);
  const bool on = REXCVAR_GET(wwe2k14_entrance_music), probe = REXCVAR_GET(wwe2k14_music_probe);
  const bool slots = wwe2k14::music_slots::Active();  // Session 75: the new songs play without --wwe2k14_entrance_music
  const bool stars = wwe2k14::superstars::g_active;   // Session 98: imported superstars play their entrance wrestler's theme
  if ((!on && !probe && !slots && !stars) || !name || ctx.r3.u32 == 0) return;
  // All four call sites pass a 256-byte stack buffer; 48 bytes are plenty for "Play_MUS_0343_0_0" (review fix).
  char buf[48] = {};
  std::memcpy(buf, base + name, sizeof(buf) - 1);
  const bool play = lr == wwe2k14::entrance_theme::kRetPrepareExpand;  // the music command's prepare (the media load)
  const bool post = lr == wwe2k14::entrance_theme::kRetPostExpand;     // the music command's post: the theme starts there
  if (post) t_pending[0] = 0;
  if (stars) {  // "Play_MUS_0397_0_0" -> "Play_MUS_0100_0_0" in the game's own buffer (same length; src\superstars.h)
    const int from = MusicIdOf(buf), to = wwe2k14::superstars::RemapMusic(buf, sizeof(buf));
    if (to >= 0) {
      std::memcpy(base + name + 9, buf + 9, 4);
      if (play) REXLOG_INFO("[wwe2k14][superstars] theme {} -> {} ('{}')", from, to, buf);
    }
  }
  if (probe) {
    static std::mutex probe_mutex;
    std::lock_guard probe_lock(probe_mutex);
    static std::string last;
    if (play || post || last != buf) {
      last = buf;
      REXLOG_INFO("[wwe2k14][music] event '{}' ({} from 0x{:08X}) frame {}", buf, play ? "play" : post ? "post" : "poll", lr,
                  wwe2k14::g_guest_frame.load());
    }
  }
  if (!on && !slots && !g_user_playlist_file) return;
  const int id = MusicIdOf(buf);
  const auto file = SongFor(id);  // (another theme's post ending ours: src\entrance_theme.h)
  if (file.empty()) return;
  if (post) {  // S112 VICTORYTHEME2: the name goes on to the post, which src\entrance_theme.h answers with our song
    std::memcpy(t_pending, buf, sizeof(t_pending));
    return;
  }
  base[name] = 0;  // as the game's own "do not play" path: no name, return 0
  ctx.r3.u64 = 0;
  if (play) REXLOG_INFO("[wwe2k14][music] theme {} ('{}') muted: {} instead", id, buf, wwe2k14::mods::U8(file.filename()));
}
