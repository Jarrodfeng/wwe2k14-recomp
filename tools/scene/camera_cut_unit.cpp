// camera_cut_unit: the offline proof of S112 CUTGLITCH's camera cut hold (src\camera_cut_hold_core.h). 0 game runs, no SDK, no game memory.
//   camera_cut_unit [--plant hold_even|no_gate_scaled]
// Plays a camera track shaped like the game's data (keys every motion frame; a cut stored as a jump between two even frames with the odd frame
// at the midpoint) through the hook's sequence (HoldAtCut after each update, the held pose kept) at the console's 30 (step 2), our 60 (step 1)
// and step 0.5 (a wwe2k14_step_hz of 120 set after start; the player's 120 keeps step 1 under the renderer's tween), and checks: every shown pose
// is one of the two shots (never the in-between), even frames are never changed, real moves
// (20 units a frame) are never held, a restart is never held, and the gate.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/camera_cut_hold_core.h"

namespace cc = wwe2k14::camera_cut;

static int g_bad = 0;
static std::string g_plant;

static void Check(bool ok, const char* name, const std::string& what) {
  if (!ok) {
    std::printf("FAIL %s: %s\n", name, what.c_str());
    ++g_bad;
  }
}

// Shot A moves 10 units a frame along x from 0; the cut is between frames 40 and 42 (shot B at x = 5000); frame 41 = the midpoint (the data).
static void Eye(float t, float out[3]) {
  auto at = [](int f, float* p) {
    p[1] = 100.0f;
    p[2] = 0.0f;
    if (f <= 40) p[0] = 10.0f * float(f);
    else if (f == 41) p[0] = 0.5f * (400.0f + (5000.0f + 10.0f * 42.0f));
    else p[0] = 5000.0f + 10.0f * float(f);
  };
  const int f0 = int(std::floor(t));
  const float u = t - float(f0);
  float a[3], b[3];
  at(f0, a);
  at(f0 + 1, b);
  for (int i = 0; i < 3; ++i) out[i] = a[i] + (b[i] - a[i]) * u;
}

static bool Hold(float t, float pose_t, const float prev[3], const float now[3]) {
  if (g_plant == "hold_even") {  // the twin that changes even frames too: must be caught by cut.even_never_changed
    float d2 = 0.0f;
    for (int i = 0; i < 3; ++i) d2 += (now[i] - prev[i]) * (now[i] - prev[i]);
    const float dt = t - pose_t;
    return dt > 0.0f && d2 > (cc::kCutUnitsPerFrame * dt) * (cc::kCutUnitsPerFrame * dt);
  }
  return cc::HoldAtCut(t, pose_t, prev, now);
}

static void Play(float step, const char* label) {
  float shown[3], pose_t = 0.0f;
  Eye(0.0f, shown);
  int holds = 0;
  for (float t = step; t <= 60.0f; t += step) {
    float now[3];
    Eye(t, now);
    const bool hold = Hold(t, pose_t, shown, now);
    if (hold) {
      ++holds;
    } else {
      std::memcpy(shown, now, sizeof shown);
      pose_t = t;
    }
    // every shown pose is on shot A (x <= 400) or shot B (x >= 5000)
    const bool on_a_shot = shown[0] <= 400.0f + 1e-3f || shown[0] >= 5000.0f - 1e-3f;
    Check(on_a_shot, "cut.no_in_between", std::string(label) + ": time " + std::to_string(t) + " shows x " + std::to_string(shown[0]));
    const bool even = std::fmod(t, 2.0f) == 0.0f;
    if (even) {
      Check(std::memcmp(shown, now, sizeof shown) == 0, "cut.even_never_changed", std::string(label) + ": even time " + std::to_string(t) + " not the game's pose");
    }
  }
  const int want = step == 2.0f ? 0 : step == 1.0f ? 1 : 3;
  Check(holds == want, "cut.hold_count", std::string(label) + ": " + std::to_string(holds) + " holds, want " + std::to_string(want));
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i) {
    if (std::string(argv[i]) == "--plant") g_plant = argv[i + 1];
  }
  Play(2.0f, "console 30 (step 2)");
  Play(1.0f, "our 60 (step 1)");
  Play(0.5f, "step 0.5 (step_hz 120 set after start)");

  // Real moves: 20 units a frame at an odd frame is kept (the largest steps outside cuts in the data are under 20).
  {
    const float prev[3] = {0, 0, 0}, now[3] = {20, 0, 0};
    Check(!cc::HoldAtCut(41.0f, 40.0f, prev, now), "move.kept", "a 20-unit step at an odd frame was held");
    const float now2[3] = {10, 0, 0};
    Check(!cc::HoldAtCut(40.5f, 40.0f, prev, now2), "move.kept", "a 10-unit half-frame step was held");
  }
  // Restart / jump back / long gap: never held.
  {
    const float prev[3] = {0, 0, 0}, now[3] = {3000, 0, 0};
    Check(!cc::HoldAtCut(1.0f, 300.0f, prev, now), "restart.kept", "a time that went back was held");
    Check(!cc::HoldAtCut(41.0f, 37.0f, prev, now), "restart.kept", "a gap of 4 frames was held");
    Check(!cc::HoldAtCut(41.0f, -1.0f, prev, now), "restart.kept", "the first update (no pose time) was held");
    Check(cc::HoldAtCut(41.0f, 40.0f, prev, now), "cut.held", "a 3000-unit jump at an odd frame was not held");
  }
  // The gate: our skip, a rescaled 30, never the game's own 30 unscaled, never a 60 match.
  {
    const bool scaled = g_plant == "no_gate_scaled" ? false : cc::GameShowsEvenFramesOnly(false, 30, 120);
    Check(cc::GameShowsEvenFramesOnly(true, 60, 0), "gate.lever", "our skip of the halve");
    Check(cc::GameShowsEvenFramesOnly(true, 60, 120), "gate.lever", "our skip at step 120");
    Check(scaled, "gate.scaled", "the game's 30 rescaled by the step rate");
    Check(!cc::GameShowsEvenFramesOnly(false, 30, 0), "gate.own30", "the game's own 30 (steps 2 itself)");
    Check(!cc::GameShowsEvenFramesOnly(false, 60, 0), "gate.match", "a 60 match");
    Check(!cc::GameShowsEvenFramesOnly(false, 60, 120), "gate.match", "a 60 match at step 120");
  }
  std::printf(g_bad ? "FAIL: camera_cut_unit, %d check(s)\n" : "PASS: camera_cut_unit\n", g_bad);
  return g_bad ? 1 : 0;
}
