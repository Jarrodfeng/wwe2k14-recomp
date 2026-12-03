// story_f: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
// S114 STORYEDIT2 (docs\research\s114\STORYEDIT2.md): the Create-a-Story SHOW PLANNER (12282) and the Flow Editor lists (12234). Page =
// the story object O (its OBJECT vtable), the mixin at O + 28 (an adapter's `obj`), boxes = the game's draws.
#pragma once

#include <cstdint>

#include "story_groups.h"  // S114 STORYSCENE: Layout / ElemPtr / NodeKey, the story record walk (the scene grid's columns)

namespace wwe2k14::mouse_rules_story_f {

namespace mr = ::wwe2k14::mouse_mixin_page_rules;

constexpr uint32_t kMixinOff = 28;                    // the mixin's distance from the page
constexpr uint32_t kMixinRows = 24, kMixinCol = 36;   // the mixin's row count and column words (sub_823BC968)

// 12282 show carousel (object vtable 0x8205C990): its label refresh sub_82A7F5E0 writes label k (element 29 + k) for k < [O+428] with
// entry (cursor - 1 + k) wrapped to 0..119, cursor = O+64 (the mixin's column; count 120 and wrap 1 set by the ctor sub_82A806C8).
// So label 1 (element 30) is the current entry: the ONE cell (its target is the cursor itself: a click = A, no walk), and labels 0 / 2
// (elements 29 / 31) are the row's page arrows (a click = one LEFT / RIGHT press: the generic move). A cell per label would re-aim at
// every pointer move (the core's Hover re-targets from the cursor, which the walk just moved), so a hover would run the carousel on.
constexpr uint32_t kPickLabels = 428;  // page word: the labels the refresh writes (its loop bound)
inline int PickShown(mr::Reader rd, const mr::Rule&, uint32_t obj, bool col) {
  return col && int32_t(rd(obj - kMixinOff + kPickLabels)) >= 2 ? 1 : 0;  // label 1 is written
}
inline int PickTarget(mr::Reader rd, const mr::Rule&, uint32_t obj, int, int row, bool col_axis) {
  return col_axis ? int(int32_t(rd(obj + kMixinCol))) : row;
}
inline constexpr mr::Adapter kShowPick{.shown = &PickShown, .target = &PickTarget};

// 12282 planner grid, the calendar (object vtable 0x8205CAF8): weeks = the mixin row O+48 (4), shows = the column O+64 = mixin + 36
// (0 MON, 1 THU, 2 FRI, 3 the PPV on SUN of week 4). Its highlight sub_82A7FE40 records child T[c][0] of group 62 + [O+48] of [O+280]
// (sub_82A1BAC8), T = the image table 0x83628AC0, 7 words per c; T[c][0] = c, and the other columns' cells are the same group's
// children (S114 STORYMISS: the old rule kept the cursor's column only, so every other show of the month was no cell). Only c 0..3
// are child numbers (the words from 0x83628B30 on are floats). The column is not the generic move's (column-on O+76 = 0,
// sub_82A7FF70): the update's sub_82A80FB8 steps it on the press word's LEFT / RIGHT (pad table +12 / +4), within 0..2, or 0..3 on
// week 4; one more press goes to the next / previous week (or month). So the walk moves the week first (Cells::row_first; the post-move
// sub_82A809B8 puts column 3 back to 2 off week 4) and the column count is 3, or 4 on week 4. Child T[c][0] is drawn for the cursor's
// cell only (the draw sub_82A82070 hides the week groups' children, the highlight shows it): the rule's Cells::placed_record gives the rest.
constexpr uint32_t kGridTable = 0x83628AC0, kGridStride = 28;
constexpr uint32_t kMixinRow = 20;
constexpr int kGridColumns = 4, kGridPpvWeek = 3;
inline int GridElement(mr::Reader rd, const mr::Rule&, uint32_t page, int col, int row) {
  if (!page || col < 0 || col >= kGridColumns || (col == kGridColumns - 1 && row != kGridPpvWeek)) return -1;
  return int(int32_t(rd(kGridTable + kGridStride * uint32_t(col))));
}
inline int GridCount(mr::Reader rd, const mr::Rule&, uint32_t obj, bool col) {
  if (!col) return int(int32_t(rd(obj + kMixinRows)));
  return int(int32_t(rd(obj + kMixinRow))) == kGridPpvWeek ? kGridColumns : kGridColumns - 1;
}
inline int GridShown(mr::Reader rd, const mr::Rule&, uint32_t obj, bool col) {
  return col ? kGridColumns : int(int32_t(rd(obj + kMixinRows)));
}
inline constexpr mr::Adapter kPlannerGrid{.count = &GridCount, .shown = &GridShown, .element = &GridElement};

// 12234 Flow Editor lists (object vtables 0x82059748 / 0x820598B0 / 0x82059A20 / 0x82059B90): the row-list widget W = O + 416 (inline)
// draws ten rows (sub_8292BB10 loop bound), row k = element 57 + k of W's layout [W + 16] = [O + 432]; slot 31 (sub_82A4B4C8 /
// sub_82A4DBB0) hands the mixin row O+48 to W + 104, the row the draw highlights. The column O+64 is the page (sub_8292C1C8).
constexpr int kFlowRows = 10;
inline int FlowShown(mr::Reader rd, const mr::Rule&, uint32_t obj, bool col) {
  if (col) return 0;
  const int n = int(int32_t(rd(obj + kMixinRows)));
  return n < 0 ? 0 : n < kFlowRows ? n : kFlowRows;
}
inline constexpr mr::Adapter kFlowList{.shown = &FlowShown};

// 12271 scene grid (object vtable 0x8205C1A0, S114 STORYSCENE): the Create-a-Story scene editor's board, rows = the mixin row O+48
// (9), columns = the mixin column O+64 (8; the ctor sub_82A772A8 sets both, and the row / column wrap and on words). Column c's
// cells are children of the record of its group element 720 + c (sub_82A716C0 builds the per-column table from that record with
// sub_82A1A2E8); the cursor frame of row r is child 125 + r: the per-cell draw sub_82A74DA0 hides it for every cell and the highlight
// sub_82A1B948 shows it for the cursor's cell, so the rule's Cells::placed_record gives the other cells (record [O+288] = 267, set by
// slot 14 sub_82A73388). Columns 0 and count - 1 are the board's edges: the post-move sub_82A76A38 turns the calendar there and puts
// the cursor back on 1 / count - 2, so a walk onto them would turn pages; and the post-move steps over a column whose day word
// [O + 488 + 128 c] is 0. Neither is a cell.
constexpr uint32_t kSceneDay = 488, kSceneDayStride = 128;  // page: column c's day word (0 = the pad steps over it)
constexpr int32_t kSceneColumnGroup = 720;                     // column c's group element (its record holds the cells)
inline int SceneGridGroup(mr::Reader rd, const mr::Rule&, uint32_t page, int col, int) {
  namespace sg = ::wwe2k14::mouse_rules_story_groups;
  if (!page) return -1;
  const int cols = int(int32_t(rd(page + kMixinOff + mr::kMCols)));
  if (col < 1 || col >= cols - 1 || !rd(page + kSceneDay + kSceneDayStride * uint32_t(col))) return -1;
  const uint32_t X = sg::Layout(rd, page), e = sg::ElemPtr(rd, X, kSceneColumnGroup + col);
  return e ? sg::NodeKey(rd, X, rd(e + sg::kElemRecord)) : -1;
}
inline constexpr mr::Adapter kSceneGrid{.group = &SceneGridGroup};

// 12271 link pop-up (object vtable 0x8205BD60, S114 STORYSCENE): the grid's mode-4 update sub_82A76120 builds it (kept at [O+7824]);
// its ctor sub_82A722E8 lists the rows i < 9 that have a link from the cursor's cell as 8-byte entries {i, 0} in the buffer [S+404]
// (sub_82A70BA0), cursor S+48, count S+52. It draws nothing itself: the grid's slot 31 sub_82A77848 draws the link lines from the
// cursor's cell to row [[S+404] + 8 j] of the next column. So row j's cell = the grid cell (that row, [O+64] + 1), whose frame (child
// 125 + row of the record of element 720 + [O+64] + 1) the grid hides off its cursor: placed under record 267 (Cells::placed_key).
// The pop-up reaches the grid only through [S+416] = the cursor cell's address O + 12 (R + 41) + 128 C (the ctor's r4, sub_82A76120
// +33C), so LinkGrid finds O as the R < 9, C < 8 for which [O] is the grid's vtable and its mixin row / column are R / C.
constexpr uint32_t kLinkEntries = 404, kLinkCell = 416, kLinkEntryStride = 8;  // pop-up: entry buffer, the grid cell's address
constexpr uint32_t kSceneGridVt = 0x8205C1A0, kSceneCells = 492, kSceneRowStride = 12, kSceneColStride = 128;
constexpr int kSceneRows = 9, kSceneCols = 8;
constexpr int32_t kSceneCursorChild = 125;  // row r's cursor frame = child 125 + r of the column's record
inline uint32_t LinkGrid(mr::Reader rd, uint32_t pop, int& col) {
  const uint32_t p = pop ? rd(pop + kLinkCell) : 0;
  for (int c = 0; p && c < kSceneCols; ++c)
    for (int r = 0; r < kSceneRows; ++r) {
      const uint32_t off = kSceneCells + kSceneRowStride * uint32_t(r) + kSceneColStride * uint32_t(c);
      if (p < off) continue;
      const uint32_t o = p - off;
      if (rd(o) == kSceneGridVt && int32_t(rd(o + kMixinOff + mr::kMRow)) == r && int32_t(rd(o + kMixinOff + mr::kMCol)) == c) {
        col = c;
        return o;
      }
    }
  return 0;
}
inline int LinkElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  const int n = page ? int(int32_t(rd(page + kMixinOff + mr::kMRows))) : 0;
  const uint32_t t = page ? rd(page + kLinkEntries) : 0;
  if (!t || row < 0 || row >= n) return -1;
  const int32_t to = int32_t(rd(t + kLinkEntryStride * uint32_t(row)));
  return to >= 0 && to < kSceneRows ? kSceneCursorChild + to : -1;
}
inline int LinkGroup(mr::Reader rd, const mr::Rule&, uint32_t page, int, int) {
  namespace sg = ::wwe2k14::mouse_rules_story_groups;
  int c = -1;
  const uint32_t o = LinkGrid(rd, page, c);
  if (!o || c + 1 >= int(int32_t(rd(o + kMixinOff + mr::kMCols)))) return -1;
  const uint32_t X = sg::Layout(rd, o), e = sg::ElemPtr(rd, X, kSceneColumnGroup + c + 1);
  return e ? sg::NodeKey(rd, X, rd(e + sg::kElemRecord)) : -1;
}
inline constexpr mr::Adapter kLinkPopup{.element = &LinkElement, .group = &LinkGroup};

}  // namespace wwe2k14::mouse_rules_story_f
