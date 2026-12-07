// logo_store_catalog.hooks.cpp: the strong definitions of logo_store_catalog.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of logo_store_catalog.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "logo_store_catalog.h"

//@ hook_units: mark replaces=1 wrap=0 lines=108
// WRAP: the current layer's record is read from a copy asking an in-range logo index while the game's refresh runs.
REX_HOOK_RAW(sub_822E5308) {
  using namespace wwe2k14::logo_store_ext;
  if (!Enabled()) return __imp__sub_822E5308(ctx, base);
  RecordRedirects rr;
  const uint32_t catalog = Call(ctx, base, sub_822D2918);
  if (catalog) RedirectIfPast(base, catalog, LayerObject(base, ctx.r3.u32, ctx.r4.u32), CopyRoom(t_depth), rr);
  if (!rr.n) return __imp__sub_822E5308(ctx, base);
  const RedirectScope scope(&rr);
  __imp__sub_822E5308(ctx, base);
}
// WRAP: every layer's record is read from a copy asking an in-range logo index while the game's refresh of the 64 layers runs.
REX_HOOK_RAW(sub_822E67E8) {
  using namespace wwe2k14::logo_store_ext;
  if (!Enabled()) return __imp__sub_822E67E8(ctx, base);
  RecordRedirects rr;
  const uint32_t catalog = Call(ctx, base, sub_822D2918);
  if (catalog) {
    const uint32_t room = CopyRoom(t_depth);
    for (uint32_t i = 0; i < 64; ++i) RedirectIfPast(base, catalog, LayerObject(base, ctx.r3.u32, i), room, rr);
  }
  if (!rr.n) return __imp__sub_822E67E8(ctx, base);
  const RedirectScope scope(&rr);
  __imp__sub_822E67E8(ctx, base);
}
// The record getter: inside a wrapped resolver, a redirected layer object's record is its copy.
REX_HOOK_RAW(sub_833AF3A0) {
  using namespace wwe2k14::logo_store_ext;
  const uint32_t obj = ctx.r3.u32;
  __imp__sub_833AF3A0(ctx, base);
  if (!Enabled()) return;
  if (const RecordRedirects* rr = t_redirects)
    if (const uint32_t copy = rr->Find(obj)) ctx.r3.u64 = copy;
}
// WRAP: while the page builds its rows, its copy of the current record (sub_822E0500 at +0x20) asks an in-range logo index.
REX_HOOK_RAW(sub_834060D0) {
  using namespace wwe2k14::logo_store_ext;
  if (!Enabled()) return __imp__sub_834060D0(ctx, base);
  const bool prev = t_cur_copy;
  t_cur_copy = true;
  __imp__sub_834060D0(ctx, base);
  t_cur_copy = prev;
}
// The game's answer, then (inside sub_834060D0 only, once) a guest copy of a logo record whose index the base catalogue does not have.
REX_HOOK_RAW(sub_822E0500) {
  using namespace wwe2k14::logo_store_ext;
  __imp__sub_822E0500(ctx, base);
  if (!t_cur_copy) return;
  t_cur_copy = false;
  const uint32_t rec = ctx.r3.u32;
  const uint32_t catalog = rec ? Call(ctx, base, sub_822D2918) : 0;
  if (!catalog) return;
  uint32_t k = 0;
  const uint32_t ask = RecordAsk(base, catalog, rec, k);
  if (ask == k) return;
  if (!t_rec_copy) t_rec_copy = REX_KERNEL_MEMORY()->SystemHeapAlloc(kLayerBytes);
  if (!t_rec_copy) return;
  std::memcpy(rex::memory::GuestPtr(base, t_rec_copy), rex::memory::GuestPtr(base, rec), kLayerBytes);
  St16(base, t_rec_copy, uint16_t(ask));
  ctx.r3.u64 = t_rec_copy;
}
// WRAP: the EDIT LAYERS page's start; its type-49 build for a selected logo layer is answered in sub_822E0F40's hook.
REX_HOOK_RAW(sub_833E4830) {
  using namespace wwe2k14::logo_store_ext;
  if (!Enabled()) return __imp__sub_833E4830(ctx, base);
  const uint32_t prev = t_layer_page;
  t_layer_page = ctx.r3.u32;
  __imp__sub_833E4830(ctx, base);
  t_layer_page = prev;
}
// The record builder (r3 ss, r4 the caller's stack record, r5 type, r6 catalogue index):
//   a logo type past the count: the catalogue is asked the in-range index and the record keeps the logo's own (KeepIndex);
//   the page start's type-49 build for its selected logo layer: asked the index a console logo of that resolution has (k % count).
REX_HOOK_RAW(sub_822E0F40) {
  using namespace wwe2k14::logo_store_ext;
  if (!Enabled()) return __imp__sub_822E0F40(ctx, base);
  const uint32_t type = ctx.r5.u32, k = ctx.r6.u32;
  const uint32_t catalog = Call(ctx, base, sub_822D2918);
  if (catalog && IsLogoLayerType(type)) {
    const uint32_t ask = CatalogAsk(type, k, CatalogCount(base, catalog, type));
    if (ask == k) return __imp__sub_822E0F40(ctx, base);
    const KeepIndex prev = t_keep;
    t_keep = KeepIndex{true, ask, k};
    ctx.r6.u64 = ask;
    __imp__sub_822E0F40(ctx, base);
    t_keep = prev;
    return;
  }
  if (catalog && type == kDesignType && t_layer_page) {
    const uint32_t rec = Call(ctx, base, sub_822E0550, ctx.r3.u32, Ld32(base, t_layer_page + kPageSelectedSlot));
    const uint32_t src = rec ? *rex::memory::GuestPtr(base, rec + 2) : 0;
    if (IsLogoLayerType(src) && Ld16(base, rec) == k) ctx.r6.u64 = CatalogAsk(src, k, CatalogCount(base, catalog, src));
  }
  __imp__sub_822E0F40(ctx, base);
}
// The builder's one sub_822D8B78 call writes the logo's own index into the record it builds (only while KeepIndex is on).
REX_HOOK_RAW(sub_822D8B78) {
  using namespace wwe2k14::logo_store_ext;
  if (t_keep.on) ctx.r4.u64 = t_keep.Pass(ctx.r4.u32);
  __imp__sub_822D8B78(ctx, base);
}
// A logo entry asked past the catalogue's count reads the in-range one (the same bytes) instead of past the table.
REX_HOOK_RAW(sub_822EB6E8) {
  using namespace wwe2k14::logo_store_ext;
  const uint32_t catalog = ctx.r3.u32, type = ctx.r4.u32;
  if (Enabled() && catalog && IsLogoLayerType(type)) ctx.r5.u64 = CatalogAsk(type, ctx.r5.u32, CatalogCount(base, catalog, type));
  __imp__sub_822EB6E8(ctx, base);
}
