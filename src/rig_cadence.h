// S112 FRONTROW (docs\research\s112\FRONTROW2B.md): the entrance's motion light rig at the console's 30 fps cadence while our entrance steps at 60.
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
//
// What the game does: the motion light rig (object vtable 0x8201295C) runs one task a game update, sub_82417720 (this = object + 32), which calls slot 11
// (sub_8241AF58) for tracks 0..16: a pending cue starts the track's motion player (object + 8992 + 336 i, player vtable 0x82012900) at time 0, then the
// SAME call advances it through the shared player advance sub_823E3F08 by the global per-update step [0x8392DC74] (60 / fps: 1 at the frame-rate word 60,
// 2 at 30) and writes the track's rows (position, rotation, tint) that the light objects (the stage page's pools, the light sets) copy. On the 360 an
// entrance runs at 30 (the halve at 0x82331778): the task runs once per 1/30 s and steps 2, so a cue writes its rows at times 2, 4, 6 ... Under our scene
// lever the word stays 60: the task runs every 1/60 s and steps 1, so every 1/60 s key is written; CM Punk's pool tracks sweep on one parity of their keys
// and the floor crowd's front row flickers (FRONTROW runs 7493 / 7494).
//
// The rule (the console's cadence, exact by construction: the game's own code does the starting, stepping, looping and events): in a scene the game would
// run at 30 (camera_cut::GameShowsEvenFramesOnly), the task runs on every second update with the player advance doubled (step 2), and is skipped
// entirely on the update between. A pending cue start does NOT move that cadence: it waits for the next running update (at most 1/60 s), where the game
// starts it at 0 and steps it to 2, as the console does at its next 30 fps update. (FRONTROW2B review: forcing a run for a start stepped every OTHER
// track of the object 2 more frames, so each start that landed on an in-between update put the rig 1/30 s ahead of the console's clock.) Pure: no game,
// SDK or renderer includes (the game glue is rig_cadence_glue.h; the offline unit tools\scene\rig_cadence_unit.cpp).
#pragma once
#include <cstdint>

namespace wwe2k14::rig_cadence {

inline constexpr uint32_t kMotionRigVtable = 0x8201295Cu;   // the rig object's vtable (slot 11 +44 = sub_8241AF58, slot 13 +52 = sub_8241B6B0)
inline constexpr uint32_t kRigPlayerVtable = 0x82012900u;   // its tracks' motion players (made by sub_8241AB00; slot 14 +56 = sub_823E3F08)
inline constexpr uint32_t kTaskOffset = 32;                 // sub_82417720 receives this = object + 32

// TEST ONLY (tools\scene\rig_cadence_unit.cpp): 1 = a pending start forces a run on the in-between update (the drift the review found); 2 = the
// advance is not doubled. Never set outside the unit.
inline int g_plant = 0;

// One rig object's cadence: whether the task ran at its last update.
struct Phase {
  bool seen = false;
  bool ran_last = false;
};

// This update's decision for one rig object. True = run the task (with the doubled advance); false = skip it (nothing of the rig changes).
// start_pending is read only by the unit's planted twin (g_plant 1); the glue passes nothing.
inline bool RunNow(Phase& p, bool start_pending = false) {
  const bool forced = start_pending && g_plant == 1;
  const bool run = forced || !p.seen || !p.ran_last;
  p.seen = true;
  p.ran_last = run;
  return run;
}

// The step a rig player advances by inside a running task: the console's 30 fps step (twice the 60 step).
inline double AdvanceStep(double game_step) { return g_plant == 2 ? game_step : 2.0 * game_step; }

}  // namespace wwe2k14::rig_cadence
