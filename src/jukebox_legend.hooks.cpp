// jukebox_legend.hooks.cpp: the strong definitions of jukebox_legend.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of jukebox_legend.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "jukebox_legend.h"

//@ hook_units: mark replaces=1 wrap=0 lines=41
// The legend's build: on the open jukebox's legend 74 / 75, the six pairs laid out and squeezed as one run (the extra two kept).
REX_HOOK_RAW(sub_8293E150) {
  const uint32_t lg = ctx.r3.u32;
  __imp__sub_8293E150(ctx, base);
  wwe2k14::jukebox_legend::AfterBuild(ctx, base, lg);
}

// The legend's draw. TWICE-ORIGINAL: on the jukebox legend the game's draw runs a second time with PREVIOUS TAB / NEXT TAB in its item slots 0 / 1 (the object has no slot 4 / 5), the footer group not drawn again, so the two items and the bar's step come from the game's own draw
REX_HOOK_RAW(sub_8293D2A0) {
  using namespace wwe2k14::jukebox_legend;
  const uint32_t lg = ctx.r3.u32 - 16;
  if (!SecondRunDue(base, lg)) return __imp__sub_8293D2A0(ctx, base);
  const uint32_t bar = wwe2k14::jukebox_custom::W(base, lg + kBarOffset);
  const PPCContext in = ctx;
  __imp__sub_8293D2A0(ctx, base);
  const PPCContext out = ctx;
  int32_t record = -1;
  {
    wwe2k14::scene_director::Caller call(ctx, base);
    record = int32_t(call(sub_8293B7E0, {lg}));
  }
  const Block items = Save(base, lg);
  PutExtraItems(base, lg, bar);
  const Fade fade = BorrowLastFade(base, lg, items.count);
  t_skip_record = record;
  ctx = in;
  __imp__sub_8293D2A0(ctx, base);
  t_skip_record = -1;
  ReturnFade(base, fade);
  Restore(base, lg, items);
  ctx = out;
}

// A layout's record draw: skipped only for the footer group during the legend draw's second run (drawn once, by the first).
REX_HOOK_RAW(sub_823C6668) {
  const int32_t skip = wwe2k14::jukebox_legend::t_skip_record;
  if (skip >= 0 && int32_t(ctx.r4.u32) == skip) {
    return;  // SKIP-ORIGINAL: the legend draw's second run (PREVIOUS TAB / NEXT TAB) must not draw the footer group and its red bar twice
  }
  __imp__sub_823C6668(ctx, base);
}
