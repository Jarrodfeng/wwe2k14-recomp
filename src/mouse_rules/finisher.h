// wwe2k14 - S114 MS_FINISHER: the Create a Finisher family's pure part (std + the rule types only; host unit
// tools\input_scripts\mouse_finisher_unit.cpp): the facts its rows (src\mouse_rules\finisher.inc) read. Note:
// docs\research\s114\MS_FINISHER.md (rests on S111 HOVERFIN).
//   - The EDIT list (page vtable 0x82003A68, mixin at +28): its ten rows are drawn by the row-list widget W = [page + 424] (built by
//     the page ctor sub_82277078); row k is element 57 + k of W's layout [W + 16] (sub_8292C2B0 fills 57 / 67 / 77 / 87 + k,
//     sub_8292BB10 highlights the row W + 104 = the mixin row, handed over by sub_82276A30).
//   - The EDIT list's accept menu (vtable 0x820038E8, built by sub_82277408 with ctor sub_82276F30 and kept at [page + 292]): its own
//     mixin at +28, three rows, row k = element 374 + k of its layout [menu + 396] (sub_822764B8 / sub_822765C0).
//   - The editor (page vtable 0x82003D70, mixin at +28, the column axis = the step cursor, page + 68 = its count = steps + 1 by
//     sub_82278500): the cells are drawn by the timeline object T = [0x836F2B78] (ctor sub_82283D80) in its layout [T + 116]: step c is
//     element 273 + c (sub_822834C0 mode 0, the only mode its draw sub_822836E0 asks), and the LAST column is the end cell, element
//     283: sub_822835A0 turns the cursor into 10 when the column is at or past T + 128 = the column count - 1.
//   - The editor's two-choice page (vtable 0x82003BF8, ctor sub_82279930, built by the editor's slot 32 sub_8227A150 at [page + 292]):
//     its mixin at +28 has 2 rows (P+48 of P+52 = 2, wrap on); its post-move sub_82278980 flips the shown choice P+424 (mixin + 396)
//     on every UP / DOWN press, and its draw sub_82278A08 highlights element 370 + k for k == P+424 (k < 2), layout [P + 396]. The
//     cursor the rule walks is that shown word (one press flips it).
//   - No LB / RB: the EDIT and editor mixins' LB / RB slots 14 / 17 (the action table's sub_823BC3F0 / sub_823BC558) are empty
//     stubs (vtables 0x82003990 / 0x82003C98).
//   - The editor's character list (vtable 0x82004610, S114 SMALLS): 17 rows of a scrolling list in ten tabs; row s = element
//     153 + s of [page + 396], the item = the window's top page + 536 + s (kListAdapter below); LB / RB indicators 111 / 112.
//   - Not here: the editor's 16-slot picker (vtable 0x82004318) is MS_CAS_GRIDS' row `finisher_slot_picker`.
#pragma once

#include <cstdint>

namespace wwe2k14::mouse_finisher {

constexpr uint32_t kEditVtable = 0x82003A68, kEditWidget = 424, kWidgetLayout = 16;
constexpr int32_t kEditRowFirst = 57;
constexpr uint32_t kMenuVtable = 0x820038E8, kMenuLayout = 396;
constexpr int32_t kMenuRowFirst = 374;
constexpr uint32_t kEditorVtable = 0x82003D70, kEditorCols = 68;  // page + 68: the editor mixin's column count (+40 of the mixin)
constexpr uint32_t kTimeline = 0x836F2B78, kTimelineLayout = 116;
constexpr int32_t kStepFirst = 273, kEndCell = 283;

// The editor's cell element: step c is 273 + c; the last column (the end cell) is 283. page 0 (asked with no page): the step rule.
inline int EditorElement(wwe2k14::mouse_mixin_page_rules::Reader rd, const wwe2k14::mouse_mixin_page_rules::Rule&, uint32_t page,
                         int col, int) {
  const int cols = page ? int(rd(page + kEditorCols)) : 0;
  return cols > 0 && col >= cols - 1 ? kEndCell : kStepFirst + col;
}
inline constexpr wwe2k14::mouse_mixin_page_rules::Adapter kEditorAdapter{.element = &EditorElement};

constexpr uint32_t kChoiceVtable = 0x82003BF8, kChoiceLayout = 396, kChoiceShownFromMixin = 396;  // P+424 = mixin + 396
constexpr int32_t kChoiceFirst = 370;
// The two-choice page's cursor: the shown choice P+424 (the draw's highlight word), not the mixin row.
inline int ChoiceCursor(wwe2k14::mouse_mixin_page_rules::Reader rd, const wwe2k14::mouse_mixin_page_rules::Rule&, uint32_t obj, bool col) {
  return col ? 0 : int(rd(obj + kChoiceShownFromMixin) & 1u);
}
inline constexpr wwe2k14::mouse_mixin_page_rules::Adapter kChoiceAdapter{.cursor = &ChoiceCursor};

// S114 SMALLS (docs\research\s114\SMALLS.md): the editor's 788-byte child page P (vtable 0x82004610, ctor sub_82288D78, built by the
// editor's slot 32 sub_8227A150; its mixin at +28, vtable 0x82004538): the list of the character records [0x836F2B4C] in ten tabs
// (P+550; LB / RB = mixin slots 14 / 17 -> sub_82287760 -1 / +1). It scrolls: the mixin row P+48 is the item, P+52 the count
// [[0x836F2B4C]+44], P+536 the window's top and P+540 the rows shown (17, or fewer items: sub_82288678 / sub_82287760); the post-move
// sub_82288280 keeps the row inside the window. Visible row s is element [P+724] + s = 153 + s of the layout [P+396] (CAFI, MnLayHD
// p18/7000: font000|_01.._17; the draw sub_82287EB0; the highlight sub_82286DD0 colours 153 + row - top); the LB / RB indicators are
// elements 111 / 112 (font000|_LB / _RB, drawn by sub_82288678 when there are 2+ tabs).
constexpr uint32_t kListVtable = 0x82004610, kListLayout = 396;
constexpr int32_t kListRowFirst = 153, kListLb = 111, kListRb = 112;
constexpr uint32_t kListTopFromMixin = 508, kListShownFromMixin = 512;  // P+536 / P+540 = mixin + 508 / + 512
// The window: the rows shown (never more than the items), and the item a visible row s stands for (the top + s).
inline int ListShown(wwe2k14::mouse_mixin_page_rules::Reader rd, const wwe2k14::mouse_mixin_page_rules::Rule&, uint32_t obj, bool col) {
  if (col) return 0;
  const int shown = int(int32_t(rd(obj + kListShownFromMixin))),
            count = int(int32_t(rd(obj + wwe2k14::mouse_mixin_page_rules::kMRows)));
  return shown < count ? shown : count;
}
inline int ListTarget(wwe2k14::mouse_mixin_page_rules::Reader rd, const wwe2k14::mouse_mixin_page_rules::Rule&, uint32_t obj, int col,
                      int row, bool col_axis) {
  return col_axis ? col : int(int32_t(rd(obj + kListTopFromMixin))) + row;
}
inline constexpr wwe2k14::mouse_mixin_page_rules::Adapter kListAdapter{.shown = &ListShown, .target = &ListTarget};

}  // namespace wwe2k14::mouse_finisher
