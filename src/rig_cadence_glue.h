// S112 FRONTROW (docs\research\s112\FRONTROW2B.md): the game glue of the motion light rig's 30 fps cadence (the rule and its evidence: rig_cadence.h).
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
//
// Two hooks:
//  * the light-set object's per-update task sub_82417720 (this = object + 32): for the MOTION rig (object word +0 == 0x8201295C) in a scene the game would
//    run at 30, RunNow decides per object: skip the task (no call: rows, players and events untouched), or run it with the thread-local `t_doubling` set;
//  * the shared motion player advance sub_823E3F08 (slot 14 of every player class): while `t_doubling` is set on this thread and the player is a rig
//    player (word +0 == 0x82012900), f1 (the step, [0x8392DC74]) is doubled before the game's own code runs. Every other call is exactly the game's.
// --wwe2k14_fix_rig_cadence=false: off.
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
#include <unordered_map>

#include "camera_cut_hold_core.h"   // camera_cut::GameShowsEvenFramesOnly
#include "decode_probe.h"           // GuestPtr
#include "frame_stats.h"            // g_guest_frame
#include "lever_scene.h"            // g_lever_scene
#include "rig_cadence.h"
#include "step_rate.h"              // g_game_word, g_applied_hz

REXCVAR_DECLARE(bool, wwe2k14_fix_rig_cadence);

REX_EXTERN(__imp__sub_82417720);
REX_EXTERN(__imp__sub_823E3F08);

namespace wwe2k14::rig_cadence {

inline uint32_t U32(uint8_t* base, uint32_t a) {
  uint32_t be;
  std::memcpy(&be, decode_probe::GuestPtr(base, a), 4);
  return std::byteswap(be);
}

inline thread_local bool t_doubling = false;   // set only around a running rig task (this thread)
struct Doubling {   // set for the one task call; cleared on every way out of it
  Doubling() { t_doubling = true; }
  ~Doubling() { t_doubling = false; }
  Doubling(const Doubling&) = delete;
  Doubling& operator=(const Doubling&) = delete;
};

// The cadence of each rig object, by guest address, never evicted (one entry per rig object the game ever runs: group 11 holds about a hundred
// light-set tasks). An evicted ACTIVE rig would come back as new and run two updates in a row (2 frames ahead of the console's clock). A freed
// object's address reused by a new rig inherits only the run / skip phase, which carries no rig state.
inline std::mutex g_mutex;
inline std::unordered_map<uint32_t, Phase> g_phase;

inline std::atomic<uint64_t> g_runs{0}, g_skips{0}, g_doubled{0};

}  // namespace wwe2k14::rig_cadence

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
    return;   // the in-between update: the console's task does not run (the runner sub_82C302A0 reads no result; [task + 8] keeps its last value)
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
