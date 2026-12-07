// jukebox: the pure rules of the mouse / touch on OPTIONS > MUSIC JUKEBOX (S112 JUKEMOUSE; docs\research\s112\JUKEMOUSE.md). Both tabs
// (the game's MUSIC JUKEBOX and our CUSTOM MUSIC, src\jukebox_custom.h) are the same page with the same rows, so one rule set serves both.
// The SDK layer is jukebox_sdk.h (its hook row jukebox_hooks.inc); the unit is tools\input_scripts\mouse_jukebox_unit.cpp.
//
// The page (MusicJukeBoxMain, vtable 0x82065560) is a UI layout page's frame, not a mixin page: its input is the layout page's command
// records (MnUIHD.pac p4/0 page 0: logical 5 -> CB_InputUp, 7 -> CB_InputDown, 3 -> CB_InputSub2 (PLAY), 0 -> CB_InputDecision, 12 / 13
// -> CB_InputL1 / R1), each a test of the layout page's input mixin's press word ([page + 924] + 56, sub_82B44F40) run into the frame's
// slot 32 sub_82B3A4B8. So the mouse presses into that mixin at its own fill (src\mouse_press.h), like the UI lists (src\mouse_menu.h).
// The frame's words: +4 the layout page, +8 busy (1 = a PLAY preview: input ignored), +12 list mode (0 main, 1 the USER PLAYLIST
// sub-list), +24 the row count, +28 the cursor, +32 the first row of the 14-row window (UP / DOWN keep cursor - first in 0..13,
// sub_82B3A4B8 +108..+134). The draw sub_82B388B8 shows row first - 1 + s in slot s (slot 0 only when first > 0: the half row above the
// window; slot 15 the half row below it), hiding every slot's list_k group (+704) first and showing the slots that hold a row. Slot s's
// element indices are a 64-byte record at frame +608 + 64 s (the enter sub_82B3AAB8 finds them by name): +0 list_s, +4 music_name,
// +8 check_tex_1, +12 music_list_tex_R, +16 music_list_tex_C, +20 music_list_tex_L, +24 Beta_check, +28 Beta_base.
// Pure (no SDK): numbers in, numbers out.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../mouse_ask.h"  // Ask, RowCol: the goal's word (pure, no SDK)

namespace wwe2k14::mouse_jukebox {

// ---- the game's facts (docs\research\s112\JUKEBOX.md, JUKEMOUSE.md) ----
constexpr uint32_t kFramePage = 4, kFrameBusy = 8, kFrameListMode = 12, kFrameCount = 24, kFrameCursor = 28, kFrameFirst = 32;
constexpr uint32_t kSlotTable = 608, kSlotStride = 64;  // sub_82B3AAB8 +64..+190 (16 records), read by sub_82B388B8 +C0 / +14C
constexpr uint32_t kSlotList = 0, kSlotTexR = 12, kSlotTexC = 16, kSlotTexL = 20;
constexpr int kSlots = 16;
constexpr int kWindow = 14;            // rows first .. first + 13 are whole (sub_82B3A4B8 +128: cursor - first < 14, else first = cursor - 13)
constexpr uint32_t kPageMixin = 924;   // the layout page's input mixin (sub_82B44F40 reads [page + 924] + 56)
constexpr uint32_t kPageTree = 8, kTreeNodes = 8, kNodeArray = 704, kNodeCount = 140, kPageNodeId = 576, kNodeStride = 272;  // sub_82B44C78
// The scroll pieces of the page's node 0 (MnUIHD.pac p4/0: 12 scrolltex_1_lower, 13 scrolltex_1_middle, 14 scrolltex_1_upper, 15
// scroll_bar; uipr.py --leaf p4/0 --elements).
constexpr int kTrackFirst = 12, kTrackLast = 14, kScrollBar = 15;
constexpr const char* kScrollBarName = "scroll_bar";
// The mixin's press word bits (src\mouse_press.h; the direction masks are row [mixin + 12] of 0x8200F510: row 0 = up 1, right 8, down 2,
// left 4). Y = 64, X = 128 (src\mouse_back.h: the keyboard's Y / X slots).
constexpr uint32_t kMixinPadRow = 12, kDirTable = 0x8200F510;
constexpr uint32_t kUp = 0x1, kDown = 0x2, kAccept = 0x10, kBack = 0x20, kY = 0x40, kX = 0x80, kLb = 0x100, kRb = 0x200;
// Wheel: rows per notch (the window moves; the cursor follows only when it would leave the window).
constexpr int kWheelRows = 3;

struct Box {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool set = false;
  bool Contains(float x, float y) const { return set && x >= x0 && x < x1 && y >= y0 && y < y1; }
};

// The row slot s shows (the draw's rule: slot s = row first - 1 + s).
constexpr int RowOfSlot(int first, int slot) { return first - 1 + slot; }
// The slots a click takes: the window's whole rows (slot 1 = row first .. slot 14 = row first + 13). The half rows in slots 0 / 15 are
// reached by the wheel or a drag.
constexpr bool SlotClickable(int slot) { return slot >= 1 && slot <= kWindow; }

// The page as the game thread last published it (the SDK fills it at the page mixin's fill).
struct View {
  Box rows[kSlots]{};
  bool shown[kSlots]{};
  Box track{};  // the scroll track (the union of the three scrolltex pieces)
  int first = 0, count = 0, cursor = 0;
};

// The row under the point, -1 = none.
inline int HitRow(const View& v, float ux, float uy) {
  for (int s = 1; s <= kWindow; ++s) {
    if (!v.shown[s] || !v.rows[s].Contains(ux, uy)) continue;
    const int row = RowOfSlot(v.first, s);
    return row >= 0 && row < v.count ? row : -1;
  }
  return -1;
}

// The highest first row (the window full at the list's end).
constexpr int MaxFirst(int count) { return count > kWindow ? count - kWindow : 0; }
constexpr int ClampFirst(int first, int count) { return std::clamp(first, 0, MaxFirst(count)); }
// The cursor kept inside the window [first, first + 13] (the game's own invariant after UP / DOWN).
constexpr int CursorInWindow(int cursor, int first, int count) {
  return count <= 0 ? 0 : std::clamp(cursor, first, std::min(first + kWindow - 1, count - 1));
}

// A point on the scroll track -> the first row there (the track's top = row 0, its bottom = the last window).
inline int FirstForTrack(const Box& track, float uy, int count) {
  if (!track.set || track.y1 <= track.y0) return 0;
  const float f = std::clamp((uy - track.y0) / (track.y1 - track.y0), 0.0f, 1.0f);
  return ClampFirst(int(std::lround(f * float(MaxFirst(count)))), count);
}
// A drag on the rows: the content follows the finger (a drag up shows later rows).
inline int FirstForDrag(int first0, float dy, float row_h, int count) {
  if (row_h <= 0) return ClampFirst(first0, count);
  return ClampFirst(first0 + int(std::lround(-dy / row_h)), count);
}

// One goal of the mouse: the row the cursor goes to, the window's first row (-1 = the game's own window rule), the press once there.
struct Goal {
  int target = -1, first = -1;
  uint32_t act = 0;  // 0 = select only; kAccept = then the game's CB_InputDecision (tick / untick, or open the USER PLAYLIST)
  bool live = false;
};
// The goal as ONE mouse_ask word (jukebox_sdk.h State::goal, an AskCell: who armed it and its serial ride with it, S115 TIPGREEN3):
// target = RowCol(goal row + 1, window first + 1) (row -1..32766, first -1..65534; the list holds at most a few hundred rows,
// src\jukebox_custom_core.h kMaxRows for our tab), act = the press once there (16 bits: kAccept or 0); no goal = the empty ask (target -1).
inline mouse_ask::Ask GoalAsk(const Goal& g) {
  return g.live ? mouse_ask::Ask{mouse_ask::RowCol(g.target + 1, g.first + 1), g.act} : mouse_ask::Ask{};
}
inline Goal GoalOf(const mouse_ask::Ask& a) {
  return a.target < 0 ? Goal{} : Goal{mouse_ask::RowOf(a.target) - 1, mouse_ask::ColOf(a.target) - 1, a.act, true};
}

// What one fill does toward a goal. The press is a direction (kUp / kDown: the game's own move, its sound and its legend refresh) or
// the goal's act; `cursor` / `first` >= 0 = words to write first.
struct Plan {
  int cursor = -1, first = -1;
  uint32_t press = 0;
  bool done = false;
};
// The cursor is walked: it goes next to the target inside the window and ONE game UP / DOWN lands it there (its sound, its legend; the
// window rule then keeps the first row: target - first is in 0..13); a click's act is pressed at the fill that finds the game's cursor
// on the target. Every click path walks first (JUKEMOUSE review): the touch tap policy (src\touch_tap.h) drops the accept after a
// direction press, so a tap on a row the cursor is not on selects it and a tap on the cursor's row ticks it (Jarrod 2026-12-02: "First
// tap to select, second to go in"); a swipe's accept is always dropped. The first row: the goal's, else the window moved only as far
// as the target needs.
inline Plan PlanStep(int count, int cursor, int first, const Goal& g) {
  Plan p;
  p.done = true;
  if (!g.live || count <= 0 || g.target < 0 || g.target >= count) return p;
  const int t = g.target;
  int f = g.first >= 0 ? ClampFirst(g.first, count) : (t < first ? t : t > first + kWindow - 1 ? t - (kWindow - 1) : first);
  f = std::clamp(f, std::max(0, t - (kWindow - 1)), t);  // the target is inside the window
  if (f != first) p.first = f;
  if (cursor == t) {
    p.press = g.act;
    return p;
  }
  // (count >= 2 here: cursor != t and both are rows)
  const int n = t + 1 < count ? t + 1 : t - 1;
  p.cursor = n;
  p.press = n > t ? kUp : kDown;
  p.done = false;  // the next fill checks that the move landed
  return p;
}

// The legend's XInput button (src\mouse_back.h kXA ..) -> the page mixin's press bit; 0 = none we press.
constexpr uint32_t MixinBitOfPad(uint16_t x) {
  switch (x) {
    case 0x1000: return kAccept;  // A
    case 0x2000: return kBack;    // B
    case 0x4000: return kX;       // X
    case 0x8000: return kY;       // Y
    case 0x0100: return kLb;
    case 0x0200: return kRb;
    default: return 0;
  }
}

// ---- the header's tab arrows (drawn by lane JUKEHEAD; their hit boxes come from its one layout function through the SDK's
// g_arrow_source, game-screen units 1280 x 720). Which arrow is under the point: -1 previous, +1 next, 0 none.
struct Arrows {
  Box prev{}, next{};
};
inline int ArrowAt(const Arrows& a, float ux, float uy) {
  if (a.prev.Contains(ux, uy)) return -1;
  if (a.next.Contains(ux, uy)) return 1;
  return 0;
}

}  // namespace wwe2k14::mouse_jukebox
