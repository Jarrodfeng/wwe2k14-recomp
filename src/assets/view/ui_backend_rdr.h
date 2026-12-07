// S115 V1WINDOW (VIEWRDR V1): the Arena Viewer UI's backend on OUR renderer (src\renderer, --backend own). Input through imgui_impl_win32 (a Win32
// window) or imgui_impl_sdl3 (an SDL3 window: own_sdl on the PC, the phone after V7); the drawing is Dear ImGui's draw data turned into an
// rdr::OverlayList (imgui_overlay_list.h) that the renderer draws over the frame's picture in its present pass; textures are overlay images.
// The renderer side is OwnUiHost, implemented by renderer_own.cpp. Built only with tools\assets\build_viewer.ps1 -Backend rdr (WWE_VIEWER_RDR).
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "../../renderer/overlay.h"
#include "ui_backend.h"

namespace view {
class Renderer;
namespace ui {

// What the own UI backend asks of the own renderer. Overlay ids are 32-bit (rdr::OverlayDraw::texture); 0 = none / failed.
class OwnUiHost {
 public:
  virtual ~OwnUiHost() {}
  // The UI drawn over the picture of the next DrawFrame's present (and every present after it, until replaced); null = none.
  virtual void SetUiList(std::shared_ptr<const rdr::OverlayList> list) = 0;
  virtual uint32_t MakeUiTexture(const uint8_t* rgba, int w, int h) = 0;                // straight RGBA8, w * h * 4 bytes
  virtual bool UpdateUiTexture(uint32_t id, const uint8_t* rgba, int w, int h) = 0;     // same size: written into its image in place (no wait); false = not this backend's / another size
  virtual void FreeUiTexture(uint32_t id) = 0;                                          // its image is destroyed after the frames in flight
};

// The renderer's OwnUiHost; null when `r` is not the own backend.
OwnUiHost* AsOwnUiHost(Renderer* r);

enum class OwnInput { kWin32, kSdl3 };
// `window`: the HWND (kWin32) or the SDL_Window* (kSdl3). Null + err when `r` is not the own backend or the input is not built here.
std::unique_ptr<Backend> MakeOwnBackend(OwnInput input, void* window, Renderer* r, std::string& err);

}  // namespace ui
}  // namespace view
