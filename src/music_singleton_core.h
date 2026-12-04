// wwe2k14 - GBF-6 (docs\GAME_BUG_FIXES.md, S112 JUKEPLAY review R1): the rule with no game in it. The hook is
// src\music_singleton.h; the finding is docs\research\s112\JUKEPLAY.md (Review). Host proof: tools\music\music_singleton_test.cpp.
//
// The game lets ONE XMP player hold the USER PLAYLIST music at a time: the word 0x8392982C (claimed by sub_82AF66C8 only when 0,
// owner test sub_82AF6718, cleared by sub_82AF66F0). A music manager's 9998 (USER PLAYLIST) track claims it in its prepare
// (sub_82ACDAC8, which marks the track failed when another player holds it), and the manager's track stop (sub_82ACCA50, and the
// stop-all sub_82ACCC20) clears it only while the player's state code still has bit 8 (playing or paused). A USER PLAYLIST that ended
// by itself (ours play one song; a Dashboard playlist that ran out) is stopped with bit 8 clear, so the word stays held by that
// manager's player for good, and every other player's USER PLAYLIST track then fails (the other managers, the jukebox preview, the
// Create-an-Entrance editor's sub-player).
//
// The fix, on purpose not the game's code: after the game's own stop of a manager, its player that still holds the word is released
// when the XMP music is idle (state code without bit 8) and no live 9998 track of that manager still needs it (one prepared and
// waiting to start keeps it: the start, sub_82ACDCE8, stops the previous track before it starts the new one).
#pragma once

#include <cstdint>
#include <vector>

namespace wwe2k14::music_singleton {

inline constexpr uint32_t kUserPlaylistId = 9998;
inline constexpr uint32_t kPlayingBit = 8;  // the XMP player's state code (sub_82AF6B90): idle 1, playing 8, paused 72

// One track of the manager's list, as the game's handlers test it: live = +384 == 0; USER PLAYLIST = +288 == 0 && +292 == 9998.
struct TrackView {
  bool live = false;
  bool user_playlist = false;
};

// True when the game's stop left the word held by `player` with nothing that needs it.
inline bool NeedsRelease(uint32_t holder, uint32_t player, uint32_t state_code, const std::vector<TrackView>& tracks) {
  if (!player || holder != player) return false;
  if (state_code & kPlayingBit) return false;  // still playing / paused: the game's own stop releases it
  for (const TrackView& t : tracks) {
    if (t.live && t.user_playlist) return false;  // a 9998 track of this manager is prepared or starting
  }
  return true;
}

// The game's rules on the word, for the host proof: claim (sub_82AF66C8), owner (sub_82AF6718), release (sub_82AF66F0) and a 9998
// prepare (sub_82ACDAC8 +104..+154: claimed or already owned, else the track fails).
struct Singleton {
  uint32_t word = 0;
  bool Claim(uint32_t p) {
    if (word) return false;
    word = p;
    return true;
  }
  bool Owns(uint32_t p) const { return word == p; }
  void Release() { word = 0; }
  bool Prepare(uint32_t p) { return Claim(p) || Owns(p); }
};

}  // namespace wwe2k14::music_singleton
