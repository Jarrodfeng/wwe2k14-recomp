// wwe2k14 - a custom wrestler theme starts and stops where the game's own entrance theme does (S112 VICTORYTHEME2, 0 game runs).
// Pure decisions, no game, SDK or OS includes: the hooks are src\entrance_theme.h; unit tools\audio\entrance_theme_unit.cpp;
// the hook sites (kSites) are checked against the listing and the coverage scenarios by tools\audio\entrance_theme_sites_test.py.
//
// The game's entrance theme [C, docs\research\s112\VICTORYTHEME2.md]: the entrance's sound scene (sound.pac, picked by the
// entrance bank id in sub_82336548) holds a music command pair: prepare Play_MUS_%MUSICID%_%VARIATION%_%MUSICMODE%
// (sub_82AF1B80, phase 3) and post it on the emitter named G_MUS (sub_82AF0C78, phase 5: emitter slot 2 sub_82AD8C38 -> the post
// wrapper sub_82AA6300; with no such emitter the global post sub_82AA63A0). The same scene posts Stop_All_Audio through the same
// post command at phases 6 and 7: that is how the game ends its theme. Ours answers that post and ends at that stop.
#pragma once

#include <cstdint>
#include <cstring>

namespace wwe2k14::entrance_theme {

// Return addresses of the hooked calls: each is the instruction after a bl to `callee` inside `func` (kSites).
inline constexpr uint32_t kRetPrepareExpand = 0x82AF1C84;  // music command prepare sub_82AF1B80: the name expansion
inline constexpr uint32_t kRetPostExpand = 0x82AF0D74;     // music command post sub_82AF0C78: the name expansion
inline constexpr uint32_t kRetActionPost = 0x82AD8CA0;     // emitter slot 2 sub_82AD8C38 (post on a named emitter): the post
inline constexpr uint32_t kRetActionGlobal = 0x82AF0ECC;   // sub_82AF0C78, no emitter of that name: the global post

// The sites, for tools\audio\entrance_theme_sites_test.py: {return address, function holding the call, callee, the coverage
// scenario the report's path runs in, the functions that must all have run there}.
struct Site {
  uint32_t ret, func, callee;
  const char* scenario;
  const char* path;
};
inline constexpr Site kSites[] = {
    {0x82AF1C84, 0x82AF1B80, 0x82ACFDE0, "entrances", "82AF1B80 82ACFDE0"},
    {0x82AF0D74, 0x82AF0C78, 0x82ACFDE0, "entrances", "82AF0C78 82ACFDE0"},
    {0x82AD8CA0, 0x82AD8C38, 0x82AA6300, "entrances", "82AF0C78 82AD8C38 82AA6300"},
    {0x82AF0ECC, 0x82AF0C78, 0x82AA63A0, "entrances", "82AF0C78 82AA63A0"},
};

// "Play_MUS_0343_0_0" -> 343; -1 for anything else.
inline int ThemeId(const char* name) {
  if (std::strncmp(name, "Play_MUS_", 9) != 0) return -1;
  int id = 0, digits = 0;
  for (const char* p = name + 9; *p >= '0' && *p <= '9' && digits < 6; ++p, ++digits) id = id * 10 + (*p - '0');
  return digits ? id : -1;
}

// The game's stop events, by the scope of their Wwise stop action (Game_Sound_E_S.pck: Stop_All_Audio / _Short hold action
// 0x0104 = stop all; Stop_All_Audio_GameObject / _Short hold 0x0105 = stop all on the game object the event is posted on).
enum class StopScope : uint8_t { None, All, GameObject };
inline StopScope StopScopeOf(const char* name) {
  if (!std::strcmp(name, "Stop_All_Audio") || !std::strcmp(name, "Stop_All_Audio_Short")) return StopScope::All;
  if (!std::strcmp(name, "Stop_All_Audio_GameObject") || !std::strcmp(name, "Stop_All_Audio_GameObject_Short")) {
    return StopScope::GameObject;
  }
  return StopScope::None;
}

// The song of ours that answers the game's theme (id -1 = none plays).
struct Song {
  int id = -1;
  uint32_t emitter = 0;  // the emitter object the game posted the theme on (0 = a global post)
};

enum class Act : uint8_t { Original, Answer };
struct PostDecision {
  Act act = Act::Original;  // Original: the game's post runs; Answer: ours answers it and the engine is not asked
  bool start = false;       // start the song (false: the same theme of ours already plays; it is kept)
  bool stop_ours = false;   // the game ends its theme here: ours stops (before the original runs)
};

// A post on an emitter (sub_82AA6300: r6 = name, r7 = emitter). pending = the theme name the music command's expansion kept for
// a song of ours ("" = none).
inline PostDecision OnEmitterPost(uint32_t lr, const char* name, uint32_t emitter, const char* pending, const Song& ours) {
  PostDecision d;
  const StopScope s = StopScopeOf(name);
  if (s != StopScope::None) {
    d.stop_ours = ours.id >= 0 && (s == StopScope::All || (ours.emitter != 0 && ours.emitter == emitter));
    return d;
  }
  const int id = ThemeId(name);
  if (id < 0) return d;
  if (lr == kRetActionPost && pending[0] && !std::strcmp(pending, name)) d.act = Act::Answer;
  d.start = d.act == Act::Answer && ours.id != id;
  d.stop_ours = ours.id >= 0 && id != ours.id;  // the game posts another theme: ours ends (Session 33's "next theme")
  return d;
}

// A global post (sub_82AA63A0: r5 = name, r7 = the end callback, 0 = none). Only the music command's own global post (its
// emitter name found no emitter) of the kept name is answered; a WAITPOST post (a callback) stays the game's.
inline PostDecision OnGlobalPost(uint32_t lr, const char* name, uint32_t callback, const char* pending, const Song& ours) {
  PostDecision d;
  if (StopScopeOf(name) == StopScope::All) {
    d.stop_ours = ours.id >= 0;
    return d;
  }
  const int id = ThemeId(name);
  if (id < 0) return d;
  if (lr == kRetActionGlobal && callback == 0 && pending[0] && !std::strcmp(pending, name)) d.act = Act::Answer;
  d.start = d.act == Act::Answer && ours.id != id;
  d.stop_ours = ours.id >= 0 && id != ours.id;
  return d;
}

// The fade of each stop, from its Wwise stop action (Game_Sound_E_S.pck: TransitionTime, linear curve): Stop_All_Audio 2000 ms,
// Stop_All_Audio_Short 200 ms, Stop_All_Audio_GameObject 500 ms, Stop_All_Audio_GameObject_Short 200 ms. 0 = not one of them.
// (No match-clock rule: every scene with the music set holds a Stop_All_Audio set except 3002, whose stop set ends commentary,
// crowds, SFX and the ring announcer but not the music: there the game's theme plays on, and so does ours.)
inline uint32_t StopFadeMs(const char* name) {
  if (!std::strcmp(name, "Stop_All_Audio")) return 2000;
  if (!std::strcmp(name, "Stop_All_Audio_GameObject")) return 500;
  if (!std::strcmp(name, "Stop_All_Audio_Short") || !std::strcmp(name, "Stop_All_Audio_GameObject_Short")) return 200;
  return 0;
}

}  // namespace wwe2k14::entrance_theme
