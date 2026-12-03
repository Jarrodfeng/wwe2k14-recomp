// caa: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
// S114 MS_CAA (docs\research\s114\MS_CAA.md): the Create-an-Arena screens the rule stepper serves (rows in caa.inc). The part / layer list
// and the stage grid (picker category 0) stay with src\mouse_caa.h (their own steps: the list's step skips rows, the grid pages).
//   - The arena top (CAR_TOP, page vt 0x821B8B68, mixin at +140 vt 0x821B8A90): a 2 x 2 grid STAGE / VENUE / CROWD / SCREEN and a
//     bottom row. Its item is 2 x row + column, the bottom row (row 2) one item (4) whatever the column (sub_8338B9B0, sub_8338C778,
//     sub_8338B6F8); item k < 4's frame is element 94 + 7k of the layout [page + 32] (record 215 `wideuse001` of waku_set01..04), item
//     4's is the text element 90 (sub_8338C778 highlights 94 + 7k / 90).
//   - The picker (page vt 0x821B8A28, mixin at +140 vt 0x821B8950) in categories 1 / 2 / 3 (venue / crowd / screen, the category word
//     page + 360): its every-frame slot sub_8338AC00 highlights tile base + item, item = cols x row + column (sub_8338B548; cols =
//     page + 180), base 211 (8 tiles) / 278 (3) / 295 (4) by category (records 217 / 220 / 218). No paging outside category 0
//     (sub_8338C640).
#pragma once

#include <cstdint>

namespace wwe2k14::mouse_mixin_page_rules::caa_rules {

constexpr uint32_t kTopVtable = 0x821B8B68, kPickVtable = 0x821B8A28, kMixinOff = 140, kLayoutOff = 32, kCategoryOff = 360,
                   kPickColsOff = 180;
constexpr int32_t kTopFirst = 94, kTopStep = 7, kTopBottom = 90;
// The picker's tile base per category (0 is the stage grid: src\mouse_caa.h).
constexpr int32_t kPickBase[4] = {139, 211, 278, 295};
constexpr uint64_t kPickRuleCategories = (1ull << 1) | (1ull << 2) | (1ull << 3);
// The slot list (Edit_list, page vt 0x821B8810): its state word page + 32564; the slot rows answer in states 2 / 4 (sub_833885B0).
constexpr uint32_t kSlotVtable = 0x821B8810, kSlotStateOff = 32564;
constexpr uint64_t kSlotListStates = (1ull << 2) | (1ull << 4);

// The top's cell (col, row) -> its frame element.
constexpr int TopElement(int col, int row) { return row >= 2 ? kTopBottom : kTopFirst + kTopStep * (2 * row + col); }
// The picker's cell (col, row) in category cat with `cols` columns -> its tile element, -1 = none.
constexpr int PickElement(uint32_t cat, int cols, int col, int row) {
  return cat < 4 && cols > 0 ? kPickBase[cat] + cols * row + col : -1;
}

inline int TopElementAdapter(Reader, const Rule&, uint32_t, int col, int row) { return TopElement(col, row); }
// The bottom row is ONE item whatever the column (sub_8338B9B0: item = 2 x row + column, row 2 column 1 counted as 4), so a pointer on it
// aims the column the cursor already has: the walk presses no LEFT / RIGHT there (S114 review).
inline int TopTargetAdapter(Reader rd, const Rule& r, uint32_t obj, int col, int row, bool col_axis) {
  if (!col_axis) return row;
  return row >= 2 ? int(rd(obj + r.col.cur)) : col;
}
inline int PickElementAdapter(Reader rd, const Rule&, uint32_t page, int col, int row) {
  return PickElement(rd(page + kCategoryOff), int(rd(page + kPickColsOff)), col, row);
}
constexpr Adapter kTopAdapter{.target = &TopTargetAdapter, .element = &TopElementAdapter};
constexpr Adapter kPickAdapter{.element = &PickElementAdapter};

}  // namespace wwe2k14::mouse_mixin_page_rules::caa_rules
