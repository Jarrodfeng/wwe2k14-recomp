// seat_gaps.hooks.cpp: the strong definitions of seat_gaps.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of seat_gaps.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "seat_gaps.h"

//@ hook_units: mark replaces=1 wrap=0 lines=39
// SKIP-ORIGINAL: a gap seat of the frame answers "loaded" (1); every other id runs the original (the table 0x835DE760)
REX_HOOK_RAW(sub_822C0AD0) {
  if (wwe2k14::seat_gaps::CompactOf(ctx.r3.u32) >= 0) {
    wwe2k14::seat_gaps::SayOnce(wwe2k14::seat_gaps::g_said_flag, "load flag (sub_822C0AD0)", ctx.r3.u32, 1);
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_822C0AD0(ctx, base);
}

// SKIP-ORIGINAL: a gap seat of the frame answers its compact index (235 + its rank); every other id runs the original (the list 0x82006A00)
REX_HOOK_RAW(sub_822C0B18) {
  if (const int c = wwe2k14::seat_gaps::CompactOf(ctx.r3.u32); c >= 0) {
    wwe2k14::seat_gaps::SayOnce(wwe2k14::seat_gaps::g_said_compact, "compact index (sub_822C0B18)", ctx.r3.u32, c);
    ctx.r3.u64 = uint64_t(c);
    return;
  }
  __imp__sub_822C0B18(ctx, base);
}

// SKIP-ORIGINAL: a gap seat's crowd-sign picture r5 is in the shared block 335 (the file offset); every other id (r4) runs the original
REX_HOOK_RAW(sub_8290BF80) {
  if (wwe2k14::seat_gaps::CompactOf(ctx.r4.u32) >= 0) {
    ctx.r3.u64 = wwe2k14::seat_gaps::SignOffset(ctx.r5.u32);
    wwe2k14::seat_gaps::SayOnce(wwe2k14::seat_gaps::g_said_sign, "crowd-sign offset (sub_8290BF80)", ctx.r4.u32, int64_t(ctx.r3.u64));
    return;
  }
  __imp__sub_8290BF80(ctx, base);
}

// SKIP-ORIGINAL: the same in the save manager's buffer (+ 1790648); every other id runs the original
REX_HOOK_RAW(sub_8290BF18) {
  if (wwe2k14::seat_gaps::CompactOf(ctx.r4.u32) >= 0) {
    ctx.r3.u64 = wwe2k14::seat_gaps::SignOffset(ctx.r5.u32) + wwe2k14::seat_gaps::kSignPayload;
    wwe2k14::seat_gaps::SayOnce(wwe2k14::seat_gaps::g_said_sign, "crowd-sign offset (sub_8290BF18)", ctx.r4.u32, int64_t(ctx.r3.u64));
    return;
  }
  __imp__sub_8290BF18(ctx, base);
}
