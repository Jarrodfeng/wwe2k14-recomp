// universe_c: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

#include <cstdint>

namespace wwe2k14::universe_c_rules {

// S114 MS_UNIVERSE_C: the WWE Universe superstar ATTRIBUTE editor (unit 10127; ctor sub_828F84A8). Row k (0..13) is group 77 + k of
// the layout [page + 336] (MnLayHD p12/7000 records AttrGaugeSet01..14): elements 742 + 9k .. 750 + 9k = the gauge's L cap, centre, R cap,
// the fill, the two arrows, the number, slash and total. The 15th row (14) has no gauge (A is enabled only there: sub_828F7998).
inline constexpr uint32_t kAttrPageVt = 0x82045B20;
inline constexpr uint32_t kAttrMixin = 28;       // the mixin (vt 0x82045A48) at page + 28
inline constexpr uint32_t kAttrRow = 48;         // the row (page + 48)
inline constexpr uint32_t kAttrLayout = 336;     // the layout pointer (page + 336)
inline constexpr int kAttrRows = 14;             // the gauge rows
inline constexpr int32_t kAttrFirstElement = 742, kAttrElementStep = 9;
inline constexpr int32_t kAttrCapL = 0, kAttrGauge = 1, kAttrCapR = 2;

// The value 0..100 at x on a bar whose end caps were drawn at [l0, l1] and [r0, r1]: the fill runs from the L cap's centre - 1 unit
// to the R cap's centre + 1 unit (caps 6 units wide, fill 98 wide from x -75: the file), linear, rounded, clamped.
inline int AttrValueAt(float x, float l0, float l1, float r0, float r1) {
  const float left = l0 + (l1 - l0) * (2.0f / 6.0f), right = r1 - (r1 - r0) * (2.0f / 6.0f);
  if (right <= left) return 0;
  const float t = (x - left) / (right - left) * 100.0f;
  const int v = int(t + 0.5f);
  return v < 0 ? 0 : v > 100 ? 100 : v;
}

// S114 MS_UNIVERSE_C: the ability PICKER (unit 10130, page vt 0x82045E00, ctor sub_828F8B40): the column [mixin+36] picks entry k of
// [page+644] candidates, drawn as icon k = element 912 + k of [page+6032] (MnLayHD p12/7000 group 92: nine cells 912..920; element 921
// is the name line). The count is held to the nine drawn cells so a cell number never reaches another element.
inline constexpr int kPickerCells = 9;
inline int PickerCount(::wwe2k14::mouse_mixin_page_rules::Reader rd, const ::wwe2k14::mouse_mixin_page_rules::Rule&, uint32_t obj,
                       bool col) {
  if (!col) return 0;
  const int n = int(rd(obj + 40));  // the mixin's column count (= [page+644], the ctor's copy)
  return n < 0 ? 0 : n > kPickerCells ? kPickerCells : n;
}
inline constexpr ::wwe2k14::mouse_mixin_page_rules::Adapter kPickerAdapter{.count = &PickerCount};

// S114 UNIVBC2: the detail page's four tabs (unit 10124, page vt 0x82045840, ctor sub_828F6958): the column page+64 over 4; the
// post-move sub_828F6798 skips a column whose flag [obj + 2220 + 4 col] (= page + 2248 + 4 col) is 0, so such a tab is no target.
inline int DetailTabTarget(::wwe2k14::mouse_mixin_page_rules::Reader rd, const ::wwe2k14::mouse_mixin_page_rules::Rule&, uint32_t obj,
                           int col, int row, bool col_axis) {
  if (!col_axis) return row;
  return col >= 0 && col < 4 && rd(obj + 2220u + 4u * uint32_t(col)) != 0 ? col : -1;
}
inline constexpr ::wwe2k14::mouse_mixin_page_rules::Adapter kDetailTabsAdapter{.target = &DetailTabTarget};

}  // namespace wwe2k14::universe_c_rules
