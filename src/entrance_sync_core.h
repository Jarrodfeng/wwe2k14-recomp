// wwe2k14 - S115 ENTRSYNC (docs\research\s115\ENTRSYNC.md; Android players: "audio desync at times"): one clock for an entrance on a device that
// cannot hold our 60. Pure: no game or SDK includes (the offline unit tools\tests\entrance_sync_unit.cpp runs simulated entrances through it).
//
// What the game's code does [C]: an entrance's choreography runs on game time only. The cue clock is the motion camera's time, +[0x8392DC74] (the tick
// scale: 1.0 at the word 60, 2.0 at 30) once per update (sub_823FB8E0 +260); a cue ends when trunc(that time) reaches its length (sub_8233DFC8 ->
// sub_82326858); the event list starts and stops on the same clock. The theme is posted once (the music cue's start, unit 1344) and never read back;
// the tron is Bink on a wall timer (sub_8359FBD0). Nothing re-syncs them. The 360 ran entrances at its own 30 (the halve call at 0x82331778), which it
// held; our 60 fps entrance (wwe2k14_entrance_60fps) asks for 60, and a phone that shows 54 puts the choreography 1 s behind the music per 10 s.
//
// The clock owner here is the WALL (music and tron already follow it); the picture follows it by the game's own variable step, its 30 fps mode: each
// update then advances 2 ticks, and a frame late by less than one vblank costs nothing. Rule: a scene starts at 60 when our lever asks for it, unless an
// earlier scene of this run fell behind (then it starts at the game's 30: the halve runs). While a scene runs at 60, the time the game's 30 would have
// absorbed is kept as a level from the entrance's own start on (OnBegin; S115 ENTR30): each frame's lateness, counted up to one extra vblank (a longer
// stall loses time at 30 as well), an early frame giving back what a late one took, never below 0; once that passes kDriftBoundS
// the glue writes the halve's seven words (sub_82BB6D50's 60 -> 30 branch, kHalve30 below) at the end of that frame. The run remembers it (later
// scenes start at 30) only when the device's SUSTAINED rate at 60 is under kHoldBelowFps (SteadyFps: frames up to one vblank late, the first
// second left out; the main session's decision, 2026-12-07): a phone that holds 60 but drifted through hitches (first-session pipeline builds, a
// streaming start) switches that scene only, and the next one starts at 60 again. Lost
// time is never caught up (the game has no catch-up): the picture stays at most about kDriftBoundS + one frame behind from late frames, plus what
// stalls longer than 33.3 ms lose (which no rate prevents), and after the switch only frames longer than 33.3 ms add (the 360's own rule at 30).
#pragma once

#include <cstdint>
#include <cstring>

namespace wwe2k14::entrance_sync {

// The timing block (docs/systems/frame_pacing.md; db video_timing_block).
inline constexpr uint32_t kBlock = 0x8392DC38;
inline constexpr uint32_t kOffWord = 0x08;       // 0x8392DC40 the frame-rate word
inline constexpr uint32_t kOffStepS = 0x1C;      // 0x8392DC54 seconds per update
inline constexpr uint32_t kOffTick = 0x3C;       // 0x8392DC74 the tick scale (60 / rate)

// The halve's stores, in its order (q branches sub_82BB6D50 [C tool], the word-60 branch: +80 .. +98).
struct HalveWrite {
  uint32_t off;
  bool f32;
  float f;
  uint32_t u;
  uint32_t Bits() const {
    if (!f32) return u;
    uint32_t v;
    std::memcpy(&v, &f, 4);
    return v;
  }
};
inline constexpr HalveWrite kHalve30[7] = {
    {0x24, true, 1000.0f / 30.0f, 0},  // 0x8392DC5C ms per update 33.333332
    {0x28, false, 0.0f, 33},           // 0x8392DC60 ms per update (int)
    {0x1C, true, 1.0f / 30.0f, 0},     // 0x8392DC54 seconds per update
    {0x08, false, 0.0f, 30},           // 0x8392DC40 the word
    {0x40, true, 0.5f, 0},             // 0x8392DC78 rate / 60
    {0x3C, true, 2.0f, 0},             // 0x8392DC74 tick scale
    {0x20, true, 30.0f, 0},            // 0x8392DC58 rate
};

inline constexpr double kThirtyS = 1.0 / 30.0;   // a frame at the game's 30: lateness up to here is what 30 absorbs
inline constexpr double kDriftBoundS = 0.1;      // the time 30 would have saved, summed over the scene at 60: past this, switch
inline constexpr double kSettleS = 1.0;          // the scene's first second (its streaming start) is left out of the sustained rate
inline constexpr double kHoldBelowFps = 57.0;    // a sustained rate under this at the switch: later scenes of the run start at 30

enum class Start : uint8_t { kSixty, kThirtyHeld, kThirtyOwn };  // our 60; the game's 30 because an earlier scene fell behind; the game's 30 (lever off)

struct Clock {
  bool hold30 = false;  // the run: an earlier scene fell behind at 60, every later one starts at the game's 30
  // the scene (OnStart resets these)
  bool open = false;
  bool at60 = false;
  bool switched = false;
  Start start = Start::kThirtyOwn;
  uint64_t frames = 0, frames60 = 0;
  double wall_s = 0.0, picture_s = 0.0;
  double wall60_s = 0.0;
  double absorbable_s = 0.0;  // at 60: the lateness the game's 30 would have absorbed
  double drift_at_switch_s = 0.0, max_drift_s = 0.0;
  // at 60, frames no more than one vblank of 30 late (a longer one is a hitch, not the device's rate): after the first second, and inside it
  uint64_t steady_frames = 0, early_frames = 0;
  double steady_wall_s = 0.0, early_wall_s = 0.0;
  double steady_fps_at_switch = 0.0;
  bool held_learned = false;  // this scene's switch set hold30
  bool began = false;         // S115 ENTR30 review: the entrance's own clock has started (OnBegin); frames before it are not counted
  uint64_t frames_before = 0;  // presented frames from the scene start to OnBegin (the loading card our start wait holds up)
};

// The device's sustained rate at 60 so far: the frames after the first second, or (a switch inside the first second) the first second's; hitch
// frames (over 1/30 s) are left out of both. 0 = no such frame (every frame a hitch: slower than 30).
inline double SteadyFps(const Clock& c) {
  if (c.steady_frames && c.steady_wall_s > 0.0) return double(c.steady_frames) / c.steady_wall_s;
  if (c.early_frames && c.early_wall_s > 0.0) return double(c.early_frames) / c.early_wall_s;
  return 0.0;
}

// The scene start (the halve call at 0x82331778, before it runs). lever = our 60 fps entrance, follow = this rule on. True = skip the halve (60).
inline bool OnStart(Clock& c, bool lever, bool follow) {
  const bool hold = c.hold30;
  c = Clock{};
  c.hold30 = hold;
  c.open = true;
  c.at60 = lever && !(follow && hold);
  c.start = c.at60 ? Start::kSixty : lever ? Start::kThirtyHeld : Start::kThirtyOwn;
  return c.at60;
}

// One presented frame while a scene is open. dt_s = wall time since the previous presented frame; step_s = the game's step of the update it shows
// (block +0x1C); own60 = the block holds the game's own unscaled 60 (word 60, tick scale 1.0: no step rate of ours), the only state the halve's words
// may replace. True = switch now: the caller writes kHalve30 before the end-of-frame code reads the word.
inline bool OnFrame(Clock& c, double dt_s, double step_s, bool own60, bool follow) {
  if (!c.open) return false;
  if (!c.began) {
    ++c.frames_before;
    return false;
  }
  if (!(dt_s > 0.0)) dt_s = 0.0;
  ++c.frames;
  c.wall_s += dt_s;
  c.picture_s += step_s;
  const double drift = c.wall_s - c.picture_s;
  if (drift > c.max_drift_s) c.max_drift_s = drift;
  if (!c.at60) return false;
  ++c.frames60;
  c.wall60_s += dt_s;
  if (dt_s <= kThirtyS) {
    if (c.wall_s - dt_s >= kSettleS) {
      ++c.steady_frames;
      c.steady_wall_s += dt_s;
    } else {
      ++c.early_frames;
      c.early_wall_s += dt_s;
    }
  }
  // S115 ENTR30 (v0.5.4.1: "entrances stuck on 30fps"): SIGNED, floored at 0. dt is read on the game's render thread (a wake, not the display's
  // vblank), so a device that holds 60 still shows uneven pairs (say 15.9 / 17.4 ms) around the step; summing only the late halves counted that jitter as drift and switched
  // every entrance of a 60 fps phone to 30 a few seconds in. An early frame gives back what the late one before it took; nothing is banked below
  // 0 (running ahead is no credit for later lateness). A device below 60 sums its real deficit, as before.
  const double late = (dt_s < kThirtyS ? dt_s : kThirtyS) - step_s;
  c.absorbable_s += late;
  if (c.absorbable_s < 0.0) c.absorbable_s = 0.0;
  if (!follow || !own60 || c.absorbable_s <= kDriftBoundS) return false;
  c.at60 = false;
  c.switched = true;
  c.steady_fps_at_switch = SteadyFps(c);
  c.held_learned = c.steady_fps_at_switch < kHoldBelowFps;  // 0 (all hitches) included
  if (c.held_learned) c.hold30 = true;
  c.drift_at_switch_s = drift;
  return true;
}

// S115 ENTR30 review: the entrance's own clock starts: its part's first update (sub_8232E1E8 -> slot 4 sub_8232E728: the bank's entrance controller,
// the fade from black, part +124 = 1). The theme, the tron and the choreography run on that controller's cue clock, so the frames before it (from
// the sequence ctor's halve call, where OnStart runs: the loading card that src\scene_start_wait_hooks.h holds up while our scene loads, often slow)
// have nothing to fall behind. Once per scene: a later part's start in the same scene does not restart the count.
inline void OnBegin(Clock& c) {
  if (c.open) c.began = true;
}

inline void OnEnd(Clock& c) { c.open = false; }

}  // namespace wwe2k14::entrance_sync
