// S112 FOLDERPOP review: host test of the phone launcher's modal layer (src\launcher_mobile\modal_scrim_imgui.h modal_scrim::Draw) on a
// real Dear ImGui context, in the launcher's own order: the full-screen root window (ImGuiWindowFlags_NoBringToFrontOnFocus, opaque, HOME's
// rows and PLAY in it), then the scrim, then the card (SetNextWindowFocus when the scrim holds the focus, BringWindowToDisplayFront after
// its Begin), as App::Frame and App::DrawCard draw them. Touch events as the SDL3 backend feeds them. No window, no GPU. 0 game runs.
//   pwsh -NoProfile -File tools\tests\folder_card_test.ps1   (builds and runs this after the folder card's rules)
// The planted twin is the scrim as it first landed (no lift): ImGui puts a NoBringToFrontOnFocus window it creates at the BOTTOM of the
// display order (CreateNewWindow: push_front), so it sat under the root and HOME took the taps; it must fail at least one case.
#include <cstdio>

#include "imgui.h"
#include "imgui_internal.h"
#include "launcher_mobile/modal_scrim_imgui.h"

namespace {

int g_fail = 0, g_pass = 0;
bool g_print = true;
void Expect(bool ok, const char* what) {
  if (ok) ++g_pass;
  else ++g_fail;
  if (g_print) std::printf("  %s %s\n", ok ? "PASS" : "FAIL", what);
}

// The twin: modal_scrim::Draw without its lift (the landed FolderScrim).
bool TwinNoLift(const char* name, ImVec2 size, float alpha) {
  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, alpha));
  ImGui::Begin(name, nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
  const bool focused = ImGui::IsWindowFocused();
  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
  return focused;
}

constexpr float kDt = 1.0f / 60;
const ImVec2 kSize(800, 600);
const ImVec2 kHomeButton(20, 20), kHomeButtonSize(160, 60);  // HOME's PLAY / a section row: beside the card
const ImVec2 kCardCentre(400, 300);

struct Rig {
  bool (*scrim)(const char*, ImVec2, float);
  bool card_up = true;
  int home_presses = 0, card_presses = 0;
  explicit Rig(bool (*s)(const char*, ImVec2, float)) : scrim(s) {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = kSize;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;  // (as the launcher's main)
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;  // (ImGui 1.92: the atlas grows on demand; nothing uploads it here)
  }
  ~Rig() { ImGui::DestroyContext(); }
  void Frame(int n = 1) {
    for (int i = 0; i < n; ++i) {
      ImGui::GetIO().DeltaTime = kDt;
      ImGui::NewFrame();
      // App::Frame's root: HOME.
      ImGui::SetNextWindowPos(ImVec2(0, 0));
      ImGui::SetNextWindowSize(kSize);
      ImGui::Begin("##root", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse);
      ImGui::SetCursorScreenPos(kHomeButton);
      if (ImGui::Button("PLAY", kHomeButtonSize)) ++home_presses;
      ImGui::End();
      // App::DrawCard's folder card.
      if (card_up) {
        const bool take_focus = scrim("##folderscrim", kSize, 0.62f);
        ImGui::SetNextWindowPos(kCardCentre, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(300, 0));
        if (take_focus) ImGui::SetNextWindowFocus();
        ImGui::Begin("##card", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
        if (ImGui::Button("NOT NOW", ImVec2(260, 60))) ++card_presses;
        ImGui::End();
      }
      ImGui::Render();
    }
  }
  static void Src() { ImGui::GetIO().AddMouseSourceEvent(ImGuiMouseSource_TouchScreen); }
  void Tap(ImVec2 p) {
    Src(), ImGui::GetIO().AddMousePosEvent(p.x, p.y);
    Src(), ImGui::GetIO().AddMouseButtonEvent(0, true);
    Frame(2);  // (ImGui trickles a touch: the position one frame, the button the next)
    Src(), ImGui::GetIO().AddMouseButtonEvent(0, false);
    Frame(3);
  }
  static int Order(const char* name) {
    ImGuiWindow* w = ImGui::FindWindowByName(name);
    return w ? ImGui::FindWindowDisplayIndex(w) : -1;
  }
  static bool NavOn(const char* name) {
    ImGuiWindow* w = ImGui::FindWindowByName(name);
    return w && GImGui->NavWindow == w;
  }
};

int Cases(bool (*scrim)(const char*, ImVec2, float)) {
  const int fail0 = g_fail;
  {  // 1. the order: HOME (root) at the bottom, the dimmed layer over it, the card on top
    Rig r(scrim);
    r.Frame(3);
    Expect(Rig::Order("##root") < Rig::Order("##folderscrim") && Rig::Order("##folderscrim") < Rig::Order("##card"),
           "display order: HOME, then the dimmed layer, then the card");
  }
  {  // 2. a tap on HOME's PLAY beside the card does not press it
    Rig r(scrim);
    r.Frame(3);
    r.Tap(ImVec2(kHomeButton.x + 40, kHomeButton.y + 30));
    Expect(r.home_presses == 0, "a tap on HOME beside the card presses nothing behind it");
  }
  {  // 3. the card's own button takes its tap
    Rig r(scrim);
    r.Frame(3);
    r.Tap(kCardCentre);
    Expect(r.card_presses == 1, "a tap on the card's button presses it");
  }
  {  // 4. a tap on the dimmed layer leaves the pad / keyboard on the card
    Rig r(scrim);
    r.Frame(3);
    r.Tap(ImVec2(700, 560));
    Expect(Rig::NavOn("##card"), "after a tap on the dimmed layer the pad / keyboard focus is on the card");
  }
  {  // 5. the card gone: HOME takes taps again
    Rig r(scrim);
    r.Frame(3);
    r.card_up = false;
    r.Frame(2);
    r.Tap(ImVec2(kHomeButton.x + 40, kHomeButton.y + 30));
    Expect(r.home_presses == 1, "with the card gone, HOME's PLAY takes its tap");
  }
  return g_fail - fail0;
}

}  // namespace

int main() {
  g_print = false;
  const int twin = Cases(TwinNoLift);
  g_fail = g_pass = 0;
  std::printf("planted twin 'scrim not lifted' (the landed FolderScrim): %d cases fail (must be > 0)\n", twin);
  if (twin == 0) {
    std::printf("modal_scrim_imgui_test: the planted twin passed: the cases do not catch it\n");
    return 2;
  }
  g_print = true;
  Cases(modal_scrim::Draw);
  std::printf("modal_scrim_imgui_test: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
