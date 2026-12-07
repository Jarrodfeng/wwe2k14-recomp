// wwe2k14 - S111 MOUSEMIXIN: the SDK layer of the generic mixin-page mouse (rules and logic: src\mouse_mixin_page_rules.h; design:
// docs\research\s111\CREATEIN_MOVES.md). Menu pages that take their input through the shared front-end input mixin (Create-A-Finisher,
// Create-a-Moveset, Create-an-Entrance first pages) are served by the press hook (src\mouse_press.h) and the game's own move: a hover
// presses the mixin's own direction bits toward the cell under the pointer (the game's move draws the highlight), a click walks
// there and presses the accept bit, an LB / RB indicator click is one press of that button.
// Three entry points, each one line in the hooks (hand-back of lane MOUSEMIXIN):
//   OnFill(m, pad)      game thread, the sub_823BD788 post-hook (after mouse_press::OnFill): notes the page that has the input.
//   OnMove(ux, uy)      UI thread, the pointer moved (1280 x 720 units): hover-select.
//   OnClick(ux, uy)     UI thread, a left click: true when the page took it.
// S114 MOUSECORE: OnDrag(ux, uy) (a move with the left button held: a value bar's drag), OnRelease() (the left button's release),
// OnWheel(detents) (one UP / DOWN per notch on a page whose rows scroll); the rows are src\mouse_rules\<family>.inc.
// S114 MOUSECORE2: a held-word rule's step leaves its held bits (StepResult::held) for the same fill's OnFill, which ORs them into
// the mixin's held word +60 after the game's fill (mouse_press::OnFill writes the press word +56 only); ElementBox resolves the
// layout's id remap by the rule's Cells::remap, IndexBox serves the group / record cells, ArrowBox the page arrows, TabBox the
// LB / RB element read from a page word.
// The rects (S111 FIXMIXIN): a rule is settled only when its element rule is [C]; its cell's box is then where the game drew that
// row's band (the whole row; else its label: mouse_mixin_page_rules.h DrawnCellBox) in the newest complete frame
// (src\ui_box_recorder_core.h Find over G(), recorded by src\ui_box_recorder.h), never a computed place.
// An unsettled rule, or a row the game did not draw (hidden: element +144 set; not drawn lately), has no rect: nothing is pressed.
// Each new aim logs one line: "[wwe2k14][mouse_mixin] RULE: hover|click row R col C at (X,Y)".
#pragma once

#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/system/kernel_state.h>

#include <atomic>
#include <cstdint>

#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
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
static_assert(mr::kLayElems == mouse_layout::kLayElems && mr::kLayElemCount == mouse_layout::kLayElemCount &&
              mr::kLayById == mouse_layout::kLayById && mr::kLayRemap == mouse_layout::kLayRemap &&
              mr::kLayElemStride == mouse_layout::kElemStride && mr::kLayRecordStride == mouse_layout::kRecordStride &&
              mr::kNodeChildren == mouse_layout::kNodeChildren && mr::kNodeChildCount == mouse_layout::kNodeChildCount);

inline mr::State& S() {
  static mr::State s;
  return s;
}
// S114 TABSTRIP: the SIDE State (mouse_mixin_page_rules.h Rule::side): a container's own mixin that fills in the same tick as its
// shown page's (the Universe container 10050), noted apart so neither fill resets the other's aims.
inline mr::State& S2() {
  static mr::State s;
  static const bool side = (s.side = true);
  (void)side;
  return s;
}

struct Env {
  uint32_t Rd(uint32_t a) const { return mouse_hit::Word(a); }
  uint64_t Frame() const { return g_guest_frame.load(std::memory_order_relaxed); }
  bool Scripted() const { return mouse_script::Scripted(); }
  bool ScriptBusy() const { return g_input_script.Busy(); }
  // The box the game drew element INDEX `index` of the rule's layout in, in the newest complete frame (1280 x 720 units, as
  // OnMove's): the recorder keys its boxes by the index in the layout's element array (ui_box_recorder.h ElementIndex). S114
  // PLACEBOX: none drawn lately and the rule has Cells::placed_record: the box the layout places it in under the page's record.
  // S114 ROWBOX: `nth` = which draw of the element in that frame (mr::Adapter::draw: a list drawing one record per row); the
  // PLACEBOX fallback is for the first draw only.
  mr::Box IndexBox(const mr::Rule& r, uint32_t page, int32_t index, int nth = 0) const {
    if (!r.cells.settled || index < 0 || nth < 0) return {};
    const uint32_t X = mr::LayoutOf(*this, r, page);
    if (!X || index >= int32_t(Rd(X + mr::kLayElemCount))) return {};
    ui_box::Drawn d;
    if (ui_box::Find(ui_box::G(), g_guest_frame.load(std::memory_order_acquire), X, index, nth, d))
      return mr::Box{d.box.x0, d.box.y0, d.box.x1, d.box.y1, d.box.set};
    const int32_t key = nth ? -1 : mr::PlacedKey(*this, r, page);  // S114 WM30LIST: a page word or the rule's constant key
    if (key < 0) return {};
    const mouse_hit::Rect b = mouse_layout::PlacedBox(X, key, index);
    return mr::Box{b.x0, b.y0, b.x1, b.y1, b.set};
  }
  // The box of element `element` in the rule's numbering: the getter's index (mr::LayoutIndex: on a layout with the id remap,
  // sub_82411690, a key resolved or an index taken by Cells::remap; refused by default, as S111's mouse_layout::Element did).
  // S114 ROWBOX: `nth` as IndexBox's.
  mr::Box ElementBox(const mr::Rule& r, uint32_t page, int32_t element, int nth = 0) const {
    if (!r.cells.settled || element < 0) return {};
    const uint32_t X = mr::LayoutOf(*this, r, page);
    const int32_t i = X ? mr::LayoutIndex(*this, X, element, r.cells.remap) : -1;
    return i < 0 ? mr::Box{} : IndexBox(r, page, i, nth);
  }
  // The row's whole band, from the game's draws (mouse_mixin_page_rules.h DrawnCellBox).
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const {
    return mr::DrawnCellBox(*this, r, page, col, row);
  }
  mr::Box TabBox(const mr::Rule& r, uint32_t page, uint32_t, bool rb) const {
    return ElementBox(r, page, mr::TabElement(*this, r, page, rb));
  }
  // S114 MATCHSETUPREST: the LT / RT indicators (mouse_mixin_page_rules.h TriggerElement).
  mr::Box TriggerBox(const mr::Rule& r, uint32_t page, uint32_t, bool rt) const {
    return ElementBox(r, page, mr::TriggerElement(*this, r, page, rt));
  }
  // S114 MOUSECORE2: the page arrows (Cells::left_element / right_element).
  mr::Box ArrowBox(const mr::Rule& r, uint32_t page, uint32_t, bool right) const {
    return ElementBox(r, page, right ? r.cells.right_element : r.cells.left_element);
  }
};

// The armed action's step (mouse_press::Step): the rule's next press for the mixin; its held bits wait for this fill's OnFill.
inline uint32_t StepFn(uint32_t mixin, bool& done) {
  Env e;
  const mr::StepResult r = mr::Step(S(), e, mixin);
  mr::NoteHeld(S(), mixin, r.held, e.Frame());
  done = r.done;
  return r.bits;
}

// S114 TABSTRIP: the side State's armed step (a side row has no held walk).
inline uint32_t StepFn2(uint32_t mixin, bool& done) {
  Env e;
  const mr::StepResult r = mr::Step(S2(), e, mixin);
  done = r.done;
  return r.bits;
}

inline void OnFill(uint32_t m, uint32_t pad) {
  if (!m || pad != uint32_t(g_mouse_user.load(std::memory_order_relaxed))) return;
  Env e;
  mr::NoteFill(S(), e, m);
  mr::NoteFill(S2(), e, m);  // S114 TABSTRIP: the side State notes side rows only
  // S114 MOUSECORE2: the step's held bits, after the game's fill (the tick cleared +60 before the fills: sub_823BD358 +40).
  if (const uint32_t held = mr::TakeHeld(S(), m, e.Frame())) {
    uint8_t* word = REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(m + mr::kMHeldWord);
    rex::memory::store_and_swap<uint32_t>(word, rex::memory::load_and_swap<uint32_t>(word) | held);
  }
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
  // cell, kind and rule; not the serial: the rule goes in the serial's 16 bits (S114 ARROWS review: Want::val is bits 56..58, so a
  // rule index shifted to 48 would reach it from rule 256 on)
  const uint64_t key = (packed & ~(0xFFFFull << 32)) | (uint64_t(uint32_t(ri) & 0xFFFF) << 32);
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
  if (mr::Click(S2(), e, ux, uy)) {  // S114 TABSTRIP: the side page (Click answers false while it is not up)
    if (const uint32_t obj = S2().obj.load()) mouse_press::Arm(obj, &StepFn2);
    return true;
  }
  if (!mr::Click(S(), e, ux, uy)) return false;
  Arm();
  LogAim(ux, uy);
  return true;
}

// UI thread (S114 MOUSECORE): a move with the left button held: on the value bar a click started on, its target follows the
// pointer. False = no bar drag (the listener then treats it as a move).
inline bool OnDrag(float ux, float uy) {
  Env e;
  if (!mr::Drag(S(), e, ux, uy)) return false;
  Arm();
  return true;
}
// UI thread: the left button was released (the bar drag ends).
inline void OnRelease() { mr::Release(S()); }
// UI thread: the wheel on the page that has the input, when its rows scroll (or, S114 MOUSECORE2, a wheel_pages rule): one press per
// notch.
inline bool OnWheel(int detents) {
  Env e;
  if (!mr::Wheel(S(), e, detents)) return false;
  Arm();
  return true;
}

// UI thread: the page State's page has the input. Its readers then read S() (mouse_frontend_sdk Live, the gauge / attribute
// families' OnUp), so it answers for S() only: with the side page up, S() may hold a page that has stopped filling.
inline bool Up() {
  Env e;
  return mr::Up(S(), e);
}
// S114 TABSTRIP review: a mixin page of either State has the input (the listener's click gate before the SmartMenu path, the touch
// snap): the page State's or the side State's (a container's tabs).
inline bool AnyUp() {
  Env e;
  return mr::Up(S(), e) || mr::Up(S2(), e);
}

}  // namespace wwe2k14::mouse_mixin_page
