// moveset_rest: the S114 MOVESETREST adapters of the Create-a-Move-set pages after the move lists (included at the end of
// src\mouse_rules\moveset.h; pure: the host unit compiles it). Note: docs\research\s114\MOVESETREST.md. Offsets are from the PAGE
// (the filled mixin is page + 28); obj = the mixin.
#pragma once

#include <cstdint>

namespace wwe2k14::mouse_moveset {

// A category's move slots (unit 11426, class 0x82055CB8): row k is element [page+904] + k, a base the page's setup sub_829DFD80 picks
// by the category (sub_829E0660 colours [page+904] + k); every row is on screen.
constexpr uint32_t kCatSlotsFirst = 904;
inline int CatSlotsElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  return int(rd(page + kCatSlotsFirst)) + row;
}
inline constexpr mr::Adapter kCatSlotsAdapter{.element = &CatSlotsElement};

// The data core's list (unit 11307, class 0x82054B30, draw sub_829C8880): 4 rows on screen; while the cursor page+48 is below 4 they
// hold items 0..3, else items 4..7 (the draw's record base page+948, or page+1172 = 4 records of 56 bytes on).
constexpr uint32_t kCoreCursor = 48, kCoreCount = 52;
constexpr int kCoreRows = 4;
inline int CoreTop(mr::Reader rd, const mr::Rule& r, uint32_t obj) {
  return int(rd(obj - r.page_off + kCoreCursor)) >= kCoreRows ? kCoreRows : 0;
}
inline int CoreListShown(mr::Reader rd, const mr::Rule& r, uint32_t obj, bool) {
  const int left = int(rd(obj - r.page_off + kCoreCount)) - CoreTop(rd, r, obj);
  return left < 0 ? 0 : left > kCoreRows ? kCoreRows : left;
}
inline int CoreListTarget(mr::Reader rd, const mr::Rule& r, uint32_t obj, int col, int row, bool col_axis) {
  return col_axis ? col : CoreTop(rd, r, obj) + row;
}
inline constexpr mr::Adapter kCoreListAdapter{.shown = &CoreListShown, .target = &CoreListTarget};

// The data core's second list (class 0x82054C80, sub_829CB5B0): its draw loop shows 4 rows, always records 0..3 (page+904, 48 bytes
// apart); a count above 4 leaves the rest off screen.
inline int CoreFourShown(mr::Reader rd, const mr::Rule& r, uint32_t obj, bool) {
  const int n = int(rd(obj - r.page_off + kCoreCount));
  return n < 0 ? 0 : n > kCoreRows ? kCoreRows : n;
}
inline constexpr mr::Adapter kCoreFourAdapter{.shown = &CoreFourShown};

// The one-item views (the ability view 0x82056828, the move detail 0x82055B68): one item drawn at a time, UP / DOWN change it. The
// rows are whole-screen (a click = A on the shown item); Shown 1 lets the wheel step the item (one UP / DOWN per notch).
inline int OneShown(mr::Reader, const mr::Rule&, uint32_t, bool) { return 1; }
inline constexpr mr::Adapter kOneAdapter{.shown = &OneShown};

}  // namespace wwe2k14::mouse_moveset
