// wwe2k14 - S112 LOGOPREVIEW2 (docs\research\s112\LOGOPREVIEW2.md; replaces LOGOPREVIEW's texture per side picture): the EDIT LAYERS
// page's preview of a selected side logo (src\logo_store_ext.h's store past 2 high / 10 low), from ONE texture of the game's upload kind,
// built for that logo when the preview asks for it.
//
// The page's preview sub_833E2C30, for a type 66 / 67 layer (+0x150 / +0x158), asks the picker table's readiness (+0x164, sub_8338F208:
// [root+4584] == 2, root = [0x839BFC7C]), reads word k of the table (+0x17C: root+4544+4k, k = the layer record's u16) and hands a
// non-zero word to sub_822FEF50 (+0x190); "not ready" or a zero word takes the page's empty path (+0x1D0). The mid-asm hook
// wwe2k14_logo_preview_side (config\logo_slots_hooks.toml, at +0x15C, before the readiness ask) answers a layer whose entry is in the side
// (PageSideLayer) itself: r9 = our texture, and the ask and the table read are skipped (to +0x180, the zero test of r9). Neither the game's
// table nor its state is read for such a layer, so its preview does not depend on them (LOGOPREVIEW review finding 2: a block with no
// used entry never reaches state 1 and its side logos had no preview).
//
// The texture (SidePreview in logo_store_ext_rules.h): the table's own kind (64 bytes, sub_822FF1E8 at the picture's edge, which creates
// the device texture), filled ON THIS THREAD by the game's fill job body (sub_822FF128: the lock the worker takes, sub_822FEF88, unlock)
// instead of queued to the worker (sub_822FF180): it is loaded when the preview reads it, and nothing waits for it. A fill whose handle
// resolves to 0 (sub_822FEF88 +0x38) leaves it unloaded: it is freed at once and the preview takes the empty path (review finding 4: no
// wait left to hang). One at a time: kept while the same picture stays selected; the old one is freed when another side logo's is built.
// Dropped with the page: at the table's release (sub_8338F220, before the game's own: nothing of ours is left when its state reaches 3,
// the reviewer's release order) and at the page's leave (sub_833E0BE8 / sub_833E0C60, vtable 0x821BEC70 slots 17 / 18) once the table's
// state is 0, which is when the leave goes ahead (a page whose table never reached state 2 is never released).
#pragma once

#include <cstdint>
#include <cstring>
#include <mutex>

#include "guest_call.h"
#include "logo_store_ext.h"

REX_EXTERN(__imp__sub_833E2C30);  // the EDIT LAYERS page's preview of the selected layer (r3 the page)
REX_EXTERN(__imp__sub_8338F220);  // the picker table's release (r3 the root; state 3 when it had any texture, else 0)
REX_EXTERN(__imp__sub_833E0BE8);  // the page's leave (vtable 0x821BEC70 slot 17; r3 the page)
REX_EXTERN(__imp__sub_833E0C60);  // the page's leave (slot 18)
REX_EXTERN(sub_822FF1E8);         // a texture object's init (r3 the 64 bytes, r4 x r5): its device texture (sub_822FF080)
REX_EXTERN(sub_822FF128);         // the fill job's body (r3 -> a word holding the texture): lock, sub_822FEF88, unlock
REX_EXTERN(sub_822FEF30);         // mark a texture released (its +56 = 1, +24 = 0)
REX_EXTERN(sub_822FEEF8);         // a texture object's release (before its free)

namespace wwe2k14::logo_store_ext::side_preview {

inline constexpr uint32_t kTexBytes = 64;         // sub_8338FD68 +0xC8: one texture object
inline constexpr uint32_t kTexJob = 8;            // sub_822FF180 +0x34: the job's word, the texture itself (its +0x44 passes texture+8)
inline constexpr uint32_t kTexPalette = 12;       // sub_822FF180 +0x24
inline constexpr uint32_t kTexPixels = 16;        // sub_822FF180 +0x2C
inline constexpr uint32_t kTexLoaded = 24;        // sub_822FEF88 +0xD8 sets 1
inline constexpr uint32_t kRootPtr = 0x839BFC7C;  // the CAW root (sub_833E2C30 +0x15C..+0x160)
inline constexpr uint32_t kStateAt = 4584;        // root +4584: the table's state (sub_8338F1F0: 0 = none)

struct State {
  std::mutex m;
  SidePreview pv;
};
inline State& S() {
  static State* s = new State;
  return *s;
}

// The preview's context on this thread, set by the sub_833E2C30 wrapper: the mid-asm hook is handed registers only.
inline thread_local PPCContext* t_ctx = nullptr;
inline thread_local uint8_t* t_base = nullptr;

inline void St32(uint8_t* base, uint32_t a, uint32_t v) {
  uint8_t* p = rex::memory::GuestPtr(base, a);
  p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v);
}

// The game's release order for one texture (sub_8338F220 marks, sub_8338FF80 releases and frees).
inline void Free(scene_director::Caller& call, uint32_t obj) {
  if (!obj) return;
  call(sub_822FEF30, {obj});
  call(sub_822FEEF8, {obj});
  REX_KERNEL_MEMORY()->SystemHeapFree(obj);
}
inline void Drop(PPCContext& ctx, uint8_t* base) {
  uint32_t old = 0;
  {
    std::lock_guard<std::mutex> l(S().m);
    old = S().pv.Drop();
  }
  if (!old) return;
  scene_director::Caller call(ctx, base);
  Free(call, old);
}

// One texture of the table's kind, edge x edge, from picture `guest` (palette at +0, pixels at +kPaletteBytes), filled now; 0 when the
// heap is full or the fill did not load.
inline uint32_t Make(scene_director::Caller& call, uint8_t* base, uint32_t edge, uint32_t guest) {
  const uint32_t obj = REX_KERNEL_MEMORY()->SystemHeapAlloc(kTexBytes);
  if (!obj) {
    REXLOG_ERROR("[logo store] no guest memory for the EDIT LAYERS side logo preview");
    return 0;
  }
  std::memset(rex::memory::GuestPtr(base, obj), 0, kTexBytes);
  call(sub_822FF1E8, {obj, edge, edge});
  St32(base, obj + kTexJob, obj);
  St32(base, obj + kTexPalette, guest);
  St32(base, obj + kTexPixels, guest + kPaletteBytes);
  call(sub_822FF128, {obj + kTexJob});
  if (Ld32(base, obj + kTexLoaded) != 0) return obj;
  REXLOG_WARN("[logo store] the EDIT LAYERS side logo preview did not load (its texture handle resolved to none): no preview");
  Free(call, obj);
  return 0;
}

// Layer (type, k) of the page's store: side = whether its entry is in the side; then our texture of it (built when the selection changed;
// 0 = none, the page's empty path).
inline uint32_t TextureFor(PPCContext& ctx, uint8_t* base, uint32_t type, uint32_t k, bool& side) {
  side = false;
  const uint32_t store = PageStore(ctx, base);
  if (!store) return 0;
  const uint8_t* b = Host(base, store);
  Side s;
  const bool has = Resolve(b, store, s, false);
  Res r = kLow;
  if (!PageSideLayer(Owner(b, has ? &s : nullptr), type, k, r)) return 0;
  side = true;
  const PicRef held = SidePic(has ? &s : nullptr, r, k);  // a tag the bound side lacks: the index's (S112 LOGOSTOREKEY)
  const Pic* p = held.get();
  uint32_t guest = p ? GuestOf(base, *p) : 0;
  Res edge = p ? p->res : kLow;
  if (!guest) guest = Blank(base, kLow), edge = kLow;  // no picture: the blank, fully transparent, as the layer draws
  if (!guest) return 0;
  const SidePreview::Key key{uint8_t(r), k, guest};
  {
    std::lock_guard<std::mutex> l(S().m);
    if (S().pv.Holds(key)) return S().pv.obj;
  }
  scene_director::Caller call(ctx, base);
  const uint32_t obj = Make(call, base, Edge(edge), guest);
  uint32_t old = 0;
  {
    std::lock_guard<std::mutex> l(S().m);
    old = S().pv.Replace(key, obj);
  }
  Free(call, old);
  return obj;
}

// After the page's leave handler: the table's state 0 means the leave went ahead (sub_833E0BE8 / sub_833E0C60 +0x38..+0x58).
inline void AfterLeave(PPCContext& ctx, uint8_t* base) {
  if (!Enabled()) return;
  const uint32_t root = Ld32(base, kRootPtr);
  if (root && Ld32(base, root + kStateAt) != 0) return;
  Drop(ctx, base);
}

}  // namespace wwe2k14::logo_store_ext::side_preview

// sub_833E2C30 at 0x833E2D8C (+0x15C, `lis r30,-31844`: a type 66 / 67 layer, before the table's readiness ask; r29 = the layer record's
// u16 k, r30 = its type byte). A layer whose entry is in the side: r9 = our texture of it and true (-> 0x833E2DB0, `cmpwi cr6,r9,0`: a
// zero takes the page's empty path). Every other layer: false, the game's ask and table read.
bool wwe2k14_logo_preview_side(PPCRegister& r9, PPCRegister& r29, PPCRegister& r30) {
  namespace sp = wwe2k14::logo_store_ext::side_preview;
  if (!sp::t_ctx) return false;
  bool side = false;
  const uint32_t tex = sp::TextureFor(*sp::t_ctx, sp::t_base, r30.u32 & 0xFFu, r29.u32 & 0xFFFFu, side);
  if (!side) return false;
  r9.u64 = tex;
  return true;
}

// WRAP: the EDIT LAYERS page's preview; its context is kept for the mid-asm hook inside it.
REX_HOOK_RAW(sub_833E2C30) {
  namespace sp = wwe2k14::logo_store_ext::side_preview;
  if (!wwe2k14::logo_store_ext::Enabled()) return __imp__sub_833E2C30(ctx, base);
  PPCContext* const prev_ctx = sp::t_ctx;
  uint8_t* const prev_base = sp::t_base;
  sp::t_ctx = &ctx, sp::t_base = base;
  __imp__sub_833E2C30(ctx, base);
  sp::t_ctx = prev_ctx, sp::t_base = prev_base;
}
// The table's release (state 2 -> 3, or 0): ours go first.
REX_HOOK_RAW(sub_8338F220) {
  using namespace wwe2k14::logo_store_ext;
  if (Enabled()) side_preview::Drop(ctx, base);
  __imp__sub_8338F220(ctx, base);
}
// The page's leave (slots 17 / 18): ours go when the leave goes ahead.
REX_HOOK_RAW(sub_833E0BE8) {
  __imp__sub_833E0BE8(ctx, base);
  wwe2k14::logo_store_ext::side_preview::AfterLeave(ctx, base);
}
REX_HOOK_RAW(sub_833E0C60) {
  __imp__sub_833E0C60(ctx, base);
  wwe2k14::logo_store_ext::side_preview::AfterLeave(ctx, base);
}
