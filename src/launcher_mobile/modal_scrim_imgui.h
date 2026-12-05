// wwe2k14 phone launcher, S112 FOLDERPOP review: the dimmed full-screen layer that makes the next window drawn modal (the folder card over
// HOME, App::DrawCard Card::kFolder). HOME behind it takes no taps and shows dimmed; a tap on it does not lift it over the card.
// Why the lift: Dear ImGui puts a window it CREATES with ImGuiWindowFlags_NoBringToFrontOnFocus at the BOTTOM of the display order
// (imgui.cpp CreateNewWindow, push_front). The launcher's root window (HOME) has that flag and is opaque; the scrim needs it too (a tap on
// it must not raise it over the card), so without BringWindowToDisplayFront it sat under the root: invisible, and HOME's rows and PLAY took
// the taps around the card. Checked by tools\tests\modal_scrim_imgui_test.cpp on a real ImGui context (its planted twin is the scrim
// without the lift).
#pragma once

#include "imgui.h"
#include "imgui_internal.h"  // BringWindowToDisplayFront, GetCurrentWindow

namespace modal_scrim {

// Once a frame, after every window it must cover and just before the modal window, which lifts itself above it the same way after its
// own Begin (DrawCard: BringWindowToDisplayFront). Returns whether the scrim holds the focus (a tap on it): the caller hands the focus back
// to its window (SetNextWindowFocus), so the pad / keyboard stay on the window's buttons.
inline bool Draw(const char* name, ImVec2 size, float alpha) {
  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, alpha));
  ImGui::Begin(name, nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
  ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());  // over everything drawn so far this frame (HOME included)
  const bool focused = ImGui::IsWindowFocused();
  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
  return focused;
}

}  // namespace modal_scrim
