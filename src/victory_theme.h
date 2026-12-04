// wwe2k14 - a custom wrestler theme the game's MUSIC MANAGER plays (the winner's theme at the victory: a replaced stock theme or a
// new song 6001+) plays as our song, started, kept and stopped by the manager exactly as its own theme (S112 VICTORYMGR, 0 game
// runs). Included by src\kernel_overrides.h after src\entrance_music.h. Decisions: src\victory_theme_core.h (unit
// tools\audio\victory_theme_unit.cpp; the sites: tools\audio\victory_theme_sites_test.py).
//
// The manager talks to the sound engine at six places; for a theme with a song of ours each is answered as the engine answers a
// theme that plays (docs\research\s112\VICTORYMGR.md):
//   - the event-exists test of the name builder (sub_82AA6768 from sub_82ACD728): "exists" (a new song has no Wwise event);
//   - the track's PrepareEvent (manager slot 1 sub_82AF7020 from sub_82ACDAC8): done (+388 1 -> 2, +404 = 1: the result
//     callback's success), no stock media loaded;
//   - the post on the track's emitter (emitter slot 1 sub_82AD8CD8 from sub_82ACDCE8): our song starts, the emitter takes the
//     engine's success state, the track gets a playing id of ours (never the engine's: kIdBase);
//   - "still playing" for that id (emitter slot 14 sub_82AD8F38): our song plays;
//   - the stop posts on that emitter (the manager's own: emitter slots 3 / 4, Stop_All_Audio_GameObject(_Short)) or a stop-all
//     from anywhere (a sound scene's Stop_All_Audio through emitter slot 2 or the global post): our song fades out with the
//     event's own fade (500 / 200 / 2000 ms), then stops. Every post passes the post wrappers src\entrance_theme.h hooks; they
//     hand each post's name to OnGamePost (review fix: hooking slots 3 / 4 alone missed a scene's Stop_All_Audio);
//   - the track's unprepare (manager slot 2 sub_82AF7090 from sub_82ACE400): done (+388 6 -> 7, +404 = 0).
// An imported superstar's name is remapped first (his entrance wrestler's theme id, src\superstars.h RemapMusic), as the entrance
// path does, so the stock theme or a song of ours for that id plays.
// Needs the mix-in player (--wwe2k14_music_mix_into_game, default on): it is what answers "still playing". Off, the game's own
// path runs unchanged. USER PLAYLIST (9998) is not on this path (the manager plays it through XMP: src\user_playlist.h).
// Included by src\entrance_theme.h (its post-wrapper hooks call OnGamePost) and by src\kernel_overrides.h.
#pragma once

#include "entrance_music.h"
#include "victory_theme_core.h"

#include <atomic>
#include <chrono>
#include <mutex>

REX_EXTERN(__imp__sub_82AA6768);
REX_EXTERN(__imp__sub_82AF7020);
REX_EXTERN(__imp__sub_82AF7090);
REX_EXTERN(__imp__sub_82AD8CD8);
REX_EXTERN(__imp__sub_82AD8F38);

namespace wwe2k14::victory_theme {

inline std::mutex g_mutex;  // guards everything below (the manager's hooks: game main thread; OnFrame: VdSwap)
inline Song g_song;
inline Tracks g_tracks;
inline uint32_t g_serial = 0;
inline int g_fade_ms = -1;  // -1 = no stop asked
inline std::chrono::steady_clock::time_point g_fade_start;
inline uint64_t g_gen = 0;                // the player's generation of our song (music_app::SetDry)
inline std::atomic<bool> g_bound{false};  // a song of ours answers a manager track (the fast check of the per-frame hooks)
inline std::atomic<int> g_reverb{-1};     // the game's last music reverb post (ReverbOf), -1 = none seen

inline bool Readable(uint32_t a) { return a >= 0x1000 && !(a & 3) && GuestWordReadableFast(a); }
inline uint32_t Ld(uint8_t* base, uint32_t a) {
  uint32_t v;
  std::memcpy(&v, rex::memory::GuestPtr(base, a), 4);
  return _byteswap_ulong(v);
}
inline void St(uint8_t* base, uint32_t a, uint32_t v) {
  v = _byteswap_ulong(v);
  std::memcpy(rex::memory::GuestPtr(base, a), &v, 4);
}
// A NUL-terminated copy of a guest string (empty when it cannot be read).
inline void ReadName(uint8_t* base, uint32_t guest, char* out, size_t cap) {
  out[0] = 0;
  if (guest < 0x1000 || !GuestWordReadableFast(guest & ~3u) || !GuestWordReadableFast((guest + uint32_t(cap) - 1) & ~3u)) return;
  std::memcpy(out, base + guest, cap - 1);
  out[cap - 1] = 0;
}

// The song of ours for a theme id the manager plays (empty: the game's own theme stays): the entrance's own rule
// (entrance_music::SongFor), without USER PLAYLIST (the manager plays 9998 through XMP) and only with the mix-in player.
inline std::filesystem::path SongFor(int id) {
  if (id == entrance_music::kUserPlaylistId || !music_app::Active()) return {};
  return entrance_music::SongFor(id);
}

// An imported superstar's theme remapped on the manager path (logged once per change).
inline void NoteRemap(const Theme& t) {
  static std::atomic<int64_t> last{-1};
  const int64_t k = (int64_t(t.from) << 32) | uint32_t(t.id);
  if (last.exchange(k) != k) REXLOG_INFO("[wwe2k14][superstars] the music manager's theme {} -> {}", t.from, t.id);
}

inline bool SongPlays(uint32_t id) {
  if (!id || !music_app::g_created.load()) return false;
  return music_app::Player().CurrentTag() == int64_t(id) && music_app::StateOf(music::Kind::Entrance) != music::State::Idle;
}

// Another post on the emitter still live (its 32-entry list at [+440], sub_82AD8978's test; read without the emitter's lock, as a
// snapshot). Unreadable: treated as live (the state is left alone).
inline bool EmitterHasLivePost(uint8_t* base, uint32_t e) {
  if (!Readable(e + 440)) return true;
  const uint32_t list = Ld(base, e + 440);
  if (!Readable(list) || !Readable(list + 896 - 4)) return true;
  for (uint32_t k = 0; k < 896; k += 28)
    if (Ld(base, list + k) && Ld(base, list + k + 24) > 0 && !Ld(base, list + k + 12)) return true;
  return false;
}
// Our song ended on emitter `e`: its +380 as the engine's end callback leaves it (EmitterStateAtEnd), so the emitter is not left
// marked as playing (slot 22 sub_82AAFFB0 reads +380 for the game's "is it playing" questions).
inline void EndOnEmitter(uint8_t* base, uint32_t e) {
  if (!e || !Readable(e + 380)) return;
  const int64_t v = EmitterStateAtEnd(Ld(base, e + 380), EmitterHasLivePost(base, e));
  if (v >= 0) St(base, e + 380, uint32_t(v));
}

// Our song starts for the manager's post of `name` on `emitter` for `track`; returns our playing id.
inline uint32_t Start(uint8_t* base, const char* name, int id, const std::filesystem::path& file, uint32_t emitter, uint32_t track) {
  if (entrance_music::g_playing_id.load() >= 0) entrance_music::Stop();  // the next theme: an entrance song of ours ends
  std::lock_guard lk(g_mutex);
  if (g_song.id && g_song.emitter != emitter) EndOnEmitter(base, g_song.emitter);  // ours there is replaced by this one
  const uint32_t pid = MakeId(++g_serial);
  g_song = {pid, emitter, track};
  g_fade_ms = -1;
  g_gen = music_app::Play(file, music::Kind::Entrance, entrance_music::Volume(), int64_t(pid));
  music_app::SetDry(g_gen, DryFor(g_reverb.load()));
  g_bound = true;
  REXLOG_INFO("[wwe2k14][music] the music manager's theme '{}' plays as custom theme {} (emitter 0x{:08X}, id 0x{:08X}, {})", name, id,
              emitter, pid, DryFor(g_reverb.load()) ? "dry: the game bypasses the music reverb" : "arena room");
  return pid;
}

// Every post the game makes through the post wrappers (src\entrance_theme.h: sub_82AA6300 for emitter slots 1 to 4, posted_on =
// the emitter; sub_82AA63A0, posted_on = 0): the game's music reverb switch is kept (our song follows it in OnFrame), and a stop
// event that would end the engine's theme fades ours out with its own fade.
inline void OnGamePost(const char* name, uint32_t posted_on) {
  if (const int r = ReverbOf(name); r >= 0) {
    if (g_reverb.exchange(r) != r && g_bound.load()) REXLOG_INFO("[wwe2k14][music] the game posted '{}': custom theme follows", name);
    return;
  }
  if (!g_bound.load()) return;
  std::lock_guard lk(g_mutex);
  const int ms = StopFadeFor(name, posted_on, g_song);
  if (ms < 0 || (g_fade_ms >= 0 && g_fade_ms <= ms)) return;
  g_fade_ms = ms;
  g_fade_start = std::chrono::steady_clock::now();
  REXLOG_INFO("[wwe2k14][music] the game posted '{}' (emitter 0x{:08X}): custom theme fades out over {} ms", name, posted_on, ms);
}

inline void UnbindLocked(uint8_t* base, const char* why) {
  if (SongPlays(g_song.id)) music_app::Stop(music::Kind::Entrance);
  EndOnEmitter(base, g_song.emitter);
  REXLOG_INFO("[wwe2k14][music] custom theme (manager id 0x{:08X}) {}", g_song.id, why);
  g_song = {};
  g_fade_ms = -1;
  g_bound = false;
}

// Called from the game's frame (VdSwap): the fade of a stopped song, the volume and the reverb switch, the backstop (the game's own
// track no longer plays ours: freed, reused, ended or failed without a stop post we saw).
inline void OnFrame(uint8_t* base) {
  if (!g_bound.load()) return;
  std::lock_guard lk(g_mutex);
  if (!SongPlays(g_song.id)) return UnbindLocked(base, "ended");
  const uint32_t t = g_song.track;
  if (!Readable(t + 388) || !Readable(t + 408) || !TrackKeepsOurs(Ld(base, t + 408), Ld(base, t + 388), g_song.id)) {
    return UnbindLocked(base, "stops: the game's track no longer plays it");
  }
  music_app::SetDry(g_gen, DryFor(g_reverb.load()));
  float gain = 1.0f;
  if (g_fade_ms >= 0) {
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_fade_start).count();
    gain = FadeGain(ms, g_fade_ms);
    if (gain <= 0.0f) return UnbindLocked(base, "stopped (the fade is over)");
  }
  music_app::SetVolume(entrance_music::Volume() * gain);
}

}  // namespace wwe2k14::victory_theme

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
