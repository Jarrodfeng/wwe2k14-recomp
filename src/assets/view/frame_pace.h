// S114 VIEWEROPT: when the windowed Arena Viewer / Superstar Importer draws a frame (viewer_main.cpp main loop). The renderers present with
// vsync (renderer_d3d11.cpp Present(1, 0), renderer_vk.cpp VK_PRESENT_MODE_FIFO_KHR), so a loop that draws every pass draws a still
// picture at the display's full rate (120 Hz on the phone once ViewerActivity asks for it: HighRefresh.ask). The rule is the phone
// launcher's (mobile_main.cpp main loop: App::Busy, else SDL_WaitEventTimeout):
//   draw while a source changes the picture every frame (PaceSources: a render job, the camera path preview, a playing entrance or motion,
//   the free camera still moving, a finger-scroll fling) and on the pass a moving one stops;
//   draw while something reports a change or a debt: a new tron video picture, Dear ImGui still owing a frame (Ui::NeedsFrame: input in
//   its queue, a window appearing hidden while it measures, a scroll target), the renderer owing the hover answer or the highlight changed;
//   after a window event, a pipe command or a UI change (Ui::FrameDueMs 0): that pass and the one after it (kChangePasses: ImGui lays a
//   frame out from the last frame's sizes, so an auto-resized window, a table's columns or a SetScroll show one frame later);
//   when the last frame showed nothing (no swap chain yet, one just rebuilt, a lost device): again after kRetryMs, never spinning;
//   otherwise sleep in Platform::WaitEvents until an event, a pipe command (Mailbox::SetWake), the due frame or the poll time
//   (a playing tron video's decoder: kVideoWaitMs; the free camera's pad: kPadWaitMs; else kIdleWaitMs, which also paces the importer's
//   and the MODS panel's once-a-second looks at the disk and a mods decode's end).
// Review (S114): the first version drew for 500 ms after any event (a guard standing in for ImGui's and the renderer's own debts).
// Pure (no SDL / Win32 / ImGui): tools\tests\frame_pace_test.cpp.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>

#include "freecam.h"

namespace view {

// The free camera still moves: a held key / pad input not yet consumed, or its eased look, move, roll or zoom not settled. FreeTick's
// easing (FreeEase) approaches its target without reaching it; below these sizes a step is invisible.
inline bool FreeMoving(const Camera& c, const FreeCamCtl& f) {
  if (!c.free || c.use_vp) return false;  // (FreeTickFrame: no free-camera input while a game view-projection is shown)
  const FreeKeys& k = f.keys;
  if (k.fwd || k.back || k.left || k.right || k.up || k.down || k.roll_left || k.roll_right) return true;
  if (f.pad_move_x != 0 || f.pad_move_y != 0 || f.pad_look_x != 0 || f.pad_look_y != 0 || f.pad_up != 0 || f.pad_zoom != 0) return true;
  if (f.mouse_dx != 0 || f.mouse_dy != 0 || f.wheel != 0) return true;
  if (std::fabs(f.look_yaw) > 1e-3f || std::fabs(f.look_pitch) > 1e-3f) return true;  // degrees still to turn
  if (std::fabs(f.roll_rate) > 1e-2f) return true;                                     // degrees per second
  if (std::fabs(f.fov_target - c.fov) > 1e-4f) return true;                            // (FreeTick's own zoom test)
  for (float v : f.vel)
    if (std::fabs(v) > 0.05f) return true;  // world units per second
  return false;
}

// After the loop slept (Viewer::AfterSleep): the free camera's clock (Viewer::FreeTickFrame's fc_last) is set a second back, so FreeTick's
// next dt is a gap and FreeTick restarts its frame-time average at 1/60 s (its own rule for a gap over 0.1 s). Set to `now`, every idle pass
// would feed FreeTick the few microseconds between a wake and its tick, the average would sink toward 0 and the first move after idle would
// crawl (review: 0.006 units for a 5-unit step after 10 s idle; tools\tests\frame_pace_test.cpp).
inline void RestartFreeClock(std::chrono::steady_clock::time_point& last, std::chrono::steady_clock::time_point now) {
  last = now - std::chrono::seconds(1);
}

// What the viewer reports each pass (Viewer::Pace).
struct PaceSources {
  bool job = false;           // an offline render runs (RenderJob::Active)
  bool path = false;          // the camera path preview plays
  bool entrance = false;      // an entrance plays
  bool motion = false;        // a motion plays on the shown model or an actor
  bool free_cam = false;      // FreeMoving
  bool fling = false;         // a finger-scroll fling runs (kinetic::WindowScroll::Moving, Ui::Flinging)
  bool tron_frame = false;    // a new tron video picture went on the stage this pass (TronVideo::TakeFresh)
  bool ui_needs = false;      // Dear ImGui still owes a frame (Ui::NeedsFrame)
  bool hover = false;         // the renderer owes the hover answer: asked, or its 1x1 readback not back yet (Renderer::HoverPending)
  bool highlight = false;     // the hover / selection highlight changed since the last ask (Renderer::TakeHighlightChange)
  bool unshown = false;       // the last DrawFrame put no picture on the screen (Renderer::Shown false)
  bool tron_playing = false;  // a tron video plays: its decoder is asked often, a frame is drawn only for its new pictures
  bool pad_poll = false;      // the free camera is on: the pad is read by polling (XInput; SDL reads HIDAPI pads only inside a pump)
};

class FramePace {
 public:
  static constexpr int kChangePasses = 2;  // an event / command / UI change: its own pass and the next (ImGui's one-frame layout lag)
  static constexpr int kIdleWaitMs = 250;
  static constexpr int kPadWaitMs = 50;
  static constexpr int kVideoWaitMs = 8;
  static constexpr int kRetryMs = 16;  // the last frame showed nothing: about a refresh before the next try

  // A window event or a command (Viewer::UiFirst, the main loop's Mailbox pump): this pass and the next draw.
  void Poke() { after_ = kChangePasses; }
  // The sources that step the picture on every pass by themselves (the pass one stops draws too: ShouldDraw).
  static bool Moving(const PaceSources& s) { return s.job || s.path || s.entrance || s.motion || s.free_cam || s.fling; }
  // Moving, or a report that wants this pass drawn (one-shot: a tron picture, a highlight; held: ImGui's or the hover answer's debt).
  static bool Busy(const PaceSources& s) { return Moving(s) || s.tron_frame || s.ui_needs || s.hover || s.highlight; }
  // due_ms: Ui::FrameDueMs (< 0 none, 0 now, > 0 later). Once per pass: the pass a Moving source stops draws too (it moved the picture:
  // Tick's last entrance step, the path preview's end, a render's end; and Ui::Draw must see it: the timeline's LOOP restarts on that
  // change). An unshown last frame gates every draw to the retry pace.
  bool ShouldDraw(const PaceSources& s, double due_ms, double now_ms) {
    const bool stopped = was_moving_;
    was_moving_ = Moving(s);
    if (due_ms == 0) after_ = std::max(after_, kChangePasses);
    bool draw = Busy(s) || stopped || after_ > 0 || s.unshown;
    if (!s.unshown) retry_at_ = -1;
    else if (draw) {
      if (retry_at_ < 0) retry_at_ = now_ms + kRetryMs;
      draw = now_ms >= retry_at_;
    }
    if (draw) retry_at_ = -1, after_ = std::max(0, after_ - 1);
    return draw;
  }
  // The sleep of a pass that does not draw (at least 1 ms).
  int WaitMs(const PaceSources& s, double due_ms, double now_ms) const {
    double w = s.tron_playing ? kVideoWaitMs : s.pad_poll ? kPadWaitMs : kIdleWaitMs;
    if (due_ms > 0) w = std::min(w, due_ms);
    if (retry_at_ >= 0) w = std::min(w, retry_at_ - now_ms);
    return std::max(1, int(std::ceil(w)));
  }

 private:
  int after_ = 0;            // passes still to draw after an event / command / UI change
  bool was_moving_ = false;  // the last ShouldDraw's Moving
  double retry_at_ = -1;     // the unshown frame's next try (-1 none)
};

}  // namespace view
