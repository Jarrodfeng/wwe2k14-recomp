// S112 TRONAUTOON: giving a tron a custom video turns the launcher's videos switch on by itself. Jarrod (2026-12-04, asked whether
// assigning a custom tron should switch USE MY VIDEOS on automatically or stay manual): "Automatically." Copyright (c) the wwe2k14-recomp
// authors. BSD-3-Clause. Header only, no game or SDK includes.
// Why: with the switch off the game is not given the mods folder (the launchers' GameArgs / the phone's MakeContext), so a custom tron
// plays nothing new. The switch is ONE setting per launcher for every mods-folder video and song: the PC launcher's Settings::mods (its
// TRONS / TITLES page calls it USE MY VIDEOS, its MUSIC page USE MY MUSIC) and the phone's Settings::music (USE MY MUSIC on the MUSIC
// page, USE MY VIDEOS on the TRONS page). Turning it on for a tron therefore turns the player's custom music on too: that is what the
// switch means.
// Used by one helper per launcher, next to the assignment calls: the PC launcher's App::VideosOnAfter (src\launcher\app\trons_media.inc)
// and the phone's App::TronVideosOn (src\launcher_mobile\trons_page.inc). Unit: tools\tests\trons_page_test.cpp.
#pragma once

#include <string>

namespace wwe2k14::tron_auto_on {

// What a player did to a tron number.
enum class Change {
  kAssign,  // a video given to a tron number (a superstar's tron, a title, a custom tron's new video, a custom tron copied to a superstar)
  kAdd,     // a new custom tron (a number of its own, listed in the game's MOVIE list)
  kRefill,  // a custom tron given its missing video again
  kRevert,  // a tron back to the game's own
  kDelete,  // a custom tron removed
};

// After a change: an assignment that succeeded (err empty) turns `videos_on` on; a revert or a delete never changes it (the player
// turns it off himself). true = it was turned on now: the caller saves its settings, once (false when it was on already).
inline bool AfterChange(Change c, const std::string& err, bool& videos_on) {
  if (!err.empty() || videos_on || c == Change::kRevert || c == Change::kDelete) return false;
  videos_on = true;
  return true;
}

}  // namespace wwe2k14::tron_auto_on
