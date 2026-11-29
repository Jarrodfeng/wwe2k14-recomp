// wwe2k14 - S111 MOUSEPAUSE: the in-match pause menu as its own code reads it: which object is the pause menu's list widget,
// which pad it listens to, where its rows are drawn and which row a drawn line is, and the press that walks its cursor.
// docs\systems\menu_ui.md section 4; src\mouse_pause.h uses it.
//   - The pause menu (vtable 0x8200D898, ctor sub_82385598 on the in-match menu base sub_823919F0) keeps its rows at +40
//     (20 bytes each: word 0 set = greyed, A refused by the dispatch sub_82409588; word 1 == 1 = not drawn), their count at
//     +44, its list widget at +36, the page kind at +392 and the 30 Years flag at +512. The widget (vtable 0x8201120C, made by
//     the menu's slot 24 sub_82383730 -> sub_8240A908) keeps the pad at +20 (= menu+144, the pad the pause was opened with),
//     its listener (menu+28) at +24, the cursor at +36, the press word +76 (UP 1, DOWN 2, accept 16, back 32: the mover
//     sub_82409D10 masks +104 / +108, the dispatch sub_82409588).
//   - The widget's tick sub_8240AB58 fills only pad +20 (all four when it is -1) through sub_82C3CB50(pad) = the pad object
//     handed to the fill sub_824097A0 as r4.
//   - The row draw sub_82383C48 (menu+64 slot 2) picks a record and a first element of the pause layout ([0x836F2E6C]+100):
//     DrawPauseTop 120 / element 45, DrawPauseTopStory 151 / 548 when +512 == 1, DrawControl_info 153 / 532 on page 1; it
//     hides those elements (+144 = 1) and shows one per drawn row in order (+144 = 0), the j-th drawn row on element first + j,
//     with (records 120 / 151) the line offset +124 = 12 j - 12 (n / 2) (+ 6 when n is even), n = the drawn rows.
//   - An element sits at (+4 x node+92 + +120 + node+80, +8 x node+96 + +124 + node+84), width +132 x +12 x node+92 x +20,
//     anchor byte +52: 0 = from its corner, 4 = centred (sub_823BEFD0, sub_823BEE70; its other anchors 1 / 3 right-
//     aligned, 5 centred across and 2 / 3 / 5 shifted down are not modelled: the pause rows use 0 and 4 only); layout
//     units are 640 x 360 (x 2).
// Pure (no SDK): guest words through a callable rd(guest address) -> uint32_t, big-endian as the game stores them (tools\
// input_scripts\mouse_pause_unit.cpp).
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace wwe2k14::mouse_pause_rules {

constexpr uint32_t kPauseMenuVtable = 0x8200D898;
constexpr uint32_t kMenuListener = 28, kMenuWidget = 36, kMenuRows = 40, kMenuRowCount = 44, kMenuPageKind = 392,
                   kMenuStory = 512;
constexpr uint32_t kRowStride = 20, kRowHidden = 4, kRowNotDrawn = 1;
constexpr int kMaxRows = 16;
constexpr uint32_t kWidgetPad = 20, kWidgetOwner = 24, kWidgetCursor = 36, kWidgetPress = 76;
constexpr uint32_t kPressUp = 0x1, kPressDown = 0x2, kPressAccept = 0x10, kPressBack = 0x20;
// The pad table (sub_82C3CB50): [0x83940134] +8 the pad objects, +12 their count.
constexpr uint32_t kPadTablePtr = 0x83940134, kPadTableArray = 8, kPadTableCount = 12;
// The match 2D step's object (class 0x8200B09C, its one instance [0x836F2E74]; sub_82354E38): +308 = 1 while the pause is up.
constexpr uint32_t kMatch2dPtr = 0x836F2E74, kMatch2dState = 308, kPauseUp = 1;
// The 2D manager (class 0x8200AFD0, [0x836F2E6C]): +100 the pause layout (sub_8234DCE0, game2dHD.pac key 40).
constexpr uint32_t kGame2dPtr = 0x836F2E6C, kGame2dLayout = 100;
// The layout reader: +4 the records (124 bytes; sub_823BF640), +8 the elements (192 bytes), +24 their count, +40 the remap
// flag (set: both getters look the key up instead: not read here, no rows).
constexpr uint32_t kLayoutRecords = 4, kLayoutElements = 8, kLayoutElementCount = 24, kLayoutRemap = 40,
                   kRecordStride = 124, kElementStride = 192;
constexpr uint32_t kNodeX = 80, kNodeY = 84, kNodeSx = 92, kNodeSy = 96, kNodeSkip = 104;
constexpr uint32_t kElemX = 4, kElemY = 8, kElemSx = 12, kElemW = 20, kElemAnchor = 52, kElemRunX = 120, kElemRunY = 124,
                   kElemRunSx = 132, kElemHidden = 144;
constexpr int kRowsPerSet = 8;
// One drawn line in layout units: the draw's line step (image word 0x8200D840 = 12; the CONTROLS rows sit 12 apart in the file).
constexpr float kLineStep = 12.0f, kLayoutToScreen = 2.0f;

template <class Rd>
inline float F(Rd&& rd, uint32_t a) {
  const uint32_t w = rd(a);
  float f;
  std::memcpy(&f, &w, 4);
  return f;
}

// The pause menu that owns list widget `w` (its listener at w+24 is menu+28, and the menu's widget is w), else 0.
template <class Rd>
inline uint32_t PauseMenuOf(uint32_t w, Rd&& rd) {
  const uint32_t owner = w ? rd(w + kWidgetOwner) : 0;
  if (owner < kMenuListener) return 0;
  const uint32_t menu = owner - kMenuListener;
  return rd(menu) == kPauseMenuVtable && rd(menu + kMenuWidget) == w ? menu : 0;
}

// The pad index the widget's tick fills: its own pad, or (-1: every pad) the mouse's.
inline int WantedPad(int32_t widget_pad, int mouse_user) { return widget_pad >= 0 ? widget_pad : mouse_user; }

// sub_82C3CB50: the pad object of pad index i, 0 when none.
template <class Rd>
inline uint32_t PadObject(Rd&& rd, int i) {
  const uint32_t table = rd(kPadTablePtr);
  if (!table || i < 0 || i >= int(rd(table + kPadTableCount))) return 0;
  const uint32_t array = rd(table + kPadTableArray);
  return array ? rd(array + 4 * uint32_t(i)) : 0;
}

struct RowSet {
  uint32_t record, first;
};
// The record and first row element the row draw uses for this menu (sub_82383C48 +80..+E8).
inline RowSet PickRowSet(uint32_t story, uint32_t page_kind) {
  if (story == 1) return {151, 548};
  if (story == 0 && page_kind == 1) return {153, 532};
  return {120, 45};
}

// The menu row drawn as line j (rows whose word 1 is 1 are not drawn and take no line), -1 when none.
template <class Rd>
inline int RowOfLine(uint32_t menu, Rd&& rd, int j) {
  const uint32_t rows = rd(menu + kMenuRows);
  const int n = int(rd(menu + kMenuRowCount));
  for (int i = 0, k = 0; rows && i < n && i < kMaxRows; ++i) {
    if (rd(rows + uint32_t(i) * kRowStride + kRowHidden) == kRowNotDrawn) continue;
    if (k++ == j) return i;
  }
  return -1;
}

struct Band {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool set = false;
  bool Contains(float x, float y) const { return set && x >= x0 && x < x1 && y >= y0 && y < y1; }
};

// Element `e`'s line on the 1280 x 720 screen under record node `node`: its width, one line step tall (from its corner for
// anchor 0, centred otherwise: the pause rows' anchors are 0 and 4 only). Not set for a degenerate width.
template <class Rd>
inline Band LineBand(uint32_t node, uint32_t e, Rd&& rd) {
  Band b;
  const float sx = F(rd, node + kNodeSx), sy = F(rd, node + kNodeSy);
  const float x = F(rd, e + kElemX) * sx + F(rd, e + kElemRunX) + F(rd, node + kNodeX);
  const float y = F(rd, e + kElemY) * sy + F(rd, e + kElemRunY) + F(rd, node + kNodeY);
  const float w = F(rd, e + kElemRunSx) * F(rd, e + kElemSx) * sx * F(rd, e + kElemW);
  if (!(w > 0 && w < 2048 && std::isfinite(x) && std::isfinite(y))) return b;
  const uint32_t anchor = rd(e + kElemAnchor) >> 24;
  const float x0 = anchor == 0 ? x : x - w / 2, y0 = anchor == 0 ? y : y - kLineStep / 2;
  b = {x0 * kLayoutToScreen, y0 * kLayoutToScreen, (x0 + w) * kLayoutToScreen, (y0 + kLineStep) * kLayoutToScreen, true};
  return b;
}

// Whether the mouse's pending asks (hover target, click, wheel, back) lapse at this fill of the pause menu's widget. They
// were made for the list the player saw, so they last only while that widget keeps the input: another menu object, or a
// fill after a gap longer than `window` frames (the pause closed and opened again, possibly at the same heap address; a
// confirm over it), drops them. last_seen 0 = the first fill.
inline bool AsksLapse(uint32_t menu, uint32_t last_menu, uint64_t frame, uint64_t last_seen, uint64_t window) {
  return menu != last_menu || last_seen == 0 || frame > last_seen + window;
}

// The press that walks the cursor to `target`: on the target, the accept when `select`; one row away, that move; further,
// the cursor first goes on the target's neighbour (`store_cursor`) so the game's own move lands on the target. drop: the
// target is not a row, or a one-row list whose cursor is elsewhere.
struct Press {
  int store_cursor = -1;
  uint32_t bits = 0;
  bool reached = false, drop = false;
};
inline Press Toward(int cursor, int target, int count, bool select) {
  Press p;
  if (target < 0 || target >= count) {
    p.drop = true;
    return p;
  }
  if (cursor == target) {
    p.reached = true;
    if (select) p.bits = kPressAccept;
    return p;
  }
  int from = cursor;
  if (cursor < 0 || cursor >= count || target - cursor > 1 || cursor - target > 1) {
    from = target > 0 ? target - 1 : target + 1;
    if (from >= count) {
      p.drop = true;
      return p;
    }
    p.store_cursor = from;
  }
  p.bits = target > from ? kPressDown : kPressUp;
  return p;
}

}  // namespace wwe2k14::mouse_pause_rules
