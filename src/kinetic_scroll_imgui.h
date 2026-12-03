// S112 SCROLLFEEL: the finger scroll for Dear ImGui windows, with the fling of src\kinetic_scroll.h. One rule for the phone launcher's page
// (src\launcher_mobile\mobile_main.cpp TouchScroll), the Arena Viewer's panels (src\assets\view\ui.cpp TouchScroll) and the Superstar
// Importer's columns (src\assets\view\ui_importer.cpp TouchScroll); before, each held its own copy of the drag and the list stopped dead
// when the finger lifted.
//   - A mostly vertical drag (past 10 dp, 1.2 x more up / down than sideways) inside the window scrolls it and cancels the press it began on;
//     several windows may call this in one frame: the drag and its fling belong to the window they started in (by id).
//   - The finger lifting throws the list (Android's fling); the window keeps scrolling while its fling runs.
//   - A new touch stops the fling; that touch, if it landed in the flung window, is not a tap (Android's rule).
//   - The drag and the fling live only while their window is drawn: a window that misses a frame (a combo popup closed by a touch
//     outside it, the launcher's page left for HOME by Back) ends them, so Moving() lets the caller sleep and the other windows may drag.
// The caller must draw the next frame while Moving() (the phone launcher sleeps between inputs: App::Busy asks it).
// Needs imgui.h and imgui_internal.h (GetCurrentWindow, ClearActiveID), which every caller includes already.
#pragma once

#include <cmath>

#include "imgui.h"
#include "imgui_internal.h"
#include "kinetic_scroll.h"

namespace kinetic {

struct WindowScroll {
  Scroller s;
  ImGuiID owner = 0;      // the window the drag / fling belongs to (0 = none)
  bool dragging = false;  // the finger is scrolling `owner`
  bool caught = false;    // this touch stopped `owner`'s fling inside it: it is not a tap
  int seen = -1;          // the last frame `owner` ran FingerScroll (ImGui::GetFrameCount)
  // Between frames (the launcher's Busy) or inside one: a fling runs, and its window was drawn in the last frame.
  bool Moving() const { return s.Moving() && seen >= ImGui::GetFrameCount() - 1; }
  void Stop() { s.Stop(), dragging = false, caught = false, owner = 0; }
};

// Once a frame, inside each window that scrolls by finger (after its Begin / BeginChild). dp = scroll units per dp. touch_only: only a
// touch screen drags (a mouse keeps its wheel). may_start: false while a slider is held. Returns true while presses in this window
// must not count as taps (a drag scrolls it, or the touch caught its fling), the frame the finger lifts included.
inline bool FingerScroll(WindowScroll& w, float dp, bool touch_only, bool may_start = true) {
  ImGuiIO& io = ImGui::GetIO();
  const ImGuiID me = ImGui::GetCurrentWindow()->ID;
  const double now = ImGui::GetTime();
  const ImGuiHoveredFlags hover = ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem;
  w.s.SetDp(dp);
  const int frame = ImGui::GetFrameCount();
  if (w.owner && w.seen < frame - 1) w.Stop();  // the owner window was not drawn last frame: its drag / fling ended with it
  if (w.owner == me) w.seen = frame;
  if (w.owner == me && w.s.Moving() && ImGui::IsMouseClicked(0)) {  // a new touch stops the fling
    w.s.Stop();
    w.caught = ImGui::IsWindowHovered(hover);
    if (!w.caught) w.owner = 0;  // a touch elsewhere: that window may take its own drag
  }
  const bool down = ImGui::IsMouseDown(0) && (!touch_only || io.MouseSource == ImGuiMouseSource_TouchScreen);
  if (!down) {
    if (w.owner != me) return false;
    // The lift frame still cancels a drag's or a caught touch's press: a caller that runs this BEFORE its widgets (the phone launcher's
    // page) sees a quick catch's widget go active after the catch on the touch's first frame; clearing it here, before the widget reads
    // the release, keeps that touch from tapping (a checkbox, a slider's grab, a row).
    const bool ended = w.dragging || w.caught;
    if (ended) ImGui::ClearActiveID();
    if (w.dragging) w.s.Release(now, ImGui::GetScrollY()), w.dragging = false;
    w.caught = false;
    if (w.s.Moving()) ImGui::SetScrollY(w.s.Step(io.DeltaTime, ImGui::GetScrollMaxY()));
    else w.owner = 0;
    return ended;
  }
  if (!w.dragging && (w.owner == 0 || w.owner == me) && may_start && ImGui::IsWindowHovered(hover)) {
    const ImVec2 d = ImGui::GetMouseDragDelta(0, 0);
    if (std::fabs(d.y) > 10 * dp && std::fabs(d.y) > std::fabs(d.x) * 1.2f) {
      w.s.Down();
      w.dragging = true, w.owner = me, w.seen = frame;
    }
  }
  if (w.owner != me) return false;
  if (w.dragging) {
    w.s.Drag(now, io.MousePos.y);
    ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
    ImGui::ClearActiveID();
    return true;
  }
  if (w.caught) {
    ImGui::ClearActiveID();
    return true;
  }
  return false;
}

}  // namespace kinetic
