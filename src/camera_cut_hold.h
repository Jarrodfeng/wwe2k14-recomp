// S112 CUTGLITCH (docs\research\s112\CUTGLITCH.md): the game glue of the camera cut hold (the rule and its evidence: camera_cut_hold_core.h).
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
//
// The hook wraps Camera01's per-update motion step sub_825B69E0 (vtable 0x8201EF40 slot 25; the shown entrance / scene camera and the entrance
// variant share it). After the original, in a scene the game would run at 30 (GameShowsEvenFramesOnly), when the camera time is not an even frame
// and the eye jumped farther than a real move, or (S112 CUTSTUTTER3) a cut lies among the four even frames around it (HoldOdd; the evens are read
// one frame ahead by camera_cut_ahead.h SampleAhead), the pose fields the step wrote are put back to the pose shown last: the FOV animator
// +304..+323, the node position and Euler copies +528..+623 and the quaternion +2336..+2351. The matrix build that follows (sub_825B6F20: the
// quaternion +2336, the position +560 / +568; the FOV +304 through sub_823FCA00) then builds the old shot's view, as the console shows it for that
// update. The time +336, the channel players and every other field keep the game's values, so the next even frame shows the new shot on time.
// Skipped (the game's own step stands): a pending motion start (+2308, a new shot from frame 0), a camera that is not animated (+1440 == 0: the base
// command stream sub_823FB8E0), a motion key change (+1504). Matches (the game's own 60) are never touched. --wwe2k14_fix_camera_cut=false: off.
#pragma once

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include <atomic>
#include <bit>
#include <cstdint>
#include <cstring>
#include <mutex>

#include "camera_cut_ahead.h"  // t_ahead: the four evens around an odd time (S112 CUTSTUTTER3)
#include "camera_cut_hold_core.h"
#include "decode_probe.h"  // GuestPtr
#include "frame_stats.h"   // g_guest_frame
#include "lever_scene.h"   // g_lever_scene
#include "step_rate.h"     // g_game_word, g_applied_hz

REXCVAR_DECLARE(bool, wwe2k14_fix_camera_cut);

REX_EXTERN(__imp__sub_825B69E0);

namespace wwe2k14::camera_cut {

inline uint32_t U32(uint8_t* base, uint32_t a) {
  uint32_t be;
  std::memcpy(&be, decode_probe::GuestPtr(base, a), 4);
  return std::byteswap(be);
}
inline float F32(uint8_t* base, uint32_t a) { return std::bit_cast<float>(U32(base, a)); }

// The pose fields Camera01's step writes (q branches sub_825B69E0 +36C..+3DC, +424..+440).
struct Pose {
  uint8_t fov[20];        // +304..+323
  uint8_t pos_euler[96];  // +528..+623: three copies of the node position, three of the Euler angles
  uint8_t quat[16];       // +2336..+2351
};
inline void SavePose(uint8_t* base, uint32_t cam, Pose& p) {
  std::memcpy(p.fov, decode_probe::GuestPtr(base, cam + 304), sizeof p.fov);
  std::memcpy(p.pos_euler, decode_probe::GuestPtr(base, cam + 528), sizeof p.pos_euler);
  std::memcpy(p.quat, decode_probe::GuestPtr(base, cam + 2336), sizeof p.quat);
}
inline void RestorePose(uint8_t* base, uint32_t cam, const Pose& p) {
  std::memcpy(const_cast<uint8_t*>(decode_probe::GuestPtr(base, cam + 304)), p.fov, sizeof p.fov);
  std::memcpy(const_cast<uint8_t*>(decode_probe::GuestPtr(base, cam + 528)), p.pos_euler, sizeof p.pos_euler);
  std::memcpy(const_cast<uint8_t*>(decode_probe::GuestPtr(base, cam + 2336)), p.quat, sizeof p.quat);
}

// The motion time of the pose each camera's fields hold (a held update keeps the older time). A few cameras step a frame: 8 slots, round robin.
struct Slot {
  uint32_t cam = 0;
  float pose_t = -1.0f;
};
inline std::mutex g_mutex;
inline Slot g_slots[8];
inline uint32_t g_next_slot = 0;
inline Slot& SlotOf(uint32_t cam) {
  for (Slot& s : g_slots) {
    if (s.cam == cam) return s;
  }
  Slot& s = g_slots[g_next_slot++ % 8];
  s = Slot{cam, -1.0f};
  return s;
}

inline std::atomic<uint64_t> g_held{0};
// S112 CUTSTUTTER3: odd updates in the gate, and how many had the four evens read (camera_cut_ahead.h). A gap means the eye was not sampled through
// the hooked samplers at the player's own frame; the eye-only rule then stands for that update.
inline std::atomic<uint64_t> g_odd{0}, g_odd_read{0};

}  // namespace wwe2k14::camera_cut

REX_HOOK_RAW(sub_825B69E0) {
  namespace cc = wwe2k14::camera_cut;
  const bool lever = wwe2k14::g_lever_scene.load(std::memory_order_relaxed);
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
