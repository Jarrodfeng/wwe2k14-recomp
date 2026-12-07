// wwe2k14 - S115 GAMEROOT (save slots, docs\DECISIONS.md 2026-12-07 05:4x: "settings, controls and achievements are SHARED across slots; only the
// save and what it needs is per slot"; note docs\research\s115\GAMEROOT.md). Each save slot is its own --user_data_root; what belongs to the
// MACHINE (or the player), not to one save, lives under --wwe2k14_shared_root instead:
//   <shared>\cache\                 the SDK's cache root when --cache_root is not given (shader / pipeline stores, the CAW and picture indexes)
//   <shared>\cache_partition\       the 360 cache partition cache: (MATCH HIGHLIGHTS' Spectacular.rps; CAR.cac / EditEx.cac are refused by
//                                   default, src\kernel_file_open.cpp NtCreateFileOverride; EditEx.cac is cleared at every boot by the game)
//   <shared>\achievements\<TITLE>.toml   the SDK's unlock file (the SDK reads it from <user data> first; OnPostSetup re-points it)
//   <shared>\keybinds.toml          the keyboard binds (src\keybinds_save.h)
// Everything else under <user data> stays per save: the profile folders (<xuid>\545408B2\...), superstars\ (seats.txt, state, seatev, signs,
// logos), titles\logos, arenas\logos, logo_backups\, music\jukebox_custom.txt.
// Empty flag (the default) = the save folder: nothing moves. std only apart from the one cvar (tools\tests\shared_root_test.cpp builds it with
// the rex stubs).
#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>

#include <rex/cvar.h>

REXCVAR_DECLARE(std::string, wwe2k14_shared_root);

namespace wwe2k14::shared_root {

// The flag's text is UTF-8 (both launchers write it so); never through the ANSI code page.
inline std::filesystem::path FromUtf8(const std::string& s) { return std::filesystem::path(std::u8string(s.begin(), s.end())); }

// The machine's folder: the flag's, or the save folder when the flag is empty.
inline std::filesystem::path Resolve(const std::string& flag, const std::filesystem::path& user_data_root) {
  return flag.empty() ? user_data_root : FromUtf8(flag);
}
inline std::filesystem::path Root(const std::filesystem::path& user_data_root) {
  return Resolve(REXCVAR_GET(wwe2k14_shared_root), user_data_root);
}

inline std::filesystem::path CacheRoot(const std::filesystem::path& shared) { return shared / "cache"; }
inline std::filesystem::path CachePartition(const std::filesystem::path& shared) { return shared / "cache_partition"; }
inline std::filesystem::path KeybindsFile(const std::filesystem::path& shared) { return shared / "keybinds.toml"; }
// The SDK's own name (KernelState::LoadAchievementsData: "achievements" / "{:08X}.toml" of the title id).
inline std::filesystem::path AchievementsFile(const std::filesystem::path& shared, uint32_t title_id) {
  char name[24];
  std::snprintf(name, sizeof name, "%08X.toml", unsigned(title_id));
  return shared / "achievements" / name;
}

// OnConfigurePaths: the SDK's DEFAULT cache (<user data>\cache) moves to <shared>\cache. An explicit --cache_root (cache_flag_default false,
// as the phone's GameActivity passes) or a cache somewhere else stays where it is. True = moved.
inline bool MoveCache(const std::filesystem::path& shared, const std::filesystem::path& user_data_root, bool cache_flag_default,
                      std::filesystem::path& cache_root) {
  if (shared == user_data_root || !cache_flag_default || cache_root != user_data_root / "cache") return false;
  cache_root = CacheRoot(shared);
  return true;
}

}  // namespace wwe2k14::shared_root
