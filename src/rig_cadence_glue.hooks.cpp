// rig_cadence_glue.hooks.cpp: the strong definitions of rig_cadence_glue.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of rig_cadence_glue.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "rig_cadence_glue.h"

//@ hook_units: mark replaces=1 wrap=0 lines=41
REX_HOOK_RAW(sub_82417720) {
  namespace rc = wwe2k14::rig_cadence;
  const uint32_t task = ctx.r3.u32;
  const bool lever = wwe2k14::g_lever_scene.load(std::memory_order_relaxed);
  const uint32_t gw = wwe2k14::step_rate::g_game_word.load(std::memory_order_relaxed);
  const int32_t hz = wwe2k14::step_rate::g_applied_hz.load(std::memory_order_relaxed);
  if (!REXCVAR_GET(wwe2k14_fix_rig_cadence) || !wwe2k14::camera_cut::GameShowsEvenFramesOnly(lever, gw, hz) || task < 0x10000u + rc::kTaskOffset ||
      rc::U32(base, task - rc::kTaskOffset) != rc::kMotionRigVtable) {
    __imp__sub_82417720(ctx, base);
    return;
  }
  const uint32_t obj = task - rc::kTaskOffset;
  bool run = false;
  {
    std::lock_guard<std::mutex> lock(rc::g_mutex);
    run = rc::RunNow(rc::g_phase[obj]);
  }
  if (!run) {
    rc::g_skips.fetch_add(1, std::memory_order_relaxed);
    return;   // SKIP-ORIGINAL: the in-between update of a 30 fps scene: the console's task does not run (FRONTROW2B; the runner sub_82C302A0 reads no result; [task + 8] keeps its last value)
  }
  const uint64_t n = rc::g_runs.fetch_add(1, std::memory_order_relaxed) + 1;
  {
    rc::Doubling doubling;
    __imp__sub_82417720(ctx, base);
  }
  if (n <= 4 || n % 3000 == 0)
    REXLOG_INFO("[wwe2k14][rigcadence] frame {}: light rig 0x{:08X} stepped at the console's 30 fps cadence (runs {}, skipped {}, player advances "
                "doubled {})",
                wwe2k14::g_guest_frame.load(std::memory_order_relaxed), obj, n, rc::g_skips.load(std::memory_order_relaxed),
                rc::g_doubled.load(std::memory_order_relaxed));
}

REX_HOOK_RAW(sub_823E3F08) {
  namespace rc = wwe2k14::rig_cadence;
  if (rc::t_doubling && ctx.r3.u32 >= 0x10000u && rc::U32(base, ctx.r3.u32) == rc::kRigPlayerVtable) {
    ctx.f1.f64 = rc::AdvanceStep(ctx.f1.f64);
    rc::g_doubled.fetch_add(1, std::memory_order_relaxed);
  }
  __imp__sub_823E3F08(ctx, base);
}
