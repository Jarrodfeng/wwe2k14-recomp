// wwe2k14 launcher - S113 LOGOSLOTS-F (docs\research\s113\LOGOSLOTS_F.md; Jarrod 2026-12-02: "for now players should be happy with 5x
// the original games limit"): the Create-a-Logo slot count the player picks in a launcher (the PC's Mods -> Logos, the phone's MODS >
// LOGOS) and the flag every game start carries. The game takes 20 (the console's) or 100 (src\logo_slots.h, --wwe2k14_logo_slots, fixed
// per run); a save's logo file holds its own count (logo_save_core.h LogoSlotCount). std only: the PC's launcher_core.h and the phone's
// mobile_settings.h (which have no stb_image) include it, and logo_save_core.h takes kLogoSlots / kLogoSlotsMax from here.
#pragma once

#include <algorithm>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace launcher {

inline constexpr int kLogoSlots = 20;      // the stock game's count: every file it makes, and the setting's default
inline constexpr int kLogoSlotsMax = 100;  // the most a file may hold, and the setting's other choice
inline constexpr std::string_view kLogoSlotsFlag = "--wwe2k14_logo_slots=";

// A stored setting as the game reads its switch (src\logo_slots.h Count: 100, anything else 20).
inline int LogoSlotsSetting(int v) { return v == kLogoSlotsMax ? kLogoSlotsMax : kLogoSlots; }

// The flag a game start carries for the setting.
inline std::string LogoSlotsFlag(int setting) { return std::string(kLogoSlotsFlag) + std::to_string(LogoSlotsSetting(setting)); }

// The count a command line starts the game at: its LAST --wwe2k14_logo_slots= value (a later flag wins), read as the game reads it;
// 20 when there is none (the game's default).
inline int LogoSlotsInArgs(std::string_view args) {
  const size_t at = args.rfind(kLogoSlotsFlag);
  if (at == std::string_view::npos) return kLogoSlots;
  return LogoSlotsSetting(std::atoi(std::string(args.substr(at + kLogoSlotsFlag.size(), 8)).c_str()));
}

// The highest --wwe2k14_logo_slots= value a command line asks for (the launcher's own flag, or a higher one typed in Extra flags), each read
// as the game reads it; 0 when it has none (a run that is not on the player's save: the determinism check).
inline int LogoSlotsHighestInArgs(std::string_view args) {
  int best = 0;
  for (size_t at = args.find(kLogoSlotsFlag); at != std::string_view::npos; at = args.find(kLogoSlotsFlag, at + 1))
    best = std::max(best, LogoSlotsSetting(std::atoi(std::string(args.substr(at + kLogoSlotsFlag.size(), 8)).c_str())));
  return best;
}
inline int LogoSlotsHighestInArgs(const std::vector<std::string>& args) {  // (the phone's argument list)
  int best = 0;
  for (const std::string& a : args)
    if (a.rfind(kLogoSlotsFlag, 0) == 0) best = std::max(best, LogoSlotsInArgs(a));
  return best;
}

// The command line with every --wwe2k14_logo_slots= taken out and the run's count put at the end: the one value the game sees.
inline std::string SetLogoSlotsInArgs(std::string args, int slots) {
  for (size_t at = args.find(kLogoSlotsFlag); at != std::string::npos; at = args.find(kLogoSlotsFlag, at)) {
    size_t end = args.find(' ', at);
    end = end == std::string::npos ? args.size() : end + 1;  // (the token and the space after it)
    if (end == args.size() && at > 0 && args[at - 1] == ' ') --at;  // (the last token: the space before it)
    args.erase(at, end - at);
  }
  return args + (args.empty() ? "" : " ") + LogoSlotsFlag(slots);
}
inline void SetLogoSlotsInArgs(std::vector<std::string>& args, int slots) {
  args.erase(std::remove_if(args.begin(), args.end(), [](const std::string& a) { return a.rfind(kLogoSlotsFlag, 0) == 0; }), args.end());
  args.push_back(LogoSlotsFlag(slots));
}

}  // namespace launcher
