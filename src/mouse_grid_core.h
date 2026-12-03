// wwe2k14 - S111 MOUSENATIVE: the grids' press steps (the select screen's superstar grid, the SELECT ARENA tile grids), pure,
// over an Env so a host unit drives them (tools\input_scripts\mouse_grid_unit.cpp). src\mouse_menu.h GridStep / ArenaStep are
// the SDK layer on them: the real Env (the grid mixin's row +20 / column +36, the selectable test, the arena tiles), the gate,
// where the jump's start is handed to the game's move, the log lines.
// Each step runs at the fill of the grid's OWN input mixin (src\mouse_press.h): the superstar grid W is the select panel's
// mixin (panel + 44, vtable 0x82038500), the arena grids are mixins themselves (vtables 0x82039240 / 0x820394C0 / 0x82039390);
// slot 8 of each is the fill sub_823BD788. The step runs before that tick's dispatch, so the bit it returns is the press the
// game's own move / accept takes in the same tick. Before (S67) the grids pressed XInput buttons on the mouse's pad: held two
// frames, seen a poll later, by every mixin listening to that pad, and one press every three frames (the fixed pace the grid
// hover lagged behind at).
// A jump: the move's start is set to the target (the superstar grid: the walk's start, in the sub_8282F550 hook; an arena grid:
// the cursor next to the target, in the sub_823BC968 hook) and one direction bit lets the game's own move land there. A jump is
// armed for its own tick only: the next step clears one that no move took.
// S111 MOUSENATIVE review: the player's own press in the tick wins (the press word holds it after the game's fill, the tick
// cleared it before the fills, sub_823BD358 +24): the mouse presses nothing and drops its asks, as mouse_mixin_page_rules does
// (the dispatch would take the player's bit WITH ours: a B behind our accept, table 0x8200F580 entry 0 first; a LEFT beside our
// RIGHT). And an ask aimed at a grid that no longer has the mouse (another side's grid, another tab, a new screen) is dropped
// at that grid's next fill, never carried to the next grid's arm.
//
// Grid state (src\mouse_menu.h Grid): ask (mouse_ask::AskCell), next_frame, tries, active_col, active_row, jump_pending,
// jump_col, jump_row. Grid Env: bool Current(w) (w is still the grid the mouse drives); bool Pressed(w) (the press word after
// the game's fill is not 0); int Col(w), int Row(w); bool Selectable(w, col, row); bool Open() (the gate); bool
// Holds(bool armed_by_script) (src\mouse_menu.h StepHolds); void GaveUp(col, row, tries, cursor_col, cursor_row) (a log line).
// Arena state (src\mouse_menu.h Arena): ask, wheel (mouse_ask::CountCell), step_next, tries, active_row, active_col,
// jump_pending, jump_row, jump_col, jump_target_row, jump_target_col, jump_until. Arena Env: Current(w), Pressed(w); Row(w),
// Col(w); bool Scrolls(); int Scroll(w), ScrollMax(w); int Tiles(), Rows() (the rows shown), RowLen(row) (the tiles in a row);
// Open(); Holds(bool).
#pragma once

#include <algorithm>
#include <cstdint>

#include "mouse_ask.h"

namespace wwe2k14::mouse_grid_core {

// The press word's bits (= src\mouse_press.h kUp / kDown / kLeft / kRight / kAccept; asserted in src\mouse_menu.h).
constexpr uint32_t kPressUp = 0x1, kPressDown = 0x2, kPressLeft = 0x4, kPressRight = 0x8, kPressAccept = 0x10;
constexpr int kGridTries = 3, kArenaTries = 3;  // presses on one target before it is given up (S67's)

struct Traits {
  static constexpr uint32_t kAccept = kPressAccept;  // the accept's bit (the unit's planted twin: the pad's A, 0x1000)
  static constexpr uint64_t kGap = 1;  // frames from a press to the next press (the move ran in the press's tick; the twin: 3)
};

// S114 SELECT2 review: the grid the mouse drives is the one the game fills from the mouse's pad. The input mixin's update
// sub_823BD358 fills a mixin for pad p only when bit p of its pad mask (+8) is set (+D8 sub_823BCC00, then the fill slot 8 at
// +108); the select panel's opener sub_8285F610 (+48) binds the panel's grid mixin (panel + 44) to the participant's controller
// +60 through sub_823BCBD8 (1 << controller; -1 = every pad, a participant with no controller). S76's side test (W + 232 == the
// first participant whose controller is the mouse's pad; none seated: any grid, for pad 0 only) refused a grid bound to every pad
// while the pad sat on another participant, and the grid of a second participant the same pad sat on.
constexpr uint32_t kMixinPadMask = 8;
inline bool PadDrives(uint32_t pad_mask, int pad) { return pad >= 0 && pad < 32 && ((pad_mask >> uint32_t(pad)) & 1u); }

// The superstar grid, at the fill of its mixin `w` in guest frame `frame`: the press bits (0 = none this tick); `done` when no
// ask is left.
template <class T = Traits, class St, class Env>
inline uint32_t GridStep(St& g, Env& e, uint32_t w, uint64_t frame, bool& done) {
  g.jump_pending = false;  // a jump armed at the last fill: that tick's move took it, or no move ran (never a later move's)
  const mouse_ask::Ask ask = mouse_ask::Unheld(g.ask, [&e](bool s) { return e.Holds(s); }).value;
  if (!e.Current(w)) {  // the mouse drives another grid now: what was aimed at this one is dropped (only the word read)
    g.ask.ClearIf(ask);
    done = true;
    return 0;
  }
  uint32_t press = 0;
  if (ask.target >= 0 && (!e.Open() || e.Pressed(w))) {  // closed, or the player pressed this tick (the controller wins)
    g.ask.ClearIf(ask);
  } else if (ask.target >= 0 && frame >= g.next_frame) {
    const int tc = mouse_ask::ColOf(ask.target), tr = mouse_ask::RowOf(ask.target);
    if (tc != g.active_col || tr != g.active_row) g.active_col = tc, g.active_row = tr, g.tries = 0;
    const int col = e.Col(w), row = e.Row(w);
    if (col == tc && row == tr) {
      if (g.ask.ClearIf(ask) && ask.select()) press = T::kAccept;  // spent only if still the ask read: the accept goes with it
    } else if (++g.tries > kGridTries || !e.Selectable(w, tc, tr)) {  // an empty cell, or it did not land: leave it
      e.GaveUp(tc, tr, g.tries, col, row);
      g.ask.ClearIf(ask);
    } else {
      // The walk (sub_8282C648) tests its start cell first and skips only the player's own current cell, so the start is the
      // target itself and one direction bit makes the game's move land on it.
      g.jump_col = tc, g.jump_row = tr;
      g.jump_pending = true;
      press = kPressRight;
    }
  }
  if (g.ask.Load().target < 0) done = true;
  if (press) g.next_frame = frame + T::kGap;
  return press;
}

// One SELECT ARENA press, or 0 (ArenaStep below).
template <class T, class St, class Env>
inline uint32_t ArenaPress(St& a, Env& e, uint32_t w, uint64_t frame) {
  const auto holds = [&e](bool s) { return e.Holds(s); };
  if (e.Pressed(w)) {  // the player pressed this tick: the controller wins, the tile ask and the wheel are dropped (the words read)
    if (const mouse_ask::Count wheel = a.wheel.Load(); wheel.n) a.wheel.ClearIf(wheel);
    if (const mouse_ask::Ask ask = a.ask.Load(); ask.target >= 0) a.ask.ClearIf(ask);
    return 0;
  }
  const int n = e.Tiles(), rows = e.Rows();
  // The wheel (a scrolling grid): onto the bottom / top shown row first (the jump below), then DOWN / UP scrolls.
  if (const mouse_ask::Count wheel = mouse_ask::Unheld(a.wheel, holds).value; wheel.n && a.ask.Load().target < 0) {
    const int dir = wheel.n > 0 ? 1 : -1;
    if (!e.Scrolls() || n == 0 || (dir > 0 ? e.Scroll(w) >= e.ScrollMax(w) : e.Scroll(w) <= 0) || !e.Open()) {
      a.wheel.ClearIf(wheel);  // nothing (more) to scroll (notches armed since the load are looked at next tick)
    } else if (const int edge = dir > 0 ? rows - 1 : 0; e.Row(w) != edge) {
      // the jump onto the edge row is the wheel's: its source goes in the same word (a click written since wins: Aim refuses)
      a.ask.Aim(mouse_ask::RowCol(edge, std::clamp(e.Col(w), 0, std::max(e.RowLen(edge) - 1, 0))), wheel.src);
    } else {
      a.wheel.SpendOne();
      return dir > 0 ? kPressDown : kPressUp;
    }
  }
  const mouse_ask::Ask ask = mouse_ask::Unheld(a.ask, holds).value;
  if (ask.target < 0) return 0;
  const int tr = mouse_ask::RowOf(ask.target), tc = mouse_ask::ColOf(ask.target);
  const int row_len = e.RowLen(tr);
  if (tc >= row_len || !e.Open()) {
    a.ask.ClearIf(ask);
    return 0;
  }
  if (tr != a.active_row || tc != a.active_col) a.active_row = tr, a.active_col = tc, a.tries = 0;
  const int cr = e.Row(w), cc = e.Col(w);
  if (cr == tr && cc == tc) return a.ask.ClearIf(ask) && ask.select() ? T::kAccept : 0;
  if (++a.tries > kArenaTries || row_len < 2) {
    a.ask.ClearIf(ask);
    return 0;
  }
  // next to the target in its row (set inside the move that carries this press), then one press onto it
  const bool from_left = tc > 0;
  a.jump_pending = true, a.jump_row = tr, a.jump_col = from_left ? tc - 1 : tc + 1;
  a.jump_target_row = tr, a.jump_target_col = tc;
  a.jump_until = frame + 1;
  return from_left ? kPressRight : kPressLeft;
}

// A SELECT ARENA grid, at the fill of its mixin `w`: the tile jump / pick and the wheel. The press bits; `done` when nothing
// is left.
template <class T = Traits, class St, class Env>
inline uint32_t ArenaStep(St& a, Env& e, uint32_t w, uint64_t frame, bool& done) {
  a.jump_pending = false;  // (as GridStep)
  if (!e.Current(w)) {  // another grid has the tiles (a tab change, a new screen): its old asks are dropped (the words read)
    if (const mouse_ask::Count wheel = a.wheel.Load(); wheel.n) a.wheel.ClearIf(wheel);
    if (const mouse_ask::Ask ask = a.ask.Load(); ask.target >= 0) a.ask.ClearIf(ask);
    done = true;
    return 0;
  }
  const uint32_t press = frame >= a.step_next ? ArenaPress<T>(a, e, w, frame) : 0;
  if (a.ask.Load().target < 0 && a.wheel.Load().n == 0) done = true;
  if (press) a.step_next = frame + T::kGap;
  return press;
}

}  // namespace wwe2k14::mouse_grid_core
