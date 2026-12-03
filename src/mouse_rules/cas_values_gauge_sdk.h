// wwe2k14 - S114 CASHELD: the gauges of the CAS ATTRIBUTES / HIT POINT RATIO pages (SDK side; src\mouse_rules\cas_values_sdk.h
// includes this file). A click on row k's gauge sets the value under the pointer, a drag moves it. The value is moved the game's
// own way: the core's HELD value walk (mouse_mixin_page_rules.h StepValueHeld: LEFT / RIGHT held in the mixin's held word +60,
// which the pages' per-frame slot 16 reads through their repeat counter: sub_833F43B8 / sub_833F3690), so the step sound, the
// arrow blink and the game's clamp (ATTRIBUTES 1 .. the class cap, sub_827D9E28; HIT POINT RATIO 15 .. 55) are the game's.
// This hook only finds the gauge under the pointer and aims that walk: the core's own bar lookup cannot, because a row's gauge is
// element cap_l + 4k while its label steps by 1 (Value::bar takes the label's step). The rows, the arrows and the walk are
// the kRules rows' (cas_values.inc).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wwe2k14::mouse_cas_values_gauge {

namespace cv = ::wwe2k14::cas_values_rules;
namespace mr = ::wwe2k14::mouse_mixin_page_rules;

// The gauge page that has the input (the core's last matched page is one of the two classes), 0 when none.
inline uint32_t GaugePage(const mr::Rule** rule, const cv::Gauges** g) {
  auto& s = mouse_mixin_page::S();
  if (!mouse_mixin_page::Up()) return 0;
  const int ri = s.rule.load();
  const uint32_t obj = s.obj.load();
  if (ri < 0 || ri >= s.table_count || !obj) return 0;
  const mr::Rule& r = s.table[ri];
  const cv::Gauges* gg = cv::GaugesOf(r.page_vt);
  if (!gg || obj < r.page_off) return 0;
  const uint32_t page = obj - r.page_off;
  if (mouse_hit::Word(page) != r.page_vt) return 0;
  if (rule) *rule = &r;
  if (g) *g = gg;
  return page;
}

inline bool Drawn(const mr::Rule& r, uint32_t page, int32_t element, mr::Box& b) {
  b = mouse_mixin_page::Env{}.ElementBox(r, page, element);
  return b.set;
}

// Row k's gauge: its drawn caps and its vertical band (the caps' height, held to half the pitch to a drawn neighbour: the
// ATTRIBUTES caps are 32 px tall on a 24 px row pitch). False when the game did not draw it.
struct Bar {
  float l0 = 0, l1 = 0, r0 = 0, r1 = 0, y0 = 0, y1 = 0;
};
inline bool BarOf(const mr::Rule& r, uint32_t page, const cv::Gauges& g, int k, Bar& b) {
  mr::Box l, rc;
  const int32_t cap = g.cap_l + k * cv::kGaugeStep;
  if (!Drawn(r, page, cap, l) || !Drawn(r, page, cap + cv::kGaugeCapR, rc)) return false;
  b.l0 = l.x0, b.l1 = l.x1, b.r0 = rc.x0, b.r1 = rc.x1;
  const float cy = (l.y0 + l.y1) * 0.5f;
  float half = (l.y1 - l.y0) * 0.5f;
  for (int n : {k - 1, k + 1}) {
    mr::Box o;
    if (n < 0 || n >= g.rows || !Drawn(r, page, g.cap_l + n * cv::kGaugeStep, o)) continue;
    half = std::min(half, std::abs((o.y0 + o.y1) * 0.5f - cy) * 0.5f);
  }
  b.y0 = cy - half, b.y1 = cy + half;
  return true;
}

// The value a gauge point means, held to the row's value range (the rule's Value min / max: the game's floor, and the top of the
// scale; an ATTRIBUTES target past the class cap stalls the walk at the cap: the game's clamp, sub_827D9E28).
inline int Target(const mr::Rule& r, const cv::Gauges& g, const Bar& b, float ux) {
  const int v = cv::GaugeValueAt(ux, b.l0, b.l1, b.r0, b.r1, g.scale);
  return std::clamp(v, r.value.min, r.value.max);
}

// Aim the core's held value walk at row `row`, value `target` (what mr::Click's bar branch arms), then arm the page's step.
inline void Aim(const mr::Rule& r, int row, int target, float ux, float uy) {
  auto& s = mouse_mixin_page::S();
  mouse_mixin_page::Env e;
  const mr::Cell c = mr::Aim(e, r, s.obj.load(), mr::Cell{0, row, true});
  if (!c.ok) return;
  s.drag = {};  // the core's own bar drag stays off: this hook drags
  s.click_frame = e.Frame();
  const uint64_t serial = ++s.serial;
  s.value_target = mr::PackValue(target, serial);
  s.want = mr::Pack(mr::Want{true, true, c.col, c.row, e.Scripted(), mr::kValBar}, serial);
  mouse_mixin_page::Arm();
  mouse_mixin_page::LogAim(ux, uy);
}

struct DragRow {  // UI thread: the gauge a left click started on
  uint32_t page = 0;
  int row = -1, last = -1;
};
inline DragRow& D() {
  static DragRow d;
  return d;
}

inline bool OnClick(float ux, float uy) {
  DragRow& d = D();
  d = DragRow{};
  const mr::Rule* r = nullptr;
  const cv::Gauges* g = nullptr;
  const uint32_t page = GaugePage(&r, &g);
  if (!page) return false;
  for (int k = 0; k < g->rows; ++k) {
    Bar b;
    if (!BarOf(*r, page, *g, k, b) || ux < b.l0 || ux >= b.r1 || uy < b.y0 || uy >= b.y1) continue;
    const int target = Target(*r, *g, b, ux);
    // a script's click holds no drag (it sends no release), as the core's bar click
    if (!mouse_script::Scripted()) d = DragRow{page, k, target};
    REXLOG_INFO("[wwe2k14][mouse_cas_values] {} gauge row {} set {} at ({:.0f},{:.0f})", r->name, k, target, ux, uy);
    Aim(*r, k, target, ux, uy);
    return true;
  }
  return false;  // off the gauges: the core's rows / arrows take it
}

inline bool OnDrag(float ux, float uy) {
  DragRow& d = D();
  const mr::Rule* r = nullptr;
  const cv::Gauges* g = nullptr;
  const uint32_t page = GaugePage(&r, &g);
  if (!page || page != d.page || d.row < 0) return false;
  Bar b;
  if (!BarOf(*r, page, *g, d.row, b)) return true;  // not drawn this frame: the drag stays the gauge's
  const int target = Target(*r, *g, b, ux);
  if (target == d.last) return true;
  d.last = target;
  Aim(*r, d.row, target, ux, uy);
  return true;
}

inline bool OnUp() { return GaugePage(nullptr, nullptr) != 0; }

}  // namespace wwe2k14::mouse_cas_values_gauge
