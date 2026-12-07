// logo_slots_loaders.hooks.cpp: the strong definitions of logo_slots_loaders.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of logo_slots_loaders.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "logo_slots_loaders.h"

//@ hook_units: mark replaces=1 wrap=0 lines=177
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
