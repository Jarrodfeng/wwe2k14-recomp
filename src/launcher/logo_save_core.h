// wwe2k14 launcher - Create-a-Logo import, the part both launchers share (S113 ANDLOGO: moved out of logo_save.h so the phone launcher,
// src\launcher_mobile, imports logos with the same code as the PC's Mods -> Logos page). No UI code and no Windows API here: the save
// reader, the backups (their folder is the caller's: the PC's LocalDataDir()\backups, the phone's <files>/logo_backups) and the job plan.
// S113 LOGOWRITE: the pictures are written straight into the save by logo_write.h (no game run; the input script and its check are gone).
// The PC's own wrappers (BackupRoot, ListBackups, MakeBackup, RestoreBackup) stay in logo_save.h. Format: docs\systems\save_logos.md.
//
// Needs stb_image.h (stbi_zlib_decode_buffer) included before this header (launcher_main.cpp and mobile_main.cpp do, once, with the
// implementation; including it again here would compile the implementation twice).

#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "logo_slots_setting.h"  // S113 LOGOSLOTS-F: kLogoSlots, kLogoSlotsMax (the launchers' logo slot setting shares them)

namespace launcher {

namespace fs = std::filesystem;

// This file's own helpers (the PC's launcher_core.h has same-named ones in `launcher`; the phone has no launcher_core.h).
namespace logo_core {
inline std::string Str(const fs::path& p) {  // a path as UTF-8 (launcher_core.h PathStr gives the same bytes on the PC)
  const std::u8string s = p.u8string();
  return std::string(s.begin(), s.end());
}
inline uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
inline uint32_t Le32(const uint8_t* p) { return uint32_t(p[3]) << 24 | uint32_t(p[2]) << 16 | uint32_t(p[1]) << 8 | p[0]; }
inline std::string Lower(std::string s) {
  for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
}  // namespace logo_core

// S113 LOGOSLOTS (docs\research\s113\LOGOSLOTS.md): a file's slot count is its size: 8 header bytes, N slots, the trailing word.
// kLogoSlots is the stock game's N (every file it makes today); a file may hold up to kLogoSlotsMax once the game's own code takes the
// larger count (the LOGOSLOTS game families). The readers and writers here take N from the file (LogoSlotCount), never a constant.
// (kLogoSlots and kLogoSlotsMax: logo_slots_setting.h.)
inline constexpr size_t kLogoSlotBytes = 0x50468;
inline constexpr size_t kLogoHeaderBytes = 8;
inline constexpr size_t LogoBlobBytesFor(int slots) { return kLogoHeaderBytes + size_t(slots) * kLogoSlotBytes + 4; }
inline constexpr size_t kLogoBlobBytes = LogoBlobBytesFor(kLogoSlots);  // the stock file
// The slot count of an inflated blob of `bytes`: N when bytes = LogoBlobBytesFor(N), kLogoSlots <= N <= kLogoSlotsMax; else 0.
inline int LogoSlotCount(size_t bytes) {
  if (bytes < LogoBlobBytesFor(kLogoSlots) || bytes > LogoBlobBytesFor(kLogoSlotsMax)) return 0;
  const size_t body = bytes - kLogoHeaderBytes - 4;
  return body % kLogoSlotBytes == 0 ? int(body / kLogoSlotBytes) : 0;
}
inline constexpr const char* kTitleId = "545408B2";

struct LogoSlot {
  bool used = false;
  int w = 0, h = 0;
  std::string date;           // "2026-10-17 01:15" (UTC, from the save)
  std::vector<uint8_t> rgba;  // w x h RGBA (used slots only)
};

struct LogoSave {
  fs::path user_root;   // the game's user data folder
  fs::path title_dir;   // <user root>\<profile>\545408B2 (empty: no save yet)
  fs::path file;        // ...\00000001\00PaintTool.pt\SaveData.Dat (may not exist: no logo saved yet)
  bool save_exists = false;   // the main save (SaveData.dat) is there: the game has been played and saved once
  bool logos_file = false;    // 00PaintTool.pt exists
  std::string error;          // the logo file exists but can't be read
  std::vector<LogoSlot> slots = std::vector<LogoSlot>(kLogoSlots);  // one per slot of the file (20 free ones while there is no file)
  int file_slots = 0;  // S113 LOGOSLOTS-F: the logo file's own count (0: no file, or unreadable); WithLogoSlots may give `slots` more
  int Free() const {
    int n = 0;
    for (const auto& s : slots) n += !s.used;
    return n;
  }
};

// <user root>\<profile>\545408B2 holding a main save (the first profile folder that has one).
inline fs::path FindTitleDir(const fs::path& user_root) {
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(user_root, ec)) {
    if (!e.is_directory()) continue;
    const fs::path t = e.path() / kTitleId;
    if (fs::is_regular_file(t / "00000001" / "SaveData.dat" / "SaveData.Dat", ec)) return t;
  }
  return {};
}

// The inflated blob of 00PaintTool.pt (4 "ZLIB" blocks), or an error.
inline bool ReadLogoBlob(const fs::path& file, std::vector<uint8_t>& blob, std::string& err) {
  std::ifstream f(file, std::ios::binary);
  std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (d.empty()) return err = "can't read the logo save", false;
  blob.clear();
  size_t off = 0;
  while (off + 16 <= d.size() && std::memcmp(&d[off], "ZLIB", 4) == 0) {
    const uint32_t csize = logo_core::Le32(&d[off + 8]), usize = logo_core::Le32(&d[off + 12]);
    if (off + 16 + csize > d.size() || usize > (64u << 20)) return err = "logo save: a block runs past the end", false;
    const size_t at = blob.size();
    blob.resize(at + usize);
    const int n = stbi_zlib_decode_buffer(reinterpret_cast<char*>(blob.data() + at), int(usize),
                                          reinterpret_cast<const char*>(&d[off + 16]), int(csize));
    if (n != int(usize)) return err = "logo save: a block does not decompress", false;
    off += 16 + csize;
  }
  if (LogoSlotCount(blob.size()) == 0)
    return err = "logo save: unexpected size " + std::to_string(blob.size()) + " (not 20 to " + std::to_string(kLogoSlotsMax) +
                 " whole slots)", false;
  return true;
}

inline LogoSave ReadLogoSave(const fs::path& user_root, bool pixels = true) {
  LogoSave s;
  s.user_root = user_root;
  s.title_dir = FindTitleDir(user_root);
  if (s.title_dir.empty()) return s;
  s.save_exists = true;
  s.file = s.title_dir / "00000001" / "00PaintTool.pt" / "SaveData.Dat";
  std::error_code ec;
  s.logos_file = fs::is_regular_file(s.file, ec);
  if (!s.logos_file) return s;  // no logo saved yet: all 20 free
  std::vector<uint8_t> b;
  if (!ReadLogoBlob(s.file, b, s.error)) return s;
  const int n = LogoSlotCount(b.size());
  s.file_slots = n;
  s.slots.assign(size_t(n), LogoSlot{});
  for (int i = 0; i < n; ++i) {
    const uint8_t* r = b.data() + kLogoHeaderBytes + size_t(i) * kLogoSlotBytes;
    LogoSlot& sl = s.slots[size_t(i)];
    sl.used = logo_core::Be32(r) == 1;
    if (!sl.used) continue;
    sl.w = int(logo_core::Be32(r + 0x40)), sl.h = int(logo_core::Be32(r + 0x44));
    const uint8_t* dt = r + 0x5045C;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02u %02u:%02u", unsigned(dt[0] << 8 | dt[1]), dt[2], dt[3], dt[4], dt[5]);
    sl.date = buf;
    if (!pixels || sl.w <= 0 || sl.h <= 0 || sl.w > 256 || sl.h > 256) continue;
    sl.rgba.resize(size_t(sl.w) * sl.h * 4);
    const uint8_t* px = r + 0x48;  // ARGB, big-endian words
    for (size_t p = 0; p < size_t(sl.w) * sl.h; ++p)
      sl.rgba[p * 4] = px[p * 4 + 1], sl.rgba[p * 4 + 1] = px[p * 4 + 2], sl.rgba[p * 4 + 2] = px[p * 4 + 3],
                  sl.rgba[p * 4 + 3] = px[p * 4];
  }
  return s;
}

// The grid position of slot i: page i / 10, row 0/1, column 0-4 (the game's grid, 10 a page). "Slot 1" in the UI = index 0.
inline int SlotRow(int i) { return (i % 10) / 5; }
inline int SlotX(int i) { return (i / 10) * 5 + i % 5; }  // the rows run across both pages: RIGHT from column 5 = page 2

// ---------------------------------------------------------------------------------------------------------------
// Backups: the whole <profile>\545408B2 folder (logos, wrestlers, arenas and their headers), in dated folders under `root`.

struct Backup {
  fs::path dir;       // <root>\YYYYMMDD_HHMMSS
  std::string label;  // "2026-10-17 12:30:05  before logo import"
  std::string source; // the save folder it was copied from (note.txt line 2)
};

// The same folder, however it is written (slashes, case, "..").
inline bool SamePath(const fs::path& a, const fs::path& b) {
  std::error_code ec;
  return logo_core::Lower(logo_core::Str(fs::weakly_canonical(a, ec).make_preferred())) ==
         logo_core::Lower(logo_core::Str(fs::weakly_canonical(b, ec).make_preferred()));
}

// The backups under `root` of the save folder `title_dir` (empty: all), newest first.
inline std::vector<Backup> ListBackupsIn(const fs::path& root, const fs::path& title_dir = {}) {
  std::vector<Backup> out;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(root, ec)) {
    if (!e.is_directory() || !fs::exists(e.path() / kTitleId, ec)) continue;
    const std::string n = logo_core::Str(e.path().filename());
    Backup b{e.path(), n.size() >= 15 ? n.substr(0, 4) + "-" + n.substr(4, 2) + "-" + n.substr(6, 2) + " " +
                                            n.substr(9, 2) + ":" + n.substr(11, 2) + ":" + n.substr(13, 2)
                                      : n};
    std::ifstream note(e.path() / "note.txt");
    std::string why;
    if (std::getline(note, why) && !why.empty()) b.label += "  " + why;
    std::getline(note, b.source);
    if (!title_dir.empty() && !SamePath(fs::u8path(b.source), title_dir)) continue;
    out.push_back(b);
  }
  std::sort(out.begin(), out.end(), [](const Backup& a, const Backup& b) { return a.dir > b.dir; });  // newest first
  return out;
}

inline std::string NowStamp(const char* fmt) {
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
#if defined(_WIN32)
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);  // S113 ANDLOGO: the phone
#endif
  char b[32];
  std::strftime(b, sizeof(b), fmt, &tm);
  return b;
}

// Copies title_dir to a new dated backup under `root` and keeps the newest 10 of that save. Returns "" or the reason it failed.
inline std::string MakeBackupIn(const fs::path& root, const fs::path& title_dir, const std::string& why, fs::path* made = nullptr) {
  std::error_code ec;
  if (title_dir.empty() || !fs::is_directory(title_dir, ec)) return "no save to back up";
  fs::path dir = root / NowStamp("%Y%m%d_%H%M%S");
  for (int n = 2; fs::exists(dir, ec); ++n) dir = root / (NowStamp("%Y%m%d_%H%M%S") + "_" + std::to_string(n));
  if (!fs::create_directories(dir, ec) && !fs::is_directory(dir)) return "backup failed: can't make " + logo_core::Str(dir) + " (" + ec.message() + ")";
  fs::copy(title_dir, dir / kTitleId, fs::copy_options::recursive, ec);
  if (ec) {
    const std::string why_failed = ec.message();  // (before remove_all, which reuses ec: S113 LOGOSLOTS-F lead)
    std::error_code rm;
    fs::remove_all(dir, rm);
    return "backup failed: " + why_failed;
  }
  std::ofstream(dir / "note.txt") << why << "\n" << logo_core::Str(title_dir) << "\n";
  if (made) *made = dir;
  auto mine = ListBackupsIn(root, title_dir);  // keep this save's newest 10
  for (size_t i = 10; i < mine.size(); ++i) fs::remove_all(mine[i].dir, ec);
  return "";
}

// True when every file under a equals the one at the same place under b (and both have the same files).
inline bool SameTree(const fs::path& a, const fs::path& b) {
  std::error_code ec;
  std::set<std::string> fa, fb;
  for (auto it = fs::recursive_directory_iterator(a, ec); it != fs::recursive_directory_iterator(); it.increment(ec))
    if (it->is_regular_file()) fa.insert(logo_core::Str(fs::relative(it->path(), a, ec)));
  for (auto it = fs::recursive_directory_iterator(b, ec); it != fs::recursive_directory_iterator(); it.increment(ec))
    if (it->is_regular_file()) fb.insert(logo_core::Str(fs::relative(it->path(), b, ec)));
  if (fa != fb) return false;
  for (const auto& r : fa) {
    std::ifstream x(a / fs::u8path(r), std::ios::binary), y(b / fs::u8path(r), std::ios::binary);
    std::string sx((std::istreambuf_iterator<char>(x)), {}), sy((std::istreambuf_iterator<char>(y)), {});
    if (sx != sy) return false;
  }
  return true;
}

// Puts a backup back: first a backup of the current save ("before restore", under the same `root`), then the backup's files replace
// title_dir's, then a byte-for-byte check. The game must be closed.
inline std::string RestoreBackupIn(const fs::path& root, const Backup& b, const fs::path& title_dir) {
  std::error_code ec;
  if (title_dir.empty()) return "no save folder to restore into";
  const fs::path src = b.dir / kTitleId;
  if (!fs::is_directory(src, ec)) return "the backup is missing its files";
  // Copy the chosen backup out first: the "before restore" backup below may push the oldest one out of the 10 kept.
  const fs::path tmp = title_dir.parent_path() / (std::string(kTitleId) + ".restoring");
  fs::remove_all(tmp, ec);
  fs::copy(src, tmp, fs::copy_options::recursive, ec);
  if (ec) {
    fs::remove_all(tmp, ec);
    return "not restored: copy failed (" + ec.message() + ")";
  }
  if (fs::is_directory(title_dir, ec)) {
    if (std::string e = MakeBackupIn(root, title_dir, "before restore"); !e.empty()) {
      fs::remove_all(tmp, ec);
      return "not restored (" + e + ")";
    }
  }
  const fs::path old = title_dir.parent_path() / (std::string(kTitleId) + ".old");
  fs::remove_all(old, ec);
  fs::rename(title_dir, old, ec);
  if (ec) {
    fs::remove_all(tmp, ec);
    return "not restored: the save folder is in use (is the game running?)";
  }
  fs::rename(tmp, title_dir, ec);
  if (ec) {
    fs::rename(old, title_dir, ec);
    return "not restored: rename failed";
  }
  fs::remove_all(old, ec);
  if (!fs::is_directory(src, ec)) return "";  // the restored backup was the oldest and got rotated out (copied first)
  return SameTree(src, title_dir) ? "" : "restored, but the files differ from the backup (check the save)";
}

// ---------------------------------------------------------------------------------------------------------------
// The import plan: which free slot each picture goes into (logo_write.h writes them). Free slots are filled in order of their grid
// column (the game's grid: the rows run across both pages), so the logos appear left to right in the order they were picked.

struct LogoJob {
  int slot = 0;      // 0-19
  fs::path png;
  int size = 256;    // Session 53: the canvas, 256 or 128 (the game's SELECT CANVAS SIZE choice)
};

inline std::vector<LogoJob> PlanLogoJobs(const LogoSave& save, const std::vector<fs::path>& pngs, std::string& err,
                                         int size = 256) {
  std::vector<int> free;  // (S113 LOGOWRITE: both callers refuse a save with no logo file before they plan, so every free slot is free)
  for (int i = 0; i < int(save.slots.size()); ++i)
    if (!save.slots[size_t(i)].used) free.push_back(i);
  if (pngs.size() > free.size()) {
    err = "only " + std::to_string(free.size()) + " free logo slot(s)";
    return {};
  }
  std::vector<int> pick(free.begin(), free.begin() + std::ptrdiff_t(pngs.size()));
  std::sort(pick.begin(), pick.end(), [](int a, int b) {
    return SlotX(a) != SlotX(b) ? SlotX(a) < SlotX(b) : SlotRow(a) < SlotRow(b);
  });
  std::vector<LogoJob> jobs;
  for (size_t i = 0; i < pick.size(); ++i) jobs.push_back({pick[i], pngs[i], size == 128 ? 128 : 256});
  return jobs;
}

}  // namespace launcher
