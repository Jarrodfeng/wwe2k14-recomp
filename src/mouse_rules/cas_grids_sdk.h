// wwe2k14 - S114 CASTHUMB: the cas_grids family's pointer code (SDK side; src\mouse_creation.h includes this file when it exists):
// the Create a Superstar thumbnail CAROUSELS (MENU SCREEN POSE, logo picker, parts panel, body templates). The decisions are pure
// and host-tested (src\mouse_rules\cas_grids.h ThumbPage / ThumbTarget / ThumbStepBits; docs\research\s114\CASTHUMB.md). The page
// that has the input is the one the mixin stepper noted at its fill (the carousels' registration rows in cas_grids.inc carry no cells).
//   - A hover over a shown slot takes the move and aims nothing: the selected item always sits in the middle slot, so a hover that
//     walked would scroll the list under a resting pointer (and on the parts panel every scroll puts the part on the superstar).
//   - A click on shown slot k (1..3) walks to the item the slot shows (cursor - 2 + k; cas_grids.h ThumbClickTarget: while a scroll
//     runs, of the cursor the slots were filled from) with the page's own UP / DOWN, one per scroll, then presses A (a click on the
//     middle slot = A at once). It needs no hover before it (a touch tap is a cold click).
//   - The wheel walks one item per notch (+ = the next item, as DOWN) from the item the cursor lands on (ThumbWheelTarget); notches
//     made while a walk runs add to its target.
// The slots' boxes are the layout's own placement of the five slot sprites (element 779 + k of [P+656] under the page's record
// [P+448] and group element [P+452], the page's draw sub_833B3E60), as mouse_cas_core::RowBox places the CAS list bars: the slot
// sprites are drawn only in some item states (the parts panel shows them on locked parts only), so the draw recorder cannot place them.
// Each walk logs one line: "[wwe2k14][mouse_thumbs] click|wheel: item T of N (cursor C)".
#pragma once

#include <cstdint>

#include "../mouse_ask.h"  // S114 ARMSERIAL: the walk with its source and serial, one word

namespace wwe2k14::mouse_cas_thumbs {

namespace mr = mouse_mixin_page_rules;
namespace cg = mouse_mixin_page_rules::cas_grids;
namespace ml = mouse_layout;

struct GuestRd {
  uint32_t Rd(uint32_t a) const { return mouse_hit::Word(a); }
};
inline mr::Reader Rd() {
  static const GuestRd g;
  return mr::Reader::Of(g);
}

// UI thread -> game thread: the walk, ONE mouse_ask word (target, act 1 = press A on arrival, who armed it, its serial: a new
// serial = a new walk). The mixin it is for is the armed one (mouse_press::Arm(mixin, &ThumbStep): the step's own `mixin`; S114
// ARMSERIAL, a second atomic written before the word before).
inline mouse_ask::AskCell g_aim;

// The carousel page's mixin that has the input now, 0 when none.
inline uint32_t Mixin() {
  mouse_mixin_page::Env e;
  mr::State& s = mouse_mixin_page::S();
  if (!mr::Up(s, e)) return 0;
  const mr::Rule* r = mr::InputRule(s);
  const uint32_t obj = s.obj.load();
  return r && r->page_off == cg::kThumbMixin && cg::ThumbPageOf(r->page_vt) && obj > cg::kThumbMixin ? obj : 0;
}

// Slot k's box in the 1280 x 720 screen (not set when the page's record / group / slot element is not there).
inline ml::Rect SlotBox(uint32_t page, int k) {
  const uint32_t X = page ? mouse_hit::Word(page + cg::kThumbLayout) : 0;
  const ml::Place c = ml::EnterNode(ml::Root(), ml::Record(X, int32_t(mouse_hit::Word(page + cg::kThumbRecord))));
  const ml::Place g = ml::EnterGroup(c, ml::Element(X, int32_t(mouse_hit::Word(page + cg::kThumbGroup))));
  return ml::LeafBox(g, ml::Element(X, uint32_t(cg::kThumbSlotFirst + k)));
}
// The shown slot under the point, -1 when none.
inline int SlotAt(uint32_t page, float ux, float uy) {
  for (int k = cg::kThumbShownFirst; k <= cg::kThumbShownLast; ++k)
    if (SlotBox(page, k).Contains(ux, uy)) return k;
  return -1;
}

// Game thread (mouse_press's fill post-hook, after the game's fill): one fill of the walk.
inline uint32_t ThumbStep(uint32_t mixin, bool& done) {
  static uint16_t s_serial = 0;
  static cg::ThumbWalk s_walk;
  const mouse_ask::Ask aim = g_aim.Load();  // the target, the accept and the walk's serial, one load
  if (aim.serial != s_serial) {  // a new walk: its own budgets
    s_serial = aim.serial;
    s_walk = cg::ThumbWalk{mixin, aim.target, aim.select()};
  }
  // (an OS walk armed before a script started: the press sink drops it, src\mouse_press_stand.h, S114 SCRIPTSTAND)
  return cg::ThumbStepBits(Rd(), mixin, s_walk, done);
}

// UI thread: arm a walk to `target` on `mixin` (accept = press A on arrival).
inline void Walk(uint32_t mixin, int target, int n, int cur, bool accept, const char* what) {
  g_aim.Click(mouse_ask::Ask{target, accept ? 1u : 0u}, mouse_script::ArmedBy());  // the target, the accept, the source: one store
  mouse_press::Arm(mixin, &ThumbStep);
  REXLOG_INFO("[wwe2k14][mouse_thumbs] {}: item {} of {} (cursor {})", what, target, n, cur);
}

inline bool Up() { return Mixin() != 0; }

// A hover over a shown slot is taken and aims nothing (header comment).
inline bool OnMove(float ux, float uy) {
  const uint32_t m = Mixin();
  return m && SlotAt(m - cg::kThumbMixin, ux, uy) >= 0;
}

inline bool OnClick(float ux, float uy) {
  const uint32_t m = Mixin();
  const uint32_t page = m ? m - cg::kThumbMixin : 0;
  const int k = page ? SlotAt(page, ux, uy) : -1;
  if (k < 0) return false;
  const cg::ThumbPage* p = cg::ThumbPageOf(mouse_hit::Word(page));
  const int n = p ? cg::ThumbCount(Rd(), *p, page) : 0, cur = p ? cg::ThumbCursor(Rd(), *p, page) : -1;
  const int t = p ? cg::ThumbClickTarget(Rd(), *p, page, k) : -1;
  if (t >= 0) Walk(m, t, n, cur, true, "click");
  return true;
}

inline bool OnWheel(int detents) {
  const uint32_t m = Mixin();
  const uint32_t page = m ? m - cg::kThumbMixin : 0;
  const cg::ThumbPage* p = page ? cg::ThumbPageOf(mouse_hit::Word(page)) : nullptr;
  if (!p || !detents) return false;
  const int n = cg::ThumbCount(Rd(), *p, page), cur = cg::ThumbCursor(Rd(), *p, page);
  if (n <= 0 || cur < 0 || cur >= n) return true;
  // notches made while a walk of ours runs on this page add to its target (the cursor moves only when each scroll ends)
  const bool going = mouse_press::Live(m) && mouse_press::P().step.load() == &ThumbStep;  // (Live: armed for m)
  const int t = cg::ThumbWheelTarget(Rd(), *p, page, going ? g_aim.Load().target : -1, detents);
  if (t >= 0) Walk(m, t, n, cur, false, "wheel");
  return true;
}

}  // namespace wwe2k14::mouse_cas_thumbs
