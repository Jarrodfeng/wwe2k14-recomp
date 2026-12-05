// wwe2k14 - S112 ARENALOGO (docs\research\s112\ARENALOGO.md; Jarrod 2026-12-05: "ensure the limit removal covers anywhere you can use
// custom logos"): Create an Arena's Paint Tool logos past the game's 2 High Resolution / 8 Low Resolution pictures per arena, High and Low
// mixed, no warning boxes. The pure half (the store, the tag, the side index, the record the put numbers) is src\arena_logo_ext_core.h; the
// side pictures live in ONE index for every arena (logo_store_ext_core.h's index file with the arena Layout: <user data root>\arenas\logos\
// 4152454E414C4F47.lgx, pictures in the shared pool), so a tag names one picture for every arena, copy and save.
//
// An arena within the console's limits takes none of this: the game's find answers it, every hook below runs the game's own function, and
// its work blob (store and records) is the console's, byte for byte. The hooks (each named by what the game does there):
//   sub_822A4908  the arena page's logo find (state 7): after the game's, a pick it refuses (store full, or the other resolution's) becomes
//                 a side entry: the page byte +294 gets a sentinel, the entry waits for state 11 (g_pending). Its four "all will be
//                 deleted" boxes (53082 / 53083 / 53334 / 53335) follow only a refusal, so they no longer come.
//   sub_833705F0, sub_83370660  the first-logo notices 53080 / 53081 ("only 2 / 8 ... other sizes cannot be used"): not posted.
//   sub_83370388  state 8, which waits on that notice's YES (-> 11) / NO (-> 5): state 11 at once (its one caller is state 8, which only
//                 those two notices enter).
//   sub_822A3450  the paint record write (state 11, r7 = r21): for a side put the record's u16 +2 takes the entry's tag, not r21.
//   sub_822AF910  the used words + the record's number + the editor's picture (sub_822A1450): for a side put no used word is set (r6 = 0),
//                 and the one record it numbered with r21's low byte (its own walk: part id + layer) takes the tag.
//   sub_822A1458  the store put: a side put's picture goes into the index (the game's would write past the store), and the index file is
//                 written then, so any save of the arena finds every tag it names.
//   sub_822AFAF8  a kind-26 record's picture from the store (the editor's load, the match): a tagged record takes its side picture through
//                 the same picture step (sub_822AF7C8) the game's own path uses.
#pragma once

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <mutex>
#include <string>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/xmemory.h>

#include "arena_logo_ext_core.h"

REX_EXTERN(__imp__sub_822A4908);  // the arena page's logo find (r3 paint manager, r4 out byte, r5 the logo object)
REX_EXTERN(__imp__sub_833705F0);  // posts 53080 (r3 the arena page)
REX_EXTERN(__imp__sub_83370660);  // posts 53081
REX_EXTERN(__imp__sub_83370388);  // state 8: the notice's answer
REX_EXTERN(__imp__sub_822A3450);  // a paint record's write (r4 id, r5 category, r6 kind, r7 picture number, r8 1 = make it current)
REX_EXTERN(__imp__sub_822AF910);  // used words, record number, picture (r3 paint data, r4 logo, r5 number, r6 1 = put)
REX_EXTERN(__imp__sub_822A1458);  // the store put (r3 manager, r4 logo, r5 number, r6 / r7 descriptor bytes, r8 0 = the store)
REX_EXTERN(__imp__sub_822AFAF8);  // a kind-26 record's picture (r3 paint data, r4 record, r5 work holder)
REX_EXTERN(sub_822AF7C8);         // the picture step (r3 paint data, r4 record, r5 palette, r6 pixels, r7 w, r8 h, r9 0, r10 0, [sp+84] 0)
REX_EXTERN(sub_82C2E1E0);         // the current heap counts bytes (else 16-byte units)
REX_EXTERN(sub_82C2DCD8);         // bytes allocator (r3 bytes, r4 tag, r5 0)
REX_EXTERN(sub_82C2F5A8);         // units allocator (r3 units, r4 tag, r5 0)
REX_EXTERN(sub_82C2EA58);         // free (r3 block, r4 tag)

namespace wwe2k14::arena_logo_ext {

// On: Jarrod 2026-12-05, the same option B as Create a Superstar and Create a Championship.
inline constexpr bool kOn = true;
inline bool Enabled() { return kOn; }

// ---- the game's fields (docs\research\s112\ARENALOGO.md) ----
inline constexpr uint32_t kPageState = 828;        // arena page: the logo state machine's state (sub_833768E0)
inline constexpr uint32_t kStateApply = 11;
inline constexpr uint32_t kDataId = 56;            // paint data: the current part id (a word; sub_822A3450 +0x4C, sub_822AF910 +0x60)
inline constexpr uint32_t kDataLayer = 60;         // paint data: the current layer byte (sub_822A3450 +0x44, sub_822AF910 +0x38)
inline constexpr uint32_t kDataRecords = 148;      // paint data: 45 records of 1092 bytes (sub_822AF910: 9 x 5 from +148)
inline constexpr uint32_t kLogoW = 12, kLogoH = 14, kLogoPalette = 20, kLogoPixels = 1044;
inline constexpr uint32_t kStackArg = 84;          // sub_822AF7C8's ninth argument: the caller's sp + 84 (its sp + 260)

inline std::filesystem::path g_root;
inline void Install(const std::filesystem::path& user_data_root) {
  g_root = user_data_root;
  REXLOG_INFO("[arena logos] Create an Arena logos past 2 high / 8 low: {}", Enabled() ? "on" : "off (the console's limits)");
}

inline uint8_t* At(uint8_t* base, uint32_t a) { return rex::memory::GuestPtr(base, a); }
inline uint32_t Ld8(uint8_t* base, uint32_t a) { return *At(base, a); }
inline uint32_t Ld16(uint8_t* base, uint32_t a) {
  const uint8_t* p = At(base, a);
  return uint32_t(p[0]) << 8 | p[1];
}
inline uint32_t Ld32(uint8_t* base, uint32_t a) { return lse::Be32(At(base, a)); }
inline void St8(uint8_t* base, uint32_t a, uint32_t v) { *At(base, a) = uint8_t(v); }
inline void St16(uint8_t* base, uint32_t a, uint32_t v) {
  uint8_t* p = At(base, a);
  p[0] = uint8_t(v >> 8), p[1] = uint8_t(v);
}
inline void St32(uint8_t* base, uint32_t a, uint32_t v) { lse::PutBe32(At(base, a), v); }

// A guest call with r3..r10 set, every register restored after it; -> r3.
inline uint32_t Call(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), std::initializer_list<uint64_t> args) {
  const PPCContext saved = ctx;
  PPCRegister* regs[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
  size_t i = 0;
  for (uint64_t a : args) regs[i++]->u64 = a;
  ctx.lr = 0;
  fn(ctx, base);
  const uint32_t r3 = ctx.r3.u32;
  ctx = saved;
  return r3;
}

// ---- the one index of side pictures (every arena's) ----
struct Index {
  bool loaded = false;
  bool refused = false;  // the file exists but was refused at load: it is never overwritten (its tags stay its own)
  lse::Side side;
};
struct Pending {
  bool on = false;
  Res res = kLow;
  uint32_t k = 0;
};
inline std::mutex g_mu;
inline Index g_index;
inline Pending g_pending;  // the side entry the find chose, until state 11's store put takes it

// The index (g_mu held), read from its file the first time any hook needs it.
inline lse::Side& TheIndex() {
  if (g_index.loaded) return g_index.side;
  g_index.loaded = true;
  if (g_root.empty()) return g_index.side;
  std::string why;
  if (lse::LoadSidecar(g_root, kIndexKey, g_index.side, why, kArenaLayout)) {
    if (!why.empty()) REXLOG_WARN("[arena logos] the logo index: {}", why);  // pictures missing from the pool draw nothing
    REXLOG_INFO("[arena logos] the logo index: {} logos past the arenas' stores", g_index.side.pics.size());
  } else if (why != "no sidecar") {
    g_index.refused = true;
    REXLOG_ERROR("[arena logos] the logo index {} was not used and will not be overwritten: {}",
                 seat_card::detail::U8(lse::SidecarPath(g_root, kIndexKey, kArenaLayout)), why);
  }
  return g_index.side;
}

// Writes the index (g_mu held) after a new side picture: the pool file once, then the index.
inline void WriteIndex() {
  std::string why;
  if (g_root.empty()) why = "no save folder";
  else if (g_index.refused) why = "the file on disk was refused at load (kept as it is)";
  else if (lse::SaveSidecar(g_root, kIndexKey, g_index.side, why, kArenaLayout)) return;
  REXLOG_ERROR("[arena logos] the logo index was not written: {} (this session's new logos past the store draw nothing next time)", why);
}

// ---- the find (state 7) ----
// After the game's find refused the pick: the side entry for its picture (the one the index already has, or a new index), the page byte,
// pending.
inline bool FindSidePut(uint8_t* base, uint32_t out, uint32_t logo) {
  Res r;
  if (!logo || !ResOfEdges(Ld16(base, logo + kLogoW), Ld16(base, logo + kLogoH), r)) return false;
  const uint64_t ph = lse::PicHash(r, At(base, logo + kLogoPalette), At(base, logo + kLogoPixels));
  std::lock_guard<std::mutex> lock(g_mu);
  const int32_t k = SideIndex(TheIndex(), r, ph);
  if (k < 0) return false;
  g_pending = Pending{true, r, uint32_t(k)};
  St8(base, out, PageByte(r));
  return true;
}

// ---- state 11 ----
inline bool PendingTag(uint16_t& tag) {
  std::lock_guard<std::mutex> lock(g_mu);
  if (!g_pending.on) return false;
  tag = Tag(g_pending.res, g_pending.k);
  return true;
}
// The one record sub_822AF910 numbered with r21's low byte (its own walk: the last record of the paint data's part id + layer) takes the tag.
inline void TagNumbered(uint8_t* base, uint32_t data, uint16_t tag) {
  const uint32_t recs = Ld32(base, data + kDataRecords);
  if (!recs) return;
  const int32_t j = NumberedRecord(At(base, recs), Ld32(base, data + kDataId), Ld8(base, data + kDataLayer));
  if (j < 0) return;
  const uint32_t rec = recs + kRecordBytes * uint32_t(j);
  if (TakesTag(At(base, rec))) St16(base, rec + kRecordNumber, tag);
}
// The pending side entry's picture, from the logo object the put was handed; a new picture is written to the index at once.
inline void PutPending(uint8_t* base, uint32_t logo, uint8_t b1, bool b2) {
  std::lock_guard<std::mutex> lock(g_mu);
  if (!g_pending.on) {
    REXLOG_ERROR("[arena logos] a side put with no pending entry: nothing stored");
    return;
  }
  const Pending p = g_pending;
  g_pending.on = false;
  Res r;
  if (!logo || !ResOfEdges(Ld16(base, logo + kLogoW), Ld16(base, logo + kLogoH), r) || r != p.res) {
    REXLOG_ERROR("[arena logos] the side put's logo is not the find's: nothing stored");
    return;
  }
  const auto header = DescHeader(r, p.k, b1, b2);
  lse::PicRef pic = lse::MakePic(r, 0, header.data(), At(base, logo + kLogoPalette), At(base, logo + kLogoPixels));
  lse::Side& index = TheIndex();
  const lse::Pic* have = index.Get(r, p.k);
  if (have && !have->missing) {
    if (have->hash != pic->hash) REXLOG_ERROR("[arena logos] side entry {} holds another picture: kept", p.k);
    return;  // the find answered the index's own entry for this picture
  }
  lse::PutSide(index, -1, r, p.k, std::move(pic));
  WriteIndex();
  REXLOG_INFO("[arena logos] a {} logo as side entry {} ({} in the index)", r == kHigh ? "256x256" : "128x128", p.k, index.pics.size());
}

// ---- a tagged record's picture ----
inline void DrawSide(PPCContext& ctx, uint8_t* base, uint32_t data, uint32_t rec) {
  const uint32_t v = Ld16(base, rec + kRecordNumber);
  const Res r = TagRes(v);
  const uint32_t k = TagIndex(v);
  std::vector<uint8_t> palette, pixels;
  {
    std::lock_guard<std::mutex> lock(g_mu);
    const lse::Pic* p = TheIndex().Get(r, k);
    if (!p || p->missing || !p->Valid()) return;  // no picture: the part draws no logo, as on a console
    palette = p->palette, pixels = p->pixels;
  }
  const uint32_t bytes = lse::kPaletteBytes + lse::PixelBytes(r);
  const uint32_t t = Call(ctx, base, sub_82C2E1E0, {}) != 0 ? Call(ctx, base, sub_82C2DCD8, {bytes, 1, 0})
                                                          : Call(ctx, base, sub_82C2F5A8, {(bytes + 15) / 16, 1, 0});
  if (!t) return;
  std::memcpy(At(base, t), palette.data(), lse::kPaletteBytes);
  std::memcpy(At(base, t + lse::kPaletteBytes), pixels.data(), lse::PixelBytes(r));
  // The picture step copies the palette and the pixels into its own buffers (sub_822AF7C8 +0xB8 the palette into the record, +0xDC..+0xF8
  // a new plane), so the copy is freed after it. Its ninth argument is the caller's sp + 84 (sub_822AFAF8 +0xA8 stores 0 there): a frame
  // of our own below sp.
  const uint32_t sp = ctx.r1.u32, frame = (sp - 128u) & ~15u;
  St32(base, frame, sp);
  St32(base, frame + kStackArg, 0);
  const uint32_t e = lse::Edge(r);
  ctx.r1.u64 = frame;
  Call(ctx, base, sub_822AF7C8, {data, rec, t, t + lse::kPaletteBytes, e, e, 0, 0});
  ctx.r1.u64 = sp;
  Call(ctx, base, sub_82C2EA58, {t, 1});
}

}  // namespace wwe2k14::arena_logo_ext

// WRAP: the game's find; a pick it refuses becomes a side entry (answer 1, the page byte a sentinel) when on.
REX_HOOK_RAW(sub_822A4908) {
  namespace al = wwe2k14::arena_logo_ext;
  const uint32_t out = ctx.r4.u32, logo = ctx.r5.u32;
  __imp__sub_822A4908(ctx, base);
  if (!al::Enabled()) return;
  if (ctx.r3.u32 == 1) {
    std::lock_guard<std::mutex> lock(al::g_mu);
    al::g_pending.on = false;  // a store entry: the game's own put
    return;
  }
  if (al::FindSidePut(base, out, logo)) ctx.r3.u64 = 1;
}
// When on the first-logo notices are not posted (state 7 still moves to 8, which the next hook answers).
REX_HOOK_RAW(sub_833705F0) {
  if (wwe2k14::arena_logo_ext::Enabled()) return;  // SKIP-ORIGINAL: 53080 ("only 2 ... other sizes cannot be used") is not true when on
  __imp__sub_833705F0(ctx, base);
}
REX_HOOK_RAW(sub_83370660) {
  if (wwe2k14::arena_logo_ext::Enabled()) return;  // SKIP-ORIGINAL: 53081 ("only 8 ... other sizes cannot be used") is not true when on
  __imp__sub_83370660(ctx, base);
}
// State 8 waits on those notices' answer; when on it is the YES (state 11, the apply).
REX_HOOK_RAW(sub_83370388) {
  namespace al = wwe2k14::arena_logo_ext;
  if (al::Enabled()) {
    al::St32(base, ctx.r3.u32 + al::kPageState, al::kStateApply);
    return;  // SKIP-ORIGINAL: no notice was posted (the two hooks above), so there is no answer to wait for
  }
  __imp__sub_83370388(ctx, base);
}
// WRAP: a side put's paint record takes the tag as its picture number (kind 26 only; r21 is a sentinel only for a side put).
REX_HOOK_RAW(sub_822A3450) {
  namespace al = wwe2k14::arena_logo_ext;
  uint16_t tag;
  if (al::Enabled() && (ctx.r6.u32 & 0xFF) == al::kKindPaint && (ctx.r7.u32 & 0xFFFF) < 0x100 && al::IsSentinel(ctx.r7.u32) &&
      al::PendingTag(tag))
    ctx.r7.u64 = tag;
  __imp__sub_822A3450(ctx, base);
}
// WRAP: a side put sets no used word (r6 = 0: the game's put branch +0x130 skipped) and the record it numbered takes the tag.
REX_HOOK_RAW(sub_822AF910) {
  namespace al = wwe2k14::arena_logo_ext;
  uint16_t tag;
  if (!al::Enabled() || !al::IsSentinel(ctx.r5.u32) || !al::PendingTag(tag)) return __imp__sub_822AF910(ctx, base);
  const uint32_t data = ctx.r3.u32;
  ctx.r6.u64 = 0;
  __imp__sub_822AF910(ctx, base);
  al::TagNumbered(base, data, tag);
}
// A side put goes into the index; the game's put would write descriptor / palette / pixels for a number past the store's 8.
REX_HOOK_RAW(sub_822A1458) {
  namespace al = wwe2k14::arena_logo_ext;
  if (al::Enabled() && al::IsSentinel(ctx.r5.u32)) {
    al::PutPending(base, ctx.r4.u32, uint8_t(ctx.r6.u32), ctx.r7.u32 == 1);
    return;  // SKIP-ORIGINAL: number r21 is a sentinel (>= 0xE8): the store has 8 entries, the index holds this one
  }
  __imp__sub_822A1458(ctx, base);
}
// A tagged kind-26 record's picture from the index; every other record runs the original (its guard +0x40 skips numbers >= 10).
REX_HOOK_RAW(sub_822AFAF8) {
  namespace al = wwe2k14::arena_logo_ext;
  const uint32_t data = ctx.r3.u32, rec = ctx.r4.u32, holder = ctx.r5.u32;
  if (al::Enabled() && rec && holder && al::Ld8(base, rec + al::kRecordKind) == al::kKindPaint &&
      al::IsTag(al::Ld16(base, rec + al::kRecordNumber))) {
    al::DrawSide(ctx, base, data, rec);
    ctx.r3.u64 = data;
    return;  // SKIP-ORIGINAL: the game's reader skips a number >= 10; the index holds this record's picture
  }
  __imp__sub_822AFAF8(ctx, base);
}
