// S112 SCROLLFEEL review: host test of the Dear ImGui glue (src\kinetic_scroll_imgui.h kinetic::FingerScroll) on a real ImGui context,
// fed touch events the way the SDL3 backend feeds them (AddMouseSourceEvent TouchScreen, then the position / button). No window, no GPU.
//   pwsh -NoProfile -File tools\tests\kinetic_scroll_test.ps1   (builds and runs this after the maths unit)
// Two windows call FingerScroll with one WindowScroll after their widgets, as the importer's columns and the viewer's panels do.
// Cases: a flick flings on after the lift; a drag that starts on a selectable scrolls (hover allowed while an item is active) and does
// not press it (ClearActiveID: the ATTIRES panel's cell would re-import its pac); a touch that catches a fling is not a tap and stops it;
// a tap after the fling has ended is a tap; a fling whose window stops being drawn ends (Moving() false: the launcher's Busy) and
// leaves the other window free to take its own drag.
#include <cmath>
#include <cstdio>
#include <string>

#include "imgui.h"
#include "kinetic_scroll_imgui.h"

namespace {

int g_fail = 0, g_pass = 0;
void Expect(bool ok, const char* what) {
  if (ok) ++g_pass;
  else ++g_fail, std::printf("FAIL: %s\n", what);
}

constexpr float kDt = 1.0f / 120;
constexpr int kItems = 200;

struct Rig {
  kinetic::WindowScroll ws;
  bool draw_a = true, draw_b = true;
  bool scroll_first = false;  // FingerScroll before the widgets, the phone launcher's order (its page child)
  float scroll_a = 0, scroll_b = 0;
  int pressed_a = -1, pressed_b = -1;
  Rig() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(800, 600);
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;  // (ImGui 1.92: the atlas grows on demand; nothing uploads it here)
  }
  ~Rig() { ImGui::DestroyContext(); }
  void List(const char* name, float x, float& scroll, int& pressed) {
    ImGui::SetNextWindowPos(ImVec2(x, 0));
    ImGui::SetNextWindowSize(ImVec2(200, 400));
    ImGui::Begin(name, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    if (scroll_first) kinetic::FingerScroll(ws, 1.0f, true);
    for (int i = 0; i < kItems; ++i) {
      ImGui::PushID(i);
      if (ImGui::Selectable("item", false, 0, ImVec2(0, 30))) pressed = i;
      ImGui::PopID();
    }
    if (!scroll_first) kinetic::FingerScroll(ws, 1.0f, true);  // after the widgets, as ui_importer.cpp / ui.cpp call it
    scroll = ImGui::GetScrollY();
    ImGui::End();
  }
  void Frame(int n = 1) {
    for (int i = 0; i < n; ++i) {
      ImGui::GetIO().DeltaTime = kDt;
      ImGui::NewFrame();
      if (draw_a) List("A", 0, scroll_a, pressed_a);
      if (draw_b) List("B", 400, scroll_b, pressed_b);
      ImGui::Render();
    }
  }
  static void Src() { ImGui::GetIO().AddMouseSourceEvent(ImGuiMouseSource_TouchScreen); }
  void Down(float x, float y) {
    Src(), ImGui::GetIO().AddMousePosEvent(x, y);
    Src(), ImGui::GetIO().AddMouseButtonEvent(0, true);
    Frame(2);  // (ImGui trickles a touch: the position one frame, the button the next)
  }
  void MoveTo(float x, float y) { Src(), ImGui::GetIO().AddMousePosEvent(x, y), Frame(); }
  void Up() { Src(), ImGui::GetIO().AddMouseButtonEvent(0, false), Frame(); }
  // A flick: down at (x, y0), up by `step` px a frame for `frames` frames, then lift.
  void Flick(float x, float y0, float step, int frames) {
    Down(x, y0);
    for (int i = 1; i <= frames; ++i) MoveTo(x, y0 - step * float(i));
    Up();
  }
};

}  // namespace

int main() {
  {  // A flick flings on after the lift (the report).
    Rig r;
    r.Flick(100, 350, 25, 8);  // 3000 px/s upward
    const float at_lift = r.scroll_a;
    r.Frame(10);
    Expect(at_lift > 100, "the drag scrolled the list it started in");
    Expect(r.scroll_a > at_lift + 50 && r.ws.Moving(), "the list moves on after the finger lifts");
    Expect(r.scroll_b == 0, "the other window did not move");
  }
  {  // ATTUI: a drag that starts on a selectable scrolls (hover allowed while it is active) and does not press it.
    Rig r;
    r.Down(100, 300);
    for (int i = 1; i <= 30; ++i) r.MoveTo(100, 300 - 2.0f * float(i));  // a slow drag: 240 px/s, no fling
    r.Up();
    r.Frame(3);
    Expect(r.scroll_a > 40, "a drag begun on a selectable scrolls its window");
    Expect(r.pressed_a < 0, "the selectable the drag began on is not pressed");
  }
  {  // A touch that catches a fling is not a tap, and stops it; a tap after the fling has ended is a tap.
    Rig r;
    r.Flick(100, 350, 25, 8);
    r.Frame(6);
    Expect(r.ws.Moving(), "(the fling runs)");
    r.Down(100, 200);
    const float caught_at = r.scroll_a;
    r.Up();
    r.Frame(10);
    Expect(r.pressed_a < 0, "the touch that caught the fling is not a tap");
    Expect(!r.ws.Moving() && std::fabs(r.scroll_a - caught_at) < 1, "the catching touch stopped the fling where it was");
    r.Down(100, 200);
    r.Up();
    r.Frame(2);
    Expect(r.pressed_a >= 0, "a tap once the fling has stopped is a tap");
  }
  {
    Rig q;  // the same after a fling that ran out by itself
    q.Flick(100, 350, 4, 8);
    q.Frame(600);
    Expect(!q.ws.Moving(), "(a fling runs out)");
    q.Down(100, 200);
    q.Up();
    q.Frame(2);
    Expect(q.pressed_a >= 0, "a tap after a fling ran out is a tap");
  }
  {  // The launcher's order (FingerScroll before the widgets): a drag does not press, a catching touch is not a tap, a later tap is.
    Rig r;
    r.scroll_first = true;
    r.Down(100, 300);
    for (int i = 1; i <= 30; ++i) r.MoveTo(100, 300 - 2.0f * float(i));
    r.Up();
    r.Frame(3);
    Expect(r.scroll_a > 40 && r.pressed_a < 0, "launcher order: a drag scrolls and presses nothing");
    r.Flick(100, 350, 25, 8);
    r.Frame(6);
    Expect(r.ws.Moving(), "(launcher order: the fling runs)");
    r.Down(100, 200);
    r.Up();
    r.Frame(4);
    Expect(r.pressed_a < 0 && !r.ws.Moving(), "launcher order: the touch that caught the fling is not a tap");
    r.Down(100, 200);
    r.Up();
    r.Frame(2);
    Expect(r.pressed_a >= 0, "launcher order: a tap once the fling has stopped is a tap");
  }
  {  // A fling whose window stops being drawn ends; the other window can then take its own drag.
    Rig r;
    r.Flick(100, 350, 25, 8);
    r.Frame(2);
    Expect(r.ws.Moving(), "(the fling runs)");
    r.draw_a = false;  // the window closes mid-fling (a combo popup, the launcher's page left for HOME)
    r.Frame(2);
    Expect(!r.ws.Moving(), "a fling whose window is no longer drawn stops (the launcher sleeps again)");
    r.Down(500, 350);
    for (int i = 1; i <= 10; ++i) r.MoveTo(500, 350 - 10.0f * float(i));
    r.Up();
    Expect(r.scroll_b > 50, "the other window takes a drag after the flung window closed");
  }
  std::printf("kinetic_scroll_imgui_test: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
