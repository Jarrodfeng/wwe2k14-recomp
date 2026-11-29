// wwe2k14 - S111 MAINMENUBOX: the pure rules under src\mouse_hit.h (a node's element array, an element's screen box, the
// SmartMenu row widget's element node and the row under a point), on an injected word / float reader, so a host unit
// plants guest memory (tools\input_scripts\mouse_hit_unit.cpp). mouse_hit.h calls them with its page-checked guest reads.
// docs\systems\menu_ui.md section 3b.
//
// The row widget (sub_8283DBF0, built by sub_8283E388 at SM+11664): +0 the rows (20 bytes of element indices each:
// select_set, Text_1 at +4, three bar pieces), +4 the row count, +64 the layout the SmartMenu is bound to (SM+11656). The
// indices are NOT into that layout: its three readers read (the row filler sub_8283B118, the show / hide sub_8283B6E8,
// the builder sub_8283DBF0's name search) first copy the layout's +12 word into word 0 of a pair (sub_82B074C8), and the
// element lookups (sub_82839AB8 / sub_82839DB8 / sub_82839B78 -> sub_82B3E258, sub_82B07620 -> sub_82B3E2C0) index the
// object in that word 0: the element node (+4 its record, whose +12 is the element count; +12 the element word array).
// Read as a node itself, the layout gave the main menu 1 box of 54 "elements" and no text row (MAINMENUBOX).
#pragma once

#include <cmath>
#include <cstdint>

namespace wwe2k14::mouse_hit_core {

constexpr uint32_t kElemKind = 380, kElemScaleX = 416, kElemScaleY = 420, kElemSizeX = 448, kElemSizeY = 452,
                   kElemAxisX = 720, kElemAxisY = 736, kElemCentreX = 768, kElemCentreY = 772;
constexpr uint32_t kKindText = 2;
constexpr uint32_t kHolderRecord = 4, kHolderElements = 12, kRecordElementCount = 12;
constexpr uint32_t kWidgetRows = 0, kWidgetRowCount = 4, kWidgetLayout = 64, kLayoutNode = 12, kRowStride = 20,
                   kRowText = 4;

struct Box {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool set = false;
  bool Contains(float x, float y) const { return set && x >= x0 && x < x1 && y >= y0 && y < y1; }
};

// Element i of a node (sub_82B3E258), 0 when out of range.
template <class W>
int32_t ElementCount(uint32_t node, W word) {
  const uint32_t rec = node ? word(node + kHolderRecord) : 0;
  return rec ? int32_t(word(rec + kRecordElementCount)) : 0;
}
template <class W>
uint32_t ElementAt(uint32_t node, int32_t i, W word) {
  const uint32_t arr = node ? word(node + kHolderElements) : 0;
  if (!arr || i < 0 || i >= ElementCount(node, word)) return 0;
  return word(arr + 4 * uint32_t(i));
}

// The element's box in the 1280 x 720 screen from its world matrix (sub_82B42DC0): centre (+768, +772) +- half the size
// (+448, +452) times the axis lengths |row 0| / |row 1|, a text element (kind 2) also times its scale (+416, +420).
// Not set: no element, or a degenerate / absurd box.
template <class W, class F>
Box ElementBox(uint32_t e, W word, F flt) {
  Box r;
  if (!e) return r;
  const float ax = std::hypot(flt(e + kElemAxisX), flt(e + kElemAxisX + 4));
  const float ay = std::hypot(flt(e + kElemAxisY), flt(e + kElemAxisY + 4));
  float w = flt(e + kElemSizeX) * ax, h = flt(e + kElemSizeY) * ay;
  if (word(e + kElemKind) == kKindText) w *= flt(e + kElemScaleX), h *= flt(e + kElemScaleY);
  const float cx = flt(e + kElemCentreX), cy = flt(e + kElemCentreY);
  if (!(w > 0 && h > 0 && w < 4096 && h < 4096 && std::isfinite(cx) && std::isfinite(cy))) return r;
  r = {cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, true};
  return r;
}

// The node the row widget's element indices are into: [[widget + 64] + 12] (sub_82B074C8's word 0), 0 when unbound.
template <class W>
uint32_t RowNode(uint32_t widget, W word) {
  const uint32_t layout = widget ? word(widget + kWidgetLayout) : 0;
  return layout ? word(layout + kLayoutNode) : 0;
}
// Row k's Text_1 element (row +4: the element the row filler sub_8283B118 sets the text of), 0 when none.
template <class W>
uint32_t RowTextElement(uint32_t widget, int k, W word) {
  const uint32_t rows = widget ? word(widget + kWidgetRows) : 0;
  if (!rows || k < 0 || k >= int(word(widget + kWidgetRowCount))) return 0;
  return ElementAt(RowNode(widget, word), int32_t(word(rows + uint32_t(k) * kRowStride + kRowText)), word);
}
// The first of rows 0..count-1 whose Text_1 element passes `usable` (shown, holding text) and whose box holds (x, y);
// -1 when none.
template <class W, class F, class U>
int RowAt(uint32_t widget, int count, float x, float y, W word, F flt, U usable) {
  for (int k = 0; k < count; ++k) {
    const uint32_t e = RowTextElement(widget, k, word);
    if (!e || !usable(e)) continue;
    if (ElementBox(e, word, flt).Contains(x, y)) return k;
  }
  return -1;
}

}  // namespace wwe2k14::mouse_hit_core
