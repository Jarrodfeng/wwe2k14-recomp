// S115 TECAA (docs\research\s115\TECAA.md): the player's created arenas (Create an Arena, arena ids 200-249) read from the save, READ-ONLY, so the
// viewer can list them and load each one as the game composes it (car_arena.h merges the four part PACHs; asset_load.h LoadCustomArena).
// Format (docs\formats\create_an_arena.md "Reading a created-arena save offline", docs\systems\creation_suite.md 11b-11d; tools\save\arena_save.py
// is the Python reader of the same bytes):
//   * <user data>\<profile>\545408B2\00000001\SaveData.dat\SaveData.Dat = a fixed 0x2CA000-byte prefix, then one ZLIB block (LE: 'ZLIB', 0x3012,
//     packed size, size) whose payload is a 28-byte header + the save blob. The blob holds 50 created-arena CARDS of 204 bytes at +472684
//     (slot i = arena id 200 + i; the game's sub_827D9380). A card is in use when its BE u32 +56 is nonzero (sub_822B4110).
//   * card +60 the name (67 bytes), +127 the arena whose entrance presentation it borrows, +193 / +194 / +195 the CAEN / CASD / CARL part
//     indices (the match loader sub_8342AA30 opens /CAEN/<+193>, /CASD/<+194>, /CARL/<+195> from them), +196 the part-switch word (BE u32, bit
//     set = part OFF), +200 the 240-247 pair bits, +202 the era.
//   * <...>\00000001\NNCustomArena.car\SaveData.Dat (NN = slot, 2 digits) = one ZLIB block of the 0x9904C-byte editor work blob: +140 the
//     ring-side pick, +146 the pair bits, +152 the part-switch word. A match's paint manager copies THESE (work, not card) into the stage
//     (sub_822A2760: [stage+21196] / [stage+21180] / [stage+21200+4i]).
//   * the real bg arena a venue borrows (the stage's [stage+21192], arena_lm's light-map row) is byte 4 * CASD + 3 of /CART/PRTS entry 1
//     (pac\car\car.pac PACH 2; sub_8342A598 +0x1D8 via sub_822A6FA8, 99 when CASD is past the table): RealBgOfCasd.
// Header only, std only + car_sel.h. Needs stb_image.h (stbi_zlib_decode_buffer) included before it (as pac.h does). Never writes a file.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include "car_sel.h"

namespace assets {
namespace car {

inline constexpr size_t kSaveMainPrefix = 0x2CA000;   // the main SaveData.Dat's bytes before its ZLIB block (may hold pictures: skipped by size)
inline constexpr uint32_t kSaveZlibWord = 0x3012;
inline constexpr size_t kSavePayloadHeader = 0x1C;    // the payload's 28-byte header before the blob
inline constexpr size_t kCardBase = 472684, kCardSize = 204;
inline constexpr int kCardSlots = 50;
inline constexpr size_t kWorkSize = 0x9904C;
inline constexpr int kPrtsBgFallback = 99;            // sub_8342A598: the bg id when the PRTS record is missing
inline constexpr const char* kSaveTitle = "545408B2";

// One created arena as the save holds it.
struct CreatedArena {
  int slot = 0;                  // 0..49: the card index = the .car file number (the editor's custom slot is slot + 1)
  int arena_id = kFirstId;       // 200 + slot
  std::string name;              // card +60
  uint32_t caen = 0, casd = 0, carl = 0;   // card +193 / +194 / +195: the parts the match loader opens
  int presentation_arena = -1;   // card +127
  int era = 0;                   // card +202 (1 / 2 / 3 = the vintage look of arena 28 / 33 / 40; the viewer does not apply it)
  uint32_t parts_off = 0;        // the part-switch word (bit c set = part c OFF): the work blob's +152, else the card's +196
  bool parts_from_work = false;  // parts_off came from the .car work blob (what a match copies), not the card
  uint8_t pair_bits = 0;         // work +146, else card +200
  int ring_side_pick = -1;       // work +140 (-1: no .car file)
  std::filesystem::path car_file;   // NNCustomArena.car\SaveData.Dat ("" when absent)
  std::string note;              // a disagreement between the card and the .car, else ""

  // The selection car_arena.h / LoadCustomArena take; `bg` = RealBgOfCasd of this arena's CASD.
  Sel ToSel(int bg) const {
    Sel s;
    s.valid = true, s.arena = arena_id, s.caen = caen, s.casd = casd, s.carl = carl, s.bg = bg, s.parts_off = parts_off, s.era = era;   // (S115 V3LIGHTPOST: era -> the retro overlay's key)
    return s;
  }
  // Whether screen key 800..814 is switched ON by the player's part switches (sub_824EA540: bit 0 -> 800 / 803 / 808, bit 1 -> 806 / 807,
  // bit 4 -> 801 / 804, bit 2 -> 811 / 812, bit 3 -> 813 / 814; the rest are never switched off). 801 / 804 are also off when the stage's
  // [stage+7124] is 0, which the save does not hold.
  bool ScreenOn(int key) const { return ScreenSwitchedOn(parts_off, key); }   // (car_sel.h: the one statement of the rule)
};

// `p` as UTF-8. Never path::string(): on Windows it converts to the ANSI code page and THROWS on a folder name outside it (a Japanese or
// Cyrillic user name under Documents), which would end the viewer at ViewerSetUserData.
inline std::string PathU8(const std::filesystem::path& p) {
  const std::u8string s = p.u8string();
  return std::string(s.begin(), s.end());
}

struct CreatedArenas {
  std::filesystem::path profile;     // the ...\545408B2\00000001 folder read ("" = none found)
  std::vector<CreatedArena> arenas;  // the cards in use, by slot
  std::vector<std::string> warnings; // a .car that could not be read, other profiles not read
  std::string error;                 // the main save exists but cannot be read
};

namespace created_detail {
inline uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
inline uint32_t Le32(const uint8_t* p) { return uint32_t(p[3]) << 24 | uint32_t(p[2]) << 16 | uint32_t(p[1]) << 8 | p[0]; }

inline bool ReadAll(const std::filesystem::path& f, std::vector<uint8_t>& out, size_t cap) {
  out.clear();
  std::error_code ec;
  const auto n = std::filesystem::file_size(f, ec);
  if (ec || n == 0 || n > cap) return false;
  std::ifstream in(f, std::ios::binary);
  if (!in) return false;
  out.resize(size_t(n));
  in.read(reinterpret_cast<char*>(out.data()), std::streamsize(n));
  return bool(in);
}

// The save file's one ZLIB block (at 0 for a .car, after the fixed prefix for the main save), inflated.
inline bool Inflate(const std::vector<uint8_t>& d, std::vector<uint8_t>& out, std::string& why) {
  out.clear();
  size_t i = 0;
  if (d.size() >= 4 && std::memcmp(d.data(), "ZLIB", 4) == 0) i = 0;
  else if (d.size() >= kSaveMainPrefix + 4 && std::memcmp(d.data() + kSaveMainPrefix, "ZLIB", 4) == 0) i = kSaveMainPrefix;
  else return why = "no ZLIB block at 0 or after the main save prefix", false;
  if (d.size() < i + 16) return why = "ZLIB header truncated", false;
  const uint32_t word = Le32(&d[i + 4]), packed = Le32(&d[i + 8]), size = Le32(&d[i + 12]);
  if (word != kSaveZlibWord) return why = "ZLIB word is not the save's", false;
  if (size == 0 || size > (64u << 20) || size_t(packed) > d.size() - (i + 16)) return why = "ZLIB sizes run past the file", false;
  out.resize(size);
  const int got = stbi_zlib_decode_buffer(reinterpret_cast<char*>(out.data()), int(size), reinterpret_cast<const char*>(&d[i + 16]), int(packed));
  if (got != int(size)) return out.clear(), why = "the ZLIB block does not inflate to its size", false;
  return true;
}

inline std::string CStr(const uint8_t* p, size_t n) {
  size_t k = 0;
  while (k < n && p[k]) ++k;
  return std::string(reinterpret_cast<const char*>(p), k);
}

// The ...\545408B2\00000001 folders under `root` that hold a main save, sorted (root may also be that folder itself or a ...\545408B2 folder).
inline std::vector<std::filesystem::path> Profiles(const std::filesystem::path& root) {
  namespace fs = std::filesystem;
  auto has_main = [](const fs::path& p) {
    std::error_code e;
    return fs::is_regular_file(p / "SaveData.dat" / "SaveData.Dat", e);
  };
  std::vector<fs::path> out;
  if (has_main(root)) return {root};
  if (has_main(root / "00000001")) return {root / "00000001"};
  std::error_code ec;   // (no range-for: its ++ throws on a folder that cannot be read; increment(ec) ends the walk instead)
  for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e;
    if (!it->is_directory(e)) continue;
    const fs::path p = it->path() / kSaveTitle / "00000001";
    if (has_main(p)) out.push_back(p);
  }
  std::sort(out.begin(), out.end());
  return out;
}
}  // namespace created_detail

// The real bg arena id of CASD part `casd` from /CART/PRTS entry 1 (4-byte records, one per CASD part; byte +3), else 99 (the game's fallback).
inline int RealBgOfCasd(const uint8_t* prts1, size_t n, uint32_t casd) {
  if (!prts1 || casd >= n / 4) return kPrtsBgFallback;
  return prts1[size_t(casd) * 4 + 3];
}

// Every created arena in the save under `user_data` (the game's user data root, e.g. Documents\wwe2k14, or a profile's 00000001 folder).
// The first profile with a main save is read (the game uses the signed-in one); the others are named in warnings. Read-only.
inline CreatedArenas ReadCreatedArenas(const std::filesystem::path& user_data) {
  namespace fs = std::filesystem;
  namespace d = created_detail;
  CreatedArenas r;
  const std::vector<fs::path> profs = d::Profiles(user_data);
  if (profs.empty()) return r;
  r.profile = profs.front();
  for (size_t i = 1; i < profs.size(); ++i) r.warnings.push_back("not read (another profile): " + PathU8(profs[i]));
  std::vector<uint8_t> raw, blob;
  std::string why;
  if (!d::ReadAll(r.profile / "SaveData.dat" / "SaveData.Dat", raw, 256u << 20)) return r.error = "the main save cannot be read", r;
  if (!d::Inflate(raw, blob, why)) return r.error = "the main save: " + why, r;
  raw = {};
  for (int s = 0; s < kCardSlots; ++s) {
    const size_t o = kSavePayloadHeader + kCardBase + kCardSize * size_t(s);
    if (o + kCardSize > blob.size()) break;
    const uint8_t* c = blob.data() + o;
    if (d::Be32(c + 56) == 0) continue;   // not in use
    CreatedArena a;
    a.slot = s, a.arena_id = kFirstId + s;
    a.name = d::CStr(c + 60, 67);
    a.presentation_arena = c[127];
    a.caen = c[193], a.casd = c[194], a.carl = c[195];
    a.parts_off = d::Be32(c + 196), a.pair_bits = c[200], a.era = c[202];
    char nn[32];
    std::snprintf(nn, sizeof nn, "%02dCustomArena.car", s);
    const fs::path car = r.profile / nn / "SaveData.Dat";
    std::error_code ec;
    if (fs::is_regular_file(car, ec)) {
      std::vector<uint8_t> craw, w;
      std::string cwhy;
      if (!d::ReadAll(car, craw, 256u << 20)) cwhy = "the file cannot be read";
      else if (!d::Inflate(craw, w, cwhy)) {}
      else if (w.size() != kWorkSize) cwhy = "a work blob of " + std::to_string(w.size()) + " bytes, not " + std::to_string(kWorkSize);
      if (!cwhy.empty()) {
        r.warnings.push_back(std::string(nn) + ": not read (" + cwhy + "); the card's switches are used");
      } else {
        a.car_file = car;
        a.parts_off = d::Be32(w.data() + 152), a.parts_from_work = true;
        a.pair_bits = w[146], a.ring_side_pick = w[140];
        if (w[143] != a.caen || w[144] != a.casd || w[145] != a.carl)
          a.note = "the .car's parts (CAEN " + std::to_string(w[143]) + " CASD " + std::to_string(w[144]) + " CARL " + std::to_string(w[145]) + ") differ from the card's (the card's are loaded, as a match does)";
      }
    }
    r.arenas.push_back(std::move(a));
  }
  return r;
}

}  // namespace car
}  // namespace assets
