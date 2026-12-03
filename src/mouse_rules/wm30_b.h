// wm30_b: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

// S114 WM30REST (docs\research\s114\WM30REST.md): the 30 Years options page and the Moment contest's rules text.
namespace wwe2k14::mouse_mixin_page_rules::wm30b {

// The 30 Years options page (page vt 0x820398F8, ctor sub_82873780 on the WM30 page base: 1 column, 12 rows, wrap; mixin page + 44;
// layout [page + 264] = slot 3 /MLYE/SNMI). Its post-move sub_828742B8 steps the cursor row's value with LEFT / RIGHT: row 0 cycles
// 0..3, rows 1..6 toggle 0 / 1, rows 7..11 (the five volumes) step 0..10 clamped. The draw sub_82873C80 colours row r's name 13 + r,
// writes its value text in element 25 + r for r < 7; for r >= 7 it resizes the gauge's FILL 45 + r (52..56) to value / 10 of its
// width (the value word page + 348 + 4r, +25C..+28C) over the track beta|_sound0k 40 + r (47..51, at the fill's full size). S114
// ARROWS: rows 0..6 show their cursor set CursorSet0(r + 1) = 32 + r on the cursor row only (+130..+154); its children corsor02L_c /
// corsor02R_c = 65 + 2r / 66 + 2r are the row's arrows. Rows 7..11 draw no arrows (their cursor mark is the speaker icon 35 + r,
// +1F0..+220): their track is a bar. The layout has no row band (group 1 holds names and values apart), so the cell is the name
// joined with the value (Adapter::join): a click on either selects the row. Every number goes through the element getter
// sub_823BF6B8 (the rule is kRemapKey).
constexpr int kOptionsRows = 12, kOptionsTextRows = 7, kOptionsName = 13, kOptionsText = 25, kOptionsTrack = 40;
constexpr int kOptionsArrowL = 65, kOptionsArrowR = 66, kOptionsArrowStep = 2, kOptionsVolumeMax = 10;
constexpr uint32_t kOptionsWord = 348;  // row r's value word: page + 348 + 4r
inline int OptionsElement(Reader, const Rule&, uint32_t page, int, int row) {
  if (!page || row < 0 || row >= kOptionsRows) return -1;
  return kOptionsName + row;
}
// The row's value element: the text 25 + r (rows 0..6) or the gauge track 40 + r (rows 7..11).
inline int OptionsValue(Reader, const Rule&, uint32_t page, int, int row) {
  if (!page || row < 0 || row >= kOptionsRows) return -1;
  return row < kOptionsTextRows ? kOptionsText + row : kOptionsTrack + row;
}
inline int OptionsValueElement(Reader, const Rule&, uint32_t page, int, int row, int part) {
  if (!page || row < 0 || row >= kOptionsRows) return -1;
  if (part == kValuePartBar) return row < kOptionsTextRows ? -1 : kOptionsTrack + row;
  if (row >= kOptionsTextRows) return -1;
  return (part == kValuePartLeft ? kOptionsArrowL : kOptionsArrowR) + kOptionsArrowStep * row;
}
inline constexpr Adapter kOptions{.element = &OptionsElement, .value_element = &OptionsValueElement, .join = &OptionsValue};

// The Moment contest's rules page (page vt 0x8203AAC0, ctor sub_82884DD0): the row (page + 64, count = lines - 14, no wrap:
// sub_82884380) IS the scroll (sub_82884B60 shifts every line by the row), and A turns on only at the last row (page + 77756, set by
// sub_82884B60; the post-move sub_82884FB0 copies it into the A bit). One row shown: the core's wheel presses UP / DOWN; no cells.
inline int ShownOne(Reader, const Rule&, uint32_t, bool) { return 1; }
inline constexpr Adapter kScrollOnly{.shown = &ShownOne};

}  // namespace wwe2k14::mouse_mixin_page_rules::wm30b
