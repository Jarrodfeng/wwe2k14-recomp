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
#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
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

// hooks: rig_cadence_glue.hooks.cpp
