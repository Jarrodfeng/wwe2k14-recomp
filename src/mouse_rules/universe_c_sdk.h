// universe_c: the SDK part of the family (S114 MS_UNIVERSE_C; included by src\mouse_creation.h after its SDK headers).
// The WWE Universe superstar ATTRIBUTE editor (unit 10127, page vt 0x82045B20): a click on an attribute's bar sets the value
// under the pointer, a drag moves it. The page does not step its values from the press word the core's value walk presses
// into: its LEFT / RIGHT handler (object slot 16, sub_828F7DE8) reads the HELD word (mixin + 60) with its own repeat counter
// (page + 328: one step per 5 held ticks, then 2 per 2 ticks), so the value is set through the page's own setter
// sub_828F7808(page, row, value) (it clamps to 1 .. the class cap and stores the byte page + 280 + row) at the fill of the
// page's mixin, after walking the row there with the page's own UP / DOWN. The draw (slot 22, sub_828F8590 -> sub_828F8178)
// re-reads the 14 bytes every frame. Not done by this path: the step sound and the arrow blink the pad's step plays.
// S114 review: the bars' boxes are the core's own (mouse_mixin_page::Env::ElementBox: the recorder's element index, a layout id
// remap refused as the row's cells refuse it), and a plain move waits while a set is still walking (OnMove: mouse_press holds one
// armed action, and the core's hover would arm over it, losing the click's set).
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

#include "guest_call.h"

REX_EXTERN(__imp__sub_828F7808);

namespace wwe2k14::mouse_universe_c {

namespace uc = ::wwe2k14::universe_c_rules;
namespace mr = ::wwe2k14::mouse_mixin_page_rules;

inline uint32_t Rd(uint32_t a) { return mouse_hit::Word(a); }

// The attribute page that has the input (the core's last matched page is this class), 0 when none; `rule` = its row in kRules.
inline uint32_t AttrPage(const mr::Rule** rule = nullptr) {
  auto& s = mouse_mixin_page::S();
  const int ri = s.rule.load();
  const uint32_t obj = s.obj.load();
  if (ri < 0 || ri >= s.table_count || !obj || s.table[ri].page_vt != uc::kAttrPageVt) return 0;
  const uint32_t page = obj - uc::kAttrMixin;
  if (Rd(page) != uc::kAttrPageVt) return 0;
  if (rule) *rule = &s.table[ri];
  return page;
}

// The box the game drew element `element` of the rule's layout [page + 336] in (the core's lookup), false when not drawn.
inline bool Drawn(const mr::Rule& r, uint32_t page, int32_t element, mr::Box& b) {
  b = mouse_mixin_page::Env{}.ElementBox(r, page, element);
  return b.set;
}

// Row k's bar: the drawn boxes of its two end caps (children 0 / 2 of group 77 + k), and its vertical band (half the pitch to
// the next drawn row each side; the caps' own height when no neighbour is drawn). False when the game did not draw it.
struct Bar {
  float l0 = 0, l1 = 0, r0 = 0, r1 = 0, y0 = 0, y1 = 0;
};
inline bool BarOf(const mr::Rule& r, uint32_t page, int k, Bar& b) {
  mr::Box l, rc;
  const int32_t base = uc::kAttrFirstElement + k * uc::kAttrElementStep;
  if (!Drawn(r, page, base + uc::kAttrCapL, l) || !Drawn(r, page, base + uc::kAttrCapR, rc)) return false;
  b.l0 = l.x0, b.l1 = l.x1, b.r0 = rc.x0, b.r1 = rc.x1;
  const float cy = (l.y0 + l.y1) * 0.5f;
  float half = (l.y1 - l.y0) * 0.5f;
  for (int n : {k - 1, k + 1}) {
    mr::Box o;
    if (n < 0 || n >= uc::kAttrRows || !Drawn(r, page, uc::kAttrFirstElement + n * uc::kAttrElementStep + uc::kAttrCapL, o)) continue;
    half = std::max(half, std::abs((o.y0 + o.y1) * 0.5f - cy) * 0.5f);
  }
  b.y0 = cy - half, b.y1 = cy + half;
  return true;
}

// The bar under the point: its row and the value there.
inline bool BarAt(const mr::Rule& r, uint32_t page, float ux, float uy, int& row, int& value) {
  for (int k = 0; k < uc::kAttrRows; ++k) {
    Bar b;
    if (!BarOf(r, page, k, b) || ux < b.l0 || ux > b.r1 || uy < b.y0 || uy > b.y1) continue;
    row = k, value = uc::AttrValueAt(ux, b.l0, b.l1, b.r0, b.r1);
    return true;
  }
  return false;
}

// UI thread -> game thread: the pending set (the latest click / drag wins): the row and the value with who set them, ONE mouse_ask
// word (target = mouse_ask::RowCol(row, value), act 1), stored by one arm and read in one load; the step drops only the word it read,
// so a drag's newer value stored meanwhile is set at the next fill (S114 ARMSERIAL: four atomics before, a page / row / value of two
// arms could be read together). The page is the armed mixin's (mouse_press::Arm(page + kAttrMixin)): the step's own `m`.
struct Set {
  mouse_ask::AskCell ask;
  // Game thread: the press arm the walk budget is for (mouse_press::Serial: each arm starts it over, as the UI's store did), presses left
  uint32_t arm = 0;
  int budget = 0;
};
inline Set& S() {
  static Set s;
  return s;
}
struct DragRow {  // UI thread: the bar a left click started on
  uint32_t page = 0;
  int row = -1;
};
inline DragRow& D() {
  static DragRow d;
  return d;
}

// mouse_press::CtxStep at the fill of the page's mixin: walk the row with UP / DOWN, then the page's own setter once.
inline uint32_t AttrStep(PPCContext& ctx, uint8_t* base, uint32_t m, bool& done) {
  Set& s = S();
  if (const uint32_t arm = mouse_press::Serial(); arm != s.arm) s.arm = arm, s.budget = 2 * uc::kAttrRows + 2;  // a new arm
  const mouse_ask::Ask a = s.ask.Load();  // the row, the value and who set them, one load
  const uint32_t page = m - uc::kAttrMixin;
  const int row = a.select() ? mouse_ask::RowOf(a.target) : -1;
  // The set ends (made, or no longer possible): the word read is dropped, only while it is still that word (a drag's newer value
  // stored since keeps the action on: done false, set at the next fill)
  const auto end = [&] {
    done = s.ask.ClearIf(a);
    return 0u;
  };
  if (Rd(page) != uc::kAttrPageVt || row < 0 || row >= uc::kAttrRows) return end();
  const int cur = int(Rd(page + uc::kAttrRow));
  if (cur != row) {
    if (s.budget-- <= 0) return end();  // the row did not follow: give up
    done = false;
    return cur < row ? mouse_press::kDown : mouse_press::kUp;
  }
  scene_director::Caller call(ctx, base);
  call(__imp__sub_828F7808, {page, uint64_t(uint32_t(row)), uint64_t(uint32_t(mouse_ask::ColOf(a.target)))});
  return end();
}

inline void Arm(uint32_t page, int row, int value) {
  S().ask.Click(mouse_ask::Ask{mouse_ask::RowCol(row, value), 1}, mouse_script::ArmedBy());  // row, value, source: one store
  mouse_press::Arm(page + uc::kAttrMixin, &AttrStep);
}

// A plain move while this page's set is still armed and live is taken (and dropped): the core's hover would replace it.
inline bool OnMove(float, float) {
  const uint32_t page = AttrPage();
  return page && mouse_press::P().ctx_step.load() == &AttrStep && mouse_press::Live(page + uc::kAttrMixin);
}

inline bool OnClick(float ux, float uy) {
  DragRow& d = D();
  d = DragRow{};
  const mr::Rule* r = nullptr;
  const uint32_t page = AttrPage(&r);
  int row = -1, value = 0;
  if (!page || !r || !BarAt(*r, page, ux, uy, row, value)) return false;  // off the bars: the core's row rule takes it
  d.page = page, d.row = row;
  REXLOG_INFO("[wwe2k14][mouse_universe_c] attribute row {} set {} at ({:.0f},{:.0f})", row, value, ux, uy);
  Arm(page, row, value);
  return true;
}

inline bool OnDrag(float ux, float uy) {
  DragRow& d = D();
  const mr::Rule* r = nullptr;
  const uint32_t page = AttrPage(&r);
  if (!page || !r || page != d.page || d.row < 0) return false;
  Bar b;
  if (!BarOf(*r, page, d.row, b)) return false;
  Arm(page, d.row, uc::AttrValueAt(ux, b.l0, b.l1, b.r0, b.r1));
  return true;
}

inline bool OnUp() { return AttrPage() != 0 && mouse_mixin_page::Up(); }

}  // namespace wwe2k14::mouse_universe_c
