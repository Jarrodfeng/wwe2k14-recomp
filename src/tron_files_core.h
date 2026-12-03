// wwe2k14 - S114 TRONSPHONE: a tron REPLACEMENT's files in the mods folder's titantron folder (<mods>\titantron\NNN.<ext>, the files the game
// plays instead of its own movies\titantron\NNN.bik2: src\mods.h FindTron, src\tron_shim.h). Portable, std only: the PC launcher
// (src\launcher\launcher_core.h AssignTron / RevertTron / AllOverrides) and the phone launcher's MODS > TRONS page
// (src\launcher_mobile\trons_page.inc) both call THIS, so which file plays, what a replacement removes and what counts as one is one rule.
// The custom tron SLOTS (their numbers, custom.txt) are src\tron_slots_core.h / src\tron_slots_ui_core.h; their video goes in through
// Assign here like any tron's.
#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <string>
#include <system_error>

#include "tron_slots_core.h"  // kTronExts (the game's order), IsSlotId, FileFor

namespace wwe2k14::tron_files {

namespace fs = std::filesystem;
namespace core = wwe2k14::tron_slots_core;

inline std::string U8(const fs::path& p) {
  const auto s = p.u8string();
  return std::string(s.begin(), s.end());
}
inline std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
// "500.alpha.mp4" -> ".alpha.mp4", "343.MP4" -> ".mp4": the part of a file name after its first dot, lower case.
inline std::string TronExt(const fs::path& f) {
  const std::string n = Lower(U8(f.filename()));
  const size_t dot = n.find('.');
  return dot == std::string::npos ? std::string() : n.substr(dot);
}
// A stacked-alpha video (colour on top, alpha below): ".alpha." in its name.
inline bool IsStackedAlpha(const fs::path& f) { return Lower(U8(f.filename())).find(".alpha.") != std::string::npos; }
inline bool IsTronExt(const std::string& ext) {
  return std::find_if(std::begin(core::kTronExts), std::end(core::kTronExts), [&](const char* e) { return ext == e; }) !=
         std::end(core::kTronExts);
}

// The extension a video gets as tron NNN: its own (".mp4", ".mov", ".mkv", ".bik2"), ".alpha" put first when it is stacked alpha (the
// flag, or ".alpha." in its name; never for .bik2). "" when the game cannot play it.
inline std::string AssignedExt(const fs::path& src, bool stacked_alpha) {
  std::string ext = Lower(U8(src.extension()));
  if (ext != ".bik2" && (stacked_alpha || IsStackedAlpha(src))) ext = ".alpha" + ext;
  return IsTronExt(ext) ? ext : std::string();
}

// Puts `src` at <dir>\<tron>.<ext> and removes every other video of that number (the game plays the first in kTronExts order). Through a
// ".part" file renamed when whole, so a reader never sees half a video. `move` = src is our own staged copy (the phone's picker): it is
// renamed (copied, then removed, when it is on another drive) instead of copied. Returns "" or the reason.
inline std::string Assign(const fs::path& dir, int tron, const fs::path& src, bool stacked_alpha = false, bool move = false) {
  std::error_code ec;
  if (tron < 0) return "no tron number";
  if (!fs::is_regular_file(src, ec)) return "file not found: " + U8(src);
  const std::string ext = AssignedExt(src, stacked_alpha);
  if (ext.empty()) return "use a .mp4, .mov, .mkv or .bik2 file";
  fs::create_directories(dir, ec);
  const fs::path dst = dir / (std::to_string(tron) + ext);
  const fs::path tmp = dir / (std::to_string(tron) + ext + ".part");
  ec.clear();
  if (move) fs::rename(src, tmp, ec);
  if (!move || ec) {
    ec.clear();
    fs::copy_file(src, tmp, fs::copy_options::overwrite_existing, ec);
    if (ec) return "copy failed: " + ec.message();
    if (move) fs::remove(src, ec);
  }
  for (const char* e : core::kTronExts) {
    if (ext == e) continue;
    fs::remove(dir / (std::to_string(tron) + e), ec);
  }
  ec.clear();
  fs::rename(tmp, dst, ec);
  if (ec) {
    const std::string why = "rename failed: " + ec.message();
    fs::remove(tmp, ec);
    return why;
  }
  return "";
}

// Removes tron `tron`'s replacement: every video of the number and its banner choice (NNN.banner.txt / .mp4 / .mov / .mkv: the banner
// belongs to the replacement). Returns how many videos went.
inline int Revert(const fs::path& dir, int tron) {
  int n = 0;
  std::error_code ec;
  for (const char* e : core::kTronExts) n += fs::remove(dir / (std::to_string(tron) + e), ec) ? 1 : 0;
  const std::string stem = std::to_string(tron) + ".banner";
  for (const char* e : {".txt", ".mp4", ".mov", ".mkv"}) fs::remove(dir / (stem + e), ec);
  return n;
}

// Every stock tron's replacement in the folder, by number: the file that plays (FileFor's order). A custom slot's video is not a
// replacement (the custom trons own it: a "revert all" must never delete it), nor is a banner video or a ".part".
inline std::map<int, fs::path> Overrides(const fs::path& dir) {
  std::map<int, fs::path> out;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    if (!e.is_regular_file(ec)) continue;
    const std::string name = U8(e.path().filename());
    const std::string stem = name.substr(0, name.find('.'));
    if (stem.empty() || stem.size() > 6 || !std::all_of(stem.begin(), stem.end(), [](char c) { return c >= '0' && c <= '9'; })) continue;
    if (!IsTronExt(TronExt(e.path()))) continue;
    const int id = std::stoi(stem);
    if (core::IsSlotId(id)) continue;
    if (!out.count(id) || core::FileFor(dir, id) == e.path()) out[id] = e.path();
  }
  return out;
}

// True when the folder holds any video the game would play from it (a replacement or a custom slot's video): what makes the phone
// launcher hand the game the mods folder for videos alone.
inline bool AnyVideo(const fs::path& dir) {
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    if (!e.is_regular_file(ec)) continue;
    const std::string name = U8(e.path().filename());
    const std::string stem = name.substr(0, name.find('.'));
    if (!stem.empty() && std::all_of(stem.begin(), stem.end(), [](char c) { return c >= '0' && c <= '9'; }) && IsTronExt(TronExt(e.path())))
      return true;
  }
  return false;
}

}  // namespace wwe2k14::tron_files
