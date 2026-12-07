// step_rate.hooks.cpp: the strong definitions of step_rate.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of step_rate.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "step_rate.h"

//@ hook_units: mark replaces=1 wrap=0 lines=15
// Session 83 (GitHub #63, config/timing_hooks.toml): sub_82AB6268's timed cue fires only when now == target, and at
// step 30 (word kept at 60, each update 2 units) now can jump over the target. Here "reached this update" counts as
// equal: 0 <= now - target < units per update (2 at step 30). At the game's own rates the window is 1 = the original
// test, so nothing changes there. r11 (now) is reloaded right after the compare on both paths.
void wwe2k14_timed_cue_reach(PPCRegister& r9, PPCRegister& r11) {
  const uint32_t keep = wwe2k14::step_rate::g_effective_rate.load(std::memory_order_relaxed);
  if (keep == 0 || keep >= 60) return;
  const uint32_t units = (60 + keep - 1) / keep;  // 2 at 30
  const uint32_t target = r9.u32, now = r11.u32;
  if (now != target && now > target && now - target < units) r11.u64 = target;
}

REX_HOOK_RAW(sub_82BB6BB0) { wwe2k14::step_rate::Wrap(__imp__sub_82BB6BB0, ctx, base); }
REX_HOOK_RAW(sub_82BB6D50) { wwe2k14::step_rate::Wrap(__imp__sub_82BB6D50, ctx, base); }
REX_HOOK_RAW(sub_82BB6DF0) { wwe2k14::step_rate::Wrap(__imp__sub_82BB6DF0, ctx, base); }
