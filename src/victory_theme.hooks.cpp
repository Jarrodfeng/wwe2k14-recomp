// victory_theme.hooks.cpp: the strong definitions of victory_theme.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of victory_theme.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "victory_theme.h"
#include "music_preview.h"  // hook_units: defines wwe2k14::entrance_music::OnPreviewFrame (declared only in entrance_music.h)

//@ hook_units: mark replaces=1 wrap=0 lines=97
// The event-exists test (r4 = the built name; 1 = the event exists). At the manager's name builder sub_82ACD728 an imported
// superstar's name is remapped first (in the builder's own 256-byte buffer, which it then copies out as the track's name), then a
// theme with a song of ours exists: a new song's id has no Wwise event, and without a name the track fails with no post.
REX_HOOK_RAW(sub_82AA6768) {
  using namespace wwe2k14::victory_theme;
  if (!IsExistsSite(uint32_t(ctx.lr))) return __imp__sub_82AA6768(ctx, base);
  char name[64];
  ReadName(base, ctx.r4.u32, name, sizeof(name));
  const Theme t = ManagerTheme(name, sizeof(name), &wwe2k14::superstars::RemapMusic);
  if (t.from >= 0) {
    std::memcpy(base + ctx.r4.u32 + 9, name + 9, 4);  // the same 4 digits the entrance hook rewrites (RemapMusic keeps the length)
    NoteRemap(t);
  }
  if (!AnswerExists(uint32_t(ctx.lr), t.id >= 0 && !SongFor(t.id).empty())) return __imp__sub_82AA6768(ctx, base);
  ctx.r3.u64 = 1;
  return;  // SKIP-ORIGINAL: a manager theme with a song of ours is answered "the event exists" (the engine's index has no new song)
}

// The manager's PrepareEvent (r4 = the name, which sub_82AF7020 passes as a one-name array; r5 = the track = the result
// callback's cookie; 0 = asked).
REX_HOOK_RAW(sub_82AF7020) {
  using namespace wwe2k14::victory_theme;
  if (uint32_t(ctx.lr) != kRetPrepare) return __imp__sub_82AF7020(ctx, base);
  char name[64];
  const uint32_t t = ctx.r5.u32;
  if (!Readable(t + 388) || !Readable(t + 404)) return __imp__sub_82AF7020(ctx, base);
  ReadName(base, ctx.r4.u32, name, sizeof(name));
  const int id = ThemeId(name);
  if (!AnswerPrepare(uint32_t(ctx.lr), id >= 0 && !SongFor(id).empty())) return __imp__sub_82AF7020(ctx, base);
  const TrackState s = AfterPrepare({Ld(base, t + 388), Ld(base, t + 404)});
  St(base, t + 388, s.s388);
  St(base, t + 404, s.s404);
  {
    std::lock_guard lk(g_mutex);
    g_tracks.Add(t);
  }
  REXLOG_INFO("[wwe2k14][music] the music manager prepares '{}': custom theme {} (no stock media loaded)", name, id);
  ctx.r3.u64 = 0;
  return;  // SKIP-ORIGINAL: the manager's prepare of a theme of ours is answered as the engine's successful prepare (callback sub_82AF6F28)
}

// The manager's unprepare (r4 = the name = the track's own +0, r5 = the track). Only a track whose prepare ours answered.
REX_HOOK_RAW(sub_82AF7090) {
  using namespace wwe2k14::victory_theme;
  if (uint32_t(ctx.lr) != kRetUnprepare) return __imp__sub_82AF7090(ctx, base);
  const uint32_t t = ctx.r5.u32;
  bool ours = false;
  {
    std::lock_guard lk(g_mutex);
    ours = g_tracks.Take(t);
  }
  if (!AnswerUnprepare(uint32_t(ctx.lr), ours) || !Readable(t + 388) || !Readable(t + 404)) return __imp__sub_82AF7090(ctx, base);
  const TrackState s = AfterUnprepare({Ld(base, t + 388), Ld(base, t + 404)});
  St(base, t + 388, s.s388);
  St(base, t + 404, s.s404);
  ctx.r3.u64 = 0;
  return;  // SKIP-ORIGINAL: the unprepare of a track whose prepare ours answered is answered as the engine's successful unprepare
}

// Emitter slot 1, the post (r3 = emitter, r4 = the name, r5 = out playing id; 1 = posted). From the manager's track start.
REX_HOOK_RAW(sub_82AD8CD8) {
  using namespace wwe2k14::victory_theme;
  if (uint32_t(ctx.lr) != kRetPost) return __imp__sub_82AD8CD8(ctx, base);
  char name[64];
  ReadName(base, ctx.r4.u32, name, sizeof(name));
  const int id = ThemeId(name);
  const uint32_t e = ctx.r3.u32, out = ctx.r5.u32;
  const auto file = id < 0 ? std::filesystem::path{} : SongFor(id);
  // An emitter that is not ready (+388 == 0) keeps the game's own answer (8).
  if (!Readable(e + 380) || !Readable(e + 384) || !Readable(e + 388) || !Readable(out) ||
      !AnswerPost(uint32_t(ctx.lr), !file.empty(), Ld(base, e + 388))) {
    return __imp__sub_82AD8CD8(ctx, base);
  }
  const uint32_t pid = Start(base, name, id, file, e, out - 408);  // r5 = the track + 408 (sub_82ACDCE8 +2B4)
  // The original's success state (sub_82AD8CD8 +48..+98): +384 = 0, +380 = 1, the playing id out, the name at +16 (256 bytes).
  St(base, e + 384, 0);
  St(base, e + 380, 1);
  St(base, out, pid);
  const size_t n = std::min<size_t>(std::strlen(name), 255);
  std::memcpy(base + e + 16, name, n);
  base[e + 16 + n] = 0;
  ctx.r3.u64 = 1;
  return;  // SKIP-ORIGINAL: the manager's post of a theme of ours starts our song with a playing id of ours; the engine is not asked
}

// Emitter slot 14, "still playing" (r4 = the playing id; 1 = plays, 0 = ended). An id of ours never reaches the engine's list.
REX_HOOK_RAW(sub_82AD8F38) {
  using namespace wwe2k14::victory_theme;
  if (!IsOurId(ctx.r4.u32)) return __imp__sub_82AD8F38(ctx, base);
  Song s;
  {
    std::lock_guard lk(g_mutex);
    s = g_song;
  }
  ctx.r3.u64 = StillPlaying(ctx.r4.u32, s, SongPlays(s.id));
  return;  // SKIP-ORIGINAL: one of our playing ids is answered by our song (the engine's +444 high-water mark must never see it)
}
