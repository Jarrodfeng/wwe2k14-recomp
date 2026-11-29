// wwe2k14 - S111 MOUSESTATE: the pause menu mouse's state machine (the asks, their lifetime, the press step, the hover memory),
// pure, over an Env (guest reads / the cursor store / the frame clock) so a host unit can drive it (tools\input_scripts\
// mouse_pause_state_unit.cpp). src\mouse_pause.h is the thin SDK layer on it: the real Env, RowAt, the hook, the log lines.
// Behaviour as MOUSEPAUSE built it, plus (review): the ask is one atomic (src\mouse_ask.h), and the hovered row is forgotten
// when the list changes (another page, another menu object, the asks lapsing), so the row under the pointer is applied again;
// and a pending click wins over later hovers (mouse_ask Aim refuses) until the game spends it or the asks lapse.
//
// Env: uint32_t Rd(uint32_t guest address); void Store(uint32_t guest address, uint32_t value); uint64_t Frame();
// int MouseUser().
// Traits: Cell (the ask cell), Lapse (pr::AsksLapse), HoverStale (the hover memory's list key changed), LapseBudget (S111
// BUDGET: the press budget lapses with the asks). The unit's planted twins replace one of them with the old behaviour.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>

#include "mouse_ask.h"
#include "mouse_pause_rules.h"
#include "mouse_script_core.h"  // S111 ARMSRC2 / ARMATOMIC: ArmedBy / StepHolds (who armed the ask / wheel / back)

namespace wwe2k14::mouse_pause_core {

namespace pr = mouse_pause_rules;

// The pause menu's widget filled within this many guest frames: it has the input.
constexpr uint64_t kSeenFrames = 10;
// Presses spent on one target before giving up (a list read wrong).
constexpr int kMaxPresses = 8;

// What the hovered row was read from: a different key = a different list under the pointer.
struct ListKey {
  uint32_t menu = 0, page = 0, story = 0, rows = 0, epoch = 0;
  bool operator==(const ListKey&) const = default;
};

struct Traits {
  using Cell = mouse_ask::AskCell;
  static bool Lapse(uint32_t menu, uint32_t last_menu, uint64_t frame, uint64_t last_seen, uint64_t window) {
    return pr::AsksLapse(menu, last_menu, frame, last_seen, window);
  }
  static bool HoverStale(const ListKey& now, const ListKey& remembered) { return !(now == remembered); }
  static void LapseBudget(int& active) { active = -2; }
  // S111 ARMSRC2: the step drops what the OS mouse armed while a script runs (mouse_script::StepHolds).
  static bool Holds(bool script_busy, bool armed_by_script) { return mouse_script::StepHolds(script_busy, armed_by_script); }
};

template <class T = Traits>
struct StateT {
  // Game thread -> UI thread: the pause menu whose widget filled last, when, and how often the asks lapsed.
  std::atomic<uint32_t> menu{0};
  std::atomic<uint64_t> seen{0};
  std::atomic<uint32_t> epoch{0};
  // UI thread -> game thread, each word with who armed it (S111 ARMATOMIC: mouse_ask cells).
  typename T::Cell ask;
  mouse_ask::CountCell wheel;
  mouse_ask::CountCell back;  // 1 = a right click's back
  int hover = -2;       // UI thread: the row under the pointer at the last move
  ListKey hover_key{};  // UI thread: the list that row was read from
  // Game thread.
  int active = -2, presses = 0;
  uint64_t next_frame = 0;
  uint32_t logged_menu = 0;
};

template <class Env>
inline auto Reader(Env& e) {
  return [&e](uint32_t a) { return e.Rd(a); };
}

template <class Env>
inline bool PauseUp(Env& e) {
  const uint32_t m2d = e.Rd(pr::kMatch2dPtr);
  return m2d && e.Rd(m2d + pr::kMatch2dState) == pr::kPauseUp;
}

// UI thread: the pause menu has the input now (its widget filled lately and the object is still the pause menu: the
// close's cancel step deletes it at once, sub_8235BC90, so a right click after RETURN TO GAME asks nothing).
template <class T, class Env>
inline bool Up(StateT<T>& s, Env& e) {
  const uint32_t menu = s.menu.load();
  const uint64_t seen = s.seen.load(), now = e.Frame();
  return menu && e.Rd(menu) == pr::kPauseMenuVtable && seen && now <= seen + kSeenFrames && PauseUp(e);
}

// Game thread, at the widget's fill: the next bits to press (0 = none this tick). script_busy = an input script runs: what the
// OS mouse armed before it (not stamped by a script's own mouse verb) is dropped, never pressed (S111 ARMSRC2).
template <class T, class Env>
inline uint32_t Step(StateT<T>& s, Env& e, uint32_t w, uint32_t menu, uint64_t frame, bool script_busy = false) {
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
    bits = dir > 0 ? pr::kPressDown : pr::kPressUp;
  } else if (const mouse_ask::Ask a = s.ask.Load(); a.target >= 0) {
    if (a.target != s.active) s.active = a.target, s.presses = 0;
    const pr::Press p =
        pr::Toward(int32_t(e.Rd(w + pr::kWidgetCursor)), a.target, int32_t(e.Rd(menu + pr::kMenuRowCount)), a.select());
    if (p.drop || (!p.reached && ++s.presses > kMaxPresses)) {
      s.ask.ClearIf(a);
      return 0;
    }
    // On the target the ask is spent, and only if it is still the one read (a click on the hovered row, or another
    // row, came in meanwhile: the next fill walks that).
    if (p.reached && !s.ask.ClearIf(a)) return 0;
    if (p.store_cursor >= 0) e.Store(w + pr::kWidgetCursor, uint32_t(p.store_cursor));
    bits = p.bits;
  }
  if (bits) s.next_frame = frame + 2;
  return bits;
}

struct FillResult {
  uint32_t bits = 0;      // the press bits to OR into the widget's press word
  uint32_t menu = 0;      // the pause menu this fill was for (0 = not a fill we serve)
  int pad = -1;
  bool new_menu = false;  // the asks lapsed on another menu object than the last fill's (the log line)
};

// Game thread, after the fill sub_824097A0(widget, pad object) of an in-match list widget (the cvar is the caller's).
template <class T, class Env>
inline FillResult OnFill(StateT<T>& s, Env& e, uint32_t w, uint32_t pad_object, bool script_busy = false) {
  FillResult r;
  if (!w) return r;
  const uint32_t menu = pr::PauseMenuOf(w, Reader(e));
  if (!menu) return r;
  const int pad = pr::WantedPad(int32_t(e.Rd(w + pr::kWidgetPad)), e.MouseUser());
  if (!pad_object || pad_object != pr::PadObject(Reader(e), pad) || !PauseUp(e)) return r;
  const uint64_t frame = e.Frame();
  if (T::Lapse(menu, s.logged_menu, frame, s.seen.load(), kSeenFrames)) {
    s.ask.Clear();  // asks made for an input this widget no longer had
    s.wheel.Clear();
    s.back.Clear();
    s.epoch.fetch_add(1);  // the hovered row was read from a list the player no longer sees
    T::LapseBudget(s.active);  // S111 BUDGET: and the press budget was theirs: the next ask, the same row too, starts a new one
    r.new_menu = menu != s.logged_menu;
    s.logged_menu = menu;
  }
  s.menu = menu;
  s.seen = frame;
  r.menu = menu, r.pad = pad;
  r.bits = Step(s, e, w, menu, frame, script_busy);
  return r;
}

template <class T, class Env>
inline ListKey KeyOf(StateT<T>& s, Env& e) {
  ListKey k;
  k.menu = s.menu.load();
  k.epoch = s.epoch.load();
  if (k.menu && e.Rd(k.menu) == pr::kPauseMenuVtable) {
    k.page = e.Rd(k.menu + pr::kMenuPageKind);
    k.story = e.Rd(k.menu + pr::kMenuStory);
    k.rows = e.Rd(k.menu + pr::kMenuRowCount);
  }
  return k;
}

// UI thread (while Up()): the pointer moved onto `row` of the list now drawn (-1 = none). True when it moved the cursor's aim.
template <class T, class Env>
inline bool Hover(StateT<T>& s, Env& e, int row) {
  const ListKey k = KeyOf(s, e);
  if (T::HoverStale(k, s.hover_key)) s.hover = -2, s.hover_key = k;  // another list: the row under the pointer is new again
  if (row == s.hover) return false;  // only a move onto another row moves the cursor
  // A click is pending: it wins; the row is not remembered, the next move aims it. Only a hover that writes carries its source
  // (in the word it writes): a refused one leaves the pending click's own (S111 ARMSRC2 review / ARMATOMIC).
  if (row >= 0 && !s.ask.Aim(row, mouse_script::ArmedBy())) return false;
  s.hover = row;
  return row >= 0;
}

// UI thread: a left click on `row` (>= 0): the cursor goes there and the game's accept follows.
template <class T, class Env>
inline void Click(StateT<T>& s, Env& e, int row) {
  s.hover = row, s.hover_key = KeyOf(s, e);
  s.ask.Click(row, mouse_script::ArmedBy());
}

// UI thread: the right click's BACK. True when the pause took it.
template <class T, class Env>
inline bool Back(StateT<T>& s, Env& e) {
  if (!Up(s, e)) return false;
  s.back.Set(1, mouse_script::ArmedBy());
  return true;
}

// UI thread: wheel notches (+ = DOWN).
template <class T>
inline void Wheel(StateT<T>& s, int detents) {
  if (detents) s.wheel.Add(detents, mouse_script::ArmedBy(), -4, 4);
}

}  // namespace wwe2k14::mouse_pause_core
