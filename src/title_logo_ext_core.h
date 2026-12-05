// wwe2k14 - S112 LOGOTITLE (docs\research\s112\LOGOTITLE.md; Jarrod 2026-12-05: "we should ensure the limit removal covers anywhere you can
// use custom logos"): the PURE half of a created title's custom logos past the game's 2 High Resolution (256x256) / 8 Low Resolution (128x128)
// pictures, High and Low mixed. std only (the hooks are src\title_logo_ext.h; the unit is tools\tests\title_logo_ext_test.cpp).
//
// The game's store: Create a Championship keeps a created title's custom-logo pictures in ONE 139,360-byte block, the title's "CABT" save
// piece (built by sub_83342020 at ACCEPT, saved beside the title, read back by the editor's load sub_8333F688 and by the match's belt build
// sub_83325C88; a replay carries it as its CABT chunk). Its layout:
//   +0     8 header entries of 12 bytes: +0 used byte, +8 the part's list position (u8), +9 the title's mode (2 high / 8 low); bytes +1..+7
//          and +10..+11 are written by nobody (zeroed) and read by nobody;
//   +96    8 palettes of 1 KB, entry p at +96 + 1024 p;
//   +8288  the pixels, a UNION: 8 low pictures of 16 KB or 2 high of 64 KB (8288 + 8 x 16384 = 8288 + 2 x 65536 = the block's size).
// One mode word per title (the editor's manager +675644, set by every pick, sub_83340FD8) sizes every entry, so one title cannot mix
// resolutions, and each custom-logo PART takes its own entry (the save page sub_8333BA00 numbers category-25 parts 0..7 in slot order and
// stores the number in the part, | 0x8000). Readers walk the used entries in order: entry p is position p.
//
// This file keeps the block as the console makes it and puts every other picture in a SIDE (logo_store_ext_core.h's Side / Pic / sidecar
// files, with the title Layout: caps 2 / 8, index files under <root>\titles\logos, pictures in the shared pool):
//   * a title within the console's rule (one resolution, at most its cap, the mode word matching, no loaded part numbered past the table)
//     never takes this path: the game's own functions build and read its block, byte for byte;
//   * otherwise the OWNER resolution is the one whose entries the block can hold more of (2 high vs min(n, 8) low; high on a tie), its
//     parts take positions 0.. in slot order, then the other parts; the block holds positions < min(n_owner, cap): the rest are the side;
//   * a side's block carries a stamp (header bytes 88..91, entry 7's unused +4..+7) naming the side, so two titles whose block bytes are
//     otherwise equal do not share an index file.
// Names here are Title* / Side* where logo_store_ext_core.h has a function of the same shape (Cap, PixelsAt, ...): an unqualified call with a
// Res argument would otherwise find both (argument-dependent lookup).
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "logo_store_ext_core.h"  // Res, Pic / MakePic, Side / PutSide, Fnv1a, PutBe32, Layout, the sidecar files

namespace wwe2k14::title_logo_ext {

namespace lse = wwe2k14::logo_store_ext;
using lse::kHigh;
using lse::kLow;
using lse::Res;

// ---- the block (sub_83342020 +0xD4 allocates 0x22060; +0x19C..+0x204 write one entry) ----
inline constexpr uint32_t kBlockBytes = 0x22060;  // 139,360
inline constexpr uint32_t kHeadBytes = 12, kHeadEntries = 8;
inline constexpr uint32_t kPalettesAt = 96;        // 8 x 12 header bytes
inline constexpr uint32_t kPixelsAt = 8288;        // 96 + 8 x 1024
inline constexpr uint32_t kStampAt = 88;           // entry 7 bytes +4..+7: no writer, no reader (header readers take +0 and +9 only)
inline constexpr uint32_t kCapHigh = 2, kCapLow = 8;
inline constexpr lse::Layout kTitleLayout{kCapHigh, kCapLow, "titles"};

inline constexpr uint32_t TitleCap(Res r) { return r == kLow ? kCapLow : kCapHigh; }
inline constexpr uint32_t ModeOf(Res r) { return r == kLow ? 8u : 2u; }  // the mode word (sub_83340FD8 +0x64: 128 -> 8, else 2)
inline constexpr uint32_t TitlePaletteAt(uint32_t p) { return kPalettesAt + lse::kPaletteBytes * p; }
inline constexpr uint32_t TitlePixelsAt(Res r, uint32_t p) { return kPixelsAt + lse::PixelBytes(r) * p; }
static_assert(TitlePixelsAt(kLow, kCapLow) == kBlockBytes && TitlePixelsAt(kHigh, kCapHigh) == kBlockBytes, "the union fills the block");
static_assert(TitlePaletteAt(kHeadEntries) == kPixelsAt, "8 palettes, then the pixels");
static_assert(kStampAt == kHeadBytes * 7 + 4 && kStampAt + 4 <= kHeadBytes * 7 + 8, "the stamp sits in entry 7's unused bytes +4..+7");
static_assert(lse::CapOf(kTitleLayout, kHigh) == TitleCap(kHigh) && lse::CapOf(kTitleLayout, kLow) == TitleCap(kLow), "one set of caps");

// ---- the editor's numbers ----
inline constexpr uint32_t kTableEntries = 8;  // the save page's table (+68888, 8 x (u16 list position, u16 loaded)) and the manager's 8 TGA words
inline constexpr uint32_t kMaxParts = 15;     // a title record holds 3 plates x 5 part slots (+192, 32 bytes each)
inline constexpr uint16_t kNumbered = 0x8000; // a part numbered by the save page (sub_8333BA00 +0x3B4): position | 0x8000

// ---- one TGA copy (0x10414 bytes) as the game makes it (sub_8333F688 +0x108..+0x1A8, sub_83325C88 +0x224..+0x2C0) ----
inline constexpr uint32_t kTgaBytes = 0x10414, kTgaPalette = 20, kTgaPixels = 1044, kTgaWidth = 12;
inline Res ResOfWidth(uint32_t w) { return w == 128 ? kLow : kHigh; }  // sub_83340FD8 +0x4C..+0x64
// The 18 header bytes the game leaves (memset 18, then +16 = 8 bpp, +14 / +12 the edge, +7 = 32, +5 = 256 colours, +1 = 1, +2 = 1); 18..19 zero.
inline void WriteTgaHeader(uint8_t* t, Res r) {
  std::memset(t, 0, kTgaPalette);
  const uint32_t e = lse::Edge(r);
  t[1] = 1, t[2] = 1;
  t[5] = 1, t[6] = 0;  // u16 256
  t[7] = 32;
  t[12] = uint8_t(e >> 8), t[13] = uint8_t(e);
  t[14] = uint8_t(e >> 8), t[15] = uint8_t(e);
  t[16] = 8;
}

// ---- the plan: which part takes which position, and which positions the block holds ----
struct Part {
  uint32_t slot = 0;   // 0..14, the record's slot order (the save page's numbering order)
  uint16_t idx = 0;    // the list position (a Paint Tool logo) or the loaded title's position
  bool loaded = false; // the part came with the title (its picture is the manager's TGA copy idx), not from the Paint Tool
  bool pic = true;     // its TGA copy exists (a loaded part past the block's count has none when its sidecar is gone)
  Res res = kLow;
};
struct Placed {
  Part part;
  uint32_t pos = 0;
};
struct Plan {
  bool console = true;  // the game's own functions run: nothing is renumbered, no side
  int owner = -1;
  uint32_t block = 0;   // positions < block are the block's
  std::vector<Placed> placed;  // by position
};

// The console's rule (the limit check sub_83341060 kept every title inside it): one resolution, at most its cap, the mode word naming it,
// every loaded part numbered inside the manager's 8 TGA words (sub_83342020 +0x188 reads word idx with no bound), and every part with a
// picture (the game's loop copies from the TGA word with no null test, +0x1C4 / +0x204: a part whose word is 0 goes to the plan, a blank).
inline bool ConsoleShaped(const std::vector<Part>& parts, uint32_t mode) {
  if (parts.empty()) return true;
  uint32_t n[2] = {0, 0};
  for (const Part& p : parts) {
    ++n[p.res];
    if (p.loaded && p.idx >= kTableEntries) return false;
    if (!p.pic) return false;
  }
  if (n[kHigh] && n[kLow]) return false;
  const Res r = n[kHigh] ? kHigh : kLow;
  return n[r] <= TitleCap(r) && mode == ModeOf(r);
}

inline Plan MakePlan(const std::vector<Part>& parts, uint32_t mode) {
  Plan pl;
  if (ConsoleShaped(parts, mode)) return pl;
  pl.console = false;
  uint32_t n[2] = {0, 0};
  for (const Part& p : parts) ++n[p.res];
  const Res o = std::min(n[kLow], kCapLow) > std::min(n[kHigh], kCapHigh) ? kLow : kHigh;
  pl.owner = int(o);
  pl.block = std::min(n[o], TitleCap(o));
  uint32_t pos = 0;
  for (int pass = 0; pass < 2; ++pass)
    for (const Part& p : parts)
      if ((p.res == o) == (pass == 0)) pl.placed.push_back({p, pos++});
  return pl;
}

// One block entry as sub_83342020's loop writes it (+0x19C used byte, +0x1A4 the position's low byte, +0x1B4 the mode, +0x1C4 the palette,
// +0x204 the pixels of the mode's size); b = the block's host bytes.
inline void WriteTitleEntry(uint8_t* b, uint32_t p, uint16_t idx, Res owner, const uint8_t* palette, const uint8_t* pixels) {
  uint8_t* h = b + kHeadBytes * p;
  h[0] = 1;
  h[8] = uint8_t(idx & 0x7FFF);
  h[9] = uint8_t(ModeOf(owner));
  std::memcpy(b + TitlePaletteAt(p), palette, lse::kPaletteBytes);
  std::memcpy(b + TitlePixelsAt(owner, p), pixels, lse::PixelBytes(owner));
}

// The side's stamp (never 0): its owner and every entry's resolution, position and picture.
inline uint32_t SideStamp(const lse::Side& s) {
  uint8_t o = uint8_t(s.owner < 0 ? 0xFF : s.owner);
  uint64_t h = lse::Fnv1a(&o, 1);
  for (const auto& [key, pic] : s.pics) {
    uint8_t e[13];
    e[0] = key.first;
    lse::PutBe32(e + 1, key.second);
    lse::PutBe32(e + 5, uint32_t(pic->hash >> 32));
    lse::PutBe32(e + 9, uint32_t(pic->hash));
    h = lse::Fnv1a(e, sizeof e, h);
  }
  const uint32_t v = uint32_t(h) ^ uint32_t(h >> 32);
  return v ? v : 1u;
}
inline uint64_t BlockHash(const uint8_t* b) { return lse::Fnv1a(b, kBlockBytes); }

// One past the side's highest position (the loaders' count, with the block's own count `block`).
inline uint32_t SideExtent(const lse::Side& s, uint32_t block) {
  uint32_t n = block;
  for (const auto& kv : s.pics) n = std::max(n, kv.first.second + 1);
  return n;
}

}  // namespace wwe2k14::title_logo_ext
