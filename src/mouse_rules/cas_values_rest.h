// wwe2k14 - S114 CASREST (docs\research\s114\CASREST.md): the rest of the cas_values family's mouse rows (Create a Superstar value /
// option pages): the constants and the one adapter its rows in src\mouse_rules\cas_values.inc name. Pure (the host unit compiles it).
//   - ABILITIES (page vt 0x821C0228): one mixin, two lists by the page's mode word +936 (sub_833F5350): 0 = the six slots (label
//     2088 + k across its band 2071 + k), 1 = the 2 x 5 picker grid (element 2128 + 5 row + column), set by sub_833F54D8 / sub_833F55B8.
//     In mode 1 only the cursor cell's dummy is drawn (sub_833F5350 / sub_833F5250), so the grid row reaches that cell alone.
//   - The SLIDER overlay (page vt 0x821BEE28): its kind word +1140 picks the layout record; kind 28 draws record 337 (other elements),
//     every other kind record 338 (label 2027 + k, band 2018 + k, number 2035 + k), so the row is gated off kind 28.
//   - The part edit page S (page vt 0x821C1580): row k's label is element [S + 1108] + k (sub_83406F28), a run-time base: the adapter.
//   - 26056's option page (page vt 0x821BE028): its kind word +936 picks 2662 + k (0) or 2667 + k (1) (sub_833DAF90).
#pragma once

#include <cstdint>

namespace wwe2k14::cas_values_rest {

namespace mr = ::wwe2k14::mouse_mixin_page_rules;

// Page words (offsets from the page object).
constexpr uint32_t kAbilityMode = 936;     // ABILITIES: 0 = the slot list, 1 = the picker grid (sub_833F5350 +C..+1C)
constexpr uint32_t kSliderKind = 1140;     // SLIDER overlay: its kind (ctor sub_833E9678 +58)
constexpr uint32_t kEditStage = 952;       // part edit page: the stage switch of its per-frame slot 16 (sub_83407F98: 0 = no stage)
constexpr uint32_t kEditRowBase = 1108;    // part edit page: row 0's label element (sub_83406F28 +4C..+5C)
constexpr uint32_t kOptionKind = 936;      // 26056's option page: 0 / 1 = the element run 2662 / 2667 (sub_833DAF90 +A0..+C4)

// The gates (bit s = state s of the page word).
constexpr uint64_t kAbilityList = 1ull << 0, kAbilityGrid = 1ull << 1;
constexpr uint64_t kSliderKinds = ~(1ull << 28);  // every kind but 28 (record 337); a kind >= 64 closes the gate (GateOpen)
constexpr uint64_t kEditIdle = 1ull << 0;
constexpr uint64_t kOptionThree = 1ull << 0, kOptionTwo = 1ull << 1;

// The part edit page's row element: [page + 1108] + row (-1 while the base is unset: the ctor sub_834070A0 stores 0 there).
inline int EditRowElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  const int base = int(int32_t(rd(page + kEditRowBase)));
  return base > 0 && row >= 0 ? base + row : -1;
}
inline constexpr mr::Adapter kEditRows{.element = &EditRowElement};

// S114 PLACEBOX: the SLIDER overlay's value elements from its element tables (sub_833E70E8): row k's gauge fill at page + 980 + 4k
// (child 3 of the slider_set groups 5, 6, 25..30). The bar is the track scrolltex|_C, child 1 of the same group (fill - 2): the
// fill's own run-time x scale is the value's share (sub_833E8E78 +280), so its box shrinks with the value; the track spans layout
// x 4..144 of the group, the full fill 3..145. S114 ARROWS: the arrows are 724 / 725, the two children of the row's cursor set
// corsor_set1 (page + 1108 + 4k = 2051 + k, sub_833E70E8 +140), shown on the cursor row (the mixin's slot 23 sub_833E73D0 hides the
// old row's): one pair the rows share.
constexpr uint32_t kSliderFill = 980;
constexpr int kSliderTrackFromFill = 2, kSliderRows = 8;  // the tables' size; the row count never exceeds it (CASREST claim 0x833E6F20)
constexpr int32_t kSliderArrowL = 724, kSliderArrowR = 725;
inline int SliderValueElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row, int part) {
  if (row < 0 || row >= kSliderRows) return -1;
  if (part != mr::kValuePartBar) return part == mr::kValuePartLeft ? kSliderArrowL : kSliderArrowR;
  const int e = int(int32_t(rd(page + kSliderFill + 4u * uint32_t(row))));
  return e <= kSliderTrackFromFill ? -1 : e - kSliderTrackFromFill;
}
inline constexpr mr::Adapter kSlider{.value_element = &SliderValueElement};

}  // namespace wwe2k14::cas_values_rest
