// walk_single.hooks.cpp: the strong definitions of walk_single.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of walk_single.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "walk_single.h"

//@ hook_units: mark replaces=1 wrap=0 lines=31
REX_HOOK_RAW(sub_82BB4128) {
  namespace w1 = wwe2k14::walk1;
  const uint32_t r4 = ctx.r4.u32;
  const uint32_t now = w1::Decide(w1::g_on.load(std::memory_order_relaxed), ctx.r3.u32, r4, w1::RdSafe(base, w1::kManagerWord));
  if (now != r4) {
    ctx.r4.u64 = now;
    w1::g_refused.fetch_add(1, std::memory_order_relaxed);
  }
  __imp__sub_82BB4128(ctx, base);
}

REX_HOOK_RAW(sub_82345BB8) {   // detector only: the caption draw slot (category 57)
  namespace w1 = wwe2k14::walk1;
  const bool was = w1::t_caption;
  w1::t_caption = true;
  __imp__sub_82345BB8(ctx, base);
  w1::t_caption = was;
}

REX_HOOK_RAW(sub_82BCEC58) {   // detector only: the text run's read of the 2D record; r4 / r8 are read before the call (the original reuses them)
  namespace w1 = wwe2k14::walk1;
  const bool watch = w1::t_caption && ctx.r8.u32 == 0;   // r8 != 0: this run ignores the record's offset / scale
  const uint32_t blk = ctx.r4.u32;                       // the caller's layout block (sub_82BD06B8 sp+112), filled by the original
  __imp__sub_82BCEC58(ctx, base);
  if (!watch || !w1::Readable(base, blk + w1::kBlockScaleX)) return;
  w1::g_caption_builds.fetch_add(1, std::memory_order_relaxed);
  if (std::bit_cast<float>(w1::Rd32(base, blk + w1::kBlockScaleX)) == 1.0f) w1::g_unscaled.fetch_add(1, std::memory_order_relaxed);
  const uint32_t g = w1::RdSafe(base, w1::kManagerWord);
  if (g != 0) w1::g_table_seen.store(w1::RdSafe(base, g + w1::kTableOff), std::memory_order_relaxed);
}

