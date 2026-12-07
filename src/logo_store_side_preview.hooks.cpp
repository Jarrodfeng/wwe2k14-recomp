// logo_store_side_preview.hooks.cpp: the strong definitions of logo_store_side_preview.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of logo_store_side_preview.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "logo_store_side_preview.h"

//@ hook_units: mark replaces=1 wrap=0 lines=38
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
