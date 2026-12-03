// wm30_streak: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

// S114 MS_WM30 (docs\research\s114\MS_WM30.md): the 30 Years match list's card element and the era cards' skipped card.
namespace wwe2k14::mouse_mixin_page_rules::wm30 {

// S114 WM30LIST (docs\research\s114\WM30LIST.md): the match list page (vt 0x820380D0, ctor sub_8284F7F8: the controller's state 8,
// opened by an era card's A). Its column (page + 80 = the item cursor page + 63124, count page + 84 = page + 78692) is the era's
// TIMELINE item; its row (page + 64 = page + 63128, count page + 68 = [page + 372 + 1792 x item], 1..3) the item's sub-match. The
// strip draw sub_8284FC00 walks 7 items from page + 356 (= the item cursor less {0, 1, 3, 4, 5}[page + 78688], sub_8284D670): the
// cursor's item is the select card (group 27); each other item takes the next of the six card groups 21..26 (group g: elements
// 349 + 20g ..): a locked item ([page + 380 + 1792 x item] == 0) shows its lock plate 351 + 20g, an open one its photo 355 + 20g
// (HD) / 356 + 20g (SD; sub_82850748 gives one of the two alpha 0 by [0x8392DC3C]). Cells: column c = 0..5 card group c (row 0
// only), column 6 the select card: its base 481 for an item of one sub-match, else its sub-match marks (sub_82850168: 3 marks
// 484 + r, the row cursor's 494 + r; 2 marks 487 + r / 497 + r).
constexpr uint32_t kMatchFirstShown = 356, kMatchCursor = 63124, kMatchSub = 63128, kMatchCount = 78692, kMatchSubs = 372,
                   kMatchOpen = 380, kMatchItemStride = 1792;
constexpr uint32_t kMatchSize = 78704;       // the page's allocation (sub_828519C8 +12C / +164)
constexpr uint32_t kMatchHdFlag = 0x8392DC3C;  // 1 = the HD copies are the shown ones (sub_82850748 +538..+634)
constexpr int kMatchGroups = 6, kMatchCells = 7, kMatchGroupStep = 20;
constexpr int kMatchLockPlate = 351, kMatchPhotoHd = 355, kMatchPhotoSd = 356, kMatchSelectBase = 481;
inline bool MatchItemFits(int item) { return item >= 0 && uint32_t(item) < (kMatchSize - kMatchOpen) / kMatchItemStride; }
// The item the cell of column c stands for (-1 = none): the cursor's for the select card; card group g is the g-th shown item that
// is not the cursor (an item before 0 takes its group hidden, the walk ends at the count).
inline int MatchItemAt(Reader rd, uint32_t page, int col) {
  if (!page || col < 0 || col > kMatchGroups) return -1;
  const int cur = int(int32_t(rd(page + kMatchCursor))), first = int(int32_t(rd(page + kMatchFirstShown)));
  const int n = int(int32_t(rd(page + kMatchCount)));
  if (col == kMatchGroups) return cur >= 0 && cur < n && MatchItemFits(cur) ? cur : -1;
  const int at = cur - first;  // the cursor's place in the window (0..6)
  const int item = first + ((at >= 0 && col >= at) ? col + 1 : col);
  return item >= 0 && item < n && MatchItemFits(item) ? item : -1;
}
inline int MatchShown(Reader rd, const Rule&, uint32_t obj, bool col) {
  if (col) return kMatchCells;
  const int rows = int(int32_t(rd(obj + kMRows)));
  return rows < 1 ? 1 : rows;
}
inline int MatchTarget(Reader rd, const Rule& r, uint32_t obj, int col, int row, bool col_axis) {
  if (col_axis) return MatchItemAt(rd, obj >= r.page_off ? obj - r.page_off : 0u, col);
  return col == kMatchGroups ? row : 0;  // a strip card's item opens at sub-match 0 (sub_828512E0 resets it on LEFT / RIGHT)
}
inline int MatchElement(Reader rd, const Rule&, uint32_t page, int col, int row) {
  const int item = MatchItemAt(rd, page, col);
  if (item < 0 || row < 0) return -1;
  if (col < kMatchGroups) {
    if (row) return -1;
    if (!rd(page + kMatchOpen + kMatchItemStride * uint32_t(item))) return kMatchLockPlate + kMatchGroupStep * col;
    return (rd(kMatchHdFlag) == 1 ? kMatchPhotoHd : kMatchPhotoSd) + kMatchGroupStep * col;
  }
  const int n = int(int32_t(rd(page + kMatchSubs + kMatchItemStride * uint32_t(item))));
  if (n != 2 && n != 3) return row == 0 ? kMatchSelectBase : -1;
  if (row >= n) return -1;
  const bool cur = int(int32_t(rd(page + kMatchSub))) == row;
  return n == 3 ? (cur ? 494 : 484) + row : (cur ? 497 : 487) + row;
}
inline constexpr Adapter kMatchList{.shown = &MatchShown, .target = &MatchTarget, .element = &MatchElement};

// The era cards (vt 0x82039A70, mixin page + 44): while [page + 1244] (mixin + 1200) is 0 the post-move sub_82874FE8 steps the
// column one more in the move's direction when it lands on card 5, so the cursor never rests there: card 5 is no target then (a
// walk to it would swing 4 <-> 6 until its press budget ran out). Target -1 = Aim drops the cell (no hover, no click).
// S114 WM30LIST: card c's cell is its shadow 540 + c placed under record 183 (the record the draw sub_828765E0 enters): the page
// draws the cursor card's frame 585 + c alone (sub_82875790 hides the others and every shadow; sub_82874FE8 hides the new
// column's), so no other card has a drawn box. A locked card takes the cursor (sound 54) and refuses A (slot 35 sub_82874F40).
constexpr int32_t kEraRecord = 183;
constexpr int kEraShadow = 540, kEraFrame = 585;
constexpr uint32_t kEraSkipOpen = 1200;  // mixin offset of page + 1244
constexpr int kEraSkipped = 5;
inline int EraCardTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  if (!col_axis) return row;
  return col == kEraSkipped && !rd(obj + kEraSkipOpen) ? -1 : col;
}
// S114 WM30LIST review: the cursor card's cell is its frame 585 + c (the setup shows it every idle frame, a child of group 30 after
// the shadows and the icon sets: drawn over its neighbours; CellAt's click_only overlap rule takes it there); another card's is its
// shadow 540 + c, placed.
inline int EraCardElement(Reader rd, const Rule& r, uint32_t page, int col, int) {
  if (!page || col < 0) return -1;
  return (int(int32_t(rd(page + r.page_off + kMCol))) == col ? kEraFrame : kEraShadow) + col;
}
inline constexpr Adapter kEraCards{.target = &EraCardTarget, .element = &EraCardElement};

}  // namespace wwe2k14::mouse_mixin_page_rules::wm30

#include "wm30_modes2.h"  // S114 MODES2: the era video window and the rule picker
