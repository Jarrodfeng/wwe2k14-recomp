// frontend_b: the SDK code of this family's pointer hooks (S114 PRESSSTART; docs\research\s114\PRESSSTART.md). The facts and the pure
// step are frontend_b.h (unit tools\input_scripts\mouse_frontend_b_unit.cpp); the hook rows are frontend_b_hooks.inc; src\mouse_creation.h
// includes this file when it exists.
//   - The title's PRESS START (Jarrod, 2026-12-03: "a tap anywhere when it says 'Press start'"): a left click or a touch tap anywhere
//     while the title is in its PRESS START phase presses the game's own START (bit 0x4000) once into the title's input mixin's press
//     word at its fill (mouse_press::Arm); the title's phase sub_82800C10 then runs exactly as for the pad's START (the pressing pad
//     becomes the active pad, the press-start fade, then the save machine). The title is found through its host row
//     `title_press_start` in frontend_b.inc (the stepper's fill note: mouse_mixin_page::S()), which holds in phase 2 only.
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>

#include <cstdint>
#include <cstring>

#include "../mouse_hit.h"         // Word (checked guest reads)
#include "../mouse_mixin_page.h"  // S(), Up(): the page whose mixin filled last
#include "../mouse_press.h"       // Arm: the press at the mixin's own fill
#include "../keyboard_player.h"   // S114 STARTP1: the title rule (TitleStart): the click is the keyboard player's Start
#include "../touch_tap.h"         // Delivering / State: a touch drag's button-down is no tap
#include "frontend_b.h"

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus_log);

namespace wwe2k14::mouse_frontend_b_sdk {

namespace fb = mouse_frontend_b;
namespace mp = mouse_mixin_page;
namespace mr = mouse_mixin_page_rules;

// UI thread: the title's mixin while its PRESS START phase has the input (0 = not up).
inline uint32_t TitleMixin() {
  if (!mp::Up()) return 0;
  const mr::State& s = mp::S();
  const int ri = s.rule.load();
  if (ri < 0 || ri >= s.table_count || std::strcmp(s.table[ri].name, fb::kTitleRowName) != 0) return 0;
  return s.obj.load();
}

// Game thread, at the title mixin's fill for the mouse's pad (mouse_press::OnFill): START once while the phase takes it; nothing yet
// while phase 2's +440 is not 1 (each step refreshes the arm, so it waits for the title's own delay +444, sub_82802660; it expires
// after mouse_press::kExpireFrames only once the title stops filling); nothing either while the keyboard went first and the next
// input read has not yet made the mouse P1 (OnFill steps only at the fills for the mouse's pad: pad 0 once it is P1, so START lands
// as P1); dropped once the title left phase 2, or while the mouse is not P1 with the keyboard not first (frontend_b.h StartAt).
inline uint32_t PressStartStep(uint32_t m, bool& done) {
  switch (fb::StartAt([](uint32_t a) { return mouse_hit::Word(a); }, m, g_mouse_user.load(std::memory_order_relaxed),
                      keyboard_player::g_keyboard_first.load())) {
    case fb::StartPress::kPress:
      done = true;
      return fb::kStartBit;
    case fb::StartPress::kWait:
      return 0;
    case fb::StartPress::kDrop:
      break;
  }
  done = true;
  return 0;
}

// UI thread (family hook row title_press_start): a click / tap anywhere on the title's PRESS START = the game's START once, as the
// keyboard's player: keyboard_player's title rule first (the keyboard on P2 goes first: P1), then START at the mouse's fill.
inline bool TitleClick(float ux, float uy) {
  const uint32_t m = TitleMixin();
  if (!m) return false;
  const bool starts = fb::ClickStarts(touch_tap::Delivering(), touch_tap::State());
  bool was_first = false;
  const bool p1 = starts && keyboard_player::TitleStart(uint32_t(g_mouse_user.load(std::memory_order_relaxed)), was_first);
  if (starts) mouse_press::Arm(m, &PressStartStep);
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] title PRESS START: {}{} at ({:.0f},{:.0f})", starts ? "START" : "a swipe: no press",
                p1 ? " (the keyboard and mouse first: P1)" : "", ux, uy);
  return true;
}

inline bool TitleUp() { return TitleMixin() != 0; }

}  // namespace wwe2k14::mouse_frontend_b_sdk
