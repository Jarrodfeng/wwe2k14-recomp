// streak: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once
// S114 MS_STREAK (docs\research\s114\MS_STREAK.md): The Streak mode's pages. Offsets: obj = the mixin (page + 44).
namespace wwe2k14::mouse_rules_streak {
namespace mr = ::wwe2k14::mouse_mixin_page_rules;

// The WrestleMania Victims top list (sub_82889798): 8 rows from the first shown item [page+1468]; row k's name is the element KEY
// kVictimRowKey[k], read through the getter sub_823BF6B8, which remaps a key to the element index (sub_82411690).
inline constexpr uint32_t kVictimRowKey[8] = {0x15000B, 0x15000C, 0x15000D, 0x15000E, 0x15000F, 0x150010, 0x150011, 0x15001A};
inline constexpr int kVictimRows = 8;
inline constexpr uint32_t kVictimFirstShown = 1468;  // page offset of the window's first item (sub_82889D00)
inline constexpr uint32_t kLayoutAt = 264;          // page offset of the layout X
inline constexpr uint32_t kLayById = 40, kLayRemap = 48;  // X words the getter tests before it remaps (sub_823BF6B8 +20..+34)

// The element index the getter reads for `key` in layout X (sub_823BF6B8 + sub_82411690), -1 when none.
inline int RemappedElement(mr::Reader rd, uint32_t X, uint32_t key) {
  if (!X || !rd(X + kLayById)) return -1;
  const uint32_t m = rd(X + kLayRemap);
  if (!m) return -1;
  const uint32_t recs = rd(m), n = rd(m + 8);
  for (uint32_t i = 0; recs && i < n && i < 4096; ++i)
    if (rd(recs + 8 * i) == key) return int(rd(recs + 8 * i + 4));
  return -1;
}
inline int VictimsShown(mr::Reader rd, const mr::Rule&, uint32_t obj, bool) {
  const int n = int(rd(obj + mr::kMRows));
  return n < 0 ? 0 : n < kVictimRows ? n : kVictimRows;
}
inline int VictimsTarget(mr::Reader rd, const mr::Rule&, uint32_t obj, int, int row, bool col_axis) {
  return col_axis ? 0 : int(rd(obj - 44 + kVictimFirstShown)) + row;
}
inline int VictimsElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  if (!page || row < 0 || row >= kVictimRows) return -1;
  return RemappedElement(rd, rd(page + kLayoutAt), kVictimRowKey[row]);
}
inline constexpr mr::Adapter kVictimsList{.shown = &VictimsShown, .target = &VictimsTarget, .element = &VictimsElement};

// A page whose cursor IS the scroll and no row is selectable (the Victims detail text, the leaderboard): one row shown, so the core's
// wheel presses UP / DOWN; no cells, so a hover / click aims nothing.
inline int ShownOne(mr::Reader, const mr::Rule&, uint32_t, bool) { return 1; }
inline constexpr mr::Adapter kScrollOnly{.shown = &ShownOne};
}  // namespace wwe2k14::mouse_rules_streak

#include "streak_modes2.h"  // S114 MODES2: the opening page's four items
