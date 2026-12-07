// logo_slots_pages.hooks.cpp: the strong definitions of logo_slots_pages.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of logo_slots_pages.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "logo_slots_pages.h"

//@ hook_units: mark replaces=1 wrap=0 lines=92
REX_HOOK_RAW(sub_828DF2D0) {
  namespace lp = wwe2k14::logo_slots::pages;
  const uint32_t obj = ctx.r3.u32;
  __imp__sub_828DF2D0(ctx, base);
  if (lp::Wide()) lp::MakeRecords(ctx, base, lp::kGridPicker, obj);
}
REX_HOOK_RAW(sub_828DF430) {
  namespace lp = wwe2k14::logo_slots::pages;
  if (lp::Wide()) lp::FreeRecords(ctx, base, lp::kGridPicker, ctx.r3.u32);
  __imp__sub_828DF430(ctx, base);
}
REX_HOOK_RAW(sub_828DE0C8) {
  namespace lp = wwe2k14::logo_slots::pages;
  const uint32_t obj = ctx.r3.u32;
  __imp__sub_828DE0C8(ctx, base);
  if (!lp::Wide() || wwe2k14::logo_slots::loaders::Ld(base, obj + lp::kGridPicker.mode) != lp::kCustomMode) return;
  lp::KeyCustom(ctx, base, lp::kGridPicker, obj, wwe2k14::logo_slots::kConsoleSlots);
  const uint32_t n = wwe2k14::logo_slots::Count();  // no side block: the items the object's own records hold
  const bool side = wwe2k14::logo_slots::loaders::Side(obj) != 0;
  wwe2k14::logo_slots::loaders::St(base, obj + lp::kGridPicker.count, side || n <= lp::kGridPicker.in_bank ? n : lp::kGridPicker.in_bank);
}
REX_HOOK_RAW(sub_828D8930) {
  namespace lp = wwe2k14::logo_slots::pages;
  const uint32_t obj = ctx.r3.u32;
  __imp__sub_828D8930(ctx, base);
  if (!lp::Wide()) return;
  lp::DrawPastBank(ctx, base, lp::kGridPicker, obj);
  lp::GridCursorCaption(ctx, base, obj);
}

REX_HOOK_RAW(sub_828DBE08) {
  namespace lp = wwe2k14::logo_slots::pages;
  const uint32_t page = ctx.r3.u32;
  __imp__sub_828DBE08(ctx, base);
  if (lp::Wide()) lp::PageMade(ctx, base, lp::kPicker2, page);
}
REX_HOOK_RAW(sub_828D51A8) {
  namespace lp = wwe2k14::logo_slots::pages;
  if (lp::Wide()) lp::FreeRecords(ctx, base, lp::kPicker2, ctx.r3.u32);
  __imp__sub_828D51A8(ctx, base);
}
REX_HOOK_RAW(sub_828D58D0) {
  namespace lp = wwe2k14::logo_slots::pages;
  const uint32_t page = ctx.r3.u32;
  __imp__sub_828D58D0(ctx, base);
  if (lp::Wide()) lp::CountCustom(base, lp::kPicker2, page);
}
REX_HOOK_RAW(sub_828D5518) {
  namespace lp = wwe2k14::logo_slots::pages;
  const uint32_t page = ctx.r3.u32;
  __imp__sub_828D5518(ctx, base);
  if (lp::Wide()) lp::DrawPastBank(ctx, base, lp::kPicker2, page);
}

REX_HOOK_RAW(sub_828EFA70) {
  namespace lp = wwe2k14::logo_slots::pages;
  const uint32_t page = ctx.r3.u32;
  __imp__sub_828EFA70(ctx, base);
  if (lp::Wide()) lp::PageMade(ctx, base, lp::kPicker3, page);
}
REX_HOOK_RAW(sub_828EEB68) {
  namespace lp = wwe2k14::logo_slots::pages;
  if (lp::Wide()) lp::FreeRecords(ctx, base, lp::kPicker3, ctx.r3.u32);
  __imp__sub_828EEB68(ctx, base);
}
REX_HOOK_RAW(sub_828EF2A0) {
  namespace lp = wwe2k14::logo_slots::pages;
  const uint32_t page = ctx.r3.u32;
  __imp__sub_828EF2A0(ctx, base);
  if (lp::Wide()) lp::CountCustom(base, lp::kPicker3, page);
}
REX_HOOK_RAW(sub_828EEEE0) {
  namespace lp = wwe2k14::logo_slots::pages;
  const uint32_t page = ctx.r3.u32;
  __imp__sub_828EEEE0(ctx, base);
  if (lp::Wide()) lp::DrawPastBank(ctx, base, lp::kPicker3, page);
}

// The select-screen picture cache's builder takes slot [+40] (a Universe item's logo number, sub_8282B8B8 -> sub_83415438) and reads
// blob + 8 + slot x 0x50468 with no bound (+0x38..+0x54). A Universe item keeps the number it was given (up to 99 at 100 slots), so a
// later run whose logo file holds 20 (Count() 20; a 360 or an older build reads the same way) would read past its blob. A slot at or past
// Count() answers as the game answers an unused slot (+0x24: r3 = 0, nothing made; sub_83416980 takes 0 as no picture). A guard
// (band-aid): the structural fix is a slot-free logo identity in the Universe item, which is the game's own save format.
REX_HOOK_RAW(sub_834165E0) {
  // SKIP-ORIGINAL: a slot at or past Count() answers 0 (the game's unused-slot answer); every other call runs the original
  if (wwe2k14::logo_slots::loaders::Ld(base, ctx.r3.u32 + 40) >= wwe2k14::logo_slots::Count()) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_834165E0(ctx, base);
}


//@ hook_units: after=da39a3ee5e6b#21 replaces=0 wrap=0 lines=57
// The constructor files each loaded logo by slot in three 20-word tables (+964 / +1044 / +1124 + 4 x slot): a slot of 20 or more would
// write past them, so it sees the logos from slots 1-20 (the loader's count lowered for the call and put back); then every logo is kept
// by slot here and the tables hold logo page 0's window.
REX_HOOK_RAW(sub_833D8CA8) {
  using namespace wwe2k14::logo_slots_cas;
  if (!wwe2k14::logo_slots::pages::Wide()) return __imp__sub_833D8CA8(ctx, base);
  const uint32_t page = ctx.r3.u32;
  const uint32_t loader = Call(ctx, base, sub_822D2BA8);
  const uint32_t loaded = loader ? Ld32(base, loader + kLoaded) : 0;
  const uint32_t shown = LoadedBelow(loaded, wwe2k14::logo_slots::kConsoleSlots, [&](uint32_t k) {
    Entry e;
    return EntryAt(loader, k, e) ? Ld32(base, e.slot) : 0xFFFFFFFFu;
  });
  if (shown != loaded) St32(base, loader + kLoaded, shown);
  __imp__sub_833D8CA8(ctx, base);
  if (shown != loaded) St32(base, loader + kLoaded, loaded);
  if (wwe2k14::logo_slots::pages::SignPages() > 2) wwe2k14::logo_slots::pages::SignsMade(ctx, base, page, loader, loaded);
}
REX_HOOK_RAW(sub_833D7078) {
  namespace lp = wwe2k14::logo_slots::pages;
  if (lp::Wide()) {
    std::lock_guard<std::mutex> lock(lp::g_signs_mu);
    lp::g_signs.erase(ctx.r3.u32);
  }
  __imp__sub_833D7078(ctx, base);
}
REX_HOOK_RAW(sub_833D7170) {
  namespace lp = wwe2k14::logo_slots::pages;
  namespace ll = wwe2k14::logo_slots::loaders;
  const uint32_t page = ctx.r3.u32 - 28;
  uint32_t q0 = 0;
  if (!lp::Wide() || !lp::SignQ(page, q0)) return __imp__sub_833D7170(ctx, base);
  const uint32_t pages = lp::SignPages();
  const int32_t l1 = lp::SignFirstLogoPage(ll::Ld(base, page + lp::kSignCount));
  const int32_t w0 = int32_t(ll::Ld(base, page + lp::kSignPage));
  const bool left = (ll::Ld(base, lp::kSignBackTable + 16 * ll::Ld(base, page + lp::kSignPad)) & ll::Ld(base, page + lp::kSignPressed)) != 0;
  const bool turns = lp::SignLeftTurns(ll::Ld(base, page + lp::kSignRow), ll::Ld(base, page + lp::kSignCol), ll::Ld(base, page + lp::kSignCols));
  const int32_t shown = lp::SignPresent(w0, l1, q0, left && turns);
  if (shown != w0) ll::St(base, page + lp::kSignPage, uint32_t(shown));
  __imp__sub_833D7170(ctx, base);
  const int32_t w1 = int32_t(ll::Ld(base, page + lp::kSignPage));
  const lp::SignView v = lp::SignAfter(w0, shown, w1, l1, q0, pages);
  if (v.page != w1) ll::St(base, page + lp::kSignPage, uint32_t(v.page));
  lp::SignTurn(base, page, v.q);
}
REX_HOOK_RAW(sub_833D6D18) {
  namespace lp = wwe2k14::logo_slots::pages;
  namespace ll = wwe2k14::logo_slots::loaders;
  const uint32_t page = ctx.r3.u32;
  __imp__sub_833D6D18(ctx, base);
  uint32_t q = 0;
  if (!lp::Wide() || !lp::SignQ(page, q)) return;
  const int32_t l1 = lp::SignFirstLogoPage(ll::Ld(base, page + lp::kSignCount));
  const int32_t w = int32_t(ll::Ld(base, page + lp::kSignPage));
  lp::WriteLabel(base, page + lp::kSignLabelPage, lp::SignLabelText(lp::SignLabelPage(w, l1, q), true));
  lp::WriteLabel(base, page + lp::kSignLabelPages, lp::SignLabelText(lp::SignLabelPages(l1, lp::SignPages()), false));
}
