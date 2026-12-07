// camera_cut_hold.hooks.cpp: the strong definitions of camera_cut_hold.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of camera_cut_hold.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "camera_cut_hold.h"

//@ hook_units: mark replaces=1 wrap=0 lines=51
REX_HOOK_RAW(sub_825B69E0) {
  namespace cc = wwe2k14::camera_cut;
  // S115 ENTRSYNC review: g_lever_began, not g_lever_scene: a scene the rate rule moved to the game's 30 steps its camera time by 2 from the parity it
  // reached at 60, so on an odd one every cut's halfway frame would show (lever_scene.h).
  const bool lever = wwe2k14::g_lever_began.load(std::memory_order_relaxed);
  const uint32_t gw = wwe2k14::step_rate::g_game_word.load(std::memory_order_relaxed);
  const int32_t hz = wwe2k14::step_rate::g_applied_hz.load(std::memory_order_relaxed);
  if (!REXCVAR_GET(wwe2k14_fix_camera_cut) || !cc::GameShowsEvenFramesOnly(lever, gw, hz)) {
    __imp__sub_825B69E0(ctx, base);
    return;
  }
  const uint32_t cam = ctx.r3.u32;
  const uint32_t pending = cc::U32(base, cam + 2308), animated = cc::U32(base, cam + 1440), key = cc::U32(base, cam + 1504);
  cc::Pose before;
  cc::SavePose(base, cam, before);
  const float prev[3] = {cc::F32(base, cam + 528), cc::F32(base, cam + 532), cc::F32(base, cam + 536)};
  cc::t_ahead = cc::Ahead{};
  cc::t_ahead.player = cam + 1488;  // arm: the eye channel player's node-0 sample reads the four evens (camera_cut_ahead.h SampleAhead)
  __imp__sub_825B69E0(ctx, base);
  const cc::Ahead ahead = cc::t_ahead;
  cc::t_ahead = cc::Ahead{};
  const float t = cc::F32(base, cam + 336);
  const float now[3] = {cc::F32(base, cam + 528), cc::F32(base, cam + 532), cc::F32(base, cam + 536)};
  const bool steady = pending == 0 && animated != 0 && cc::U32(base, cam + 1440) != 0 && cc::U32(base, cam + 1504) == key;
  const bool read = ahead.have && std::fabs(ahead.t - t) < 1.0e-3f;
  // Counted: odd updates at which the eye channel player stands at the camera time. +336 is the smaller of the player's frame +1544 ([player +56])
  // and its motion length +1552 ([player +64]) (sub_825B69E0 +418..+454): past the end the time is clamped and the player's sample is not at it.
  if (steady && t - 2.0f * std::floor(t * 0.5f) > 0.0f && std::fabs(cc::F32(base, cam + 1544) - t) < 1.0e-3f) {
    cc::g_odd.fetch_add(1, std::memory_order_relaxed);
    if (read) cc::g_odd_read.fetch_add(1, std::memory_order_relaxed);
  }
  std::lock_guard<std::mutex> lock(cc::g_mutex);
  cc::Slot& slot = cc::SlotOf(cam);
  if (steady && cc::HoldOdd(t, slot.pose_t, prev, now, read ? ahead.ev : nullptr)) {
    const bool jumped = cc::HoldAtCut(t, slot.pose_t, prev, now);
    cc::RestorePose(base, cam, before);  // slot.pose_t stays: the fields hold that pose again
    const uint64_t n = cc::g_held.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n <= 20 || n % 500 == 0) {
      float d2 = 0.0f;
      for (int i = 0; i < 3; ++i) d2 += (now[i] - prev[i]) * (now[i] - prev[i]);
      REXLOG_INFO("[wwe2k14][camcut] frame {}: camera 0x{:08X} motion time {:.2f}: {} (the eye moved {:.0f} units from the pose shown at "
                  "time {:.2f}): that pose kept (hold #{}; the evens read on {} of {} odd updates{})",
                  wwe2k14::g_guest_frame.load(std::memory_order_relaxed), cam, t,
                  jumped ? "the in-between frame of a cut" : "a cut beside it (the odd key overshoots the cut)", std::sqrt(d2), slot.pose_t, n,
                  cc::g_odd_read.load(std::memory_order_relaxed), cc::g_odd.load(std::memory_order_relaxed),
                  n == 20 ? "; later holds: every 500th line" : "");
    }
    return;
  }
  slot.pose_t = t;
}
