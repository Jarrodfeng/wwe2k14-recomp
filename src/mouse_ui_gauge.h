// wwe2k14 - S114 MS_UISLIDER: the OPTIONS gauges (sliders) under the mouse or a finger: the pure rules (std only; host unit
// tools\input_scripts\mouse_ui_gauge_unit.cpp). The SDK side is the UI-list section of src\mouse_menu.h (FindGauges, GaugeStep,
// GaugeClick, GaugeDrag). Note: docs\research\s114\MS_UISLIDER.md.
//
// The game: an options page's gauge row (SOUND's five volumes 0..10, BRIGHTNESS 0..10, BALANCING's rates 0..100 in 5s) shows
// its value through the shared gauge setter sub_82B3BBD0(helper, row, value, max): it finds the layout group gauge_set%02d and
// its child option_gauge_beta (the fill), hides the fill at value 0 (its hide word +704), else sets the fill's width +448 to
// helper+32 x value / max. In the layout (MnUIHD.pac p6/0) every gauge_setNN group is the group, its track option_gauge_1,
// then its fill option_gauge_beta, in that order. The value changes only by the page's own LEFT / RIGHT, one step a press;
// A on any options row goes to the page's ChangeObserver page, which saves and leaves the page (every p6/0 option row item
// targets that page; its update sub_82B220A0).
// So: a click / drag on the track gives a target fraction along it; the seek presses LEFT / RIGHT one at a time until the
// fill's width, as a fraction of the track's, is within half a step of the target (the step: the change the last press made;
// kept per row across goals, so a drag's next goal inside half a step presses nothing).
// The game's own fill is the stop; nothing is written. A click elsewhere on a gauge row only selects the row (never A).
// Widths, not edges: the box centre of a scaled sprite depends on its anchor, its width does not; and the page's slide-in
// scales track and fill alike, so their ratio holds while it runs.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wwe2k14::mouse_ui_gauge {

inline constexpr const char* kTrackName = "option_gauge_1";
inline constexpr const char* kFillName = "option_gauge_beta";
// The UI list ask's act meaning "on reaching the row, seek the bar's goal": never pressed (ListPressStep turns it into the
// seek; the list's press word has no 0x8000 bit of ours).
constexpr uint16_t kActGauge = 0x8000;
// A click counts on the bar this far outside its drawn box (screen units): the bar is thin.
constexpr float kPadX = 8, kPadY = 10;
// Before a press has shown the step, a goal this close counts as reached.
constexpr float kFirstTolerance = 0.02f;
constexpr int kMaxPresses = 30;   // per goal (BALANCING's 0..100 in 5s is 20 steps)
constexpr int kWaitFills = 12;    // fills with the fill unmoved after a press: the press did nothing (an end of the range)
constexpr int kMaxReversals = 2;  // direction changes per goal before the seek gives up (a fill that does not track the value)

// The point is on the track's drawn box (with the pads above).
inline bool OnTrack(float x0, float y0, float x1, float y1, float ux, float uy) {
  return x1 > x0 && ux >= x0 - kPadX && ux < x1 + kPadX && uy >= y0 - kPadY && uy < y1 + kPadY;
}
// The fraction along the track at x (past its ends = 0 / 1).
inline float TrackFraction(float x0, float x1, float ux) {
  return x1 > x0 ? std::clamp((ux - x0) / (x1 - x0), 0.0f, 1.0f) : 0.0f;
}
// S114 ARROWS review: a row's value arrows are the two children of its cursor set corsor_set%02d, named by the table 0x8362949C
// (corsor01L_c_1 / corsor01R_c_1: so named on every row of the options pages, MnUIHD p6/0, and of MATCH RULES, p2/0; kind 5, the
// class sub_82B4CA08; 18 x 18 in their records). The options draws show them on the cursor row only (sub_82B3BEC8: on any other row
// sub_82B3BA70 hides both children, their own +704). A click on one = one LEFT / RIGHT on its row; a click on the row's text only
// selects it (Jarrod, 2026-12-03: "tapping the arrows is what changes things").
inline constexpr const char* kArrowLName = "corsor01L_c_1";
inline constexpr const char* kArrowRName = "corsor01R_c_1";
constexpr uint32_t kArrowKind = 5;
constexpr float kArrowPad = 6;  // the glyph is small: a click counts this far outside its drawn box (as the LB / RB glyphs')
// S114 ARROWROW: a row band with no limit on that side (the list's first row upward, its last row downward).
constexpr float kOpenBand = 1e9f;
// The point is on an arrow's drawn box (with the pad) AND on the arrow's own row: its band [band_y0, band_y1) (UiListHit: halfway to
// the neighbour rows). The drawn box can reach past its row (run 006, MATCH RULES: row 1's right arrow took a click at row 0's
// height, y 234, and stepped row 1); a click there is the other row's. A box with no width or height is no arrow.
inline bool OnArrow(float x0, float y0, float x1, float y1, float band_y0, float band_y1, float ux, float uy) {
  return x1 > x0 && y1 > y0 && uy >= band_y0 && uy < band_y1 && ux >= x0 - kArrowPad && ux < x1 + kArrowPad &&
         uy >= y0 - kArrowPad && uy < y1 + kArrowPad;
}
// The band row i of `count` hands OnArrow (UiListHit): the row's own [row_y0, row_y1), open above the first row and below the
// last, so their arrows keep their whole padded box.
struct ArrowBandY {
  float y0, y1;
};
inline ArrowBandY ArrowBand(int i, int count, float row_y0, float row_y1) {
  return {i > 0 ? row_y0 : -kOpenBand, i + 1 < count ? row_y1 : kOpenBand};
}
// The fill's fraction: its width over the track's.
inline float FillFraction(float track_w, float fill_w) {
  return track_w > 0 ? std::clamp(fill_w / track_w, 0.0f, 1.0f) : 0.0f;
}

// The bar's goal, UI thread -> game thread, as ONE word: the list, the row, the fraction (16 bits), live.
struct Goal {
  uint32_t list = 0;
  int item = -1;
  float fraction = 0;
  bool live = false;
};
inline uint64_t Pack(const Goal& g) {
  if (!g.live || !g.list || g.item < 0 || g.item > 255) return 0;
  const uint32_t q = uint32_t(std::lround(std::clamp(g.fraction, 0.0f, 1.0f) * 65535.0f));
  return (uint64_t(g.list) << 32) | (uint64_t(uint32_t(g.item)) << 24) | (uint64_t(q) << 8) | 1u;
}
inline Goal Unpack(uint64_t w) {
  if (!(w & 1)) return {};
  return {uint32_t(w >> 32), int((w >> 24) & 0xFF), float((w >> 8) & 0xFFFF) / 65535.0f, true};
}

enum class Act { None, Left, Right, Done };

// The seek's state (game thread): the row it serves (list, item), the goal, the fill when the last press went (-1 = none
// outstanding), the step learned from the last press that moved the fill.
struct Seek {
  float goal = -1, at_press = -1, step = 0;  // goal: the fraction this seek walks toward (game thread; the armed goal is Pack()'s word)
  int presses = 0, waits = 0, reversals = 0, last_dir = 0;
  uint32_t list = 0;
  int item = -1;
};

// Before each step: a goal on another row starts a new seek (its step unknown); on the same row the seek and its learned step
// go on (a drag sends a new goal at every move, mostly after the last one was reached).
inline void Follow(Seek& s, uint32_t list, int item) {
  if (s.list != list || s.item != item) s = {}, s.list = list, s.item = item;
}
// The seek ended (reached, dropped, or the row lost the cursor): a press still outstanding is no longer waited for, so a later
// goal does not take a move the player made meanwhile for the step.
inline void End(Seek& s) { s.at_press = -1, s.waits = 0; }

// One decision at one fill of the list's mixin, from the fill's fraction now. `may_press` false (the gap between presses):
// no press this fill, no state change toward one.
inline Act Next(Seek& s, float target, float now, bool may_press) {
  if (target != s.goal) s.goal = target, s.presses = 0, s.reversals = 0;  // a new goal (a drag): its own budget
  if (s.at_press >= 0) {  // a press went: wait for the fill to move
    if (std::fabs(now - s.at_press) < 1e-4f) {
      if (++s.waits > kWaitFills) {
        s.at_press = -1, s.waits = 0;
        return Act::Done;
      }
      return Act::None;
    }
    s.step = std::fabs(now - s.at_press);  // every move: a step kept from another range is learned again
    s.at_press = -1, s.waits = 0;
  }
  const float diff = target - now;
  const float tolerance = s.step > 0 ? s.step / 2 : kFirstTolerance;
  if (std::fabs(diff) <= tolerance || s.presses >= kMaxPresses) return Act::Done;
  if (!may_press) return Act::None;
  const int dir = diff > 0 ? 1 : -1;
  if (s.last_dir && dir != s.last_dir && ++s.reversals > kMaxReversals) return Act::Done;
  s.last_dir = dir, s.at_press = now, ++s.presses;
  return dir > 0 ? Act::Right : Act::Left;
}

}  // namespace wwe2k14::mouse_ui_gauge
