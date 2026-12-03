// story_c: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
// S114 MS_STORY_C (docs\research\s114\MS_STORY_C.md): the Create-a-Story widgets O (story base ctor sub_82A1AA28): mixin at O + 28,
// row cursor O + 48 (= mixin + 20, count mixin + 24), the highlighted element the draw recorded at O + 312 (sub_82A1B948 slot 0).
#pragma once

#include <cstdint>

#include "story_groups.h"  // S114 STORYREST: the 12271 scene editor pages' record adapters (story_c.inc)

namespace wwe2k14::mouse_rules_story_c {

namespace mr = ::wwe2k14::mouse_mixin_page_rules;

constexpr uint32_t kMixinRow = 20, kMixinRows = 24;      // mixin offsets

// The 12313 list (draw sub_82A90738): 18 cells a page, cell j (element 285 + j) stands for item (cursor / 18) x 18 + j; the last page
// shows what is left of the count.
constexpr int kPageCells = 18;
inline int PageBase(mr::Reader rd, uint32_t obj) {
  const int cur = int(int32_t(rd(obj + kMixinRow)));
  return (cur < 0 ? 0 : cur / kPageCells) * kPageCells;
}
inline int PagedTarget(mr::Reader rd, const mr::Rule&, uint32_t obj, int col, int row, bool col_axis) {
  return col_axis ? col : PageBase(rd, obj) + row;
}
inline int PagedShown(mr::Reader rd, const mr::Rule&, uint32_t obj, bool col) {
  if (col) return 0;
  const int left = int(int32_t(rd(obj + kMixinRows))) - PageBase(rd, obj);
  return left < 0 ? 0 : left < kPageCells ? left : kPageCells;
}
inline constexpr mr::Adapter kPaged{.shown = &PagedShown, .target = &PagedTarget};

// S114 STORYMISS: the 12271 moment list (holder 0x8205C7B8, mixin at O + 28). Its rows are the entries of the table O + 440 (32 bytes
// each, the used ones have type word 1..4: sub_82A77EB8); the mixin row O+48 is the entry index (sub_82A7E868 +5C..+60). The scroller
// S = O + 64504 (sub_82A1A420) keeps the top entry at S+8 = O+64512 and the window at S+12 = O+64516 (17 from the ctor sub_82A7B660), so
// on-screen row w is entry top + w. The draw sub_82A7CCC8 -> sub_82A79700(O, k, R) puts entry k's row element at child [entry + 8] of
// the record R = child 4 of child 22 of child 0 of the page record [O+288] (+68..+88: offsets 140, 4364, 908) and shows its label part:
// child [O+67964] of that element's record for a moment (type 1), child [O+67968] for types 2..4 (ADD: text 22689); the same part it
// records as the highlight (sub_82A1B948 slot 0, +4B8 / +4E0). The part numbers are the ctor's (2 / 3), read at run time.
constexpr uint32_t kMixinOff = 28;
constexpr uint32_t kListEntries = 440, kListEntryStride = 32, kListEntryChild = 8;
constexpr int kListEntryMax = 2002;
constexpr uint32_t kListTop = 64512, kListWindow = 64516;
constexpr uint32_t kListPartMoment = 67964, kListPartOther = 67968;
constexpr uint32_t kListMoment = 1, kListTypeLast = 4;
// The used entry number k (sub_82A77EB8), 0 = none.
inline uint32_t ListEntry(mr::Reader rd, uint32_t page, int k) {
  if (!page || k < 0) return 0;
  int n = 0;
  for (int i = 0; i < kListEntryMax; ++i) {
    const uint32_t e = page + kListEntries + kListEntryStride * uint32_t(i), t = rd(e);
    if (t < kListMoment || t > kListTypeLast) continue;
    if (n == k) return e;
    ++n;
  }
  return 0;
}
inline int ListTop(mr::Reader rd, uint32_t page) {
  const int t = int(int32_t(rd(page + kListTop)));
  return t < 0 ? 0 : t;
}
// The label element INDEX of on-screen row `row` (-1 = none: no layout, a remapping one, no entry, a part outside the layout).
inline int ListElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  namespace sg = ::wwe2k14::mouse_rules_story_groups;
  const uint32_t X = sg::Layout(rd, page);
  const uint32_t rec = X ? sg::RecordAt(rd, X, sg::S(rd(page + sg::kRecordKey))) : 0;
  const uint32_t R = sg::ChildRecord(rd, sg::ChildRecord(rd, sg::ChildRecord(rd, rec, 0), 22), 4);
  const uint32_t e = R && row >= 0 ? ListEntry(rd, page, ListTop(rd, page) + row) : 0;
  const uint32_t kids = e ? rd(R + mr::kNodeChildren) : 0;
  const int32_t c = e ? sg::S(rd(e + kListEntryChild)) : -1;
  if (!kids || c < 0) return -1;
  const uint32_t er = rd(kids + mr::kLayElemStride * uint32_t(c) + sg::kElemRecord);
  const int32_t part = sg::S(rd(page + (rd(e) == kListMoment ? kListPartMoment : kListPartOther)));
  const uint32_t parts = er ? rd(er + mr::kNodeChildren) : 0;
  if (!parts || part < 0) return -1;
  const uint32_t p = parts + mr::kLayElemStride * uint32_t(part), arr = rd(X + mr::kLayElems);
  if (!arr || p < arr || (p - arr) % mr::kLayElemStride) return -1;
  const uint32_t i = (p - arr) / mr::kLayElemStride;
  return i < rd(X + mr::kLayElemCount) ? int(i) : -1;
}
// Rows on screen: the entries from the top that the window holds (the mixin's count is the entries').
inline int ListShown(mr::Reader rd, const mr::Rule&, uint32_t obj, bool col) {
  if (col || obj < kMixinOff) return 0;
  const uint32_t page = obj - kMixinOff;
  const int left = int(int32_t(rd(obj + kMixinRows))) - ListTop(rd, page);
  const int window = int(int32_t(rd(page + kListWindow)));
  return left < 0 ? 0 : window > 0 && left > window ? window : left;
}
inline int ListTarget(mr::Reader rd, const mr::Rule&, uint32_t obj, int col, int row, bool col_axis) {
  return col_axis ? col : (obj < kMixinOff ? -1 : ListTop(rd, obj - kMixinOff) + row);
}
inline constexpr mr::Adapter kMomentList{.shown = &ListShown, .target = &ListTarget, .element = &ListElement};

}  // namespace wwe2k14::mouse_rules_story_c
