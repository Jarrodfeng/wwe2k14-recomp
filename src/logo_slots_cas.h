// wwe2k14 - S113 LOGOSLOTS family D (docs\research\s113\LOGOSLOTS_D.md; Jarrod 2026-12-02: "see if you can remove the logo limit
// entirely. If not, 100 slots"): Create a Superstar's logo loader takes logo_slots::Count() slots. With Count() == 20 (the switch's
// default) every hook here runs the game's own function and nothing else: the console behaviour, byte for byte.
//
// With Count() > 20:
// - sub_822DFB20 (the loader's start): the file buffer is BlobBytes(N), cleared, its N slots made as sub_822DF628 makes 20.
// - sub_822DF628 (the buffer's slot init, shared by the 7 logo loaders): N slots. Every caller must then allocate BlobBytes(N) (the other
//   families' allocations; the switch turns to 100 only when they are all in).
// - sub_822DF378 / sub_822DF560 (the loader object's make / free): the game's 20 entries stay in the object; entries 20..N-1 get one side
//   block (logo_slots_cas_core.h SideEntry), made and freed with the object, textures made and freed as the game makes its own.
// - sub_822DF718 (the loader task): states 2 (read N slots), 4 (walk N slots, one entry per used slot) and 5 (wait for the textures over
//   every loaded entry) run here; states 1, 3 and 6 run the game's.
// - the eight getters by loaded index (sub_822DF100 / 130 / 188 / 210 / 228 / 258 / 288 / 2A0): an index of 20 or more is answered from
//   the side block; below 20 the game's own getter runs.
// - sub_833D8CA8 (the Threads crowd-sign logo page): it files each logo by SLOT number in three 20-word tables of its 1224-byte page
//   (+964 / +1044 / +1124) and shows only slots below 20 (sub_833D7A20 +0x2D8, sub_833D7E58 +0xFC: `<u 20`). Here it sees only the
//   loaded logos from slots 1-20 (the loader's count is lowered for the call and put back). A band-aid: that page keeps 20; widening it
//   means moving its three tables and its 2 x 16 cell grid.
#pragma once

#include <cstdint>
#include <cstring>
#include <mutex>
#include <unordered_map>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/xmemory.h>

#include "feed_seen.h"  // the location param of the guest-read helpers below (empty outside coverage)
#include "logo_slots.h"
#include "logo_slots_cas_core.h"

// The game's functions this file replaces (the originals, run whenever the switch is 20 or the case is the game's own).
REX_EXTERN(__imp__sub_822DF378);  // the loader object's constructor
REX_EXTERN(__imp__sub_822DF560);  // its destructor body
REX_EXTERN(__imp__sub_822DF718);  // the loader task (vtable 0x82007308 slot 1)
REX_EXTERN(__imp__sub_822DFB20);  // the start: save manager + file buffer
REX_EXTERN(__imp__sub_822DF628);  // the file buffer's slot init
REX_EXTERN(__imp__sub_822DF100);  // kind word by loaded index
REX_EXTERN(__imp__sub_822DF130);  // texture by loaded index
REX_EXTERN(__imp__sub_822DF188);  // texture size pair by loaded index (r3 out, r4 object, r5 index)
REX_EXTERN(__imp__sub_822DF210);  // TGA copy address by loaded index (no bound check)
REX_EXTERN(__imp__sub_822DF228);  // slot sum by loaded index
REX_EXTERN(__imp__sub_822DF258);  // slot number by loaded index
REX_EXTERN(__imp__sub_822DF288);  // header address by loaded index (no bound check)
REX_EXTERN(__imp__sub_822DF2A0);  // header byte +41 by loaded index
REX_EXTERN(__imp__sub_833D8CA8);  // the Threads crowd-sign logo page's constructor
// The game's functions this file calls (the same ones the replaced code calls).
REX_EXTERN(sub_82C2E1E0);  // which allocator: 1 = bytes (sub_82C2DCD8), 0 = 16-byte units (sub_82C2F5A8); reads only the thread
REX_EXTERN(sub_82C2DCD8);
REX_EXTERN(sub_82C2F5A8);
REX_EXTERN(sub_82C2EA58);  // free (r3 block, r4 1)
REX_EXTERN(sub_82C2D8C0);  // the current heap
REX_EXTERN(sub_82C2DE28);  // set the current heap
REX_EXTERN(sub_8290C4E0);  // the save manager's constructor
REX_EXTERN(sub_8291D408);
REX_EXTERN(sub_8291D610);  // read (manager, 1, buffer, bytes)
REX_EXTERN(sub_822FF1E8);  // texture object init (r3, w, h)
REX_EXTERN(sub_822FEEF8);  // texture object release
REX_EXTERN(sub_822FF180);  // queue a texture build (texture, palette, index plane)
REX_EXTERN(sub_822DF2D0);  // copy a TGA block (dst, src)
REX_EXTERN(sub_82C79000);  // memcpy
REX_EXTERN(sub_827D9FF8);  // creation header init
REX_EXTERN(sub_822FEF50);  // texture size pair (r3 out, r4 texture)
REX_EXTERN(sub_827D8B20);  // signed byte +41
REX_EXTERN(sub_822D2BA8);  // the loader object (the edit context's +440)

namespace wwe2k14::logo_slots_cas {

using GuestFn = void (*)(PPCContext&, uint8_t*);

// Guest memory, big-endian, through the SDK's address mapping (rex::memory::GuestPtr: a physical 4 KB-page address carries a host offset).
inline uint32_t Ld32(uint8_t* base, uint32_t a WWE_FEED_LOC_PARAM) {
  WWE_FEED_NOTE(a, 4);
  const uint8_t* p = rex::memory::GuestPtr(base, a);
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
inline uint16_t Ld16(uint8_t* base, uint32_t a WWE_FEED_LOC_PARAM) {
  WWE_FEED_NOTE(a, 2);
  const uint8_t* p = rex::memory::GuestPtr(base, a);
  return uint16_t(p[0] << 8 | p[1]);
}
inline void St32(uint8_t* base, uint32_t a, uint32_t v) { PutBe32(rex::memory::GuestPtr(base, a), v); }

inline uint32_t Call(PPCContext& ctx, uint8_t* base, GuestFn fn, uint32_t a0 = 0, uint32_t a1 = 0, uint32_t a2 = 0, uint32_t a3 = 0) {
  const PPCContext saved = ctx;
  ctx.r3.u64 = a0, ctx.r4.u64 = a1, ctx.r5.u64 = a2, ctx.r6.u64 = a3;
  ctx.lr = 0;
  fn(ctx, base);
  const uint32_t r = ctx.r3.u32;
  ctx = saved;
  return r;
}
// A virtual call on `object` (its table's word at `slot_offset`), as sub_822DF718 polls the save manager.
inline uint32_t CallVirtual(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t slot_offset) {
  const uint32_t fn = Ld32(base, Ld32(base, object) + slot_offset);
  const PPCContext saved = ctx;
  ctx.r3.u64 = object;
  ctx.lr = 0;
  REX_CALL_INDIRECT_FUNC(fn);
  const uint32_t r = ctx.r3.u32;
  ctx = saved;
  return r;
}
// As the game's code allocates (sub_822DF378, sub_822DFB20): bytes when sub_82C2E1E0 says so, else 16-byte units.
inline uint32_t GameAlloc(PPCContext& ctx, uint8_t* base, uint32_t bytes) {
  return Call(ctx, base, sub_82C2E1E0) ? Call(ctx, base, sub_82C2DCD8, bytes, 1, 0) : Call(ctx, base, sub_82C2F5A8, (bytes + 15) >> 4, 1, 0);
}

inline bool Wide() { return logo_slots::Count() > kInObject; }
static_assert(kSlotBytes == logo_slots::kSlotBytes, "one slot stride");

inline std::mutex g_mutex;
inline std::unordered_map<uint32_t, uint32_t> g_side;  // loader object -> its side block (entries 20..Count()-1)
inline uint32_t SideOf(uint32_t obj) {
  std::lock_guard<std::mutex> lock(g_mutex);
  const auto it = g_side.find(obj);
  return it == g_side.end() ? 0 : it->second;
}
// Entry k of the loader `obj`: in the object below 20, in its side block from 20 (false when there is none or k >= Count()).
inline bool EntryAt(uint32_t obj, uint32_t k, Entry& e) {
  if (k < kInObject) return e = InObjectEntry(obj, k), true;
  const uint32_t side = SideOf(obj);
  if (!side || k >= logo_slots::Count()) return false;
  return e = SideEntry(side, k), true;
}
// A getter's side case: the switch is wide, k >= 20, k inside the bound the game's getter checks (`loaded`: k < [obj+28]; else k <
// Count()) and a side block exists. Anything else runs the game's getter (below 20 it reads the object; out of range it answers 0).
inline bool SideCase(uint8_t* base, uint32_t obj, int32_t k, bool loaded, Entry& e) {
  if (!Wide() || k < int32_t(kInObject)) return false;
  if (loaded && k >= int32_t(Ld32(base, obj + kLoaded))) return false;
  return EntryAt(obj, uint32_t(k), e);
}
inline uint32_t TextureOf(uint8_t* base, const Entry& e) {
  const uint32_t type = Ld32(base, e.type);
  return type == 1 ? Ld32(base, e.tex256) : type == 2 ? Ld32(base, e.tex128) : 0;
}

// sub_822DF378's per-entry init for a side entry: TGA header defaults, kind 0, a 256 and a 128 texture object, slot and sum 0, header.
inline void InitEntry(PPCContext& ctx, uint8_t* base, const Entry& e) {
  InitTgaHeader(rex::memory::GuestPtr(base, e.tga));
  St32(base, e.type, 0);
  uint32_t t = GameAlloc(ctx, base, 64);
  St32(base, e.tex256, t ? Call(ctx, base, sub_822FF1E8, t, 256, 256) : 0);
  t = GameAlloc(ctx, base, 64);
  St32(base, e.tex128, t ? Call(ctx, base, sub_822FF1E8, t, 128, 128) : 0);
  St32(base, e.sum, 0), St32(base, e.slot, 0);
  Call(ctx, base, sub_827D9FF8, e.header);
}
// sub_822DF560's per-entry free: the 128 texture, then the 256 one.
inline void FreeEntry(PPCContext& ctx, uint8_t* base, const Entry& e) {
  for (const uint32_t at : {e.tex128, e.tex256}) {
    const uint32_t t = Ld32(base, at);
    if (t) Call(ctx, base, sub_822FEEF8, t), Call(ctx, base, sub_82C2EA58, t, 1);
    St32(base, at, 0);
  }
}

inline void MakeSide(PPCContext& ctx, uint8_t* base, uint32_t obj) {
  const uint32_t n = logo_slots::Count(), bytes = SideBytes(n);
  const uint32_t side = GameAlloc(ctx, base, bytes);
  if (!side) {
    REXLOG_ERROR("[logo slots] Create a Superstar: no room for logos 21-{} ({} bytes); this editor loads the first 20", n, bytes);
    return;
  }
  std::memset(rex::memory::GuestPtr(base, side), 0, bytes);
  for (uint32_t k = kInObject; k < n; ++k) InitEntry(ctx, base, SideEntry(side, k));
  std::lock_guard<std::mutex> lock(g_mutex);
  g_side[obj] = side;
}
inline void FreeSide(PPCContext& ctx, uint8_t* base, uint32_t obj) {
  uint32_t side = 0;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto it = g_side.find(obj);
    if (it == g_side.end()) return;
    side = it->second;
    g_side.erase(it);
  }
  for (uint32_t k = kInObject; k < logo_slots::Count(); ++k) FreeEntry(ctx, base, SideEntry(side, k));
  Call(ctx, base, sub_82C2EA58, side, 1);
}

// sub_822DFB20 with a buffer of Count() slots (r3 the loader, r4 the heap to allocate from).
inline void Start(PPCContext& ctx, uint8_t* base, uint32_t obj, uint32_t heap) {
  const uint32_t previous = Call(ctx, base, sub_82C2D8C0, obj);
  Call(ctx, base, sub_82C2DE28, heap);
  uint32_t manager = GameAlloc(ctx, base, 34632);
  if (manager) manager = Call(ctx, base, sub_8290C4E0, manager);
  St32(base, obj + kManager, manager);
  Call(ctx, base, sub_8291D408, manager, 1, 0);
  const uint32_t n = logo_slots::Count(), bytes = logo_slots::BlobBytes(n);
  const uint32_t blob = GameAlloc(ctx, base, bytes);
  if (blob) {
    std::memset(rex::memory::GuestPtr(base, blob), 0, bytes);  // a shorter file read into it leaves the slots past its end free
    InitBlobSlots(rex::memory::GuestPtr(base, blob), n);
  }
  St32(base, obj + kBlob, blob);
  St32(base, obj + kState, 1);
  St32(base, obj + kLoaded, 0);
  ctx.r3.u64 = Call(ctx, base, sub_82C2DE28, previous);
}

// sub_822DF718 +0x1D8..+0x2E4 over Count() slots: one entry per used slot, in slot order.
inline void LoadAll(PPCContext& ctx, uint8_t* base, uint32_t obj) {
  const uint32_t blob = Ld32(base, obj + kBlob), n = logo_slots::Count();
  for (uint32_t s = 0; s < n; ++s) {
    const uint32_t p = blob + s * kSlotBytes;
    if (Ld32(base, p + kUsedAt) == 0) continue;
    const uint32_t k = Ld32(base, obj + kLoaded);
    Entry e;
    if (!EntryAt(obj, k, e)) {
      REXLOG_ERROR("[logo slots] Create a Superstar: logo {} (slot {}) has no entry; the rest are not loaded", k + 1, s + 1);
      return;
    }
    const bool size128 = Ld16(base, p + kWidthAt) == 128;  // (not `small`: a Windows header macro)
    Call(ctx, base, sub_822FF180, Ld32(base, size128 ? e.tex128 : e.tex256), p + kPaletteAt, p + kIndexAt);
    St32(base, e.type, size128 ? 2 : 1);
    St32(base, e.slot, s);
    Call(ctx, base, sub_822DF2D0, e.tga, p + kTgaFrom);
    St32(base, e.sum, Ld32(base, p + kSumFrom));
    Call(ctx, base, sub_82C79000, e.header, p + kHeaderFrom, kHeaderBytes);
    St32(base, obj + kLoaded, k + 1);
  }
}

// The loader task's states that know the count: 2 (read), 4 (walk), 5 (textures ready). The others run the game's.
inline void Step(PPCContext& ctx, uint8_t* base, uint32_t obj, uint32_t state) {
  const uint32_t manager = Ld32(base, obj + kManager);
  if (state == 2 || state == 4) {
    if (!CallVirtual(ctx, base, manager, 8)) return;  // not ready: the same state next time
    const bool ok = CallVirtual(ctx, base, manager, 12) != 0;
    if (state == 2) {
      if (!ok) return St32(base, obj + kState, 6);
      Call(ctx, base, sub_8291D610, manager, 1, Ld32(base, obj + kBlob), logo_slots::BlobBytes(logo_slots::Count()));
      return St32(base, obj + kState, 3);
    }
    if (ok) LoadAll(ctx, base, obj);
    return St32(base, obj + kState, 5);
  }
  const uint32_t loaded = Ld32(base, obj + kLoaded);
  for (uint32_t k = 0; k < loaded; ++k) {
    Entry e;
    if (!EntryAt(obj, k, e)) break;
    const uint32_t tex = TextureOf(base, e);
    if (tex && Ld32(base, tex + 24) == 0) return;  // sub_822FEF48: this texture is not built yet
  }
  St32(base, obj + kState, 6);
}

}  // namespace wwe2k14::logo_slots_cas

REX_HOOK_RAW(sub_822DF378) {
  using namespace wwe2k14::logo_slots_cas;
  const uint32_t obj = ctx.r3.u32;
  __imp__sub_822DF378(ctx, base);
  if (Wide()) {
    const PPCContext out = ctx;
    MakeSide(ctx, base, obj);
    ctx = out;
  }
}
REX_HOOK_RAW(sub_822DF560) {
  using namespace wwe2k14::logo_slots_cas;
  const uint32_t obj = ctx.r3.u32;
  __imp__sub_822DF560(ctx, base);
  if (Wide()) {
    const PPCContext out = ctx;
    FreeSide(ctx, base, obj);
    ctx = out;
  }
}
// SKIP-ORIGINAL: with Count() > 20 the states 2 / 4 / 5 run here over Count() slots (Step); Count() == 20 and every other state run the original
REX_HOOK_RAW(sub_822DF718) {
  using namespace wwe2k14::logo_slots_cas;
  const uint32_t obj = ctx.r3.u32, state = Ld32(base, obj + kState);
  if (!Wide() || (state != 2 && state != 4 && state != 5)) return __imp__sub_822DF718(ctx, base);
  Step(ctx, base, obj, state);
}
// SKIP-ORIGINAL: with Count() > 20 the start is Start (a buffer of Count() slots, the rest as the game's); Count() == 20 runs the original
REX_HOOK_RAW(sub_822DFB20) {
  using namespace wwe2k14::logo_slots_cas;
  if (!Wide()) return __imp__sub_822DFB20(ctx, base);
  Start(ctx, base, ctx.r3.u32, ctx.r4.u32);
}
// SKIP-ORIGINAL: with Count() > 20 InitBlobSlots makes Count() slots as the original makes 20; Count() == 20 runs the original
REX_HOOK_RAW(sub_822DF628) {
  using namespace wwe2k14::logo_slots_cas;
  if (!Wide()) return __imp__sub_822DF628(ctx, base);
  InitBlobSlots(rex::memory::GuestPtr(base, ctx.r3.u32), wwe2k14::logo_slots::Count());  // returns r3 = the buffer, as the game's
}

// SKIP-ORIGINAL: the eight getters below answer a loaded index of 20 or more from the side block (SideCase, Count() > 20 only); every other call runs the original
REX_HOOK_RAW(sub_822DF100) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, true, e)) return __imp__sub_822DF100(ctx, base);
  ctx.r3.u64 = Ld32(base, e.type);
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF130) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, true, e)) return __imp__sub_822DF130(ctx, base);
  ctx.r3.u64 = TextureOf(base, e);
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF188) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r4.u32, ctx.r5.s32, true, e)) return __imp__sub_822DF188(ctx, base);
  const uint32_t out = ctx.r3.u32;
  Call(ctx, base, sub_822FEF50, out, TextureOf(base, e));
  ctx.r3.u64 = out;
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF210) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, false, e)) return __imp__sub_822DF210(ctx, base);
  ctx.r3.u64 = e.tga;
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF228) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, true, e)) return __imp__sub_822DF228(ctx, base);
  ctx.r3.u64 = Ld32(base, e.sum);
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF258) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, true, e)) return __imp__sub_822DF258(ctx, base);
  ctx.r3.u64 = Ld32(base, e.slot);
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF288) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, false, e)) return __imp__sub_822DF288(ctx, base);
  ctx.r3.u64 = e.header;
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF2A0) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, true, e)) return __imp__sub_822DF2A0(ctx, base);
  ctx.r3.u64 = Call(ctx, base, sub_827D8B20, e.header);
}

REX_HOOK_RAW(sub_833D8CA8) {
  using namespace wwe2k14::logo_slots_cas;
  if (!Wide()) return __imp__sub_833D8CA8(ctx, base);
  const uint32_t loader = Call(ctx, base, sub_822D2BA8);
  const uint32_t loaded = loader ? Ld32(base, loader + kLoaded) : 0;
  const uint32_t shown = LoadedBelow(loaded, wwe2k14::logo_slots::kConsoleSlots, [&](uint32_t k) {
    Entry e;
    return EntryAt(loader, k, e) ? Ld32(base, e.slot) : 0xFFFFFFFFu;
  });
  if (shown != loaded) St32(base, loader + kLoaded, shown);
  __imp__sub_833D8CA8(ctx, base);
  if (shown != loaded) St32(base, loader + kLoaded, loaded);
}
