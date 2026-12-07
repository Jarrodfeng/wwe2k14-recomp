// load_turbo.hooks.cpp: the strong definitions of load_turbo.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of load_turbo.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "load_turbo.h"

//@ hook_units: mark replaces=1 wrap=0 lines=41
REX_EXTERN(__imp__sub_82BBEC18);
// SKIP-ORIGINAL: a frozen scene holds the pose, and in a turbo window an animation step inside its 60 Hz slot is held (the last pose stays); every other step runs the original
REX_HOOK_RAW(sub_82BBEC18) {
  using namespace wwe2k14;
  if (g_ui_anim_hold().load(std::memory_order_relaxed)) return;  // Session 36: frozen scene, hold the pose
  // S110 DETLOADS: under det + fast replay loads every step runs (guest speed), no host-time throttle.
  if (!g_load_turbo_active_flag().load(std::memory_order_relaxed) || !REXCVAR_GET(wwe2k14_load_turbo_ui_real_time) ||
      !det_loads::UiThrottleApplies()) {
    if (g_ui_anim_throttle.dirty.exchange(false, std::memory_order_relaxed)) {
      std::lock_guard<std::mutex> lock(g_ui_anim_throttle.mutex);
      if (g_ui_anim_throttle.allowed || g_ui_anim_throttle.skipped) {
        REXLOG_INFO("[wwe2k14][turbo] ui animation steps in the last window: {} run, {} held", g_ui_anim_throttle.allowed,
                    g_ui_anim_throttle.skipped);
      }
      g_ui_anim_throttle.last.clear();
      g_ui_anim_throttle.allowed = g_ui_anim_throttle.skipped = 0;
    }
    __imp__sub_82BBEC18(ctx, base);
    return;
  }
  const uint32_t anim = ctx.r3.u32;
  const auto now = std::chrono::steady_clock::now();
  {
    std::lock_guard<std::mutex> lock(g_ui_anim_throttle.mutex);
    auto it = g_ui_anim_throttle.last.find(anim);
    if (it != g_ui_anim_throttle.last.end()) {
      const auto due = it->second + std::chrono::microseconds(16667);
      if (now < due) {
        ++g_ui_anim_throttle.skipped;
        return;  // hold the last pose
      }
      // Keep the 60 Hz grid (no drift); restart it after a long gap.
      it->second = (now - due) < std::chrono::milliseconds(50) ? due : now;
    } else {
      g_ui_anim_throttle.last.emplace(anim, now);
      g_ui_anim_throttle.dirty.store(true, std::memory_order_relaxed);
    }
    ++g_ui_anim_throttle.allowed;
  }
  __imp__sub_82BBEC18(ctx, base);
}
