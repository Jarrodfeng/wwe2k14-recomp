// wwe2k14 - S111 WIRE (Jarrod, DECISIONS 2026-11-29 17:48, option A): the Create-an-Arena part list / stage picker's mouse wheel:
// one native UP / DOWN press per notch into the screen's own mixin (src\mouse_caa.h), so the game's step lands and scrolls the list
// exactly as the d-pad does. A hover (mouse_caa ArmT) selects only when the pointer moves onto a NEW row; the wheel replaces the
// armed hover / click (a stale click would be stepped by it) and leaves the hover place alone, so the pointer standing still over
// the scrolled list arms nothing. The player's own press in the tick wins and ends the wheel.
#pragma once

#include <atomic>
#include <cstdint>

#include "mouse_caa.h"

#ifndef MOUSE_CAA_PURE
namespace wwe2k14::mouse_caa {

inline std::atomic<int32_t>& WheelNotches() {
  static std::atomic<int32_t> n{0};
  return n;
}

// Game thread, at the fill of the screen's mixin (mouse_press Step shape): one press per fill while notches remain.
inline uint32_t WheelStep(uint32_t mixin, bool& done) {
  std::atomic<int32_t>& n = WheelNotches();
  if (!IsLive(Frame()) || mixin != G().mixin.load() || Word(mixin + mouse_press::kPressWord)) {
    n = 0;
    done = true;
    return 0;
  }
  const int32_t k = n.load();
  if (!k) {
    done = true;
    return 0;
  }
  n.fetch_add(k > 0 ? -1 : 1);
  return k > 0 ? kPressDown : kPressUp;
}

// UI thread: the wheel (detents > 0 = DOWN). True when the live screen is a part list / stage picker (the wheel is taken).
inline bool OnWheel(int detents) {
  State& s = G();
  if (!IsLive(Frame())) return false;
  if (!detents) return true;
  s.click = false;  // a click still waiting would be stepped by the wheel's arm
  ResetWalk(s);
  const uint32_t m = s.mixin.load();
  const bool armed = mouse_press::Live(m) && mouse_press::P().step.load() == &WheelStep;  // the last wheel still steps
  std::atomic<int32_t>& n = WheelNotches();
  int32_t left = n.load();
  while (!n.compare_exchange_weak(left, WheelAfter(left, armed, detents))) {
  }
  mouse_press::Arm(m, &WheelStep);
  return true;
}

}  // namespace wwe2k14::mouse_caa
#endif
