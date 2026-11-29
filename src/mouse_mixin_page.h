// wwe2k14 - S111 MOUSEMIXIN: the SDK layer of the generic mixin-page mouse (rules and logic: src\mouse_mixin_page_rules.h; design:
// docs\research\s111\CREATEIN_MOVES.md). Menu pages that take their input through the shared front-end input mixin (Create-A-Finisher,
// Create-a-Moveset, Create-an-Entrance first pages) are served by the press hook (src\mouse_press.h) and the game's own move: a hover
// presses the mixin's own direction bits toward the cell under the pointer (the game's move draws the highlight), a click walks
// there and presses the accept bit, an LB / RB indicator click is one press of that button.
// Three entry points, each one line in the hooks (hand-back of lane MOUSEMIXIN):
//   OnFill(m, pad)      game thread, the sub_823BD788 post-hook (after mouse_press::OnFill): notes the page that has the input.
//   OnMove(ux, uy)      UI thread, the pointer moved (1280 x 720 units): hover-select.
//   OnClick(ux, uy)     UI thread, a left click: true when the page took it.
// The rects (S111 FIXMIXIN): a rule is settled only when its element rule is [C]; its cell's box is then where the game drew that
// row's band (the whole row; else its label: mouse_mixin_page_rules.h DrawnCellBox) in the newest complete frame
// (src\ui_box_recorder_core.h Find over G(), recorded by src\ui_box_recorder.h), never a computed place.
// An unsettled rule, or a row the game did not draw (hidden: element +144 set; not drawn lately), has no rect: nothing is pressed.
// Each new aim logs one line: "[wwe2k14][mouse_mixin] RULE: hover|click row R col C at (X,Y)".
#pragma once

#include <rex/logging.h>

#include <atomic>
#include <cstdint>

#include "frame_stats.h"  // g_guest_frame
#include "input_script.h"  // g_mouse_user, g_input_script (Busy); it includes mouse_script_core.h (Scripted)
#include "mouse_layout.h"
#include "mouse_mixin_page_rules.h"
#include "mouse_press.h"
#include "ui_box_recorder_core.h"  // ui_box::G / Find: where the game drew an element (the recorder's hooks come after this file)

namespace wwe2k14::mouse_mixin_page {

namespace mr = mouse_mixin_page_rules;

static_assert(mr::kUp == mouse_press::kUp && mr::kDown == mouse_press::kDown && mr::kLeft == mouse_press::kLeft &&
              mr::kRight == mouse_press::kRight && mr::kAccept == mouse_press::kAccept && mr::kLb == mouse_press::kLb &&
              mr::kRb == mouse_press::kRb && mr::kMPressWord == mouse_press::kPressWord &&
              mr::kClickLive == mouse_press::kExpireFrames);

inline mr::State& S() {
  static mr::State s;
  return s;
}

struct Env {
  uint32_t Rd(uint32_t a) const { return mouse_hit::Word(a); }
  uint64_t Frame() const { return g_guest_frame.load(std::memory_order_relaxed); }
  bool Scripted() const { return mouse_script::Scripted(); }
  bool ScriptBusy() const { return g_input_script.Busy(); }
  // The box the game drew element `element` of the rule's layout in, in the newest complete frame (1280 x 720 units, as OnMove's).
  // mouse_layout::Element refuses an element number past the layout's or one the getter would remap (sub_82411690, not modelled).
  mr::Box ElementBox(const mr::Rule& r, uint32_t page, int32_t element) const {
    if (!r.cells.settled || element < 0) return {};
    const uint32_t X = mr::LayoutOf(*this, r, page);
    if (!X || !mouse_layout::Element(X, element)) return {};
    ui_box::Drawn d;
    if (!ui_box::Find(ui_box::G(), g_guest_frame.load(std::memory_order_acquire), X, element, 0, d)) return {};
    return mr::Box{d.box.x0, d.box.y0, d.box.x1, d.box.y1, d.box.set};
  }
  // The row's whole band, from the game's draws (mouse_mixin_page_rules.h DrawnCellBox).
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const {
    return mr::DrawnCellBox(*this, r, page, col, row);
  }
  mr::Box TabBox(const mr::Rule& r, uint32_t page, uint32_t, bool rb) const {
    return ElementBox(r, page, rb ? r.cells.rb_element : r.cells.lb_element);
  }
};

// The armed action's step (mouse_press::Step): the rule's next press for the mixin.
inline uint32_t StepFn(uint32_t mixin, bool& done) {
  Env e;
  const mr::StepResult r = mr::Step(S(), e, mixin);
  done = r.done;
  return r.bits;
}

inline void OnFill(uint32_t m, uint32_t pad) {
  if (!m || pad != uint32_t(g_mouse_user.load(std::memory_order_relaxed))) return;
  Env e;
  mr::NoteFill(S(), e, m);
}

inline bool Arm() {
  const uint32_t obj = S().obj.load();
  if (!obj) return false;
  mouse_press::Arm(obj, &StepFn);
  return true;
}

// UI thread: one line each time the page takes a NEW aim (a hover onto another cell, or any click), so a run shows the page took it.
inline void LogAim(float ux, float uy) {
  static std::atomic<uint64_t> s_last{0};
  const int ri = S().rule.load();
  const uint64_t packed = S().want.load();
  const mr::Want w = mr::Unpack(packed);
  if (ri < 0 || !w.valid) return;
  const uint64_t key = (packed & ~(0xFFFFull << 32)) ^ (uint64_t(uint32_t(ri)) << 48);  // cell, kind and rule; not the serial
  if (s_last.exchange(key) == key && !w.click) return;
  REXLOG_INFO("[wwe2k14][mouse_mixin] {}: {} row {} col {} at ({:.0f},{:.0f})", S().table[ri].name, w.click ? "click" : "hover", w.row,
              w.col, ux, uy);
}

// True when the move was the page's: the pointer is on a cell (aimed), or the page's pending click refused the hover (a later
// branch must not arm over it). A move on nothing goes on to the listener's other branches (S111 WIRE review).
inline bool OnMove(float ux, float uy) {
  Env e;
  if (!mr::Hover(S(), e, ux, uy)) return mr::Up(S(), e);  // up but refused = a pending click wins
  // Arm only for a target: a hover over nothing must not replace another path's armed press (mouse_press holds one at a time).
  if (!mr::Unpack(S().want.load()).valid) return false;
  Arm();
  LogAim(ux, uy);
  return true;
}

inline bool OnClick(float ux, float uy) {
  Env e;
  if (!mr::Click(S(), e, ux, uy)) return false;
  Arm();
  LogAim(ux, uy);
  return true;
}

// UI thread: a mixin page has the input (the listener's gate before the SmartMenu path).
inline bool Up() {
  Env e;
  return mr::Up(S(), e);
}

}  // namespace wwe2k14::mouse_mixin_page
