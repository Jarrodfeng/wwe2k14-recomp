// wwe2k14 - S113 LOGOSLOTS-B (docs\research\s113\LOGOSLOTS_B.md): the Create-a-Logo Paint Tool and its slot grid at the run's slot count
// (src\logo_slots.h Count(): 20 or 100). With Count() == 20 every hook below runs the game's own function and nothing else (the mid-asm
// hooks return at once), so the switch's default is the game byte for byte. With 100 (the rules and offsets: src\logo_slots_paint_core.h):
//   the blob holder   sub_833D1228 (its build; one caller, sub_833B0650, inside its heap scope): the block is swapped for one of
//                     HolderBytes(N), built as the game builds it; sub_833D0BB0 (the working slot) and sub_833D0C10 (a dirty word) take
//                     the N-slot layout; the three "every slot" dirty loops reach slots 20..N-1 (sub_833AFA08, sub_833AFC90, and
//                     sub_833B08D8 state 25 through the mid-asm hook wwe2k14_logo_dirty_rest).
//   the thumbnails    the save object's 20 words at +112: slots 20..N-1 in a side table, made by sub_833B02D8's loop body (after the
//                     original) and, for one slot, by sub_833B01C0 (state 35: the target slot of a copy, sub_833CF680 -> sub_833AF5D0),
//                     read by sub_833AF560 / sub_833AF478 / sub_833B08D8 state 38 (mid-asm wwe2k14_logo_thumbs_busy), freed by
//                     sub_833B0420 (the save object's end), cleared by sub_833AFA08 (its start).
//   the grid          sub_833CF878 (its ctor; one caller, sub_833AF170, inside its heap scope): the 392-byte object is swapped for one
//                     of GridBytes(N) so its changed-slot table at +312 holds N; the page count is Pages(N) (sub_833A30E8 after the
//                     ctor); sub_833CF7A8 (the changed-slot report) walks N; sub_833D08A0 (the page step at a column edge) steps
//                     round Pages(N) pages, not mod 2.
//   the paint page    its two 20-word highlight tables (+15924, +16004): slots 20..N-1 in side tables, written by sub_833A3108 /
//                     sub_833A3118, cleared by its ctor sub_833A6BE0, read by the grid draw sub_833A7360 (mid-asm wwe2k14_logo_marks_a
//                     / _b skip the game's load for such a slot). The page indicator needs nothing: nodes 105 / 107 show page + 1 and
//                     the page count straight from the paint page (sub_833A7360 +0xA4, +0xC4).
// The mid-asm hooks are config\logo_slots_hooks.toml. Every allocation goes through the allocators' public symbols (a full heap is served
// by the overflow heaps, S113 CPUGROW). A failed allocation is the game's own failed-allocation answer (0), never the 20-slot block.
#pragma once

#include <cstdint>
#include <cstring>
#include <mutex>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include "feed_seen.h"   // the location param of the guest-read helpers below (empty outside coverage)
#include "guest_call.h"  // scene_director::Caller: guest calls with every register saved and restored
#include "logo_slots.h"
#include "logo_slots_paint_core.h"

static_assert(wwe2k14::logo_slots::paint::kConsole == wwe2k14::logo_slots::kConsoleSlots, "one console count");
static_assert(wwe2k14::logo_slots::paint::kMax == wwe2k14::logo_slots::kMaxSlots, "one largest count");
static_assert(wwe2k14::logo_slots::paint::kSlot == wwe2k14::logo_slots::kSlotBytes, "one slot size");
static_assert(wwe2k14::logo_slots::paint::HolderWorking(100) == wwe2k14::logo_slots::BlobBytes(100), "the working slot follows the blob");

// The game's functions hooked here (the originals).
REX_EXTERN(__imp__sub_833D1228);  // the holder's build (r3 the block) -> r3 the block
REX_EXTERN(__imp__sub_833D0BB0);  // the working slot's address (r3 holder, r4 index 0)
REX_EXTERN(__imp__sub_833D0C10);  // dirty word r4 of holder r3 = r5
REX_EXTERN(__imp__sub_833AFA08);  // the save object's start: dirty words 0, the thumbnail words 0, the working copy cleared
REX_EXTERN(__imp__sub_833AFC90);  // the fresh-file path: ... then every dirty word 1
REX_EXTERN(__imp__sub_833AF478);  // 1 when every thumbnail is null or ready (+24 != 0)
REX_EXTERN(__imp__sub_833AF560);  // thumbnail word r4 of save object r3
REX_EXTERN(__imp__sub_833B02D8);  // the thumbnails' build (one per slot)
REX_EXTERN(__imp__sub_833B01C0);  // one slot's thumbnail rebuilt (r4 the slot, -1 = the selected slot +329000)
REX_EXTERN(__imp__sub_833B0420);  // the save object's end (frees the holder and the thumbnails)
REX_EXTERN(__imp__sub_833CF878);  // the grid's ctor (r3 the 392-byte block)
REX_EXTERN(__imp__sub_833CF7A8);  // the grid's changed-slot report
REX_EXTERN(__imp__sub_833D08A0);  // the grid's page step at a column edge
REX_EXTERN(__imp__sub_833A3108);  // paint page highlight A: [r3 + 15924 + 4 r4] = r5
REX_EXTERN(__imp__sub_833A3118);  // paint page highlight B: [r3 + 16004 + 4 r4] = r5
REX_EXTERN(__imp__sub_833A6BE0);  // the paint page's ctor
// Called.
REX_EXTERN(__imp__sub_822DF628);  // inits 20 slot records from r3 (the original only: 20 at a time whatever a later hook does)
REX_EXTERN(sub_833D0978);         // the new-blob init (LOGOSLOTS family A sizes it by Count())
REX_EXTERN(sub_82C2E1E0);         // the current heap counts bytes (else 16-byte units)
REX_EXTERN(sub_82C2DCD8);         // bytes allocator (r3 bytes, r4 tag, r5 0)
REX_EXTERN(sub_82C2F5A8);         // units allocator (r3 units, r4 tag, r5 0)
REX_EXTERN(sub_82C2EA58);         // CYMem free (r3 block, r4 tag)
REX_EXTERN(sub_82250050);         // allocate r3 bytes in the current heap, tag 1 (sub_833B01C0's allocator)
REX_EXTERN(sub_82B6DAE0);         // the thumbnails' heap id (r3 = [0x839BFC8C])
REX_EXTERN(sub_82C2D8C0);         // the current thread's heap id
REX_EXTERN(sub_82C2DE28);         // make heap r3 current
REX_EXTERN(sub_822FEEF8);         // a thumbnail's release (before its free)
REX_EXTERN(sub_822FF270);         // a thumbnail's ctor (r3 block, r4 w, r5 h, r6 1)
REX_EXTERN(sub_822FF180);         // a thumbnail's picture (r3 thumbnail, r4 slot + 72, r5 0)
REX_EXTERN(sub_82B65928);         // the changed-slot test of one slot (r3 the slot)
REX_EXTERN(sub_833AFE20);         // the save step (r3 save object, r4 4, r5 1, r6 any changed)
REX_EXTERN(sub_833A30E8);         // the paint page's page count = r4
REX_EXTERN(sub_833A30F0);         // the paint page's page = r4
REX_EXTERN(sub_833A30F8);         // the paint page's cursor slot = r4

namespace wwe2k14::logo_slots::paint {

inline constexpr uint32_t kTag = 1;                // every block here is allocated / freed with tag 1, as the game's
inline constexpr uint32_t kSuiteGlobal = 0x839BFC8C;  // the creation suite's object (sub_833B02D8 +0x28)
inline constexpr uint32_t kSaveSelected = 329000;     // the selected slot (sub_833B01C0 reads it for r4 == -1)

inline uint32_t Ld(uint8_t* base, uint32_t at WWE_FEED_LOC_PARAM) {
  WWE_FEED_NOTE(at, 4);
  const uint8_t* q = rex::memory::GuestPtr(base, at);
  return (uint32_t(q[0]) << 24) | (uint32_t(q[1]) << 16) | (uint32_t(q[2]) << 8) | uint32_t(q[3]);
}
inline void St(uint8_t* base, uint32_t at, uint32_t v) {
  uint8_t* q = rex::memory::GuestPtr(base, at);
  q[0] = uint8_t(v >> 24), q[1] = uint8_t(v >> 16), q[2] = uint8_t(v >> 8), q[3] = uint8_t(v);
}
// The mid-asm hooks get registers only: guest memory through the kernel's translation.
inline uint8_t* Mem(uint32_t at) { return REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(at); }
inline uint32_t LdM(uint32_t at WWE_FEED_LOC_PARAM) {
  WWE_FEED_NOTE(at, 4);
  const uint8_t* q = Mem(at);
  return (uint32_t(q[0]) << 24) | (uint32_t(q[1]) << 16) | (uint32_t(q[2]) << 8) | uint32_t(q[3]);
}
inline void StM(uint32_t at, uint32_t v) {
  uint8_t* q = Mem(at);
  q[0] = uint8_t(v >> 24), q[1] = uint8_t(v >> 16), q[2] = uint8_t(v >> 8), q[3] = uint8_t(v);
}

inline uint32_t N() { return wwe2k14::logo_slots::Count(); }

// The side tables (slots 20..N-1): thumbnails by save object, highlights A / B by paint page. Game thread only; the lock is for safety.
struct Sides {
  std::mutex m;
  SideTable thumbs, marks_a, marks_b;
};
inline Sides& S() {
  static Sides s;
  return s;
}
inline uint32_t SideGet(SideTable& t, uint32_t owner, uint32_t slot) {
  std::lock_guard<std::mutex> l(S().m);
  return t.Get(owner, slot);
}
inline void SideSet(SideTable& t, uint32_t owner, uint32_t slot, uint32_t v) {
  std::lock_guard<std::mutex> l(S().m);
  t.Set(owner, slot, v);
}
inline void SideReset(SideTable& t, uint32_t owner) {
  std::lock_guard<std::mutex> l(S().m);
  t.Reset(owner);
}

// A block in the CURRENT heap (the caller's heap scope is open), the way the game's own allocations here choose the allocator.
inline uint32_t AllocHere(scene_director::Caller& call, uint32_t bytes) {
  return call(sub_82C2E1E0, {}) != 0u ? call(sub_82C2DCD8, {bytes, kTag, 0u}) : call(sub_82C2F5A8, {Units(bytes), kTag, 0u});
}

// Dirty words from..n-1 of the holder = v (the "every slot" loops stop at 20).
inline void DirtyRest(uint8_t* base, uint32_t holder, uint32_t n, uint32_t v) {
  if (holder == 0u) return;
  for (uint32_t i = kConsole; i < n; ++i) St(base, holder + HolderDirty(n) + 4u * i, v);
}

// sub_833D1228 at N slots: the small block freed, one of HolderBytes(N) built the game's way. r3 = the new block (0 when none). The
// small block is freed first, so the heap never holds both (6.9 MB + 33 MB at 100).
inline void BuildHolder(PPCContext& ctx, uint8_t* base, uint32_t n) {
  const uint32_t given = ctx.r3.u32;  // ('small' is a Windows header macro)
  scene_director::Caller call(ctx, base);
  if (given != 0u) call(sub_82C2EA58, {given, kTag});
  const uint32_t big = AllocHere(call, HolderBytes(n));
  if (big == 0u) {
    REXLOG_ERROR("[wwe2k14][logo_slots] the Paint Tool's {}-slot logo buffer ({} bytes) could not be allocated", n, HolderBytes(n));
    ctx.r3.u64 = 0;
    return;
  }
  for (uint32_t k = 0; k < n; k += kConsole) call(__imp__sub_822DF628, {big + k * kSlot});
  const uint32_t work = big + HolderWorking(n);
  St(base, work + kWorkWidth, 0u);
  St(base, work + kWorkHeight, 0u);
  uint8_t* tga = rex::memory::GuestPtr(base, work + kWorkTga);
  std::memset(tga, 0, kTgaBytes);
  tga[kTgaTypeAt] = kTgaType;
  tga[kTgaBitsAt] = kTgaBits;
  call(sub_833D0978, {big});
  std::memset(rex::memory::GuestPtr(base, big + HolderDirty(n)), 0, 4u * n);
  REXLOG_INFO("[wwe2k14][logo_slots] Paint Tool logo buffer: {} slots, {} bytes", n, HolderBytes(n));
  ctx.r3.u64 = big;
}

// The loop body of sub_833B02D8 (one_call false) / the body of sub_833B01C0 (one_call true) for a side slot s: the slot's old side
// thumbnail released and freed, a new one made from the slot's picture in the suite's heap, state 37. The two differ only in the
// allocator (sub_833B02D8 inline, sub_833B01C0 through sub_82250050: the same choice of allocator).
inline void MakeThumb(scene_director::Caller& call, uint8_t* base, uint32_t self, uint32_t holder, uint32_t s, bool one_call) {
  const uint32_t slot = holder + kHeader + s * kSlot;  // sub_833D0CD0
  const bool used = Ld(base, slot) != 0u;
  const uint32_t w = used ? Ld(base, slot + 64) : kThumbDefault, h = used ? Ld(base, slot + 68) : kThumbDefault;
  if (w == 0u || h == 0u) return;
  const uint32_t old = SideGet(S().thumbs, self, s);
  if (old != 0u) {
    call(sub_822FEEF8, {old});
    call(sub_82C2EA58, {old, kTag});
    SideSet(S().thumbs, self, s, 0u);
  }
  const uint32_t heap = call(sub_82B6DAE0, {Ld(base, kSuiteGlobal)});
  const uint32_t previous = call(sub_82C2D8C0, {heap});
  call(sub_82C2DE28, {heap});
  uint32_t t = one_call ? call(sub_82250050, {kThumbBytes}) : AllocHere(call, kThumbBytes);
  if (t != 0u) t = call(sub_822FF270, {t, w, h, 1u});
  SideSet(S().thumbs, self, s, t);
  call(sub_822FF180, {t, slot + 72u, 0u});
  St(base, self + kSaveState, 37u);
  call(sub_82C2DE28, {previous});
}

// sub_833B02D8's loop body for slots 20..N-1 (after the original made 0..19): each slot's thumbnail made again from its picture.
inline void BuildThumbs(PPCContext& ctx, uint8_t* base, uint32_t self, uint32_t n) {
  const uint32_t holder = Ld(base, self + kSaveHolder);
  if (holder == 0u) return;
  scene_director::Caller call(ctx, base);
  for (uint32_t s = kConsole; s < n; ++s) MakeThumb(call, base, self, holder, s, false);
}

// sub_833B01C0 for a side slot s (the slot already resolved from r4 / the selected slot): its body in the side table.
inline void BuildOneThumb(PPCContext& ctx, uint8_t* base, uint32_t self, uint32_t s) {
  const uint32_t holder = Ld(base, self + kSaveHolder);
  if (holder == 0u) return;
  scene_director::Caller call(ctx, base);
  MakeThumb(call, base, self, holder, s, true);
}

// sub_833B0420 at N slots, before the original: the side thumbnails released and freed the way it frees its own 20.
inline void FreeThumbs(PPCContext& ctx, uint8_t* base, uint32_t self) {
  SideTable::Row row;
  {
    std::lock_guard<std::mutex> l(S().m);
    row = S().thumbs.Take(self);
  }
  scene_director::Caller call(ctx, base);
  for (const uint32_t t : row) {
    if (t == 0u) continue;
    call(sub_822FEEF8, {t});
    call(sub_82C2EA58, {t, kTag});
  }
}

// sub_833CF878 at N slots: the 392-byte block freed, the ctor run on one of GridBytes(N); its table's slots 20..N-1 cleared; the page
// count Pages(N). r3 = the new grid (0 when none).
inline void BuildGrid(PPCContext& ctx, uint8_t* base, uint32_t n) {
  const uint32_t given = ctx.r3.u32;  // ('small' is a Windows header macro)
  scene_director::Caller call(ctx, base);
  if (given != 0u) call(sub_82C2EA58, {given, kTag});
  const uint32_t big = AllocHere(call, GridBytes(n));
  if (big == 0u) {
    REXLOG_ERROR("[wwe2k14][logo_slots] the logo grid ({} bytes) could not be allocated", GridBytes(n));
    ctx.r3.u64 = 0;
    return;
  }
  call(__imp__sub_833CF878, {big});
  for (uint32_t i = kConsole; i < n; ++i) St(base, big + kGridMarks + 4u * i, 0u);
  call(sub_833A30E8, {Ld(base, big + kGridPage), wwe2k14::logo_slots::Pages(n)});
  ctx.r3.u64 = big;
}

// sub_833CF7A8 at N slots (its whole body, over N): any changed slot whose test answers -> the save step's flag; the step word + 1.
inline void ReportChanged(PPCContext& ctx, uint8_t* base, uint32_t n) {
  const uint32_t self = ctx.r3.u32;
  scene_director::Caller call(ctx, base);
  uint32_t any = 0;
  for (uint32_t i = 0; i < n; ++i)
    if (Ld(base, self + kGridMarks + 4u * i) != 0u && call(sub_82B65928, {i}) != 0u) any = 1;
  const uint32_t r = call(sub_833AFE20, {Ld(base, self + kGridSave), 4u, 1u, any});
  St(base, self + kGridStep, Ld(base, self + kGridStep) + 1u);
  ctx.r3.u64 = r;
}

// sub_833D08A0 at N slots, around the original: at a column edge the page is stepped round the paint page's page count (the game: mod 2),
// and the paint page's page and cursor slot are set again from it (the original set them from its own page).
inline void StepGridPage(PPCContext& ctx, uint8_t* base) {
  const uint32_t self = ctx.r3.u32;
  const int dir = EdgeDir(int32_t(Ld(base, self + kStepPrevCol)), int32_t(Ld(base, self + kStepCol)), int32_t(Ld(base, self + kStepCols)));
  const int32_t before = int32_t(Ld(base, self + kStepPage));
  __imp__sub_833D08A0(ctx, base);
  if (dir == 0) return;
  const uint32_t page_obj = Ld(base, self + kStepPageObj);
  const int32_t page = StepPage(before, dir, int32_t(Ld(base, page_obj + kPagePages)));
  if (uint32_t(page) == Ld(base, self + kStepPage)) return;
  St(base, self + kStepPage, uint32_t(page));
  scene_director::Caller call(ctx, base);
  call(sub_833A30F0, {page_obj, uint32_t(page)});
  const uint32_t cursor = (uint32_t(page) * Ld(base, self + kStepRows) + Ld(base, self + kStepRow)) * Ld(base, self + kStepCols) +
                          Ld(base, self + kStepCol);
  call(sub_833A30F8, {page_obj, cursor});
}

}  // namespace wwe2k14::logo_slots::paint

// ---- the blob holder ----
// SKIP-ORIGINAL: with Count() > 20 BuildHolder builds a block of HolderBytes(N) the game's way (the 20-slot block is freed unbuilt); Count() == 20 runs the original
REX_HOOK_RAW(sub_833D1228) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return __imp__sub_833D1228(ctx, base);
  lp::BuildHolder(ctx, base, n);
}
// SKIP-ORIGINAL: with Count() > 20 the working slot's address is computed for the N-slot holder (HolderWorking); Count() == 20 runs the original
REX_HOOK_RAW(sub_833D0BB0) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return __imp__sub_833D0BB0(ctx, base);
  ctx.r3.u64 = uint32_t(ctx.r3.u32 + ctx.r4.u32 * lp::kSlot + lp::HolderWorking(n));
}
// SKIP-ORIGINAL: with Count() > 20 the dirty word is stored in the N-slot holder (HolderDirty); Count() == 20 runs the original
REX_HOOK_RAW(sub_833D0C10) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return __imp__sub_833D0C10(ctx, base);
  lp::St(base, ctx.r3.u32 + lp::HolderDirty(n) + 4u * ctx.r4.u32, ctx.r5.u32);  // r3 stays the holder (the original returns it)
}
REX_HOOK_RAW(sub_833AFA08) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t self = ctx.r3.u32, n = lp::N();
  __imp__sub_833AFA08(ctx, base);
  if (n == lp::kConsole) return;
  lp::DirtyRest(base, lp::Ld(base, self + lp::kSaveHolder), n, 0u);
  lp::SideReset(lp::S().thumbs, self);
}
REX_HOOK_RAW(sub_833AFC90) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t self = ctx.r3.u32, n = lp::N();
  __imp__sub_833AFC90(ctx, base);
  if (n == lp::kConsole) return;
  lp::DirtyRest(base, lp::Ld(base, self + lp::kSaveHolder), n, 1u);
}

// ---- the thumbnails ----
REX_HOOK_RAW(sub_833AF478) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t self = ctx.r3.u32, n = lp::N();
  __imp__sub_833AF478(ctx, base);
  if (n == lp::kConsole || ctx.r3.u32 == 0u) return;
  for (uint32_t s = lp::kConsole; s < n; ++s) {
    const uint32_t t = lp::SideGet(lp::S().thumbs, self, s);
    if (t != 0u && lp::Ld(base, t + lp::kThumbReady) == 0u) {
      ctx.r3.u64 = 0;
      return;
    }
  }
}
// SKIP-ORIGINAL: with Count() > 20 a slot of 20 or more is answered from the side table; every other call runs the original
REX_HOOK_RAW(sub_833AF560) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole || !lp::InSide(ctx.r4.u32, n)) return __imp__sub_833AF560(ctx, base);
  ctx.r3.u64 = lp::SideGet(lp::S().thumbs, ctx.r3.u32, ctx.r4.u32);
}
REX_HOOK_RAW(sub_833B02D8) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t self = ctx.r3.u32, n = lp::N();
  __imp__sub_833B02D8(ctx, base);
  if (n == lp::kConsole) return;
  lp::BuildThumbs(ctx, base, self, n);
}
REX_HOOK_RAW(sub_833B0420) {
  namespace lp = wwe2k14::logo_slots::paint;
  if (lp::N() != lp::kConsole) lp::FreeThumbs(ctx, base, ctx.r3.u32);
  __imp__sub_833B0420(ctx, base);
}
// SKIP-ORIGINAL: with Count() > 20 a slot of 20 or more (r4, or the selected slot +329000 for r4 == -1, as the original resolves it) gets its body in the side table (MakeThumb); every other call runs the original
REX_HOOK_RAW(sub_833B01C0) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t self = ctx.r3.u32, n = lp::N();
  if (n == lp::kConsole) return __imp__sub_833B01C0(ctx, base);
  const uint32_t s = ctx.r4.s32 == -1 ? lp::Ld(base, self + lp::kSaveSelected) : ctx.r4.u32;
  if (!lp::InSide(s, n)) return __imp__sub_833B01C0(ctx, base);
  lp::BuildOneThumb(ctx, base, self, s);
}

// ---- the grid ----
// SKIP-ORIGINAL: with Count() > 20 BuildGrid runs the original ctor on a block of GridBytes(N) (the 392-byte block is freed unbuilt); Count() == 20 runs it on the game's block
REX_HOOK_RAW(sub_833CF878) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return __imp__sub_833CF878(ctx, base);
  lp::BuildGrid(ctx, base, n);
}
// SKIP-ORIGINAL: with Count() > 20 ReportChanged is the whole body over N slots; Count() == 20 runs the original
REX_HOOK_RAW(sub_833CF7A8) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return __imp__sub_833CF7A8(ctx, base);
  lp::ReportChanged(ctx, base, n);
}
// SKIP-ORIGINAL: with Count() > 20 StepGridPage runs the original and then steps the page round Pages(N); Count() == 20 runs the original
REX_HOOK_RAW(sub_833D08A0) {
  namespace lp = wwe2k14::logo_slots::paint;
  if (lp::N() == lp::kConsole) return __imp__sub_833D08A0(ctx, base);
  lp::StepGridPage(ctx, base);
}

// ---- the paint page's highlight tables ----
// SKIP-ORIGINAL: with Count() > 20 a slot of 20 or more is stored in the side table; every other call runs the original
REX_HOOK_RAW(sub_833A3108) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole || !lp::InSide(ctx.r4.u32, n)) return __imp__sub_833A3108(ctx, base);
  lp::SideSet(lp::S().marks_a, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);  // r3 stays the page
}
// SKIP-ORIGINAL: with Count() > 20 a slot of 20 or more is stored in the side table; every other call runs the original
REX_HOOK_RAW(sub_833A3118) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole || !lp::InSide(ctx.r4.u32, n)) return __imp__sub_833A3118(ctx, base);
  lp::SideSet(lp::S().marks_b, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}
REX_HOOK_RAW(sub_833A6BE0) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t self = ctx.r3.u32;
  __imp__sub_833A6BE0(ctx, base);
  if (lp::N() == lp::kConsole) return;
  lp::SideReset(lp::S().marks_a, self);
  lp::SideReset(lp::S().marks_b, self);
}

// ---- mid-asm hooks (config\logo_slots_hooks.toml) ----
// sub_833A7360 at 0x833A74DC (`lwzx r11,r5,r31`: highlight A of slot r29 of paint page r31): a slot past 20 is read from the side table
// and the load is skipped (true -> 0x833A74E0).
bool wwe2k14_logo_marks_a(PPCRegister& r11, PPCRegister& r29, PPCRegister& r31) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole || !lp::InSide(r29.u32, n)) return false;
  r11.u64 = lp::SideGet(lp::S().marks_a, r31.u32, r29.u32);
  return true;
}
// sub_833A7360 at 0x833A76EC (`lwzx r6,r7,r31`: highlight B of slot r29): as above (true -> 0x833A76F0).
bool wwe2k14_logo_marks_b(PPCRegister& r6, PPCRegister& r29, PPCRegister& r31) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole || !lp::InSide(r29.u32, n)) return false;
  r6.u64 = lp::SideGet(lp::S().marks_b, r31.u32, r29.u32);
  return true;
}
// sub_833B08D8 (r31 = the save object) at 0x833B1058, right after state 25's loop cleared dirty words 0..19: 20..N-1 too.
void wwe2k14_logo_dirty_rest(PPCRegister& r31) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return;
  const uint32_t holder = lp::LdM(r31.u32 + lp::kSaveHolder);
  if (holder == 0u) return;
  for (uint32_t i = lp::kConsole; i < n; ++i) lp::StM(holder + lp::HolderDirty(n) + 4u * i, 0u);
}
// sub_833B08D8 at 0x833B1848: state 38 found thumbnails 0..19 loaded and is about to leave the state; while a side thumbnail is still
// loading (+20 non-zero, the test sub_82B2A2C0 the loop makes) it waits instead (true -> 0x833B1C24, the state's own wait exit).
bool wwe2k14_logo_thumbs_busy(PPCRegister& r31) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return false;
  for (uint32_t s = lp::kConsole; s < n; ++s) {
    const uint32_t t = lp::SideGet(lp::S().thumbs, r31.u32, s);
    if (t != 0u && lp::LdM(t + lp::kThumbBusy) != 0u) return true;
  }
  return false;
}
