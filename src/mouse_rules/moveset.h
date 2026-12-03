// moveset: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

#include <cstdint>

// S114 MS_MOVESET (docs\research\s114\MS_MOVESET.md). Offsets are from the PAGE (the filled mixin is page + 28).
namespace wwe2k14::mouse_moveset {
namespace mr = wwe2k14::mouse_mixin_page_rules;

// The move list (unit 26525, sub_83434A70): 18 rows on screen, row k = element [page+908] + k showing item
// 18 x [page+1320] + k; [page+1320] = the cursor's page (cursor / 18, sub_83436C50).
constexpr uint32_t kListPerPage = 18, kListPage = 1320, kListFirst = 908, kListCount = 52;
inline int ListShown(mr::Reader rd, const mr::Rule& r, uint32_t obj, bool) {
  const uint32_t page = obj - r.page_off;
  const int left = int(rd(page + kListCount)) - int(kListPerPage * rd(page + kListPage));
  return left < 0 ? 0 : left > int(kListPerPage) ? int(kListPerPage) : left;
}
inline int ListTarget(mr::Reader rd, const mr::Rule& r, uint32_t obj, int col, int row, bool col_axis) {
  if (col_axis) return col;
  return int(kListPerPage * rd(obj - r.page_off + kListPage)) + row;
}
inline int ListElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) { return int(rd(page + kListFirst)) + row; }
inline constexpr mr::Adapter kListAdapter{.shown = &ListShown, .target = &ListTarget, .element = &ListElement};

// The move pick carousel (unit 26528, sub_83437148): 5 rows, row k = element [page+904] + k showing item cursor - 2 + k
// wrapped into the count (page+52); row 2 is the cursor.
constexpr uint32_t kPickFirst = 904, kPickCursor = 48, kPickCount = 52;
constexpr int kPickRows = 5, kPickMid = 2;
inline int PickShown(mr::Reader, const mr::Rule&, uint32_t, bool) { return kPickRows; }
inline int PickTarget(mr::Reader rd, const mr::Rule& r, uint32_t obj, int col, int row, bool col_axis) {
  if (col_axis) return col;
  const uint32_t page = obj - r.page_off;
  const int n = int(rd(page + kPickCount));
  if (n <= 0) return -1;
  const int item = int(rd(page + kPickCursor)) + row - kPickMid;
  return ((item % n) + n) % n;
}
inline int PickElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) { return int(rd(page + kPickFirst)) + row; }
inline constexpr mr::Adapter kPickAdapter{.shown = &PickShown, .target = &PickTarget, .element = &PickElement};

// The superstar picker grid (unit 11438, sub_829E7618): rows k < [page+900] are elements [page+908] + k (a run-time base).
constexpr uint32_t kGridFirst = 908;
inline int GridElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) { return int(rd(page + kGridFirst)) + row; }
inline constexpr mr::Adapter kGridAdapter{.element = &GridElement};

}  // namespace wwe2k14::mouse_moveset

// S114 MOVESETREST: the adapters of the pages after the move lists (TOP, category slots, abilities, data core lists, one-item views).
#include "moveset_rest.h"
