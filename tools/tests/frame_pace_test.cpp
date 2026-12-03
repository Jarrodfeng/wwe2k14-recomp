// S114 VIEWEROPT: the windowed viewer's draw / sleep rule (src\assets\view\frame_pace.h). Each case is a planted twin: two inputs that differ
// in one source, and the answer must flip with it. 0 game runs.
//   pwsh -NoProfile -File tools\tests\frame_pace_test.ps1
#include <chrono>
#include <cmath>
#include <cstdio>

#include "assets/view/frame_pace.h"

using namespace view;

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const char* what) {
  if (ok) ++g_pass;
  else ++g_fail, std::printf("FAIL %s\n", what);
}

int main() {
  // ---- the sources: each one alone draws; none (after the settle) sleeps
  {
    FramePace p;  // never poked: not settling
    const double now = 10000;
    const PaceSources none;
    Check(!p.ShouldDraw(none, -1, now), "idle: no draw");
    Check(p.WaitMs(none, -1, now) == FramePace::kIdleWaitMs, "idle: the long sleep");
    struct Twin { bool PaceSources::*f; const char* name; };
    const Twin twins[] = {{&PaceSources::job, "render job"},        {&PaceSources::path, "path preview"},
                          {&PaceSources::entrance, "entrance"},     {&PaceSources::motion, "motion"},
                          {&PaceSources::free_cam, "free camera"},  {&PaceSources::fling, "finger-scroll fling"},
                          {&PaceSources::tron_frame, "new tron picture"}, {&PaceSources::ui_needs, "ImGui owes a frame"},
                          {&PaceSources::hover, "hover answer owed"},     {&PaceSources::highlight, "highlight changed"}};
    for (const Twin& t : twins) {
      PaceSources s;
      s.*t.f = true;
      FramePace q, z;  // (fresh ones: ShouldDraw remembers the pass before)
      char b[96];
      std::snprintf(b, sizeof b, "%s draws (its twin without it does not)", t.name);
      Check(q.ShouldDraw(s, -1, now) && !z.ShouldDraw(none, -1, now), b);
      // review: the pass a source stops moved the picture too (Tick's last entrance step and the timeline's LOOP restart in Ui::Draw, a
      // render's end, the path preview's end): it draws; the pass after it sleeps
      if (!FramePace::Moving(s)) {  // (a report, not a mover: its own pass draws, the next pass without it sleeps)
        std::snprintf(b, sizeof b, "%s: drawn while reported, the next pass without it sleeps", t.name);
        Check(!q.ShouldDraw(none, -1, now), b);
        continue;
      }
      std::snprintf(b, sizeof b, "%s stopped: that pass draws, the next sleeps", t.name);
      Check(q.ShouldDraw(none, -1, now) && !q.ShouldDraw(none, -1, now), b);
    }
    // a playing tron video without a new picture: no draw, but the decoder is asked soon
    PaceSources v;
    v.tron_playing = true;
    Check(!p.ShouldDraw(v, -1, now), "tron playing, no new picture: no draw");
    Check(p.WaitMs(v, -1, now) == FramePace::kVideoWaitMs, "tron playing: the video poll");
    PaceSources pad;
    pad.pad_poll = true;
    Check(!p.ShouldDraw(pad, -1, now) && p.WaitMs(pad, -1, now) == FramePace::kPadWaitMs, "free camera on, still: the pad poll, no draw");
  }
  // ---- review: after an event / command, its own pass and the one after it (ImGui lays out from the last frame), then only what ImGui
  // or the renderer still owes: no time window
  {
    FramePace p, q;
    const PaceSources none;
    p.Poke();
    Check(p.ShouldDraw(none, -1, 1000) && p.ShouldDraw(none, -1, 1001), "an event: its pass and the next draw");
    Check(!p.ShouldDraw(none, -1, 1002), "an event: the third pass sleeps (no 500 ms window)");
    Check(!q.ShouldDraw(none, -1, 1000), "its twin with no event: no draw");
    p.Poke();
    PaceSources ui;
    ui.ui_needs = true;  // ImGui still holds input (the release of a tap) after the two passes
    Check(p.ShouldDraw(none, -1, 2000) && p.ShouldDraw(none, -1, 2001) && p.ShouldDraw(ui, -1, 2002) && !p.ShouldDraw(none, -1, 2003),
          "an event, then ImGui's own need: drawn while it holds, not after");
    p.Poke(), p.Poke();  // a second event in the same pass does not stretch it
    Check(p.ShouldDraw(none, -1, 3000) && p.ShouldDraw(none, -1, 3001) && !p.ShouldDraw(none, -1, 3002), "two events in one pass: still two passes");
    FramePace d;
    Check(d.ShouldDraw(none, 0, 4000) && d.ShouldDraw(none, -1, 4001) && !d.ShouldDraw(none, -1, 4002),
          "the UI says a frame is due now: that pass and the next");
  }
  // ---- review: the last DrawFrame showed nothing (no swap chain yet, one rebuilt, a lost device): draw again at the retry pace, never spin
  {
    FramePace p;
    const PaceSources none;
    PaceSources un;
    un.unshown = true;
    Check(!p.ShouldDraw(un, -1, 5000) && p.WaitMs(un, -1, 5000) == FramePace::kRetryMs, "unshown: wait the retry time");
    Check(p.ShouldDraw(un, -1, 5000 + FramePace::kRetryMs), "unshown: drawn again after it");
    Check(!p.ShouldDraw(un, -1, 5000 + FramePace::kRetryMs + 1), "still unshown: the next retry waits again (no spin)");
    PaceSources busy_un = un;
    busy_un.entrance = true;
    FramePace b;
    Check(!b.ShouldDraw(busy_un, -1, 6000), "unshown while an entrance plays: the retry pace too (no spin)");
    FramePace s;
    Check(!s.ShouldDraw(none, -1, 6000), "its twin, shown and idle: no draw");
  }
  // ---- the UI's due frame (the ASSETS slideshow)
  {
    FramePace p;
    const PaceSources none;
    FramePace now_p;  // (due now also draws the pass after it: its own pace)
    Check(now_p.ShouldDraw(none, 0, 5000), "due now: draws");
    Check(!p.ShouldDraw(none, 100, 5000), "due later: sleeps");
    Check(p.WaitMs(none, 100, 5000) == 100, "due in 100 ms: sleeps 100 ms");
    Check(p.WaitMs(none, 0.3, 5000) == 1, "due in 0.3 ms: sleeps 1 ms");
    Check(p.WaitMs(none, 900, 5000) == FramePace::kIdleWaitMs, "due beyond the idle wait: the idle wait");
  }
  // ---- the free camera's motion (FreeMoving), twins on one field each
  {
    Camera c;
    c.free = true, c.fov = 40;
    FreeCamCtl f;
    f.fov_target = 40;
    Check(!FreeMoving(c, f), "free camera settled: still");
    FreeCamCtl k = f;
    k.keys.fwd = true;
    Check(FreeMoving(c, k), "W held: moves");
    FreeCamCtl s = f;
    s.pad_look_x = 0.3f;
    Check(FreeMoving(c, s), "right stick: moves");
    FreeCamCtl v1 = f, v2 = f;
    v1.vel[2] = 0.04f, v2.vel[2] = 0.06f;
    Check(!FreeMoving(c, v1) && FreeMoving(c, v2), "eased speed: 0.04 still, 0.06 moves");
    FreeCamCtl z = f;
    z.fov_target = 40.001f;
    Check(FreeMoving(c, z), "zoom easing: moves");
    FreeCamCtl l = f;
    l.look_yaw = 0.01f;
    Check(FreeMoving(c, l), "look easing: moves");
    Camera orbit = c;
    orbit.free = false;
    Check(!FreeMoving(orbit, k), "orbit camera: the free keys do not count");
    Camera game = c;
    game.use_vp = true;
    Check(!FreeMoving(game, k), "a game view-projection shown: the free keys do not count");
  }
  // ---- review: the free camera's clock after a sleep (Viewer::AfterSleep -> RestartFreeClock). The loop ticks the free camera on every
  // pass, the idle ones too, a few microseconds after each wake; the first move after idle must still take a whole 1/60 s step.
  {
    using clk = std::chrono::steady_clock;
    Camera c;
    c.free = true, c.fov = 40;
    FreeCamCtl f;
    f.fov_target = 40, f.smoothing = 0;  // (raw: the speed is reached at once, so a step is speed * FreeTick's dt)
    clk::time_point t = clk::time_point{} + std::chrono::hours(1), last = t;
    for (int i = 0; i < 200; ++i) {  // 10 s of idle passes: tick, sleep the pad poll, restart the clock
      t += std::chrono::microseconds(20);
      FreeTick(c, f, std::chrono::duration<float>(t - last).count());
      last = t;
      t += std::chrono::milliseconds(FramePace::kPadWaitMs);
      RestartFreeClock(last, t);
    }
    t += std::chrono::microseconds(20);
    f.keys.fwd = true;
    const float p0[3] = {c.fpos[0], c.fpos[1], c.fpos[2]};
    FreeTick(c, f, std::chrono::duration<float>(t - last).count());
    const float step = std::sqrt((c.fpos[0] - p0[0]) * (c.fpos[0] - p0[0]) + (c.fpos[1] - p0[1]) * (c.fpos[1] - p0[1]) + (c.fpos[2] - p0[2]) * (c.fpos[2] - p0[2]));
    const float want = f.speed / 60.0f;
    Check(std::fabs(step - want) < want * 0.01f, "free camera: the first move after idle passes is a whole 1/60 s step");
    if (std::fabs(step - want) >= want * 0.01f) std::printf("  (step %.4f, want %.4f)\n", step, want);
  }
  std::printf("frame_pace_test: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
