// wwe2k14 - S112 LOGOSTOREKEY (docs\research\s112\LOGOSTOREKEY.md): a created superstar's side logos named by GLOBAL tags, so a side entry
// resolves to its own picture whatever other superstar holds the same console block. std only (no rex / Windows / game headers); the hooks
// are src\logo_store_ext.h; the unit is tools\tests\logo_store_tags_test.cpp.
//
// Why: a layer record (in the block itself: 3 banks x 56 records of 88 bytes, u16 +0 the entry, byte +2 the type 66 low / 67 high) names a
// side entry by its number k alone. v0.5.2 numbered side entries by position (FreeIndex: the first free number from the bank's cap), so two
// superstars whose blocks were byte for byte equal (the same block logos and layers) but wore different side pictures under the same
// number shared one sidecar (named by the block's content hash) and the later save's pictures showed on both.
//
// Now every NEW side entry takes a TAG: a number from kTagFirst that no superstar has used (the one index below holds every tag ever handed
// out, never dropped), and ONE index for every superstar (<root>\superstars\logos\<kTagIndexKey>.lgx, logo_store_ext_core.h's index
// format, pictures in the shared pool) maps each tag to its one picture; the index file is written at the put. So a tag names one picture
// for every block copy (the .cas package's 4 stores, a story save's, a participant's), and two blocks that wear different pictures wear
// different numbers, so their bytes (and the per-block sidecar's name) differ.
//   * a block entry (the console's 2 high / 10 low) is the game's, as before: a superstar within the console's limits never takes a tag;
//   * a v0.5.2 side entry (a number below kTagFirst) stays in its block's own sidecar, found by content hash, as before;
//   * a block's OWN entry (its sidecar's, or the live binding's) is its picture; the index fills only the tags a block's layers wear and
//     its side lacks (Adopt, WornTags), so a block whose sidecar is gone still finds them. Own first, because the index can be lost
//     (deleted, or refused as damaged) and then hands a tag out again: the block's own file is the one record of what it wore. The same
//     makes kTagFirst safe for a v0.5.2 positional entry at or past it: that entry lives only in its block's sidecar, which wins for it.
#pragma once
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "logo_store_ext_core.h"
#include "logo_store_ext_rules.h"  // the layer records (kLayerBanks, kLayerBankBytes, kLayersPerBank, kLayerBytes, kTypeLow / kTypeHigh)

namespace wwe2k14::logo_store_ext {

// The first tag. A v0.5.2 positional number counts from 0 (the other resolution) or the cap (the owner's) and stays below the number of
// side entries a block holds at once (the free reuses holes; the free of unworn entries keeps at most the 3 x 56 worn ones), so it stays
// below this.
inline constexpr uint32_t kTagFirst = 256;
// The index's file name and the key it carries: "CASLOGOS" in ASCII.
inline constexpr uint64_t kTagIndexKey = 0x4341534C4F474F53ull;
inline constexpr bool IsTag(uint32_t k) { return k >= kTagFirst && k <= kMaxIndex; }
static_assert(kTagFirst >= Cap(kLow) && kTagFirst >= Cap(kHigh), "a tag is never a block entry");
static_assert(kLayersPerBank * kLayerBanks + Cap(kLow) < kTagFirst, "a positional number stays below the first tag");

// The first tag of resolution r that neither the index nor the block's side holds; -1 when every tag is taken.
inline int32_t FreeTag(const Side& index, const Side* s, Res r) {
  for (uint32_t k = kTagFirst; k <= kMaxIndex; ++k)
    if (!index.Get(r, k) && !(s && s->Get(r, k))) return int32_t(k);
  return -1;
}
// sub_822D5030's answer: the first free block entry the block may take (the game's own rule), else a new tag.
inline int32_t FreeEntry(const uint8_t* b, const Side* s, const Side& index, Res r) {
  const int owner = Owner(b, s);
  if (owner < 0 || owner == int(r))
    for (uint32_t k = 0; k < Cap(r); ++k)
      if (!BlockUsed(b, r, k)) return int32_t(k);
  return FreeTag(index, s, r);
}

// Every tag a layer record of the block wears (type 66 low / 67 high, u16 +0 a tag), in record order (repeats kept).
inline std::vector<std::pair<Res, uint32_t>> WornTags(const uint8_t* b) {
  std::vector<std::pair<Res, uint32_t>> out;
  for (uint32_t bank = 0; bank < kLayerBanks; ++bank)
    for (uint32_t i = 0; i < kLayersPerBank; ++i) {
      const uint8_t* rec = b + bank * kLayerBankBytes + i * kLayerBytes;
      if (rec[2] != kTypeLow && rec[2] != kTypeHigh) continue;
      const uint32_t k = uint32_t(rec[0]) << 8 | rec[1];
      if (IsTag(k)) out.push_back({ResOfLayerType(rec[2]), k});
    }
  return out;
}

// ---- the one index of tags (every superstar's), read from its file the first time it is asked ----
class TagIndex {
 public:
  // The user data root (a new root starts a new index, read on first use).
  void SetRoot(const std::filesystem::path& root) {
    std::lock_guard<std::mutex> lock(m_);
    root_ = root, loaded_ = false, refused_ = false, side_ = Side{}, load_note_.clear();
  }
  // sub_822D5030's answer for block b (its side s, or none).
  int32_t Free(const uint8_t* b, const Side* s, Res r) {
    std::lock_guard<std::mutex> lock(m_);
    return FreeEntry(b, s, Load(), r);
  }
  // A put of picture p at tag (r, k): p joins the index and the index file is written. When the index already names another picture
  // there (the tag handed out again after the index was lost), the index keeps its first and `note` says so; the block takes p, its own.
  // Returns the picture the block's side takes.
  PicRef Put(Res r, uint32_t k, PicRef p, std::string& note) {
    std::lock_guard<std::mutex> lock(m_);
    Side& ix = Load();
    const auto it = ix.pics.find({uint8_t(r), k});
    if (it != ix.pics.end() && !it->second->missing) {
      if (it->second->hash != p->hash) note = "tag " + std::to_string(k) + " already names another picture in the index: this block keeps its own";
      else p = it->second;
      return p;
    }
    PutSide(ix, -1, r, k, p);
    Write(note);
    return p;
  }
  // The index's picture of tag (r, k), or none.
  PicRef Get(Res r, uint32_t k) {
    std::lock_guard<std::mutex> lock(m_);
    Side& ix = Load();
    const auto it = ix.pics.find({uint8_t(r), k});
    return it == ix.pics.end() ? nullptr : it->second;
  }
  // Block b's side s (from its sidecar, or live): every tag s holds keeps s's picture (the block's own; `note` names a tag the index gives
  // another picture); a tag s holds that the index lacks (its picture in the pool) joins the index; every tag b's layers wear that s lacks
  // and the index holds joins s. True = s changed.
  bool Adopt(const uint8_t* b, Side& s, std::string& note) {
    std::lock_guard<std::mutex> lock(m_);
    Side& ix = Load();
    bool changed = false, grew = false;
    for (const auto& [key, p] : s.pics) {
      if (!IsTag(key.second)) continue;
      const auto it = ix.pics.find(key);
      if (it == ix.pics.end()) {
        if (!p->missing) ix.pics[key] = p, grew = true;
      } else if (it->second->hash != p->hash) {
        note += (note.empty() ? "" : "; ") + std::string("tag ") + std::to_string(key.second) +
                " names another picture in the index (handed out again): this block keeps its own";
      }
    }
    for (const auto& [r, k] : WornTags(b)) {
      if (s.Get(r, k)) continue;
      const auto it = ix.pics.find({uint8_t(r), k});
      if (it == ix.pics.end()) continue;
      s.pics[{uint8_t(r), k}] = it->second;
      changed = true;
    }
    if (grew) Write(note);
    return changed;
  }
  size_t Size() {
    std::lock_guard<std::mutex> lock(m_);
    return Load().pics.size();
  }
  // Why the index file was not used, or which pictures it lacks (once; empty when nothing to say).
  std::string TakeLoadNote() {
    std::lock_guard<std::mutex> lock(m_);
    Load();
    return std::exchange(load_note_, std::string());
  }

 private:
  Side& Load() {
    if (loaded_) return side_;
    loaded_ = true;
    if (root_.empty()) return side_;
    std::string why;
    if (!LoadSidecar(root_, kTagIndexKey, side_, why)) {
      side_ = Side{};
      if (why != "no sidecar") refused_ = true, load_note_ = "the logo tag index was refused and will not be overwritten: " + why;
    } else if (!why.empty()) {
      load_note_ = "the logo tag index: " + why;
    }
    return side_;
  }
  void Write(std::string& note) {
    std::string why;
    if (root_.empty()) why = "no save folder";
    else if (refused_) why = "the file on disk was refused at load (kept as it is)";
    else if (SaveSidecar(root_, kTagIndexKey, side_, why)) return;
    note = note.empty() ? why : note + "; " + why;
  }

  std::mutex m_;
  std::filesystem::path root_;
  bool loaded_ = false, refused_ = false;
  Side side_;
  std::string load_note_;
};

}  // namespace wwe2k14::logo_store_ext
