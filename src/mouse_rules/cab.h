// cab: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once
// S114 MS_CAB (docs\research\s114\MS_CAB.md): Create a Championship's mixin menus. Every CAB menu helper takes the CABI layout from
// the global holder [0x839294B4] + 48 (sub_833467C0), so the rows use Cells::layout_global. Pure code: the host unit compiles it.

#include <cstdint>

namespace wwe2k14::mouse_cab {

namespace mr = ::wwe2k14::mouse_mixin_page_rules;

constexpr uint32_t kLayoutHolder = 0x839294B4, kLayoutOff = 48;
// The design page (vt 0x821B4F40): row k is element 307 + k for a created belt (the menu's +612 = page + 1204 nonzero), else
// 269 + k (sub_833453A8 / sub_83346D30).
constexpr uint32_t kDesignPage = 0x821B4F40, kDesignCreated = 592 + 612;
constexpr int32_t kDesignStock = 269, kDesignCreatedFirst = 307;
// The ring announcement page (vt 0x821B4690): word row k (k < 6) is its value text 1125 + k (`_A01`..; its number `_no1`.. 1119 + k
// is 8 units wide), ACCEPT (row 6) is 1131 (`_con`, text 34050) (sub_83348008; q layout +48 --el N).
constexpr uint32_t kRingPage = 0x821B4690;
constexpr int32_t kRingFirst = 1125, kRingAccept = 1131, kRingWords = 6;

inline int DesignElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  const bool created = page && rd(page + kDesignCreated) != 0;
  return (created ? kDesignCreatedFirst : kDesignStock) + row;
}
inline int RingElement(mr::Reader, const mr::Rule&, uint32_t, int, int row) {
  return row < kRingWords ? kRingFirst + row : kRingAccept;
}
inline constexpr mr::Adapter kDesign{.element = &DesignElement};
inline constexpr mr::Adapter kRing{.element = &RingElement};

// S114 CABHELD (docs\research\s114\CABHELD.md): the CAB pages that read a direction from the mixin's HELD word +60 do it in the
// mixin's slot 24, which the shared move sub_823BC968 calls only after a PRESS (+56) direction moved an axis, so their rows set
// Rule::held_press (the direction pressed and held on one fill, as the pad's d-pad does).
// The 3 x 3 base picker (page vt 0x821B4078, mixin vt 0x821B3FA0, slot 24 sub_83339D10): row mixin + 276 (wraps 0..2), column
// mixin + 272 (0..2; LEFT at 0 / RIGHT at 2 turn the page mixin + 264), cell (col, row) = element 334 + 3 row + col (sub_83348850).
constexpr uint32_t kBasePickerPage = 0x821B4078;
inline constexpr mr::Axis kBasePickerRow{.cur = 276, .fixed = 3, .wrap_fixed = true};
inline constexpr mr::Axis kBasePickerCol{.cur = 272, .fixed = 3};
// The value page (vt 0x821B5690, mixin vt 0x821B55B8): 7 rows, row k's label 115 + k for k < 5, then 116 + k (sub_83348E90); row 4
// steps the value page + 504 (mixin + 476), 0..255, on LEFT / RIGHT (slot 24 sub_8333EAD8 by one, slot 37 sub_8333E9C8 by two from
// the 10th step).
constexpr uint32_t kValuePage = 0x821B5690, kValueWord = 504;
inline int ValueElement(mr::Reader, const mr::Rule&, uint32_t, int, int row) {
  return row < 0 || row > 6 ? -1 : row < 5 ? 115 + row : 116 + row;
}
inline constexpr mr::Adapter kValueRows{.element = &ValueElement};
// EDIT LAYERS (vt 0x821B5900): the menu [page + 284] (sub_8334ACD8, CABI) shows 18 rows from its scroll top + 116 (sub_8334B030);
// on-screen row j is item top + j. Its draw sub_8334A768 hides the text 880 + j and the layer box 899 + j of every row, then shows
// the text 880 + j for a HEADER entry (entry byte +1 set; the slot 24 sub_8333EE78 skips those rows) and the layer box 899 + j
// (group 22 + j) for a layer: the layer row's frame is that group's child 0, layer_waku01 = element 464 + 5j (S114 CABHELD review).
constexpr uint32_t kEditLayersPage = 0x821B5900, kEditLayersMenu = 284, kEditLayersTop = 116;
constexpr int kEditLayersShown = 18, kEditLayersFrame = 464, kEditLayersFrameStep = 5;
inline int EditLayersShown(mr::Reader rd, const mr::Rule& r, uint32_t obj, bool) {
  const uint32_t menu = rd(obj - r.page_off + kEditLayersMenu);
  if (!menu) return 0;
  const int left = int(rd(obj + mr::kMRows)) - int(rd(menu + kEditLayersTop));
  return left < 0 ? 0 : left > kEditLayersShown ? kEditLayersShown : left;
}
inline int EditLayersTarget(mr::Reader rd, const mr::Rule& r, uint32_t obj, int col, int row, bool col_axis) {
  if (col_axis) return col;
  const uint32_t menu = rd(obj - r.page_off + kEditLayersMenu);
  return menu ? int(rd(menu + kEditLayersTop)) + row : -1;
}
inline constexpr mr::Adapter kEditLayers{.shown = &EditLayersShown, .target = &EditLayersTarget};
// MOVE LAYER (vt 0x821B5A38): the shared move steps the layer's slot (the mixin cursor over the layer count, sub_83342300); its
// slot 24 (sub_8333DA48) only redraws (456 = slot + 1, the three previews) and blinks the arrows 451 / 452 from the held word. No
// cell has a box (the arrows are size 0): one row shown, so the wheel moves the layer; a click is the accept (whole_screen).
constexpr uint32_t kMoveLayerPage = 0x821B5A38;
inline int OneShown(mr::Reader, const mr::Rule&, uint32_t, bool) { return 1; }
inline constexpr mr::Adapter kMoveLayer{.shown = &OneShown};
// The announcer word picker (vt 0x821B47C8, mixin vt 0x821B46F0): 22 words a page (sub_8333B618), row k = element 1135 + k
// (sub_83348340); its slot 24 (sub_83337088) turns the page on a held LEFT / RIGHT (sub_83336498).
constexpr uint32_t kAnnouncerPage = 0x821B47C8;

}  // namespace wwe2k14::mouse_cab
