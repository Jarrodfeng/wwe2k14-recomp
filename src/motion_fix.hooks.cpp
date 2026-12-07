// motion_fix.hooks.cpp: the strong definitions of motion_fix.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of motion_fix.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "motion_fix.h"

//@ hook_units: mark replaces=1 wrap=0 lines=18
// TWICE-ORIGINAL: SampleAhead and Sample re-run the sampler at even frames into guest-stack scratch (a private cursor copy, the cache slot put back); the game's own sample runs once
REX_HOOK_RAW(sub_823D91C8) {
  wwe2k14::camera_cut::SampleAhead<__imp__sub_823D91C8, true>(ctx, base);
  if (!REXCVAR_GET(wwe2k14_fix_secondary_motion) || !wwe2k14::motion_fix::ConsoleShowsEvenFramesOnly()) {
    __imp__sub_823D91C8(ctx, base);
    return;
  }
  wwe2k14::motion_fix::Sample<__imp__sub_823D91C8, true>(ctx, base);
}
// TWICE-ORIGINAL: SampleAhead and Sample re-run the sampler at even frames into guest-stack scratch (a private cursor copy, the cache slot put back); the game's own sample runs once
REX_HOOK_RAW(sub_823D9608) {
  wwe2k14::camera_cut::SampleAhead<__imp__sub_823D9608, false>(ctx, base);
  if (!REXCVAR_GET(wwe2k14_fix_secondary_motion) || !wwe2k14::motion_fix::ConsoleShowsEvenFramesOnly()) {
    __imp__sub_823D9608(ctx, base);
    return;
  }
  wwe2k14::motion_fix::Sample<__imp__sub_823D9608, false>(ctx, base);
}
