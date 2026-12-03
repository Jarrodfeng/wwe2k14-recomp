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

// The notches still to press (+ = DOWN) with who turned the wheel: ONE mouse_ask word with its serial (S114 ARMCORES review).
inline mouse_ask::CountCell& WheelNotches() {
  static mouse_ask::CountCell n;
  return n;
}

// Game thread, at the fill of the screen's mixin (mouse_press Step shape): one press per fill while notches remain.
inline uint32_t WheelStep(uint32_t mixin, bool& done) {
  mouse_ask::CountCell& n = WheelNotches();
  if (!IsLive(Frame()) || mixin != G().mixin.load() || Word(mixin + mouse_press::kPressWord)) {
    WheelDrop(n, n.Load());
    done = true;
    return 0;
  }
  const int dir = n.SpendOne();  // exactly the notch taken from the word (one load-and-exchange)
  if (!dir) {
    done = true;
    return 0;
  }
  return dir > 0 ? kPressDown : kPressUp;
}

// UI thread: the wheel (detents > 0 = DOWN). True when the live screen is a part list / stage picker (the wheel is taken).
inline bool OnWheel(int detents) {
  State& s = G();
  if (!IsLive(Frame())) return false;
  if (!detents) return true;
  // a click still waiting is dropped (the wheel's arm replaces its step; a later move onto its row must not revive it: mouse_caa
  // Aim keeps a waiting click while a step is live on the mixin). The UI thread's own word: the steps only spend it.
  s.ask.Clear();
  const uint32_t m = s.mixin.load();
  const bool armed = mouse_press::Live(m) && mouse_press::P().step.load() == &WheelStep;  // the last wheel still steps
  WheelTurn(WheelNotches(), armed, detents, mouse_script::ArmedBy());
  mouse_press::Arm(m, &WheelStep);
  return true;
}

}  // namespace wwe2k14::mouse_caa
#endif
