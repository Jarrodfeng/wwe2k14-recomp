// wwe2k14 - S111 QASK: the in-match questions' mouse state machine (the ask, its lifetime, the press step, the hover memory),
// pure, over an Env (guest reads / the cursor store) so a host unit can drive it (tools\input_scripts\mouse_question_unit.cpp).
// src\mouse_question.h is the SDK layer on it (the real Env, the row hit test, the hook, the log lines).
// Review MOUSECONFIRM finding 2: the ask was two atomics (target, act): a click could be swallowed (the reached tick's CAS on
// the target landed before act was stored, so the accept was never pressed), and the hovered row was not forgotten when a new
// question opened. Now the ask is the pause's one-word cell (src\mouse_ask.h: the target and the act it was clicked with, read,
// replaced and cleared whole; a hover is refused while a click is pending) and the hover memory carries a list key (the menu
// object, the widget, its row count, the lapse epoch), so a new question object / a first fill / a fill gap forgets the row
// the pointer sat on (the pause's rule, src\mouse_pause_core.h). QASK review / S111 BUDGET: the press budget (kMaxPresses,
// reset only when the target changes) lapses with the asks too, so one walking press per question on the same row index does
// not run it out after eight questions (the same rule in src\mouse_pause_core.h and src\mouse_smart_core.h).
//
// Env: uint32_t Rd(uint32_t guest address); void Store(uint32_t guest address, uint32_t value).
// Traits: Cell (the ask cell), Lapse (pr::AsksLapse), HoverStale (the key changed), LapseBudget (the press budget lapses with
// the asks). The unit's planted twins replace one.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>

#include "mouse_ask.h"
#include "mouse_pause_rules.h"
#include "mouse_question_rules.h"
#include "mouse_script_core.h"  // S111 ARMSRC2 / ARMATOMIC: ArmedBy / StepHolds (who armed the ask / wheel / back)

namespace wwe2k14::mouse_question_core {

namespace pr = mouse_pause_rules;
namespace qr = mouse_question_rules;

constexpr uint64_t kSeenFrames = 10;
constexpr int kMaxPresses = 8;

// What the hovered row was read from: a different key = a different question under the pointer.
struct ListKey {
  uint32_t menu = 0, widget = 0, rows = 0, epoch = 0;
  bool operator==(const ListKey&) const = default;
};

struct Traits {
  using Cell = mouse_ask::AskCell;
  static bool Lapse(uint32_t widget, uint32_t last_widget, uint64_t frame, uint64_t last_seen, uint64_t window) {
    return pr::AsksLapse(widget, last_widget, frame, last_seen, window);
  }
  static bool HoverStale(const ListKey& now, const ListKey& remembered) { return !(now == remembered); }
  static void LapseBudget(int& active) { active = -2; }
  // S111 ARMSRC2: the step drops what the OS mouse armed while a script runs (mouse_script::StepHolds).
  static bool Holds(bool script_busy, bool armed_by_script) { return mouse_script::StepHolds(script_busy, armed_by_script); }
};

template <class T = Traits>
struct StateT {
  std::atomic<uint64_t> seen{0};   // game thread -> UI thread: the guest frame the widget filled last
  std::atomic<uint32_t> epoch{0};  // how often the asks lapsed
  // UI thread -> game thread: the ask (the row to walk to + the press on reaching it, 0 = hover only), wheel notches, a back.
  // Each word carries who armed it (S111 ARMATOMIC: mouse_ask cells).
  typename T::Cell ask;
  mouse_ask::CountCell wheel;
  mouse_ask::CountCell back;  // 1 = a right click's back
  int hover = -2;       // UI thread: the row under the pointer at the last move
  ListKey hover_key{};  // UI thread: the question that row was read from
  // Game thread.
  int active = -2, presses = 0;
  uint64_t next_frame = 0;
  uint32_t logged_widget = 0;
};

// Game thread, at the widget's fill, before `seen` is updated: the asks lapse when the widget is another one, new, or filled
// after a gap. True when they did (the caller logs a new widget from `logged_widget` before this call).
template <class T>
inline bool NoteFill(StateT<T>& s, uint32_t w, uint64_t frame) {
  if (!T::Lapse(w, s.logged_widget, frame, s.seen.load(), kSeenFrames)) return false;
  s.ask.Clear();  // asks made for an input this widget no longer had
  s.wheel.Clear();
  s.back.Clear();
  s.epoch.fetch_add(1);  // the hovered row was read from a question the player no longer sees
  T::LapseBudget(s.active);  // and the press budget was theirs: the next ask, the same row index too, starts a new one
  s.logged_widget = w;
  return true;
}

// Game thread, at the widget's fill: the next bits to press (0 = none this tick). script_busy = an input script runs: what the
// OS mouse armed before it (not stamped by a script's own mouse verb) is dropped, never pressed (S111 ARMSRC2).
template <class T, class Env>
inline uint32_t Step(StateT<T>& s, Env& e, uint32_t w, bool horizontal, uint64_t frame, bool script_busy = false) {
  // S111 ARMATOMIC: each group's word carries who armed it (one load: the value and its source) and is dropped only if it is
  // still the word read: a script's arm the UI thread wrote since is kept (mouse_ask::Unheld).
  const auto holds = [script_busy](bool by_script) { return T::Holds(script_busy, by_script); };
  mouse_ask::Unheld(s.back, holds);
  mouse_ask::Unheld(s.wheel, holds);
  if (mouse_ask::Unheld(s.ask, holds).dropped) T::LapseBudget(s.active);
  if (s.back.Take().n) {
    s.ask.Clear();
    s.wheel.Clear();
    s.next_frame = frame + 2;
    return pr::kPressBack;
  }
  if (frame < s.next_frame) return 0;
  uint32_t bits = 0;
  if (const int dir = s.wheel.SpendOne(); dir != 0) {
    bits = qr::Axis(dir > 0 ? pr::kPressDown : pr::kPressUp, horizontal);
  } else if (const mouse_ask::Ask a = s.ask.Load(); a.target >= 0) {
    if (a.target != s.active) s.active = a.target, s.presses = 0;
    const pr::Press p = pr::Toward(int32_t(e.Rd(w + pr::kWidgetCursor)), a.target, int32_t(e.Rd(w + qr::kWidgetCount)),
                                   a.act != 0);
    if (p.drop || (!p.reached && ++s.presses > kMaxPresses)) {
      s.ask.ClearIf(a);
      return 0;
    }
    // On the target the ask is spent, and only if it is still the one read (the mouse may have replaced it since: the next
    // fill walks that); the act that goes out is the one read with the target.
    if (p.reached && !s.ask.ClearIf(a)) return 0;
    if (p.store_cursor >= 0) e.Store(w + pr::kWidgetCursor, uint32_t(p.store_cursor));
    bits = p.reached ? a.act : qr::Axis(p.bits, horizontal);
  }
  if (bits) s.next_frame = frame + 2;
  return bits;
}

// UI thread: the pointer moved onto `row` of the question now drawn (-1 = none). True when it aimed the cursor.
template <class T>
inline bool Hover(StateT<T>& s, const ListKey& key, int row) {
  if (T::HoverStale(key, s.hover_key)) s.hover = -2, s.hover_key = key;  // another question: the row under the pointer is new
  if (row == s.hover) return false;  // only a move onto another row moves the cursor
  // A click is pending: it wins; the row is not remembered, the next move aims it. Only a hover that writes carries its source
  // (in the word it writes): a refused one leaves the pending click's own (S111 ARMSRC2 review / ARMATOMIC).
  if (row >= 0 && !s.ask.Aim(row, mouse_script::ArmedBy())) return false;
  s.hover = row;
  return row >= 0;
}

// UI thread: a left click on `row` (>= 0) with the press `act` (nonzero): the cursor goes there and the act follows.
template <class T>
inline void Click(StateT<T>& s, const ListKey& key, int row, uint32_t act) {
  s.hover = row, s.hover_key = key;
  s.ask.Click(row, mouse_script::ArmedBy(), act);
}

// UI thread: the right click's BACK (the SDK layer's Back checks the question takes one).
template <class T>
inline void Back(StateT<T>& s) {
  s.back.Set(1, mouse_script::ArmedBy());
}

// UI thread: wheel notches (+ = DOWN, or RIGHT on a horizontal widget).
template <class T>
inline void Wheel(StateT<T>& s, int detents) {
  if (detents) s.wheel.Add(detents, mouse_script::ArmedBy(), -4, 4);
}

}  // namespace wwe2k14::mouse_question_core
