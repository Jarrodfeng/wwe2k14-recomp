// wwe2k14 - S114 SELECTPICK: the superstar select screen's per-participant option pop-ups (unit 9783), the cells of their rows in
// src\mouse_rules\matchsetup.inc (pure: the host unit tools\input_scripts\mouse_select_popup_unit.cpp compiles it; note
// docs\research\s114\SELECTPICK.md).
//
// Jarrod's rule (S114): while a superstar is picked and its option pop-up has the input (attire, the USER / COM style choices, YES /
// NO), a click INSIDE the pop-up's options changes that option and a left click ANYWHERE else is the pop-up's A (each of the game's
// 2-3 A presses after a pick is one click). Why the click did nothing: the superstar grid's press step (src\mouse_grid_core.h
// GridStep) presses A into the SELECT PANEL's own mixin (panel + 44, vtable 0x82038500), but after a pick the panel's state switch
// (sub_8285CE10) opens a pop-up whose OWN mixin takes A (each opener enables it with its slot 6; its slot 22 is the A handler), so
// the panel's A never reached the pop-up. Each pop-up class below is the filled mixin itself (page_off 0): the rows press into
// its own press word, the core's `accept_elsewhere` makes a click off every cell its accept.
//
// Where a pop-up's parts are: the pop-up holds the layout X at +220 and a group number at +224; its element E is child k of that
// group (sub_823BE9A0(X, [+224], k)), and the parts it writes are the children of E's item node ([E + 140]: children [node + 100],
// 192 bytes each; sub_82890738 returns that children array). Each part is an element of X's array, so its index is what the drawn-box
// recorder keys its box by (the rows use Cells::remap = kRemapIndex: the adapter answers an INDEX).
#pragma once

#include <cstdint>

namespace wwe2k14::mouse_mixin_page_rules::matchsetup {

constexpr uint32_t kPopupLayout = 220, kPopupGroup = 224;  // the pop-up's layout X and its group number (every opener reads both)
constexpr uint32_t kPopupElItem = 140;                     // a layout element's item node (= mouse_layout.h kElItem)

// The pop-up classes (each ctor stores its vtable at +0; the select panel builds them, sub_8285F778 +4EC..+5EC).
constexpr uint32_t kPopupListVt = 0x8203BDF0;    // panel +12868 (ctor sub_82891AC8; opened by sub_82892E20, panel states 13..16)
constexpr uint32_t kPopupYesNoVt = 0x8203BB28;   // panel +12856 (ctor sub_82891168; opened by sub_82892888, panel state 12)
constexpr uint32_t kPopupAttireVt = 0x8203BC10;  // panel +12860 (ctor sub_82891540; opened by sub_82892C18, panel state 9)
constexpr uint32_t kPopupBcf8Vt = 0x8203BCF8;    // panel +12872 (ctor sub_828918A8)
constexpr uint32_t kPopupBed8Vt = 0x8203BED8;    // panel +12864 / +12876 (ctor sub_82891D78)
constexpr uint32_t kPopupChildVt = 0x8203B958;   // the child mixin at +236 of the 0x8203BA40 pop-up (panel +12852, ctor sub_82891038;
                                                 // sub_82892768 enables it)
constexpr uint32_t kPopupChild2Vt = 0x8203B788;  // the child at +496 of the same pop-up (ctor sub_82890CC8)

// The list pop-up (sub_82892E20): row axis +20 of +24 (2 rows, or 3 for USER / COM / USER/COM); E = child 26 (2 rows) or 27 (3 rows);
// row k's label is part 3 + k (the opener writes the label texts at parts 3, 4, 5 and lights parts 3 .. 3 + count - 1).
constexpr int32_t kListTwoRows = 26, kListThreeRows = 27, kListFirstLabel = 3;
constexpr uint32_t kListCount = 24;
// YES / NO (sub_82892888): column axis +36 of +40 (= 2); E = child [+264]; YES = part 6, NO = part 7.
constexpr uint32_t kYesNoChild = 264;
constexpr int32_t kYesNoFirstLabel = 6;
// The attire chooser (sub_82892C18, draw sub_828915B8, post-move sub_828917E8): column +36 of +40 = the attire count + 1, moved by
// LEFT / RIGHT (the post-move sets the participant's attire to column - 1); E = child [+236]; part 6 is shown while the column is 0
// and part 7 (the column's value) otherwise: the one value text on screen.
constexpr uint32_t kAttireChild = 236, kAttireColumn = 36;
// Review SELECTPICK: the draw's mode word +240 (the opener sets 0 when the participant's record is 38..40, else 1: sub_82892C18
// +DC..+E8). At 0 the draw writes the column's value into part 6 itself and leaves part 7 alone (sub_828915B8 +F4..+164).
constexpr uint32_t kAttireMode = 240;
constexpr int32_t kAttireZeroText = 6, kAttireValueText = 7;

// The element INDEX of part `c` of the pop-up at `page` whose element is child `k` of its group, -1 = none (a word unset, out of
// range, or a part that is no element of X's array).
inline int32_t PopupPart(Reader rd, uint32_t page, int32_t k, int32_t c) {
  const uint32_t X = page ? rd(page + kPopupLayout) : 0;
  const int32_t g = int32_t(page ? rd(page + kPopupGroup) : 0xFFFFFFFFu);
  const uint32_t groups = X ? rd(X + kLayGroups) : 0;
  if (!groups || g < 0 || g >= int32_t(rd(X + kLayGroupCount)) || k < 0 || c < 0) return -1;
  const uint32_t row = groups + kLayGroupStride * uint32_t(g);
  const uint32_t first = rd(row + 4);
  if (k >= int32_t(rd(row)) || !first) return -1;
  const uint32_t node = rd(first + kLayElemStride * uint32_t(k) + kPopupElItem);
  const uint32_t kids = node ? rd(node + kNodeChildren) : 0;
  if (!kids || c >= int32_t(rd(node + kNodeChildCount))) return -1;
  const uint32_t arr = rd(X + kLayElems), p = kids + kLayElemStride * uint32_t(c);
  if (!arr || p < arr || (p - arr) % kLayElemStride) return -1;
  const uint32_t i = (p - arr) / kLayElemStride;
  return i < rd(X + kLayElemCount) ? int32_t(i) : -1;
}

inline int ListPopupElement(Reader rd, const Rule&, uint32_t page, int col, int row) {
  const int32_t n = int32_t(rd(page + kListCount));
  if (col != 0 || row < 0 || row >= n || row > 2) return -1;
  return PopupPart(rd, page, n == 3 ? kListThreeRows : kListTwoRows, kListFirstLabel + row);
}
inline int YesNoPopupElement(Reader rd, const Rule&, uint32_t page, int col, int row) {
  if (row != 0 || col < 0 || col > 1) return -1;
  return PopupPart(rd, page, int32_t(rd(page + kYesNoChild)), kYesNoFirstLabel + col);
}
inline int AttirePopupElement(Reader rd, const Rule&, uint32_t page, int col, int row) {
  if (row != 0 || col != 0) return -1;
  const bool part6 = rd(page + kAttireColumn) == 0 || rd(page + kAttireMode) == 0;  // (mode 0: part 6 holds every column's value)
  return PopupPart(rd, page, int32_t(rd(page + kAttireChild)), part6 ? kAttireZeroText : kAttireValueText);
}
inline constexpr Adapter kListPopup{.element = &ListPopupElement};
inline constexpr Adapter kYesNoPopup{.element = &YesNoPopupElement};
// S114 ARROWS: the attire chooser's arrows are parts 3 / 4 of its element (the CHSM sets CharSet_08L / 08R: corsor01L_c /
// corsor01R_c beside the value texts 6 / 7; q layout 2 --group 22), drawn with the element.
constexpr int32_t kAttireArrowL = 3, kAttireArrowR = 4;
inline int AttireArrowElement(Reader rd, const Rule&, uint32_t page, int col, int row, int part) {
  if (row != 0 || col != 0 || part == kValuePartBar) return -1;
  return PopupPart(rd, page, int32_t(rd(page + kAttireChild)), part == kValuePartLeft ? kAttireArrowL : kAttireArrowR);
}
inline constexpr Adapter kAttirePopup{.element = &AttirePopupElement, .value_element = &AttireArrowElement};

// S114 MATCHSETUPREST: the finisher pop-up (0x8203BED8; opener sub_82893300, draw sub_82891E18). Its element is child [+236] of the
// group (10 / 11 / 12 = CharSet_03L / 03R / 03CC of the CHSM layout: the select panel's +37036), 12 parts: 4 / 5 the LB / RB glyphs,
// 6 / 7 the attire label / value (LB / RB step it: slots 14 / 17 move +3444), 8 / 9 the LT / RT glyphs, 10 / 11 the finisher label /
// count (LT / RT step it: slots 15 / 18 move +3464 over +3460). A click on a glyph is one press of that button (Adapter::tab), a click
// anywhere else the pop-up's A (its row stays whole_screen).
constexpr uint32_t kFinisherChild = 236;
constexpr int32_t kFinisherLbGlyph = 4, kFinisherRbGlyph = 5, kFinisherLtGlyph = 8, kFinisherRtGlyph = 9;
inline int FinisherPopupTab(Reader rd, const Rule&, uint32_t page, int which) {
  constexpr int32_t kGlyph[4] = {kFinisherLbGlyph, kFinisherRbGlyph, kFinisherLtGlyph, kFinisherRtGlyph};
  if (which < 0 || which > 3) return -1;
  return PopupPart(rd, page, int32_t(rd(page + kFinisherChild)), kGlyph[which]);
}
inline constexpr Adapter kFinisherPopup{.tab = &FinisherPopupTab};

}  // namespace wwe2k14::mouse_mixin_page_rules::matchsetup
