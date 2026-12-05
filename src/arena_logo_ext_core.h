// wwe2k14 - S112 ARENALOGO (docs\research\s112\ARENALOGO.md; Jarrod 2026-12-05: "ensure the limit removal covers anywhere you can use
// custom logos"): the PURE half of Create an Arena's Paint Tool logos past the game's 2 High Resolution (256x256) / 8 Low Resolution
// (128x128) pictures, High and Low mixed. std only (the hooks are src\arena_logo_ext.h; the unit is tools\tests\arena_logo_ext_test.cpp).
//
// The game's store (docs\research\s112\LOGOARENA.md): the last 0x22040 bytes of the arena's 0x9904C-byte work blob W (W + 487436, the
// venue save item), 8 descriptors of 8 bytes (+0 used, +1 / +2 from the put sub_822A1458, +3 the entry's number: k for low k, 8 + k for
// high k, written from the used words by sub_822AF250, 255 empty), 8 palettes of 1 KB from +64, then a pixel UNION from +8256: 8 low
// pictures of 16 KB or 2 high of 64 KB. A logo part's record (the paint data's 45 records of 1092 bytes, +2 a u16; the work blob's 45
// records of 32 bytes from W + 616, the same u16) names its picture by that u16: k for both resolutions, the resolution read from
// descriptor k's +3 (sub_822AFAF8: only below 10; 0xFFFF = no picture, sub_822A35D8).
//
// This file keeps that store as the console makes it and puts every other picture in a SIDE (logo_store_ext_core.h's Side / Pic / index
// files with the arena Layout: pictures in the shared pool):
//   * the game's own find (sub_822A4908) answers first: a picture the store holds, or a free entry of the resolution the store may take,
//     stays the game's (so an arena within the console's limits never reaches the side and its blob is the console's, byte for byte);
//   * any other picture is a side entry (res, k), k >= kSideFirst, and its record holds a TAG: 0x8000 | 0x4000 for high | k. The game's
//     reader skips it (>= 10) and so does an older build or a 360: those parts draw no logo, nothing reads past the store (the category
//     view sub_822B1620 indexes the per-kind /CART/TEXP tables by the number, and car.pac has none for kind 26: both stay 0);
//   * a tag is GLOBAL: ONE index for every arena (<root>\arenas\logos\<kIndexKey>.lgx) maps each (res, k) to exactly one picture, k from
//     the picture's own hash (the index's entry for that picture, else the first free from PicHash mod kSideSpan). So no copy, delete,
//     re-save or store edit (ours, an older build's or a 360's) can make a tag name another picture, and no arena needs a file of its own.
//     (S112 review: the first landing named a sidecar by the store's content hash; arenas with byte-equal stores shared one, the editor's
//     live side merged every arena opened in a session and saved the union, so two pictures could end up under one tag, and a store edit
//     outside our hooks orphaned the file.)
#pragma once
#include <array>
#include <cstdint>
#include <cstring>

#include "logo_store_ext_core.h"  // Res, Pic / MakePic, Side / PutSide, PicHash, Layout, the index / pool files

namespace wwe2k14::arena_logo_ext {

namespace lse = wwe2k14::logo_store_ext;
using lse::kHigh;
using lse::kLow;
using lse::Res;

// ---- the store, from the work blob W (sub_822A4908 / sub_822A1458 / sub_822AFAF8 address it as W + 487436 + ...) ----
inline constexpr uint32_t kWorkBytes = 0x9904C;     // the venue save item (sub_8299C038 hands this many to the save writer)
inline constexpr uint32_t kStoreAt = 487436;        // S
inline constexpr uint32_t kStoreBytes = 0x22040;    // 139,328 (the copies sub_822AB7A8 / sub_822A2BA8 / ... move this many)
inline constexpr uint32_t kDescBytes = 8, kDescs = 8;
inline constexpr uint32_t kPalettesAt = 64;         // after the 8 descriptors
inline constexpr uint32_t kPixelsAt = 8256;         // after the 8 palettes
inline constexpr uint32_t kCapHigh = 2, kCapLow = 8;
inline constexpr lse::Layout kArenaLayout{kCapHigh, kCapLow, "arenas"};

inline constexpr uint32_t ArenaCap(Res r) { return r == kLow ? kCapLow : kCapHigh; }
inline constexpr uint32_t ArenaPaletteAt(uint32_t k) { return kPalettesAt + lse::kPaletteBytes * k; }
inline constexpr uint32_t ArenaPixelsAt(Res r, uint32_t k) { return kPixelsAt + lse::PixelBytes(r) * k; }
static_assert(kStoreAt + kStoreBytes == kWorkBytes, "the store ends the work blob");
static_assert(ArenaPaletteAt(kDescs) == kPixelsAt && kDescBytes * kDescs == kPalettesAt, "8 descriptors, 8 palettes, then the pixels");
static_assert(ArenaPixelsAt(kLow, kCapLow) == kStoreBytes && ArenaPixelsAt(kHigh, kCapHigh) == kStoreBytes, "the union fills the store");
static_assert(lse::CapOf(kArenaLayout, kHigh) == ArenaCap(kHigh) && lse::CapOf(kArenaLayout, kLow) == ArenaCap(kLow), "one set of caps");

// The resolution of a Paint Tool picture by its edges (the logo object's u16 +12 / +14: sub_822A4908 +0x48 / +0x12C): 128 x 128 low,
// 256 x 256 high, anything else none (the game's find answers 0 for it and so does ours).
inline bool ResOfEdges(uint32_t w, uint32_t h, Res& r) {
  if (w == 128 && h == 128) return r = kLow, true;
  if (w == 256 && h == 256) return r = kHigh, true;
  return false;
}

// ---- a record's picture number (paint record +2, work record +2: u16) ----
inline constexpr uint32_t kNoPicture = 0xFFFF;      // sub_822A35D8 +0x70 skips the record
inline constexpr uint32_t kGameLimit = 10;          // sub_822AFAF8 +0x40: only numbers below this read the store
inline constexpr uint32_t kTagBit = 0x8000, kTagHigh = 0x4000, kTagIndex = 0x3FFF;
inline constexpr uint32_t kSideFirst = 16, kSideSpan = 16000;
static_assert(kSideFirst >= kCapLow && kSideFirst + kSideSpan <= kTagIndex, "a side index is past every store entry and fits the tag");

inline constexpr uint16_t Tag(Res r, uint32_t k) { return uint16_t(kTagBit | (r == kHigh ? kTagHigh : 0u) | (k & kTagIndex)); }
inline constexpr bool IsTag(uint32_t v) {
  return v != kNoPicture && (v & kTagBit) != 0 && (v & kTagIndex) >= kSideFirst && (v & kTagIndex) < kSideFirst + kSideSpan;
}
inline constexpr Res TagRes(uint32_t v) { return (v & kTagHigh) ? kHigh : kLow; }
inline constexpr uint32_t TagIndex(uint32_t v) { return v & kTagIndex; }
static_assert(!IsTag(kNoPicture) && Tag(kHigh, kSideFirst + kSideSpan - 1) != kNoPicture, "a tag is never the empty number");
static_assert(Tag(kLow, kSideFirst) >= kGameLimit, "the game's reader skips every tag");

// ---- the page byte (+294) for a side put ----
// The arena page's state 7 stores the find's answer at page +294; state 11 takes r21 = it for a 128 x 128 pick and it - 8 for a 256 x 256 one
// (sub_833768E0 +0x638..+0x64C, by sub_83380088) and hands r21 to the record write (sub_822A3450 r7), the used words (sub_822AF910 r5) and
// the store put (sub_822A1458 r5). A side put answers PageByte(r); every r21 it can become is a Sentinel (never a store number).
inline constexpr uint8_t kSentinel = 0xF0;
inline constexpr uint8_t PageByte(Res r) { return r == kHigh ? uint8_t(kSentinel + 8) : kSentinel; }
inline constexpr bool IsSentinel(uint32_t b) {
  b &= 0xFF;
  return b == kSentinel - 8u || b == kSentinel || b == kSentinel + 8u;  // either size check's subtraction, from either page byte
}
static_assert(IsSentinel(PageByte(kLow)) && IsSentinel(uint8_t(PageByte(kHigh) - 8)) && IsSentinel(uint8_t(PageByte(kLow) - 8)) &&
                  IsSentinel(PageByte(kHigh)),
              "every r21 a side put can become");
static_assert(kSentinel - 8u >= kGameLimit, "a sentinel is never a store number");

// ---- the record sub_822AF910 numbers (the paint data's 45 records of 1092 bytes, from its word +148) ----
inline constexpr uint32_t kRecords = 45, kRecordBytes = 1092, kRecordNumber = 2, kRecordKind = 4;
inline constexpr uint32_t kKindPaint = 26;  // a Paint Tool logo record
// sub_822AF910 +0x40..+0x110 walks all 45 records and keeps the LAST whose byte +0 equals the paint data's part id (its word +56) and whose
// byte +1 equals its layer byte (+60); +0x124 writes r5's low byte into that record's number. `recs` = a byte view of the 45 records.
// -1 = no record matched (the game then numbers none).
inline int32_t NumberedRecord(const uint8_t* recs, uint32_t id, uint32_t layer) {
  int32_t hit = -1;
  for (uint32_t j = 0; j < kRecords; ++j) {
    const uint8_t* r = recs + size_t(kRecordBytes) * j;
    if (r[0] == id && r[1] == (layer & 0xFF)) hit = int32_t(j);
  }
  return hit;
}
// That record takes the side put's tag only as the put left it: a Paint Tool record holding a sentinel. Every other record keeps its number
// (a stock record's number is its own: /CART/TEXP kind 20 has 239 entries, so 0xE8 is a real stock logo).
inline bool TakesTag(const uint8_t* rec) {
  const uint32_t v = uint32_t(rec[kRecordNumber]) << 8 | rec[kRecordNumber + 1];
  return rec[kRecordKind] == kKindPaint && v < 0x100 && IsSentinel(v);
}

// ---- the one index ----
// Its file's name and the key it carries (logo_store_ext_core.h's index format checks it): "ARENALOG" in ASCII.
inline constexpr uint64_t kIndexKey = 0x4152454E414C4F47ull;

// The side index for picture `pic_hash` of resolution r: the index's own entry for that picture, else the first free index from the
// picture's hash. -1 only when all kSideSpan indexes of r are taken.
inline int32_t SideIndex(const lse::Side& s, Res r, uint64_t pic_hash) {
  for (const auto& [key, p] : s.pics)
    if (key.first == uint8_t(r) && p->hash == pic_hash) return int32_t(key.second);
  const uint32_t home = uint32_t(pic_hash % kSideSpan);
  for (uint32_t i = 0; i < kSideSpan; ++i) {
    const uint32_t k = kSideFirst + (home + i) % kSideSpan;
    if (!s.Get(r, k)) return int32_t(k);
  }
  return -1;
}

// The 8 descriptor bytes a store put would write for this entry (sub_822A1458 +0x70..+0x88: +0 used, +1 r6, +2 r7 == 1; +3 the number
// sub_822AF250 gives it), kept in the side picture's header for the record; nothing reads them back.
inline std::array<uint8_t, lse::kHeaderBytes> DescHeader(Res r, uint32_t k, uint8_t b1, bool b2) {
  std::array<uint8_t, lse::kHeaderBytes> h{};
  h[0] = 1, h[1] = b1, h[2] = b2 ? 1 : 0, h[3] = uint8_t(r == kHigh ? 8 : 0);
  lse::PutBe32(h.data() + 4, k);
  return h;
}

}  // namespace wwe2k14::arena_logo_ext
