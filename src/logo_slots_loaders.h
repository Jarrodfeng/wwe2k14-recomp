// wwe2k14 - S113 LOGOSLOTS-E (docs\research\s113\LOGOSLOTS_E.md; LOGOSLOTS section 1 family E): the other logo loaders take the run's
// slot count from src\logo_slots.h. With Count() == 20 every hook runs the game's original and nothing else. With a larger count:
//   Create a Championship's logo task (sub_83333558) and Create an Arena's page (sub_83380F60): their steps 2 (free and make the
//     buffers), 6 (walk the slots) and 7 (wait on the textures) run here over N slots: the whole-file buffer is BlobBytes(N), and the
//     per-slot TGA copies and textures, which the game keeps in two 20-word tables inside the object with other fields right after,
//     live in one side block of guest memory per object (N + N words, made in step 2 in the loader's heap, freed by the dtor hooks
//     sub_83333420 / sub_833802B0). Every reader of those tables is taken over: the Championship's sub_833333C8 (a logo's TGA by
//     list position, bound 20) and sub_83333B48 (its texture pair); the Arena's slot map sub_8337F788, sub_83380088 / sub_83380130 /
//     sub_833801A8 / sub_83380248 (bound 20), and its logo strip sub_833806D0, whose own pass is kept (the map hands it an index that
//     reads the side block) and whose positions 20 and up, which the game leaves blank, are set after it.
//   The logo list class (vtable 0x8203CFD4; sub_8289D1A0 steps 3 / 5 / 6, sub_8289B0C8, sub_8289BED8, dtor body sub_8289CC90): the
//     buffer is BlobBytes(N), read with that size, and its 20 in-object texture words become a side block of N, read by its three slot
//     readers sub_8289C358 / sub_8289B130 / sub_8289B158 (callers in the 0x828Bxxxx..0x828Exxxx menus and sub_8340D248).
//   The fourth loader's holder (sub_83415720, sub_83416CB0): its buffer is BlobBytes(N) (the whole function runs here: the game's
//     own body would make 0x64582C bytes and then sub_822DF628, family D's, would set up N slots in it).
// Not here: the reads with the size 0x64582C inside steps the game still runs (sub_83333558 +0x238, sub_83380F60 +0x264,
// sub_83416980 +0x194) are family A's (LOGOSLOTS section 1); sub_822DF628 (the per-slot setup, N slots) is family D's.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <unordered_map>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/xmemory.h>

#include "feed_seen.h"  // the location param of the guest-read helpers below (empty outside coverage)
#include "logo_slots.h"
#include "logo_slots_loaders_core.h"

REX_EXTERN(__imp__sub_83333558);  // Create a Championship's logo task update (steps 0..9 at +52)
REX_EXTERN(__imp__sub_83333420);  // its dtor body (frees the 20 + 20 in-object words)
REX_EXTERN(__imp__sub_833333C8);  // (task, k): the TGA copy of the k-th used logo, k < 20
REX_EXTERN(__imp__sub_83333B48);  // (out, task, k): the texture pair of the k-th used logo
REX_EXTERN(__imp__sub_83380F60);  // Create an Arena page's logo update (steps at +2596)
REX_EXTERN(__imp__sub_833802B0);  // the arena page's dtor body
REX_EXTERN(__imp__sub_8337F788);  // the arena's slot map: (page, k) -> the k-th used slot (mode 26), else k
REX_EXTERN(__imp__sub_83380088);  // the chosen logo is 128x128
REX_EXTERN(__imp__sub_83380130);  // the chosen logo's slot word (sub_8341A278)
REX_EXTERN(__imp__sub_833801A8);  // the chosen logo's slot check (sub_8341A280)
REX_EXTERN(__imp__sub_83380248);  // the chosen logo's TGA copy
REX_EXTERN(__imp__sub_833806D0);  // the arena's five-image logo strip
REX_EXTERN(__imp__sub_8289D1A0);  // the logo list class update (steps 1..7 at +24)
REX_EXTERN(__imp__sub_8289B0C8);  // its "every texture filled" test
REX_EXTERN(__imp__sub_8289BED8);  // its reset (frees the 20 texture words and the buffer)
REX_EXTERN(__imp__sub_8289CC90);  // its dtor body
REX_EXTERN(__imp__sub_8289C358);  // (k): the global list's slot k has a texture, k < 20
REX_EXTERN(__imp__sub_8289B130);  // (list, k): the list's slot k has a texture, k < 20
REX_EXTERN(__imp__sub_8289B158);  // (out, list, k): the list's slot k texture pair, k < 20
REX_EXTERN(__imp__sub_83415720);  // the fourth loader's holder (+96) and its 7 user pairs
REX_EXTERN(__imp__sub_83416CB0);  // the fourth loader's holder (+92, copied to +88)
REX_EXTERN(sub_82C2D8C0);         // the current thread's heap id
REX_EXTERN(sub_82C2DE28);         // make heap r3 current
REX_EXTERN(sub_82C2E1E0);         // the current heap counts bytes (else 16-byte units)
REX_EXTERN(sub_82C2D940);         // the thread's top-down word
REX_EXTERN(sub_82250050);         // allocate r3 bytes in the current heap
REX_EXTERN(sub_82C2DCD8);         // bytes allocator (r3 bytes, r4 tag, r5 0)
REX_EXTERN(sub_82C2F5A8);         // units allocator (r3 units, r4 tag, r5 0)
REX_EXTERN(sub_82C2EA58);         // free (r3 block, r4 tag)
REX_EXTERN(sub_822DF628);         // the per-slot setup of a fresh blob (family D: Count() slots)
REX_EXTERN(sub_8290C4E0);         // the save manager ctor
REX_EXTERN(sub_8291D408);         // the save manager's first request
REX_EXTERN(sub_8291D610);         // the save manager's read (r3 manager, r4 1, r5 buffer, r6 bytes)
REX_EXTERN(sub_822FEEF8);         // a texture object's release
REX_EXTERN(sub_822FF1E8);         // a texture object's init (r4 x r5)
REX_EXTERN(sub_822FF180);         // queue a texture's fill from a palette and an index plane
REX_EXTERN(sub_82C2F7B8);         // memcpy
REX_EXTERN(sub_822542F0);         // the list class's heap-mode save (r3 a word it fills)
REX_EXTERN(sub_8289B038);         // the list class's error path
REX_EXTERN(sub_8341A278);         // a slot's word (r3 = slot + 8)
REX_EXTERN(sub_8341A280);         // a slot's check (r3 = slot + 8)
REX_EXTERN(sub_822A1688);         // the arena strip's skip test (r3 [0x836F2C04], r4 position, r5 mode)
REX_EXTERN(sub_823E42C8);         // set a UI image (r3 ui, r4 index, r5 name, r6 texture pair, r7 -1)

namespace wwe2k14::logo_slots::loaders {

inline bool Wide() { return Count() > kConsoleSlots; }

inline uint32_t Ld(uint8_t* base, uint32_t at WWE_FEED_LOC_PARAM) {
  WWE_FEED_NOTE(at, 4);
  const uint8_t* q = rex::memory::GuestPtr(base, at);
  return (uint32_t(q[0]) << 24) | (uint32_t(q[1]) << 16) | (uint32_t(q[2]) << 8) | uint32_t(q[3]);
}
inline uint32_t Ld16(uint8_t* base, uint32_t at WWE_FEED_LOC_PARAM) {
  WWE_FEED_NOTE(at, 2);
  const uint8_t* q = rex::memory::GuestPtr(base, at);
  return (uint32_t(q[0]) << 8) | uint32_t(q[1]);
}
inline void St(uint8_t* base, uint32_t at, uint32_t v) {
  uint8_t* q = rex::memory::GuestPtr(base, at);
  q[0] = uint8_t(v >> 24), q[1] = uint8_t(v >> 16), q[2] = uint8_t(v >> 8), q[3] = uint8_t(v);
}
inline void Zero(uint8_t* base, uint32_t at, uint32_t bytes) { std::memset(rex::memory::GuestPtr(base, at), 0, bytes); }

// A guest call with r3..r8 set (the rest as on entry), every register restored after it; -> r3.
inline uint32_t Call(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), std::initializer_list<uint64_t> args) {
  const PPCContext saved = ctx;
  PPCRegister* regs[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8};
  size_t i = 0;
  for (uint64_t a : args) regs[i++]->u64 = a;
  ctx.lr = 0;
  fn(ctx, base);
  const uint32_t r3 = ctx.r3.u32;
  ctx = saved;
  return r3;
}
// The same through a guest function address (a virtual method).
inline uint32_t CallAt(PPCContext& ctx, uint8_t* base, uint32_t addr, std::initializer_list<uint64_t> args) {
  const PPCContext saved = ctx;
  PPCRegister* regs[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8};
  size_t i = 0;
  for (uint64_t a : args) regs[i++]->u64 = a;
  ctx.lr = 0;
  REX_CALL_INDIRECT_FUNC(addr);
  const uint32_t r3 = ctx.r3.u32;
  ctx = saved;
  return r3;
}
// A virtual method of the save manager (slot byte offset): (*(*mgr + slot))(mgr, extra...).
inline uint32_t Virtual(PPCContext& ctx, uint8_t* base, uint32_t obj, uint32_t slot, std::initializer_list<uint64_t> more = {}) {
  uint64_t a[6] = {obj, 0, 0, 0, 0, 0};
  size_t i = 1;
  for (uint64_t m : more) a[i++] = m;
  return CallAt(ctx, base, Ld(base, Ld(base, obj) + slot), {a[0], a[1], a[2], a[3], a[4], a[5]});
}

// The side block of each loader object (guest address; 0 = none): N TGA-copy words then N texture words (the list class: N texture
// words). Made by the loader's buffer step, freed by its dtor hook.
inline std::mutex g_side_mu;
inline std::unordered_map<uint32_t, uint32_t> g_side;
inline uint32_t Side(uint32_t obj) {
  std::lock_guard<std::mutex> lock(g_side_mu);
  const auto it = g_side.find(obj);
  return it == g_side.end() ? 0u : it->second;
}
inline void SetSide(uint32_t obj, uint32_t block) {
  std::lock_guard<std::mutex> lock(g_side_mu);
  g_side[obj] = block;
}
inline uint32_t TakeSide(uint32_t obj) {
  std::lock_guard<std::mutex> lock(g_side_mu);
  const auto it = g_side.find(obj);
  if (it == g_side.end()) return 0u;
  const uint32_t b = it->second;
  g_side.erase(it);
  return b;
}

inline uint32_t SlotAt(uint32_t blob, uint32_t i) { return blob + kHeaderBytes + i * kSlotBytes; }
inline uint32_t TgaWord(uint32_t side, uint32_t i) { return side + 4u * i; }
inline uint32_t TexWord(uint32_t side, uint32_t n, uint32_t i) { return side + 4u * n + 4u * i; }

// sub_822FEF50: a texture's two words (inline at +48 when +24 is 0, else through +32), as one 64-bit register.
inline uint64_t Pair(uint8_t* base, uint32_t tex) {
  if (!tex) return 0;
  uint32_t w0, w1;
  if (Ld(base, tex + 24) == 0) {
    w0 = Ld(base, tex + 48), w1 = Ld(base, tex + 52);
  } else {
    const uint32_t p = Ld(base, tex + 32);
    w0 = Ld(base, p), w1 = Ld(base, p + 4);
  }
  return (uint64_t(w0) << 32) | w1;
}

// The k-th used logo's slot by the side block's texture words (the game's maps read the texture table).
inline uint32_t UsedSlot(uint8_t* base, uint32_t side, uint32_t n, uint32_t k) {
  if (!side) return kNone;
  return UsedAt(n, [&](uint32_t i) { return Ld(base, TexWord(side, n, i)) != 0; }, k);
}

// Frees a loader's side entries (TGA copy, then texture: the game's order), keeping the block.
inline void FreeEntries(PPCContext& ctx, uint8_t* base, uint32_t side, uint32_t n) {
  if (!side) return;
  for (uint32_t i = 0; i < n; ++i) {
    if (const uint32_t c = Ld(base, TgaWord(side, i))) Call(ctx, base, sub_82C2EA58, {c, 1});
    St(base, TgaWord(side, i), 0);
    if (const uint32_t t = Ld(base, TexWord(side, n, i))) {
      Call(ctx, base, sub_822FEEF8, {t});
      Call(ctx, base, sub_82C2EA58, {t, 1});
    }
    St(base, TexWord(side, n, i), 0);
  }
}
inline void FreeLoaderSide(PPCContext& ctx, uint8_t* base, uint32_t obj) {
  const uint32_t side = TakeSide(obj);
  if (!side) return;
  FreeEntries(ctx, base, side, Count());
  Call(ctx, base, sub_82C2EA58, {side, 1});
}

// Step 2: the manager and buffer freed, the side entries freed, the buffer BlobBytes(N), a new manager and its first request.
inline void StepBuffers(PPCContext& ctx, uint8_t* base, const Loader& L, uint32_t self, uint32_t n) {
  if (const uint32_t mgr = Ld(base, self + L.mgr)) Virtual(ctx, base, mgr, 0, {1});
  St(base, self + L.mgr, 0);
  if (const uint32_t blob = Ld(base, self + L.blob)) Call(ctx, base, sub_82C2EA58, {blob, 1});
  St(base, self + L.blob, 0);
  uint32_t side = Side(self);
  FreeEntries(ctx, base, side, n);
  if (!side) {
    side = Call(ctx, base, sub_82250050, {8u * n});
    if (side) {
      Zero(base, side, 8u * n);
      SetSide(self, side);
    } else {
      REXLOG_WARN("[wwe2k14][logoslots] loader {:08X}: no room for its {}-slot table; its logos are not shown", self, n);
    }
  }
  uint32_t blob = Call(ctx, base, sub_82250050, {BlobBytes(n)});
  if (blob) blob = Call(ctx, base, sub_822DF628, {blob});
  St(base, self + L.blob, blob);
  uint32_t mgr = Call(ctx, base, sub_82250050, {kSaveManagerBytes});
  if (mgr) mgr = Call(ctx, base, sub_8290C4E0, {mgr});
  St(base, self + L.mgr, mgr);
  Call(ctx, base, sub_8291D408, {mgr, 1, 0});
  St(base, self + L.state, 3);
}

// Step 6: when the manager is done, each used slot of N gets a fresh TGA copy and a 128 or 256 texture queued for its fill.
inline void StepWalk(PPCContext& ctx, uint8_t* base, const Loader& L, uint32_t self, uint32_t n) {
  const uint32_t mgr = Ld(base, self + L.mgr);
  if (Virtual(ctx, base, mgr, 8) == 0) return;
  if (Virtual(ctx, base, mgr, 12) != 0) {
    const uint32_t side = Side(self), blob = Ld(base, self + L.blob);
    for (uint32_t i = 0; blob && i < n; ++i) {
      const uint32_t slot = SlotAt(blob, i);
      const uint32_t h = Call(ctx, base, sub_82C2D8C0, {});
      Call(ctx, base, sub_82C2DE28, {Ld(base, self + L.slot_heap)});
      if (Ld(base, slot) != 0) {
        St(base, self + L.count, Ld(base, self + L.count) + 1);
        if (side) {
          if (const uint32_t t = Ld(base, TexWord(side, n, i))) {
            Call(ctx, base, sub_822FEEF8, {t});
            Call(ctx, base, sub_82C2EA58, {t, 1});
          }
          St(base, TexWord(side, n, i), 0);
          if (const uint32_t c = Ld(base, TgaWord(side, i))) Call(ctx, base, sub_82C2EA58, {c, 1});
          St(base, TgaWord(side, i), 0);
          const uint32_t copy = Call(ctx, base, sub_82250050, {kTgaCopyBytes});
          if (copy) {
            Zero(base, copy, 18);
            rex::memory::GuestPtr(base, copy)[2] = 2;    // TGA header: true colour
            rex::memory::GuestPtr(base, copy)[16] = 32;  // 32 bits a pixel
          }
          St(base, TgaWord(side, i), copy);
          const uint32_t side_px = Ld16(base, slot + kSlotTgaWidth) == 128 ? 128u : 256u;
          uint32_t tex = Call(ctx, base, sub_82250050, {kTextureObjectBytes});
          if (tex) tex = Call(ctx, base, sub_822FF1E8, {tex, side_px, side_px});
          St(base, TexWord(side, n, i), tex);
          Call(ctx, base, sub_822FF180, {tex, slot + kSlotPalette, slot + kSlotIndices});
          if (copy) Call(ctx, base, sub_82C2F7B8, {copy, slot + kSlotTgaCopy, kTgaCopyBytes});
        }
      }
      Call(ctx, base, sub_82C2DE28, {h});
    }
  }
  St(base, self + L.state, 7);
}

// Step 7: done when every texture of N is filled (sub_822FEF48: word +24).
inline void StepWait(uint8_t* base, const Loader& L, uint32_t self, uint32_t n) {
  if (const uint32_t side = Side(self)) {
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t t = Ld(base, TexWord(side, n, i));
      if (t && Ld(base, t + 24) == 0) return;
    }
  }
  St(base, self + L.flag, 1);
  St(base, self + L.state, 8);
}

// The loader update at N slots: steps 2, 6, 7 here inside the game's heap bracket (its heap, top-down on, then both restored as
// the game restores them); the other steps are the game's.
inline bool LoaderStep(PPCContext& ctx, uint8_t* base, const Loader& L) {
  const uint32_t self = ctx.r3.u32, step = Ld(base, self + L.state);
  if (step != kStepBuffers && step != kStepWalk && step != kStepWait) return false;
  const uint32_t n = Count();
  const uint32_t h = Call(ctx, base, sub_82C2D8C0, {});
  Call(ctx, base, sub_82C2DE28, {Ld(base, self + L.heap)});
  const bool units = Call(ctx, base, sub_82C2E1E0, {}) == 0;
  Call(ctx, base, sub_82C2D940, {1});
  if (step == kStepBuffers) StepBuffers(ctx, base, L, self, n);
  else if (step == kStepWalk) StepWalk(ctx, base, L, self, n);
  else StepWait(base, L, self, n);
  Call(ctx, base, sub_82C2D940, {units ? 1u : 0u});
  Call(ctx, base, sub_82C2DE28, {h});
  return true;
}

// The arena page's chosen logo (mode 26, cursor below N): its slot, else kNone.
inline uint32_t ArenaChosen(uint8_t* base, uint32_t page) {
  if (Ld(base, page + kArenaMode) != kArenaModeLogos) return kNone;
  const uint32_t k = Ld(base, page + kArenaCursor), n = Count();
  if (k >= n) return kNone;
  return UsedSlot(base, Side(page), n, k);
}

// The arena strip after the game's pass: positions 20 and up (which the game leaves blank) get their logo (the game's own calls).
inline void StripAfter(PPCContext& ctx, uint8_t* base, uint32_t page) {
  const uint32_t count = Ld(base, page + kArenaListCount), n = Count();
  if (Ld(base, page + kArenaMode) != kArenaModeLogos || count <= kConsoleSlots) return;
  const uint32_t list = Ld(base, 0x836F2C04u), side = Side(page);
  if (!list || !side) return;
  const uint32_t sp = ctx.r1.u32;
  ctx.r1.u64 = sp - 0x100;  // the calls' frames go below; the name is built in [sp - 0x40, sp)
  const uint32_t name = sp - 0x40;
  int32_t v[5];
  StripPositions(int32_t(Ld(base, page + kArenaCursor)), int32_t(count), Ld(base, page + kArenaFirstIsOne) == 1,
                 Ld(base, page + kArenaNoSkip) == 0,
                 [&](int32_t k) { return Call(ctx, base, sub_822A1688, {list, uint32_t(k), kArenaModeLogos}) != 0; }, v);
  for (uint32_t p = 0; p < 5; ++p) {
    if (!StripNeedsUs(v[p], count, kConsoleSlots)) continue;
    const uint32_t s = UsedSlot(base, side, n, uint32_t(v[p]));
    const uint64_t pair = s == kNone ? 0 : Pair(base, Ld(base, TexWord(side, n, s)));
    char text[32];
    std::snprintf(text, sizeof(text), "thum_dummy%02d", kStripNameNumber[p]);
    std::memcpy(rex::memory::GuestPtr(base, name), text, std::strlen(text) + 1);
    const uint32_t ui = Ld(base, page + kArenaUi);
    Call(ctx, base, sub_823E42C8, {ui, p, name, pair, ~0ull});
    if (p == 1) Call(ctx, base, sub_823E42C8, {ui, kStripPointIndex, kStripPointName, pair, ~0ull});
  }
  ctx.r1.u64 = sp;
}

// The list class: its side block holds N texture words.
inline bool ListReady(uint8_t* base, uint32_t self) {
  const uint32_t side = Side(self), n = Count();
  for (uint32_t i = 0; side && i < n; ++i) {
    const uint32_t t = Ld(base, side + 4u * i);
    if (t && Ld(base, t + 24) == 0) return false;
  }
  return true;
}
inline void FreeListSide(PPCContext& ctx, uint8_t* base, uint32_t self) {
  const uint32_t side = TakeSide(self);
  if (!side) return;
  for (uint32_t i = 0, n = Count(); i < n; ++i) {
    if (const uint32_t t = Ld(base, side + 4u * i)) {
      Call(ctx, base, sub_822FEEF8, {t});
      Call(ctx, base, sub_82C2EA58, {t, 1});
    }
  }
  Call(ctx, base, sub_82C2EA58, {side, 1});
}

// The list's texture word of slot k (0 past the run's count or with no side block).
inline uint32_t ListTex(uint8_t* base, uint32_t list, uint32_t k) {
  const uint32_t side = Side(list);
  return side && k < Count() ? Ld(base, side + 4u * k) : 0u;
}

// The list class update at N slots: steps 3 (buffer + read), 5 (walk), 6 (wait) here after the game's two manager checks.
inline bool ListStep(PPCContext& ctx, uint8_t* base) {
  const uint32_t self = ctx.r3.u32, step = Ld(base, self + kListState), n = Count();
  if (Ld(base, self + kListFreeing) == 1) return false;
  if (step != kListStepRead && step != kListStepWalk && step != kListStepWait) return false;
  const uint32_t mgr = Ld(base, self + kListMgr);
  if (Virtual(ctx, base, mgr, 8) == 0) return true;
  if (Virtual(ctx, base, mgr, 12) == 0) {
    Call(ctx, base, sub_8289B038, {self});
    return true;
  }
  if (step == kListStepRead) {
    const uint32_t sp = ctx.r1.u32;
    ctx.r1.u64 = sp - 0x100;
    const uint32_t mode_word = sp - 0x10;
    const uint32_t h = Call(ctx, base, sub_82C2D8C0, {});
    Call(ctx, base, sub_82C2DE28, {Ld(base, self + kListHeap)});
    Call(ctx, base, sub_822542F0, {mode_word});
    if (!Side(self)) {
      const uint32_t side = Call(ctx, base, sub_82250050, {4u * n});
      if (side) {
        Zero(base, side, 4u * n);
        SetSide(self, side);
      }
    }
    uint32_t blob = Call(ctx, base, sub_82250050, {BlobBytes(n)});
    if (blob) blob = Call(ctx, base, sub_822DF628, {blob});
    St(base, self + kListBlob, blob);
    Call(ctx, base, sub_8291D610, {mgr, 1, blob, BlobBytes(n)});
    St(base, self + kListState, 4);
    const uint32_t mode = Ld(base, mode_word);
    if (mode == 1) Call(ctx, base, sub_82C2D940, {1});
    else if (mode == 0) Call(ctx, base, sub_82C2D940, {0});
    Call(ctx, base, sub_82C2DE28, {h});
    ctx.r1.u64 = sp;
  } else if (step == kListStepWalk) {
    if (const uint32_t blob = Ld(base, self + kListBlob)) {
      const uint32_t side = Side(self);
      const uint32_t h = Call(ctx, base, sub_82C2D8C0, {});
      Call(ctx, base, sub_82C2DE28, {Ld(base, self + kListHeap)});
      for (uint32_t i = 0; i < n; ++i) {
        const uint32_t slot = SlotAt(blob, i);
        if (Ld(base, slot) == 0) continue;
        const uint32_t side_px = Ld16(base, slot + kSlotTgaWidth) == 128 ? 128u : 256u;
        uint32_t tex = Call(ctx, base, sub_82250050, {kTextureObjectBytes});
        if (tex) tex = Call(ctx, base, sub_822FF1E8, {tex, side_px, side_px});
        if (side) St(base, side + 4u * i, tex);
        Call(ctx, base, sub_822FF180, {tex, slot + kSlotPalette, slot + kSlotIndices});
      }
      Call(ctx, base, sub_82C2DE28, {h});
    }
    St(base, self + kListState, 6);
  } else if (ListReady(base, self)) {
    St(base, self + kListState, 7);
    if (const uint32_t blob = Ld(base, self + kListBlob)) Call(ctx, base, sub_82C2EA58, {blob, 1});
    St(base, self + kListBlob, 0);
  }
  return true;
}

// The fourth loader's holder at N slots, made as the game makes it (its heap, its top-down word, its allocator choice).
inline uint32_t Alloc(PPCContext& ctx, uint8_t* base, uint32_t bytes) {
  return Call(ctx, base, sub_82C2E1E0, {}) != 0 ? Call(ctx, base, sub_82C2DCD8, {bytes, 1, 0})
                                                : Call(ctx, base, sub_82C2F5A8, {Units(bytes), 1, 0});
}
inline void MakeHolder(PPCContext& ctx, uint8_t* base, uint32_t self, uint32_t holder_at, bool users) {
  const uint32_t heap = ctx.r4.u32, top = ctx.r5.u32, n = Count();
  St(base, self + 24, heap);
  St(base, self + 28, top);
  const uint32_t h = Call(ctx, base, sub_82C2D8C0, {});
  Call(ctx, base, sub_82C2DE28, {heap});
  const bool units = Call(ctx, base, sub_82C2E1E0, {}) == 0;
  if (top == 0) Call(ctx, base, sub_82C2D940, {0});
  else if (top == 1) Call(ctx, base, sub_82C2D940, {1});
  const uint32_t holder = Alloc(ctx, base, 12);
  St(base, self + holder_at, holder);
  if (holder) Zero(base, holder, 12);
  uint32_t blob = Alloc(ctx, base, BlobBytes(n));
  if (blob) blob = Call(ctx, base, sub_822DF628, {blob});
  if (holder) St(base, holder + 4, blob);
  uint32_t mgr = Alloc(ctx, base, kSaveManagerBytes);
  if (mgr) mgr = Call(ctx, base, sub_8290C4E0, {mgr});
  if (holder) St(base, holder, mgr);
  for (uint32_t j = 0; users && j < 2 * kHolderUserPairs15720; ++j) {
    const uint32_t user = Ld(base, self + kHolderUsers15720 + 4u * j);
    if (!user) continue;
    St(base, user + 8, heap);
    St(base, user + 12, top);
    St(base, user + 72, Ld(base, self + holder_at));
  }
  Call(ctx, base, sub_82C2D940, {units ? 1u : 0u});
  Call(ctx, base, sub_82C2DE28, {h});
}

}  // namespace wwe2k14::logo_slots::loaders

// ---- Create a Championship (vtable 0x821B3A4C)
// SKIP-ORIGINAL: with Count() above 20 steps 2 / 6 / 7 run here over N slots (LoaderStep); every other step and Count() == 20 run the original
REX_HOOK_RAW(sub_83333558) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide() || !ll::LoaderStep(ctx, base, ll::kTitle)) __imp__sub_83333558(ctx, base);
}
REX_HOOK_RAW(sub_83333420) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (ll::Wide()) ll::FreeLoaderSide(ctx, base, ctx.r3.u32);
  __imp__sub_83333420(ctx, base);
}
// (task, k): the TGA copy of the k-th used logo, k < N; 0 when none.
// SKIP-ORIGINAL: with Count() above 20 the side block answers (the in-object table stays 0); at 20 the original runs
REX_HOOK_RAW(sub_833333C8) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide()) return __imp__sub_833333C8(ctx, base);
  const uint32_t task = ctx.r3.u32, k = ctx.r4.u32, n = wwe2k14::logo_slots::Count(), side = ll::Side(task);
  const uint32_t s = k < n ? ll::UsedSlot(base, side, n, k) : ll::kNone;
  ctx.r3.u64 = s == ll::kNone ? 0u : ll::Ld(base, ll::TgaWord(side, s));
}
// (out, task, k): out = the k-th used logo's texture pair (0, 0 when none); returns out.
// SKIP-ORIGINAL: with Count() above 20 the side block answers (the in-object table stays 0); at 20 the original runs
REX_HOOK_RAW(sub_83333B48) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide()) return __imp__sub_83333B48(ctx, base);
  const uint32_t out = ctx.r3.u32, task = ctx.r4.u32, k = ctx.r5.u32, n = wwe2k14::logo_slots::Count(), side = ll::Side(task);
  const uint32_t s = ll::UsedSlot(base, side, n, k);
  const uint64_t pair = s == ll::kNone ? 0 : ll::Pair(base, ll::Ld(base, ll::TexWord(side, n, s)));
  ll::St(base, out, uint32_t(pair >> 32));
  ll::St(base, out + 4, uint32_t(pair));
  ctx.r3.u64 = out;
}

// ---- Create an Arena (vtable 0x821B8250)
// SKIP-ORIGINAL: with Count() above 20 steps 2 / 6 / 7 run here over N slots (LoaderStep); every other step and Count() == 20 run the original
REX_HOOK_RAW(sub_83380F60) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide() || !ll::LoaderStep(ctx, base, ll::kArena)) __imp__sub_83380F60(ctx, base);
}
REX_HOOK_RAW(sub_833802B0) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (ll::Wide()) ll::FreeLoaderSide(ctx, base, ctx.r3.u32);
  __imp__sub_833802B0(ctx, base);
}
// (page, k): mode 26 -> the k-th used slot (for the strip's own read: the index that reaches the side block's texture word); else k.
// SKIP-ORIGINAL: with Count() above 20 the map runs over the side block's N texture words; at 20 the original runs
REX_HOOK_RAW(sub_8337F788) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide()) return __imp__sub_8337F788(ctx, base);
  const uint32_t page = ctx.r3.u32, k = ctx.r4.u32;
  if (ll::Ld(base, page + ll::kArenaMode) != ll::kArenaModeLogos) {  // SKIP-ORIGINAL: not the logo list: the game's answer is k itself
    ctx.r3.u64 = k;
    return;
  }
  const uint32_t n = wwe2k14::logo_slots::Count(), side = ll::Side(page), s = ll::UsedSlot(base, side, n, k);
  ctx.r3.u64 = (uint32_t(ctx.lr) == ll::kArenaStripReturn && s != ll::kNone) ? ll::StripIndexFor(page, side, n, s) : s;
}
// The chosen logo is 128x128 (the game answers 0 for 256x256 too: its `and` with 0 at +0x80).
// SKIP-ORIGINAL: with Count() above 20 the chosen logo comes from the side block (ArenaChosen); at 20 the original runs
REX_HOOK_RAW(sub_83380088) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide()) return __imp__sub_83380088(ctx, base);
  const uint32_t page = ctx.r3.u32, s = ll::ArenaChosen(base, page);
  const uint32_t tga = s == ll::kNone ? 0u : ll::Ld(base, ll::TgaWord(ll::Side(page), s));
  ctx.r3.u64 = (tga && ll::Ld16(base, tga + 14) == 128 && ll::Ld16(base, tga + 12) == 128) ? 1u : 0u;
}
// SKIP-ORIGINAL: with Count() above 20 the chosen logo's slot comes from the side block (ArenaChosen); at 20 the original runs
REX_HOOK_RAW(sub_83380130) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide()) return __imp__sub_83380130(ctx, base);
  const uint32_t page = ctx.r3.u32, s = ll::ArenaChosen(base, page);
  ctx.r3.u64 = s == ll::kNone ? 0u : ll::Call(ctx, base, sub_8341A278, {ll::SlotAt(ll::Ld(base, page + ll::kArena.blob), s)});
}
// SKIP-ORIGINAL: with Count() above 20 the chosen logo's slot comes from the side block (ArenaChosen); at 20 the original runs
REX_HOOK_RAW(sub_833801A8) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide()) return __imp__sub_833801A8(ctx, base);
  const uint32_t page = ctx.r3.u32;
  if (ll::Call(ctx, base, sub_83380130, {page}) == 0) {  // SKIP-ORIGINAL: no chosen slot word: the game's answer is 1
    ctx.r3.u64 = 1;
    return;
  }
  const uint32_t s = ll::ArenaChosen(base, page);
  ctx.r3.u64 = s == ll::kNone ? 0u : ll::Call(ctx, base, sub_8341A280, {ll::SlotAt(ll::Ld(base, page + ll::kArena.blob), s)});
}
// SKIP-ORIGINAL: with Count() above 20 the chosen logo's TGA copy comes from the side block (ArenaChosen); at 20 the original runs
REX_HOOK_RAW(sub_83380248) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide()) return __imp__sub_83380248(ctx, base);
  const uint32_t page = ctx.r3.u32, s = ll::ArenaChosen(base, page);
  ctx.r3.u64 = s == ll::kNone ? 0u : ll::Ld(base, ll::TgaWord(ll::Side(page), s));
}
REX_HOOK_RAW(sub_833806D0) {
  namespace ll = wwe2k14::logo_slots::loaders;
  const uint32_t page = ctx.r3.u32;
  __imp__sub_833806D0(ctx, base);
  if (!ll::Wide()) return;
  const uint64_t r3 = ctx.r3.u64;
  ll::StripAfter(ctx, base, page);
  ctx.r3.u64 = r3;
}

// ---- The logo list class (vtable 0x8203CFD4)
// SKIP-ORIGINAL: with Count() above 20 steps 3 / 5 / 6 run here over N slots (ListStep); every other step and Count() == 20 run the original
REX_HOOK_RAW(sub_8289D1A0) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide() || !ll::ListStep(ctx, base)) __imp__sub_8289D1A0(ctx, base);
}
// SKIP-ORIGINAL: with Count() above 20 the N side texture words are tested (ListReady); at 20 the original runs
REX_HOOK_RAW(sub_8289B0C8) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide()) return __imp__sub_8289B0C8(ctx, base);
  ctx.r3.u64 = ll::ListReady(base, ctx.r3.u32) ? 1u : 0u;
}
// The reset: the game's (its in-object words are 0 at N slots); when it freed the buffer (+124 back to 0) the side block goes too.
REX_HOOK_RAW(sub_8289BED8) {
  namespace ll = wwe2k14::logo_slots::loaders;
  const uint32_t self = ctx.r3.u32;
  __imp__sub_8289BED8(ctx, base);
  if (!ll::Wide() || ll::Ld(base, self + ll::kListFreeing) != 0) return;
  const uint64_t r3 = ctx.r3.u64;
  ll::FreeListSide(ctx, base, self);
  ctx.r3.u64 = r3;
}
REX_HOOK_RAW(sub_8289CC90) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (ll::Wide()) ll::FreeListSide(ctx, base, ctx.r3.u32);
  __imp__sub_8289CC90(ctx, base);
}
// The list's readers by slot number. Without these the side block's textures are never read at N: every slot (0..19 too) answers "no
// logo" (S113 LOGOSLOTS-E review).
// (k): the global list (owner [0x83929488], its +34160) has slot k's texture.
// SKIP-ORIGINAL: with Count() above 20 the side block's word k answers (the in-object words stay 0); at 20 the original runs
REX_HOOK_RAW(sub_8289C358) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide()) return __imp__sub_8289C358(ctx, base);
  const uint32_t owner = ll::Ld(base, ll::kListOwnerGlobal);
  const uint32_t list = owner ? ll::Ld(base, owner + ll::kListOwnerList) : 0u;
  ctx.r3.u64 = list && ll::ListTex(base, list, ctx.r3.u32) ? 1u : 0u;
}
// (list, k): the list has slot k's texture.
// SKIP-ORIGINAL: with Count() above 20 the side block's word k answers (the in-object words stay 0); at 20 the original runs
REX_HOOK_RAW(sub_8289B130) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide()) return __imp__sub_8289B130(ctx, base);
  ctx.r3.u64 = ll::ListTex(base, ctx.r3.u32, ctx.r4.u32) ? 1u : 0u;
}
// (out, list, k): out = slot k's texture pair when the list is idle or done, else the list's +16 / +20 words; returns out.
// SKIP-ORIGINAL: with Count() above 20 the side block's word k answers (the in-object words stay 0); at 20 the original runs
REX_HOOK_RAW(sub_8289B158) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide()) return __imp__sub_8289B158(ctx, base);
  const uint32_t out = ctx.r3.u32, list = ctx.r4.u32, k = ctx.r5.u32, tex = ll::ListTex(base, list, k);
  const uint64_t pair =
      ll::ListSlotShown(k, wwe2k14::logo_slots::Count(), ll::Ld(base, list + ll::kListState), tex)
          ? ll::Pair(base, tex)
          : (uint64_t(ll::Ld(base, list + ll::kListFallback)) << 32) | ll::Ld(base, list + ll::kListFallback + 4);
  ll::St(base, out, uint32_t(pair >> 32));
  ll::St(base, out + 4, uint32_t(pair));
  ctx.r3.u64 = out;
}

// ---- The fourth loader (r3 self, r4 heap, r5 top-down)
// SKIP-ORIGINAL: with Count() above 20 the holder is made here with a BlobBytes(N) buffer (MakeHolder, the game's steps); at 20 the original runs
REX_HOOK_RAW(sub_83415720) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide()) return __imp__sub_83415720(ctx, base);
  ll::MakeHolder(ctx, base, ctx.r3.u32, ll::kHolderAt15720, true);
}
// SKIP-ORIGINAL: with Count() above 20 the holder is made here with a BlobBytes(N) buffer (MakeHolder, the game's steps); at 20 the original runs
REX_HOOK_RAW(sub_83416CB0) {
  namespace ll = wwe2k14::logo_slots::loaders;
  if (!ll::Wide()) return __imp__sub_83416CB0(ctx, base);
  const uint32_t self = ctx.r3.u32;
  ll::MakeHolder(ctx, base, self, ll::kHolderAt16CB0, false);
  ll::St(base, self + ll::kHolderCopy16CB0, ll::Ld(base, self + ll::kHolderAt16CB0));
}
