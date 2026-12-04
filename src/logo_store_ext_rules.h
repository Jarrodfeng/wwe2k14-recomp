// wwe2k14 - S112 LOGOHOOKS (docs\research\s112\LOGOHOOKS.md): the pure rules the logo store hooks (src\logo_store_ext.h) add on top of
// the core (src\logo_store_ext_core.h): which side pictures a layer still wears, what the EDIT LAYERS page asks of the store, and the
// side's answer to the two header walks. std only; the unit is tools\tests\logo_store_ext_rules_test.cpp.
#pragma once
#include <cstdint>
#include <iterator>

#include "logo_store_ext_core.h"

namespace wwe2k14::logo_store_ext {

// The block's layer records (sub_822D60F0 +0x74..+0x120): 3 banks 4928 bytes apart from the block base, 56 records of 88 bytes each; a
// record's u16 at +0 is the logo index it wears, its byte at +2 the layer type (66 = a low resolution logo, 67 = a high one).
inline constexpr uint32_t kLayerBanks = 3, kLayerBankBytes = 4928, kLayersPerBank = 56, kLayerBytes = 88;
inline constexpr uint8_t kTypeLow = 66, kTypeHigh = 67;
static_assert(kLayersPerBank * kLayerBytes == kLayerBankBytes, "a bank is its 56 records");
inline constexpr uint8_t LayerType(Res r) { return r == kLow ? kTypeLow : kTypeHigh; }
// The resolution a layer's type names, as sub_822FDCB8 +0xBC reads it (66 low, anything else high).
inline constexpr Res ResOfLayerType(uint8_t type) { return type == kTypeLow ? kLow : kHigh; }

// Does any layer record of the block wear entry (r, k)? (sub_822D60F0's test, for one entry.)
inline bool Worn(const uint8_t* b, Res r, uint32_t k) {
  const uint8_t type = LayerType(r);
  for (uint32_t bank = 0; bank < kLayerBanks; ++bank)
    for (uint32_t i = 0; i < kLayersPerBank; ++i) {
      const uint8_t* rec = b + bank * kLayerBankBytes + i * kLayerBytes;
      if (rec[2] == type && (uint32_t(rec[0]) << 8 | rec[1]) == k) return true;
    }
  return false;
}
// sub_822D60F0's rule over the side: every side picture no layer wears is let go. Returns how many were.
inline uint32_t FreeUnworn(const uint8_t* b, Side& s) {
  uint32_t n = 0;
  for (auto it = s.pics.begin(); it != s.pics.end();) {
    if (Worn(b, Res(it->first.first), it->first.second)) {
      ++it;
    } else {
      it = s.pics.erase(it);
      ++n;
    }
  }
  return n;
}

// sub_8338EDF0's answer over the block and the side: 1 = the superstar wears high resolution logos, 2 = low, 0 = none. The game answers 3
// when both banks are used, which its callers do not take as a resolution (sub_8338FD68 builds high textures, the save steps sub_83399150
// / sub_8339AB70 leave the logo flag unset); a mixed store answers its block owner's resolution instead.
inline uint32_t PageBits(const uint8_t* b, const Side* s) {
  const bool high = CountUsed(b, s, kHigh) > 0, low = CountUsed(b, s, kLow) > 0;
  if (high && low) return Owner(b, s) == int(kLow) ? 2u : 1u;
  return high ? 1u : low ? 2u : 0u;
}
// The logo picker's question to sub_8338EEA8 (sub_83409868 +0x1E0..+0x1FC): the game asks for the current layer's entry in the resolution
// sub_8338EDF0 answers (1 -> high), which on a mixed store is the block owner's, not the layer's. The layer's own type (its record byte +2)
// names the right bank: 66 low, 67 high; any other type (not a logo layer, or no layer: 0) keeps the game's question.
inline Res PickerRes(uint8_t layer_type, Res game) { return layer_type == kTypeLow ? kLow : layer_type == kTypeHigh ? kHigh : game; }
// sub_8338EEA8's answer: the sum of entry (r, k) when it is used, else 0.
inline uint32_t PageSum(const uint8_t* b, const Side* s, Res r, uint32_t k) { return Used(b, s, r, k) ? Sum(b, s, r, k) : 0u; }

// sub_822D4DC8's test over the side: a picture whose 56-byte header has a non-zero byte +41 (sub_827D8B20 returns it sign-extended).
inline bool AnyHeaderFlag(const Side& s) {
  for (const auto& kv : s.pics)
    if (kv.second->header[41] != 0) return true;
  return false;
}

// ---- the parts catalogue a layer is resolved through (S112 LOGOCAP, docs\research\s112\LOGOCAP.md; the hooks: logo_store_catalog.h) ----
// Create a Superstar's parts catalogue ([[0x836F2DB8]+20], sub_822D2918; filled from edit.pac's /EDIT/EXSS by sub_822EBA28) keeps per layer
// type a 16-byte slot at +56 + 16 * type (sub_822EB0B0): a u16 entry count at +0, the 76-byte entries at [slot+12]. The logo types hold 10
// (66) and 2 (67) entries, all byte for byte the same: the store's bank sizes. A side index is past them and resolved to no catalogue.
inline constexpr uint32_t kCatalogSlotAt = 56, kCatalogSlotBytes = 16;
inline constexpr bool IsLogoLayerType(uint32_t type) { return type == kTypeLow || type == kTypeHigh; }
// The index a catalogue resolver is asked for layer (type, k) when the catalogue holds `count` entries of the type: a logo index past them
// asks k % count (every logo entry is the same bytes); any other type, no entry (0xFFFF) or any value past a u16 index (a caller's -1), a
// type with none, or k in range: k, the game's.
inline constexpr uint32_t CatalogAsk(uint32_t type, uint32_t k, uint32_t count) {
  return IsLogoLayerType(type) && k <= kMaxIndex && count != 0 && k >= count ? k % count : k;
}
// The record builder sub_822E0F40 asked for a logo layer past the count: it reads the catalogue with `ask`, and its one sub_822D8B78 call
// (the index it writes into the record it builds) gets the logo's own index `k` back, once (logo_store_catalog.h).
struct KeepIndex {
  bool on = false;
  uint32_t ask = 0, k = 0;
  uint32_t Pass(uint32_t r4) {
    if (!on || r4 != ask) return r4;
    on = false;
    return k;
  }
};
// The EDIT LAYERS page's picker texture table (sub_8338FD68, LOGOCAP finding 3): 10 words at root+4544 ([0x839BFC7C]), one texture per
// used block entry of the page's resolution (low: 0..9, high: 0..1); the word after them, +4584, is the table's state, 2 when ready
// (sub_8338F208). The page's preview sub_833E2C30 reads word k of a selected logo layer once the table is ready. A layer whose entry is in
// the side (PageSideLayer: every k past the table, and a side entry below it) is answered from the page's own texture of it instead,
// whatever the table's state (S112 LOGOPREVIEW2, logo_store_side_preview.h).
inline constexpr uint32_t kPageTextureSlots = 10;
// Is layer (type, k) on a store whose block owner is `owner` a logo whose entry is in the side? Then r = its resolution. A logo entry in
// the block (Where) keeps the game's word k, which is below the table's 10 (k < Cap(r)).
inline bool PageSideLayer(int owner, uint32_t type, uint32_t k, Res& r) {
  if (!IsLogoLayerType(type) || k > kMaxIndex) return false;
  r = ResOfLayerType(uint8_t(type));
  return Where(owner, r, k) == At::Side;
}
// The preview's one side texture (S112 LOGOPREVIEW2): built for the selected side layer when the preview first asks for it, kept while the
// same picture stays selected, replaced when another side layer is (the old one handed back to be freed), dropped with the page.
struct SidePreview {
  struct Key {
    uint8_t res = 0;
    uint32_t k = 0, picture = 0;  // picture: the guest copy the texture is filled from (the blank when the side has none)
    bool operator==(const Key& o) const { return res == o.res && k == o.k && picture == o.picture; }
  };
  Key key;
  uint32_t obj = 0;  // the texture object; 0 = none
  bool Holds(const Key& want) const { return obj != 0 && key == want; }
  // Keep `o` for `want`; returns the texture it replaces (0 = none), for the caller to free.
  uint32_t Replace(const Key& want, uint32_t o) {
    const uint32_t old = obj;
    key = want, obj = o;
    return old;
  }
  uint32_t Drop() { return Replace(Key{}, 0); }
};
// The layer objects whose record a wrapped resolver reads from a guest copy asking CatalogAsk's index (logo_store_catalog.h): object ->
// the copy's address. At most one per layer slot (64); a null object or copy, or a full list, adds nothing (that layer then resolves as
// the game's own code does). The game's record is never written.
struct RecordRedirects {
  static constexpr uint32_t kMax = 64;
  uint32_t obj[kMax] = {}, copy[kMax] = {};
  uint32_t n = 0;
  bool Add(uint32_t o, uint32_t c) {
    if (!o || !c || n == kMax) return false;
    obj[n] = o, copy[n] = c, ++n;
    return true;
  }
  uint32_t Find(uint32_t o) const {
    for (uint32_t i = 0; i < n; ++i)
      if (obj[i] == o) return copy[i];
    return 0;
  }
};

}  // namespace wwe2k14::logo_store_ext
