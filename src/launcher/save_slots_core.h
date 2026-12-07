// wwe2k14 launcher - S115 SLOTCORE: save slots, the core both launchers share (DECISIONS 2026-12-07 05:4x "SAVE SLOTS"; note
// docs\research\s115\SLOTCORE.md). std only + nlohmann/json (both launchers carry it): no Windows API, no UI, no SDL. The PC launcher
// (src\launcher) and the phone launcher (src\launcher_mobile) build their SAVES pages on this API; the unit is tools\tests\save_slots_test.cpp.
//
// Layout (one rule for both launchers and the game):
//   <root>                       the PC's save-folder setting (empty = Documents\wwe2k14) / the phone's save folder: where the slots live
//   <root>\slots\NN\             slot NN (01..10) = the game's --user_data_root for that slot (SlotDir); the game and our sidecars write
//                                there exactly as they wrote into <root> before (the profile folder, superstars\, titles\, arenas\, music\)
//   <root>\slots\NN\slot.json    name, created, last played, logo slot count, the cached counts (the game never reads it)
//   <root>\slots\slots.json      {"active": N}
//   <root>\slots\backups\NN_*    a slot replaced by an import, kept (the newest kKeepBackups per slot)
//   <root>\slots\migrating.json  only while the old save is being moved into a slot (MigrateIfNeeded resumes it after a kill)
// What a slot holds (IsSaveItem, the one list; S115 GAMEROOT's table, src\shared_root.h): every profile folder (16 hex digits; NOT the
// all-zero one, which holds only marketplace content: shared, kSharedNames) with the game's 545408B2\ (SaveData.dat, the .cas / .car / .pt packages, Headers), the SDK's per-game user
// folder 545408B2\, and our sidecars superstars\ (logo store + picture pool, seat state, EV files, signs), titles\ and arenas\ (logo
// sidecars), logo_backups\ (copies of this save's logo file), music\ (jukebox_custom.txt). Shared, never moved or exported (kSharedNames):
// cache\, cache_partition\, achievements\, keybinds.toml. The game finds those under --wwe2k14_shared_root, and the launchers pass <root>
// itself (SharedRoot): the shared things stay exactly where the game kept them before slots, so nothing shared is moved or merged.
//
// Every operation returns "" or the reason it did nothing; nothing is half-done: a new slot folder appears complete (made under a dot
// name, then renamed), a removed one is renamed away before it is deleted, and the migration is a MOVE (rename on the same volume)
// checked file by file (size + CRC-32) against the list it wrote before the first move. An item whose rename Windows refuses (another
// program has something inside it open, even only to read it) is COPIED instead, checked the same way, and its original is deleted once
// the slot is in place (S115 SAVEMOVECOPY; an original that cannot be deleted yet is recorded in slots\leftovers.json and not taken for a save while its files still match the slot's copy: detail::LeftoverState).
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <vector>
#if defined(_WIN32)
#include <fcntl.h>  // S115 SAVEMOVECOPY: detail::ReadError's open (_wsopen_s, _get_doserrno)
#include <io.h>
#include <share.h>
#endif

#include <nlohmann/json.hpp>

#include "../tron_zip.h"            // the zip reader (ReadDirectory / Extract, CRC-checked) and, through it, mlauncher::zip::Writer and char_mods::Inflate
#include "../importer/deflate.h"    // ZlibCompress: the save written again when an import renumbers a song / tron (RenumberSave)
#include "../tron_files_core.h"     // S115 SLOTTRONS: the custom tron band and custom.txt (tron_slots_core.h), a tron file's extension
#include "logo_slots_setting.h"     // kLogoSlots / kLogoSlotsMax / LogoSlotsSetting

namespace saveslots {

namespace fs = std::filesystem;

constexpr int kMaxSlots = 10;
constexpr int kFormat = 1;                         // the export's manifest format
constexpr int kKeepBackups = 3;                    // replaced slots kept per slot
constexpr int kFirstSongId = 6001, kLastSongId = 9000;   // the new-song ids (src\music_slots.h, launcher_core.h NewSong)
inline constexpr const char* kTitleId = "545408B2";
inline constexpr const char* kSlotsDir = "slots";
inline constexpr const char* kSlotFile = "slot.json";
inline constexpr const char* kStateFile = "slots.json";
inline constexpr const char* kJournal = "migrating.json";
inline constexpr const char* kLeftovers = "leftovers.json";  // S115 SAVEMOVECOPY: the originals of a copied move not deleted yet
inline constexpr const char* kBackupsDir = "backups";
inline constexpr const char* kManifest = "wwe2k14_save.json";
inline constexpr const char* kKind = "wwe2k14_save";
inline constexpr const char* kSaveSidecars[] = {"superstars", "titles", "arenas", "logo_backups", "music"};
// S115 SLOTCORE review (main session's call): "0000000000000000" holds only marketplace content (DLC / title updates: the SDK's
// xeXamContentCreate uses xuid 0 for kMarketplaceContent only), never a save: shared, never moved into a slot, never exported.
inline constexpr const char* kMarketplaceProfile = "0000000000000000";
inline constexpr const char* kSharedNames[] = {"cache", "cache_partition", "achievements", "keybinds.toml", "slots", "0000000000000000"};
inline constexpr const char* kSharedRootFlag = "--wwe2k14_shared_root=";   // the game's (S115 GAMEROOT, src\shared_root.h)
inline constexpr const char* kUserDataRootFlag = "--user_data_root=";       // the SDK's

struct SlotInfo {
  int index = 0;              // 1..kMaxSlots
  bool exists = false;
  std::string name;
  std::string last_played;    // "2026-12-07 14:05" local time; "" = never
  int caws = 0, arenas = 0, logos = 0;   // created superstars (not created attires), created arenas, created logos in the save
  std::vector<std::string> needs_dlc;    // the DLC pack ids the save was written with ("2", "6"; DlcLabel names one): MissingDlc compares
  // (beyond the brief's fields)
  std::string created;        // when the slot was made / migrated / imported
  int logo_slots = 0;         // LogoSlotsOf
  bool has_save = false;      // the game has saved into it (an empty slot starts a new save)
  std::string error;          // the save exists but could not be read (the counts are 0)
};

struct ImportInfo {
  std::string name;
  std::vector<std::string> needs_dlc;
  int logo_slots = 0;
  uint64_t bytes = 0;         // what the import writes (save files + songs)
  std::string error;          // "" = a save export this launcher can import
  // (beyond the brief's fields)
  int caws = 0, arenas = 0, logos = 0;
  int songs = 0, trons = 0;   // the new songs and the custom trons it carries (S115 SLOTTRONS)
  std::string exported;       // when it was exported
};

// A song or custom tron of an import whose number the importer already used for a DIFFERENT file (S115 SLOTTRONS; Jarrod 2026-12-07:
// "Imported wins with clash warning on import"): the imported file goes in under the next free number and every save word that held the
// old number is rewritten to it (detail::RenumberSave). ClashWarning is the player's line, on both launchers.
struct SongClash {
  int save_id = 0;            // the number the save's superstars used
  int new_id = 0;             // the number it went in under (= save_id when it was not renumbered)
  std::string file;           // the file it was added as (<mods>\music\new\ or <mods>\titantron\); the save's file name when not added
  bool tron = false;          // a custom tron (else a song)
  bool renumbered = true;     // false: not added (`why`: no free number, or the save could not be changed); the importer's own file stays
  int words = 0;              // the save words rewritten from save_id to new_id
  std::string why;
};

struct ImportResult {
  std::vector<fs::path> songs_added;   // the launcher converts these (its MUSIC add step) so the game plays them
  std::vector<fs::path> trons_added;   // the custom trons put in <mods>\titantron with their custom.txt lines (played as they are)
  std::vector<SongClash> clashes;      // songs / trons whose number the importer already used for another file (ClashWarning)
  fs::path backup;                     // the replaced slot's backup ("" = none)
  int skipped = 0;                     // members that are not part of a save export (left out)
  std::string music_error;             // the save went in but a song did not ("" = every song)
  std::string tron_error;              // the save went in but a tron did not ("" = every tron)
};

// The player's line for one clash (both launchers' import result).
inline std::string ClashWarning(const SongClash& c) {
  const std::string what = c.tron ? "tron" : "song", old = std::to_string(c.save_id);
  if (c.renumbered)
    return "The save's " + what + " " + old + " (" + c.file + ") is now " + what + " " + std::to_string(c.new_id) + ": number " + old +
           " was already used by a different " + what + " here. Its superstars play it under the new number (" + std::to_string(c.words) +
           (c.words == 1 ? " save entry" : " save entries") + " changed).";
  return "The save's " + what + " " + old + " (" + c.file + ") was not added: number " + old + " was already used by a different " + what +
         " here and " + c.why + ". Its superstars play your " + what + " " + old + ".";
}

// ------------------------------------------------------------------------------------------------------------------ helpers
namespace detail {
// planted twins for tools\tests\save_slots_test.cpp ONLY (0 = off): 1 song overwrite, 2 migration corrupts, 3 manifest drops DLC, 4 the
// renumbered save words are not rewritten, 5 a disc tron number is exported (S115 SLOTTRONS), 6 a refused move is not put back (S115
// SAVEMOVEFAIL), 7 a short read taken as the whole file, 8 a slot that cannot be put in place is not put back (SAVEMOVEFAIL review),
// S115 SAVEMOVECOPY: 9 a refused rename is not copied (the v0.5.4.2 rule), 10 the recorded leftovers are taken for a save, 11 a resumed
// move takes a copied item's original for a half-moved save, 12 a changed leftover taken for the slot's copy (deleted) (SAVEMOVECOPY review)
inline int g_plant = 0;
// S115 SAVEMOVECOPY, for the units ONLY (0 = off): the launcher killed at step N of a move. KillPoint throws Killed there, so nothing after
// it runs, as when the process dies: 1 mid-copy (one file of an item copied), 2 every item moved or copied, 3 the slot in place and
// active, 4 the leftovers recorded, 5 the record of the move gone (the originals not deleted yet).
inline int g_kill = 0;
struct Killed {
  int step = 0;
};
inline void KillPoint(int step) {
  if (g_kill == step) throw Killed{step};
}

inline std::string U8(const fs::path& p) {
  const std::u8string s = p.generic_u8string();
  return std::string(s.begin(), s.end());
}
inline std::string U8Native(const fs::path& p) {  // (a flag's path: the platform's separators)
  const std::u8string s = p.u8string();
  return std::string(s.begin(), s.end());
}
inline std::string Now(const char* fmt) {
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
#if defined(_WIN32)
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char b[40];
  std::strftime(b, sizeof b, fmt, &tm);
  return b;
}
inline std::string NowText() { return Now("%Y-%m-%d %H:%M"); }
inline std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
inline std::string TwoDigits(int i) {
  char b[8];
  std::snprintf(b, sizeof b, "%02d", i);
  return b;
}
inline bool ValidIndex(int i) { return i >= 1 && i <= kMaxSlots; }
inline std::string BadIndex(int i) {
  return "there are " + std::to_string(kMaxSlots) + " save slots (slot " + std::to_string(i) + " is not one)";
}
inline uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
inline uint32_t Be16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
inline uint32_t Le32(const uint8_t* p) { return uint32_t(p[3]) << 24 | uint32_t(p[2]) << 16 | uint32_t(p[1]) << 8 | p[0]; }

inline bool ReadAll(const fs::path& f, std::vector<uint8_t>& out, uint64_t cap) {
  out.clear();
  std::error_code ec;
  const auto n = fs::file_size(f, ec);
  if (ec || n == 0 || n > cap) return false;
  std::ifstream in(f, std::ios::binary);
  if (!in) return false;
  out.resize(size_t(n));
  in.read(reinterpret_cast<char*>(out.data()), std::streamsize(n));
  return bool(in);
}

// A whole file's CRC-32 (the zip's), streamed.
inline bool FileCrc(const fs::path& f, uint32_t& crc, uint64_t& size) {
  std::ifstream in(f, std::ios::binary);
  if (!in) return false;
  crc = 0, size = 0;
  std::vector<char> buf(1 << 16);
  while (in) {
    in.read(buf.data(), std::streamsize(buf.size()));
    const std::streamsize got = in.gcount();
    if (got <= 0) break;
    crc = mlauncher::zip::Crc32(crc, buf.data(), size_t(got));
    size += uint64_t(got);
  }
  // S115 SAVEMOVEFAIL review: a read error (a byte range another program holds locked: ERROR_LOCK_VIOLATION) ends the stream as its end
  // does, so only a read of the whole file counts: never a cut-short sum (an export would carry the short file as if it were whole)
  std::error_code ec;
  const uint64_t on_disk = fs::file_size(f, ec);
  return in.eof() && (g_plant == 7 || (!ec && on_disk == size));
}

inline bool ReadJson(const fs::path& f, nlohmann::json& j) {
  std::ifstream in(f, std::ios::binary);
  if (!in) return false;
  try {
    j = nlohmann::json::parse(in);
    return j.is_object();
  } catch (const std::exception&) {
    return false;
  }
}
// Written as <f>.tmp, then renamed over f (one step: a reader never sees half a file).
inline bool WriteJson(const fs::path& f, const nlohmann::json& j) {
  fs::path tmp = f;
  tmp += ".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out << j.dump(1) << "\n";
    out.close();
    if (!out) return false;
  }
  std::error_code ec;
  fs::rename(tmp, f, ec);
  if (ec) fs::remove(tmp, ec);
  return !ec;
}
inline std::string Str(const nlohmann::json& j, const char* k) {
  return j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : std::string();
}
inline int Int(const nlohmann::json& j, const char* k, int def = 0) {
  return j.contains(k) && j[k].is_number_integer() ? j[k].get<int>() : def;
}
// (never nlohmann's value(): it throws on a key of another type, and these files come from disk or another device)
inline uint64_t U64(const nlohmann::json& j, const char* k) {
  return j.contains(k) && j[k].is_number_unsigned() ? j[k].get<uint64_t>() : 0;
}
inline uint32_t U32(const nlohmann::json& j, const char* k) { return uint32_t(U64(j, k)); }
inline bool Bool(const nlohmann::json& j, const char* k) { return j.contains(k) && j[k].is_boolean() && j[k].get<bool>(); }
// Well-formed UTF-8 (no overlong form, no surrogate, at most U+10FFFF): a name std::filesystem can take on Windows without throwing.
inline bool ValidUtf8(const std::string& s) {
  for (size_t i = 0; i < s.size();) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    int n = 0;
    uint32_t cp = 0;
    if (c < 0x80) n = 0, cp = c;
    else if (c >= 0xC2 && c <= 0xDF) n = 1, cp = c & 0x1F;
    else if (c >= 0xE0 && c <= 0xEF) n = 2, cp = c & 0x0F;
    else if (c >= 0xF0 && c <= 0xF4) n = 3, cp = c & 0x07;
    else return false;
    if (i + size_t(n) >= s.size() && n > 0) return false;  // (a sequence cut short by the end)
    for (int k = 1; k <= n; ++k) {
      const unsigned char d = static_cast<unsigned char>(s[i + size_t(k)]);
      if ((d & 0xC0) != 0x80) return false;
      cp = cp << 6 | (d & 0x3F);
    }
    if ((n == 2 && cp < 0x800) || (n == 3 && (cp < 0x10000 || cp > 0x10FFFF)) || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
    i += size_t(n) + 1;
  }
  return true;
}

// A player's slot name: printable, trimmed, at most 40 bytes (UTF-8 kept whole).
inline std::string CleanName(const std::string& in) {
  std::string s;
  for (unsigned char c : in)
    if (c >= 32 && c != 127) s += char(c);
  while (!s.empty() && s.back() == ' ') s.pop_back();
  size_t a = 0;
  while (a < s.size() && s[a] == ' ') ++a;
  s = s.substr(a);
  if (s.size() > 40) {
    size_t n = 40;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;  // (not inside a UTF-8 character)
    s.resize(n);
  }
  return s;
}

// "B13EBABEBABEBABE": a profile folder (the SDK's content root / xuid, 16 hex digits; the all-zero one holds the save's marketplace
// content records, per save too: S115 GAMEROOT's table).
inline bool IsProfileName(const std::string& n) {
  if (n.size() != 16) return false;
  for (char c : n)
    if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
  return true;
}
}  // namespace detail

// The one list of what belongs to a save (a top-level name under a save folder): see the header comment.
inline bool IsSaveItem(const std::string& top) {
  if ((detail::IsProfileName(top) && top != kMarketplaceProfile) || top == kTitleId) return true;
  for (const char* s : kSaveSidecars)
    if (top == s) return true;
  return false;
}
inline bool IsShared(const std::string& top) {
  for (const char* s : kSharedNames)
    if (detail::Lower(top) == s) return true;
  return false;
}

inline fs::path SlotsRoot(const fs::path& root) { return root / kSlotsDir; }
// The machine's folder for every slot (--wwe2k14_shared_root): <root> itself, where cache\, cache_partition\, achievements\ and
// keybinds.toml already are. The PC launcher's keys.inc reads SharedRoot(root) / "keybinds.toml".
inline fs::path SharedRoot(const fs::path& root) { return root; }
// What the launcher passes as --user_data_root for slot `index` (1..kMaxSlots); empty for any other index.
inline fs::path SlotDir(const fs::path& root, int index) {
  return detail::ValidIndex(index) ? SlotsRoot(root) / detail::TwoDigits(index) : fs::path();
}
inline bool SlotExists(const fs::path& root, int index) {
  std::error_code ec;
  return detail::ValidIndex(index) && fs::is_regular_file(SlotDir(root, index) / kSlotFile, ec);
}
// The two flags every start that loads slot `index`'s save carries (PLAY and the helper runs), UNQUOTED, paths as UTF-8: the phone adds
// them as two arguments (UserFolder.addGameArgs); the PC puts each value through launcher_core.h Quote (GameFlags / HelperPathFlags).
// Empty for an index that is not a slot.
inline std::vector<std::string> GameRootArgs(const fs::path& root, int index) {
  if (!detail::ValidIndex(index)) return {};
  return {std::string(kUserDataRootFlag) + detail::U8Native(SlotDir(root, index)), std::string(kSharedRootFlag) + detail::U8Native(SharedRoot(root))};
}

// "2" -> "DLC pack 2"; ids 6..31 are the Superstar Importer's own pack (src\superstars_mask.h ValidGateId).
inline std::string DlcLabel(const std::string& id) {
  const int n = std::atoi(id.c_str());
  return n >= 6 ? "imported superstars (pack " + id + ")" : "DLC pack " + id;
}
// The packs of `needs` that `offered` (the pack ids the launcher will offer at PLAY) lacks: the save is then refused by the game.
inline std::vector<std::string> MissingDlc(const std::vector<std::string>& needs, const std::vector<int>& offered) {
  std::vector<std::string> out;
  for (const auto& n : needs)
    if (std::find(offered.begin(), offered.end(), std::atoi(n.c_str())) == offered.end()) out.push_back(n);
  return out;
}

// ------------------------------------------------------------------------------------------------------------------ reading the save
// Layout (docs\formats\caw_save.md, docs\systems\creation_suite.md 3d / 3e / 7a, src\slot_handover_core.h kImg*, src\assets\created_arenas.h):
// SaveData.Dat = a 0x2CA000-byte prefix, then one ZLIB block ('ZLIB', 0x3012, packed, size, a zlib stream) whose payload is a 28-byte
// header, block A (0x1224AC) and block B (0x92DC0). Block A: 100 created-superstar records of 2924 B at +124160 (+204 used, +2056 an
// alternate attire, +1028 the entrance record whose +16 is the music id); 50 created-arena cards of 204 B at +472684 (+56 used). Block B:
// the 1272-byte profile rows at +4 (index < 400; +572 the entrance record, so +588 the music id) and the DLC pack mask at +0x81168.
namespace save_layout {
constexpr size_t kMainPrefix = 0x2CA000;
constexpr uint32_t kZlibWord = 0x3012;
constexpr size_t kA = 28, kB = 28 + 0x1224AC, kPayload = 28 + 0x1224AC + 0x92DC0 + 48;
constexpr size_t kCaw = 124160, kCawStride = 2924, kCawUsed = 204, kCawAttire = 2056, kCawMusic = 1028 + 16;
constexpr int kCaws = 100;
constexpr size_t kCard = 472684, kCardStride = 204, kCardUsed = 56;
constexpr int kCards = 50;
constexpr size_t kProfile = 4, kProfileStride = 1272, kProfileMusic = 572 + 16;
constexpr int kProfiles = 400;
constexpr size_t kMask = 0x81168;
// 00PaintTool.pt: ZLIB blocks inflating to 8 + N x 0x50468 + 4 bytes; slot used when its BE u32 +0 is 1 (logo_save_core.h's constants).
constexpr size_t kLogoHeader = 8, kLogoSlot = 0x50468;
// S115 SLOTTRONS (docs\formats\caw_save.md "The mod content a save points at"): the 288-byte entrance record of a created superstar
// (record +1028) and of a profile row (+572). The words a player's mod content fills: music +0 default / +16 current (a new song
// 6001..9000), movie +2 default / +18 current (a custom tron of the band, tron_slots_core.h). The payload header: block sizes, then
// 48, 55, 42, 2 and the 32-bit byte sum of every payload byte from +28 (header +24).
constexpr size_t kCawEntrance = 1028, kProfileEntrance = 572;
inline constexpr size_t kEntSongWords[] = {0, 16}, kEntTronWords[] = {2, 18};
constexpr uint32_t kSizeA = 0x1224AC, kSizeB = 0x92DC0;
}  // namespace save_layout

struct SaveFacts {
  bool save = false;          // a main save is there
  int caws = 0, arenas = 0, logos = 0;
  uint32_t dlc_mask = 0;
  std::set<int> songs;        // the new-song ids (6001..9000) the save's superstars use
  std::set<int> trons;        // the custom tron numbers (the band) the save's superstars use (S115 SLOTTRONS)
  int logo_file_slots = 0;    // the logo file's own slot count (0 = no file)
  std::string error;
};

namespace detail {
// The ZLIB block at `at` of d: inflated into out (exactly its size). "" or why not.
inline std::string InflateBlock(const std::vector<uint8_t>& d, size_t at, std::vector<uint8_t>& out, size_t* next = nullptr) {
  if (d.size() < at + 16 || std::memcmp(&d[at], "ZLIB", 4) != 0) return "no ZLIB block";
  const uint32_t packed = Le32(&d[at + 8]), size = Le32(&d[at + 12]);
  if (size == 0 || size > (64u << 20) || packed < 6 || size_t(packed) > d.size() - (at + 16)) return "a ZLIB block runs past the file";
  std::vector<uint8_t> o;
  // a zlib stream: 2 header bytes, raw deflate, 4 check bytes (char_mods::Inflate reads raw deflate)
  if (!assets::char_mods::Inflate(&d[at + 18], packed - 2, o, size_t(size) + 1) || o.size() != size) return "a ZLIB block does not inflate";
  out.insert(out.end(), o.begin(), o.end());
  if (next) *next = at + 16 + packed;
  return "";
}

// The offset (in the payload p) of every entrance record the save keeps: the used created superstars' (attires too) and the 400 profile
// rows' (S115 SLOTTRONS: what the song / tron scan reads and RenumberSave rewrites).
template <class Fn>
inline void ForEachEntrance(const std::vector<uint8_t>& p, Fn fn) {
  namespace L = save_layout;
  for (int i = 0; i < L::kCaws; ++i) {
    const size_t r = L::kA + L::kCaw + L::kCawStride * size_t(i);
    if (p[r + L::kCawUsed] != 0) fn(r + L::kCawEntrance);
  }
  for (int i = 0; i < L::kProfiles; ++i) fn(L::kB + L::kProfile + L::kProfileStride * size_t(i) + L::kProfileEntrance);
}
// The payload's byte sum (the game's load compares it with header +24: caw_save.md section 5).
inline uint32_t PayloadSum(const std::vector<uint8_t>& p) {
  uint32_t s = 0;
  for (size_t i = 28; i < p.size(); ++i) s += p[i];
  return s;
}

// The first profile folder of `dir` that holds a main save (as the readers in logo_save_core.h / created_arenas.h take it).
inline fs::path FindSaveFolder(const fs::path& dir) {
  std::vector<fs::path> found;
  std::error_code ec;
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e;
    if (!it->is_directory(e) || !IsProfileName(U8(it->path().filename()))) continue;
    const fs::path p = it->path() / kTitleId / "00000001";
    if (fs::is_regular_file(p / "SaveData.dat" / "SaveData.Dat", e)) found.push_back(p);
  }
  std::sort(found.begin(), found.end());
  return found.empty() ? fs::path() : found.front();
}
}  // namespace detail

// What the save in the folder `dir` (a slot, or any user data root) holds. Read-only.
inline SaveFacts ReadSaveFacts(const fs::path& dir) {
  namespace L = save_layout;
  using detail::Be16;
  using detail::Be32;
  SaveFacts f;
  const fs::path prof = detail::FindSaveFolder(dir);
  if (prof.empty()) return f;
  f.save = true;
  std::vector<uint8_t> raw, p;
  if (!detail::ReadAll(prof / "SaveData.dat" / "SaveData.Dat", raw, 256ull << 20)) return f.error = "the save cannot be read", f;
  const size_t at = raw.size() >= 4 && std::memcmp(raw.data(), "ZLIB", 4) == 0 ? 0 : L::kMainPrefix;
  if (std::string why = detail::InflateBlock(raw, at, p); !why.empty()) return f.error = "the save: " + why, f;
  raw = {};
  if (p.size() < L::kPayload) return f.error = "the save is " + std::to_string(p.size()) + " bytes, not a WWE 2K14 save", f;
  for (int i = 0; i < L::kCaws; ++i) {
    const uint8_t* r = p.data() + L::kA + L::kCaw + L::kCawStride * size_t(i);
    if (r[L::kCawUsed] != 0 && Be32(r + L::kCawAttire) == 0) ++f.caws;
  }
  // the new songs and custom trons the entrance records name, default words too (S115 SLOTTRONS)
  detail::ForEachEntrance(p, [&](size_t e) {
    for (size_t w : L::kEntSongWords)
      if (const int id = int(Be16(p.data() + e + w)); id >= kFirstSongId && id <= kLastSongId) f.songs.insert(id);
    for (size_t w : L::kEntTronWords)
      if (const int id = int(Be16(p.data() + e + w)); wwe2k14::tron_slots_core::IsSlotId(id) || (detail::g_plant == 5 && id > 0 && id < 1000))
        f.trons.insert(id);  // (planted twin 5: any movie number, a disc tron too: the unit's "never a disc number" must catch it)
  });
  for (int s = 0; s < L::kCards; ++s) f.arenas += Be32(p.data() + L::kA + L::kCard + L::kCardStride * size_t(s) + L::kCardUsed) != 0;
  f.dlc_mask = Be32(p.data() + L::kB + L::kMask);
  // the logos
  const fs::path lf = prof / "00PaintTool.pt" / "SaveData.Dat";
  std::error_code ec;
  if (fs::is_regular_file(lf, ec)) {
    std::vector<uint8_t> d, blob;
    if (!detail::ReadAll(lf, d, 256ull << 20)) return f.error = "the logo file cannot be read", f;
    size_t off = 0;
    while (off + 16 <= d.size() && std::memcmp(&d[off], "ZLIB", 4) == 0)
      if (std::string why = detail::InflateBlock(d, off, blob, &off); !why.empty()) return f.error = "the logo file: " + why, f;
    const size_t body = blob.size() >= L::kLogoHeader + 4 ? blob.size() - L::kLogoHeader - 4 : 1;
    const int n = body % L::kLogoSlot == 0 ? int(body / L::kLogoSlot) : 0;
    if (n < launcher::kLogoSlots || n > launcher::kLogoSlotsMax) return f.error = "the logo file has an unexpected size", f;
    f.logo_file_slots = n;
    for (int i = 0; i < n; ++i) f.logos += Be32(blob.data() + L::kLogoHeader + L::kLogoSlot * size_t(i)) == 1;
  }
  return f;
}

inline std::vector<std::string> DlcIds(uint32_t mask) {
  std::vector<std::string> v;
  for (int b = 0; b < 32; ++b)
    if (mask & (1u << b)) v.push_back(std::to_string(b));
  return v;
}

namespace detail {
// The main save's and the logo file's size + time: the cached counts in slot.json are used while it is the same.
inline std::string FactsStamp(const fs::path& dir) {
  const fs::path prof = FindSaveFolder(dir);
  if (prof.empty()) return "none";
  std::string s;
  for (const fs::path& f : {prof / "SaveData.dat" / "SaveData.Dat", prof / "00PaintTool.pt" / "SaveData.Dat"}) {
    std::error_code ec;
    const auto n = fs::file_size(f, ec);
    if (ec) {
      s += "-;";
      continue;
    }
    const auto t = fs::last_write_time(f, ec);
    s += std::to_string(n) + ":" + std::to_string(ec ? 0 : (long long)t.time_since_epoch().count()) + ";";
  }
  return s;
}

// slot.json's facts, read again when the save changed (and cached there).
inline SaveFacts SlotFacts(const fs::path& dir, nlohmann::json& meta, bool* changed) {
  const std::string stamp = FactsStamp(dir);
  if (meta.contains("facts") && meta["facts"].is_object() && Str(meta["facts"], "stamp") == stamp && meta["facts"].contains("trons")) {
    const auto& c = meta["facts"];
    SaveFacts f;
    f.save = Bool(c, "save"), f.caws = Int(c, "caws"), f.arenas = Int(c, "arenas"), f.logos = Int(c, "logos");
    f.dlc_mask = U32(c, "dlc_mask"), f.logo_file_slots = Int(c, "logo_file_slots"), f.error = Str(c, "error");
    if (c.contains("songs") && c["songs"].is_array())
      for (const auto& s : c["songs"])
        if (s.is_number_integer()) f.songs.insert(s.get<int>());
    if (c["trons"].is_array())
      for (const auto& s : c["trons"])
        if (s.is_number_integer()) f.trons.insert(s.get<int>());
    return f;
  }
  SaveFacts f = ReadSaveFacts(dir);
  meta["facts"] = {{"stamp", stamp},       {"save", f.save},       {"caws", f.caws},   {"arenas", f.arenas},
                   {"logos", f.logos},     {"dlc_mask", f.dlc_mask}, {"songs", f.songs}, {"trons", f.trons},
                   {"logo_file_slots", f.logo_file_slots}, {"error", f.error}};
  if (changed) *changed = true;
  return f;
}

inline fs::path MetaPath(const fs::path& root, int index) { return SlotDir(root, index) / kSlotFile; }
inline nlohmann::json NewMeta(const std::string& name) {
  return {{"format", 1}, {"name", name}, {"created", NowText()}, {"last_played", ""}, {"logo_slots", launcher::kLogoSlotsMax}};
}
}  // namespace detail

// The per-slot logo slot count a game start on slot `index` passes (--wwe2k14_logo_slots): the slot's own setting (an import's manifest,
// else the launchers' default 100), never under what its logo file holds (logo_slots_run.h PrepareLogoSlotsRun's rule).
inline int LogoSlotsOf(const fs::path& root, int index) {
  nlohmann::json meta;
  if (!detail::ReadJson(detail::MetaPath(root, index), meta)) return launcher::kLogoSlotsMax;
  int slots = launcher::LogoSlotsSetting(detail::Int(meta, "logo_slots", launcher::kLogoSlotsMax));
  const SaveFacts f = detail::SlotFacts(SlotDir(root, index), meta, nullptr);
  if (f.logo_file_slots > launcher::kLogoSlots) slots = launcher::kLogoSlotsMax;
  return slots;
}

// ------------------------------------------------------------------------------------------------------------------ the slots
inline SlotInfo Info(const fs::path& root, int index) {
  SlotInfo s;
  s.index = index;
  nlohmann::json meta;
  if (!detail::ValidIndex(index) || !detail::ReadJson(detail::MetaPath(root, index), meta)) return s;
  s.exists = true;
  s.name = detail::Str(meta, "name");
  if (s.name.empty()) s.name = "Save " + std::to_string(index);
  s.created = detail::Str(meta, "created");
  s.last_played = detail::Str(meta, "last_played");
  bool changed = false;
  const SaveFacts f = detail::SlotFacts(SlotDir(root, index), meta, &changed);
  if (changed) detail::WriteJson(detail::MetaPath(root, index), meta);  // (the counts cached; a failed write only costs a re-read)
  s.has_save = f.save, s.caws = f.caws, s.arenas = f.arenas, s.logos = f.logos, s.error = f.error;
  s.needs_dlc = DlcIds(f.dlc_mask);
  s.logo_slots = LogoSlotsOf(root, index);
  return s;
}

// Every slot 1..kMaxSlots (exists = false for an empty one).
inline std::vector<SlotInfo> List(const fs::path& root) {
  std::vector<SlotInfo> v;
  for (int i = 1; i <= kMaxSlots; ++i) v.push_back(Info(root, i));
  return v;
}

// The slot PLAY starts: the one SetActive chose while it exists, else the lowest existing; 0 = no slot.
inline int Active(const fs::path& root) {
  nlohmann::json j;
  if (detail::ReadJson(SlotsRoot(root) / kStateFile, j)) {
    const int a = detail::Int(j, "active");
    if (SlotExists(root, a)) return a;
  }
  for (int i = 1; i <= kMaxSlots; ++i)
    if (SlotExists(root, i)) return i;
  return 0;
}
inline std::string SetActive(const fs::path& root, int index) {
  if (!detail::ValidIndex(index)) return detail::BadIndex(index);
  if (!SlotExists(root, index)) return "slot " + std::to_string(index) + " is empty";
  std::error_code ec;
  fs::create_directories(SlotsRoot(root), ec);
  return detail::WriteJson(SlotsRoot(root) / kStateFile, {{"active", index}}) ? "" : "could not write " + detail::U8(SlotsRoot(root) / kStateFile);
}

namespace detail {
// A slot index that is free: no slot.json and no folder with anything in it (a stray folder is never written over).
inline std::string CheckFree(const fs::path& root, int index) {
  if (!ValidIndex(index)) return BadIndex(index);
  if (SlotExists(root, index)) return "slot " + std::to_string(index) + " is in use";
  std::error_code ec;
  const fs::path d = SlotDir(root, index);
  if (fs::exists(d, ec) && !fs::is_empty(d, ec)) return "slot " + std::to_string(index) + "'s folder is not empty: " + U8(d);
  return "";
}
// `staged` (a complete slot folder) becomes slot `index`.
inline std::string Promote(const fs::path& root, const fs::path& staged, int index) {
  std::error_code ec;
  const fs::path d = SlotDir(root, index);
  if (fs::exists(d, ec)) fs::remove(d, ec);  // (an empty folder only: CheckFree refused anything else)
  ec.clear();
  fs::rename(staged, d, ec);
  if (ec) return "could not put slot " + std::to_string(index) + " in place (" + ec.message() + ")";
  return "";
}
inline fs::path Staging(const fs::path& root, int index, const char* what) {
  return SlotsRoot(root) / ("." + TwoDigits(index) + "." + what);
}

struct FileSum {
  std::string rel;   // '/'-separated, from the folder the sums were taken in
  uint64_t size = 0;
  uint32_t crc = 0;
  bool operator==(const FileSum& o) const { return rel == o.rel && size == o.size && crc == o.crc; }
};
// Every file under base's top-level entries that `take` accepts, sorted. false = a file could not be read (`bad`, may be null: which).
template <class Take>
inline bool SumTree(const fs::path& base, Take take, std::vector<FileSum>& out, fs::path* bad = nullptr) {
  out.clear();
  std::error_code ec;
  for (fs::directory_iterator top(base, ec), end; !ec && top != end; top.increment(ec)) {
    const std::string name = U8(top->path().filename());
    if (!take(name)) continue;
    std::error_code e;
    auto add = [&](const fs::path& f) {
      FileSum s;
      s.rel = U8(f.lexically_relative(base));
      if (!FileCrc(f, s.crc, s.size)) {
        if (bad) *bad = f;
        return false;
      }
      out.push_back(s);
      return true;
    };
    if (top->is_regular_file(e)) {
      if (!add(top->path())) return false;
      continue;
    }
    if (!top->is_directory(e)) continue;
    for (fs::recursive_directory_iterator it(top->path(), e), rend; !e && it != rend; it.increment(e)) {
      std::error_code e2;
      if (it->is_regular_file(e2) && !add(it->path())) return false;
    }
    if (e) {
      if (bad) *bad = top->path();
      return false;
    }
  }
  std::sort(out.begin(), out.end(), [](const FileSum& a, const FileSum& b) { return a.rel < b.rel; });
  return !ec;
}
inline bool SaveTree(const fs::path& base, std::vector<FileSum>& out, fs::path* bad = nullptr) {
  return SumTree(base, [](const std::string& n) { return IsSaveItem(n); }, out, bad);
}
}  // namespace detail

inline std::string NewEmpty(const fs::path& root, int index, const std::string& name) {
  if (std::string e = detail::CheckFree(root, index); !e.empty()) return e;
  const std::string n = detail::CleanName(name).empty() ? "Save " + std::to_string(index) : detail::CleanName(name);
  const fs::path tmp = detail::Staging(root, index, "new");
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp, ec);
  if (ec) return "could not make a folder in " + detail::U8(SlotsRoot(root));
  if (!detail::WriteJson(tmp / kSlotFile, detail::NewMeta(n))) return fs::remove_all(tmp, ec), "could not write the slot's file";
  return detail::Promote(root, tmp, index);
}

inline std::string Rename(const fs::path& root, int index, const std::string& name) {
  if (!detail::ValidIndex(index)) return detail::BadIndex(index);
  nlohmann::json meta;
  if (!detail::ReadJson(detail::MetaPath(root, index), meta)) return "slot " + std::to_string(index) + " is empty";
  const std::string n = detail::CleanName(name);
  if (n.empty()) return "a slot needs a name";
  meta["name"] = n;
  return detail::WriteJson(detail::MetaPath(root, index), meta) ? "" : "could not write the slot's file";
}

// The launcher calls it on PLAY (the slot's "last played").
inline std::string MarkPlayed(const fs::path& root, int index) {
  if (!detail::ValidIndex(index)) return detail::BadIndex(index);
  nlohmann::json meta;
  if (!detail::ReadJson(detail::MetaPath(root, index), meta)) return "slot " + std::to_string(index) + " is empty";
  meta["last_played"] = detail::NowText();
  return detail::WriteJson(detail::MetaPath(root, index), meta) ? "" : "could not write the slot's file";
}

// A copy of slot `from` as slot `to` (a free one), checked file by file before it appears.
inline std::string Duplicate(const fs::path& root, int from, int to) {
  if (!detail::ValidIndex(from)) return detail::BadIndex(from);
  if (std::string e = detail::CheckFree(root, to); !e.empty()) return e;
  nlohmann::json meta;
  if (!detail::ReadJson(detail::MetaPath(root, from), meta)) return "slot " + std::to_string(from) + " is empty";
  const fs::path src = SlotDir(root, from), tmp = detail::Staging(root, to, "copy");
  std::error_code ec;
  fs::remove_all(tmp, ec);
  ec.clear();
  fs::copy(src, tmp, fs::copy_options::recursive, ec);
  if (ec) {
    const std::string why = ec.message();
    fs::remove_all(tmp, ec);
    return "could not copy slot " + std::to_string(from) + " (" + why + ")";
  }
  std::vector<detail::FileSum> a, b;
  if (!detail::SaveTree(src, a) || !detail::SaveTree(tmp, b) || a != b) {
    fs::remove_all(tmp, ec);
    return "the copy of slot " + std::to_string(from) + " does not match it: nothing was made";
  }
  meta["name"] = detail::CleanName(detail::Str(meta, "name") + " copy");
  meta["created"] = detail::NowText();
  meta["last_played"] = "";
  if (!detail::WriteJson(tmp / kSlotFile, meta)) return fs::remove_all(tmp, ec), "could not write the slot's file";
  return detail::Promote(root, tmp, to);
}

// Removes slot `index` (the launcher asks first): renamed away, then deleted, so a half-deleted slot is never listed.
inline std::string Delete(const fs::path& root, int index) {
  if (!detail::ValidIndex(index)) return detail::BadIndex(index);
  if (!SlotExists(root, index)) return "slot " + std::to_string(index) + " is empty";
  const fs::path gone = SlotsRoot(root) / (".deleted_" + detail::TwoDigits(index) + "_" + detail::Now("%Y%m%d_%H%M%S"));
  std::error_code ec;
  fs::rename(SlotDir(root, index), gone, ec);
  if (ec) return "could not delete slot " + std::to_string(index) + " (is the game running?)";
  fs::remove_all(gone, ec);  // (a file that cannot go now stays in the hidden folder; the slot is gone either way)
  return "";
}

// ------------------------------------------------------------------------------------------------------------------ migration
namespace detail {
inline std::vector<std::string> RootSaveItems(const fs::path& root) {
  std::vector<std::string> v;
  std::error_code ec;
  for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e;
    const std::string n = U8(it->path().filename());
    if (IsSaveItem(n)) v.push_back(n);  // (a file with such a name too: SaveTree sums it, so it must move with the rest)
  }
  std::sort(v.begin(), v.end());
  return v;
}
inline nlohmann::json SumsJson(const std::vector<FileSum>& s) {
  nlohmann::json a = nlohmann::json::array();
  for (const auto& f : s) a.push_back({{"p", f.rel}, {"s", f.size}, {"c", f.crc}});
  return a;
}
inline std::vector<FileSum> SumsFrom(const nlohmann::json& a) {
  std::vector<FileSum> v;
  if (!a.is_array()) return v;
  for (const auto& f : a) {
    if (!f.is_object()) continue;
    FileSum s;
    s.rel = Str(f, "p"), s.size = U64(f, "s"), s.crc = U32(f, "c");
    v.push_back(s);
  }
  return v;
}

inline std::set<std::string> NameSet(const nlohmann::json& j, const char* k) {
  std::set<std::string> s;
  if (j.contains(k) && j[k].is_array())
    for (const auto& x : j[k])
      if (x.is_string()) s.insert(x.get<std::string>());
  return s;
}
// The sums of `want` under the top-level item `n` (n itself when it is a file).
inline std::vector<FileSum> ItemSums(const std::vector<FileSum>& want, const std::string& n) {
  std::vector<FileSum> v;
  for (const auto& f : want)
    if (f.rel == n || f.rel.rfind(n + "/", 0) == 0) v.push_back(f);
  return v;
}

// S115 SAVEMOVECOPY: a rename the OS refused because another program has something inside the item open. Windows refuses a folder rename
// with ERROR_ACCESS_DENIED while ANY handle inside it is open, whatever its share mode (docs\research\s115\SAVEMOVEFAIL.md, measured), and
// ERROR_SHARING_VIOLATION / ERROR_LOCK_VIOLATION for a held file. Such an item is copied instead (FinishMigration).
inline bool RenameRefused(const std::error_code& ec) {
  if (!ec) return false;
#if defined(_WIN32)
  if (ec.category() == std::system_category()) return ec.value() == 5 || ec.value() == 32 || ec.value() == 33;
#endif
  return ec == std::errc::permission_denied || ec == std::errc::device_or_resource_busy || ec == std::errc::operation_not_permitted;
}
// S115 SAVEMOVECOPY review: Windows said another program keeps the file to itself (ERROR_SHARING_VIOLATION / ERROR_LOCK_VIOLATION, as
// ReadError gives them). Only then do the player's words name another program as the cause; any other error is said in the OS's own words.
inline bool HeldElsewhere(const std::error_code& ec) {
#if defined(_WIN32)
  return ec.category() == std::system_category() && (ec.value() == 32 || ec.value() == 33);
#else
  (void)ec;
  return false;
#endif
}
// Why the file `f` cannot be read (the PC launcher names the cause from it: save_move_why.h MoveFailHelp). Windows: the OS's own error of
// an open with the readers' share mode, or ERROR_LOCK_VIOLATION when it opens but its read failed (a byte range another program locked).
inline std::error_code ReadError(const fs::path& f) {
#if defined(_WIN32)
  int fd = -1;
  if (_wsopen_s(&fd, f.c_str(), _O_RDONLY | _O_BINARY, _SH_DENYNO, 0) == 0) {
    _close(fd);
    return std::error_code(33, std::system_category());
  }
  unsigned long dos = 0;
  _get_doserrno(&dos);
  if (dos) return std::error_code(int(dos), std::system_category());
#endif
  return std::make_error_code(std::errc::io_error);
}
// One file copied to `to` (which must not exist): the OS's copy, else a stream read with the share mode FileCrc reads with (a program that
// holds the file open for writing lets that one read it). false = not copied, nothing left at `to` (err: the OS copy's error).
inline bool CopyOne(const fs::path& from, const fs::path& to, std::error_code& err) {
  std::error_code ec, e;
  if (fs::copy_file(from, to, ec)) return true;
  fs::remove(to, e);
  {
    std::ifstream in(from, std::ios::binary);
    std::ofstream out(to, std::ios::binary | std::ios::trunc);
    std::vector<char> buf(1 << 16);
    uint64_t n = 0;
    while (in && out) {
      in.read(buf.data(), std::streamsize(buf.size()));
      const std::streamsize got = in.gcount();
      if (got <= 0) break;
      out.write(buf.data(), got);
      n += uint64_t(got);
    }
    const bool whole = in.eof() && n == fs::file_size(from, e) && !e;  // (only a read of the whole file counts, as FileCrc)
    out.close();
    if (whole && out) return true;
  }
  fs::remove(to, e);
  err = ec;
  return false;
}
// The save item `from` (a folder or a file) copied to `to` (which must not exist), file by file. false = not all of it: `bad` = the file
// (or folder) it stopped at, err = why, unreadable = another program keeps `bad` from being read (else the copy could not be written).
inline bool CopyItem(const fs::path& from, const fs::path& to, fs::path& bad, std::error_code& err, bool& unreadable) {
  unreadable = false;
  auto failed = [&](const fs::path& src) {
    uint32_t c = 0;
    uint64_t s = 0;
    bad = src, unreadable = !FileCrc(src, c, s);
    if (unreadable) err = ReadError(src);  // (why the READ failed: the cause the player acts on, not the OS copy's error)
    return false;
  };
  std::error_code ec;
  if (!fs::is_directory(from, ec)) return CopyOne(from, to, err) || failed(from);
  fs::create_directories(to, ec);
  if (ec) return bad = to, err = ec, false;
  int files = 0;
  for (fs::recursive_directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e;
    const fs::path t = to / it->path().lexically_relative(from);
    if (it->is_directory(e)) {
      fs::create_directories(t, e);
      if (e) return bad = t, err = e, false;
    } else if (it->is_regular_file(e)) {
      if (!CopyOne(it->path(), t, err)) return failed(it->path());
      if (++files == 1) KillPoint(1);
    }
  }
  if (ec) return bad = from, err = ec, unreadable = true, false;
  return true;
}

// S115 SAVEMOVEFAIL: a move that cannot finish is undone WHOLE: every listed item found in the staging folder goes back into root (this
// run's moves and a killed earlier run's), so the save is complete where the game had it. true = all back: the staging folder and the
// record go (MoveUnfinished is false: the launchers and the game play root as before slots; the next start moves it again). false = an
// item could not go back (or is in both places): the record stays and the starts are refused until the move is finished or undone.
// S115 SAVEMOVECOPY: a COPIED item's original never left root (it is deleted only once the slot is in place, Commit): its copy is dropped.
inline bool PutBack(const fs::path& root, const fs::path& dst, const nlohmann::json& j) {
  bool back = true;
  const std::set<std::string> copied = NameSet(j, "copied");
  for (const auto& it : j.value("items", nlohmann::json::array())) {
    if (!it.is_string() || !IsSaveItem(it.get<std::string>())) continue;
    const fs::path from = dst / fs::u8path(it.get<std::string>()), to = root / fs::u8path(it.get<std::string>());
    std::error_code e;
    if (!fs::exists(from, e)) continue;
    if (fs::exists(to, e)) {
      if (copied.count(it.get<std::string>())) {
        fs::remove_all(from, e);
        if (fs::exists(from, e)) back = false;
        continue;
      }
      back = false;
      continue;
    }
    fs::rename(from, to, e);
    if (e) back = false;
  }
  if (!back) return false;
  std::error_code ec;
  fs::remove(dst, ec);  // (empty now: slot.json is written only after a passed check)
  fs::remove(SlotsRoot(root) / kJournal, ec);
  return true;
}

// ---- S115 SAVEMOVECOPY: the originals of a copied move. Once their slot is in place they are a superseded copy: slots\leftovers.json lists
// each with the sums its files had (the slot's), so no later start takes them for a save (LiveRootItems: never moved into a slot again; the
// launchers and the game play the slot), and RemoveLeftovers deletes them at every start until they are gone. An item that no longer matches
// (a file in it changed or was added: the game started by hand on the Save folder) is a save again: it leaves the list and is moved like any
// save found there. A file in it that cannot be read keeps it listed (never deleted unchecked, never moved).
enum class Left { kGone, kMatch, kChanged, kUnreadable };
inline Left LeftoverState(const fs::path& root, const nlohmann::json& e) {
  const std::string n = Str(e, "name");
  std::error_code ec;
  if (!IsSaveItem(n) || !fs::exists(root / fs::u8path(n), ec)) return Left::kGone;
  const std::vector<FileSum> rec = SumsFrom(e.contains("files") ? e["files"] : nlohmann::json::array());
  std::vector<FileSum> now;
  if (!SumTree(root, [&](const std::string& t) { return t == n; }, now)) return Left::kUnreadable;
  for (const auto& f : now)
    if (std::find(rec.begin(), rec.end(), f) == rec.end()) return g_plant == 12 ? Left::kMatch : Left::kChanged;
  return Left::kMatch;  // (every file still there is the slot's: a delete that stopped part-way leaves fewer)
}
inline nlohmann::json ReadLeftovers(const fs::path& root) {
  nlohmann::json j, v = nlohmann::json::array();
  if (!ReadJson(SlotsRoot(root) / kLeftovers, j) || !j.contains("items") || !j["items"].is_array()) return v;
  for (const auto& e : j["items"])
    if (e.is_object() && IsSaveItem(Str(e, "name"))) v.push_back(e);
  return v;
}
inline bool WriteLeftovers(const fs::path& root, const nlohmann::json& items) {
  std::error_code ec;
  if (items.empty()) return fs::remove(SlotsRoot(root) / kLeftovers, ec), !ec;
  return WriteJson(SlotsRoot(root) / kLeftovers, {{"items", items}});
}
// Deletes the listed originals that still match, quietly: one that cannot go yet stays listed for the next start. No list once all are gone.
inline void RemoveLeftovers(const fs::path& root) {
  const nlohmann::json was = ReadLeftovers(root);
  if (was.empty()) return;
  nlohmann::json keep = nlohmann::json::array();
  for (const auto& e : was) {
    const Left s = LeftoverState(root, e);
    if (s == Left::kUnreadable) keep.push_back(e);
    if (s != Left::kMatch) continue;  // (gone, or a save again: off the list)
    const fs::path p = root / fs::u8path(Str(e, "name"));
    std::error_code ec;
    fs::remove_all(p, ec);
    if (fs::exists(p, ec)) keep.push_back(e);
  }
  if (keep != was) WriteLeftovers(root, keep);
}
// The save items in root that are a save: RootSaveItems less the listed originals (kMatch / kUnreadable).
inline std::vector<std::string> LiveRootItems(const fs::path& root) {
  std::vector<std::string> v = RootSaveItems(root);
  const nlohmann::json left = ReadLeftovers(root);
  if (left.empty() || g_plant == 10) return v;
  for (const auto& e : left)
    if (const Left s = LeftoverState(root, e); s == Left::kMatch || s == Left::kUnreadable)
      v.erase(std::remove(v.begin(), v.end(), Str(e, "name")), v.end());
  return v;
}

// The move's last steps once slot `target` holds the checked save (a new move and one resumed after a kill alike): the slot becomes the
// active one, the originals of the copied items still in root are listed as leftovers, then the record of the move goes and the originals
// are deleted (one that cannot go yet stays listed: every later start tries again, quietly). "" = done.
inline std::string Commit(const fs::path& root, const nlohmann::json& j, int target, const std::vector<FileSum>& want) {
  std::error_code ec;
  // S115 (the main session's call on the SLOTPHONE review): the slot a moved save lands in becomes the active one, always. A save found in
  // the root is the one played or copied in last (the phone's COPY MY OLD FILES after START FRESH: before slots that copy replaced the fresh
  // save and PLAY started it); leaving the old active slot would make the player look for it.
  SetActive(root, target);
  KillPoint(3);
  nlohmann::json left = ReadLeftovers(root);
  bool added = false;
  for (const std::string& n : NameSet(j, "copied")) {
    if (!fs::exists(root / fs::u8path(n), ec)) continue;
    const nlohmann::json e = {{"name", n}, {"slot", target}, {"files", SumsJson(ItemSums(want, n))}};
    bool put = false;
    for (auto& x : left)
      if (Str(x, "name") == n) x = e, put = true;
    if (!put) left.push_back(e);
    added = true;
  }
  if (added && !WriteLeftovers(root, left))
    return "your save is in slot " + std::to_string(target) + ", but " + U8(SlotsRoot(root) / kLeftovers) + " could not be written: its old files stay in " +
           U8(root) + " and the record in " + U8(SlotsRoot(root) / kJournal) + " (nothing was deleted); the next start finishes the move";
  KillPoint(4);
  fs::remove(SlotsRoot(root) / kJournal, ec);
  KillPoint(5);
  RemoveLeftovers(root);
  return "";
}

// The journal's move, done or resumed: every listed item still in root goes into the target (renamed; S115 SAVEMOVECOPY: copied when the
// rename is refused), then the target is checked against the list, put in place, and the move finished (Commit).
// move_error (may be null): the error the move stopped on (the PC launcher names its cause: save_move_why.h MoveFailHelp).
inline std::string FinishMigration(const fs::path& root, const nlohmann::json& j0, std::error_code* move_error = nullptr) {
  nlohmann::json j = j0;  // (its "copied" list grows when a rename is refused)
  const int target = Int(j, "target");
  if (!ValidIndex(target)) return "the migration record is damaged: " + U8(SlotsRoot(root) / kJournal) + " (nothing was removed)";
  const fs::path dst = Staging(root, target, "migrating"), journal = SlotsRoot(root) / kJournal;
  const std::vector<FileSum> want = SumsFrom(j.value("files", nlohmann::json::array()));
  std::set<std::string> copied = NameSet(j, "copied");
  std::error_code ec;
  if (SlotExists(root, target) && !fs::exists(dst, ec)) {  // a kill after the slot was put in place: only the record is left
    // (S115 SAVEMOVECOPY: a copied item's original is still in root then: the slot holds its checked copy; Commit lists and deletes it)
    for (const auto& it : j.value("items", nlohmann::json::array()))
      if (it.is_string() && (g_plant == 11 || !copied.count(it.get<std::string>())) && fs::exists(root / fs::u8path(it.get<std::string>()), ec))
        return "slot " + std::to_string(target) + " exists and part of the old save is still in " + U8(root) + ": nothing was moved (check them)";
    std::vector<FileSum> now;
    if (!SaveTree(SlotDir(root, target), now) || now != want)
      return "slot " + std::to_string(target) + " does not match the record in " + U8(journal) + " (nothing was deleted)";
    return Commit(root, j, target, want);
  }
  fs::create_directories(dst, ec);
  for (const auto& it : j.value("items", nlohmann::json::array())) {
    if (!it.is_string()) continue;
    const std::string n = it.get<std::string>();
    if (!IsSaveItem(n)) continue;
    const fs::path from = root / fs::u8path(n), to = dst / fs::u8path(n);
    if (!fs::exists(from, ec)) continue;  // (moved before a kill)
    if (fs::exists(to, ec)) {
      if (!copied.count(n)) return "both " + U8(from) + " and " + U8(to) + " exist: nothing more was moved (check them, then delete one)";
      fs::remove_all(to, ec);  // (a copy a kill cut short: its original in root is whole)
      if (fs::exists(to, ec))
        return "could not clear the copy a stopped move left in " + U8(to) + ": nothing was deleted; the next start finishes or undoes the move";
    }
    std::error_code rn;
    fs::rename(from, to, rn);
    if (!rn) continue;
    std::string head;
    if (g_plant != 9 && RenameRefused(rn)) {
      // S115 SAVEMOVECOPY: Windows refuses to rename a folder while another program has anything inside it open (an indexer, an antivirus
      // scan, a sync client, a File Explorer window), even one that only reads it. The item is COPIED instead and checked with the rest
      // below; its original stays in root until the slot is in place (Commit lists and deletes it). Listed in the record first, so a kill
      // mid-copy is resumed (the cut-short copy cleared, copied again) or undone (PutBack drops the copy).
      copied.insert(n);
      j["copied"] = copied;
      fs::path bad;
      std::error_code cerr;
      bool unreadable = false;
      if (!WriteJson(journal, j)) {
        head = "could not write " + U8(journal);
      } else if (CopyItem(from, to, bad, cerr, unreadable)) {
        continue;
      } else {
        if (move_error) *move_error = cerr ? cerr : rn;
        const std::string what = U8(bad.lexically_relative(root)), why = (cerr ? cerr : rn).message();
        head = unreadable ? "could not copy " + what + " into slot " + std::to_string(target) +
                                (HeldElsewhere(cerr) ? ": another program has it open and does not let other programs read it (" + why + ")"
                                                     : ": it could not be read (" + why + ")")
                          : "could not write the copy of " + what + " in " + U8(dst) + " (" + why + ")";
      }
    } else {
      if (move_error) *move_error = rn;
      head = "could not move " + n + " into slot " + std::to_string(target) + " (" + rn.message() + ")";
    }
    // S115 SAVEMOVEFAIL: undone whole (a killed earlier run's moves too): the save is complete where the game had it
    if (g_plant != 6 && PutBack(root, dst, j)) return head + ": the save was put back where it was, nothing was deleted";
    return head + " and part of the save is still in " + U8(dst) + " (the record in " + U8(journal) +
           "): nothing was deleted; the next start finishes or undoes the move";
  }
  KillPoint(2);
  if (g_plant == 2) {  // planted twin: one byte of the moved save changes (the check below must refuse it)
    std::vector<FileSum> s;
    if (SaveTree(dst, s) && !s.empty()) {
      std::fstream f(dst / fs::u8path(s.front().rel), std::ios::binary | std::ios::in | std::ios::out);
      char c = 0;
      f.read(&c, 1), f.seekp(0), c = char(c ^ 0x5A), f.write(&c, 1);
    }
  }
  std::vector<FileSum> now;
  if (!SaveTree(dst, now) || now != want) {
    // Something wrote to the save while it moved (a rename never changes bytes): every item goes back where the game had it and the record
    // goes, so the next start sums it afresh and moves it again. An item that cannot go back keeps the record (the next start resumes).
    if (PutBack(root, dst, j))
      return "the save changed while it was being moved (is the game running?): it was put back in " + U8(root) +
             " as it is now, nothing was deleted; start the launcher again to move it";
    return "the moved save does not match what was in " + U8(root) + " before the move: it is kept in " + U8(dst) +
           " and the record in " + U8(journal) + " (nothing was deleted)";
  }
  nlohmann::json meta = NewMeta(Str(j, "name"));
  std::string fail = WriteJson(dst / kSlotFile, meta) ? Promote(root, dst, target) : "could not write the slot's file in " + U8(dst);
  if (!fail.empty()) {
    // S115 SAVEMOVEFAIL review: the moved save checked whole, but the slot could not be put in place (its file not written, the rename
    // refused): undone whole like a refused move (DECISIONS: a failed move never locks the player out). The slot's file goes first, so the
    // staging folder is empty once every item is back. An item that cannot go back keeps the record (the next start resumes).
    std::error_code e;
    fs::remove(dst / kSlotFile, e);
    if (g_plant != 8 && PutBack(root, dst, j)) return fail + ": the save was put back where it was, nothing was deleted";
    return fail + " (the moved save is kept in " + U8(dst) + " and the record in " + U8(journal) + "; nothing was deleted)";
  }
  return Commit(root, j, target, want);
}
}  // namespace detail

// The save the game kept in `root` (before slots) -> slot 1 (or the first free slot when slot 1 is taken), MOVED (a rename on the same
// volume; S115 SAVEMOVECOPY: an item whose rename is refused is copied, its original deleted once the slot is in place, or listed in
// slots\leftovers.json until a later start can delete it) and checked: every file's size and CRC-32 are written to slots\migrating.json
// before the first move and checked in the slot after the last; a mismatch keeps everything (nothing is deleted). A kill in between is
// resumed by the next call. With no save in root and no slot yet, an empty slot 1 is made, so PLAY always has a slot. Idempotent: "" and
// nothing done once root holds no save (the listed leftovers are no save).
// move_error (may be null): set when the move stopped on an OS error (S115 SAVEMOVEFAIL: the PC launcher names the cause, save_move_why.h).
inline std::string MigrateIfNeeded(const fs::path& root, std::error_code* move_error = nullptr) {
  std::error_code ec;
  const fs::path sr = SlotsRoot(root);
  nlohmann::json j;
  if (fs::exists(sr / kJournal, ec)) {
    if (!detail::ReadJson(sr / kJournal, j)) return "the migration record is damaged: " + detail::U8(sr / kJournal) + " (nothing was removed)";
    return detail::FinishMigration(root, j, move_error);
  }
  detail::RemoveLeftovers(root);  // (S115 SAVEMOVECOPY: a copied move's originals, quietly; one that cannot go yet stays listed)
  const std::vector<std::string> items = detail::LiveRootItems(root);
  if (items.empty()) {
    if (Active(root) == 0) {
      fs::create_directories(sr, ec);
      if (std::string e = NewEmpty(root, 1, "Save 1"); !e.empty()) return e;
      return SetActive(root, 1);
    }
    return "";
  }
  int target = 0;
  for (int i = 1; i <= kMaxSlots && !target; ++i)
    if (detail::CheckFree(root, i).empty()) target = i;
  if (!target) return "a save is in " + detail::U8(root) + " but all " + std::to_string(kMaxSlots) + " slots are in use: delete one, then start again";
  std::vector<detail::FileSum> sums;
  fs::path bad;
  const auto take = [&](const std::string& n) { return std::find(items.begin(), items.end(), n) != items.end(); };
  if (!detail::SumTree(root, take, sums, &bad)) {
    // S115 SAVEMOVECOPY: a file no other program may read (the game or a backup tool holding it alone) can be neither moved nor copied
    if (bad.empty()) return "the save in " + detail::U8(root) + " could not be read: nothing was moved";
    const std::error_code why = detail::ReadError(bad);
    if (move_error) *move_error = why;
    return "could not read " + detail::U8(bad.lexically_relative(root)) + " in " + detail::U8(root) +
           (detail::HeldElsewhere(why) ? ": another program has it open and does not let other programs read it" : " (" + why.message() + ")") +
           ". Nothing was moved";
  }
  fs::create_directories(sr, ec);
  if (ec) return "could not make " + detail::U8(sr);
  j = {{"target", target}, {"name", target == 1 ? "My save" : "Save found in the save folder"}, {"items", items}, {"files", detail::SumsJson(sums)}};
  if (!detail::WriteJson(sr / kJournal, j)) return "could not write " + detail::U8(sr / kJournal) + ": nothing was moved";
  const std::string e = detail::FinishMigration(root, j, move_error);
  if (!e.empty() && detail::LiveRootItems(root) == items) {  // (all moves undone: no record needed, unless a copy is still in the staging folder)
    nlohmann::json now;
    if (!detail::ReadJson(sr / kJournal, now) || detail::NameSet(now, "copied").empty()) fs::remove(sr / kJournal, ec);
  }
  return e;
}

// S115 SAVEMOVEFAIL: a move into a slot is under way (slots\migrating.json): part of the save may sit in a staging folder, so no game may
// start on the save until MigrateIfNeeded finishes or undoes it (the game refuses too: save_slot_start.h Decide). false after a failed move
// that was put back whole (detail::PutBack): the save is complete in root and every start plays it there, as before slots.
inline bool MoveUnfinished(const fs::path& root) {
  std::error_code ec;
  return fs::exists(SlotsRoot(root) / kJournal, ec);
}

// S115 SAVEMOVECOPY: the originals a copied move left in root, by name (listed in slots\leftovers.json, not deleted yet: no start uses them,
// a later start deletes them). The PC's SAVES page says so.
inline std::vector<std::string> LeftoverItems(const fs::path& root) {
  std::vector<std::string> v;
  for (const auto& e : detail::ReadLeftovers(root)) {
    std::error_code ec;
    if (fs::exists(root / fs::u8path(detail::Str(e, "name")), ec)) v.push_back(detail::Str(e, "name"));
  }
  return v;
}

// ------------------------------------------------------------------------------------------------------------------ export
namespace detail {
struct SongLine {
  int id = 0;
  std::string file, name;
};
inline std::string Trim(std::string s) {
  while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
  size_t a = 0;
  while (a < s.size() && (s[a] == ' ' || s[a] == '\t')) ++a;
  return s.substr(a);
}
// <mods>\music\new\slots.txt as the game reads it (src\music_slots.h ScanLocked: the first line of an id or a file wins).
inline std::vector<SongLine> ReadSongLines(const fs::path& mods) {
  std::vector<SongLine> v;
  std::set<int> ids;
  std::set<std::string> files;
  std::ifstream in(mods / "music" / "new" / "slots.txt");
  std::string line;
  while (std::getline(in, line)) {
    line = Trim(line);
    if (line.empty() || line[0] == '#') continue;
    std::vector<std::string> cols;
    size_t a = 0;
    for (;;) {
      const size_t t = line.find('\t', a);
      cols.push_back(Trim(line.substr(a, t == std::string::npos ? std::string::npos : t - a)));
      if (t == std::string::npos) break;
      a = t + 1;
    }
    if (cols.size() < 2 || cols[1].empty()) continue;
    const int id = std::atoi(cols[0].c_str());
    if (id < kFirstSongId || id > kLastSongId || ids.count(id) || files.count(Lower(cols[1]))) continue;
    ids.insert(id), files.insert(Lower(cols[1]));
    v.push_back({id, cols[1], cols.size() >= 3 ? cols[2] : std::string()});
  }
  return v;
}
inline bool SafeFileName(const std::string& n) {
  return !n.empty() && n[0] != '.' && n.find_first_of("/\\:") == std::string::npos && n.find('\0') == std::string::npos && n.size() < 200 &&
         ValidUtf8(n);
}

// S115 SLOTTRONS: one custom tron of an export: its video <N>.<ext> and, when the banner is the tron's own, its banner choice
// (<N>.banner.txt: a keyword, or the name of its own <N>.banner.<video>; launcher_core.h GetBanner / tron_shim.h read it). A banner that
// names another file stays behind (the tron then shows the original strips). false = the video cannot be read.
struct TronOut {
  nlohmann::json j;
  std::vector<std::pair<std::string, fs::path>> files;  // member name -> file
  uint64_t bytes = 0;
};
inline bool TronForExport(const fs::path& tdir, const wwe2k14::tron_slots_core::Slot& s, TronOut& t) {
  uint32_t crc = 0;
  uint64_t size = 0;
  const std::string ext = wwe2k14::tron_files::TronExt(s.file);
  if (!wwe2k14::tron_files::IsTronExt(ext) || !FileCrc(s.file, crc, size)) return false;
  const std::string file = std::to_string(s.id) + ext, stem = std::to_string(s.id) + ".banner";
  t.j = {{"id", s.id}, {"file", file}, {"name", s.name}, {"bytes", size}, {"crc", crc}};
  t.files.push_back({"trons/" + file, s.file});
  t.bytes = size;
  std::error_code ec;
  fs::path video;
  for (const char* e : {".mp4", ".mov", ".mkv"})
    if (video.empty() && fs::is_regular_file(tdir / (stem + e), ec)) video = tdir / (stem + e);
  std::string mode;
  std::ifstream in(tdir / (stem + ".txt"), std::ios::binary);
  const bool has_txt = bool(in);
  if (has_txt) {
    mode.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    while (!mode.empty() && std::isspace(static_cast<unsigned char>(mode.back()))) mode.pop_back();
    mode = Lower(Trim(mode));
  }
  const bool keyword = mode == "original" || mode == "video" || mode == "none";
  const bool own = !video.empty() && mode == Lower(U8(video.filename()));
  if (has_txt && !keyword && !own) return true;
  if (!video.empty() && (!has_txt || own) && FileCrc(video, crc, size)) {
    const std::string name = stem + Lower(U8(video.extension()));
    t.j["banner"] = name, t.j["banner_bytes"] = size, t.j["banner_crc"] = crc;
    t.files.push_back({"trons/" + name, video});
    t.bytes += size;
    if (own) t.j["banner_mode"] = "file";
  }
  if (keyword) t.j["banner_mode"] = mode;
  return true;
}
}  // namespace detail

namespace detail {
// One save folder `dir` -> one zip at `zip_out` (written as <zip_out>.part, renamed when complete): the manifest, the save under save/
// (every IsSaveItem file: the profile folder, the logo sidecars), the new songs the save's superstars use under music/new/ and their
// custom trons under trons/ (S115 SLOTTRONS), both from mods_dir. Read only: `dir` is never written. `what` names the folder in the
// messages ("slot 2"); name / created / logo_slots go into the manifest. Export (a slot) and ExportRoot (S115 SAVEMOVEFAIL) call it.
// Stored, not compressed (the save is zlib already); no ZIP64 (a save is tens of MB).
inline std::string ExportFolder(const fs::path& dir, const std::string& what, const SaveFacts& f, const std::string& slot_name,
                                const std::string& created, int logo_slots, const fs::path& mods_dir, const fs::path& zip_out) {
  if (!f.save) return what + " has no save yet (play once and save first)";
  if (!f.error.empty()) return what + "'s save cannot be read: " + f.error;
  std::vector<detail::FileSum> files;
  fs::path bad;
  if (!detail::SaveTree(dir, files, &bad))  // (S115 SAVEMOVEFAIL review: the file that could not be read whole, by name)
    return bad.empty() ? what + "'s files could not be read"
                       : "could not read all of " + U8(bad.lexically_relative(dir)) + " in " + what +
                             " (another program has it open or locked: close it, then export again); nothing was exported";
  // the songs
  nlohmann::json music = nlohmann::json::array();
  std::vector<std::pair<std::string, fs::path>> song_files;
  std::vector<int> missing;
  const auto lines = detail::ReadSongLines(mods_dir);
  for (int id : f.songs) {
    const auto it = std::find_if(lines.begin(), lines.end(), [&](const detail::SongLine& l) { return l.id == id; });
    std::error_code ec;
    const fs::path p = it == lines.end() || mods_dir.empty() || !detail::SafeFileName(it->file) ? fs::path()
                                                                                              : mods_dir / "music" / "new" / fs::u8path(it->file);
    uint32_t crc = 0;
    uint64_t size = 0;
    if (p.empty() || !fs::is_regular_file(p, ec) || !detail::FileCrc(p, crc, size)) {
      missing.push_back(id);
      continue;
    }
    music.push_back({{"id", id}, {"file", it->file}, {"name", it->name}, {"bytes", size}, {"crc", crc}});
    song_files.push_back({"music/new/" + it->file, p});
  }
  // the custom trons (S115 SLOTTRONS): the band numbers the save's entrance records hold whose custom.txt line AND video are in
  // <mods>\titantron; never a disc number, never a file outside the player's mods folder
  namespace tsc = wwe2k14::tron_slots_core;
  nlohmann::json trons = nlohmann::json::array();
  std::vector<std::pair<std::string, fs::path>> tron_files;
  std::vector<int> trons_missing;
  uint64_t tron_bytes = 0;
  {
    const fs::path tdir = mods_dir.empty() ? fs::path() : mods_dir / "titantron";
    const tsc::Library lib = tdir.empty() ? tsc::Library() : tsc::ReadSlots(tdir, false);
    for (int id : f.trons) {
      auto it = std::find_if(lib.listed.begin(), lib.listed.end(), [&](const tsc::Slot& s) { return s.id == id; });
      tsc::Slot plant;  // (planted twin 5: a disc number's replacement video taken as if it were a custom tron)
      if (detail::g_plant == 5 && it == lib.listed.end() && !tdir.empty() && !tsc::FileFor(tdir, id).empty())
        plant.id = id, plant.name = "x", plant.file = tsc::FileFor(tdir, id);
      detail::TronOut t;
      if ((!tsc::IsSlotId(id) && plant.id == 0) || (it == lib.listed.end() && plant.id == 0) ||
          !detail::TronForExport(tdir, plant.id ? plant : *it, t)) {
        trons_missing.push_back(id);
        continue;
      }
      trons.push_back(t.j), tron_bytes += t.bytes;
      tron_files.insert(tron_files.end(), t.files.begin(), t.files.end());
    }
  }
  uint64_t total = tron_bytes;
  for (const auto& s : files) total += s.size;
  for (const auto& m : music) total += m.value("bytes", uint64_t(0));
  if (total > tron_zip::kMaxTotal) return "the save is bigger than 4 GB: too big for one zip";
  const std::vector<std::string> dlc = detail::g_plant == 3 ? std::vector<std::string>() : DlcIds(f.dlc_mask);
  const nlohmann::json man = {{"kind", kKind},
                              {"format", kFormat},
                              {"title_id", kTitleId},
                              {"name", slot_name},
                              {"created", created},
                              {"exported", detail::NowText()},
                              {"needs_dlc", dlc},
                              {"dlc_mask", f.dlc_mask},
                              {"logo_slots", logo_slots},
                              {"caws", f.caws},
                              {"arenas", f.arenas},
                              {"logos", f.logos},
                              {"music", music},
                              {"music_missing", missing},
                              {"trons", trons},
                              {"trons_missing", trons_missing},
                              {"files", files.size()},
                              {"bytes", total}};
  fs::path part = zip_out;
  part += ".part";
  std::error_code ec;
  std::string err;
  size_t members = 0;
  {
    mlauncher::zip::Writer w(part);
    if (!w.ok()) return "could not write " + detail::U8(part);
    w.AddText(kManifest, man.dump(1) + "\n");  // first, so Inspect finds it at once
    for (const auto& s : files)
      if (err.empty() && !w.AddFile("save/" + s.rel, dir / fs::u8path(s.rel))) err = "could not read or write " + s.rel + (w.ok() ? "" : " (is the disk full?)");
    for (const auto& [name, p] : song_files)
      if (err.empty() && !w.AddFile(name, p)) err = "could not read or write " + name + (w.ok() ? "" : " (is the disk full?)");
    for (const auto& [name, p] : tron_files)
      if (err.empty() && !w.AddFile(name, p)) err = "could not read or write " + name + (w.ok() ? "" : " (is the disk full?)");
    members = w.count();
    if (err.empty() && !w.Finish()) err = "could not finish the zip (is the disk full?)";
  }
  if (err.empty()) {  // read back: every member listed
    std::ifstream in(part, std::ios::binary | std::ios::ate);
    std::vector<tron_zip::detail::Member> m;
    const uint64_t sz = in ? uint64_t(in.tellg()) : 0;
    if (!in || !tron_zip::detail::ReadDirectory(in, sz, m).empty() || m.size() != members || members != 1 + files.size() + song_files.size() + tron_files.size())
      err = "the written zip does not read back";
    // S115 SAVEMOVEFAIL review: every save file in the zip is the file the sums read, whole (a file another program changed or cut short
    // while it was read is said by name: never a zip that looks whole)
    for (const auto& s : files) {
      if (!err.empty()) break;
      const auto it = std::find_if(m.begin(), m.end(), [&](const tron_zip::detail::Member& x) { return x.name == "save/" + s.rel; });
      if (it == m.end() || it->crc != s.crc || it->usize != s.size)
        err = s.rel + " in " + what + " changed or could not be read whole while it was exported (another program has it open): nothing was exported";
    }
  }
  if (!err.empty()) return fs::remove(part, ec), err;
  fs::rename(part, zip_out, ec);
  if (ec) return fs::remove(part, ec), "could not name the finished zip " + detail::U8(zip_out);
  return "";
}
}  // namespace detail

// Slot `index` -> one zip at `zip_out` (detail::ExportFolder: the save, its songs and custom trons, the manifest).
inline std::string Export(const fs::path& root, int index, const fs::path& mods_dir, const fs::path& zip_out) {
  if (!detail::ValidIndex(index)) return detail::BadIndex(index);
  nlohmann::json meta;
  if (!detail::ReadJson(detail::MetaPath(root, index), meta)) return "slot " + std::to_string(index) + " is empty";
  const fs::path dir = SlotDir(root, index);
  const SaveFacts f = detail::SlotFacts(dir, meta, nullptr);
  return detail::ExportFolder(dir, "slot " + std::to_string(index), f, detail::Str(meta, "name"), detail::Str(meta, "created"),
                              LogoSlotsOf(root, index), mods_dir, zip_out);
}

// S115 SAVEMOVEFAIL (the main session's call): the save still in `root` itself, which the game plays while its move into a slot failed and
// was put back whole (MoveUnfinished false), exported like a slot. Read only; the save items only (IsSaveItem: never cache\,
// cache_partition\, achievements\, keybinds.toml, slots\, the all-zero marketplace folder or a stranger's file). `logo_slots`: the count
// the game runs that save with (the PC's setting; never under what its logo file holds, as LogoSlotsOf). The caller refuses first when the
// Mods folder is the Save folder or inside a save item (the PC: save_slots_pc.h Page::ExportRoot through MigrateRefusal): its music\ and
// titles\ would be taken as the save's.
inline std::string ExportRoot(const fs::path& root, const fs::path& mods_dir, int logo_slots, const fs::path& zip_out) {
  if (MoveUnfinished(root)) return "your save is half-moved into a save slot: it can be exported once the move has finished";
  const SaveFacts f = ReadSaveFacts(root);
  if (!f.save) return "there is no save in " + detail::U8(root) + " to export";
  const int n = f.logo_file_slots > launcher::kLogoSlots ? launcher::kLogoSlotsMax : launcher::LogoSlotsSetting(logo_slots);
  return detail::ExportFolder(root, "your save in " + detail::U8(root), f, "My save", "", n, mods_dir, zip_out);
}

// ------------------------------------------------------------------------------------------------------------------ import
namespace detail {
struct Opened {
  std::ifstream f;
  uint64_t size = 0;
  std::vector<tron_zip::detail::Member> members;
  nlohmann::json man;
};
inline std::string Open(const fs::path& zip, Opened& o) {
  o.f.open(zip, std::ios::binary);
  if (!o.f) return "the zip could not be opened";
  o.f.seekg(0, std::ios::end);
  const std::streamoff end = o.f.tellg();
  if (end <= 0) return "the zip could not be read";
  o.size = uint64_t(end);
  if (std::string why = tron_zip::detail::ReadDirectory(o.f, o.size, o.members); !why.empty()) return why;
  const tron_zip::detail::Member* man = nullptr;
  for (const auto& m : o.members)
    if (m.name == kManifest) man = &m;
  if (!man) return "this zip is not a WWE 2K14 save export (make one with EXPORT on a SAVES page)";
  if (man->usize > (1u << 20) || man->csize > (1u << 20) || (man->method != 0 && man->method != 8) || (man->flags & 1))
    return "the zip's manifest is damaged";
  uint8_t lh[30];
  using tron_zip::detail::L16;
  using tron_zip::detail::L32;
  if (!tron_zip::detail::ReadAt(o.f, man->lho, lh, 30) || L32(lh) != 0x04034b50u) return "the zip's manifest is damaged";
  std::vector<uint8_t> raw(man->csize), full;
  if (!raw.empty() && !tron_zip::detail::ReadAt(o.f, uint64_t(man->lho) + 30 + L16(lh + 26) + L16(lh + 28), raw.data(), raw.size()))
    return "the zip's manifest could not be read";
  if (man->method == 0) full = std::move(raw);
  else if (!assets::char_mods::Inflate(raw.data(), raw.size(), full, size_t(man->usize) + 1)) return "the zip's manifest is damaged";
  if (full.size() != man->usize || mlauncher::zip::Crc32(0, full.data(), full.size()) != man->crc) return "the zip's manifest is damaged";
  try {
    o.man = nlohmann::json::parse(std::string(full.begin(), full.end()));
  } catch (const std::exception&) {
    return "the zip's manifest is damaged";
  }
  if (!o.man.is_object() || Str(o.man, "kind") != kKind) return "this zip is not a WWE 2K14 save export";
  const int fmt = Int(o.man, "format");
  if (fmt < 1) return "the zip's manifest is damaged";
  if (fmt > kFormat) return "this save was exported by a newer launcher: update this one first";
  if (Str(o.man, "title_id") != kTitleId) return "this zip was made from another game";
  return "";
}
// "" or why the member name `n` is never written: zip-slip (absolute, a drive, "..", NUL) or not UTF-8 (the writer's flag 0x0800 promises it).
inline std::string UnsafeMember(const std::string& n) {
  if (!ValidUtf8(n)) return "the zip holds a file name that is not UTF-8";
  if (tron_zip::detail::BadMemberPath(n)) return "the zip holds an unsafe path (" + n + ")";
  return "";
}
// The member's place in a save folder ("save/B13E.../x" -> "B13E.../x"), "" when it is not a save file.
inline std::string SaveRel(const std::string& name) {
  if (name.rfind("save/", 0) != 0 || name.size() <= 5 || name.back() == '/') return "";
  const std::string rel = name.substr(5);
  return IsSaveItem(rel.substr(0, rel.find('/'))) ? rel : "";
}
}  // namespace detail

// What an export holds, read from its manifest (nothing is written). error != "" = not importable.
inline ImportInfo Inspect(const fs::path& zip) {
  ImportInfo r;
  detail::Opened o;
  if (std::string e = detail::Open(zip, o); !e.empty()) return r.error = e, r;
  r.name = detail::Str(o.man, "name");
  if (o.man.contains("needs_dlc") && o.man["needs_dlc"].is_array())
    for (const auto& d : o.man["needs_dlc"])
      if (d.is_string()) r.needs_dlc.push_back(d.get<std::string>());
  r.logo_slots = launcher::LogoSlotsSetting(detail::Int(o.man, "logo_slots", launcher::kLogoSlots));
  r.caws = detail::Int(o.man, "caws"), r.arenas = detail::Int(o.man, "arenas"), r.logos = detail::Int(o.man, "logos");
  r.exported = detail::Str(o.man, "exported");
  bool has_main = false;
  for (const auto& m : o.members) {
    if (std::string why = detail::UnsafeMember(m.name); !why.empty()) return r.error = why, r;
    const std::string rel = detail::SaveRel(m.name);
    if (!rel.empty()) {
      r.bytes += m.usize;
      const std::string low = detail::Lower(rel);
      has_main = has_main || (low.size() > 40 && low.substr(16) == "/545408b2/00000001/savedata.dat/savedata.dat");
    } else if (m.name.rfind("music/new/", 0) == 0) {
      r.bytes += m.usize, ++r.songs;
    } else if (m.name.rfind("trons/", 0) == 0) {  // (S115 SLOTTRONS: a tron's video, or its banner video)
      r.bytes += m.usize;
      if (m.name.find(".banner.") == std::string::npos) ++r.trons;
    }
  }
  if (!has_main) r.error = "the zip holds no save (SaveData.dat is missing)";
  return r;
}

namespace detail {
// Appends `line` to slots.txt (kept byte for byte above it; written as .tmp, then renamed).
inline bool AppendSongLine(const fs::path& dir, const std::string& line) {
  std::string text;
  {
    std::ifstream in(dir / "slots.txt", std::ios::binary);
    text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  if (!text.empty() && text.back() != '\n') text += '\n';
  text += line + "\n";
  const fs::path tmp = dir / "slots.txt.tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out << text;
    out.close();
    if (!out) return false;
  }
  std::error_code ec;
  fs::rename(tmp, dir / "slots.txt", ec);
  return !ec;
}
// "Kingdom.mp3" -> "Kingdom (2).mp3" ... the first name no line and no file in the folder uses.
inline std::string FreeSongName(const fs::path& dir, const std::string& file, const std::set<std::string>& taken_lower) {
  const fs::path f = fs::u8path(file);
  const std::string stem = U8(f.stem()), ext = U8(f.extension());
  for (int n = 1; n < 1000; ++n) {
    const std::string c = n == 1 ? file : stem + " (" + std::to_string(n) + ")" + ext;
    std::error_code ec;
    if (!taken_lower.count(Lower(c)) && !fs::exists(dir / fs::u8path(c), ec)) return c;
  }
  return "";
}

// ---- S115 SLOTTRONS: an import's songs and custom trons, one rule (docs\research\s115\SLOTTRONS.md)
// THE number rule of an import, songs and trons alike (Jarrod 2026-12-07: "Imported wins with clash warning on import"): a number free at
// the importer -> the file keeps it; the importer has the same file (same CRC and size) at it -> nothing to do; the importer has a
// DIFFERENT file (or a line whose file is gone) at it -> the next free number, and the save's words are rewritten to it (RenumberSave);
// no number free -> the importer's file stays and the clash says so. The importer's own files are never written over.
enum class Pick { kFree, kSame, kRenumber, kFull };
inline Pick PickNumber(bool taken, bool same_file, int next_free) {
  if (!taken) return Pick::kFree;
  if (same_file) return Pick::kSame;
  return next_free > 0 ? Pick::kRenumber : Pick::kFull;
}

// One numbered file of an export and the number it gets here.
struct Media {
  bool tron = false;
  int id = 0, put = 0;                                 // the save's number; the number it goes in under
  Pick pick = Pick::kFree;
  std::string file, name;                              // its file name in the zip (music/new/<file>, trons/<file>); the shown name
  const tron_zip::detail::Member* m = nullptr;
  std::string existing;                                // (songs) the importer's own file at `id` (the planted overwrite twin only)
  std::string banner_mode;                             // (trons) the banner choice ("" = none was carried)
  const tron_zip::detail::Member* banner = nullptr;    // (trons) its own banner video
  std::string why;                                     // kFull: why it was not added
  bool placed = false;                                 // PlaceMedia put its file (and line) in under `put`
};

inline const tron_zip::detail::Member* MemberNamed(const Opened& o, const std::string& n) {
  for (const auto& x : o.members)
    if (x.name == n) return &x;
  return nullptr;
}
// The numbers a manifest list names (its entries' "id" and the "..._missing" list): never handed to another file of the same import.
inline std::set<int> HeldIds(const nlohmann::json& man, const char* list, const char* missing) {
  std::set<int> s;
  if (man.contains(list) && man[list].is_array())
    for (const auto& x : man[list])
      if (x.is_object()) s.insert(Int(x, "id"));
  if (man.contains(missing) && man[missing].is_array())
    for (const auto& x : man[missing])
      if (x.is_number_integer()) s.insert(x.get<int>());
  return s;
}

// The numbers an opened export's songs and trons get in the importer's mods folder. Read only: nothing is written here. `save` = the
// staged save's own facts: a number its words already name is never handed to another file, whatever the manifest lists (an older
// export listed the current music word only).
inline std::vector<Media> PlanMedia(const Opened& o, const fs::path& mods, ImportResult& r, const SaveFacts& save) {
  namespace tsc = wwe2k14::tron_slots_core;
  std::vector<Media> v;
  const bool songs = o.man.contains("music") && o.man["music"].is_array() && !o.man["music"].empty();
  const bool trons = o.man.contains("trons") && o.man["trons"].is_array() && !o.man["trons"].empty();
  if (mods.empty()) {
    if (songs) r.music_error = "the save's songs were not imported (no mods folder)";
    if (trons) r.tron_error = "the save's trons were not imported (no mods folder)";
    return v;
  }
  if (songs) {
    const fs::path dir = mods / "music" / "new";
    const auto lines = ReadSongLines(mods);
    std::set<int> used;
    for (const auto& l : lines) used.insert(l.id);
    std::set<int> held = HeldIds(o.man, "music", "music_missing");
    held.insert(save.songs.begin(), save.songs.end());
    for (const auto& s : o.man["music"]) {
      if (!s.is_object()) continue;
      Media me;
      me.id = Int(s, "id"), me.file = Str(s, "file"), me.name = Str(s, "name");
      if (me.id < kFirstSongId || me.id > kLastSongId || !SafeFileName(me.file)) continue;
      if (!(me.m = MemberNamed(o, "music/new/" + me.file))) {
        r.music_error = "song " + me.file + " is listed but not in the zip";
        continue;
      }
      const auto it = std::find_if(lines.begin(), lines.end(), [&](const SongLine& l) { return l.id == me.id; });
      bool same = false;
      if (it != lines.end()) {
        uint32_t c = 0;
        uint64_t n = 0;
        me.existing = it->file;
        same = SafeFileName(it->file) && FileCrc(dir / fs::u8path(it->file), c, n) && c == U32(s, "crc") && n == me.m->usize;
      }
      int next = 0;
      for (int i = kFirstSongId; i <= kLastSongId && !next; ++i)
        if (!used.count(i) && !held.count(i)) next = i;
      me.pick = PickNumber(it != lines.end() || used.count(me.id), same, next);
      me.put = me.pick == Pick::kRenumber ? next : me.id;
      if (me.pick == Pick::kFull) me.why = "no free song number is left";
      if (me.pick == Pick::kFree || me.pick == Pick::kRenumber) used.insert(me.put);
      v.push_back(me);
    }
  }
  if (trons) {
    const fs::path tdir = mods / "titantron";
    const tsc::Library lib = tsc::ReadSlots(tdir, true);
    const std::vector<tsc::Slot> lines = lib.Lines();
    std::set<int> held = HeldIds(o.man, "trons", "trons_missing");
    held.insert(save.trons.begin(), save.trons.end());
    std::set<int> given;
    for (const auto& t : o.man["trons"]) {
      if (!t.is_object()) continue;
      Media me;
      me.tron = true, me.id = Int(t, "id"), me.file = Str(t, "file"), me.name = Str(t, "name");
      const std::string num = std::to_string(me.id);
      if (!tsc::IsSlotId(me.id) || !SafeFileName(me.file) || me.file.rfind(num + ".", 0) != 0 ||
          !wwe2k14::tron_files::IsTronExt(Lower(me.file.substr(num.size()))))
        continue;  // (never a number outside the band, never a file name that is not <N>.<a tron extension>)
      if (!(me.m = MemberNamed(o, "trons/" + me.file))) {
        r.tron_error = "tron " + me.file + " is listed but not in the zip";
        continue;
      }
      me.banner_mode = Str(t, "banner_mode");
      const std::string b = Str(t, "banner");
      if (!b.empty() && SafeFileName(b) && b.rfind(num + ".banner.", 0) == 0) me.banner = MemberNamed(o, "trons/" + b);
      const auto it = std::find_if(lines.begin(), lines.end(), [&](const tsc::Slot& s) { return s.id == me.id; });
      const fs::path have = tsc::FileFor(tdir, me.id);
      bool same = false;
      if (it != lines.end() && !it->retired && !have.empty()) {
        uint32_t c = 0;
        uint64_t n = 0;
        same = FileCrc(have, c, n) && c == U32(t, "crc") && n == me.m->usize;
      }
      std::vector<int> avoid(lib.file_only.begin(), lib.file_only.end());
      avoid.insert(avoid.end(), held.begin(), held.end());
      avoid.insert(avoid.end(), given.begin(), given.end());
      const int next = tsc::NextFreeId(lines, avoid);
      me.pick = PickNumber(it != lines.end() || !have.empty() || given.count(me.id), same, next);
      me.put = me.pick == Pick::kRenumber ? next : me.id;
      if (me.pick == Pick::kFull) me.why = "no free custom tron number is left";
      if (me.pick == Pick::kFree || me.pick == Pick::kRenumber) given.insert(me.put);
      v.push_back(me);
    }
  }
  return v;
}

// Rewrites the save under `dir` (an import's slot: its staged copy, or the slot it was just put in as) so every entrance word that held
// a renumbered song or tron holds its new number: music +0 / +16 and movie +2 / +18 of every used created superstar's and every profile row's entrance record
// (ForEachEntrance). The payload's header is checked as the game's load checks it (sizes, 48 / 55 / 42 / 2, the byte sum), the sum
// written again, the payload deflated again into its one ZLIB block (the block's own word kept; tools\save\unlock_all.py's write); the
// prefix and anything after the block stay byte for byte. The new file is inflated and compared before it replaces the old one.
// words[{tron?, old number}] = the words rewritten. "" or why not (the save is then left as it was). Both maps empty: the checks only,
// nothing is written (Import asks this of the staged copy before it places any file).
inline std::string RenumberSave(const fs::path& dir, const std::map<int, int>& songs, const std::map<int, int>& trons,
                                std::map<std::pair<bool, int>, int>& words) {
  namespace L = save_layout;
  const fs::path prof = FindSaveFolder(dir);
  if (prof.empty()) return "it holds no save";
  const fs::path file = prof / "SaveData.dat" / "SaveData.Dat";
  std::vector<uint8_t> raw, p;
  if (!ReadAll(file, raw, 256ull << 20)) return "it cannot be read";
  const size_t at = raw.size() >= 4 && std::memcmp(raw.data(), "ZLIB", 4) == 0 ? 0 : L::kMainPrefix;
  size_t next = 0;
  if (std::string why = InflateBlock(raw, at, p, &next); !why.empty()) return why;
  const uint32_t head[6] = {L::kSizeA, L::kSizeB, 48, 55, 42, 2};
  if (p.size() != L::kPayload) return "it is not a WWE 2K14 save";
  for (int i = 0; i < 6; ++i)
    if (Be32(p.data() + 4 * i) != head[i]) return "its header is not the game's";
  if (PayloadSum(p) != Be32(p.data() + 24)) return "its own byte sum does not match";
  ForEachEntrance(p, [&](size_t e) {
    auto swap = [&](size_t w, const std::map<int, int>& map, bool tron) {
      uint8_t* q = p.data() + e + w;
      const auto it = map.find(int(Be16(q)));
      if (it == map.end()) return;
      q[0] = uint8_t(it->second >> 8), q[1] = uint8_t(it->second);
      ++words[{tron, it->first}];
    };
    for (size_t w : L::kEntSongWords) swap(w, songs, false);
    for (size_t w : L::kEntTronWords) swap(w, trons, true);
  });
  if (g_plant == 4) return "";  // planted twin: the rewrite is skipped (the unit's read-back of the words must catch it)
  if (songs.empty() && trons.empty()) return "";  // (the checks only)
  const uint32_t sum = PayloadSum(p);
  p[24] = uint8_t(sum >> 24), p[25] = uint8_t(sum >> 16), p[26] = uint8_t(sum >> 8), p[27] = uint8_t(sum);
  const std::vector<uint8_t> z = importer::deflate::ZlibCompress(p);
  std::vector<uint8_t> out(raw.begin(), raw.begin() + std::ptrdiff_t(at + 8));  // the prefix, "ZLIB" and the block's own word
  for (const uint32_t n : {uint32_t(z.size()), uint32_t(p.size())})
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(n >> (8 * i)));
  out.insert(out.end(), z.begin(), z.end());
  out.insert(out.end(), raw.begin() + std::ptrdiff_t(next), raw.end());
  std::vector<uint8_t> back;
  if (!InflateBlock(out, at, back).empty() || back != p) return "it did not read back after the change";
  fs::path tmp = file;
  tmp += ".tmp";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
    f.close();
    if (!f) {
      std::error_code ec;
      fs::remove(tmp, ec);
      return "it could not be written";
    }
  }
  std::error_code ec;
  fs::rename(tmp, file, ec);
  if (ec) {
    fs::remove(tmp, ec);
    return "it could not be replaced";
  }
  return "";
}

// The planned songs and trons into the importer's mods folder, each whole or not at all (unpacked as .part, CRC-checked, then its line;
// a tron's video before its custom.txt line, a song's line before its file: music_slots.h gives a song file with no line the next free id).
// Each one that went in is marked `placed`; Import then rewrites the save's words of the renumbered ones and lists their clashes.
inline void PlaceMedia(Opened& o, const fs::path& mods, std::vector<Media>& v, ImportResult& r) {
  namespace tsc = wwe2k14::tron_slots_core;
  std::error_code ec;
  for (Media& me : v) {
    std::string& err = me.tron ? r.tron_error : r.music_error;
    if (me.pick == Pick::kSame) continue;
    if (me.pick == Pick::kFull) {
      SongClash c;
      c.save_id = me.id, c.new_id = me.id, c.file = me.file, c.tron = me.tron, c.renumbered = false, c.why = me.why;
      r.clashes.push_back(c);
      continue;
    }
    if (!me.tron) {
      const fs::path dir = mods / "music" / "new";
      fs::create_directories(dir, ec);
      std::set<std::string> taken;
      for (const auto& l : ReadSongLines(mods)) taken.insert(Lower(l.file));
      const bool overwrite = g_plant == 1 && me.pick == Pick::kRenumber && SafeFileName(me.existing);  // planted twin 1: over the importer's song
      const std::string target = overwrite ? me.existing : FreeSongName(dir, me.file, taken);
      if (target.empty()) {
        err = "no free file name for " + me.file;
        continue;
      }
      const fs::path to = dir / fs::u8path(target), part = dir / fs::u8path(target + ".part");
      if (std::string why = tron_zip::detail::Extract(o.f, o.size, *me.m, part, nullptr); !why.empty()) {
        fs::remove(part, ec);
        err = why;
        continue;
      }
      if (!overwrite) {
        std::string line = std::to_string(me.put) + "\t" + target;
        if (!me.name.empty()) line += "\t" + me.name;
        if (!AppendSongLine(dir, line)) {
          fs::remove(part, ec);
          err = "could not write " + U8(dir / "slots.txt");
          continue;
        }
      }
      fs::rename(part, to, ec);
      if (ec) {
        fs::remove(part, ec);
        err = "could not write " + U8(to);
        continue;
      }
      r.songs_added.push_back(to);
      me.file = target;
    } else {
      const fs::path tdir = mods / "titantron";
      fs::create_directories(tdir, ec);
      const std::string n = std::to_string(me.put), ext = Lower(me.file.substr(std::to_string(me.id).size()));
      const fs::path to = tdir / (n + ext), part = tdir / (n + ext + ".part");
      const tsc::Library lib = tsc::ReadSlots(tdir, false);
      const bool live = std::any_of(lib.listed.begin(), lib.listed.end(), [&](const tsc::Slot& s) { return s.id == me.put; }) ||
                        std::any_of(lib.line_only.begin(), lib.line_only.end(), [&](const tsc::Slot& s) { return s.id == me.put; });
      if (live || !tsc::FileFor(tdir, me.put).empty()) {
        err = "tron " + n + " is already used here";
        continue;
      }
      if (std::string why = tron_zip::detail::Extract(o.f, o.size, *me.m, part, nullptr); !why.empty()) {
        fs::remove(part, ec);
        err = why;
        continue;
      }
      fs::rename(part, to, ec);
      if (ec) {
        fs::remove(part, ec);
        err = "could not write " + U8(to);
        continue;
      }
      std::vector<fs::path> made = {to};
      // its banner, only into names nothing holds
      const std::string stem = n + ".banner";
      std::string bfile;
      if (me.banner) {
        const std::string bext = Lower(U8(fs::u8path(me.banner->name).extension()));
        const fs::path bv = tdir / (stem + bext);
        if ((bext == ".mp4" || bext == ".mov" || bext == ".mkv") && !fs::exists(bv, ec)) {
          if (tron_zip::detail::Extract(o.f, o.size, *me.banner, bv, nullptr).empty()) made.push_back(bv), bfile = stem + bext;
          else fs::remove(bv, ec);
        }
      }
      const std::string txt = me.banner_mode == "file" ? bfile
                              : me.banner_mode == "original" || me.banner_mode == "video" || me.banner_mode == "none" ? me.banner_mode
                                                                                                                       : std::string();
      if (!txt.empty() && !fs::exists(tdir / (stem + ".txt"), ec)) {
        std::ofstream(tdir / (stem + ".txt"), std::ios::binary) << txt << "\n";
        made.push_back(tdir / (stem + ".txt"));
      }
      std::vector<tsc::Slot> lines;
      for (const tsc::Slot& s : lib.Lines())
        if (s.id != me.put) lines.push_back(s);  // (only a RETIRED line can share it: NextFreeId, as tron_slots_ui_core.h AddSlot)
      tsc::Slot s;
      s.id = me.put, s.name = tsc::CleanName(me.name);
      if (s.name.empty()) s.name = "Custom tron " + n;
      lines.push_back(s);
      if (!tsc::WriteSlots(tdir, lines)) {
        for (const fs::path& f : made) fs::remove(f, ec);
        err = "could not write " + U8(tdir / tsc::kFileName);
        continue;
      }
      r.trons_added.push_back(to);
      me.file = U8(to.filename());
    }
    me.placed = true;
  }
}

inline void PruneBackups(const fs::path& root, int index) {
  std::vector<fs::path> mine;
  std::error_code ec;
  const std::string pre = TwoDigits(index) + "_";
  for (fs::directory_iterator it(SlotsRoot(root) / kBackupsDir, ec), end; !ec && it != end; it.increment(ec))
    if (U8(it->path().filename()).rfind(pre, 0) == 0) mine.push_back(it->path());
  std::sort(mine.begin(), mine.end());
  for (size_t i = 0; i + kKeepBackups < mine.size(); ++i) fs::remove_all(mine[i], ec);
}
}  // namespace detail

// An export -> slot `to` (a free one, or an existing one when `replace`: it is moved to slots\backups\ first and put back if anything
// fails). The save is unpacked beside the slots, every file CRC-checked, its songs' and trons' numbers picked (PickNumber), then put in
// place in one rename; then the songs and trons go into mods_dir (PlaceMedia) and the save's words of the renumbered ones that went in are
// rewritten (RenumberSave): a word only ever names a number whose file is here. Missing DLC never refuses an import: the slot lists it
// (SlotInfo::needs_dlc). "" or why not; r: the details.
inline std::string Import(const fs::path& root, const fs::path& zip, int to, bool replace, const fs::path& mods_dir, ImportResult* r = nullptr) {
  ImportResult local;
  ImportResult& res = r ? *r : local;
  res = {};
  if (!detail::ValidIndex(to)) return detail::BadIndex(to);
  const ImportInfo info = Inspect(zip);
  if (!info.error.empty()) return info.error;
  const bool exists = SlotExists(root, to);
  if (exists && !replace) return "slot " + std::to_string(to) + " is in use";
  if (!exists) {
    if (std::string e = detail::CheckFree(root, to); !e.empty()) return e;
  }
  detail::Opened o;
  if (std::string e = detail::Open(zip, o); !e.empty()) return e;
  std::vector<std::pair<const tron_zip::detail::Member*, std::string>> take;
  for (const auto& m : o.members) {
    if (m.name == kManifest || (!m.name.empty() && m.name.back() == '/')) continue;
    if (std::string why = detail::UnsafeMember(m.name); !why.empty()) return why + ": nothing was imported";
    const std::string rel = detail::SaveRel(m.name);
    if (rel.empty()) {
      if (m.name.rfind("music/new/", 0) != 0 && m.name.rfind("trons/", 0) != 0) ++res.skipped;
      continue;
    }
    if (m.flags & 1) return "the zip is password protected";
    if (m.method != 0 && m.method != 8) return "the zip uses a compression this launcher cannot read";
    if (m.usize > tron_zip::kMaxMember || (m.method == 8 && m.usize > tron_zip::kMaxDeflated)) return "a file in the zip is too big (" + m.name + ")";
    take.push_back({&m, rel});
  }
  std::error_code ec;
  fs::create_directories(SlotsRoot(root), ec);
  const fs::path tmp = detail::Staging(root, to, "import");
  fs::remove_all(tmp, ec);
  ec.clear();
  fs::create_directories(tmp, ec);
  if (ec) return "could not make a folder in " + detail::U8(SlotsRoot(root));
  const auto space = fs::space(tmp, ec);
  if (!ec && space.available < info.bytes + (64ull << 20)) return fs::remove_all(tmp, ec), "not enough free space for the save";
  for (const auto& [m, rel] : take) {
    const fs::path f = tmp / fs::u8path(rel);
    fs::create_directories(f.parent_path(), ec);
    if (std::string why = tron_zip::detail::Extract(o.f, o.size, *m, f, nullptr); !why.empty()) {
      fs::remove_all(tmp, ec);
      return why + ": nothing was imported";
    }
  }
  // S115 SLOTTRONS: the save's songs and custom trons get their numbers at this importer (detail::PickNumber; never a number the staged
  // save already names). A save that cannot be rewritten never fails the import: checked here on the staged copy (empty maps: the checks
  // only), its renumbered files stay out and their clash says why.
  std::vector<detail::Media> media = detail::PlanMedia(o, mods_dir, res, ReadSaveFacts(tmp));
  std::map<std::pair<bool, int>, int> words;
  if (std::any_of(media.begin(), media.end(), [](const detail::Media& me) { return me.pick == detail::Pick::kRenumber; }))
    if (const std::string why = detail::RenumberSave(tmp, {}, {}, words); !why.empty())
      for (detail::Media& me : media)
        if (me.pick == detail::Pick::kRenumber) me.pick = detail::Pick::kFull, me.put = me.id, me.why = "the save could not be changed (" + why + ")";
  nlohmann::json meta = detail::NewMeta(detail::CleanName(info.name).empty() ? "Imported save" : detail::CleanName(info.name));
  meta["imported"] = detail::NowText();
  meta["logo_slots"] = info.logo_slots;
  if (!detail::WriteJson(tmp / kSlotFile, meta)) return fs::remove_all(tmp, ec), "could not write the slot's file";
  // the swap
  const fs::path dst = SlotDir(root, to);
  if (exists) {
    fs::create_directories(SlotsRoot(root) / kBackupsDir, ec);
    res.backup = SlotsRoot(root) / kBackupsDir / (detail::TwoDigits(to) + "_" + detail::Now("%Y%m%d_%H%M%S"));
    for (int n = 2; fs::exists(res.backup, ec); ++n)
      res.backup = SlotsRoot(root) / kBackupsDir / (detail::TwoDigits(to) + "_" + detail::Now("%Y%m%d_%H%M%S") + "_" + std::to_string(n));
    ec.clear();
    fs::rename(dst, res.backup, ec);
    if (ec) {
      fs::remove_all(tmp, ec);
      res.backup.clear();
      return "could not back up slot " + std::to_string(to) + " (is the game running?): nothing was imported";
    }
  }
  if (std::string e = detail::Promote(root, tmp, to); !e.empty()) {
    if (exists) {
      std::error_code e2;
      fs::rename(res.backup, dst, e2);  // the replaced slot back
      if (!e2) res.backup.clear();
    }
    fs::remove_all(tmp, ec);
    return e;
  }
  if (exists) detail::PruneBackups(root, to);
  // the files first, then the save's words of the renumbered ones that went in (S115 review: a file that cannot be put in leaves its
  // words at the old number, so the importer's own file plays for them as before, and its clash says so)
  detail::PlaceMedia(o, mods_dir, media, res);
  std::map<int, int> songs, trons;
  for (const detail::Media& me : media)
    if (me.pick == detail::Pick::kRenumber && me.placed) (me.tron ? trons : songs)[me.id] = me.put;
  const std::string why = songs.empty() && trons.empty() ? std::string() : detail::RenumberSave(dst, songs, trons, words);
  for (const detail::Media& me : media) {
    if (me.pick != detail::Pick::kRenumber) continue;
    SongClash c;
    c.save_id = me.id, c.new_id = me.put, c.file = me.file, c.tron = me.tron;
    if (!me.placed)
      c.renumbered = false, c.new_id = me.id, c.why = "its file could not be put in";
    else if (!why.empty())
      c.renumbered = false, c.new_id = me.id, c.why = "the save could not be changed (" + why + "; the file is in as number " + std::to_string(me.put) + ")";
    else if (const auto w = words.find({me.tron, me.id}); w != words.end())
      c.words = w->second;
    res.clashes.push_back(c);
  }
  return "";
}

}  // namespace saveslots
