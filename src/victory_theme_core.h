// wwe2k14 - a custom wrestler theme played by the game's MUSIC MANAGER (the winner's theme at the victory) answers the manager
// exactly where the sound engine would (S112 VICTORYMGR, 0 game runs). Pure decisions, no game, SDK or OS includes: the hooks are
// src\victory_theme.h; unit tools\audio\victory_theme_unit.cpp; the hook sites (kSites) are checked against the listing and the
// coverage scenarios by tools\audio\victory_theme_sites_test.py.
//
// The game's manager track [C, docs\research\s112\VICTORYMGR.md]: the name builder sub_82ACD728 fills "Play_MUS_<id>_<var>_<mode>"
// only when the event exists (sub_82AA6768); the prepare sub_82ACDAC8 asks the manager's PrepareEvent (vtable 0x82060F08 slot 1
// sub_82AF7020, the result callback sub_82AF6F28 moves the track +388 1 -> 2 and sets +404); the start sub_82ACDCE8 posts the name
// on the track's emitter (emitter vtable 0x82060048 slot 1 sub_82AD8CD8; the playing id goes to track +408); "still playing" is
// emitter slot 14 sub_82AD8F38; the stop sub_82ACCA50 posts Stop_All_Audio_GameObject through emitter slot 3 sub_82AD8E60; the
// end unprepares (manager slot 2 sub_82AF7090, the same callback moves +388 6 -> 7, clears +404).
// The theme names and the game's stop events are read with src\entrance_theme_core.h's rules (one table for both theme paths).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "entrance_theme_core.h"

namespace wwe2k14::victory_theme {

// Return addresses of the hooked calls that are keyed on their caller (kSites).
inline constexpr uint32_t kRetExists1 = 0x82ACD8A8;   // sub_82ACD728: the event-exists test, first form (the manager's +36 set)
inline constexpr uint32_t kRetExists2 = 0x82ACD984;   // sub_82ACD728: the entrance-bank form (variation 3)
inline constexpr uint32_t kRetExists3 = 0x82ACDA1C;   // sub_82ACD728: the plain form
inline constexpr uint32_t kRetPrepare = 0x82ACDCA4;   // sub_82ACDAC8: the manager's PrepareEvent (vcall slot +4 = sub_82AF7020)
inline constexpr uint32_t kRetPost = 0x82ACDFA0;      // sub_82ACDCE8: the post on the track's emitter (vcall slot +4 = sub_82AD8CD8)
inline constexpr uint32_t kRetUnprepare = 0x82ACE5F0; // sub_82ACE400: the manager's unprepare (vcall slot +8 = sub_82AF7090)

// The sites, for tools\audio\victory_theme_sites_test.py: {return address, function holding the call, callee (0 = a vcall: the
// listing holds a bctrl), the coverage scenario the manager path ran in, the functions that must all have run there}. Coverage has
// no victory scenario (23 scenarios, 2026-10-18): "boot" is the one scenario where the manager's track build ran; the victory's own
// evidence is MODVICTORY's log (the winner's track started by sub_82ACDCE8 at the match end).
struct Site {
  uint32_t ret, func, callee;
  const char* scenario;
  const char* path;
};
inline constexpr Site kSites[] = {
    {0x82ACD8A8, 0x82ACD728, 0x82AA6768, "boot", "82ACD728 82AA6768"},
    {0x82ACD984, 0x82ACD728, 0x82AA6768, "boot", "82ACD728 82AA6768"},
    {0x82ACDA1C, 0x82ACD728, 0x82AA6768, "boot", "82ACD728 82AA6768"},
    {0x82ACDCA4, 0x82ACDAC8, 0x00000000, "boot", "82ACDAC8 82AF7020"},
    {0x82ACDFA0, 0x82ACDCE8, 0x00000000, "boot", "82ACDCE8 82AD8CD8"},
    {0x82ACE5F0, 0x82ACE400, 0x00000000, "", ""},
};

inline bool IsExistsSite(uint32_t lr) { return lr == kRetExists1 || lr == kRetExists2 || lr == kRetExists3; }

// Which engine answer ours gives (has_song = a song of ours for the name's theme id). Each only at the manager's own call site.
inline bool AnswerExists(uint32_t lr, bool has_song) { return IsExistsSite(lr) && has_song; }
inline bool AnswerPrepare(uint32_t lr, bool has_song) { return lr == kRetPrepare && has_song; }
// emitter_ready = the emitter's +388 (0: the original answers 8, not posted; kept the game's).
inline bool AnswerPost(uint32_t lr, bool has_song, uint32_t emitter_ready) { return lr == kRetPost && has_song && emitter_ready != 0; }
inline bool AnswerUnprepare(uint32_t lr, bool prepare_was_ours) { return lr == kRetUnprepare && prepare_was_ours; }

// "Play_MUS_0343_0_0" -> 343; -1 for anything else (the entrance path's own rule).
using entrance_theme::ThemeId;

// The theme a manager-built name asks for, after the imported superstars' remap (the entrance path's own: src\superstars.h
// RemapMusic rewrites an imported seat's 4 digits in place to his entrance wrestler's id). remap = that function (null: none);
// from = the id before the remap (-1 = the name was not remapped). Review fix (S112 VICTORYMGR): the manager path had no remap.
struct Theme {
  int id = -1, from = -1;
};
inline Theme ManagerTheme(char* name, size_t cap, int (*remap)(char*, size_t)) {
  Theme t;
  const int before = ThemeId(name);
  if (remap && remap(name, cap) >= 0) t.from = before;
  t.id = ThemeId(name);
  return t;
}

// The playing ids we hand the manager for our songs. They never reach the engine's emitter (sub_82AD8F38 keeps the highest id it
// saw at +444 and calls any lower unknown id ended), so they are kept apart by their top half.
inline constexpr uint32_t kIdBase = 0x7EA70000u;
inline bool IsOurId(uint32_t id) { return (id & 0xFFFF0000u) == kIdBase; }
inline uint32_t MakeId(uint32_t serial) { return kIdBase | ((serial % 0xFFFFu) + 1u); }  // never kIdBase itself

// The track state the engine's prepare / unprepare callback (sub_82AF6F28, result 1 = success) leaves: what ours answers with.
struct TrackState {
  uint32_t s388, s404;
};
inline TrackState AfterPrepare(TrackState t) {  // 1 -> 2, +404 = 1
  if (t.s388 == 1) t.s388 = 2, t.s404 = 1;
  return t;
}
inline TrackState AfterUnprepare(TrackState t) {  // 6 -> 7, +404 = 0
  if (t.s388 == 6) t.s388 = 7, t.s404 = 0;
  return t;
}

// The tracks whose prepare ours answered (guest addresses): their unprepare is answered too, nothing else's.
struct Tracks {
  static constexpr int kMax = 8;
  uint32_t t[kMax] = {};
  int next = 0;
  void Add(uint32_t a) {
    for (uint32_t v : t)
      if (v == a) return;
    t[next] = a, next = (next + 1) % kMax;
  }
  bool Take(uint32_t a) {
    for (uint32_t& v : t)
      if (v == a && a) return v = 0, true;
    return false;
  }
};

// The song of ours that answers the manager's theme.
struct Song {
  uint32_t id = 0;       // our playing id (0 = none)
  uint32_t emitter = 0;  // the emitter the manager posted on
  uint32_t track = 0;    // the manager's track (the post's out word is its +408)
};

// The game's music reverb switch: sub_82ACDCE8 posts Bypass_Music_Reverb (the manager's +24 or +36 set: the menu playlist) or
// Enable_Music_Reverb before each theme post; sub_82ACCD98 and the entrance's music command post them too. Global posts, so the
// last one holds. 1 = Enable, 0 = Bypass, -1 = not a reverb event. Review fix (S112 VICTORYMGR): our song follows it.
inline int ReverbOf(const char* name) {
  if (!std::strcmp(name, "Enable_Music_Reverb")) return 1;
  if (!std::strcmp(name, "Bypass_Music_Reverb")) return 0;
  return -1;
}
// Dry only after a Bypass; before any reverb post our song keeps its owner's default (the arena room).
inline bool DryFor(int reverb) { return reverb == 0; }

// The backstop follows the game's own track (review fix: it was the sequence our song started in, which cut a menu song the game
// keeps across 3 -> 75): our song plays on while the track's +408 holds our id and its +388 is 3 (playing) or 4 (stopping: the fade).
inline bool TrackKeepsOurs(uint32_t s408, uint32_t s388, uint32_t our_id) { return our_id && s408 == our_id && (s388 == 3 || s388 == 4); }

// The emitter's +380 when our song ends, as the engine's end callback sub_82AD8A10 sets it for an ended post (through slot 21): 5
// when +380 was 4 (a stop post set it), else 3; -1 = left alone while another post on that emitter is live (its 32-entry list holds
// an entry with +0 set, +24 above 0 and +12 clear: sub_82AD8978's test).
inline int64_t EmitterStateAtEnd(uint32_t cur380, bool other_live) {
  if (other_live) return -1;
  return cur380 == 4 ? 5 : 3;
}

// A stop event the game posts (`name`, on the emitter `posted_on`, 0 = a global post): the fade our song takes, -1 = ours is not
// stopped. Every post of the game passes the post wrappers src\entrance_theme.h hooks (emitter slots 1 to 4 -> sub_82AA6300, the
// global post sub_82AA63A0): the manager's own stop (slot 3 / 4: Stop_All_Audio_GameObject(_Short) on our emitter) and a sound
// scene's Stop_All_Audio (slot 2 or the global post), which ends the engine's theme too. Scopes and fades: entrance_theme
// StopScopeOf / StopFadeMs (Game_Sound_E_S.pck: stop all 0x0104, stop on the game object 0x0105; 2000 / 500 / 200 ms, linear).
inline int StopFadeFor(const char* name, uint32_t posted_on, const Song& ours) {
  if (!ours.id) return -1;
  const entrance_theme::StopScope s = entrance_theme::StopScopeOf(name);
  if (s == entrance_theme::StopScope::None) return -1;
  if (s == entrance_theme::StopScope::GameObject && (!ours.emitter || posted_on != ours.emitter)) return -1;
  return int(entrance_theme::StopFadeMs(name));
}

// Linear fade gain at `elapsed_ms` of a `fade_ms` fade (1 = full).
inline float FadeGain(double elapsed_ms, int fade_ms) {
  if (fade_ms <= 0 || elapsed_ms >= fade_ms) return 0.0f;
  if (elapsed_ms <= 0) return 1.0f;
  return float(1.0 - elapsed_ms / fade_ms);
}

// Emitter slot 14 for one of our ids: 1 = still playing, 0 = ended (the engine's own answers).
inline uint32_t StillPlaying(uint32_t asked, const Song& ours, bool song_plays) { return asked == ours.id && song_plays ? 1u : 0u; }

}  // namespace wwe2k14::victory_theme
