// wwe2k14 - S114 TOUCHBACK: a click / tap on the bottom button legend inside a match's menus (the pause menu and the questions
// it opens), decided from the game's own legend (docs\research\s114\TOUCHBACK.md; TOUCH_BRIEF item 5, Jarrod: "They can tap the
// B index like the mouse does"). A phone has no right button, so this is the BACK by touch there; the PC mouse gets it too.
//
// What the game shows: the pause menu and its questions draw no legend of their own (their layout records in game2dHD.pac key
// 40, DrawPauseTop 120 .. DrawControl_info 153, hold none); the legend under them is the front end's bottom legend (the only
// instance of its class, vtable 0x820486E8, built by sub_8290A7C8 at HMCl +300), at the place and in the look of the front-end
// screens' (the pause shows A SELECT, B CANCEL: legend 4). Its asked id is HMCl +364 (src\mouse_back.h AskedLegendId); its
// pairs come from the legend table (mouse_back LegendPairs). While the help popup is open the bottom legend is hidden
// (sub_8290B0F8), so nothing there is tapped.
//
// Where each item is (S114 BACKBAND, docs\research\s114\BACKBAND.md): where the game drew it, read off the legend object, no
// fitted band. The legend build (sub_8293E150) lays pair k out as item k (sub_8293DD78; for the footer element, CMSM 106 / 107,
// anchor 0, through sub_8293D200): its left edge at legend +752 + 4k (item 0 = the element's x; item k = item k-1's edge + item
// k-1's width + the gap [+984] x [+768]), the item count at +68, the whole run's width at +772, in layout units. The legend's
// draw (sub_8293D2A0, slot 1 of its +16 sub-object) sets the global 2D transform (sub_827EC000: scale 2, offset 0; scale 1.11,
// offset -31.71 while [0x8392DC4C] is set) and puts item k's text at exactly that x, so the screen x = (x + offset) x scale
// (the 2D clip's form: src\ui_box_recorder_core.h Transform). The gap between two items is split at its middle; the last item
// ends at item 0's edge + the run's width. The y band stays the measured one (the element's y 323 x 2 = 646).
// The press: the tapped item's button is the screen's back (mouse_back RightClickButton, the right click's own rule) -> the
// in-match menu's back; else A -> its accept on the row the game's cursor is on. Other buttons have no in-match press here.
// The SDK layer (src\mouse_ingame_legend.h) presses through the in-match menus' own press word (src\mouse_ingame.h), never an
// XInput button: a pad B in play is a game move.
// Pure (no SDK): guest words through rd(guest address) -> uint32_t (tools\input_scripts\mouse_ingame_legend_unit.cpp).
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

#include "mouse_back.h"

namespace wwe2k14::mouse_ingame_legend {

// The legend's y band in the game's 1280 x 720 screen (the listener static_asserts it equal src\mouse_menu.h kLegendY0 / kLegendY1).
constexpr float kY0 = 645, kY1 = 668;

// The legend object's layout of its items (sub_8293DD78 / sub_8293D200; reset by its slot 6 sub_8293B2F0).
constexpr uint32_t kBuiltIdOffset = 60;     // the id the items were laid out for (the build copies the asked +64: sub_8293E150 +24)
constexpr uint32_t kItemCountOffset = 68;   // the items laid out (sub_8293D200 +8C)
constexpr uint32_t kItemXOffset = 752;      // item k's left edge, f32 at +752 + 4k (sub_8293D200 +20 / +80)
constexpr uint32_t kItemGapOffset = 768;    // the gap between items, f32 (the record's byte +19: sub_8293E150 +84)
constexpr uint32_t kRunWidthOffset = 772;   // the whole run's width, f32 (sub_8293DD78 +2F4)
constexpr uint32_t kSqueezeOffset = 984;    // the squeeze (1, or the element's width / the run's: sub_8293C810 +388)
// The global 2D transform the draw sets (sub_827EC000 +3C..+9C).
constexpr uint32_t kSdFlag = 0x8392DC4C;
constexpr float kHdScale = 2.0f, kHdOffset = 0.0f, kSdScale = 1.11f, kSdOffset = -31.711712f;

enum class Act : uint8_t { kNone = 0, kAccept = 1, kBack = 2 };

struct Tap {
  Act act = Act::kNone;
  int item = -1;         // the legend item (= its pair index 0..3) under the point, -1 = not on the legend's items
  uint16_t button = 0;   // that item's XInput button (0: no item there, or a button with no pad bit)
  uint32_t legend = 0;   // the legend id read (0: none)
};

inline float AsFloat(uint32_t w) {
  float f;
  std::memcpy(&f, &w, sizeof f);
  return f;
}

// The pair index of the legend item drawn under the game-screen point (ux, uy), -1 = none. `pairs` = the legend's pairs (an
// item is a pair with an icon or a label). -1 too while the items laid out are not the asked legend's (a new id asked and not
// yet built: sub_8293AE90 can store +64 and leave the build to the legend's task sub_8293B248, the old items still drawn),
// while the object's item count is not the pairs' (the build is laying them out), or while its numbers are not finite.
template <class Rd>
inline int ItemAt(float ux, float uy, const mouse_back::Pair (&pairs)[mouse_back::kPairs], Rd&& rd) {
  if (uy < kY0 || uy >= kY1) return -1;
  const uint32_t hmcl = mouse_back::HmclObject(rd);
  if (!hmcl) return -1;
  const uint32_t lg = hmcl + mouse_back::kLegendOffset;
  if (rd(lg + kBuiltIdOffset) != rd(lg + mouse_back::kLegendIdOffset)) return -1;
  int shown[mouse_back::kPairs] = {};
  int n = 0;
  for (int k = 0; k < mouse_back::kPairs; ++k)
    if (pairs[k].icon != mouse_back::kNone || pairs[k].label != mouse_back::kNone) shown[n++] = k;
  if (n == 0 || rd(lg + kItemCountOffset) != uint32_t(n)) return -1;
  const bool sd = rd(kSdFlag) != 0;
  const float scale = sd ? kSdScale : kHdScale, offset = sd ? kSdOffset : kHdOffset;
  const float lx = ux / scale - offset;  // the point in layout units
  auto edge = [&](int i) { return AsFloat(rd(lg + kItemXOffset + 4 * uint32_t(shown[i]))); };
  const float half_gap = 0.5f * AsFloat(rd(lg + kSqueezeOffset)) * AsFloat(rd(lg + kItemGapOffset));
  const float end = edge(0) + AsFloat(rd(lg + kRunWidthOffset));
  if (!std::isfinite(half_gap) || !std::isfinite(end) || half_gap < 0) return -1;
  for (int i = 0; i < n; ++i) {
    const float left = i == 0 ? edge(0) : edge(i) - half_gap;
    const float right = i + 1 < n ? edge(i + 1) - half_gap : end;
    if (!std::isfinite(left) || !std::isfinite(right)) return -1;
    if (lx >= left && lx < right) return shown[i];
  }
  return -1;
}

// What a click / tap at (ux, uy) presses in an in-match menu, read from the legend the game shows now.
template <class Rd>
inline Tap TapAt(float ux, float uy, Rd&& rd) {
  Tap t;
  if (uy < kY0 || uy >= kY1) return t;
  if (mouse_back::OpenPopupId(rd)) return t;  // the help popup is up: the bottom legend is hidden meanwhile
  t.legend = mouse_back::AskedLegendId(rd);
  mouse_back::Pair pairs[mouse_back::kPairs];
  if (!mouse_back::LegendPairs(rd, t.legend, pairs)) return t;  // ids 0 / 1 (none shown), or not in the table
  t.item = ItemAt(ux, uy, pairs, rd);
  if (t.item < 0) return t;
  t.button = mouse_back::PadBitOfIcon(pairs[t.item].icon);
  if (!t.button) return t;
  if (t.button == mouse_back::RightClickButton(rd))
    t.act = Act::kBack;
  else if (t.button == mouse_back::kXA)
    t.act = Act::kAccept;
  return t;
}

}  // namespace wwe2k14::mouse_ingame_legend
