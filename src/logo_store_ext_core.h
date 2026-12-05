// wwe2k14 - S112 LOGOSTORE (docs\research\s112\LOGOSTORE.md; Jarrod 2026-12-04, option B: "lift the Created Superstar logo limits
// entirely"): the PURE half of a created superstar's logo store past the game's 2 high / 10 low entries. std only (no rex / Windows / game
// headers). The hooks that use it are the LOGOSTORE caller lanes (src\logo_store_ext.h, not in this lane); the unit is
// tools\tests\logo_store_ext_test.cpp.
//
// The game's store (the editor's at edit object +5024, sub_822DCD30; four in every NNCustomSuperStar.cas package from +20; one per match
// participant at +704 of its buffer, sub_822EC9E8; one per story-save superstar at +5468) is ONE fixed 189,564-byte block whose picture area
// is shared: either up to 2 High Resolution entries (256x256: 1 KB palette + 64 KB 8-bit pixels) or up to 10 Low Resolution ones (128x128:
// 1 KB + 16 KB). A logo layer names its entry by a u16 index and its resolution by the layer type byte (66 low, 67 high).
//
// This file keeps the block as the game makes it and adds a SIDE per block for every entry the block cannot hold:
//   * the block's OWNER is the resolution whose entries the block holds (the one with a used byte; none while both are empty);
//   * entry (r, k) is in the block when r is the owner (or there is none yet) and k < Cap(r); every other entry is in the side;
//   * so a superstar within the console's limits never has a side, and its block is byte for byte the console's.
// A side lives in the Registry under the block's guest address (bound when the hooks make or copy it) and on disk as a small INDEX named by
// the block's content hash (<user data root>\superstars\logos\<16 hex>.lgx), so the package, a story save and a replay that hold the same
// block bytes all find it, whichever file they came from. The index names each picture by its own content hash; the pictures live once each
// in a POOL (<user data root>\superstars\logos\pics\<16 hex>.lgp, written once, never rewritten), so a re-save after a layer edit (a new
// block hash) writes only a new index (S112 LOGOSTORE review decision: the main session, 2026-12-04). Nothing here deletes a file.
#pragma once
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#include "seat_card.h"  // seat_card::detail::ReadAll / WriteAtomic (std only)

namespace wwe2k14::logo_store_ext {

// ---- the game's block (offsets from the block base) ----
inline constexpr uint32_t kStoreBytes = 189564;  // sub_822D8460 copies this many; the package stride 0x2E47C
inline constexpr uint32_t kUsedLowAt = 14872;    // 10 bytes, 1 = entry used (sub_822D5030, sub_822D4C68)
inline constexpr uint32_t kUsedHighAt = 14882;   // 2 bytes
inline constexpr uint32_t kPictureAt = 14884;    // P: the shared picture area
inline constexpr uint32_t kSumHighAt = 148004, kHeaderHighAt = 148012;  // P + 133120 / + 133128 (sub_822D4C68 +0x100 / +0x104)
inline constexpr uint32_t kSumLowAt = 188964, kHeaderLowAt = 189004;    // P + 174080 / + 174120
inline constexpr uint32_t kHeaderBytes = 56, kPaletteBytes = 1024;
inline constexpr uint32_t kNoEntry = 0xFFFF;     // a layer's u16 when it wears no logo (sub_822D5FA0)
inline constexpr uint32_t kMaxIndex = 0xFFFE;    // the largest index a layer's u16 can name

// The resolution as the game's store functions take it in r4 (sub_822D4C68 / 5030 / 5090 / 4F08): 1 = low (layer type 66), 0 = high (67).
enum Res : uint8_t { kHigh = 0, kLow = 1 };
inline constexpr uint32_t Cap(Res r) { return r == kLow ? 10u : 2u; }
inline constexpr uint32_t Edge(Res r) { return r == kLow ? 128u : 256u; }
inline constexpr uint32_t PixelBytes(Res r) { return Edge(r) * Edge(r); }
inline constexpr uint32_t UsedAt(Res r, uint32_t k) { return (r == kLow ? kUsedLowAt : kUsedHighAt) + k; }
inline constexpr uint32_t PaletteAt(Res, uint32_t k) { return kPictureAt + kPaletteBytes * k; }
inline constexpr uint32_t PixelsAt(Res r, uint32_t k) {
  return r == kLow ? kPictureAt + 10240 + 16384 * k : kPictureAt + 2048 + 65536 * k;  // after the 10 / 2 palettes
}
inline constexpr uint32_t SumAt(Res r, uint32_t k) { return (r == kLow ? kSumLowAt : kSumHighAt) + 4 * k; }
inline constexpr uint32_t HeaderAt(Res r, uint32_t k) { return (r == kLow ? kHeaderLowAt : kHeaderHighAt) + kHeaderBytes * k; }
static_assert(HeaderAt(kLow, 10) == kStoreBytes, "the 10 low headers end the block");
static_assert(PixelsAt(kLow, 10) == kSumLowAt && PixelsAt(kHigh, 2) == kSumHighAt, "each bank's pixels end at its sums");
static_assert(HeaderAt(kHigh, 2) <= kSumLowAt, "the high bank's sums and headers lie inside the low bank's pixels (the union)");

inline uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
inline void PutBe32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }
inline uint64_t Be64(const uint8_t* p) { return uint64_t(Be32(p)) << 32 | Be32(p + 4); }
inline void AppendBe64(std::string& out, uint64_t v) {
  for (int i = 7; i >= 0; --i) out.push_back(char(uint8_t(v >> (8 * i))));
}

// ---- fingerprints ----
inline uint64_t Fnv1a(const uint8_t* p, size_t n, uint64_t h = 0xCBF29CE484222325ull) {
  for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x100000001B3ull;
  return h;
}
// A picture's pool name: its resolution byte, palette and pixels (the header and sum stay in the index, so two blocks that wear the same
// picture under other headers still share one pool file).
inline uint64_t PicHash(Res r, const uint8_t* palette, const uint8_t* pixels) {
  const uint8_t rb = uint8_t(r);
  return Fnv1a(pixels, PixelBytes(r), Fnv1a(palette, kPaletteBytes, Fnv1a(&rb, 1)));
}

// ---- one side picture: immutable once made, shared by every block copy that holds it ----
// Its guest copy (what the game draws from) is not the picture's: it belongs to the session's GuestPool below, keyed by `hash`, and outlives
// every Pic and every binding (LOGOHOOKS review: the game's texture object keeps the addresses).
// missing: the index named this picture but its pool file was absent or damaged when it was loaded: palette and pixels are all 0 (a fully
// transparent picture: the entry draws the blank), `hash` still names the file, and a save writes no pool file for it.
struct Pic {
  Res res = kHigh;
  uint32_t sum = 0;
  uint64_t hash = 0;  // PicHash: the pool file's name
  bool missing = false;
  std::array<uint8_t, kHeaderBytes> header{};
  std::vector<uint8_t> palette, pixels;  // kPaletteBytes, PixelBytes(res)
  Pic() = default;
  Pic(const Pic&) = delete;
  Pic& operator=(const Pic&) = delete;
  bool Valid() const { return palette.size() == kPaletteBytes && pixels.size() == PixelBytes(res); }
};
using PicRef = std::shared_ptr<Pic>;
inline PicRef MakePic(Res r, uint32_t sum, const uint8_t* header, const uint8_t* palette, const uint8_t* pixels) {
  auto p = std::make_shared<Pic>();
  p->res = r, p->sum = sum;
  std::memcpy(p->header.data(), header, kHeaderBytes);
  p->palette.assign(palette, palette + kPaletteBytes);
  p->pixels.assign(pixels, pixels + PixelBytes(r));
  p->hash = PicHash(r, palette, pixels);
  return p;
}

// ---- one block's side ----
struct Side {
  int owner = -1;  // the block's owner when the side was last changed (kept so an emptied block keeps its rule); -1 none
  std::map<std::pair<uint8_t, uint32_t>, PicRef> pics;  // (res, k) -> picture
  bool Empty() const { return pics.empty(); }
  const Pic* Get(Res r, uint32_t k) const {
    const auto it = pics.find({uint8_t(r), k});
    return it == pics.end() ? nullptr : it->second.get();
  }
};

// ---- the block over a HOST byte view `b` (kStoreBytes bytes: the guest block's bytes as they are, big-endian words) ----
inline bool BlockUsed(const uint8_t* b, Res r, uint32_t k) { return k < Cap(r) && b[UsedAt(r, k)] != 0; }
inline uint32_t BlockSum(const uint8_t* b, Res r, uint32_t k) { return k < Cap(r) ? Be32(b + SumAt(r, k)) : 0; }
inline bool BlockAny(const uint8_t* b, Res r) {
  for (uint32_t k = 0; k < Cap(r); ++k)
    if (b[UsedAt(r, k)]) return true;
  return false;
}
// The game never fills both banks; if a block somehow has both, high wins (sub_8338EDF0 tests the high bytes first).
inline int BlockOwner(const uint8_t* b) { return BlockAny(b, kHigh) ? int(kHigh) : BlockAny(b, kLow) ? int(kLow) : -1; }
inline int Owner(const uint8_t* b, const Side* s) {
  const int o = BlockOwner(b);
  return o >= 0 ? o : s ? s->owner : -1;
}

enum class At { Block, Side };
inline At Where(int owner, Res r, uint32_t k) { return (owner < 0 || owner == int(r)) && k < Cap(r) ? At::Block : At::Side; }

// ---- the store's LAYOUT, where the side files depend on it (S112 LOGOTITLE) ----
// The caps a side index is checked against (an entry the block would hold is refused) and the folder its index lives in. Every function
// below that takes one defaults to Create a Superstar's (2 high / 10 low, <root>\superstars\logos); Create a Championship's title block
// (src\title_logo_ext_core.h) passes its own (2 / 8, <root>\titles\logos). The picture pool (PicPath) is shared by every layout.
struct Layout {
  uint32_t cap_high, cap_low;
  const char* dir;  // the folder under the user data root that holds logos\<hash>.lgx
};
inline constexpr Layout kSuperstarLayout{2, 10, "superstars"};
inline constexpr uint32_t CapOf(const Layout& l, Res r) { return r == kLow ? l.cap_low : l.cap_high; }
inline At Where(const Layout& l, int owner, Res r, uint32_t k) {
  return (owner < 0 || owner == int(r)) && k < CapOf(l, r) ? At::Block : At::Side;
}
static_assert(CapOf(kSuperstarLayout, kHigh) == Cap(kHigh) && CapOf(kSuperstarLayout, kLow) == Cap(kLow), "the default is the superstar block");

inline bool Used(const uint8_t* b, const Side* s, Res r, uint32_t k) {
  return Where(Owner(b, s), r, k) == At::Block ? BlockUsed(b, r, k) : s && s->Get(r, k);
}
inline uint32_t Sum(const uint8_t* b, const Side* s, Res r, uint32_t k) {
  if (Where(Owner(b, s), r, k) == At::Block) return BlockSum(b, r, k);
  const Pic* p = s ? s->Get(r, k) : nullptr;
  return p ? p->sum : 0;
}

// sub_822D5090's answer over the block and the side: the entry of resolution r whose sum is `sum`, the block's first (exactly the game's
// walk: every entry of the bank, used or not, when the block may hold r), then the side's by index; -1 = none.
inline int32_t FindBySum(const uint8_t* b, const Side* s, Res r, uint32_t sum) {
  const int owner = Owner(b, s);
  for (uint32_t k = 0; k < Cap(r); ++k)
    if (Where(owner, r, k) == At::Block && BlockSum(b, r, k) == sum) return int32_t(k);
  if (s)
    for (const auto& [key, p] : s->pics)
      if (key.first == uint8_t(r) && p->sum == sum) return int32_t(key.second);
  return -1;
}

// sub_822D5030's answer without the cap: the first free block entry the block may take, else the first free side index (from Cap(r) for the
// owner, from 0 for the other resolution). -1 only when every index a layer can name is taken.
inline int32_t FreeIndex(const uint8_t* b, const Side* s, Res r) {
  const int owner = Owner(b, s);
  uint32_t k = 0;
  if (owner < 0 || owner == int(r)) {
    for (; k < Cap(r); ++k)
      if (!BlockUsed(b, r, k)) return int32_t(k);
  }
  for (; k <= kMaxIndex; ++k)
    if (!s || !s->Get(r, k)) return int32_t(k);
  return -1;
}

// sub_822D4F60's answer over both halves: how many entries of resolution r are used.
inline uint32_t CountUsed(const uint8_t* b, const Side* s, Res r) {
  const int owner = Owner(b, s);
  uint32_t n = 0;
  for (uint32_t k = 0; k < Cap(r); ++k) n += Where(owner, r, k) == At::Block && BlockUsed(b, r, k);
  if (s)
    for (const auto& kv : s->pics) n += kv.first.first == uint8_t(r);
  return n;
}
// One past the highest used index of resolution r (what a reader that walks "every entry" walks: the game's walkers stop at Cap(r)).
inline uint32_t Extent(const uint8_t* b, const Side* s, Res r) {
  const int owner = Owner(b, s);
  uint32_t e = 0;
  for (uint32_t k = 0; k < Cap(r); ++k)
    if (Where(owner, r, k) == At::Block && BlockUsed(b, r, k)) e = k + 1;
  if (s)
    for (const auto& kv : s->pics)
      if (kv.first.first == uint8_t(r) && kv.first.second + 1 > e) e = kv.first.second + 1;
  return e;
}

// Side changes (the block half of a put / free is the game's own function: sub_822D4C68 / sub_822D4960 / sub_822D4858 / sub_822D5FA0).
// PutSide remembers the block's owner at the time, so the rule outlives an emptied block.
inline void PutSide(Side& s, int owner_now, Res r, uint32_t k, PicRef p) {
  if (owner_now >= 0) s.owner = owner_now;
  s.pics[{uint8_t(r), k}] = std::move(p);
}
inline void FreeSide(Side& s, Res r, uint32_t k) { s.pics.erase({uint8_t(r), k}); }

// sub_822D4C68's stores for an entry the block holds (used byte, palette, pixels, sum, header): the block layout in one place, so a unit
// can check that a block written through this store is the console's block.
inline void WriteBlockEntry(uint8_t* b, Res r, uint32_t k, uint32_t sum, const uint8_t* header, const uint8_t* palette, const uint8_t* pixels) {
  b[UsedAt(r, k)] = 1;
  std::memcpy(b + PaletteAt(r, k), palette, kPaletteBytes);
  std::memcpy(b + PixelsAt(r, k), pixels, PixelBytes(r));
  PutBe32(b + SumAt(r, k), sum);
  std::memcpy(b + HeaderAt(r, k), header, kHeaderBytes);
}

// The BANK print: the used bytes and the sums of both banks. Only the game's store functions write them (a layer edit does not): the put
// sub_822D4C68 (used byte + sum), the free sub_822D60F0 (used byte 0; sub_822D4960 / sub_822D4858 zero the sum), the clear sub_822D5FA0 and
// the copy sub_822D8460. So every hook that runs one of them moves its binding to the new print (Registry::Rebind; the clear drops it, the
// copy rebinds through CopySide), and a binding whose print still does not match means another superstar's block now sits at that address.
inline uint64_t BankPrint(const uint8_t* b) {
  uint64_t h = Fnv1a(b + kUsedLowAt, 12);
  h = Fnv1a(b + kSumHighAt, 4 * Cap(kHigh), h);
  return Fnv1a(b + kSumLowAt, 4 * Cap(kLow), h);
}
// The CONTENT hash: every byte of the block. A sidecar is found by it.
inline uint64_t ContentHash(const uint8_t* b) { return Fnv1a(b, kStoreBytes); }

// ---- the registry: guest block address -> its side ----
// Letting go of a side frees host memory only (the guest copies are the GuestPool's), so nothing needs to happen outside the lock.
class Registry {
 public:
  // The side bound at `block` when its bank print is still `print`; false = none, or stale (then dropped).
  bool Lookup(uint32_t block, uint64_t print, Side& out) {
    std::lock_guard<std::mutex> lock(m_);
    const auto it = map_.find(block);
    if (it == map_.end()) return false;
    if (it->second.print != print) return map_.erase(it), false;
    out = it->second.side;
    return true;
  }
  // Binds `s` at `block` (an empty side unbinds).
  void Store(uint32_t block, const Side& s, uint64_t print) {
    std::lock_guard<std::mutex> lock(m_);
    if (s.Empty()) map_.erase(block);
    else map_[block] = Bound{s, print};
  }
  // Moves the binding at `block` from print `before` to `after`: what a hook calls around the game's own put or free of a BLOCK entry
  // (sub_822D4C68 / sub_822D60F0: both change the bytes the print covers). Without it the next Lookup takes the side for another
  // superstar's and drops it. False = nothing bound at `block` under `before` (then nothing changes).
  bool Rebind(uint32_t block, uint64_t before, uint64_t after) {
    std::lock_guard<std::mutex> lock(m_);
    const auto it = map_.find(block);
    if (it == map_.end() || it->second.print != before) return false;
    it->second.print = after;
    return true;
  }
  void Drop(uint32_t block) {
    std::lock_guard<std::mutex> lock(m_);
    map_.erase(block);
  }
  size_t Size() {
    std::lock_guard<std::mutex> lock(m_);
    return map_.size();
  }

 private:
  struct Bound {
    Side side;
    uint64_t print = 0;
  };
  std::mutex m_;
  std::unordered_map<uint32_t, Bound> map_;
};

// sub_822D8460's copy of block `src` to `dst` (both bank prints read AFTER the copy, so they are equal): dst gets src's side, or none.
inline void CopySide(Registry& reg, uint32_t dst, uint32_t src, uint64_t print) {
  Side s;
  if (reg.Lookup(src, print, s)) reg.Store(dst, s, print);
  else reg.Drop(dst);
}

// ---- the session's guest copies (LOGOHOOKS review, the main session's decision 2026-12-04) ----
// A side picture is drawn from a copy in guest memory (palette at +0, pixels at +1024): sub_822FDCB8 hands those two addresses to
// sub_82302168, whose texture object KEEPS them (sub_822DAAF0 +100 / +104; it does not copy). A layer object may outlive the binding that
// made its picture (FreeUnworn, a stale print, a clear), so a copy is never freed while the game runs: one per distinct picture (PicHash,
// which names the resolution too), made on first use, shared by every Pic with that hash. Bound: the distinct pictures drawn in a session x
// 66,560 bytes high (1,024 + 65,536) / 17,408 low (1,024 + 16,384). A MISSING picture gets no copy (the hooks draw the blank).
class GuestPool {
 public:
  // The copy of `p`; `make(p)` allocates and fills it the first time (0 = no guest memory: nothing is kept, a later call tries again).
  template <class Make>
  uint32_t Of(const Pic& p, Make&& make) {
    if (p.missing || !p.Valid()) return 0;
    std::lock_guard<std::mutex> lock(m_);
    const auto it = map_.find(p.hash);
    if (it != map_.end()) return it->second;
    const uint32_t a = make(p);
    if (a) map_.emplace(p.hash, a), bytes_ += CopyBytes(p.res);
    return a;
  }
  static constexpr uint32_t CopyBytes(Res r) { return kPaletteBytes + PixelBytes(r); }
  size_t Size() {
    std::lock_guard<std::mutex> lock(m_);
    return map_.size();
  }
  uint64_t Bytes() {
    std::lock_guard<std::mutex> lock(m_);
    return bytes_;
  }

 private:
  std::mutex m_;
  std::unordered_map<uint64_t, uint32_t> map_;  // PicHash -> guest address
  uint64_t bytes_ = 0;
};

// ---- on disk: the index per block and the picture pool ----
// INDEX <root>\superstars\logos\<block content hash, 16 upper-case hex>.lgx, big-endian:
//   "LOGOEXT2" (8), u64 the block's content hash, u8 owner (0 high, 1 low, 0xFF none), u32 count, then per entry (in (res, index) order):
//   u8 res, u32 index, u32 sum, the 56-byte header, u64 the picture's PicHash.
// PICTURE <root>\superstars\logos\pics\<PicHash, 16 upper-case hex>.lgp, big-endian:
//   "LOGOPIC1" (8), u64 PicHash, u8 res, the 1024-byte palette, PixelBytes(res) pixels.
inline constexpr char kMagic[9] = "LOGOEXT2";
inline constexpr char kPicMagic[9] = "LOGOPIC1";
inline constexpr size_t kFileHead = 8 + 8 + 1 + 4, kEntryBytes = 1 + 4 + 4 + kHeaderBytes + 8;
inline constexpr size_t kPicFileHead = 8 + 8 + 1;
inline constexpr size_t PicFileBytes(Res r) { return kPicFileHead + kPaletteBytes + PixelBytes(r); }

inline std::string HashHex(uint64_t h) {
  char b[17];
  std::snprintf(b, sizeof b, "%016llX", static_cast<unsigned long long>(h));
  return b;
}
inline std::filesystem::path SidecarPath(const std::filesystem::path& root, uint64_t hash, const Layout& layout = kSuperstarLayout) {
  if (root.empty()) return {};
  return root / layout.dir / "logos" / (HashHex(hash) + ".lgx");
}
inline std::filesystem::path PicPath(const std::filesystem::path& root, uint64_t pic_hash) {
  if (root.empty()) return {};
  return root / "superstars" / "logos" / "pics" / (HashHex(pic_hash) + ".lgp");
}

inline std::string SerialiseIndex(const Side& s, uint64_t hash) {
  std::string out(kMagic, 8);
  AppendBe64(out, hash);
  out.push_back(char(s.owner < 0 ? 0xFF : s.owner));
  uint8_t w[4];
  PutBe32(w, uint32_t(s.pics.size()));
  out.append(reinterpret_cast<const char*>(w), 4);
  for (const auto& [key, p] : s.pics) {
    out.push_back(char(key.first));
    PutBe32(w, key.second), out.append(reinterpret_cast<const char*>(w), 4);
    PutBe32(w, p->sum), out.append(reinterpret_cast<const char*>(w), 4);
    out.append(reinterpret_cast<const char*>(p->header.data()), kHeaderBytes);
    AppendBe64(out, p->hash);
  }
  return out;
}

// Refuses (false + why) anything this store did not write for that block: another magic, another hash, a damaged length, an unknown
// resolution, an index a layer cannot name, an owner entry the block itself would hold (it would hide the block's), a repeated entry.
// Each picture comes back MISSING (all-0 palette and pixels: LoadSidecar fills it from the pool).
inline bool ParseIndex(const std::string& bytes, uint64_t hash, Side& out, std::string& why, const Layout& layout = kSuperstarLayout) {
  const auto* d = reinterpret_cast<const uint8_t*>(bytes.data());
  const size_t n = bytes.size();
  if (n < kFileHead || std::memcmp(d, kMagic, 8) != 0) return why = "not a logo sidecar", false;
  const uint64_t h = Be64(d + 8);
  if (h != hash) return why = "sidecar of another block (" + HashHex(h) + ")", false;
  const uint8_t ob = d[16];
  if (ob != 0xFF && ob > kLow) return why = "bad owner", false;
  Side s;
  s.owner = ob == 0xFF ? -1 : int(ob);
  const uint32_t count = Be32(d + 17);
  if ((n - kFileHead) / kEntryBytes < count) return why = "truncated", false;
  if (n != kFileHead + size_t(count) * kEntryBytes) return why = "trailing bytes", false;
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* e = d + kFileHead + size_t(i) * kEntryBytes;
    if (e[0] > kLow) return why = "bad resolution", false;
    const Res r = Res(e[0]);
    const uint32_t k = Be32(e + 1);
    if (k > kMaxIndex) return why = "index past what a layer names", false;
    if (Where(layout, s.owner, r, k) == At::Block) return why = "an entry the block holds", false;
    if (s.Get(r, k)) return why = "repeated entry", false;
    auto p = std::make_shared<Pic>();
    p->res = r, p->sum = Be32(e + 5), p->missing = true;
    std::memcpy(p->header.data(), e + 9, kHeaderBytes);
    p->hash = Be64(e + 9 + kHeaderBytes);
    p->palette.assign(kPaletteBytes, 0);
    p->pixels.assign(PixelBytes(r), 0);
    s.pics[{e[0], k}] = std::move(p);
  }
  out = std::move(s);
  return true;
}

inline std::string SerialisePic(const Pic& p) {
  std::string out(kPicMagic, 8);
  AppendBe64(out, p.hash);
  out.push_back(char(p.res));
  out.append(reinterpret_cast<const char*>(p.palette.data()), p.palette.size());
  out.append(reinterpret_cast<const char*>(p.pixels.data()), p.pixels.size());
  return out;
}
// Fills `p` (res and hash from the index) from a pool file's bytes; false + why when they are not exactly that picture (the hash is
// recomputed over the palette and pixels, so a damaged body is refused too).
inline bool ParsePic(const std::string& bytes, Pic& p, std::string& why) {
  const auto* d = reinterpret_cast<const uint8_t*>(bytes.data());
  if (bytes.size() != PicFileBytes(p.res) || std::memcmp(d, kPicMagic, 8) != 0 || d[16] != uint8_t(p.res)) return why = "not that picture", false;
  if (Be64(d + 8) != p.hash || PicHash(p.res, d + kPicFileHead, d + kPicFileHead + kPaletteBytes) != p.hash) return why = "damaged picture", false;
  p.palette.assign(d + kPicFileHead, d + kPicFileHead + kPaletteBytes);
  p.pixels.assign(d + kPicFileHead + kPaletteBytes, d + bytes.size());
  p.missing = false;
  return true;
}

// The side saved for a block whose content hash is `hash`. False when there is none (no index, or an index refused: why). True with a
// non-empty `why` when the index was read but some pictures were not in the pool: those entries stay, MISSING (they draw the blank).
inline bool LoadSidecar(const std::filesystem::path& root, uint64_t hash, Side& out, std::string& why,
                        const Layout& layout = kSuperstarLayout) {
  why.clear();
  const std::filesystem::path path = SidecarPath(root, hash, layout);
  std::error_code ec;
  if (path.empty() || !std::filesystem::exists(path, ec)) return why = "no sidecar", false;
  std::string bytes;
  if (!seat_card::detail::ReadAll(path, bytes)) return why = "cannot read " + seat_card::detail::U8(path), false;
  Side s;
  if (!ParseIndex(bytes, hash, s, why, layout)) return false;
  size_t missing = 0;
  std::string first;
  for (auto& kv : s.pics) {
    Pic& p = *kv.second;
    const std::filesystem::path pic = PicPath(root, p.hash);
    std::string pb, pwhy;
    if (!std::filesystem::exists(pic, ec)) pwhy = "no file";
    else if (!seat_card::detail::ReadAll(pic, pb)) pwhy = "cannot read";
    else ParsePic(pb, p, pwhy);
    if (p.missing && missing++ == 0) first = HashHex(p.hash) + ".lgp: " + pwhy;
  }
  if (missing) why = std::to_string(missing) + " picture(s) not in the pool (first " + first + "): they draw the blank";
  out = std::move(s);
  return true;
}
// Writes the side of a block whose content hash is `hash`: each picture the pool lacks (written once: a file of the right size is never
// rewritten; a MISSING picture writes nothing), then the index. An empty side writes nothing: a block within the console's limits has no file.
inline bool SaveSidecar(const std::filesystem::path& root, uint64_t hash, const Side& s, std::string& why,
                        const Layout& layout = kSuperstarLayout) {
  if (s.Empty()) return true;
  const std::filesystem::path path = SidecarPath(root, hash, layout);
  if (path.empty()) return why = "no save folder", false;
  std::error_code ec;
  std::filesystem::create_directories(PicPath(root, 0).parent_path(), ec);
  std::filesystem::create_directories(path.parent_path(), ec);  // a layout's index folder may lie outside the pool's
  std::string err;
  for (const auto& kv : s.pics) {
    const Pic& p = *kv.second;
    if (p.missing || !p.Valid()) continue;
    const std::filesystem::path pic = PicPath(root, p.hash);
    std::error_code fe;
    if (std::filesystem::file_size(pic, fe) == PicFileBytes(p.res) && !fe) continue;
    if (!seat_card::detail::WriteAtomic(pic, SerialisePic(p), &err)) return why = err, false;
  }
  if (!seat_card::detail::WriteAtomic(path, SerialiseIndex(s, hash), &err)) return why = err, false;
  return true;
}

}  // namespace wwe2k14::logo_store_ext
