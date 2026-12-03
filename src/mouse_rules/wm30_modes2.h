// S114 MODES2 (docs\research\s114\MODES2.md): the 30 Years era video cards' window and the rule picker's centred rows. Pure: the
// host unit compiles it (included at the end of src\mouse_rules\wm30_streak.h, file scope).
#pragma once

namespace wwe2k14::mouse_mixin_page_rules::wm30 {

// True when element `el` of the page's layout [page + 264] is drawn: its +144 word is 0 (the element draw sub_823C54C8 skips an
// element whose +144 is set). A layout with the getter's id remap cannot be read this way: then "drawn" (the box lookup decides).
inline bool ElementDrawn(Reader rd, uint32_t page, int el) {
  const uint32_t X = page ? rd(page + 264) : 0u;
  if (!X || el < 0) return false;
  if (rd(X + kLayById) && rd(X + kLayRemap)) return true;
  const uint32_t arr = rd(X + kLayElems);
  if (!arr || el >= int(int32_t(rd(X + kLayElemCount)))) return false;
  return rd(arr + kLayElemStride * uint32_t(el) + 144) == 0;
}

// The era video cards (page vt 0x82039D70, ctor sub_82879DA0, mixin page + 44; layout [page + 264] = slot 3 /MLYE/SNMI). The
// column (page + 80) walks the era's videos (count page + 84 = page + 7308, no wrap: sub_8287B098). The post-move sub_8287B4E0 keeps
// a window: the slot page + 7304 (0..4) and the first shown item page + 348 = column - {0, 1, 3, 4, 5}[slot]. The window draw
// sub_8287A0E8 walks 7 items from page + 348: the cursor's item is the select card (group 27: its video in element 479, or the lock
// plate 473 when the item is locked); every other item takes the next of the six card groups 21..26 in order (group g: the video
// 357 + 20g, or the lock plate 351 + 20g). Cell c of the column: c = 0..5 the card group c, c = 6 the select card.
constexpr uint32_t kVideoFirstShown = 348, kVideoCount = 7308;
constexpr int kVideoGroups = 6, kVideoCells = 7, kVideoGroupStep = 20;
constexpr int kVideoCard = 357, kVideoLocked = 351, kVideoSelCard = 479, kVideoSelLocked = 473;
inline int VideoShown(Reader, const Rule&, uint32_t, bool col) { return col ? kVideoCells : 1; }
// The item cell c stands for: the cursor for the select card; card group g is the g-th shown item that is not the cursor.
inline int VideoTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  if (!col_axis) return row;
  const uint32_t page = obj - 44;
  const int cur = int(int32_t(rd(obj + kMCol))), first = int(int32_t(rd(page + kVideoFirstShown)));
  const int n = int(int32_t(rd(page + kVideoCount)));
  if (col == kVideoGroups) return cur;
  if (col < 0 || col > kVideoGroups) return -1;
  const int at = cur - first;  // the cursor's place in the window (0..6)
  const int item = first + ((at >= 0 && col >= at) ? col + 1 : col);
  return item >= 0 && item < n ? item : -1;
}
inline int VideoElement(Reader rd, const Rule&, uint32_t page, int col, int) {
  if (!page || col < 0 || col > kVideoGroups) return -1;
  if (col == kVideoGroups) return ElementDrawn(rd, page, kVideoSelCard) ? kVideoSelCard : kVideoSelLocked;
  const int card = kVideoCard + kVideoGroupStep * col;
  return ElementDrawn(rd, page, card) ? card : kVideoLocked + kVideoGroupStep * col;
}
inline constexpr Adapter kEraVideo{.shown = &VideoShown, .target = &VideoTarget, .element = &VideoElement};

// The rule picker 9754 (page vt 0x8203A688, ctor sub_82881E60, mixin page + 44; layout [page + 264] = slot 25 /MLYE/SNWM). Each
// step (page + 328) fills n = page + 68 options centred on bar 64 (sub_82882430: page + 2320 = 64 - n / 2, row page + 64, no wrap):
// option k's label is element 87 - n / 2 + k, its highlight bar 23 below it (sub_82882A28 shows the bar of the row only).
constexpr int kPickerLabelMid = 87, kPickerSlots = 23;
inline int PickerElement(Reader rd, const Rule&, uint32_t page, int, int row) {
  if (!page) return -1;
  const int n = int(int32_t(rd(page + 68)));
  if (n <= 0 || n > kPickerSlots || row < 0 || row >= n) return -1;
  return kPickerLabelMid - n / 2 + row;
}
inline constexpr Adapter kRulePicker{.element = &PickerElement};

}  // namespace wwe2k14::mouse_mixin_page_rules::wm30
