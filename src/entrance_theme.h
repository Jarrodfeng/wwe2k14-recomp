// wwe2k14 - a custom wrestler theme answers the game's own entrance theme post and ends at the game's own stop (S112
// VICTORYTHEME2, 0 game runs). Included by src\kernel_overrides.h after src\entrance_music.h. Decisions:
// src\entrance_theme_core.h (unit tools\audio\entrance_theme_unit.cpp; the sites: tools\audio\entrance_theme_sites_test.py).
//
// entrance_music.h's sub_82ACFDE0 hook still blanks the theme's name where the music command PREPARES it (no stock media is
// loaded) and keeps it where the command POSTS it (entrance_music::t_pending). Here:
//   - the command's post of that name (emitter slot 2 -> sub_82AA6300, or its global post sub_82AA63A0) starts our song instead,
//     answered "not posted" (2): the emitter stays idle, as when the name was blanked;
//   - the game's stop posts end ours with the stop's own fade (StopFadeMs): Stop_All_Audio / _Short (stop all) anywhere,
//     Stop_All_Audio_GameObject / _Short on the emitter our song is bound to; another theme's post ends ours too.
// Every post also goes to src\victory_theme.h OnGamePost (S112 VICTORYMGR: a manager theme of ours ends at the same stops).
#pragma once

#include "entrance_music.h"
#include "entrance_theme_core.h"
#include "victory_theme.h"

REX_EXTERN(__imp__sub_82AA6300);
REX_EXTERN(__imp__sub_82AA63A0);

namespace wwe2k14::entrance_theme {

// A NUL-terminated copy of a guest string (empty when it cannot be read).
inline void ReadName(uint8_t* base, uint32_t guest, char* out, size_t cap) {
  out[0] = 0;
  if (guest < 0x1000 || !GuestWordReadableFast(guest & ~3u) || !GuestWordReadableFast((guest + uint32_t(cap) - 1) & ~3u)) return;
  std::memcpy(out, base + guest, cap - 1);
  out[cap - 1] = 0;
}

// Only names that can matter are looked at further (every emitter post of the game passes through these hooks).
inline bool Interesting(const char* name) {
  return !std::strncmp(name, "Play_MUS_", 9) || !std::strncmp(name, "Stop_All_Audio", 14);
}

// The Entrance song of ours that plays (the editor preview has its own stop rules: src\music_preview.h).
inline Song Ours() {
  Song s;
  const int id = entrance_music::g_playing_id.load();
  if (id < 0 || entrance_music::g_preview.load()) return s;
  s.id = id;
  s.emitter = entrance_music::g_song_emitter.load();
  return s;
}

inline void StopOurs(const char* name, const Song& ours) {
  const uint32_t fade = StopFadeMs(name);  // the game's own fade for its stops; another theme's post: the player's short stop (0)
  REXLOG_INFO("[wwe2k14][music] the game posted '{}': custom theme {} stops ({} ms fade)", name, ours.id, fade);
  entrance_music::Stop(fade);
}

// The command's post of a kept theme: our song plays (started here, or already) bound to the emitter the game posted on.
inline void Answer(const PostDecision& d, const char* name, uint32_t emitter) {
  entrance_music::t_pending[0] = 0;
  if (d.start) {
    const int id = ThemeId(name);
    const auto file = entrance_music::SongFor(id);
    if (file.empty()) return;
    entrance_music::Play(id, file);
    REXLOG_INFO("[wwe2k14][music] the game's theme '{}' plays as custom theme {} (emitter 0x{:08X})", name, id, emitter);
  }
  entrance_music::g_song_emitter = emitter;
}

}  // namespace wwe2k14::entrance_theme

// The sound engine's post wrapper for the emitters: r3 = engine, r4 = out playing id, r5 = game object, r6 = event name,
// r7 = emitter, r8 = callback; 0 = posted, 2 = the engine did not post. Called by emitter slots 1 to 4 (vtable 0x82060048).
REX_HOOK_RAW(sub_82AA6300) {
  using namespace wwe2k14::entrance_theme;
  char name[48];
  ReadName(base, ctx.r6.u32, name, sizeof(name));
  wwe2k14::victory_theme::OnGamePost(name, ctx.r7.u32);  // (before the filter: it also keeps the music reverb posts)
  if (!Interesting(name)) return __imp__sub_82AA6300(ctx, base);
  const Song ours = Ours();
  const PostDecision d = OnEmitterPost(uint32_t(ctx.lr), name, ctx.r7.u32, wwe2k14::entrance_music::t_pending, ours);
  if (d.stop_ours) StopOurs(name, ours);
  if (d.act == Act::Answer) {
    Answer(d, name, ctx.r7.u32);
    ctx.r3.u64 = 2;
    return;  // SKIP-ORIGINAL: the music command's post of a theme of ours is answered "not posted" (the emitter stays idle, as with the blanked name); our song plays instead
  }
  __imp__sub_82AA6300(ctx, base);
}

// The global post wrapper: r3 = engine, r4 = out playing id, r5 = event name, r6 = cookie, r7 = the end callback (0 = none);
// 0 = posted, 2 = not posted.
REX_HOOK_RAW(sub_82AA63A0) {
  using namespace wwe2k14::entrance_theme;
  char name[48];
  ReadName(base, ctx.r5.u32, name, sizeof(name));
  wwe2k14::victory_theme::OnGamePost(name, 0);  // (before the filter: it also keeps the music reverb posts)
  if (!Interesting(name)) return __imp__sub_82AA63A0(ctx, base);
  const Song ours = Ours();
  const PostDecision d = OnGlobalPost(uint32_t(ctx.lr), name, ctx.r7.u32, wwe2k14::entrance_music::t_pending, ours);
  if (d.stop_ours) StopOurs(name, ours);
  if (d.act == Act::Answer) {
    Answer(d, name, 0);
    ctx.r3.u64 = 2;
    return;  // SKIP-ORIGINAL: the music command's global post of a theme of ours (no G_MUS emitter) is answered "not posted"; our song plays instead
  }
  __imp__sub_82AA63A0(ctx, base);
}
