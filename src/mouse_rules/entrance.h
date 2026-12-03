// entrance: the Create-an-Entrance editor's words and its walk step (pure: the host unit compiles it; S114 MS_ENTRANCE,
// docs\research\s114\MS_ENTRANCE.md). The SDK code that uses them is src\mouse_rules\entrance_sdk.h.
//   - The editor E (class 0x821B5D30, in-match menu base 0x82011158) owns the list widget [E+36] (vtable 0x8201126C, sub_8240AAD8:
//     pad +20, owner +24 = E+28, count +32; press word +76; mover sub_82409D10).
//   - Its active list is [E+4800] (sub_8334E428). A list L (sub_8226E3F0 / sub_8226D9C8 / sub_8226DF70): layout [L+4], cursor [L+24],
//     top [L+28], shown rows [L+32], row objects [L+36] (56 bytes each, elements at +12 / +16 / +20, -1 = none), data [L+292] (its
//     first word = the count).
#pragma once

#include <cstdint>

namespace wwe2k14::entrance_editor {

constexpr uint32_t kEditorVtable = 0x821B5D30, kWidgetVtable = 0x8201126C;
constexpr uint32_t kMenuListener = 28, kMenuWidget = 36, kEditorList = 4800;
constexpr uint32_t kWidgetPad = 20, kWidgetOwner = 24, kWidgetPress = 76;
constexpr uint32_t kListLayout = 4, kListCursor = 24, kListTop = 28, kListShown = 32, kListRows = 36, kListData = 292;
constexpr uint32_t kRowStride = 56;
inline constexpr uint32_t kRowParts[3] = {12, 16, 20};
constexpr int kMaxShown = 32;
constexpr uint32_t kUp = 0x1, kDown = 0x2, kAccept = 0x10, kBack = 0x20;
constexpr uint32_t kPlayerKeys = kUp | kDown | 0x4 | 0x8 | kAccept | kBack;  // a player's press this tick ends our ask
constexpr uint64_t kSeenFrames = 10, kAskFrames = 90;
constexpr int kStallFills = 3, kMaxPresses = 64;

// The editor that owns list widget `w` (vtable, owner and the editor's own widget word all agree), else 0.
template <class Rd>
inline uint32_t EditorOf(uint32_t w, Rd&& rd) {
  if (!w || rd(w) != kWidgetVtable) return 0;
  const uint32_t owner = rd(w + kWidgetOwner);
  if (owner < kMenuListener) return 0;
  const uint32_t e = owner - kMenuListener;
  return rd(e) == kEditorVtable && rd(e + kMenuWidget) == w ? e : 0;
}

// (The ask is a mouse_ask word in entrance_sdk.h: target = the data row, act 1 = a click; S114 ARMSERIAL.)

// One press of the walk from the list's cursor toward data row `target` (a direct walk: never over the wrap). done = the ask ends
// with this press (on the target: the accept for a click, nothing for a hover; or the target is no row of the list).
inline uint32_t StepToward(int cursor, int target, int count, bool click, bool& done) {
  done = false;
  if (target < 0 || target >= count) {
    done = true;
    return 0;
  }
  if (cursor == target) {
    done = true;
    return click ? kAccept : 0;
  }
  return target > cursor ? kDown : kUp;
}

}  // namespace wwe2k14::entrance_editor
