// wwe2k14 - a UI layout list widget's items as its own step reads them (S111 MOUSEBOX review): which record an item is,
// and the items the cursor cannot rest on. The list is the widget the list step sub_82B49A70 runs on (its records of 80
// bytes at +760, their count +764, the shown count +612; layouts 0 / 1, src\mouse_menu.h OnListStep).
//   - Item i is the i-th record whose u16 +32 has bit 0 clear (hidden records are skipped: sub_82B45CE8, for every layout
//     but 2, where item i is record i).
//   - Set-selected sub_82B49458 first normalises the index (sub_82B480B8 +A8..+CC): an item whose record +48 object has
//     u16 +20 bit 0 set is walked past, so the cursor never rests on it ("refused": the greyed rows).
// Pure (no SDK): the guest words come through a callable rd(guest address) -> uint32_t, big-endian words as the game
// stores them (a u16 at +32 is the high half of the word at +32) (tools\input_scripts\menu_scroll_unit.cpp).
#pragma once

#include <cstdint>

namespace wwe2k14::ui_list_rules {

constexpr uint32_t kShownCountOffset = 612, kRecordsOffset = 760, kRecordCountOffset = 764, kRecordStride = 80,
                   kRecordFlagsOffset = 32, kRecordStateOffset = 48, kStateFlagsOffset = 20;
constexpr uint32_t kHiddenBit = 0x00010000u;   // u16 [record+32] bit 0
constexpr uint32_t kRefusedBit = 0x00010000u;  // u16 [[record+48]+20] bit 0

// The record of item `item` (layouts 0 / 1), 0 when none.
template <class Rd>
inline uint32_t ShownRecord(uint32_t list, Rd&& rd, int item) {
  if (item < 0 || item >= int(rd(list + kShownCountOffset))) return 0;
  const uint32_t records = rd(list + kRecordsOffset);
  const int n = int(rd(list + kRecordCountOffset));
  for (int r = 0, k = 0; records && r < n && r < 256; ++r) {
    const uint32_t rec = records + uint32_t(r) * kRecordStride;
    if (rd(rec + kRecordFlagsOffset) & kHiddenBit) continue;
    if (k++ == item) return rec;
  }
  return 0;
}

// True when the cursor cannot rest on item `item` (set-selected walks past it).
template <class Rd>
inline bool Refused(uint32_t list, Rd&& rd, int item) {
  const uint32_t rec = ShownRecord(list, rd, item);
  const uint32_t state = rec ? rd(rec + kRecordStateOffset) : 0;
  return state && (rd(state + kStateFlagsOffset) & kRefusedBit);
}

}  // namespace wwe2k14::ui_list_rules
