// S112 CUTGLITCH (docs\research\s112\CUTGLITCH.md): the one-frame camera "glitch" at every cut of an entrance or a scene shown at 60 fps.
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
//
// What the data holds (our scan of the player's own files, tools run offline): the entrance cameras (act 25010) and the scene cameras (Season0N /
// Winning0N pacs) are keyed every 1/60 s, but a cut INSIDE one camera motion is stored as a jump between two EVEN frames with the odd frame between
// them interpolated: the camera halfway between the two shots, turned halfway. The game plays these scenes at 30 fps (the halve at 0x82331778),
// so its camera time steps by 2 and only even frames are ever shown. At our 60 fps scenes (wwe2k14_entrance_60fps, or a 30 fps scene rescaled by
// wwe2k14_step_hz) the odd frame is shown: one frame of a camera between the two shots at every cut. The player's 120 is the decoupled tween
// (the renderer start clears wwe2k14_step_hz above 60: host_start.cpp BuildOptions, start_live.inc StartLive), so the game still steps 1 and
// frame_blend.h TickBlender::Blend draws a halfway picture between two ticks: with this hold ONE halfway picture per cut stays at 120 (the held
// old shot blended with the new one). That is the tween's own blend across a camera cut (matches too), not fixed here.
//
// The rule (the console's look): in a scene the game runs at 30, a camera time that is not an even frame keeps the pose last shown when the eye
// would move farther from it than a real camera move can (kCutUnitsPerFrame per motion frame). Even frames are never changed. Pure: no game, SDK or
// renderer includes (the offline unit tools\scene\camera_cut_unit.cpp table-tests it; the game glue is camera_cut_hold.h).
#pragma once
#include <cmath>
#include <cstdint>

namespace wwe2k14::camera_cut {

// Every Camera01 track of the 347 entrance banks (2430 keyed motions): 1,872,340 eye steps of one 1/60 s frame are under 20 units; the steps
// above that are the two halves of a cut (4247 of 4504 cuts have the odd frame at the midpoint). 30 keeps every real move and catches cuts
// of 60 units and more. [L fitted] on that data: the game's code holds no cut flag inside a Camera01 motion (camera.md CAMMOTION), so a size
// is the only test. A false hold shows the console's own 30 for that update; a miss leaves the glitch (a cut under 60 units, or one by
// rotation or FOV alone: not scanned for the Season / Winning cameras).
constexpr float kCutUnitsPerFrame = 30.0f;

// True where the game itself would step 2 motion frames per update (so it shows even frames only): our skip of the scene's switch to 30
// (lever_scene.h g_lever_scene), or the game's own word 30 while our step rate rescales it (step_rate.h: applied_hz != 0; only a step rate set
// after the renderer start, which clears 30 and above 60: a test or script case, the player's 120 runs under the lever). The game's own 30
// without rescaling steps by 2 itself (nothing to do), and matches (the game's own 60) show every frame on the console too.
inline bool GameShowsEvenFramesOnly(bool lever, uint32_t game_word, int32_t applied_hz) {
  return lever || (applied_hz != 0 && game_word == 30);
}

// t: the camera's motion time after this update (60 Hz motion frames); pose_t: the motion time of the pose the camera fields hold from the
// last update (the last pose shown); prev / now: the eye position before and after this update. True = keep the pose shown last.
inline bool HoldAtCut(float t, float pose_t, const float prev[3], const float now[3]) {
  if (!(t >= 0.0f) || !(t < 1.0e6f)) return false;
  const float t0 = 2.0f * std::floor(t * 0.5f);
  if (!(t - t0 > 0.0f)) return false;            // an even frame: the console shows it, never changed
  const float dt = t - pose_t;
  if (!(dt > 0.0f) || dt > 2.0f) return false;   // a restart, a jump back, or a gap longer than one console step: not the inside of one cut
  float d2 = 0.0f;
  for (int i = 0; i < 3; ++i) d2 += (now[i] - prev[i]) * (now[i] - prev[i]);
  const float lim = kCutUnitsPerFrame * dt;
  return d2 > lim * lim;
}

// S112 CUTSTUTTER3 (docs\research\s112\CUTSTUTTER3.md): the scene cameras' odd keys are the cubic (Catmull-Rom) midpoints of the even keys around
// them, odd t = (-e[t-3] + 9 e[t-1] + 9 e[t+1] - e[t+3]) / 16 (offline scan of the player's Season0N / Winning0N Camera01 tracks: 1039 of the 1050
// odd frames beside a cut that turn over 1 degree off their evens' midpoint turn 1/16 of the cut; 1 of 292,702 odd frames away from cuts). So a
// cut between two evens also reaches the odd frame BESIDE it: the still shot swings 1/16 of the cut's turn away from the new shot one frame before
// it and past it one frame after (up to 10.8 degrees), with the eye still, so HoldAtCut does not see it. The console never shows those frames.
// ev = the eye at the four evens around odd time t (t0 - 2, t0, t0 + 2, t0 + 4; t0 = the even frame below t). A cut = two evens farther apart than
// two frames of the largest real move.
inline bool CutInWindow(const float ev[4][3]) {
  const float lim = 2.0f * kCutUnitsPerFrame;
  for (int k = 0; k < 3; ++k) {
    float d2 = 0.0f;
    for (int i = 0; i < 3; ++i) d2 += (ev[k + 1][i] - ev[k][i]) * (ev[k + 1][i] - ev[k][i]);
    if (d2 > lim * lim) return true;
  }
  return false;
}

// One update's decision: HoldAtCut (the eye jumped: the odd frame between the cut's evens), or, with the evens read (ev not null), an odd time within
// one console step of the pose shown last whose cubic window holds a cut. True = keep the pose shown last (the even frame the console shows).
inline bool HoldOdd(float t, float pose_t, const float prev[3], const float now[3], const float (*ev)[3]) {
  if (HoldAtCut(t, pose_t, prev, now)) return true;
  if (ev == nullptr || !(t >= 0.0f) || !(t < 1.0e6f)) return false;
  const float t0 = 2.0f * std::floor(t * 0.5f);
  if (!(t - t0 > 0.0f)) return false;            // an even frame: never changed
  const float dt = t - pose_t;
  if (!(dt > 0.0f) || dt > 2.0f) return false;   // a restart, a jump back, or a gap longer than one console step
  return CutInWindow(ev);
}

}  // namespace wwe2k14::camera_cut
