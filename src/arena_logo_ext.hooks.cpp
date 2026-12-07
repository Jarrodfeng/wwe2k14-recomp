// arena_logo_ext.hooks.cpp: the strong definitions of arena_logo_ext.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of arena_logo_ext.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "arena_logo_ext.h"

//@ hook_units: mark replaces=1 wrap=0 lines=71
// WRAP: the game's find; a pick it refuses becomes a side entry (answer 1, the page byte a sentinel) when on.
REX_HOOK_RAW(sub_822A4908) {
  namespace al = wwe2k14::arena_logo_ext;
  const uint32_t out = ctx.r4.u32, logo = ctx.r5.u32;
  __imp__sub_822A4908(ctx, base);
  if (!al::Enabled()) return;
  if (ctx.r3.u32 == 1) {
    std::lock_guard<std::mutex> lock(al::g_mu);
    al::g_pending.on = false;  // a store entry: the game's own put
    return;
  }
  if (al::FindSidePut(base, out, logo)) ctx.r3.u64 = 1;
}
// When on the first-logo notices are not posted (state 7 still moves to 8, which the next hook answers).
REX_HOOK_RAW(sub_833705F0) {
  if (wwe2k14::arena_logo_ext::Enabled()) return;  // SKIP-ORIGINAL: 53080 ("only 2 ... other sizes cannot be used") is not true when on
  __imp__sub_833705F0(ctx, base);
}
REX_HOOK_RAW(sub_83370660) {
  if (wwe2k14::arena_logo_ext::Enabled()) return;  // SKIP-ORIGINAL: 53081 ("only 8 ... other sizes cannot be used") is not true when on
  __imp__sub_83370660(ctx, base);
}
// State 8 waits on those notices' answer; when on it is the YES (state 11, the apply).
REX_HOOK_RAW(sub_83370388) {
  namespace al = wwe2k14::arena_logo_ext;
  if (al::Enabled()) {
    al::St32(base, ctx.r3.u32 + al::kPageState, al::kStateApply);
    return;  // SKIP-ORIGINAL: no notice was posted (the two hooks above), so there is no answer to wait for
  }
  __imp__sub_83370388(ctx, base);
}
// WRAP: a side put's paint record takes the tag as its picture number (kind 26 only; r21 is a sentinel only for a side put).
REX_HOOK_RAW(sub_822A3450) {
  namespace al = wwe2k14::arena_logo_ext;
  uint16_t tag;
  if (al::Enabled() && (ctx.r6.u32 & 0xFF) == al::kKindPaint && (ctx.r7.u32 & 0xFFFF) < 0x100 && al::IsSentinel(ctx.r7.u32) &&
      al::PendingTag(tag))
    ctx.r7.u64 = tag;
  __imp__sub_822A3450(ctx, base);
}
// WRAP: a side put sets no used word (r6 = 0: the game's put branch +0x130 skipped) and the record it numbered takes the tag.
REX_HOOK_RAW(sub_822AF910) {
  namespace al = wwe2k14::arena_logo_ext;
  uint16_t tag;
  if (!al::Enabled() || !al::IsSentinel(ctx.r5.u32) || !al::PendingTag(tag)) return __imp__sub_822AF910(ctx, base);
  const uint32_t data = ctx.r3.u32;
  ctx.r6.u64 = 0;
  __imp__sub_822AF910(ctx, base);
  al::TagNumbered(base, data, tag);
}
// A side put goes into the index; the game's put would write descriptor / palette / pixels for a number past the store's 8.
REX_HOOK_RAW(sub_822A1458) {
  namespace al = wwe2k14::arena_logo_ext;
  if (al::Enabled() && al::IsSentinel(ctx.r5.u32)) {
    al::PutPending(base, ctx.r4.u32, uint8_t(ctx.r6.u32), ctx.r7.u32 == 1);
    return;  // SKIP-ORIGINAL: number r21 is a sentinel (>= 0xE8): the store has 8 entries, the index holds this one
  }
  __imp__sub_822A1458(ctx, base);
}
// A tagged kind-26 record's picture from the index; every other record runs the original (its guard +0x40 skips numbers >= 10).
REX_HOOK_RAW(sub_822AFAF8) {
  namespace al = wwe2k14::arena_logo_ext;
  const uint32_t data = ctx.r3.u32, rec = ctx.r4.u32, holder = ctx.r5.u32;
  if (al::Enabled() && rec && holder && al::Ld8(base, rec + al::kRecordKind) == al::kKindPaint &&
      al::IsTag(al::Ld16(base, rec + al::kRecordNumber))) {
    al::DrawSide(ctx, base, data, rec);
    ctx.r3.u64 = data;
    return;  // SKIP-ORIGINAL: the game's reader skips a number >= 10; the index holds this record's picture
  }
  __imp__sub_822AFAF8(ctx, base);
}
