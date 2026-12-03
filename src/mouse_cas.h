// wwe2k14 - S111 MOUSECAS: the mouse in the Create a Superstar editor's list pages (HEAD / BODY / CLOTHING and the lists under them):
// hover MOVES the game's own row cursor (it draws its own highlight, a switch to the controller continues from it), a left click
// moves it and presses A. docs\research\s111\CREATEINPUT.md; the pure rules are src\mouse_cas_core.h (unit tools\menus\mouse_cas_selftest.py).
// The page P = [H+948] of the editor host H takes UP / DOWN / A through its input mixin at P+28: the step armed on it (src\mouse_press.h
// Arm) presses UP / DOWN each tick the game fills that mixin until the row P+48 is the one under the pointer, then A on a click.
// Row rects: the page's own layout (mouse_cas_core RowAt). The mouse stands down while a cas_driver owner (go-to / pick / row verb) presses.
// A point on no row of a settled list page is not taken: the listener's other handlers see it as before this lane.
// S114 ARMCORES: the row and the click are ONE mouse_ask word (they were separate atomics: a step could read a hover's older row
// with a new click's flag and press A on the wrong row, and its `click = false` could drop a click stored meanwhile); the step's move
// count is the game thread's own, started over when the word's serial changes; the hover memory is the UI thread's own.
// Out of scope (own rect readers): the tab bar (LB / RB, and its LB / RB indicators), the part edit page, parts panel, colour picker,
// OTHER tab, slider / EDIT LAYERS overlays.
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>

#include <atomic>
#include <cstdint>

#include "cas_driver.h"
#include "mouse_ask.h"  // the row and the click with who armed them, one word with its serial
#include "mouse_script_core.h"  // ArmedBy
#include "mouse_cas_core.h"
#include "mouse_cas_tabs.h"  // S111 FIXCAS: the tab dots' span, named in a missed click's log line
#include "mouse_press.h"
#include "scenario.h"  // kSequenceManagerPtr

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus_log);

namespace wwe2k14::mouse_cas {

namespace core = mouse_cas_core;
static_assert(core::kUp == mouse_press::kUp && core::kDown == mouse_press::kDown && core::kAccept == mouse_press::kAccept &&
              core::kLb == mouse_press::kLb && core::kRb == mouse_press::kRb);

struct Ask {
  // UI thread -> game thread: the row the pointer is on (the step's target) and act 1 = a click (press A once there), one word.
  mouse_ask::AskCell ask;
  // UI thread: the row the last move armed (a move within one row arms once) on this page (a row of the page a click opened is new).
  int hover = -1;
  uint32_t hover_page = 0;
  // Game thread: the UP / DOWN presses sent for the ask whose serial is `walk` (core::kMaxMoves ends it; a new ask starts over).
  uint16_t walk = 0;
  int moves = 0;
};
inline Ask& A() {
  static Ask a;
  return a;
}

// The editor host (cas_goto::Host's rule: [[seq mgr]]+76 with the host vtable), 0 when the sequence is not the editor.
inline uint32_t Host() {
  const uint32_t mgr = core::Word(scenario::kSequenceManagerPtr), seq = mgr ? core::Word(mgr) : 0;
  const uint32_t h = seq ? core::Word(seq + 76) : 0;
  return h && core::Word(h) == core::kHostVtable ? h : 0;
}
// UI thread: the editor is up, so the SmartMenu branches of the mouse do not apply.
inline bool Up() { return Host() != 0; }

// Game thread, at the game's fill of the list page's mixin for the mouse's pad.
inline uint32_t ListStep(uint32_t mixin, bool& done) {
  if (cas_driver::g_owner != cas_driver::kNone) {  // a driver presses the editor: stand down
    done = true;
    return 0;
  }
  Ask& a = A();
  const mouse_ask::Ask k = a.ask.Load();  // the row, the click and who armed them, one load
  if (k.serial != a.walk) a.walk = k.serial, a.moves = 0;
  if (core::Word(mixin + mouse_press::kPressWord)) {  // the player's own press in this tick wins (S111 WIRE): the ask ends (as read)
    a.ask.ClearIf(k);
    done = true;
    return 0;
  }
  const uint32_t P = mixin - core::kPMixin, H = Host();
  if (!H || core::ListPageOf(H) != P || !core::HostIdle(H)) {  // another page, or something is moving: drop the ask
    done = true;
    return 0;
  }
  const uint32_t bits = core::ListPressOf(mixin, k.target, k.select(), a.moves, done);
  if (bits == core::kUp || bits == core::kDown) ++a.moves;
  return bits;
}

inline uint32_t PageNow() {
  const uint32_t H = Host();
  return H && core::HostIdle(H) ? core::ListPageOf(H) : 0;
}

// S111 FIXCAS: the gate that refuses a point, in the order PageNow and RowAt test them.
inline const char* Refusal(uint32_t H) {
  if (!H) return "no editor host";
  if (!core::HostIdle(H)) return "the host is moving (its start, a message, a tab change, a transition or an overlay)";
  if (!core::ListPageOf(H)) return "the page is not a settled list page";
  return "no row under it";
}
// One line behind --wwe2k14_mouse_menus_log for every click and for every hover that arms a new row: the row taken, or the gate that
// refused it with the page's words and the boxes the hit test used (so a route's points can be checked against them).
inline void LogAsk(const char* what, float ux, float uy, int row) {
  if (!REXCVAR_GET(wwe2k14_mouse_menus_log)) return;
  const uint32_t H = Host(), P = H ? core::Word(H + core::kHPage) : 0;
  if (row >= 0) {
    REXLOG_INFO("[wwe2k14][mouse] cas {} at ({:.0f}, {:.0f}): row {} of {} (list page {:08X})", what, ux, uy, row,
                int32_t(core::Word(P + core::kPRowCount)), P);
    return;
  }
  const mouse_layout::Rect r0 = core::RowBox(P, 0), t0 = mouse_cas_tabs::TabBox(P, 0),
                           t3 = mouse_cas_tabs::TabBox(P, mouse_cas_tabs::kTabs - 1);
  REXLOG_INFO("[wwe2k14][mouse] cas {} at ({:.0f}, {:.0f}): not taken: {} (page {:08X} vtable {:08X} state {} result {}; {} rows, row 0 "
              "x {:.0f}..{:.0f} y {:.0f}..{:.0f}; tab dots x {:.0f}..{:.0f})",
              what, ux, uy, Refusal(H), P, core::Word(P), core::Word(P + core::kPState), core::Word(P + core::kPResult),
              int32_t(core::Word(P + core::kPRowCount)), r0.x0, r0.x1, r0.y0, r0.y1, t0.x0, t3.x1);
}

// UI thread: a move to the 1280 x 720 point (ux, uy): the cursor goes to the row under it, once per row of a page. True when the
// point is on a row (taken); false lets the listener's other handlers have it.
inline bool OnMove(float ux, float uy) {
  Ask& a = A();
  const uint32_t P = PageNow();
  const int row = P ? core::RowAt(P, ux, uy) : -1;
  if (row < 0) {
    a.hover = -1;
    return false;
  }
  if (row == a.hover && P == a.hover_page) return true;
  if (a.ask.Load().select() && mouse_press::Live(P + core::kPMixin)) return true;  // a pending click wins while its step can spend it
  a.hover_page = P, a.hover = row;
  a.ask.Click(mouse_ask::Ask{row, 0}, mouse_script::ArmedBy());  // the row as a hover (it replaces a click no step can spend any more)
  mouse_press::Arm(P + core::kPMixin, &ListStep);
  LogAsk("hover", ux, uy, row);
  return true;
}

// UI thread: a left click: true when it hit a row (the cursor goes there and A follows).
inline bool OnClick(float ux, float uy) {
  Ask& a = A();
  const uint32_t P = PageNow();
  const int row = P ? core::RowAt(P, ux, uy) : -1;
  if (row < 0) {
    LogAsk("click", ux, uy, -1);
    return false;
  }
  a.hover_page = P, a.hover = row;
  a.ask.Click(row, mouse_script::ArmedBy());  // the row and its A, one store
  mouse_press::Arm(P + core::kPMixin, &ListStep);
  LogAsk("click", ux, uy, row);
  return true;
}

}  // namespace wwe2k14::mouse_cas
