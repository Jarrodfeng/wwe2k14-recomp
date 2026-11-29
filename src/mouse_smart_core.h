// wwe2k14 - S111 BUDGET: the SmartMenu lists' press step (S111 MOUSEBOX / MOUSESTATE), pure, over an Env so a host unit can
// drive it (tools\input_scripts\mouse_smart_unit.cpp). src\mouse_menu.h SmartStep is the SDK layer on it: the real Env, the
// gate (the SmartMenu's own mixin, the list the player sees, no match / song picker; while a script runs an ask or wheel the OS
// mouse armed is dropped there before the step, src\mouse_menu.h StepHolds), the log line.
// One step = at most one press-word bit: a wheel notch, the move toward the target, or the accept on it. The target and the
// cursor are ITEMS; the neighbour is taken by list position (src\menu_scroll.h: the list holds only the accepted items). More
// than one position away the cursor goes on the item next to the target in the list (on screen, so the move does not scroll)
// and one UP / DOWN lets the game's own move land on the target. While the row slide runs no press; one frame between presses.
// The press budget (kMaxPresses on one target, a list read wrong) belongs to the asks of one visit of one list (QASK review,
// the main session's BUDGET call): it lapses when the gate drops the asks, when the open list (SM+364) or the SmartMenu
// changes, and when the step has not run for kLapseFrames (src\mouse_press.h's expiry: the list lost the input), so a later
// ask on the same item starts a new budget.
//
// Env: uint32_t Rd(uint32_t guest address) (the list record words, src\menu_scroll.h); int Cursor(sm) (the cursor item SM+352);
// void StoreCursor(sm, item); uint32_t List(sm) (the open list SM+364); bool RampBusy(sm) (the row slide runs).
// State (src\mouse_menu.h State): ask (mouse_ask::AskCell), wheel (mouse_ask::CountCell), active_target, presses, next_frame,
// step_sm, step_list, step_frame. Traits: LapseBudget (the unit's planted twin keeps the budget).
#pragma once

#include <atomic>
#include <cstdint>

#include "menu_scroll.h"
#include "mouse_ask.h"

namespace wwe2k14::mouse_smart_core {

constexpr int kPanelRows = 8;           // the panel's rows (src\mouse_menu.h: the 9th filled row sits below the panel)
constexpr int kMaxPresses = 40;         // presses on one target before giving up
constexpr uint64_t kLapseFrames = 90;   // = mouse_press::kExpireFrames (asserted in src\mouse_menu.h)
constexpr uint32_t kPressUp = 0x1, kPressDown = 0x2, kPressAccept = 0x10;  // = mouse_press kUp / kDown / kAccept (asserted there)

struct Traits {
  static void LapseBudget(int& active_target) { active_target = -2; }
};

// Game thread, at the fill of the SmartMenu's mixin; `open` = the gate passed. The press bits (0 = none this tick); `done`
// when nothing is left to do.
template <class T = Traits, class St, class Env>
inline uint32_t Step(St& s, Env& e, uint32_t sm, bool open, uint64_t frame, bool& done) {
  if (!open) {  // a screen / message box over the list, a match, the song picker: drop it
    s.ask.Clear();
    s.wheel.Clear();
    T::LapseBudget(s.active_target);
    done = true;
    return 0;
  }
  const uint32_t list = e.List(sm);
  if (sm != s.step_sm || list != s.step_list || frame > s.step_frame + kLapseFrames) T::LapseBudget(s.active_target);
  s.step_sm = sm, s.step_list = list, s.step_frame = frame;
  if (frame < s.next_frame || e.RampBusy(sm)) return 0;
  const auto rd = [&e](uint32_t a) { return e.Rd(a); };
  uint32_t press = 0;
  if (const int dir = s.wheel.SpendOne(); dir != 0) {
    press = dir > 0 ? kPressDown : kPressUp;
  } else if (const mouse_ask::Ask ask = s.ask.Load(); ask.target >= 0) {
    const int target = ask.target;
    if (target != s.active_target) s.active_target = target, s.presses = 0;
    const int cursor = e.Cursor(sm);
    int count = 0, scroll = 0;
    const int tpos = menu_scroll::ListPosOf(sm, rd, target), cpos = menu_scroll::ListPosOf(sm, rd, cursor);
    if (cursor == target) {
      // spent only if it is still the ask read (the mouse may have asked for another): the accept goes with it
      if (s.ask.ClearIf(ask) && ask.select()) press = kPressAccept;
    } else if (++s.presses > kMaxPresses || tpos < 0 || !menu_scroll::ListItemCount(sm, rd, count) ||
               !menu_scroll::ListScroll(sm, rd, scroll)) {
      s.ask.ClearIf(ask);  // never got there, or the list no longer holds it: give up
    } else {
      int fpos = cpos;
      if (cpos < 0 || tpos - cpos > 1 || cpos - tpos > 1) {
        fpos = cpos > tpos ? tpos + 1 : tpos - 1;
        if (fpos < scroll || fpos < 0) fpos = tpos + 1;
        if (fpos >= scroll + kPanelRows || fpos >= count) fpos = tpos - 1;
        const int from = menu_scroll::ListItemAt(sm, rd, fpos);
        if (from >= 0) e.StoreCursor(sm, from);
        else fpos = -1;
      }
      if (fpos >= 0) press = tpos > fpos ? kPressDown : kPressUp;
      else s.ask.ClearIf(ask);  // (a one-item list whose cursor is elsewhere: nothing to step from)
    }
  }
  if (s.wheel.Load().n == 0 && s.ask.Load().target < 0) done = true;
  if (!press) return 0;
  s.next_frame = frame + 2;
  return press;
}

}  // namespace wwe2k14::mouse_smart_core
